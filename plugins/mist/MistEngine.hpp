// pump MIST engine: an immersive chorus layer. Framework-free.
//
//   1. The chorus: two input lines (left, right) are read by eight voices, each at its own delay (9..29 ms times the
//      SCALE), swept by a slow sine plus a smooth random drift (every voice at its own rate and phase, so no two
//      move together). DENSITY fades the voices in from two (a wide pair) to eight; SPREAD places them across the
//      stereo field. MOTION sets the rate and depth together (still .. seasick); with SYNC the voices' LFOs lock to
//      the host's song position and MOTION is the depth only.
//   2. Dispersion: six first-order all-pass stages swept by their own LFO (the phaser; their sum with the input
//      gives the notches) and four longer Schroeder all-passes at 1.7 .. 6.1 ms whose delays drift (the chirpy
//      smear). DISPERSE raises both. RESONANCE feeds the result back to the chorus lines (negative inverts), so the
//      voices and the phaser regenerate into swirling, resonant phasing.
//   3. The network: two diffusing all-passes and an eight-line feedback delay network (a Hadamard matrix; line
//      lengths 23 .. 84 ms times the SCALE, each one modulated by its own sine and drift, so the reverb blurs into
//      the chorus). DECAY sets the time to -60 dB (a loop gain per line from its length) with a one-pole loop
//      damping that TONE darkens or opens; the input is scaled by the loop's loss so the level stays the same at any
//      DECAY. At the top of the range (INF) the time is 10 minutes, and FREEZE closes the input and holds the loop at
//      unity. A soft limit inside the loops bounds everything whatever the settings.
//   4. The wet signal takes a tilt (TONE) and a high-pass (LOW CUT), and MIX blends it with the dry signal (dry stays
//      at full level up to 50 %, the wet reaches full level at 50 %; 0 passes the dry exactly).
//
// SCALE glides over a quarter of a second, so the delays slide like tape instead of jumping. Everything the control
// tick works out (gains, coefficients, delays) is ramped per sample to the next tick, so a moving knob, a preset
// change or FREEZE never steps the signal; with SYNC a jump of the song position (a loop, a locate) is caught up over
// about a tenth of a second instead of at once. Latency 0.
#pragma once

#include "dsp/Fx.hpp"
#include "dsp/Tempo.hpp"
#include "MistParams.hpp"
#include <atomic>

namespace pump { namespace mist {

struct Settings {
    double decay = 4.0, density = 60.0, spread = 75.0, scale = 45.0, motion = 35.0;
    bool sync = false;
    int division = kNote1;
    double disperse = 35.0, resonance = 0.0, tone = 0.0, lowCut = 80.0, mix = 40.0, outDb = 0.0;
    bool freeze = false;
};

constexpr double kPanGain = 1.41421356;   // a centred voice is at unity in each channel
constexpr int kVoices = 8, kLines = 8, kPhaserStages = 6, kDispAp = 4, kDiffAp = 2;

// bounded loops: linear below 1, then an asymptote at 2 (slope 1 at the knee)
inline double softLim(double x)
{
    const double a = std::fabs(x);
    if (a <= 1.0) return x;
    const double u = a - 1.0;
    return std::copysign(1.0 + u / (1.0 + u), x);
}
inline float flushF(float x) { return std::fabs(x) < 1e-24f ? 0.0f : x; }
inline double wrap05(double d) { return d - std::floor(d + 0.5); }
inline double apCoef(double f, double sr) { const double t = std::tan(kPi * clampv(f, 10.0, 0.45 * sr) / sr); return (t - 1.0) / (t + 1.0); }

// the voices' and lines' base delays in ms (at SCALE factor 1) and the voices' placement (-1 .. 1)
static const double kVoiceMs[kVoices] = { 9.0, 13.7, 18.9, 24.3, 11.3, 16.2, 21.5, 29.0 };
static const double kVoicePan[kVoices] = { -1.0, 1.0, -0.5, 0.5, -0.8, 0.8, -0.25, 0.25 };
static const double kLineMs[kLines] = { 23.1, 29.7, 37.3, 43.9, 53.1, 61.7, 71.3, 83.9 };
static const double kDispMs[kDispAp] = { 1.7, 2.9, 4.3, 6.1 };
static const double kDiffMs[2][kDiffAp] = { { 4.1, 6.7 }, { 4.7, 7.3 } };
static const double kPhaserRatio[kPhaserStages] = { 0.35, 0.6, 1.0, 1.7, 2.9, 5.0 };

// the network size factor for a SCALE of 0..1: 0.15 (tight, tape-like) .. 3 (huge)
inline double scaleFactor(double s01) { return 0.15 * std::pow(20.0, clampv(s01, 0.0, 1.0)); }
// the voices' scale: grows slower than the network's, so the chorus stays a chorus
inline double chorusFactor(double f) { return std::pow(f, 0.6); }
// time to -60 dB for the DECAY parameter (INF = 10 minutes)
inline double decaySeconds(double d) { return decayIsInf(d) ? 600.0 : clampv(d, (double)kDecayMin, (double)kDecayMax); }
// the modulation: rate (Hz) and depth (0..1) for MOTION 0..1
inline double motionRate(double m) { return 0.03 * std::pow(80.0, std::pow(clampv(m, 0.0, 1.0), 1.2)); }
inline double motionDepth(double m) { return std::pow(clampv(m, 0.0, 1.0), 1.4); }
// the longest voice delay in ms at the largest settings, and the network's
constexpr double kVoiceBufMs = 130.0, kLineBufMs = 330.0;

class Engine {
public:
    static constexpr int kChunk = 256;
    static constexpr int kCtl = 16;

