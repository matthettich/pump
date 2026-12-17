// pump CHIP: the engine. ONE chip per instance, played polyphonically over its own channels from MIDI, as on the hardware:
// one patch for every voice (the registers of one channel, copied to the others), the chip's LFO shared, oldest-note stealing.
// The chip runs at its native rate; the DAC stage (the chip's, or clean); then the shared 96-tap Kaiser sinc resampler
// (a port of Thunder Plus's chip_resample.h: 256 phases, linear between phases) brings it to the host rate.
//
// Real-time rules: everything is allocated in the constructor / prepare(); setSettings(), process() and the MIDI handlers only
// write chip registers into fixed arrays.
#pragma once
#include "ChipParams.hpp"
#ifndef PUMP_CHIP_NO_NUKED   // (the web build: ymfm only, no LGPL code and no dlopen; the Nuked chips play as their ymfm equivalents)
 #include "ChipNuked.hpp"
#endif
#include "dsp/Synth.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

namespace pump { namespace chip {

// ---- the shared resampler -----------------------------------------------------------------------------------------------
// Windowed-sinc polyphase: 96 taps, 256 phases, linear between phases; the kernel table is designed for the chip rate and the output rate.
constexpr int kTaps = 96, kPhases = 256, kRing = 128;

// A Kaiser-windowed sinc (beta 7.86, about 80 dB, transition 0.052 of the input rate with 96 taps). The stopband starts where the chip's own top band folds to
// (output rate - chip Nyquist) so nothing the chip makes above the output's Nyquist comes back below it; where that would cut the passband under 20 kHz it
// starts at the output's Nyquist instead. Each row sums to 1 (unity at DC). float[(kPhases + 1) * kTaps], row = fractional position p / kPhases.
inline void designKernel(float* tab, double outRate, double inRate)
{
    const double rin = inRate, onyq = 0.5 * std::min(1.0, outRate / rin), trans = 72.0 / (14.36 * kTaps), beta = 7.86, C = kTaps / 2 - 1, W = kTaps / 2;
    const double strict = std::min(0.5, outRate / rin - 0.5), stop = std::min(onyq, std::max(strict, 20000.0 / rin + trans)), fc = std::max(0.05, stop - trans / 2);
    auto i0 = [](double x) { double s = 1, t = 1; for (int k = 1; k < 40; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; };
    const double I0b = i0(beta), pi = 3.14159265358979323846;
    for (int p = 0; p <= kPhases; ++p)
    {
        const double d = (double)p / kPhases;
        double sum = 0;
        for (int k = 0; k < kTaps; ++k)
        {
            const double x = k - C - d, u = x / W, z = 2 * fc * x, sinc = std::fabs(z) < 1e-9 ? 1.0 : std::sin(pi * z) / (pi * z);
            const double v = std::fabs(u) >= 1 ? 0.0 : 2 * fc * sinc * i0(beta * std::sqrt(1 - u * u)) / I0b;
            tab[p * kTaps + k] = (float)v; sum += v;
        }
        for (int k = 0; k < kTaps; ++k) tab[p * kTaps + k] = (float)(tab[p * kTaps + k] / sum);
    }
}

class Resampler {
public:
    void setKernel(const float* t) { tab = t; }
    void setStep(double s) { step = s; }
    void reset() { std::memset(hist, 0, sizeof hist); w = 0; pos = 0.0; }
    inline void push(float l, float r)
    {
        w = (w + 1) & (kRing - 1);
        hist[0][w] = hist[0][w + kRing] = l; hist[1][w] = hist[1][w + kRing] = r;
    }
    inline void pull(float* o) const   // the output between the window's two middle taps, `pos` past the first of them
    {
        const float f = (float)(pos * kPhases);
        int p = (int)f; float fr = f - (float)p;
        if (p >= kPhases) { p = kPhases - 1; fr = 1.0f; }   // pos just below 1 can round up to the last row: stay inside the table
        const float* a = tab + p * kTaps; const float* b = a + kTaps;
        for (int c = 0; c < 2; ++c)
        {
            const float* h = &hist[c][w + kRing - kTaps + 1]; float s = 0;
            for (int k = 0; k < kTaps; ++k) s += h[k] * (a[k] + (b[k] - a[k]) * fr);
            o[c] = s;
        }
    }
    // standalone use (tests): nin input frames (interleaved) -> up to nout output frames; returns the frames written
    int block(const float* in, int nin, float* out, int nout)
    {
        int ii = 0, i = 0;
        for (; i < nout; ++i)
        {
            while (pos >= 1.0) { if (ii >= nin) return i; push(in[2 * ii], in[2 * ii + 1]); ++ii; pos -= 1.0; }
            pull(out + 2 * i); pos += step;
        }
        return i;
    }
    double pos = 0.0, step = 1.0;
    const float* tab = nullptr;
private:
    float hist[2][kRing * 2] = {};
    int w = 0;
};

// ---- the patch of the chip family, from the parameters ----------------------------------------------------------------------
struct Settings {
    int chip = kYmOpl3, dac = 0, voices = 18, octave = 0, soft = 1;
    float volumeDb = 0.0f, bend = 2.0f, velocity = 0.5f, tune = 0.0f;
    int opllInst = 0;
    int oplMode = 0, oplFb = 0, oplAm = 0, oplVib = 0;   int opl[4][kOplFields] = {};
    int opnAlg = 4, opnFb = 0, opnLfo = 0, opnAms = 0, opnFms = 0;   int opn[4][kOpnFields] = {};
    int opmAlg = 4, opmFb = 0, opmLfr = 200, opmLfw = 2, opmPmd = 0, opmAmd = 0, opmPms = 0, opmAms = 0, opmNoi = 0, opmNfq = 16;   int opm[4][kOpmFields] = {};
    Settings() { for (int k = 0; k < 4; ++k) { for (int f = 0; f < kOplFields; ++f) opl[k][f] = kOplDef[k][f]; for (int f = 0; f < kOpnFields; ++f) opn[k][f] = kOpnDef[k][f];
                                                 for (int f = 0; f < kOpmFields; ++f) opm[k][f] = kOpmDef[k][f]; } }
};

struct Reg { uint16_t reg; uint8_t val; uint8_t kind; };   // kind: 0 plain, 1 a carrier's TL, 2 the OPLL volume nibble
constexpr int kMaxRegs = 96, kMaxVoices = 18;

// what one chip family needs to be played, from the settings
struct Patch {
    Reg r[kMaxRegs]; int n = 0;
    int chip = 0; Family fam = kFamOpl;
    bool four = false, opz = false, ymfm = false, flush = false;
    int tch = 0;                 // the channel the template's registers are for
    int nc = 1;                  // carriers (the level scales with 1 / sqrt)
    int alg = 0;                 // OPZ: the 0x20 register's value (key-on rewrites it)
    int vmap[kMaxVoices]; int nv = 0;
    double rate = 0.0, gain = 1.0;
    int tlMax = 63;
    void add(int reg, int val, int kind = 0) { if (n < kMaxRegs) r[n++] = { (uint16_t)reg, (uint8_t)val, (uint8_t)kind }; }
    int sig() const { int s = chip * 4 + (four ? 1 : 0); return s * 32 + nv; }
};

namespace detail {
static const int kOplOff[4] = { 0, 3, 8, 11 };                              // slot offsets of operators 1..4
static const int kOplCnt[6][2] = { { 0, 0 }, { 1, 0 }, { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } };   // connection bit of channel 0 and (4-op) channel 3
static const int kOplCar[6][4] = { { 0, 1, 0, 0 }, { 1, 1, 0, 0 }, { 0, 0, 0, 1 }, { 1, 0, 0, 1 }, { 0, 1, 0, 1 }, { 1, 0, 1, 1 } };
static const int kOpnOff[4] = { 0, 8, 4, 12 };                              // the chip lists operators in the order 1, 3, 2, 4
static const int kOpmOff[4] = { 0, 16, 8, 24 };
static const int kCarriers[8] = { 1, 1, 1, 1, 2, 3, 3, 4 };
inline bool opnCarrier(int alg, int k) { return alg <= 3 ? k == 3 : alg == 4 ? (k == 1 || k == 3) : alg <= 6 ? k >= 1 : true; }
static const double kYmLevel[11] = { 7.9, 7.9, 4.0, 10.8, 3.7, 7.4, 7.4, 5.4, 5.4, 3.6, 3.9 };   // per ymfm chip (OPL .. OPZ): the default patch at about the Nuked layers' level
inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
}

inline void buildPatch(const Settings& s, Patch& p)
{
    using namespace detail;
    p.n = 0; p.chip = clampi(s.chip, 0, kNumChips - 1);
    const ChipInfo& ci = chipInfo(p.chip);
    p.fam = ci.fam; p.rate = ci.rate; p.ymfm = !isNuked(p.chip); p.flush = p.chip == kNkOpn2 || p.chip == kNkOpm;
    p.four = false; p.opz = false; p.tch = 0; p.nc = 1; p.tlMax = 63; p.alg = 0; p.nv = 0;
    const int nvMax = clampi(s.voices, 1, kMaxVoices);
    auto vm = [&](std::initializer_list<int> l) { for (int c : l) if (p.nv < nvMax) p.vmap[p.nv++] = c; };
    auto vrange = [&](int n) { for (int c = 0; c < n; ++c) if (p.nv < nvMax) p.vmap[p.nv++] = c; };
    if (p.fam == kFamOpl)
    {
        const bool opl3 = p.chip == kNkOpl3 || p.chip == kYmOpl3;
        int mode = clampi(s.oplMode, 0, 5);
        if (!opl3 && mode > 1) mode = 0;   // no 4-op types on OPL / OPL2: plays 2-op FM
        const int n = mode >= 2 ? 4 : 2; p.four = n == 4;
        p.nc = 0; for (int j = 0; j < n; ++j) p.nc += kOplCar[mode][j];
        auto waveOf = [&](int w) { w = clampi(w, 0, 7); return p.chip == kYmOpl ? 0 : p.chip == kYmOpl2 ? (w & 3) : w; };
        if (p.chip == kYmOpl2) p.add(0x01, 0x20);   // waveform select enable
        if (opl3) { p.add(0x105, 1); if (p.four) p.add(0x104, 1); }
        p.add(0xBD, (s.oplAm ? 0x80 : 0) | (s.oplVib ? 0x40 : 0));
        for (int j = 0; j < n; ++j)
        {
            const int* o = s.opl[j]; const int off = kOplOff[j];
            p.add(0x20 + off, (clampi(o[kOAm], 0, 1) << 7) | (clampi(o[kOVib], 0, 1) << 6) | (clampi(o[kOSus], 0, 1) << 5) | (clampi(o[kOKsr], 0, 1) << 4) | clampi(o[kOMul], 0, 15));
            p.add(0x40 + off, (clampi(o[kOKsl], 0, 3) << 6) | clampi(o[kOTl], 0, 63), kOplCar[mode][j] ? 1 : 0);
            p.add(0x60 + off, (clampi(o[kOAr], 0, 15) << 4) | clampi(o[kODr], 0, 15));
            p.add(0x80 + off, (clampi(o[kOSl], 0, 15) << 4) | clampi(o[kORr], 0, 15));
            p.add(0xE0 + off, waveOf(o[kOWave]));
        }
        p.add(0xC0, 0x30 | (clampi(s.oplFb, 0, 7) << 1) | kOplCnt[mode][0]);   // bits 4 and 5: left and right on
        if (p.four && opl3) p.add(0xC3, 0x30 | kOplCnt[mode][1]);
        if (p.chip == kYmOpl || p.chip == kYmOpl2) vrange(9);
        else if (p.four) vm({ 0, 1, 2, 9, 10, 11 });
        else vrange(18);
        p.tlMax = 63;
        p.gain = p.chip == kNkOpl3 ? 8.0 : detail::kYmLevel[p.chip - kYmOpl] ;
    }
    else if (p.fam == kFamOpll)
    {
        const int inst = clampi(s.opllInst, 0, 15);
        const int(*o)[kOplFields] = s.opl;
        auto f = [&](int k, int fld, int hi) { return clampi(o[k][fld], 0, hi); };
        p.add(0, (f(0, kOAm, 1) << 7) | (f(0, kOVib, 1) << 6) | (f(0, kOSus, 1) << 5) | (f(0, kOKsr, 1) << 4) | f(0, kOMul, 15));
        p.add(1, (f(1, kOAm, 1) << 7) | (f(1, kOVib, 1) << 6) | (f(1, kOSus, 1) << 5) | (f(1, kOKsr, 1) << 4) | f(1, kOMul, 15));
        p.add(2, (f(0, kOKsl, 3) << 6) | f(0, kOTl, 63));
        p.add(3, (f(1, kOKsl, 3) << 6) | ((f(1, kOWave, 7) == 1 ? 1 : 0) << 4) | ((f(0, kOWave, 7) == 1 ? 1 : 0) << 3) | clampi(s.oplFb, 0, 7));
        p.add(4, (f(0, kOAr, 15) << 4) | f(0, kODr, 15)); p.add(5, (f(1, kOAr, 15) << 4) | f(1, kODr, 15));
        p.add(6, (f(0, kOSl, 15) << 4) | f(0, kORr, 15)); p.add(7, (f(1, kOSl, 15) << 4) | f(1, kORr, 15));
        const int vol = inst ? 0 : std::min(15, (int)std::lround(f(1, kOTl, 63) / 4.0));
        p.add(0x30, (inst << 4) | vol, 2);
        vrange(9); p.gain = detail::kYmLevel[3] * 1.5; p.nc = 1;   // (the ROM voices are quiet)
    }
    else if (p.fam == kFamOpn)
    {
        const int alg = clampi(s.opnAlg, 0, 7); p.nc = kCarriers[alg]; p.tlMax = 127;
        const int ymIdx = p.chip - kYmOpl;
        const bool opn = p.chip == kYmOpn, nk = p.chip == kNkOpn2;
        const int ch = p.chip == kYmOpnb ? 1 : 0; p.tch = ch;
        const int lfo = clampi(s.opnLfo, 0, 8);
        if (!opn) p.add(0x22, lfo ? 0x08 | (lfo - 1) : 0);
        for (int k = 0; k < 4; ++k)
        {
            const int* o = s.opn[k]; const int off = kOpnOff[k] + ch, dt = clampi(o[kNDt], -3, 3), ssg = clampi(o[kNSsg], 0, 8);
            p.add(0x30 + off, ((dt < 0 ? 4 - dt : dt) << 4) | clampi(o[kNMul], 0, 15));
            p.add(0x40 + off, clampi(o[kNTl], 0, 127), opnCarrier(alg, k) ? 1 : 0);
            p.add(0x50 + off, (clampi(o[kNKs], 0, 3) << 6) | clampi(o[kNAr], 0, 31));
            p.add(0x60 + off, (clampi(o[kNAm], 0, 1) << 7) | clampi(o[kND1r], 0, 31));
            p.add(0x70 + off, clampi(o[kND2r], 0, 31));
            p.add(0x80 + off, (clampi(o[kND1l], 0, 15) << 4) | clampi(o[kNRr], 0, 15));
            p.add(0x90 + off, ssg ? 0x08 | (ssg - 1) : 0);
        }
        p.add(0xB0 + ch, (clampi(s.opnFb, 0, 7) << 3) | alg);
        if (!opn) p.add(0xB4 + ch, 0xC0 | (clampi(s.opnAms, 0, 3) << 4) | clampi(s.opnFms, 0, 7));   // left + right on
        if (p.chip == kYmOpn) vrange(3); else if (p.chip == kYmOpnb) vm({ 1, 2, 4, 5 }); else vrange(6);
        p.gain = nk ? 0.9 * (32768.0 / 768.0) : detail::kYmLevel[ymIdx];
    }
    else
    {
        const int alg = clampi(s.opmAlg, 0, 7); p.nc = kCarriers[alg]; p.tlMax = 127; p.opz = p.chip == kYmOpz;
        const int ch = 7; p.tch = ch;   // the noise generator replaces this channel's operator 4
        if (p.opz)
        {
            p.add(ch, 0);   // channel volume first
            for (int k = 0; k < 4; ++k) p.add(0x40 + kOpmOff[k] + ch, 0x80 | (clampi(s.opm[k][kMWave], 0, 7) << 4));   // the waves BEFORE the operators (ymfm treats them as loading a preset)
        }
        p.add(0x0F, (clampi(s.opmNoi, 0, 1) << 7) | clampi(s.opmNfq, 0, 31));
        p.add(0x18, clampi(s.opmLfr, 0, 255));
        p.add(0x19, clampi(s.opmAmd, 0, 127));
        p.add(0x19, 0x80 | clampi(s.opmPmd, 0, 127));
        p.add(0x1B, clampi(s.opmLfw, 0, 3));
        for (int k = 0; k < 4; ++k)
        {
            const int* o = s.opm[k]; const int off = kOpmOff[k] + ch, dt = clampi(o[kMDt1], -3, 3);
            p.add(0x40 + off, ((dt < 0 ? 4 - dt : dt) << 4) | clampi(o[kMMul], 0, 15));
            p.add(0x60 + off, clampi(o[kMTl], 0, 127), opnCarrier(alg, k) ? 1 : 0);
            p.add(0x80 + off, (clampi(o[kMKs], 0, 3) << 6) | clampi(o[kMAr], 0, 31));
            p.add(0xA0 + off, (clampi(o[kMAm], 0, 1) << 7) | clampi(o[kMD1r], 0, 31));
            p.add(0xC0 + off, (clampi(o[kMDt2], 0, 3) << 6) | clampi(o[kMD2r], 0, 31));
            p.add(0xE0 + off, (clampi(o[kMD1l], 0, 15) << 4) | clampi(o[kMRr], 0, 15));
        }
        int a20 = 0xC0 | (clampi(s.opmFb, 0, 7) << 3) | alg;
        if (p.opz) a20 = 0x80 | (a20 & 0x3F);   // pan right is bit 7 (bit 6 is its key-on)
        p.alg = a20;
        p.add(0x20 + ch, a20);
        p.add(0x38 + ch, (clampi(s.opmPms, 0, 7) << 4) | clampi(s.opmAms, 0, 3));
        vrange(8);
        p.gain = p.chip == kNkOpm ? 0.9 * (32768.0 / 8176.0) : detail::kYmLevel[p.chip - kYmOpl];
    }
    p.gain /= std::sqrt((double)std::max(1, p.nc));
}

// ---- pitch ------------------------------------------------------------------------------------------------------------------
inline int oplFnum(double f, double rate, int bits, int sh)   // OPL / OPLL: f = fn * rate / 2^(sh - block); the smallest block that fits; block << 12 | fn
{
    f = std::min(12000.0, std::max(1.0, f));
    const int top = (1 << bits) - 1, b = detail::clampi((int)std::ceil(std::log2(f * (double)(1 << sh) / rate / top)), 0, 7);
    return (b << 12) | detail::clampi((int)std::lround(f * (double)(1 << (sh - b)) / rate), 1, top);
}
inline int opnFnum(double f, double rate)   // OPN family: f = fn * rate / 2^(21 - block), F-number 1..2047
{
    f = std::min(12000.0, std::max(1.0, f));
    const double x = f * 2097152.0 / rate; const int b = detail::clampi((int)std::ceil(std::log2(x / 2047.0)), 0, 7);
    return (b << 12) | detail::clampi((int)std::lround(x / (double)(1 << b)), 1, 2047);
}
inline int opmKc(double f)   // OPM: KC = octave << 4 | note code, KF = 1/64 semitone; kc << 8 | kf
{
    static const int note[12] = { 0, 1, 2, 4, 5, 6, 8, 9, 10, 12, 13, 14 };
    const int t = detail::clampi((int)std::lround((12.0 * std::log2(std::max(1.0, f) / 440.0) + 56.0) * 64.0), 0, 95 * 64 + 63), idx = t >> 6;
    return ((((idx / 12) << 4) | note[idx % 12]) << 8) | (t & 63);
}

// ---- the engine ----------------------------------------------------------------------------------------------------------
class Engine {
public:
    Engine()
    {
#ifndef PUMP_CHIP_NO_NUKED
        be[kNkOpl3] = std::unique_ptr<Backend>(new NukedBackend("opl3", 0));
        be[kNkOpn2] = std::unique_ptr<Backend>(new NukedBackend("opn2", 0));
        be[kNkOpm] = std::unique_ptr<Backend>(new NukedBackend("opm", 0));
#endif
        for (int c = kYmOpl; c < kNumChips; ++c) be[c] = makeYmfmBackend(c);
    }

    // not real-time: designs the resampler kernels for this rate (one per distinct chip rate)
    void prepare(double rate, int maxBlock)
    {
        sr = rate; reserve(maxBlock);
        for (int c = 0; c < kNumChips; ++c)
        {
            const double cr = chipInfo(c).rate;
            int same = -1;
            for (int d = 0; d < c; ++d) if (std::fabs(chipInfo(d).rate - cr) < 1e-6) { same = d; break; }
            if (same >= 0) { kern[c] = kern[same]; continue; }
            kernStore[c].assign((size_t)(kPhases + 1) * kTaps, 0.0f);
            designKernel(kernStore[c].data(), sr, cr);
            kern[c] = kernStore[c].data();
        }
        dcR = 1.0 - 2.0 * 3.14159265358979323846 * 40.0 / sr;
        configured = false; t = 0;
        if (haveSettings) applySettings(cur, true);
    }

    // On the audio thread, at a block's start: new settings. A different chip (or voice layout) starts the chip afresh; an edit inside a chip
    // rewrites only the registers that changed, on the voices that sound now (the others get the patch when they are next used).
    void setSettings(const Settings& s) { cur = s; haveSettings = true; applySettings(s, false); }

    void midi(uint8_t status, uint8_t d1, uint8_t d2)
    {
        if (!configured) return;
        const uint8_t st = status & 0xF0;
        if (st == 0x90 && d2 > 0) noteOn(d1, d2 / 127.0f);
        else if (st == 0x80 || (st == 0x90 && d2 == 0)) noteOff(d1);
        else if (st == 0xE0) { bendNow = (float)(((d2 << 7) | d1) - 8192) / 8192.0f; repitch(); }
        else if (st == 0xB0)
        {
            if (d1 == 64) { const bool on = d2 >= 64; if (sustain && !on) releaseSustained(); sustain = on; }
            else if (d1 == 123 || d1 == 120) allOff(d1 == 120);
        }
    }
    void process(float* l, float* r, int n, const pump::synth::Midi* ev, int nev)
    {
        if (n <= 0) return;
        if ((int)mono.size() < n) { for (int i = 0; i < n; ++i) l[i] = r[i] = 0.0f; return; }   // (prepared for fewer frames: never allocate here)
        int done = 0, e = 0;
        while (done < n)
        {
            while (e < nev && (int)ev[e].offset <= done) { midi(ev[e].status, ev[e].d1, ev[e].d2); ++e; }
            int upto = n;
            if (e < nev && (int)ev[e].offset < n) upto = (int)ev[e].offset;
            if (upto > done) { advance(mono.data(), done, upto); done = upto; }
        }
        const float g = outGain;
        for (int i = 0; i < n; ++i)
        {
            float y = mono[(size_t)i] * g;
            if (soft) { const float a = std::fabs(y); if (a > 0.75f) y = std::copysign(0.75f + 0.25f * std::tanh((a - 0.75f) * 4.0f), y); }
            l[i] = r[i] = y; outRing.push(y);
        }
    }
    void reserve(int maxBlock) { mono.assign((size_t)std::max(maxBlock, 64), 0.0f); }

    // ---- for the window and the tests ----
    Backend* backend(int id) { return be[id].get(); }
    bool chipOk() const { return configured && be[patch.chip] && be[patch.chip]->ok(); }
    int activeChip() const { return patch.chip; }
    int channels() const { return patch.nv; }
    int voicesNow() const { int k = 0; for (int v = 0; v < patch.nv; ++v) if (state[v] == 1) ++k; return k; }
    int releasingNow() const { int k = 0; for (int v = 0; v < patch.nv; ++v) if (state[v] == 2) ++k; return k; }
    int stolenCount() const { return steals; }
    bool noteLit(int n) const { return n >= 0 && n < 128 && lit[n].load(std::memory_order_relaxed) > 0; }
    int voiceState(int v) const { return v >= 0 && v < patch.nv ? state[v] : 0; }
    int voiceNote(int v) const { return v >= 0 && v < patch.nv ? note[v] : -1; }
    int voiceChannel(int v) const { return v >= 0 && v < patch.nv ? patch.vmap[v] : -1; }
    const Patch& currentPatch() const { return patch; }
    long long timeNow() const { return t; }
    pump::ScopeRing outRing { 1 << 14 };

private:
    std::unique_ptr<Backend> be[kNumChips];
    std::vector<float> kernStore[kNumChips]; const float* kern[kNumChips] = {};
    std::vector<float> mono;
    Resampler rs;
    double sr = 48000.0, dcR = 0.999;
    Settings cur; bool haveSettings = false, configured = false;
    Patch patch, old; bool haveOld = false;
    int ver = 0, steals = 0;
    long long t = 0, seq = 0;
    float outGain = 1.0f, bendNow = 0.0f; int soft = 1;
    float dcx = 0, dcy = 0; bool first = true;
    // voices
    int state[kMaxVoices] = {};           // 0 free, 1 held, 2 releasing
    int note[kMaxVoices] = {}, vver[kMaxVoices] = {}, vpk[kMaxVoices] = {}, vatt[kMaxVoices] = {};
    long long t0[kMaxVoices] = {}, tr[kMaxVoices] = {}, pendAt[kMaxVoices] = {};
    double vf[kMaxVoices] = {}; bool susd[kMaxVoices] = {};
    bool sustain = false;
    std::atomic<uint8_t> lit[128] = {};
    int dacMode = 0, appliedDac = -1;
    float velSens = 0.5f; int octave = 0; float tuneCents = 0, bendRange = 2;

    static int rawDac(int chip, int param)   // the backend's mode number
    {
        if (chip == kNkOpn2) return param == 0 ? 0 : (param == 1 ? 2 : 1);   // YM2612, Clean, YM3438
        return param == 1 ? 1 : 0;
    }
    void w(int reg, int v) { be[patch.chip]->write((uint32_t)reg, (uint32_t)v); }
    void flushChip() { if (patch.flush) be[patch.chip]->flush(); }

    // ---- registers of channel c from the template ----
    int remap(int reg, int c) const   // -1: a global register
    {
        switch (patch.fam)
        {
        case kFamOpl:
        {
            if (reg == 0x105 || reg == 0x104 || reg == 0xBD || reg == 0x01) return -1;
            static const int slot9[9] = { 0, 1, 2, 8, 9, 10, 16, 17, 18 };
            const int cc = c % 9, port = c >= 9 ? 0x100 : 0, lo = reg & 0xFF;
            return lo >= 0xC0 && lo <= 0xC8 ? reg + cc + port : reg + slot9[cc] + port;
        }
        case kFamOpll: return reg < 8 ? -1 : reg + c;
        case kFamOpn: if (reg == 0x22) return -1; return reg - patch.tch + (c % 3) + (c >= 3 ? 0x100 : 0);
        default: if (reg == 0x0F || reg == 0x18 || reg == 0x19 || reg == 0x1B) return -1; return reg - patch.tch + c;
        }
    }
    uint8_t gReg[16][2] = {};
    void writeGlobals(bool force)
    {
        // a global register is written when its value changed since the last time (or after a reset)
        for (int i = 0; i < patch.n; ++i)
        {
            const Reg& q = patch.r[i];
            if (remap(q.reg, 0) != -1) continue;
            int val = q.val;
            if (patch.fam == kFamOpl && q.reg == 0x104) val = patch.four ? 0x3F : 0;
            if (!force && haveOld && i < old.n && old.r[i].reg == q.reg && old.r[i].val == q.val && old.chip == patch.chip && old.four == patch.four) continue;
            w(q.reg, val);
        }
    }
    int attAdjust(const Reg& q, int att) const   // the register value with the velocity attenuation on carriers
    {
        if (q.kind == 1) { const int tl = (q.val & patch.tlMax) + att; const int hiBits = q.val & ~patch.tlMax; return hiBits | std::min(patch.tlMax, tl); }
        if (q.kind == 2) { const int vol = (q.val & 15) + (att + 2) / 4; return (q.val & 0xF0) | std::min(15, vol); }
        return q.val;
    }
    void patchVoice(int v, bool diff)
    {
        const int c = patch.vmap[v];
        const bool d = diff && haveOld && old.n == patch.n && !patch.opz;
        for (int i = 0; i < patch.n; ++i)
        {
            const Reg& q = patch.r[i];
            const int r = remap(q.reg, c); if (r < 0) continue;
            if (d && old.r[i].reg == q.reg && old.r[i].val == q.val) continue;
            int val = attAdjust(q, vatt[v]);
            if (patch.opz && (r & 0xF8) == 0x20)
            {   // OPZ: this register also carries the channel's key bit (6), and the core only acts on it for the channel register 0x08 selects.
                // Keep the bit as the voice really is: set for a held note whose key-on has happened, clear for idle or pending ones.
                if (state[v] == 1 && pendAt[v] < 0) val |= 0x40; else val &= ~0x40;
                w(0x08, c);
            }
            w(r, val);
        }
        vver[v] = ver;
    }
    // ---- pitch and key ----
    void wPitch(int v, double f, int kb)
    {
        const int c = patch.vmap[v];
        switch (patch.fam)
        {
        case kFamOpl: { const int p = oplFnum(f, patch.rate, 10, 20), b = p >> 12, fn = p & 4095, cc = c % 9, port = c >= 9 ? 0x100 : 0, hi = (kb << 5) | (b << 2) | (fn >> 8);
            w(0xA0 + cc + port, fn & 255); w(0xB0 + cc + port, hi); if (patch.four && patch.ymfm) w(0xB3 + cc + port, hi); vpk[v] = p; break; }
        case kFamOpll: { const int p = oplFnum(f, patch.rate, 9, 19), b = p >> 12, fn = p & 4095;
            w(0x10 + c, fn & 255); w(0x20 + c, (kb << 4) | (b << 1) | (fn >> 8)); vpk[v] = p; break; }
        case kFamOpn: { const int p = opnFnum(f, patch.rate), b = p >> 12, fn = p & 4095, cc = c % 3, port = c >= 3 ? 0x100 : 0;
            w(0xA4 + cc + port, (b << 3) | (fn >> 8)); w(0xA0 + cc + port, fn & 255); vpk[v] = p; break; }
        default: { const int p = opmKc(f); w(0x28 + c, p >> 8); w(0x30 + c, ((p & 255) << 2) | (patch.opz ? 1 : 0)); vpk[v] = p; }
        }
    }
    void wKey(int v, int on)
    {
        const int c = patch.vmap[v];
        if (patch.fam == kFamOpn) w(0x28, (on ? 0xF0 : 0) | (c % 3) | (c >= 3 ? 4 : 0));
        else if (patch.fam == kFamOpm)
        {
            if (patch.opz) { w(0x08, c); w(0x20 + c, on ? (patch.alg | 0x40) : patch.alg); }   // the core acts on 0x20+c only while 0x08 selects c: select it for key-off too
            else w(0x08, (on ? 0x78 : 0) | c);
        }
    }
    void keyOff(int v) { if (patch.fam == kFamOpl || patch.fam == kFamOpll) wPitch(v, vf[v], 0); else wKey(v, 0); }
    void keyOn(int v) { wPitch(v, vf[v], 1); if (patch.fam != kFamOpl && patch.fam != kFamOpll) wKey(v, 1); }

    double freqOf(int n) const { return 440.0 * std::exp2((n + octave * 12 + tuneCents / 100.0 + bendNow * bendRange - 69.0) / 12.0); }

    // ---- configuration ----
    void applySettings(const Settings& s0, bool forceHard)
    {
        if (!kern[0]) return;   // not prepared
        Settings s = s0;
#ifdef PUMP_CHIP_NO_NUKED
        s.chip = s.chip == kNkOpl3 ? (int)kYmOpl3 : s.chip == kNkOpn2 ? (int)kYmOpn2 : s.chip == kNkOpm ? (int)kYmOpm : s.chip;
        if (s.chip == kYmOpn2) s.dac = std::min(s.dac, 1);
#endif
        Patch np; buildPatch(s, np);
        octave = s.octave; tuneCents = s.tune; bendRange = s.bend; velSens = s.velocity; soft = s.soft;
        outGain = (float)(std::pow(10.0, (s.volumeDb + kTrimDb) / 20.0) * np.gain * 0.5);   // 0.5: the mean of left and right
        const bool hard = forceHard || !configured || np.sig() != patch.sig();
        old = patch; haveOld = configured && !hard;
        patch = np;
        const int want = rawDac(patch.chip, s.dac);
        if (hard)
        {
            Backend& b = *be[patch.chip];
            b.reset(); b.dac(want); appliedDac = want;
            rs.setKernel(kern[patch.chip]); rs.setStep(patch.rate / sr); rs.reset();
            for (int v = 0; v < kMaxVoices; ++v) { state[v] = 0; vver[v] = -1; vpk[v] = -1; pendAt[v] = -1; susd[v] = false; vatt[v] = 0; note[v] = -1; }
            sustain = false; steals = 0; first = true; dcx = dcy = 0.0f; refreshLit();
            configured = true; ++ver;
            writeGlobals(true);
            for (int v = 0; v < patch.nv; ++v) patchVoice(v, false);
            flushChip();
        }
        else
        {
            if (want != appliedDac) { be[patch.chip]->dac(want); appliedDac = want; }
            ++ver;
            writeGlobals(false);
            for (int v = 0; v < patch.nv; ++v) if (state[v] != 0) patchVoice(v, true);
            flushChip();
        }
    }

    // ---- voices ----
    int alloc()
    {
        for (int v = 0; v < patch.nv; ++v) if (state[v] == 0) return v;
        int best = -1; long long bt = (long long)1 << 62;
        for (int v = 0; v < patch.nv; ++v) if (state[v] == 2 && tr[v] < bt) { bt = tr[v]; best = v; }   // the one that has been releasing longest
        if (best >= 0) return best;
        for (int v = 0; v < patch.nv; ++v) if (t0[v] < bt) { bt = t0[v]; best = v; }                     // all held: the oldest note
        ++steals;
        return best;
    }
    void noteOn(int n, float vel)
    {
        int v = -1;
        for (int k = 0; k < patch.nv; ++k) if (state[k] == 1 && note[k] == n) { v = k; break; }   // the same key again: its own channel
        if (v < 0) v = alloc();
        if (v < 0) return;
        const bool sounding = state[v] != 0;
        const int att = (int)std::lround((1.0f - vel) * velSens * 40.0f);
        if (vver[v] != ver || att != vatt[v]) { vatt[v] = att; patchVoice(v, false); }
        if (sounding) keyOff(v);
        note[v] = n; state[v] = 1; t0[v] = ++seq; vf[v] = freqOf(n); susd[v] = false;
        refreshLit();
        if (sounding) pendAt[v] = t + 2;   // a key-off and a key-on with no chip time between them are one write: the key-on follows 2 frames later
        else { pendAt[v] = -1; keyOn(v); }
        flushChip();
    }
    void releaseVoice(int v)
    {
        if (pendAt[v] >= 0) { pendAt[v] = -1; state[v] = 2; tr[v] = t; refreshLit(); return; }   // its key-on never happened: the earlier note is already releasing
        keyOff(v); state[v] = 2; tr[v] = t; flushChip();
        refreshLit();
    }
    void refreshLit()   // the keys the window lights: the notes held now
    {
        uint8_t m[128] = {};
        for (int v = 0; v < patch.nv; ++v) if (state[v] == 1 && note[v] >= 0) m[note[v] & 127] = 1;
        for (int i = 0; i < 128; ++i) lit[i].store(m[i], std::memory_order_relaxed);
    }
    void noteOff(int n)
    {
        int v = -1; long long oldest = (long long)1 << 62;
        for (int k = 0; k < patch.nv; ++k) if (state[k] == 1 && note[k] == n && !susd[k] && t0[k] < oldest) { oldest = t0[k]; v = k; }
        if (v < 0) return;
        if (sustain) { susd[v] = true; return; }
        releaseVoice(v);
    }
    void releaseSustained() { for (int v = 0; v < patch.nv; ++v) if (state[v] == 1 && susd[v]) { susd[v] = false; releaseVoice(v); } }
    void allOff(bool hard)
    {
        for (int v = 0; v < patch.nv; ++v) if (state[v] == 1) { susd[v] = false; releaseVoice(v); }
        (void)hard;
    }
    void repitch()
    {
        for (int v = 0; v < patch.nv; ++v)
        {
            if (state[v] != 1 || pendAt[v] >= 0) continue;
            const double f = freqOf(note[v]); int p;
            switch (patch.fam) { case kFamOpl: p = oplFnum(f, patch.rate, 10, 20); break; case kFamOpll: p = oplFnum(f, patch.rate, 9, 19); break; case kFamOpn: p = opnFnum(f, patch.rate); break; default: p = opmKc(f); }
            vf[v] = f; if (p == vpk[v]) continue;
            wPitch(v, f, 1); flushChip();
        }
    }

    // ---- sound ----
    void advance(float* out, int a, int b)
    {
        while (a < b)
        {
            int e = b;
            for (int v = 0; v < patch.nv; ++v)
            {
                const long long p = pendAt[v]; if (p < 0) continue;
                if (p <= t) { pendAt[v] = -1; if (state[v] == 1) { keyOn(v); flushChip(); } }
                else if (t + (e - a) > p) e = a + (int)(p - t);
            }
            if (e <= a) e = std::min(b, a + 1);
            mix(out, a, e); t += e - a; a = e;
        }
    }
    void mix(float* out, int a, int b)
    {
        Backend& c = *be[patch.chip];
        const double R = dcR; float dx = dcx, dy = dcy;
        for (int i = a; i < b; ++i)
        {
            while (rs.pos >= 1.0) { float l, r; c.frame(&l, &r); rs.push(l, r); rs.pos -= 1.0; }
            float o[2]; rs.pull(o); rs.pos += rs.step;
            const float s = o[0] + o[1];
            if (first) { dx = s; first = false; }
            const float y = s - dx + (float)R * dy; dx = s; dy = y;
            out[i] = y;
        }
        dcx = dx; dcy = dy;
    }

public:
    static constexpr float kTrimDb = -10.5f;   // gain staging: VOLUME 0 dB is a typical patch at about -20 dBFS RMS
};

}} // namespace pump::chip
