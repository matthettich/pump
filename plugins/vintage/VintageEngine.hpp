// pump VINTAGE engine: a vintage sampler's converters. Framework-free.
//
// Core is a line-for-line port of the DSP class of Thunder Plus's `vsamp` effect, same constants, same order, so that for the
// same input, block sizes and values it matches the JavaScript to float rounding. Per channel:
//   DRIVE into the converter (the level of positive drive is taken off again at the end) -> the model's 2-pole
//   anti-alias low-pass (or none) -> converter clip (hard, or a soft tanh) -> sample and hold at the model's rate x
//   RATE (never above the host's), quantised to its bits (linear, or a µ-law style 8-bit curve) -> FILTER (0 raw, else
//   two 2-pole low-passes, 24 dB/oct) -> hiss and 60 Hz hum -> DC block -> MIX.
// Kept from the original on purpose, because they are part of how it sounds there:
//   - filters are redesigned only when model, rate or filter change, without clearing their state;
//   - one noise generator serves both channels and runs a whole L block, then a whole R block;
//   - the hum's phase advances on the left channel only and the right reads it where the left block ended, so on the
//     right the hum is a step per block (at Thunder Plus's 128 samples, a coarse 60 Hz staircase).
// So the noise and hum depend on the block size. Engine, the plugin's side, feeds Core at most 128 samples at a time (an
// AudioWorklet's block), and smooths DRIVE, MIX and OUTPUT once per block; with settled settings it is exactly Core.
#pragma once

#include "VintageParams.hpp"
#include <cmath>
#include <cstdint>

namespace pump { namespace vintage {

// The core's values, in Thunder Plus's units.
struct CoreParams {
    int model = 0;                 // 0..7 (kModels)
    double drive = 128.0;          // 0..255, 128 = 0 dB
    double filter = 120.0;         // 0..255 (truncated to an integer), 0 = raw
    double rate = 1.0;             // 0.25..1
    double noise = 70.0 / 255.0;   // 0..1
    double mix = 1.0;              // 0..1
};

class Core {
public:
    void prepare(double sampleRate) { *this = Core(); sr = sampleRate; }

    // a 2-pole low-pass (RBJ, Q 0.707)
    struct Coefs { double b0, b1, b2, a1, a2; };
    static Coefs lowPass(double cut, double sampleRate)
    {
        const double w = 2.0 * 3.141592653589793 * std::min(cut, sampleRate * 0.45) / sampleRate;
        const double al = std::sin(w) / (2.0 * 0.7071), c = std::cos(w), a0 = 1.0 + al;
        return { (1.0 - c) / 2.0 / a0, (1.0 - c) / a0, (1.0 - c) / 2.0 / a0, -2.0 * c / a0, (1.0 - al) / a0 };
    }
    // JavaScript's Math.round: halves go up
    static double roundHalfUp(double x) { const double r = std::floor(x); return x - r >= 0.5 ? r + 1.0 : r; }
    static double quantise(double x, int bits, bool companded)
    {
        const double q = std::ldexp(1.0, bits - 1);
        if (companded)
        {
            const double a = std::min(1.0, std::fabs(x)), y = std::log(1.0 + 255.0 * a) / std::log(256.0), z = roundHalfUp(y * q) / q;
            const double sg = x > 0.0 ? 1.0 : (x < 0.0 ? -1.0 : x);
            return sg * (std::pow(256.0, z) - 1.0) / 255.0;
        }
        return std::max(-q, std::min(q - 1.0, roundHalfUp(x * q))) / q;
    }

    // the rate the converter runs at (Hz), for these values at this host rate
    static double effectiveRate(int model, double rate, double sampleRate)
    {
        const Model& m = kModels[std::max(0, std::min(kNumModels - 1, model))];
        return std::min(sampleRate, m.rate * std::max(0.25, std::min(1.0, rate)));
    }