    // a control-rate value, ramped per sample: to() at a control tick, next() once per sample (arrives after kCtl)
    struct Ramp {
        double v = 0.0, inc = 0.0;
        inline void to(double t, bool snap) { if (snap) { v = t; inc = 0.0; } else inc = (t - v) * (1.0 / kCtl); }
        inline double next() { v += inc; return v; }
    };

    void prepare(double sampleRate, int /*maxBlock*/)
    {
        sr = clampv(sampleRate, 8000.0, 384000.0);
        for (int ch = 0; ch < 2; ++ch)
        {
            vline[ch].setMax((int)(kVoiceBufMs * 0.001 * sr));
            for (int k = 0; k < kDispAp; ++k) disp[ch][k].setMax((int)(0.012 * sr));
            for (int k = 0; k < kDiffAp; ++k) diff[ch][k].setMax((int)(0.014 * sr));
        }
        for (auto& l : fline) l.setMax((int)(kLineBufMs * 0.001 * sr));
        const int ramp = std::max(1, (int)(0.030 * sr));
        for (LinearSmoother* s : { &densityS, &spreadS, &motionS, &disperseS, &resonanceS, &toneS, &mixS, &outS, &freezeS })
            s->setRamp(ramp);
        decayS.setRamp(std::max(1, (int)(0.080 * sr)));
        lowS.setRamp(ramp);
        scaleGlide.setTime(0.25, sr / kCtl);
        seedState();
        snapSmoothers();
        scaleGlide.reset(scaleFactor(set.scale * 0.01));
        clearState();
        controlTick(true);
    }

    void setSettings(const Settings& s)
    {
        set = s;
        set.division = clampv(s.division, 0, kNumNotes - 1);
        set.decay = clampv(s.decay, (double)kDecayMin, (double)kDecayMax);
        set.density = clampv(s.density, 0.0, 100.0);
        set.spread = clampv(s.spread, 0.0, 100.0);
        set.scale = clampv(s.scale, 0.0, 100.0);
        set.motion = clampv(s.motion, 0.0, 100.0);
        set.disperse = clampv(s.disperse, 0.0, 100.0);
        set.resonance = clampv(s.resonance, -95.0, 95.0);
        set.tone = clampv(s.tone, -100.0, 100.0);
        set.lowCut = clampv(s.lowCut, (double)kLowCutOff, 1000.0);
        set.mix = clampv(s.mix, 0.0, 100.0);
        set.outDb = clampv(s.outDb, -24.0, 24.0);
        if (!std::isfinite(set.decay + set.density + set.spread + set.scale + set.motion + set.disperse + set.resonance +
                           set.tone + set.lowCut + set.mix + set.outDb))
            set = Settings();
    }
    void setTransport(const Transport& t) { tr = t; trElapsed = 0.0; }
    int latency() const { return 0; }

