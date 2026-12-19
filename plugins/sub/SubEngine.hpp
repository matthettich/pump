// pump SUB: the DSP (framework-free; tested offline in tests/test_sub.cpp). Adds a synthesized sub-bass under the input.
//
//   input (L+R)/2 -> detector band (high-pass at RANGE LO, 4th-order low-pass at RANGE HI) -> envelope follower and gate
//   three generators run all the time and are crossfaded by MODE (10 ms), so a switch never clicks:
//     DIVIDE  a Schmitt trigger on the band's zero crossings (hysteresis follows the level) clocks a flip-flop: a square at
//             1/2 the frequency, a second flip-flop at 1/4; x the envelope; SHAPE low-passes it toward a sine
//     TRACK   pitch::Tracker on the band: sines (and a triangle blend) at 1/2 and 1/4 of the tracked pitch, glided,
//             held through brief unvoiced bits; x the envelope
//     HIT     an onset detector (a fast envelope jumping over a slow one) triggers a sine at NOTE whose pitch falls from
//             PUNCH above it and whose level decays; a trigger on a sounding voice keeps the phase (no click)
//   the octave choice is a pair of gains, smoothed the same way
//   sub -> DRIVE (saturation, level-compensated) -> DC block -> TONE low-pass -> SUB level; the sub is the same in both channels
//   output = dry (high-passed by DRY LOW CUT when it is on) x DRY level + sub
// No allocation after prepare(); nothing locks.
#pragma once

#include "SubParams.hpp"
#include "dsp/Util.hpp"
#include "dsp/Fx.hpp"
#include "dsp/Pitch.hpp"
#include "dsp/Saturation.hpp"

namespace pump { namespace sub {

struct Settings {
    int mode = kDivide, octave = kOct1;
    double rangeLo = 45.0, rangeHi = 160.0;
    double attackMs = 5.0, releaseMs = 90.0, gateDb = -55.0;
    double shape = 0.6, glideMs = 40.0;
    int note = 33;   // MIDI
    double punch = 0.4, punchMs = 45.0, decayMs = 400.0;
    double drive = 0.15, toneHz = 180.0, subDb = 0.0, dryDb = 0.0, dryLowCut = kDryLowCutOff;
};

class Engine {
public:
    // UI feeds: the detector band and the finished sub (mono), what the sub plays now, the state of the gate / trigger
    pump::ScopeRing detRing { 1 << 14 }, subRing { 1 << 14 };
    std::atomic<float> trackedHz { 0.0f };   // the pitch of the input (the divider's measured period, or the tracker); 0 = none
    std::atomic<float> subHz { 0.0f };       // the lowest sub frequency sounding now; 0 = silent
    std::atomic<float> envDb { -120.0f };    // the detector's envelope
    std::atomic<float> gateState { 0.0f };   // 0 closed .. 1 open (HIT: 1 at an onset, falling away)
    std::atomic<uint32_t> hits { 0 };        // HIT onsets so far

    void prepare(double sampleRate, int /*maxBlock*/)
    {
        sr = sampleRate;
        tracker.prepare(sr, 28.0, 400.0, 4000.0);
        tracker.setMinLevel(-72.0);
        dc.set(5.0, sr);
        reset();
        setSettings(cfg);
        jumpToTargets();
    }
    int latency() const { return 0; }   // the sub is generated beside the dry signal (which is not delayed)

    void reset()
    {
        hp.reset(); lp1.reset(); lp2.reset();
        env = envH = envF = envS = 0.0;
        gateOn = false; gateGain = 0.0;
        sign = -1; flip1 = flip2 = false; sinceCross = 0; fIn = 0.0; fInSmooth = 0.0;
        for (auto& s : shapeLp) s.reset();
        shapeCut = -1.0;
        tracker.reset();
        trkHold = 0; trkAmp = 0.0; trkLog = std::log2(55.0); trkPhase1 = trkPhase2 = 0.0; trkVoiced = false; trkTarget = 0.0;
        hitPhase = 0.0; hitAmp = 0.0; hitAttack = false; hitTarget = 0.0; hitT = 1e9; hitCapture = 0; hitSince = 1 << 30; hitArmed = true;
        dc.reset(); toneLp.reset();
        for (int c = 0; c < 2; ++c) { dryHp1b[c].reset(); dryHp2b[c].reset(); }
        trackedHz.store(0.0f); subHz.store(0.0f); envDb.store(-120.0f); gateState.store(0.0f);
    }