    // Stereo, in place.
    void process(float* L, float* R, int n, const CoreParams& p)
    {
        setup(p);
        const Model& M = *model;
        const double dr = std::pow(10.0, (p.drive - 128.0) / 128.0 * 0.6), comp = 1.0 / std::max(1.0, dr), mix = std::max(0.0, std::min(1.0, p.mix));
        const double hiss = M.hiss * p.noise * p.noise * 0.01, hum = M.hum * p.noise * 0.004, hw = 2.0 * 3.141592653589793 * 60.0 / sr;
        for (int ch = 0; ch < 2; ++ch)
        {
            float* B = ch ? R : L;
            Channel& C = c[ch];
            for (int i = 0; i < n; ++i)
            {
                const double x = B[i];
                double v = x * dr;
                if (hasAa) v = biquad(aa, C.a, v);
                v = M.softClip ? std::tanh(v * 1.2) / 1.2 * 1.05 : std::max(-1.0, std::min(1.0, v));
                C.ph += inc;
                if (C.ph >= 1.0) { C.ph -= std::floor(C.ph); C.h = quantise(v, M.bits, M.companded); }
                double y = C.h;
                if (hasOut) { y = biquad(out, C.b, y); y = biquad(out, C.b + 4, y); }
                if (hiss > 0.0 || hum > 0.0)
                {
                    uint32_t s = seed; s ^= s << 13; s ^= s >> 17; s ^= s << 5; seed = s;
                    y += ((double)s / 2147483648.0 - 1.0) * hiss;
                    if (ch == 0) hp += hw;
                    y += std::sin(hp) * hum;
                }
                C.dc += (y - C.dc) * 0.0005; y -= C.dc;
                B[i] = (float)(x * (1.0 - mix) + y * comp * mix);
            }
        }
        if (hp > 6.2832) hp -= 6.2832;
    }

private:
    struct Channel { double ph = 1.0, h = 0.0, a[4] = {}, b[8] = {}, dc = 0.0; };

    static double biquad(const Coefs& q, double* st, double x)
    {
        const double y = q.b0 * x + q.b1 * st[0] + q.b2 * st[1] - q.a1 * st[2] - q.a2 * st[3];
        st[1] = st[0]; st[0] = x; st[3] = st[2]; st[2] = y;
        return y;
    }
    void setup(const CoreParams& p)
    {
        const Model& M = kModels[std::max(0, std::min(kNumModels - 1, p.model))];
        const double r = effectiveRate(p.model, p.rate, sr);
        const int f = (int)std::max(0.0, std::min(255.0, p.filter));
        if (model != nullptr && p.model == keyModel && r == keyRate && f == keyFilter) return;
        keyModel = p.model; keyRate = r; keyFilter = f;
        model = &M; inc = r / sr;
        hasAa = M.antiAlias > 0.0;
        if (hasAa) aa = lowPass(M.antiAlias * r, sr);
        // FILTER 1..255: from just under the converter's Nyquist down 3.2 octaves
        hasOut = f != 0;
        if (hasOut) out = lowPass(r * 0.48 * std::pow(2.0, -(double)(f - 1) / 254.0 * 3.2), sr);
    }

    double sr = 48000.0;
    Channel c[2];
    const Model* model = nullptr;
    Coefs aa {}, out {};
    bool hasAa = false, hasOut = false;
    int keyModel = 0, keyFilter = 0;
    double keyRate = 0.0, inc = 1.0, hp = 0.0;
    uint32_t seed = 0x1234567u;
};

// The plugin's side of Core.
class Engine {
public:
    static constexpr int kBlock = 128;

    void prepare(double sampleRate, int /*maxBlock*/)
    {
        sr = sampleRate;
        ramp = std::max(1, (int)(0.020 * sr));
        core.prepare(sr);
        drive = set.drive; mix = set.mix; gain = gainTarget; left = 0;
    }
    void setSettings(const CoreParams& p, double outDb)
    {
        const double g = std::pow(10.0, outDb / 20.0);
        if (p.drive != set.drive || p.mix != set.mix || g != gainTarget) left = ramp;
        set = p;
        gainTarget = g;
    }
    int latency() const { return 0; }
    const CoreParams& settings() const { return set; }

    void process(float* L, float* R, int n)
    {
        for (int off = 0; off < n;)
        {
            const int m = std::min(kBlock, n - off);
            const double g0 = gain;
            if (left > 0)
            {
                const double t = std::min(1.0, (double)m / left);
                drive += (set.drive - drive) * t; mix += (set.mix - mix) * t; gain += (gainTarget - gain) * t;
                left -= m;
                if (left <= 0) { drive = set.drive; mix = set.mix; gain = gainTarget; left = 0; }
            }
            CoreParams p = set;
            p.drive = drive; p.mix = mix;
            core.process(L + off, R + off, m, p);
            if (g0 != 1.0 || gain != 1.0)
                for (int i = 0; i < m; ++i)
                {
                    const float k = (float)(g0 + (gain - g0) * (i + 1) / m);
                    L[off + i] *= k; R[off + i] *= k;
                }
            off += m;
        }
    }

private:
    Core core;
    CoreParams set;
    double sr = 48000.0, drive = 128.0, mix = 1.0, gain = 1.0, gainTarget = 1.0;
    int ramp = 960, left = 0;
};

}} // namespace pump::vintage