    void process(float* L, float* R, int n)
    {
        for (int off = 0; off < n; off += kChunk) processChunk(L + off, R + off, std::min(kChunk, n - off));
    }

    // ---- feeds for the window (relaxed atomics, written once per chunk) ----
    struct Viz {
        std::atomic<float> voiceMs[kVoices], voiceMod[kVoices], voiceLevel[kVoices], voicePan[kVoices];
        std::atomic<float> lineMs[kLines], lineMod[kLines];
        std::atomic<float> send { 0.0f }, wet { 0.0f }, rate { 0.0f }, depthMs { 0.0f }, t60 { 0.0f }, freeze { 0.0f };
        Viz() { for (int i = 0; i < kVoices; ++i) { voiceMs[i] = 0; voiceMod[i] = 0; voiceLevel[i] = 0; voicePan[i] = 0; }
                for (int i = 0; i < kLines; ++i) { lineMs[i] = 0; lineMod[i] = 0; } }
    } viz;

private:
    // smooth random value: a new target every period (jittered), cosine-interpolated; stepped once per control tick
    struct Drift {
        fx::Rng rng;
        double from = 0.0, to = 0.0, t = 1.0, step = 0.01;
        void seed(uint32_t s) { rng.seed(s); from = to = 0.0; t = 1.0; }
        inline double next(double perTick)
        {
            t += step;
            if (t >= 1.0) { t -= 1.0; from = to; to = rng.bi(); step = perTick * (0.7 + 0.6 * rng.uni()); if (step > 0.5) step = 0.5; }
            return from + (to - from) * (0.5 - 0.5 * std::cos(kPi * t));
        }
    };

    void seedState()
    {
        for (int i = 0; i < kVoices; ++i) { vdrift[i].seed(0x1000u + 77u * (uint32_t)i); vacc[i] = std::fmod(i * 0.381966, 1.0); }
        for (int i = 0; i < kLines; ++i) { ldrift[i].seed(0x2000u + 131u * (uint32_t)i); lacc[i] = std::fmod(i * 0.618034, 1.0); }
        for (int i = 0; i < 2; ++i) { pdrift[i].seed(0x3000u + 17u * (uint32_t)i); }
        for (int i = 0; i < kDispAp; ++i) ddrift[i].seed(0x4000u + 29u * (uint32_t)i);
        pacc = 0.0; master = 0.0;
    }
    void snapSmoothers()
    {
        decayS.reset(std::log(decaySeconds(set.decay)));
        densityS.reset(set.density * 0.01); spreadS.reset(set.spread * 0.01); motionS.reset(set.motion * 0.01);
        disperseS.reset(set.disperse * 0.01); resonanceS.reset(set.resonance * 0.01); toneS.reset(set.tone * 0.01);
        lowS.reset(std::log(set.lowCut)); mixS.reset(set.mix * 0.01); outS.reset(dbToGain(set.outDb));
        freezeS.reset(set.freeze ? 1.0 : 0.0);
        sDecay = decayS.current(); sDensity = densityS.current(); sSpread = spreadS.current(); sMotion = motionS.current();
        sDisperse = disperseS.current(); sRes = resonanceS.current(); sTone = toneS.current(); sLow = lowS.current();
        sMix = mixS.current(); sOut = outS.current(); sFreeze = freezeS.current();
    }
    void clearState()
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            vline[ch].clear();
            for (auto& a : disp[ch]) a.clear();
            for (auto& a : diff[ch]) a.clear();
            for (auto& s : pst[ch]) s = 0.0;
            fbState[ch] = 0.0;
            tiltF[ch].reset(); hpF[ch].reset(); dcIn[ch].reset(); dcIn[ch].set(10.0, sr);
        }
        for (auto& l : fline) l.clear();
        for (auto& s : lpS) s = 0.0;
        for (auto& v : vD) v = 0.0;
    }