    void setSettings(const Settings& s)
    {
        cfg = s;
        cfg.mode = clampv(cfg.mode, 0, kNumModes - 1);
        cfg.octave = clampv(cfg.octave, 0, kNumOctaves - 1);
        const double hi = clampv(cfg.rangeHi, (double)kRangeMin, (double)kRangeMax);
        const double lo = clampv(cfg.rangeLo, (double)kRangeMin, (double)kRangeMax);
        bandLo = std::min(lo, hi / 1.25);   // the band keeps at least a third of an octave
        bandHi = hi;
        hp.set(bandLo, 0.7071, sr);
        lp1.set(bandHi, 0.5412, sr);
        lp2.set(bandHi, 1.3066, sr);
        caA = 1.0 - tauCoef(clampv(cfg.attackMs, 0.1, 100.0) * 0.001, sr);   // (the envelopes' per-sample steps)
        crR = 1.0 - tauCoef(clampv(cfg.releaseMs, 1.0, 2000.0) * 0.001, sr);
        gateLin = gateActive(cfg.gateDb) ? dbToGain(cfg.gateDb) : 0.0;
        glideC = tauCoef(clampv(cfg.glideMs, 0.0, 1000.0) * 0.001, sr);
        // the targets of the smoothed gains
        for (int m = 0; m < kNumModes; ++m) modeT[m] = (m == cfg.mode) ? 1.0 : 0.0;
        octT[0] = cfg.octave == kOct1 ? 1.0 : (cfg.octave == kOctBoth ? 0.7 : 0.0);
        octT[1] = cfg.octave == kOct2 ? 1.0 : (cfg.octave == kOctBoth ? 0.7 : 0.0);
        subGainT = dbToGain(clampv(cfg.subDb, -60.0, 24.0));
        dryGainT = dryActive(cfg.dryDb) ? dbToGain(clampv(cfg.dryDb, -60.0, 24.0)) : 0.0;
        toneLp.set(clampv(cfg.toneHz, 20.0, 1000.0), 0.7071, sr);
        const bool dcut = dryLowCutActive(cfg.dryLowCut);
        const double fc = clampv(cfg.dryLowCut, 20.0, 400.0);
        for (int c = 0; c < 2; ++c) { dryHp1b[c].set(fc, 0.5412, sr); dryHp2b[c].set(fc, 1.3066, sr); }   // 24 dB/oct
        dryCutT = dcut ? 1.0 : 0.0;
        // HIT
        hitF0 = pitch::midiToHz((double)clampv(cfg.note, 12, 96));
        hitFNow = hitF0;
        hitStartSemis = clampv(cfg.punch, 0.0, 1.0) * 30.0;
        hitPunchTau = std::max(0.002, clampv(cfg.punchMs, 1.0, 1000.0) * 0.001 / 2.5);
        hitDecayMul = std::exp(-6.907755 / (std::max(0.02, cfg.decayMs * 0.001) * sr));   // -60 dB after DECAY
        // DRIVE
        const double d = clampv(cfg.drive, 0.0, 1.0);
        driveG = 1.0 + 11.0 * d;
        driveMix = std::min(1.0, d * 8.0);
        // the gain that keeps a unit sine's RMS as DRIVE saturates it
        double acc = 0.0;
        for (int k = 0; k < 64; ++k) { const double y = satCurve(SatMode::Warm, (float)(driveG * std::sin(kPi * 0.5 * (k + 0.5) / 64.0))); acc += y * y; }
        driveComp = 0.70710678 / std::sqrt(acc / 64.0);
    }

