// pump VAULT: impulse responses. Reading files (WAV and AIFF, 1, 2 or 4 channels), turning a source into the response
// the convolver gets (STRETCH, START, LENGTH, REVERSE, ATTACK, DECAY, the cuts, TILT, level), and the pictures the
// window shows (the response as a line, and its decay over frequency and time).
// Framework-free; everything here allocates and belongs on a non-real-time thread.
#pragma once

#include "VaultLibrary.hpp"
#include "dsp/FFT.hpp"
#include "dsp/Resampler.hpp"
#include "dsp/Wav.hpp"
#include "FilePath.hpp"
#include <memory>
#include <string>

namespace pump { namespace vault {

constexpr double kMaxIrSeconds = 20.0;
constexpr int kMaxIrTaps = 1 << 21;   // 43 s at 48 kHz, 22 s at 96 kHz, 11 s at 192 kHz

// ---- files -------------------------------------------------------------------------------------------------------------

namespace io {

inline uint32_t be16(const uint8_t* p) { return ((uint32_t)p[0] << 8) | p[1]; }
inline uint32_t be32(const uint8_t* p) { return (be16(p) << 16) | be16(p + 2); }
inline uint32_t le16(const uint8_t* p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }
inline uint32_t le32(const uint8_t* p) { return le16(p) | (le16(p + 2) << 16); }

// Samples of one frame position, whatever the sample format.
struct Fmt { bool isFloat = false, bigEndian = false; uint32_t bits = 16, channels = 1; };

inline float sampleAt(const uint8_t* p, const Fmt& f)
{
    float v = 0.0f;
    if (f.isFloat)
    {
        if (f.bits == 32)
        {
            uint32_t u = f.bigEndian ? be32(p) : le32(p);
            std::memcpy(&v, &u, 4);
        }
        else
        {
            uint64_t u = 0;
            for (int i = 0; i < 8; ++i) u = f.bigEndian ? ((u << 8) | p[i]) : (u | ((uint64_t)p[i] << (8 * i)));
            double d; std::memcpy(&d, &u, 8);
            v = (float)d;
        }
    }
    else if (f.bits == 8) v = f.bigEndian ? ((int8_t)p[0]) / 128.0f : ((int)p[0] - 128) / 128.0f;   // AIFF 8-bit is signed, WAV's unsigned
    else if (f.bits == 16) v = (int16_t)(f.bigEndian ? be16(p) : le16(p)) / 32768.0f;
    else if (f.bits == 24)
    {
        const uint32_t u = f.bigEndian ? (((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8))
                                       : (((uint32_t)p[0] << 8) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 24));
        v = (float)((int32_t)u / 2147483648.0);
    }
    else { const uint32_t u = f.bigEndian ? be32(p) : le32(p); v = (float)((int32_t)u / 2147483648.0); }
    return std::isfinite(v) ? v : 0.0f;
}

// Keeps the channels an IR can use: 1, 2 or 4 (3 keeps two; 5 and more keep four).
inline uint32_t keptChannels(uint32_t ch) { return ch >= 4 ? 4 : (ch == 3 ? 2 : ch); }

inline bool decode(const uint8_t* data, size_t bytes, const Fmt& f, size_t maxFrames, Raw& raw)
{
    const size_t bps = f.bits / 8;
    const size_t frames = std::min(maxFrames, bytes / (bps * f.channels));
    const uint32_t keep = keptChannels(f.channels);
    raw.ch.assign(keep, std::vector<float>(frames));
    for (size_t i = 0; i < frames; ++i)
        for (uint32_t c = 0; c < keep; ++c) raw.ch[c][i] = sampleAt(data + (i * f.channels + c) * bps, f);
    return frames > 0;
}

inline double extended80(const uint8_t* p)   // AIFF's 80-bit IEEE extended sample rate
{
    const int exp = (int)(be16(p) & 0x7FFF) - 16383;
    const uint64_t mant = ((uint64_t)be32(p + 2) << 32) | be32(p + 6);
    if (be16(p) == 0 && mant == 0) return 0.0;
    return std::ldexp((double)mant, exp - 63);
}

} // namespace io

// Reads a whole .wav / .aiff / .aif / .aifc. On failure `why` says what was wrong and the result is empty.
inline Raw readIrFile(const std::string& path, std::string& why)
{
    Raw raw;
    std::vector<uint8_t> d;
    if (!readWholeFile(path, d, why)) return raw;
    const double maxSecondsFile = 1.15 * kMaxIrSeconds * 4.0;   // a long file is cut: the response never exceeds 20 s anyway
    auto cap = [&](double rate) { return (size_t)std::max(1.0, std::min(maxSecondsFile * rate, 1.0e8)); };
    if (d.size() >= 12 && std::memcmp(d.data(), "RIFF", 4) == 0 && std::memcmp(d.data() + 8, "WAVE", 4) == 0)
    {
        io::Fmt f; uint32_t fmt = 0, bits = 0, ch = 0; double rate = 0;
        size_t pos = 12, dataAt = 0, dataLen = 0;
        while (pos + 8 <= d.size())
        {
            const uint32_t sz = io::le32(d.data() + pos + 4);
            const size_t body = pos + 8;
            if (std::memcmp(d.data() + pos, "fmt ", 4) == 0 && body + 16 <= d.size())
            {
                fmt = io::le16(d.data() + body); ch = io::le16(d.data() + body + 2); rate = io::le32(d.data() + body + 4);
                bits = io::le16(d.data() + body + 14);
                if (fmt == 0xFFFE && body + 26 <= d.size()) fmt = io::le16(d.data() + body + 24);
            }
            else if (std::memcmp(d.data() + pos, "data", 4) == 0 && dataAt == 0) { dataAt = body; dataLen = std::min<size_t>(sz, d.size() - body); }
            pos = body + (size_t)sz + (sz & 1);
        }
        if (!dataAt || ch == 0 || rate <= 0) { why = "no audio in the file"; return raw; }
        if (rate < kWavMinRate || rate > kWavMaxRate) { why = "unsupported sample rate"; return raw; }
        if (ch > 16) { why = "too many channels"; return raw; }
        if (!((fmt == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)) || (fmt == 3 && (bits == 32 || bits == 64)))) { why = "unsupported WAV format"; return raw; }
        f.isFloat = fmt == 3; f.bits = bits; f.channels = ch; f.bigEndian = false;
        if (!io::decode(d.data() + dataAt, dataLen, f, cap(rate), raw)) { why = "no audio in the file"; raw.ch.clear(); return raw; }
        raw.rate = rate;
        return raw;
    }
    if (d.size() >= 12 && std::memcmp(d.data(), "FORM", 4) == 0 && (std::memcmp(d.data() + 8, "AIFF", 4) == 0 || std::memcmp(d.data() + 8, "AIFC", 4) == 0))
    {
        const bool aifc = std::memcmp(d.data() + 8, "AIFC", 4) == 0;
        io::Fmt f; f.bigEndian = true; double rate = 0; uint32_t ch = 0;
        char comp[5] = "NONE";
        size_t pos = 12, dataAt = 0, dataLen = 0;
        while (pos + 8 <= d.size())
        {
            const uint32_t sz = io::be32(d.data() + pos + 4);
            const size_t body = pos + 8;
            if (std::memcmp(d.data() + pos, "COMM", 4) == 0 && body + 18 <= d.size())
            {
                ch = io::be16(d.data() + body); f.bits = io::be16(d.data() + body + 6); rate = io::extended80(d.data() + body + 8);
                if (aifc && body + 22 <= d.size()) std::memcpy(comp, d.data() + body + 18, 4);
            }
            else if (std::memcmp(d.data() + pos, "SSND", 4) == 0 && body + 8 <= d.size() && dataAt == 0)
            {
                const size_t off = io::be32(d.data() + body);
                dataAt = body + 8 + off;
                dataLen = dataAt <= d.size() ? std::min<size_t>(sz >= 8 + off ? sz - 8 - off : 0, d.size() - dataAt) : 0;
            }
            pos = body + (size_t)sz + (sz & 1);
        }
        if (!dataAt || ch == 0 || rate <= 0) { why = "no audio in the file"; return raw; }
        if (rate < kWavMinRate || rate > kWavMaxRate) { why = "unsupported sample rate"; return raw; }
        if (ch > 16) { why = "too many channels"; return raw; }
        if (std::memcmp(comp, "sowt", 4) == 0) f.bigEndian = false;
        else if (std::memcmp(comp, "fl32", 4) == 0 || std::memcmp(comp, "FL32", 4) == 0) { f.isFloat = true; f.bits = 32; }
        else if (std::memcmp(comp, "fl64", 4) == 0 || std::memcmp(comp, "FL64", 4) == 0) { f.isFloat = true; f.bits = 64; }
        else if (std::memcmp(comp, "NONE", 4) != 0 && std::memcmp(comp, "twos", 4) != 0 && std::memcmp(comp, "in24", 4) != 0 && std::memcmp(comp, "in32", 4) != 0)
        { why = "unsupported AIFF compression"; return raw; }
        if (!f.isFloat && !(f.bits == 8 || f.bits == 16 || f.bits == 24 || f.bits == 32)) { why = "unsupported AIFF format"; return raw; }
        f.channels = ch;
        if (!io::decode(d.data() + dataAt, dataLen, f, cap(rate), raw)) { why = "no audio in the file"; raw.ch.clear(); return raw; }
        raw.rate = rate;
        return raw;
    }
    why = "not a WAV or AIFF file";
    return raw;
}

inline bool isIrExtension(std::string ext)
{
    for (char& c : ext) c = (char)std::tolower((unsigned char)c);
    return ext == ".wav" || ext == ".wave" || ext == ".aif" || ext == ".aiff" || ext == ".aifc";
}

// ---- shaping ----------------------------------------------------------------------------------------------------------------

struct Shape {
    int source = 0, lib = kConcertHall;
    float start = 0, length = kLengthMax, stretch = 1, attack = 0, decay = kDecayMax, lowCut = kLowCutOff, highCut = kHighCutOff, tilt = 0;
    bool reverse = false;
    bool operator==(const Shape& o) const
    {
        return source == o.source && lib == o.lib && start == o.start && length == o.length && stretch == o.stretch && attack == o.attack &&
               decay == o.decay && lowCut == o.lowCut && highCut == o.highCut && tilt == o.tilt && reverse == o.reverse;
    }
    bool operator!=(const Shape& o) const { return !(*this == o); }
};

// The response the convolver takes: up to four channels in the convolver's order (index = out * 2 + in: 0 L>L, 1 R>L,
// 2 L>R, 3 R>R). layout 1: mono (channel 0, used for both sides), 2: stereo (channels 0 and 3), 3: all four.
struct Shaped {
    std::vector<float> ch[4];
    int taps = 0, layout = 0;
    double rate = 0.0;
};

// the source resampled to the host rate and stretched: [file channel][sample]
struct Resampled {
    std::vector<std::vector<float>> ch;
    double rate = 0.0;
};

inline Resampled resampleSource(const Raw& raw, double hostRate, double stretch)
{
    Resampled r;
    r.rate = hostRate;
    r.ch.reserve(raw.ch.size());
    const double target = hostRate * std::max(0.01, stretch);
    for (const auto& c : raw.ch) r.ch.push_back(resampleOffline(c, raw.rate, target));
    return r;
}

// cascade of two 2nd-order sections (4th order) high- / low-pass, in place
inline void cutFilter(std::vector<float>& x, double f, double sr, bool high)
{
    fx::Svf a, b;
    a.set(f, 0.7071, sr); b.set(f, 0.7071, sr);
    if (high) for (float& v : x) v = (float)b.highpass(a.highpass((double)v));
    else for (float& v : x) v = (float)b.lowpass(a.lowpass((double)v));
}
// tilt about 1 kHz: -t/2 dB far below, +t/2 dB far above (a positive tilt is brighter)
inline void tiltFilter(std::vector<float>& x, double tiltDb, double sr)
{
    const double gl = std::pow(10.0, -tiltDb / 40.0), gh = std::pow(10.0, tiltDb / 40.0);
    fx::Svf s; s.set(1000.0, 0.5, sr);
    for (float& v : x)
    {
        double lp, bp, hp;
        s.process((double)v, lp, bp, hp);
        v = (float)(gl * lp + s.k * bp + gh * hp);
    }
}

inline Shaped shapeIr(const Resampled& src, const Shape& sh, int maxTaps)
{
    Shaped out;
    out.rate = src.rate;
    const size_t nch = src.ch.size();
    if (nch == 0 || src.ch[0].empty()) return out;
    const size_t total = src.ch[0].size();
    // START (a share of the stretched response), then LENGTH, never more than the convolver can take
    size_t i0 = (size_t)std::floor((double)std::min(std::max(sh.start, 0.0f), kStartMax) * 0.01 * (double)total);
    i0 = std::min(i0, total - 1);
    size_t len = total - i0;
    if (!lengthIsAll(sh.length)) len = std::min(len, (size_t)std::max(1.0, std::floor((double)sh.length * src.rate)));
    len = std::min(len, (size_t)std::min(maxTaps, (int)std::floor(kMaxIrSeconds * src.rate)));
    len = std::max<size_t>(len, 1);
    // which convolver channel each source channel feeds
    int dest[4] = { 0, 3, 2, 1 };
    if (nch == 1) { dest[0] = 0; out.layout = 1; }
    else if (nch == 2) { dest[0] = 0; dest[1] = 3; out.layout = 2; }
    else { dest[0] = 0; dest[1] = 2; dest[2] = 1; dest[3] = 3; out.layout = 3; }   // file order: L>L, L>R, R>L, R>R
    const size_t used = nch >= 4 ? 4 : nch;
    const double attackS = std::max(0.0, (double)sh.attack) * 0.001 * src.rate;
    const bool decayOn = !decayIsOff(sh.decay);
    const double decayK = decayOn ? std::pow(10.0, -3.0 / ((double)sh.decay * src.rate)) : 1.0;
    // the end of the response always fades (a trimmed response would otherwise stop short)
    const size_t fadeOut = std::min<size_t>(len / 4, (size_t)(0.03 * src.rate));
    double energy = 0.0;
    for (size_t k = 0; k < used; ++k)
    {
        std::vector<float>& y = out.ch[dest[k]];
        y.assign(src.ch[k].begin() + (long)i0, src.ch[k].begin() + (long)(i0 + len));
        if (sh.reverse) std::reverse(y.begin(), y.end());
        double g = 1.0;
        for (size_t i = 0; i < len; ++i)
        {
            double a = 1.0;
            if (attackS > 1.0 && (double)i < attackS) a = 0.5 - 0.5 * std::cos(kPi * (double)i / attackS);
            double f = 1.0;
            if (fadeOut > 1 && i + fadeOut > len) { const double u = (double)(len - i) / (double)fadeOut; f = 0.5 - 0.5 * std::cos(kPi * u); }
            y[i] = (float)((double)y[i] * a * f * g);
            g *= decayK;
        }
        if (lowCutActive(sh.lowCut)) cutFilter(y, sh.lowCut, src.rate, true);
        if (highCutActive(sh.highCut)) cutFilter(y, sh.highCut, src.rate, false);
        if (std::fabs(sh.tilt) > 0.01f) tiltFilter(y, sh.tilt, src.rate);
        for (float& v : y) if (!std::isfinite(v)) v = 0.0f;
        double e = 0.0;
        for (float v : y) e += (double)v * v;
        energy += e * (out.layout == 1 ? 2.0 : 1.0);   // a mono response feeds both sides
    }
    // level: the same loudness from every response (the energy of both sides adds up to about -3 dB re white noise)
    const double target = 2.0 * std::pow(10.0, -3.0 / 10.0);
    const float g = energy > 1e-20 ? (float)std::sqrt(target / energy) : 0.0f;
    for (int c = 0; c < 4; ++c) for (float& v : out.ch[c]) v *= g;
    out.taps = (int)len;
    return out;
}

// ---- pictures ---------------------------------------------------------------------------------------------------------------

// What the window draws of a shaped response: its waveform (min / max per column, relative to its peak) and its decay
// over frequency and time (a grid of levels, 0 = -70 dB or less, 255 = the loudest cell).
struct Display {
    double seconds = 0.0;
    int columns = 0;
    std::vector<float> lo, hi;
    int tcols = 0, frows = 0;
    std::vector<uint8_t> spec;   // [row][column], row 0 = the lowest band
    float fLo = 40.0f, fHi = 16000.0f;
    int channels = 0;
};

inline std::shared_ptr<const Display> makeDisplay(const Shaped& s, int columns = 600, int tcols = 120, int frows = 36)
{
    auto d = std::make_shared<Display>();
    d->channels = s.layout == 3 ? 4 : (s.layout == 2 ? 2 : (s.layout == 1 ? 1 : 0));
    if (s.taps <= 0 || s.rate <= 0.0) return d;
    const size_t n = (size_t)s.taps;
    d->seconds = (double)n / s.rate;
    // the response as one line: the two sides' mean (the louder sign wins within a column)
    std::vector<float> mid(n, 0.0f);
    const std::vector<float>* a = &s.ch[0];
    const std::vector<float>* b = s.layout == 1 ? &s.ch[0] : &s.ch[3];
    for (size_t i = 0; i < n; ++i) mid[i] = 0.5f * ((*a)[i] + (*b)[i]);
    d->columns = columns;
    d->lo.assign((size_t)columns, 0.0f); d->hi.assign((size_t)columns, 0.0f);
    float peak = 1e-9f;
    for (size_t c = 0; c < (size_t)columns; ++c)
    {
        const size_t i0 = c * n / (size_t)columns, i1 = std::max(i0 + 1, (c + 1) * n / (size_t)columns);
        float lo = 0.0f, hi = 0.0f;
        for (size_t i = i0; i < i1 && i < n; ++i) { lo = std::min(lo, mid[i]); hi = std::max(hi, mid[i]); }
        d->lo[c] = lo; d->hi[c] = hi;
        peak = std::max(peak, std::max(-lo, hi));
    }
    for (size_t c = 0; c < (size_t)columns; ++c) { d->lo[c] /= peak; d->hi[c] /= peak; }
    // the decay: short Hann frames at tcols points along the response
    int fftN = 1;
    while (fftN < (int)(0.0853 * s.rate) && fftN < 16384) fftN <<= 1;
    while (fftN > 256 && (size_t)fftN * 2 > n) fftN >>= 1;
    fftN = std::max(fftN, 256);
    RealFFT fft(fftN);
    AlignedBuffer in((size_t)fftN), spec((size_t)fftN);
    std::vector<float> win((size_t)fftN);
    for (int i = 0; i < fftN; ++i) win[(size_t)i] = (float)(0.5 - 0.5 * std::cos(kTwoPi * (i + 0.5) / fftN));
    d->tcols = tcols; d->frows = frows;
    d->fHi = (float)std::min(16000.0, 0.45 * s.rate);
    d->fLo = 40.0f;
    std::vector<float> grid((size_t)tcols * (size_t)frows, 0.0f);
    std::vector<double> pw((size_t)fftN / 2 + 1);
    float gmax = 1e-30f;
    for (int t = 0; t < tcols; ++t)
    {
        const double centre = ((double)t + 0.5) / tcols * (double)n;
        const long start = (long)(centre - fftN / 2);
        for (int i = 0; i < fftN; ++i)
        {
            const long k = start + i;
            in[(size_t)i] = (k >= 0 && (size_t)k < n) ? mid[(size_t)k] * win[(size_t)i] : 0.0f;
        }
        fft.forward(in.data(), spec.data());
        pw[0] = (double)spec[0] * spec[0];
        pw[(size_t)fftN / 2] = (double)spec[1] * spec[1];
        for (int k = 1; k < fftN / 2; ++k) pw[(size_t)k] = (double)spec[(size_t)(2 * k)] * spec[(size_t)(2 * k)] + (double)spec[(size_t)(2 * k + 1)] * spec[(size_t)(2 * k + 1)];
        for (int r = 0; r < frows; ++r)
        {
            const double f0 = d->fLo * std::pow((double)d->fHi / d->fLo, (double)r / frows);
            const double f1 = d->fLo * std::pow((double)d->fHi / d->fLo, (double)(r + 1) / frows);
            const double b0 = f0 * fftN / s.rate, b1 = f1 * fftN / s.rate;
            int k0 = (int)std::floor(b0), k1 = (int)std::ceil(b1);
            k0 = std::max(1, std::min(k0, fftN / 2)); k1 = std::max(k0 + 1, std::min(k1, fftN / 2 + 1));
            double sum = 0.0;
            for (int k = k0; k < k1; ++k) sum += pw[(size_t)k];
            const float v = (float)(sum / (double)(k1 - k0));
            grid[(size_t)r * (size_t)tcols + (size_t)t] = v;
            gmax = std::max(gmax, v);
        }
    }
    d->spec.assign(grid.size(), 0);
    for (size_t i = 0; i < grid.size(); ++i)
    {
        const double db = 10.0 * std::log10(std::max((double)grid[i] / gmax, 1e-12));
        d->spec[i] = (uint8_t)std::lround(std::max(0.0, std::min(255.0, (db + 70.0) / 70.0 * 255.0)));
    }
    return d;
}

}} // namespace pump::vault