    // ---- control rate: every kCtl samples, from the smoothed values ----
    void controlTick(bool snap = false)
    {
        const double f = snap ? scaleGlide.y : scaleGlide.next(scaleFactor(set.scale * 0.01));
        const double cs = chorusFactor(f);
        const double m = sMotion;
        const double depth = motionDepth(m);
        const double bpm = clampv(tr.bpm, 20.0, 999.0);
        double rateHz;
        if (set.sync) rateHz = bpm / 60.0 / noteQuarters(set.division);
        else rateHz = motionRate(m);
        rateHz = clampv(rateHz, 0.0005, 50.0);
        trElapsed += kCtl;
        const double dtTick = (double)kCtl / sr;
        const double inc = rateHz * dtTick;
        const double perTick = std::min(0.4, 0.45 * rateHz * dtTick);   // the random drift: about half the LFO's rate

        if (set.sync)
        {
            master += inc;
            if (tr.playing && tr.valid && std::isfinite(tr.ppq) && std::fabs(tr.ppq) < 1e9)
            {
                const double q = noteQuarters(set.division);
                const double want = (tr.ppq + trElapsed * bpm / (60.0 * sr)) / q;   // the block-start position, advanced by what has been rendered since
                const double d = wrap05(want - master);
                master += std::fabs(d) > 0.05 ? d : 0.1 * d;   // a jump (loop, locate) snaps, a small drift glides
            }
            master -= std::floor(master);
        }
        // LFO phases: free (each its own rate) or following the locked master
        const double follow = 1.0 - std::exp(-dtTick / 0.1);   // the catch-up after a jump of the song position: about 100 ms
        auto adv = [&](double& acc, double off, double ratio) {
            if (set.sync) acc += inc + follow * wrap05(master + off - acc);
            else acc += inc * ratio;
            acc -= std::floor(acc);
        };

        // the voices
        const double nAct = 2.0 + 6.0 * sDensity;
        double lvSum2 = 0.0, lvAbs = 0.0;
        double lv[kVoices];
        for (int v = 0; v < kVoices; ++v) { lv[v] = clampv(nAct - v, 0.0, 1.0); lvSum2 += lv[v] * lv[v]; }
        const double norm = 1.0 / std::sqrt(std::max(lvSum2, 1e-6));
        const double ampBase = (0.08 + 5.2 * depth) * std::sqrt(std::min(1.0, cs));
        double gsumL = 0.0, gsumR = 0.0;
        for (int v = 0; v < kVoices; ++v)
        {
            adv(vacc[v], std::fmod(v * 0.381966, 1.0), 1.0 + 0.137 * v);
            const double mod = 0.72 * std::sin(kTwoPi * vacc[v]) + 0.28 * vdrift[v].next(perTick);
            const double baseMs = kVoiceMs[v] * cs;
            const double ampMs = std::min(ampBase, 0.8 * baseMs);
            const double dMs = baseMs + ampMs * mod;
            const double dSamp = std::max(2.0, dMs * 0.001 * sr);
            vInc[v] = (dSamp - vD[v]) / kCtl;
            vTarget[v] = dSamp;
            const double p = sSpread * kVoicePan[v];
            const double th = (p + 1.0) * kPi * 0.25;
            const double g = lv[v] * norm;
            const double vl = g * kPanGain * std::cos(th), vr = g * kPanGain * std::sin(th);
            gl[v].to(vl, snap); gr[v].to(vr, snap);
            gsumL += std::fabs(vl); gsumR += std::fabs(vr);
            lvAbs += lv[v];
            viz.voiceMs[v].store((float)dMs, std::memory_order_relaxed);
            viz.voiceMod[v].store((float)mod, std::memory_order_relaxed);
            viz.voiceLevel[v].store((float)lv[v], std::memory_order_relaxed);
            viz.voicePan[v].store((float)p, std::memory_order_relaxed);
        }
        fbGain.to(sRes / std::max(1.0, std::max(gsumL, gsumR)), snap);
        (void)lvAbs;

        // dispersion
        adv(pacc, 0.0, 1.0);
        const double dd = sDisperse;
        const double sweepOct = 0.15 + 1.6 * depth;
        const double pd[2] = { pdrift[0].next(perTick), pdrift[1].next(perTick) };
        for (int ch = 0; ch < 2; ++ch)
        {
            const double ph = pacc + (ch ? 0.5 * sSpread : 0.0);
            const double lfo = 0.75 * std::sin(kTwoPi * ph) + 0.25 * (pd[0] + sSpread * (pd[ch] - pd[0]));
            const double fc = 700.0 * std::pow(2.0, sweepOct * lfo);
            for (int k = 0; k < kPhaserStages; ++k) pa[ch][k].to(apCoef(fc * kPhaserRatio[k], sr), snap);
        }
        phAmt.to(0.5 * std::min(1.0, dd * 2.0), snap);
        dispMix.to(clampv(dd * 4.0, 0.0, 1.0), snap);
        dispG.to(0.72 * dd, snap);
        for (int k = 0; k < kDispAp; ++k)
        {
            const double dm = ddrift[k].next(perTick);
            for (int ch = 0; ch < 2; ++ch)
                dispDelay[ch][k].to(kDispMs[k] * (ch ? 1.0 + 0.13 * sSpread : 1.0) * (1.0 + 0.04 * dm) * 0.001 * sr, snap);
        }
        const double dens = sDensity;
        diffG.to(0.25 + 0.4 * dens, snap);
        for (int ch = 0; ch < 2; ++ch)
            for (int k = 0; k < kDiffAp; ++k) diffDelay[ch][k].to((kDiffMs[0][k] + (ch ? sSpread * (kDiffMs[1][k] - kDiffMs[0][k]) : 0.0)) * (0.6 + 0.8 * std::min(1.0, f)) * 0.001 * sr, snap);

        // the network
        const double t60 = std::exp(sDecay);
        const double frz = sFreeze;
        const double ampL0 = (0.05 + 3.2 * depth) * std::sqrt(std::min(1.0, f));
        double gAvg2 = 0.0;
        for (int j = 0; j < kLines; ++j)
        {
            adv(lacc[j], std::fmod(j * 0.618034, 1.0), 0.83 + 0.11 * j);
            const double mod = 0.72 * std::sin(kTwoPi * lacc[j]) + 0.28 * ldrift[j].next(perTick);
            const double baseMs = kLineMs[j] * f;
            const double ampMs = std::min(ampL0, 0.15 * baseMs);
            const double dMs = baseMs + ampMs * mod;
            const double dSamp = std::max(4.0, dMs * 0.001 * sr);
            fInc[j] = (dSamp - fD[j]) / kCtl;
            const double g = std::exp(-6.907755 * baseMs * 0.001 / t60);
            gLine[j].to(g + frz * (1.0 - g), snap);
            gAvg2 += g * g;
            viz.lineMs[j].store((float)dMs, std::memory_order_relaxed);
            viz.lineMod[j].store((float)mod, std::memory_order_relaxed);
        }
        gAvg2 /= kLines;
        // the loop's damping: a one-pole low-pass, 1.8 kHz (dark) .. 7.5 kHz .. 18 kHz (bright); open when frozen
        const double tone = sTone;
        const double fcLoop = std::min(0.45 * sr, 7500.0 * std::pow(tone >= 0.0 ? 2.4 : 4.2, tone));
        const double cl = 1.0 - std::exp(-kTwoPi * fcLoop / sr);
        loopC.to(cl + frz * (1.0 - cl), snap);
        inGain.to(std::sqrt(std::max(1.0 - gAvg2, 1e-4)) * (1.0 - frz), snap);
        const double pos = clampv(std::log(t60 / (double)kDecayMin) / std::log(1200.0), 0.0, 1.0);
        double snd = clampv(pos * 2.5, 0.0, 1.0);
        snd += frz * (1.0 - snd);
        send.to(snd, snap);
        chorusW.to((1.0 - 0.4 * snd) * (1.0 - frz), snap);
        sigma.to(sSpread, snap);
        outNorm.to(kFdnTrim * 0.35355339 / std::sqrt(1.0 + sSpread * sSpread), snap);

        // the wet tone: a tilt around 1.2 kHz of +-7.5 dB, and the low cut (20 Hz is a DC blocker)
        const double gh = std::pow(10.0, tone * 7.5 / 20.0), gl2 = 1.0 / gh;
        tiltGl.to(gl2 - 1.0, snap); tiltGh.to(gh - 1.0, snap);
        const double lc = std::exp(sLow);
        for (int ch = 0; ch < 2; ++ch)
        {
            tiltF[ch].set(1200.0, 0.70710678, sr);
            hpF[ch].set(lc, 0.70710678, sr);
        }
        viz.send.store((float)snd, std::memory_order_relaxed);
        viz.rate.store((float)rateHz, std::memory_order_relaxed);
        viz.depthMs.store((float)ampBase, std::memory_order_relaxed);
        viz.t60.store((float)t60, std::memory_order_relaxed);
        viz.freeze.store((float)frz, std::memory_order_relaxed);
        if (snap) { for (int v = 0; v < kVoices; ++v) { vD[v] = vTarget[v]; vInc[v] = 0.0; } for (int j = 0; j < kLines; ++j) { fD[j] = std::max(4.0, kLineMs[j] * f * 0.001 * sr); fInc[j] = 0.0; } }
    }