    // Processes in place. l and r hold the input; the output replaces it.
    void process(float* l, float* r, int n)
    {
        const double ca1 = 1.0 - tauCoef(0.001, sr), cr30 = 1.0 - tauCoef(0.030, sr);
        const double cFa = 1.0 - tauCoef(0.0004, sr), cFr = 1.0 - tauCoef(0.012, sr);
        const double cSa = 1.0 - tauCoef(0.040, sr), cSr = 1.0 - tauCoef(0.200, sr);
        const double gA = tauCoef(0.004, sr), gR = tauCoef(0.030, sr);
        const double mc = tauCoef(0.008, sr);       // the mode / octave / level smoothers
        const double hitAtk = tauCoef(0.0007, sr), cTrk = tauCoef(0.010, sr);
        const double hitMin = std::max(gateLin, 1e-4);
        double lastSubHz = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double in = 0.5 * ((double)l[i] + (double)r[i]);
            // ---- the detector band
            const double x = lp2.lowpass(lp1.lowpass(hp.highpass(in)));
            detRing.push((float)x);
            const double a = std::fabs(x);
            env += (a - env) * (a > env ? caA : crR);
            envH += (a - envH) * (a > envH ? ca1 : cr30);
            envF += (a - envF) * (a > envF ? cFa : cFr);
            envS += (envF - envS) * (envF > envS ? cSa : cSr);
            if (env < 1e-12) env = 0.0;
            if (envH < 1e-12) envH = 0.0;
            if (envF < 1e-12) envF = 0.0;
            if (envS < 1e-12) envS = 0.0;

            // ---- the gate: opens above the threshold, closes 3 dB under it; the gain follows in 4 / 30 ms
            if (gateLin <= 0.0) gateOn = env > 1e-7;
            else if (!gateOn) { if (env > gateLin) gateOn = true; }
            else if (env < gateLin * 0.708) gateOn = false;
            gateGain += ((gateOn ? 1.0 : 0.0) - gateGain) * (1.0 - (gateOn ? gA : gR));
            if (gateGain < 1e-9) gateGain = 0.0;

            // ---- DIVIDE: the Schmitt trigger on the band clocks the flip-flops
            if (sinceCross < (1 << 30)) ++sinceCross;
            const double h = std::max(0.15 * envH, 1e-6);
            if (sign < 0 && x > h)
            {
                sign = 1;
                flip1 = !flip1;
                if (flip1) flip2 = !flip2;
                // the period between two rising crossings is the input's period
                if (sinceCross >= 2 && sinceCross < (int)(sr / 20.0) && sinceCross > (int)(sr / 600.0))
                {
                    fIn = sr / (double)sinceCross;
                    fInSmooth = fInSmooth <= 0.0 ? fIn : fInSmooth + 0.3 * (fIn - fInSmooth);
                }
                sinceCross = 0;
            }
            else if (sign > 0 && x < -h) sign = -1;
            if (sinceCross > (int)(sr / 15.0)) { fIn = 0.0; fInSmooth = 0.0; }   // no crossings for a while: no pitch
            double sq1 = flip1 ? 1.0 : -1.0, sq2 = flip2 ? 1.0 : -1.0;
            double sqMix = octMixed(sq1, sq2);
            // SHAPE: a 4-pole low-pass around the sub's own pitch (shape 1: just above it, so the square is left a sine)
            if (cfg.shape > 0.01)
            {
                if ((i & 15) == 0)
                {
                    const double fSub = fInSmooth > 0.0 ? fInSmooth * (cfg.octave == kOct2 ? 0.25 : 0.5) : 40.0;
                    const double want = std::min(0.45 * sr, 1.25 * fSub * std::exp2(7.0 * (1.0 - cfg.shape)));
                    shapeCut = shapeCut < 0.0 ? want : shapeCut + 0.5 * (want - shapeCut);
                    shapeLp[0].set(shapeCut, 0.5412, sr);
                    shapeLp[1].set(shapeCut, 1.3066, sr);
                }
                sqMix = shapeLp[1].lowpass(shapeLp[0].lowpass(sqMix));
            }
            else shapeLp[0].reset(), shapeLp[1].reset();
            const double divide = sqMix;                       // (the waves are drawn at unit size: DRIVE comes before the level)

            // ---- TRACK
            if (tracker.push((float)x))
            {
                const auto& res = tracker.result();
                if (res.voiced && res.hz > 25.0 && res.hz < 420.0) { trkTarget = res.hz; trkVoiced = true; trkHold = (int)(0.25 * sr); }
                else trkVoiced = false;   // (the last pitch is held for a quarter second, then the sub fades)
            }
            if (trkHold > 0) --trkHold;
            trkAmp += ((trkHold > 0 && trkTarget > 0.0) ? 1.0 - trkAmp : -trkAmp) * (1.0 - cTrk);
            if (trkTarget > 0.0)
            {
                const double lt = std::log2(trkTarget);
                trkLog = lt + (trkLog - lt) * glideC;
            }
            const double f1 = std::exp2(trkLog) * 0.5, f2 = f1 * 0.5;
            trkPhase1 += f1 / sr; trkPhase1 -= std::floor(trkPhase1);
            trkPhase2 += f2 / sr; trkPhase2 -= std::floor(trkPhase2);
            const double tri = clampv(1.0 - cfg.shape, 0.0, 1.0);   // the triangle blend
            auto osc = [&](double ph) {
                const double s = std::sin(kTwoPi * ph);
                const double tr = ph < 0.25 ? 4.0 * ph : (ph < 0.75 ? 2.0 - 4.0 * ph : 4.0 * ph - 4.0);   // a triangle in phase with the sine
                return s + (tr - s) * tri;
            };
            const double track = (oscGain(0) * osc(trkPhase1) + oscGain(1) * osc(trkPhase2))     ;

            // ---- HIT
            if (hitSince < (1 << 30)) ++hitSince;
            bool trig = false;
            if (hitArmed)
            {
                if (envF > hitMin && envF > 2.2 * envS && hitSince > (int)(0.03 * sr)) trig = true;
            }
            else if (envF < 1.5 * envS || envF < hitMin * 0.7) hitArmed = true;
            if (trig)
            {
                hitArmed = false;
                hitSince = 0;
                hitCapture = (int)(0.004 * sr);
                hitTarget = 0.0;
                hitT = 0.0;
                if (hitAmp < 1e-3) hitPhase = 0.0;   // from silence: start at zero; sounding: carry on in phase
                hitAttack = true;
                hits.fetch_add(1, std::memory_order_relaxed);
            }
            if (hitCapture > 0)
            {
                --hitCapture;
                // the loudness of the onset: the band's peak over the next 4 ms, mapped so that anything over the gate
                // sounds (quiet hits at -12 dB, full from -24 dBFS up)
                const double v = clampv(envF / 0.063, 0.25, 1.0);
                hitTarget = std::max(hitTarget, v);
            }
            if (hitAttack)
            {
                hitAmp += (hitTarget - hitAmp) * (1.0 - hitAtk);
                if (hitCapture == 0 && hitAmp > 0.97 * hitTarget) hitAttack = false;
            }
            else
            {
                hitAmp *= hitDecayMul;
                if (hitAmp < 1e-6) hitAmp = 0.0;
            }
            const double semis = hitStartSemis * std::exp(-hitT / hitPunchTau);
            hitT += 1.0 / sr;
            const double hitF = hitF0 * std::exp2(semis / 12.0);
            hitFNow = hitF;
            hitPhase += hitF / sr; hitPhase -= std::floor(hitPhase);
            const double hit = std::sin(kTwoPi * hitPhase);

            // ---- mode and octave crossfades
            for (int m = 0; m < kNumModes; ++m) modeG[m] = modeT[m] + (modeG[m] - modeT[m]) * mc;
            octG[0] = octT[0] + (octG[0] - octT[0]) * mc;
            octG[1] = octT[1] + (octG[1] - octT[1]) * mc;
            // each generator's wave goes through DRIVE at unit size (so the sound keeps its level whatever the input's),
            // then takes its own level: the envelope and the gate, the tracker's confidence, the hit's decay
            const double aD = 0.75 * env * gateGain, aT = env * gateGain * trkAmp, aH = hitAmp;
            double s = 0.0;
            if (modeG[kDivide] > 1e-4) s += modeG[kDivide] * aD * driven(divide);
            if (modeG[kTrack] > 1e-4) s += modeG[kTrack] * aT * driven(track);
            if (modeG[kHit] > 1e-4) s += modeG[kHit] * aH * driven(hit);

            // ---- DC block, TONE
            s = dc.process(s);
            s = toneLp.lowpass(s);
            if (std::fabs(s) < 1e-18) s = 0.0;   // (a tail runs out to exactly nothing)
            subGain += (subGainT - subGain) * (1.0 - mc);
            s *= subGain;
            if (!(std::fabs(s) < 8.0)) s = 0.0;   // never let a runaway through
            subRing.push((float)s);

            // ---- dry: DRY LOW CUT (fades in and out as it is switched), DRY level
            dryCut += (dryCutT - dryCut) * (1.0 - mc);
            dryGain += (dryGainT - dryGain) * (1.0 - mc);
            double dl = l[i], dr = r[i];
            if (dryCut > 1e-4 || dryCutT > 0.0)
            {
                const double hl = dryHp2b[0].highpass(dryHp1b[0].highpass(dl));
                const double hr = dryHp2b[1].highpass(dryHp1b[1].highpass(dr));
                dl += (hl - dl) * dryCut; dr += (hr - dr) * dryCut;
            }
            else { dryHp1b[0].reset(); dryHp2b[0].reset(); dryHp1b[1].reset(); dryHp2b[1].reset(); }
            l[i] = (float)(dl * dryGain + s);
            r[i] = (float)(dr * dryGain + s);

            // ---- what the UI shows (once per sample is cheap; the atomics are stored once per block below)
            lastSubHz = subFreqNow(f1, f2);
        }
        trackedHz.store((float)(cfg.mode == kTrack ? (trkHold > 0 ? trkTarget : 0.0) : (cfg.mode == kHit ? 0.0 : fInSmooth)), std::memory_order_relaxed);
        subHz.store((float)(subSilent() ? 0.0 : lastSubHz), std::memory_order_relaxed);
        envDb.store((float)(20.0 * std::log10(env + 1e-9)), std::memory_order_relaxed);
        gateState.store((float)(cfg.mode == kHit ? clampv(hitAmp * 1.5, 0.0, 1.0) : gateGain), std::memory_order_relaxed);
    }

private:
    inline double driven(double w) const
    {
        if (driveMix <= 0.0) return w;
        const double sat = satCurve(SatMode::Warm, (float)(w * driveG)) * driveComp;
        return w + (sat - w) * driveMix;
    }
    // the two flip-flop squares / sines mixed as the octave choice says (smoothed gains)
    double octMixed(double a, double b) const { return octG[0] * a + octG[1] * b; }
    double oscGain(int k) const { return octG[k]; }
    bool subSilent() const
    {
        const double g = cfg.mode == kHit ? hitAmp : (cfg.mode == kTrack ? trkAmp : 1.0) * gateGain * env;
        return g < 1e-4;
    }
    double subFreqNow(double f1, double f2) const
    {
        switch (cfg.mode)
        {
        case kHit: return hitFNow;
        case kTrack: return cfg.octave == kOct1 ? f1 : f2;
        default: return fInSmooth > 0.0 ? fInSmooth * (cfg.octave == kOct1 ? 0.5 : 0.25) : 0.0;
        }
    }
    void jumpToTargets()
    {
        for (int m = 0; m < kNumModes; ++m) modeG[m] = modeT[m];
        octG[0] = octT[0]; octG[1] = octT[1];
        subGain = subGainT; dryGain = dryGainT; dryCut = dryCutT;
    }

