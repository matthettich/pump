// pump VAULT: the built-in spaces. Nothing is recorded or taken from anywhere: every impulse response is rendered here,
// deterministically (a fixed seed per space and channel), at the host's rate, from a few ingredients:
//   - a diffuse late field: white noise split into nine bands, each with its own decay (low, mid and high reverb
//     times interpolated across the spectrum) and a build-up from the first arrivals to full density;
//   - early reflections: a handful of discrete arrivals in the first tens of milliseconds;
//   - modes: ringing partials for tanks, metal and glass, with their own decay;
//   - a recursive comb for tunnels and caverns (the flutter of parallel walls);
//   - a spring: a loop with a chain of allpass sections, which gives the drip's chirp at every pass;
//   - a swarm: hundreds of short tone bursts scattered in time and across the field.
// Framework-free; allocates (never on the audio thread).
#pragma once

#include "VaultParams.hpp"
#include "dsp/Fx.hpp"
#include <cmath>
#include <cstring>
#include <vector>

namespace pump { namespace vault {

struct Raw {
    double rate = 0.0;
    std::vector<std::vector<float>> ch;   // 1, 2 or 4 channels (4: L>L, L>R, R>L, R>R)
    bool ok() const { return rate > 0.0 && !ch.empty() && !ch[0].empty(); }
};

namespace lib {

struct Recipe {
    int kind = 0;                                  // 0 diffuse field, 1 spring, 2 swarm
    double seconds = 2.0;                          // length of the response
    double rtLow = 2.0, rtMid = 2.0, rtHigh = 1.0; // reverb time (T60, s) around 125 Hz, 1 kHz and 8 kHz
    double build = 0.02;                           // s: time constant of the build-up to full density
    double preMs = 0.0;                            // silence before the first arrival
    int er = 0; double erMs = 30.0, erDb = -6.0;   // early reflections: count, spread, level against the late field
    double stereo = 0.1;                           // correlation of the late field between the channels (0 = independent)
    double loHz = 25.0, hiHz = 18000.0;            // the late field's band
    double lateDb = 0.0;                           // level of the late field
    int modes = 0; double modeLo = 100, modeHi = 4000, modeT60 = 3.0, modeDb = -8.0; double modeSpread = 0.0;
    double combMs = 0.0, combG = 0.0;              // recursive comb (flutter)
    double springMs = 40.0, springG = 0.8; int springStages = 100; double springA = 0.7;
    int grains = 600; double grainMin = 0.02, grainMax = 0.09;
};

inline Recipe recipe(int idx)
{
    Recipe r;
    auto rt = [&](double lo, double mid, double hi) { r.rtLow = lo; r.rtMid = mid; r.rtHigh = hi; };
    auto early = [&](int n, double ms, double db) { r.er = n; r.erMs = ms; r.erDb = db; };
    auto modes = [&](int n, double lo, double hi, double t60, double db) { r.modes = n; r.modeLo = lo; r.modeHi = hi; r.modeT60 = t60; r.modeDb = db; };
    switch (idx)
    {
    case kSmallHall:   r.seconds = 2.4; rt(1.5, 1.4, 0.9); r.build = 0.02; r.preMs = 8; early(14, 25, -7); r.stereo = 0.15; r.hiHz = 14000; break;
    case kConcertHall: r.seconds = 4.6; rt(3.1, 2.7, 1.6); r.build = 0.035; r.preMs = 14; early(18, 55, -8); r.stereo = 0.1; r.hiHz = 13000; break;
    case kGrandHall:   r.seconds = 7.5; rt(5.4, 4.5, 2.4); r.build = 0.05; r.preMs = 24; early(20, 80, -9); r.stereo = 0.08; r.hiHz = 12000; break;
    case kWarmHall:    r.seconds = 5.5; rt(4.4, 3.1, 0.9); r.build = 0.04; r.preMs = 18; early(14, 60, -9); r.stereo = 0.1; r.hiHz = 7000; break;
    case kBooth:       r.seconds = 0.7; rt(0.36, 0.28, 0.2); r.build = 0.004; early(10, 9, -3); r.stereo = 0.4; r.hiHz = 12000; break;
    case kWoodRoom:    r.seconds = 1.5; rt(0.95, 0.75, 0.45); r.build = 0.01; early(14, 20, -5); r.stereo = 0.25; r.hiHz = 10000; break;
    case kLiveRoom:    r.seconds = 2.2; rt(1.6, 1.2, 0.8); r.build = 0.015; r.preMs = 3; early(16, 32, -6); r.stereo = 0.2; r.hiHz = 13000; break;
    case kTiledRoom:   r.seconds = 2.2; rt(1.0, 1.5, 1.8); r.build = 0.008; early(22, 18, -3); r.stereo = 0.3; r.hiHz = 17000; break;
    case kStoneChamber:r.seconds = 3.4; rt(2.2, 2.4, 1.5); r.build = 0.02; r.preMs = 6; early(16, 30, -6); r.stereo = 0.1; r.hiHz = 11000; break;
    case kEchoChamber: r.seconds = 4.2; rt(2.8, 2.5, 1.1); r.build = 0.03; r.preMs = 35; early(10, 70, -5); r.stereo = 0.1; r.hiHz = 9000; r.combMs = 38; r.combG = 0.28; break;
    case kBrightPlate: r.seconds = 3.0; rt(1.9, 2.3, 2.5); r.build = 0.003; r.stereo = 0.05; r.loHz = 90; r.hiHz = 18000; break;
    case kDarkPlate:   r.seconds = 3.4; rt(2.6, 2.4, 0.7); r.build = 0.004; r.stereo = 0.05; r.loHz = 70; r.hiHz = 8000; break;
    case kShortSpring: r.kind = 1; r.seconds = 2.2; r.springMs = 23; r.springG = 0.8; r.springStages = 90; r.springA = 0.68; r.hiHz = 6500; break;
    case kLongSpring:  r.kind = 1; r.seconds = 4.0; r.springMs = 56; r.springG = 0.84; r.springStages = 120; r.springA = 0.72; r.hiHz = 5500; break;
    case kChapel:      r.seconds = 4.2; rt(4.0, 3.3, 1.5); r.build = 0.04; r.preMs = 12; early(16, 45, -7); r.stereo = 0.12; r.hiHz = 11000; break;
    case kCathedral:   r.seconds = 10.0; rt(9.5, 7.8, 3.3); r.build = 0.09; r.preMs = 38; early(20, 110, -8); r.stereo = 0.08; r.hiHz = 10000; break;
    case kBasilica:    r.seconds = 14.0; rt(13.0, 10.5, 4.0); r.build = 0.12; r.preMs = 55; early(22, 150, -9); r.stereo = 0.06; r.hiHz = 9000; break;
    case kTunnel:      r.seconds = 6.0; rt(5.2, 4.7, 2.0); r.build = 0.015; r.preMs = 5; early(6, 20, -6); r.stereo = 0.3; r.hiHz = 10000; r.combMs = 61; r.combG = 0.62; break;
    case kUnderpass:   r.seconds = 3.6; rt(3.1, 2.7, 1.1); r.build = 0.01; early(8, 12, -5); r.stereo = 0.3; r.hiHz = 9000; r.combMs = 29; r.combG = 0.55; break;
    case kSteelTank:   r.seconds = 5.0; rt(4.6, 5.0, 3.2); r.build = 0.006; early(8, 14, -3); r.stereo = 0.25; r.hiHz = 16000; modes(36, 80, 3500, 4.0, -8); break;
    case kWaterTank:   r.seconds = 3.6; rt(3.7, 2.4, 0.6); r.build = 0.012; early(10, 25, -4); r.stereo = 0.2; r.hiHz = 6000; modes(20, 60, 900, 2.5, -10); break;
    case kCistern:     r.seconds = 8.5; rt(7.0, 5.5, 1.6); r.build = 0.06; r.preMs = 30; early(8, 90, -4); r.stereo = 0.1; r.hiHz = 5500; modes(12, 50, 400, 6.0, -8); break;
    case kMetalSheet:  r.seconds = 3.2; rt(2.0, 2.4, 2.5); r.build = 0.002; r.stereo = 0.4; r.loHz = 150; r.lateDb = -9; modes(55, 300, 9000, 2.6, -4); break;
    case kOilDrum:     r.seconds = 2.0; rt(1.4, 1.2, 0.5); r.build = 0.003; early(6, 6, -4); r.stereo = 0.3; r.hiHz = 8000; modes(24, 90, 1800, 1.4, -6); break;
    case kBellChamber: r.seconds = 6.5; rt(1.2, 1.0, 0.8); r.build = 0.01; r.preMs = 4; early(6, 25, -8); r.lateDb = -14; r.hiHz = 12000; modes(30, 220, 6000, 5.5, -2); r.modeSpread = 1.0; break;
    case kTinCan:      r.seconds = 1.0; rt(0.5, 0.6, 0.5); r.build = 0.002; early(8, 5, -3); r.stereo = 0.4; r.hiHz = 12000; r.loHz = 300; modes(16, 900, 4200, 0.7, -3); break;
    case kGlassCave:   r.seconds = 5.5; rt(3.0, 3.8, 4.6); r.build = 0.03; early(12, 60, -6); r.stereo = 0.05; r.hiHz = 19000; r.loHz = 200; modes(28, 1800, 9000, 4.0, -6); break;
    case kIceCavern:   r.seconds = 6.5; rt(5.0, 5.5, 3.5); r.build = 0.05; early(14, 70, -5); r.stereo = 0.1; r.hiHz = 16000; r.combMs = 83; r.combG = 0.34; modes(10, 2000, 7000, 3.0, -9); break;
    case kSwarm:       r.kind = 2; r.seconds = 6.5; r.grains = 900; break;
    case kBlackHole:   r.seconds = 18.0; rt(16.0, 12.0, 3.0); r.build = 2.5; r.stereo = 0.0; r.loHz = 25; r.hiHz = 3500; break;
    case kCloud:       r.seconds = 8.0; rt(5.0, 6.0, 4.0); r.build = 0.6; r.stereo = 0.02; r.hiHz = 12000; r.loHz = 60; break;
    case kResonantHull:r.seconds = 5.5; rt(6.0, 4.5, 1.2); r.build = 0.02; early(6, 16, -5); r.stereo = 0.15; r.hiHz = 4500; modes(22, 45, 380, 5.0, -2); break;
    default: break;
    }
    return r;
}

// the nine bands: edges of the splitting low-passes, centres of the reverb-time interpolation
static constexpr int kBands = 9;
static constexpr double kEdges[kBands - 1] = { 90, 180, 350, 700, 1400, 2800, 5600, 11000 };
static constexpr double kCentres[kBands] = { 63, 125, 250, 500, 1000, 2000, 4000, 8000, 16000 };

// reverb time at f: low at 125 Hz, mid at 1 kHz, high at 8 kHz, interpolated in log frequency, flat beyond
inline double rtAt(const Recipe& r, double f)
{
    const double lf = std::log2(std::max(f, 1.0));
    const double a = std::log2(125.0), b = std::log2(1000.0), c = std::log2(8000.0);
    if (lf <= a) return r.rtLow;
    if (lf <= b) return r.rtLow + (r.rtMid - r.rtLow) * (lf - a) / (b - a);
    if (lf <= c) return r.rtMid + (r.rtHigh - r.rtMid) * (lf - b) / (c - b);
    return r.rtHigh;
}

inline double t60Decay(double t60, double sr) { return std::exp(-6.907755278982137 / (std::max(t60, 0.01) * sr)); }

// a modal / comb / filter helper set (all in double, one channel at a time)
inline void diffuseChannel(const Recipe& r, double sr, const std::vector<float>& noise, std::vector<float>& out)
{
    const size_t n = out.size();
    std::vector<float> prev(n), cur(n);
    // lp[k] of the noise at edge k; band k = lp[k] - lp[k-1] (band 0 = lp[0]; the last band = noise - lp[last]),
    // which adds up to the noise exactly
    std::vector<double> dec(kBands), env(kBands, 1.0);
    for (int b = 0; b < kBands; ++b) dec[(size_t)b] = t60Decay(rtAt(r, kCentres[b]), sr);
    const double buildK = r.build > 0.0 ? std::exp(-1.0 / (r.build * sr)) : 0.0;
    std::vector<float> rise(n);
    {
        double u = 1.0;
        for (size_t i = 0; i < n; ++i) { rise[i] = (float)(1.0 - u); u *= buildK; }
    }
    for (int b = 0; b < kBands; ++b)
    {
        if (b < kBands - 1)
        {
            fx::Svf f1, f2;
            f1.set(kEdges[b], 0.7071, sr); f2.set(kEdges[b], 0.7071, sr);
            for (size_t i = 0; i < n; ++i) cur[i] = (float)f2.lowpass(f1.lowpass((double)noise[i]));
        }
        else std::fill(cur.begin(), cur.end(), 0.0f);
        // band = the part of the noise between the previous edge and this one
        double e = 1.0;
        const double d = dec[(size_t)b];
        for (size_t i = 0; i < n; ++i)
        {
            const float band = (b == 0 ? cur[i] : (b == kBands - 1 ? noise[i] - prev[i] : cur[i] - prev[i]));
            // (for the last band `cur` is zero and `prev` holds the last edge's low-pass)
            out[i] += band * (float)e * rise[i];
            e *= d;
            if (e < 1e-9) { e = 0.0; }
        }
        std::swap(prev, cur);
    }
}

inline void shapeBand(std::vector<float>& x, double lo, double hi, double sr)
{
    if (lo > 20.0)
    {
        fx::Svf a, b; a.set(lo, 0.7071, sr); b.set(lo, 0.7071, sr);
        for (float& v : x) v = (float)b.highpass(a.highpass((double)v));
    }
    if (hi < 0.45 * sr)
    {
        fx::Svf a, b; a.set(hi, 0.7071, sr); b.set(hi, 0.7071, sr);
        for (float& v : x) v = (float)b.lowpass(a.lowpass((double)v));
    }
}

inline void addEarly(const Recipe& r, double sr, fx::Rng& rng, std::vector<float>& out, double lateRms)
{
    const size_t n = out.size();
    const double g0 = lateRms * std::pow(10.0, r.erDb / 20.0);
    for (int k = 0; k < r.er; ++k)
    {
        const double u = rng.uni();
        const double t = r.preMs * 0.001 + r.erMs * 0.001 * std::pow(u, 0.8) + 0.0006 * k;
        const double pos = t * sr;
        const size_t i = (size_t)pos;
        if (i + 2 >= n) continue;
        const double a = g0 * (rng.bi() >= 0.0 ? 1.0 : -1.0) * (0.45 + 0.55 * rng.uni()) / (1.0 + 4.0 * t / (r.erMs * 0.001 + 0.001));
        const double fr = pos - (double)i;
        out[i] += (float)(a * (1.0 - fr)); out[i + 1] += (float)(a * fr);
    }
}

inline void addModes(const Recipe& r, double sr, fx::Rng& rng, std::vector<float>& out, double lateRms, int side)
{
    const size_t n = out.size();
    const double g0 = lateRms * std::pow(10.0, r.modeDb / 20.0);
    for (int k = 0; k < r.modes; ++k)
    {
        double f;
        if (r.modeSpread > 0.5)   // bell-like: inharmonic ratios on a few partial families
        {
            static const double ratio[] = { 1.0, 2.0, 2.4, 3.0, 4.07, 5.43, 6.8, 8.1, 9.6, 11.2 };
            const double base = r.modeLo * std::pow(2.0, 0.37 * (double)(k / 10));
            f = base * ratio[k % 10] * (1.0 + 0.003 * rng.bi());
        }
        else f = r.modeLo * std::pow(r.modeHi / r.modeLo, rng.uni());
        f *= 1.0 + 0.004 * side * (1.0 + rng.uni());   // the two channels' modes differ a little
        if (f > 0.46 * sr) continue;
        const double t60 = r.modeT60 * (0.45 + 0.9 * rng.uni()) / (1.0 + f / 6000.0);
        const double amp = g0 * (0.3 + 0.7 * rng.uni());
        const double ph = rng.uni() * kTwoPi, w = kTwoPi * f / sr;
        const double dec = t60Decay(t60, sr);
        // a damped rotation: z <- z * (dec * e^{iw})
        double zr = std::cos(ph), zi = std::sin(ph);
        const double cr = dec * std::cos(w), ci = dec * std::sin(w);
        const size_t len = std::min(n, (size_t)(t60 * 1.15 * sr));
        const size_t start = (size_t)(r.preMs * 0.001 * sr);
        for (size_t i = start; i < len; ++i)
        {
            // fade the onset over a millisecond so the modes do not click
            const double on = i - start < 48 ? (double)(i - start) / 48.0 : 1.0;
            out[i] += (float)(amp * zi * on);
            const double nr = zr * cr - zi * ci, ni = zr * ci + zi * cr;
            zr = nr; zi = ni;
        }
    }
}

inline void addComb(const Recipe& r, double sr, std::vector<float>& x, double skew)
{
    const size_t d = std::max<size_t>(1, (size_t)(r.combMs * skew * 0.001 * sr));
    double lp = 0.0;
    for (size_t i = d; i < x.size(); ++i)
    {
        lp += 0.35 * ((double)x[i - d] - lp);   // each pass darkens a little
        x[i] += (float)(r.combG * lp);
    }
}

inline void diffuseRender(const Recipe& r, double sr, int idx, std::vector<std::vector<float>>& out)
{
    const size_t n = (size_t)(r.seconds * sr);
    std::vector<float> n1(n), n2(n), n3(n);
    fx::Rng r1(0x1234567u + (uint32_t)idx * 7919u), r2(0x7654321u + (uint32_t)idx * 104729u), r3(0xA5A5A5u + (uint32_t)idx * 1299709u);
    for (size_t i = 0; i < n; ++i) { n1[i] = r1.bif(); n2[i] = r2.bif(); n3[i] = r3.bif(); }
    const double c = std::min(0.999, std::max(0.0, r.stereo)), s = std::sqrt(1.0 - c * c);
    for (size_t i = 0; i < n; ++i) n3[i] = (float)(c * n1[i] + s * n2[i]);
    out.assign(2, std::vector<float>(n, 0.0f));
    const double lateGain = std::pow(10.0, r.lateDb / 20.0);
    for (int ch = 0; ch < 2; ++ch)
    {
        diffuseChannel(r, sr, ch == 0 ? n1 : n3, out[(size_t)ch]);
        shapeBand(out[(size_t)ch], r.loHz, r.hiHz, sr);
        for (float& v : out[(size_t)ch]) v *= (float)lateGain;
        // the pre-delay: nothing arrives before it, and the build-up starts there
        const size_t pre = (size_t)(r.preMs * 0.001 * sr);
        if (pre && pre < n)
        {
            std::vector<float>& x = out[(size_t)ch];
            std::memmove(x.data() + pre, x.data(), sizeof(float) * (n - pre));
            std::fill(x.begin(), x.begin() + (long)pre, 0.0f);
        }
        // rms of the late field at full density, for the other parts' levels
        double e = 0.0; const size_t a = std::min(n, (size_t)(0.05 * sr)), b = std::min(n, a + (size_t)(0.1 * sr));
        for (size_t i = a; i < b; ++i) e += (double)out[(size_t)ch][i] * out[(size_t)ch][i];
        const double rms = b > a ? std::sqrt(e / (double)(b - a)) : 0.1;
        fx::Rng re(0xBEEF00u + (uint32_t)idx * 31u + (uint32_t)ch * 977u);
        fx::Rng rm(0xCAFE00u + (uint32_t)idx * 53u + (uint32_t)ch * 613u);
        const double ref = std::max(rms, 0.05);
        if (r.er > 0) addEarly(r, sr, re, out[(size_t)ch], ref);
        if (r.modes > 0) addModes(r, sr, rm, out[(size_t)ch], ref, ch == 0 ? -1 : 1);
        if (r.combMs > 0.0) addComb(r, sr, out[(size_t)ch], ch == 0 ? 1.0 : 1.07);
    }
}

// a spring: input -> loop of (delay D, allpass chain, one-pole damping, gain g) -> output
inline void springRender(const Recipe& r, double sr, int idx, std::vector<std::vector<float>>& out)
{
    const size_t n = (size_t)(r.seconds * sr);
    out.assign(2, std::vector<float>(n, 0.0f));
    for (int ch = 0; ch < 2; ++ch)
    {
        const size_t D = std::max<size_t>(8, (size_t)(r.springMs * (ch == 0 ? 1.0 : 1.083) * 0.001 * sr));
        const int K = std::max(1, (int)std::lround(r.springStages * sr / 48000.0 * 0.5 + r.springStages * 0.5));
        std::vector<double> x1((size_t)K, 0.0), y1((size_t)K, 0.0);
        std::vector<float>& y = out[(size_t)ch];
        double lp = 0.0;
        const double a = r.springA, g = r.springG;
        for (size_t i = 0; i < n; ++i)
        {
            double v = i == 0 ? 1.0 : 0.0;
            if (i >= D)
            {
                // the delayed output goes through the dispersion chain, then the damping
                double s = (double)y[i - D];
                for (int k = 0; k < K; ++k)
                {
                    const double o = a * s + x1[(size_t)k] - a * y1[(size_t)k];
                    x1[(size_t)k] = s; y1[(size_t)k] = o; s = o;
                }
                lp += 0.55 * (s - lp);
                v += g * lp;
            }
            y[i] = (float)v;
        }
        // the drive point and the pickup: a springy, thin response, no low end
        shapeBand(y, 90.0, r.hiHz, sr);
        // a little diffusion so the chirps are not bare: short decaying noise convolved on the first 40 ms
        fx::Rng rng(0xD00D00u + (uint32_t)idx * 17u + (uint32_t)ch * 5u);
        const size_t dl = (size_t)(0.004 * sr);
        std::vector<float> diff(dl);
        for (size_t i = 0; i < dl; ++i) diff[i] = rng.bif() * (float)std::exp(-3.0 * (double)i / (double)dl) * 0.12f;
        std::vector<float> z(y.size(), 0.0f);
        for (size_t i = 0; i < y.size(); ++i)
        {
            float acc = y[i];
            const size_t m = std::min(dl, i);
            for (size_t k = 1; k < m; k += 4) acc += diff[k] * y[i - k];
            z[i] = acc;
        }
        y.swap(z);
    }
}

// a swarm: tone bursts scattered in time (thicker early), pitch and place
inline void swarmRender(const Recipe& r, double sr, int idx, std::vector<std::vector<float>>& out)
{
    const size_t n = (size_t)(r.seconds * sr);
    out.assign(2, std::vector<float>(n, 0.0f));
    fx::Rng rng(0x5A5A5Au + (uint32_t)idx * 3571u);
    for (int g = 0; g < r.grains; ++g)
    {
        const double t = -std::log(1.0 - 0.9999 * rng.uni()) * r.seconds * 0.22;
        const double f = 180.0 * std::pow(60.0, rng.uni());
        const double len = r.grainMin + (r.grainMax - r.grainMin) * rng.uni();
        const double pan = rng.uni() * 1.5707963267948966;
        const double amp = 0.18 * std::exp(-2.2 * t / r.seconds) * (0.4 + 0.6 * rng.uni());
        const size_t a = (size_t)(t * sr), m = (size_t)(len * sr);
        const double w = kTwoPi * f / sr, ph = rng.uni() * kTwoPi;
        if (f > 0.45 * sr) continue;
        for (size_t k = 0; k < m && a + k < n; ++k)
        {
            const double env = 0.5 - 0.5 * std::cos(kTwoPi * (double)k / (double)m);
            const float v = (float)(amp * env * std::sin(ph + w * (double)k));
            out[0][a + k] += v * (float)std::cos(pan);
            out[1][a + k] += v * (float)std::sin(pan);
        }
    }
}

} // namespace lib

// One built-in space, at `sr`, as stereo (or the mono sum for none). Deterministic: the same index and rate always
// give the same samples.
inline Raw generateLibrary(int idx, double sr)
{
    Raw raw;
    if (idx < 0 || idx >= kNumLib || sr < 8000.0) return raw;
    const lib::Recipe r = lib::recipe(idx);
    if (r.kind == 1) lib::springRender(r, sr, idx, raw.ch);
    else if (r.kind == 2) lib::swarmRender(r, sr, idx, raw.ch);
    else lib::diffuseRender(r, sr, idx, raw.ch);
    raw.rate = sr;
    for (auto& c : raw.ch) for (float& v : c) if (!std::isfinite(v)) v = 0.0f;
    return raw;
}

}} // namespace pump::vault