    void processChunk(float* L, float* R, int n)
    {
        densityS.setTarget(set.density * 0.01); spreadS.setTarget(set.spread * 0.01); motionS.setTarget(set.motion * 0.01);
        disperseS.setTarget(set.disperse * 0.01); resonanceS.setTarget(set.resonance * 0.01);
        toneS.setTarget(set.tone * 0.01); decayS.setTarget(std::log(decaySeconds(set.decay)));
        lowS.setTarget(std::log(set.lowCut)); mixS.setTarget(set.mix * 0.01); outS.setTarget(dbToGain(set.outDb));
        freezeS.setTarget(set.freeze ? 1.0 : 0.0);

        const float sgn[kLines] = { 1, -1, 1, -1, 1, -1, 1, -1 };
        for (int i = 0; i < n; ++i)
        {
            sDecay = decayS.next(); sDensity = densityS.next(); sSpread = spreadS.next(); sMotion = motionS.next();
            sDisperse = disperseS.next(); sRes = resonanceS.next(); sTone = toneS.next(); sLow = lowS.next();
            sMix = mixS.next(); sOut = outS.next(); sFreeze = freezeS.next();
            if ((ctl++ & (kCtl - 1)) == 0) controlTick();

            const double x[2] = { L[i], R[i] };
            // ---- the chorus ----
            const double fbG = fbGain.next();
            for (int ch = 0; ch < 2; ++ch) vline[ch].push(flushF((float)(x[ch] + fbG * fbState[ch])));
            double c[2] = { 0.0, 0.0 };
            for (int v = 0; v < kVoices; ++v)
            {
                vD[v] += vInc[v];
                const float s = vline[v & 1].read(vD[v]);
                c[0] += (double)s * gl[v].next(); c[1] += (double)s * gr[v].next();
            }
            // ---- dispersion ----
            double x2[2];
            const double phA = phAmt.next(), dMix = dispMix.next();
            const float dG = (float)dispG.next(), fG = (float)diffG.next();
            for (int ch = 0; ch < 2; ++ch)
            {
                const double u = c[ch];
                double y = u;
                for (int k = 0; k < kPhaserStages; ++k) { const double a = pa[ch][k].next(); const double o = a * y + pst[ch][k]; pst[ch][k] = y - a * o; y = o; }
                const double x1 = u + phA * (y - u);
                double z = x1;
                for (int k = 0; k < kDispAp; ++k) z = (double)disp[ch][k].process((float)z, dispDelay[ch][k].next(), dG);
                x2[ch] = x1 + dMix * (z - x1);
            }
            for (int ch = 0; ch < 2; ++ch) fbState[ch] = softLim(x2[ch]);

            // ---- the network ----
            double dIn[2];
            for (int ch = 0; ch < 2; ++ch)
            {
                double v = x2[ch];
                for (int k = 0; k < kDiffAp; ++k) v = (double)diff[ch][k].process((float)v, diffDelay[ch][k].next(), fG);
                dIn[ch] = dcIn[ch].process(v);
            }
            const double inG = inGain.next(), sig = sigma.next(), lpC = loopC.next(), oN = outNorm.next();
            const double inM = 0.5 * (dIn[0] + dIn[1]) * inG, inS = 0.5 * (dIn[0] - dIn[1]) * inG * sig;
            float zv[kLines], zo[kLines];
            for (int j = 0; j < kLines; ++j)
            {
                fD[j] += fInc[j];
                const float z = fline[j].read(fD[j]);
                lpS[j] += lpC * ((double)z - lpS[j]);
                zv[j] = (float)(lpS[j] * gLine[j].next());
                zo[j] = zv[j];
            }
            // Hadamard (orthogonal, scaled by 1/sqrt(8))
            for (int h = 1; h < kLines; h <<= 1)
                for (int a = 0; a < kLines; a += h << 1)
                    for (int b = a; b < a + h; ++b) { const float p = zv[b], q = zv[b + h]; zv[b] = p + q; zv[b + h] = p - q; }
            for (int j = 0; j < kLines; ++j)
            {
                const double u = inM + sgn[j] * inS;
                fline[j].push(flushF((float)softLim(zv[j] * 0.35355339 + u)));
            }
            float sm = 0.0f, sa = 0.0f;
            for (int j = 0; j < kLines; ++j) { sm += zo[j]; sa += sgn[j] * zo[j]; }
            const double fdn[2] = { (sm + sig * sa) * oN, (sm - sig * sa) * oN };

            // ---- wet: tone, low cut, mix ----
            const double gD = std::min(1.0, 2.0 * (1.0 - sMix)), gW = std::min(1.0, 2.0 * sMix);
            const double og = sOut;
            const double cW = chorusW.next(), snd = send.next(), tGl = tiltGl.next(), tGh = tiltGh.next();
            for (int ch = 0; ch < 2; ++ch)
            {
                double w = cW * x2[ch] + snd * fdn[ch];
                double lp, bp, hp;
                tiltF[ch].process(w, lp, bp, hp);
                w += tGl * lp + tGh * hp;
                hpF[ch].process(w, lp, bp, hp);
                w = 2.0 * softLim(0.5 * hp);   // a clean wet level below 2, bounded by 4
                if (std::fabs(w) < 1e-20) w = 0.0;
                (ch ? R : L)[i] = (float)((x[ch] * gD + w * gW) * og);
            }
        }
        // a blown-up state (NaN from upstream) resets
        double chk = fbState[0] + fbState[1] + lpS[0] + lpS[7];
        for (int i = 0; i < n; ++i) chk += (double)L[i] + (double)R[i];
        if (!std::isfinite(chk)) { clearState(); for (int i = 0; i < n; ++i) { L[i] = 0.0f; R[i] = 0.0f; } }
        viz.wet.store((float)std::fabs(fbState[0] + fbState[1]), std::memory_order_relaxed);
    }