    double sr = 48000.0;
    Settings cfg;
    double bandLo = 45.0, bandHi = 160.0, caA = 0.99, crR = 0.999, gateLin = 0.0, glideC = 0.0;
    fx::Svf hp, lp1, lp2, shapeLp[2], toneLp, dryHp1b[2], dryHp2b[2];
    fx::DcBlocker dc;
    pitch::Tracker tracker;
    double env = 0.0, envH = 0.0, envF = 0.0, envS = 0.0;
    bool gateOn = false;
    double gateGain = 0.0;
    // divide
    int sign = -1, sinceCross = 0;
    bool flip1 = false, flip2 = false;
    double fIn = 0.0, fInSmooth = 0.0, shapeCut = -1.0;
    // track
    double trkTarget = 0.0, trkLog = 5.78, trkAmp = 0.0, trkPhase1 = 0.0, trkPhase2 = 0.0;
    bool trkVoiced = false;
    int trkHold = 0;
    // hit
    double hitFNow = 55.0, hitF0 = 55.0, hitStartSemis = 12.0, hitPunchTau = 0.02, hitDecayMul = 0.9999, hitPhase = 0.0, hitAmp = 0.0, hitTarget = 0.0, hitT = 1e9;
    int hitCapture = 0, hitSince = 1 << 30;
    bool hitAttack = false, hitArmed = true;
    // mixing
    double modeT[kNumModes] = { 1, 0, 0 }, modeG[kNumModes] = { 1, 0, 0 };
    double octT[2] = { 1, 0 }, octG[2] = { 1, 0 };
    double driveG = 2.0, driveMix = 1.0, driveComp = 1.0;
    double subGainT = 1.0, subGain = 1.0, dryGainT = 1.0, dryGain = 1.0, dryCutT = 0.0, dryCut = 0.0;
};

}} // namespace pump::sub