    // calibration: the network's output level against the input's, at the default settings
    static constexpr double kFdnTrim = 1.0;

    double sr = 48000.0;
    Settings set;
    Transport tr;
    double trElapsed = 0.0;   // samples since setTransport
    unsigned ctl = 0;
    double master = 0.0, pacc = 0.0, vacc[kVoices] = {}, lacc[kLines] = {};
    Drift vdrift[kVoices], ldrift[kLines], pdrift[2], ddrift[kDispAp];
    fx::Glide scaleGlide;

    fx::FracDelay vline[2], fline[kLines];
    fx::Allpass disp[2][kDispAp], diff[2][kDiffAp];
    double vD[kVoices] = {}, vInc[kVoices] = {}, vTarget[kVoices] = {};
    double fD[kLines] = {}, fInc[kLines] = {}, lpS[kLines] = {};
    double pst[2][kPhaserStages] = {};
    double fbState[2] = { 0, 0 };
    Ramp gl[kVoices], gr[kVoices], gLine[kLines], pa[2][kPhaserStages], dispDelay[2][kDispAp], diffDelay[2][kDiffAp];
    Ramp fbGain, phAmt, dispMix, loopC, inGain, send, chorusW, sigma, outNorm, tiltGl, tiltGh, dispG, diffG;
    fx::Svf tiltF[2], hpF[2];
    fx::DcBlocker dcIn[2];

    LinearSmoother decayS, densityS, spreadS, motionS, disperseS, resonanceS, toneS, lowS, mixS, outS, freezeS;
    double sDecay = 0, sDensity = 0, sSpread = 0, sMotion = 0, sDisperse = 0, sRes = 0, sTone = 0, sLow = 0, sMix = 0, sOut = 1, sFreeze = 0;
};

}} // namespace pump::mist
