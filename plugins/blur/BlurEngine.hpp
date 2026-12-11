// pump BLUR: the spectral delay. Framework-free (tested offline in tests/test_blur.cpp).
//
// An STFT (sqrt-Hann, 75 % overlap, hop H = N/4, latency N) whose every bin has a delay line of complex frames:
//   read      bin k of the frame that was written d_k hops ago. A frame of the delayed signal is exactly the STFT of that
//             signal, so whole-hop delays are coherent: with the same d on every bin the output is the input delayed by
//             d hops, with feedback the repeats are exact copies. d_k comes from TIME and the SHAPE curve across frequency
//             (Flat, Tilt, Scatter, Steps, Zigzag), is never below one hop, and slews towards its target frame by frame
//             (the read index changes by crossfading two reads), so TIME / SHAPE changes glide.
//   loop      the read value times the loop gain (FEEDBACK x FB TILT x DAMP; FREEZE takes it to 1), then SHIFT (a phase
//             vocoder: bins move to k x ratio and keep running at the shifted frequency), BLUR (the magnitude averaged over
//             the last frames), PHASE (Keep, Drift: a random walk, Random: a new phase every pass), a soft limit per bin and
//             a limit on the whole frame's loop energy (the loop's rms stays under about -10 dBFS: 110 % self-oscillates
//             but is bounded). The result is added to the new input (which FREEZE fades out) and written to the line.
//   output    the read values inside the LOW..HIGH range; outside it the input passes (aligned with the dry) or is muted.
// The dry is delayed by N so MIX lines up with the wet; the FFT size switch fades out, switches and fades in.
// Real time: everything is allocated in prepare(); the five sizes are five STFT objects sharing one delay-line store.
#pragma once

#include "BlurParams.hpp"
#include "dsp/FFT.hpp"
#include "dsp/Fx.hpp"
#include "dsp/Tempo.hpp"
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace pump { namespace blur {

// The display's grid: kGrid points, log-spaced from 20 Hz to 24 kHz.
constexpr int kGrid = 256;
inline double gridFreq(int g) { return 20.0 * std::pow(1200.0, (double)g / (double)(kGrid - 1)); }
inline double gridPos(double f) { return f <= 20.0 ? 0.0 : std::log(f / 20.0) / std::log(1200.0) * (double)(kGrid - 1); }

constexpr uint32_t kDefaultSeed = 0x2F6B9A31u;
constexpr float kLoopRms = 0.30f;       // the loop's energy limit, as an rms (full scale = 1)
constexpr float kHalfWidthFactor = 0.10f;   // WIDTH: the left time x(1 - 0.1 w), the right x(1 + 0.1 w)

struct Settings {
    float timeMs = 400;
    bool sync = false;
    int note = kNote8;
    int shape = kTiltShape;
    float tilt = 60, scatter = 70;       // %
    int steps = 8, zigzag = 4;
    float feedback = 40, fbTilt = 0, damp = 20;   // %
    bool freeze = false;
    float shift = 0;                     // semitones
    float blur = 0;                      // %
    int phase = 0;                       // 0 keep, 1 drift, 2 random
    float low = kLowMin, high = kHighMax;   // Hz
    int outside = 0;                     // 0 pass, 1 mute
    float width = 30;                    // %
    int fft = 2;
    float mix = 40, outDb = 0;           // %, dB
};

// The delay curve m(u, r) in 0..1 (the share of TIME) at the position u (0..1 across frequency, log-spaced) with the
// random value r (Scatter). Shared with the display.
inline float curveAt(int shape, float u, float r, float tilt, float scatter, int steps, int zigzag)
{
    switch (shape)
    {
    case kTiltShape: { const float a = std::fabs(tilt) * 0.01f; return (1.0f - a) + a * (tilt >= 0.0f ? u : 1.0f - u); }
    case kScatterShape: { const float a = scatter * 0.01f; return (1.0f - a) + a * r; }
    case kStepsShape: { const int n = steps < 2 ? 2 : steps; int b = (int)(u * (float)n); if (b > n - 1) b = n - 1; if (b < 0) b = 0; return (float)(b + 1) / (float)n; }
    case kZigzagShape: { const float x = u * (float)(zigzag < 1 ? 1 : zigzag); const float f = x - std::floor(x); return 1.0f - std::fabs(2.0f * f - 1.0f); }
    default: return 1.0f;
    }
}

class Engine {
public:
    Engine()
    {
        for (int i = 0; i < 4096; ++i)
        {
            sinT[i] = (float)std::sin(kTwoPi * i / 4096.0);
            cosT[i] = (float)std::cos(kTwoPi * i / 4096.0);
        }
        for (int g = 0; g < kGrid; ++g) { dDelayL[g].store(0.0f); dDelayR[g].store(0.0f); dFb[g].store(0.0f); dWet[g].store(-120.0f); }
    }
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    static int latencyFor(double sr, int index) { return sizeFor(sr, index); }

    void setSettings(const Settings& in)
    {
        Settings s = in;
        s.timeMs = fin(s.timeMs, 400.0f, kTimeMin, kTimeMax);
        s.note = clampv(s.note, 0, kNumNotes - 1);
        s.shape = clampv(s.shape, 0, kNumShapes - 1);
        s.tilt = fin(s.tilt, 0.0f, -100.0f, 100.0f);
        s.scatter = fin(s.scatter, 0.0f, 0.0f, 100.0f);
        s.steps = clampv(s.steps, kStepsMin, kStepsMax);
        s.zigzag = clampv(s.zigzag, 1, kZigMax);
        s.feedback = fin(s.feedback, 0.0f, 0.0f, kFeedbackMax);
        s.fbTilt = fin(s.fbTilt, 0.0f, -100.0f, 100.0f);
        s.damp = fin(s.damp, 0.0f, 0.0f, 100.0f);
        s.shift = fin(s.shift, 0.0f, -12.0f, 12.0f);
        s.blur = fin(s.blur, 0.0f, 0.0f, 100.0f);
        s.phase = clampv(s.phase, 0, 2);
        s.low = fin(s.low, kLowMin, kLowMin, kHighMax);
        s.high = fin(s.high, kHighMax, kLowMin, kHighMax);
        s.outside = clampv(s.outside, 0, 1);
        s.width = fin(s.width, 0.0f, 0.0f, 100.0f);
        s.fft = clampv(s.fft, 0, kNumSizes - 1);
        s.mix = fin(s.mix, 40.0f, 0.0f, 100.0f);
        s.outDb = fin(s.outDb, 0.0f, -60.0f, 60.0f);
        S = s;
        if (!settingsSeen) { settingsSeen = true; mixS = S.mix * 0.01f; outS = dbToGain(S.outDb); }
    }
    void setTransport(const Transport& t) { tr = t; }

    // The seed of Scatter's random delays (any thread; the audio thread rebuilds the table at the next frame).
    void setSeed(uint32_t s) { seedReq.store(s ? s : 1u, std::memory_order_release); }
    uint32_t seed() const { return seedReq.load(std::memory_order_acquire); }

    void prepare(double sampleRate, int /*maxBlock*/)
    {
        sr = sampleRate > 0 ? sampleRate : 48000.0;
        if (!settingsSeen) { mixS = S.mix * 0.01f; outS = dbToGain(S.outDb); settingsSeen = true; }
        maxN = sizeFor(sr, kNumSizes - 1);
        const int maxBins = maxN / 2 + 1;
        size_t maxFloats = 0;
        for (int i = 0; i < kNumSizes; ++i)
        {
            const int n = sizeFor(sr, i);
            stft[i].prepare(n, 2);
            maxFloats = std::max(maxFloats, (size_t)framesFor(n) * (size_t)(n / 2 + 1) * 2u);
        }
        for (int c = 0; c < 2; ++c)
        {
            ring[c].assign(maxFloats, 0.0f);
            dry[c].setMaxDelay(maxN + 8);
            dry[c].clear();
            for (auto* v : { &dcur[c], &xf[c], &blurM[c], &lastPh[c], &synPh[c], &psi[c], &tauMs[c] }) v->assign((size_t)maxBins, 0.0f);
            idxCur[c].assign((size_t)maxBins, 1);
            idxPrev[c].assign((size_t)maxBins, 1);
            rs[c].assign((size_t)maxBins, 1u);
        }
        for (auto* v : { &lf, &octK, &uTab, &fHz, &rndA, &rndB, &mask, &gk, &fr, &fi, &outMag, &outAdv, &wetM, &effL, &effR })
            v->assign((size_t)maxBins, 0.0f);
        for (int c = 0; c < 2; ++c) for (auto* v : { &gr[c], &gi[c], &zr[c], &zi[c] }) v->assign((size_t)maxBins, 0.0f);
        binCellLo.assign((size_t)kGrid, 0);
        binCellHi.assign((size_t)kGrid, -1);
        kT = 0; kP = 0;
        fadeStep = (float)(1.0 / (0.010 * sr));
        inStep = (float)(1.0 / (0.030 * sr));
        inG = 1.0f;
        smoothK = (float)(1.0 - std::exp(-1.0 / (0.005 * sr)));
        fadeG = 1.0f; fadeState = 0;
        curIdx = S.fft;
        enterSize();
        dispCounter = 0;
    }

    int latency() const { return latencyNow.load(std::memory_order_relaxed); }
    int fftSize() const { return latencyNow.load(std::memory_order_relaxed); }
    int hop() const { return hopNow.load(std::memory_order_relaxed); }
    double sampleRate() const { return sr; }

    // ---- feeds for the UI (any thread), ~every 25 ms: the grid's points ----
    // the delay of the left / right channel in ms, the loop gain (linear, FREEZE excluded), the wet signal in dBFS (a full-scale
    // sine = 0)
    float dispDelay(int c, int g) const { return (c ? dDelayR[g] : dDelayL[g]).load(std::memory_order_relaxed); }
    float dispFeedback(int g) const { return dFb[g].load(std::memory_order_relaxed); }
    float dispWet(int g) const { return dWet[g].load(std::memory_order_relaxed); }
    uint32_t dispVersion() const { return dispVer.load(std::memory_order_acquire); }
    float timeNowMs() const { return timeFeed.load(std::memory_order_relaxed); }
    float freezeNow() const { return freezeFeed.load(std::memory_order_relaxed); }

    void process(float* L, float* R, int n)
    {
        int off = 0;
        while (off < n)
        {
            const int m = std::min(n - off, kChunk);
            if (fadeState == 0 && S.fft != curIdx) fadeState = 1;
            float* io[2] = { L + off, R + off };
            for (int i = 0; i < m; ++i)
            {
                dryB[0][i] = dry[0].process(io[0][i]); dryB[1][i] = dry[1].process(io[1][i]);
                if (inG < 1.0f) { inG = std::min(1.0f, inG + inStep); io[0][i] *= inG; io[1][i] *= inG; }   // a size switch starts with empty lines: fade the input in
            }
            stft[curIdx].process(io, m, &Engine::cb, this);
            const float mt = S.mix * 0.01f, ot = dbToGain(S.outDb);
            bool switchNow = false;
            for (int i = 0; i < m; ++i)
            {
                mixS += (mt - mixS) * smoothK;
                outS += (ot - outS) * smoothK;
                if (fadeState == 1) { fadeG -= fadeStep; if (fadeG <= 0.0f) { fadeG = 0.0f; switchNow = true; fadeState = 3; } }
                else if (fadeState == 4) { if (--holdLeft <= 0) fadeState = 2; }   // the new size's first output comes N samples after the switch
                else if (fadeState == 2) { fadeG += fadeStep; if (fadeG >= 1.0f) { fadeG = 1.0f; fadeState = 0; } }
                const float gain = outS * fadeG;
                for (int c = 0; c < 2; ++c)
                {
                    const float d = dryB[c][i], w = softClip(io[c][i]);
                    io[c][i] = (d + (w - d) * mixS) * gain;
                }
            }
            if (switchNow) { curIdx = S.fft; enterSize(); fadeState = 4; holdLeft = N; inG = 0.0f; }
            off += m;
        }
    }

private:
    static constexpr int kChunk = 256;
    static constexpr float kPiF = 3.14159265358979323846f;

    static inline float dbToGain(float db) { return std::pow(10.0f, db * 0.05f); }
    static inline float fin(float v, float def, float lo, float hi) { return std::isfinite(v) ? clampv(v, lo, hi) : def; }
    // the wet is bounded: identity up to 2 (+6 dBFS), then a smooth saturation towards 4
    static inline float softClip(float x)
    {
        const float a = std::fabs(x);
        if (!(a > 2.0f)) return x;
        if (!(a < 1e9f)) return 0.0f;
        const float y = 2.0f + 2.0f * std::tanh((a - 2.0f) * 0.5f);
        return x < 0.0f ? -y : y;
    }
    static void cb(void* user, float* const* spectra, int, int Nn) { static_cast<Engine*>(user)->frame(spectra, Nn); }
    // the frames a delay line of this FFT size holds: the longest delay plus a few
    int framesFor(int n) const { return (int)std::floor((double)kTimeMax * 0.001 * sr / (double)(n / 4)) + 1 + 3; }
    static inline float wrapPi(float x) { return x - 2.0f * kPiF * std::floor(x / (2.0f * kPiF) + 0.5f); }
    static inline uint32_t hash32(uint32_t x)
    {
        x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
        return x;
    }
    static inline float rnd01(uint32_t seed, uint32_t k, uint32_t salt) { return (float)(hash32(seed ^ hash32(k * 2u + salt + 0x9E3779B9u)) >> 8) * (1.0f / 16777216.0f); }

    // the size just selected (curIdx): tables, per-bin state, the delay lines, the dry delay
    void enterSize()
    {
        N = stft[curIdx].fftSize();
        H = N / 4;
        nb = N / 2 + 1;
        dMax = (int)std::floor((double)kTimeMax * 0.001 * sr / (double)H) + 1;
        Fc = dMax + 3;
        stft[curIdx].reset();
        for (int c = 0; c < 2; ++c)
        {
            std::fill(ring[c].begin(), ring[c].begin() + (std::ptrdiff_t)((size_t)Fc * (size_t)nb * 2u), 0.0f);
            dry[c].clear(); dry[c].setDelay(N);
        }
        wf = 0;
        latencyNow.store(N, std::memory_order_relaxed);
        hopNow.store(H, std::memory_order_relaxed);
        const float lo = (float)std::log2(20.0), hi = (float)std::log2(20000.0);
        for (int k = 0; k < nb; ++k)
        {
            const double f = (double)k * sr / (double)N;
            fHz[(size_t)k] = (float)f;
            lf[(size_t)k] = f > 1.0 ? (float)std::log2(f) : 0.0f;
            octK[(size_t)k] = f > 1.0 ? (float)std::log2(f / 1000.0) : -10.0f;
            uTab[(size_t)k] = clampv((lf[(size_t)k] - lo) / (hi - lo), 0.0f, 1.0f);
        }
        lf[0] = lf[1]; octK[0] = octK[1]; uTab[0] = uTab[1];   // DC and Nyquist are delayed like their neighbours (real only)
        for (int c = 0; c < 2; ++c)
            for (int k = 0; k < nb; ++k)
            {
                dcur[c][(size_t)k] = 1.0f; idxCur[c][(size_t)k] = 1; idxPrev[c][(size_t)k] = 1; xf[c][(size_t)k] = 1.0f;
                blurM[c][(size_t)k] = 0.0f; lastPh[c][(size_t)k] = 0.0f; synPh[c][(size_t)k] = 0.0f; psi[c][(size_t)k] = 0.0f;
                rs[c][(size_t)k] = hash32((uint32_t)(k + 1) * 2654435761u + (uint32_t)c * 977u) | 1u;
            }
        // which grid cell each bin falls in (for the display)
        for (int g = 0; g < kGrid; ++g) { binCellLo[(size_t)g] = nb; binCellHi[(size_t)g] = -1; }
        for (int k = 1; k < nb - 1; ++k)
        {
            const int g = clampv((int)std::lround(gridPos((double)fHz[(size_t)k])), 0, kGrid - 1);
            binCellLo[(size_t)g] = std::min(binCellLo[(size_t)g], k);
            binCellHi[(size_t)g] = std::max(binCellHi[(size_t)g], k);
        }
        rndBuiltSeed = 0;   // rebuild the random tables for this size
        firstFrame = true;
        shiftWas = false;
        glS = 1.0f;
        kT = (float)(1.0 - std::exp(-(double)H / (0.15 * sr)));
        kP = (float)(1.0 - std::exp(-(double)H / (0.06 * sr)));
        kSlew = (float)(1.0 - std::exp(-(double)H / (0.12 * sr)));
        xfStep = clampv((float)((double)H / (0.006 * sr)), 0.25f, 1.0f);
        frzStep = (float)((double)H / (0.050 * sr));
    }

    inline void readFrame(const std::vector<float>& rg, int d, int k, float& re, float& im) const
    {
        int f = wf - d;
        if (f < 0) f += Fc;
        const float* p = rg.data() + ((size_t)f * (size_t)nb + (size_t)k) * 2u;
        re = p[0]; im = p[1];
    }

    // One frame of both channels (spectra in pffft's ordered layout: [re0, reNyq, re1, im1, ...]).
    void frame(float* const* spec, int Nn)
    {
        const int nbb = nb;
        // ---- this frame's parameters, glided
        const float tgtMs = S.sync ? clampv((float)(noteSeconds(S.note, tr.bpm) * 1000.0), kTimeMin, kTimeMax) : S.timeMs;
        const float ltT = std::log(tgtMs);
        const float fbT = S.feedback * 0.01f, fbtT = S.fbTilt * 0.01f, dampT = S.damp * 0.01f, shT = S.shift, blT = S.blur * 0.01f;
        const float wT = S.width * 0.01f, tiltT = S.tilt, scT = S.scatter;
        // the ends of the range are open: LOW at 20 Hz and HIGH at 20 kHz take in every bin
        const float lowT = S.low <= 20.5f ? -10.0f : std::log2(S.low);
        const float highT = S.high >= 19500.0f ? 40.0f : std::log2(std::max(S.high, S.low * 1.02f));
        if (firstFrame)
        {
            firstFrame = false;
            ltS = ltT; fbS = fbT; fbtS = fbtT; dampS = dampT; shiftS = shT; blurS = blT; widthS = wT; tiltS = tiltT; scatS = scT;
            lowS = lowT; highS = highT; frz = S.freeze ? 1.0f : 0.0f;
            for (int c = 0; c < 2; ++c) for (int k = 0; k < nbb; ++k) dcur[c][(size_t)k] = -1.0f;   // take the first targets
        }
        else
        {
            ltS += (ltT - ltS) * kT;
            fbS += (fbT - fbS) * kP; fbtS += (fbtT - fbtS) * kP; dampS += (dampT - dampS) * kP; shiftS += (shT - shiftS) * kP;
            blurS += (blT - blurS) * kP; widthS += (wT - widthS) * kP; tiltS += (tiltT - tiltS) * kP; scatS += (scT - scatS) * kP;
            lowS += (lowT - lowS) * kP; highS += (highT - highS) * kP;
            const float ft = S.freeze ? 1.0f : 0.0f;
            frz += clampv(ft - frz, -frzStep, frzStep);
        }
        const float timeMs = std::exp(ltS);
        const uint32_t sd = seedReq.load(std::memory_order_acquire);
        if (sd != rndBuiltSeed)
        {
            rndBuiltSeed = sd;
            const float per = 4096.0f / (float)(nbb - 1);   // the same random value at the same frequency at every size
            for (int k = 0; k < nbb; ++k) { const uint32_t kk = (uint32_t)std::lround((double)k * per); rndA[(size_t)k] = rnd01(sd, kk, 0u); rndB[(size_t)k] = rnd01(sd, kk, 1u); }
        }

        // ---- per-bin tables: the range mask, the loop gain, the delays (in ms) of both channels
        const float w = widthS;
        const float facL = 1.0f - kHalfWidthFactor * w, facR = 1.0f + kHalfWidthFactor * w;
        const float tdb = 2.5f * std::fabs(fbtS);
        for (int k = 0; k < nbb; ++k)
        {
            const size_t K = (size_t)k;
            const float a = clampv((lf[K] - lowS) * 3.0f + 0.5f, 0.0f, 1.0f), b = clampv((highS - lf[K]) * 3.0f + 0.5f, 0.0f, 1.0f);
            mask[K] = (a * a * (3.0f - 2.0f * a)) * (b * b * (3.0f - 2.0f * b));
            // loop gain: FEEDBACK, tilted (the tilt only ever removes level), damped
            float sdb = 0.0f;
            if (fbtS > 0.0f) sdb = -tdb * std::max(0.0f, 4.0f - octK[K]);
            else if (fbtS < 0.0f) sdb = -tdb * std::max(0.0f, octK[K] + 4.6f);
            const float f8 = fHz[K] * (1.0f / 8000.0f);
            gk[K] = fbS * std::exp(sdb * 0.11512925f) / (1.0f + 4.0f * dampS * f8 * f8);
            const float u = uTab[K];
            const float mA = curveAt(S.shape, u, rndA[K], tiltS, scatS, S.steps, S.zigzag);
            const float uB = S.shape == kZigzagShape ? u + 0.5f / (float)S.zigzag : 1.0f - u;
            const float mB = curveAt(S.shape, clampv(uB, 0.0f, 1.0f), rndB[K], -tiltS, scatS, S.steps, S.zigzag);
            tauMs[0][K] = timeMs * mA * facL;
            tauMs[1][K] = timeMs * (mA + (mB - mA) * w) * facR;
        }

        const float Nf = (float)Nn;
        const float thrKnee = 0.4f * Nf, lim = 0.9f * Nf;
        const float emax = (kLoopRms * 0.5f * Nf) * (kLoopRms * 0.5f * Nf);
        const float wIn = 1.0f - frz;
        const bool shiftOn = std::fabs(shiftS) > 0.005f;
        const float ratio = std::exp2(shiftS * (1.0f / 12.0f));
        const float blurCoef = blurS * 0.92f;
        const int phaseMode = S.phase;
        const float randGain = phaseMode == 2 ? 1.6f : 1.0f;
        const bool mute = S.outside == 1;
        const float hopF = (float)(0.001 * sr / (double)H);   // ms -> frames
        const bool dispDue = (dispCounter += H) >= (int)(0.025 * sr);
        if (dispDue) dispCounter = 0;
        float glNow = 1.0f;

        for (int c = 0; c < 2; ++c)
        {
            const float* s = spec[c];
            const std::vector<float>& rg = ring[c];
            float* dc = dcur[c].data();
            float* ZR = zr[c].data();
            float* ZI = zi[c].data();
            float* GR = gr[c].data();
            float* GI = gi[c].data();
            // ---- read: Z (the output) and F (the loop's signal), per bin (k = 0 and nb-1, DC and Nyquist, are real only)
            for (int k = 0; k < nbb; ++k)
            {
                const bool end = k == 0 || k == nbb - 1;
                const float xr = end ? s[k == 0 ? 0 : 1] : s[2 * k], xi = end ? 0.0f : s[2 * k + 1];
                const size_t K = (size_t)k;
                float dT = tauMs[c][K] * hopF;
                dT = dT < 1.0f ? 1.0f : (dT > (float)dMax ? (float)dMax : dT);
                if (dc[K] < 0.0f) { dc[K] = dT; idxCur[c][K] = idxPrev[c][K] = clampv((int)std::lround(dT), 1, dMax); xf[c][K] = 1.0f; }
                else dc[K] += (dT - dc[K]) * kSlew;
                const int r = clampv((int)std::lround(dc[K]), 1, dMax);
                if (r != idxCur[c][K]) { idxPrev[c][K] = idxCur[c][K]; idxCur[c][K] = r; xf[c][K] = 0.0f; }
                float yr, yi;
                readFrame(rg, idxCur[c][K], k, yr, yi);
                if (xf[c][K] < 1.0f)
                {
                    float pr, pi;
                    readFrame(rg, idxPrev[c][K], k, pr, pi);
                    const float t = xf[c][K];
                    yr = pr + (yr - pr) * t; yi = pi + (yi - pi) * t;
                    xf[c][K] = std::min(1.0f, t + xfStep);
                }
                const float mk = mask[K];
                const float pass = mute ? 0.0f : 1.0f - mk;
                ZR[K] = yr * mk + xr * pass; ZI[K] = yi * mk + xi * pass;
                const float g = gk[K] + (1.0f - gk[K]) * frz;
                fr[K] = yr * g; fi[K] = yi * g;
            }
            // ---- SHIFT: a phase vocoder moves the loop's bins
            GR[0] = fr[0]; GI[0] = 0.0f; GR[(size_t)nbb - 1] = fr[(size_t)nbb - 1]; GI[(size_t)nbb - 1] = 0.0f;
            if (shiftOn)
            {
                float* lp = lastPh[c].data();
                float* sp = synPh[c].data();
                if (!shiftWas)
                {
                    for (int k = 1; k < nbb - 1; ++k) { const size_t K = (size_t)k; lp[K] = sp[K] = std::atan2(fi[K], fr[K]); GR[K] = fr[K]; GI[K] = fi[K]; }
                }
                else
                {
                    for (int k = 1; k < nbb - 1; ++k) outMag[(size_t)k] = 0.0f;
                    for (int k = 1; k < nbb - 1; ++k)
                    {
                        const size_t K = (size_t)k;
                        const float m = std::sqrt(fr[K] * fr[K] + fi[K] * fi[K]);
                        const float ph = std::atan2(fi[K], fr[K]);
                        const float dev = wrapPi(ph - lp[K] - (float)k * (0.5f * kPiF));   // H = N/4: a bin centre advances k x pi/2 a hop
                        lp[K] = ph;
                        const float kt = (float)k + dev * (2.0f / kPiF);
                        const int kp = (int)std::lround(kt * ratio);
                        if (kp < 1 || kp > nbb - 2) continue;
                        if (m > outMag[(size_t)kp]) { outMag[(size_t)kp] = m; outAdv[(size_t)kp] = kt * ratio * (0.5f * kPiF); }
                    }
                    for (int k = 1; k < nbb - 1; ++k)
                    {
                        const size_t K = (size_t)k;
                        if (outMag[K] > 0.0f)
                        {
                            sp[K] = wrapPi(sp[K] + outAdv[K]);
                            GR[K] = outMag[K] * std::cos(sp[K]); GI[K] = outMag[K] * std::sin(sp[K]);
                        }
                        else { GR[K] = 0.0f; GI[K] = 0.0f; }
                    }
                }
            }
            else { for (int k = 1; k < nbb - 1; ++k) { GR[(size_t)k] = fr[(size_t)k]; GI[(size_t)k] = fi[(size_t)k]; } }

            // ---- BLUR, PHASE and the per-bin soft limit
            float e = 0.0f;
            float* bm = blurM[c].data();
            float* ps = psi[c].data();
            uint32_t* rr = rs[c].data();
            for (int k = 0; k < nbb; ++k)
            {
                const size_t K = (size_t)k;
                const bool end = k == 0 || k == nbb - 1;
                float re = GR[K], im = GI[K];
                float m = std::sqrt(re * re + im * im);
                if (!(m < 1e30f)) { re = im = m = 0.0f; }
                if (blurCoef > 0.0f || bm[K] > 1e-6f)
                {
                    const float ms = (1.0f - blurCoef) * m + blurCoef * bm[K];
                    if (m > 1e-12f) { const float sc = ms / m; re *= sc; im *= sc; } else { re = ms; im = 0.0f; }
                    m = ms;
                    bm[K] = ms;
                }
                if (phaseMode != 0 && m > 0.0f && !end)
                {
                    uint32_t x = rr[K]; x ^= x << 13; x ^= x >> 17; x ^= x << 5; rr[K] = x;
                    int ai;
                    if (phaseMode == 2) ai = (int)((x >> 8) & 4095u);
                    else
                    {
                        ps[K] = wrapPi(ps[K] + ((float)(x >> 8) * (1.0f / 16777216.0f) - 0.5f) * 0.7f);
                        ai = (int)std::lround(ps[K] * (4096.0f / (2.0f * kPiF))) & 4095;
                    }
                    // (frames with new random phases add in power, not in amplitude: Random makes up the 4 dB the overlap-add takes)
                    const float cr = cosT[ai] * randGain, si = sinT[ai] * randGain;
                    const float nr = re * cr - im * si, ni = re * si + im * cr;
                    re = nr; im = ni; m *= randGain;
                }
                if (m > thrKnee)
                {
                    const float span = lim - thrKnee;
                    const float m2 = thrKnee + span * std::tanh((m - thrKnee) / span);
                    const float sc = m2 / m; re *= sc; im *= sc; m = m2;
                }
                if (m < 1e-6f) { re = im = m = 0.0f; }
                GR[K] = re; GI[K] = im;
                e += m * m;
            }
            if (e > emax) glNow = std::min(glNow, std::sqrt(emax / e));
        }
        shiftWas = shiftOn;
        // the loop limiter's gain (one for both channels: fast down, quick up)
        glS = glNow < glS ? glNow : glS + (glNow - glS) * 0.25f;

        // ---- write the lines and the output spectra
        for (int c = 0; c < 2; ++c)
        {
            float* s = spec[c];
            float* base = ring[c].data() + (size_t)wf * (size_t)nbb * 2u;
            const float* ZR = zr[c].data();
            const float* ZI = zi[c].data();
            const float* GR = gr[c].data();
            const float* GI = gi[c].data();
            for (int k = 0; k < nbb; ++k)
            {
                const size_t K = (size_t)k;
                const float mk = mask[K] * wIn;
                if (k == 0 || k == nbb - 1)
                {
                    const int j = k == 0 ? 0 : 1;
                    base[2 * k] = s[j] * mk + GR[K] * glS; base[2 * k + 1] = 0.0f;
                    s[j] = ZR[K];
                }
                else
                {
                    base[2 * k] = s[2 * k] * mk + GR[K] * glS;
                    base[2 * k + 1] = s[2 * k + 1] * mk + GI[K] * glS;
                    s[2 * k] = ZR[K]; s[2 * k + 1] = ZI[K];
                }
            }
        }
        wf = (wf + 1) % Fc;
        if (dispDue) updateDisplay(hopF);
    }

    // the display's feeds: the delay (the shortest is one hop), the loop gain and the wet level, on the grid
    void updateDisplay(float hopF)
    {
        const int nbb = nb;
        const float refMag = 0.318f * (float)N, hopMs = 1.0f / hopF, maxMs = (float)dMax * hopMs;
        for (int k = 1; k < nbb - 1; ++k)
        {
            const size_t K = (size_t)k;
            const float zl = std::sqrt(zr[0][K] * zr[0][K] + zi[0][K] * zi[0][K]), zrr = std::sqrt(zr[1][K] * zr[1][K] + zi[1][K] * zi[1][K]);
            wetM[K] = 20.0f * std::log10(std::max(zl, zrr) / refMag + 1e-6f);
            effL[K] = clampv(tauMs[0][K], hopMs, maxMs);
            effR[K] = clampv(tauMs[1][K], hopMs, maxMs);
        }
        effL[0] = effL[1]; effR[0] = effR[1]; wetM[0] = wetM[1] = -120.0f;
        effL[(size_t)nbb - 1] = effL[(size_t)nbb - 2]; effR[(size_t)nbb - 1] = effR[(size_t)nbb - 2]; wetM[(size_t)nbb - 1] = -120.0f;
        for (int g = 0; g < kGrid; ++g)
        {
            const int lo = binCellLo[(size_t)g], hi = binCellHi[(size_t)g];
            float dl, dr, fb, wt;
            if (hi >= lo)
            {
                dl = dr = fb = 0.0f; wt = -120.0f;
                for (int k = lo; k <= hi; ++k) { dl += effL[(size_t)k]; dr += effR[(size_t)k]; fb += gk[(size_t)k]; wt = std::max(wt, wetM[(size_t)k]); }
                const float inv = 1.0f / (float)(hi - lo + 1);
                dl *= inv; dr *= inv; fb *= inv;
            }
            else
            {
                const double pos = clampv(gridFreq(g) * (double)N / sr, 1.0, (double)(nbb - 2));
                const int k0 = (int)pos; const float fr0 = (float)(pos - k0);
                const int k1 = std::min(k0 + 1, nbb - 2);
                dl = effL[(size_t)k0] + (effL[(size_t)k1] - effL[(size_t)k0]) * fr0;
                dr = effR[(size_t)k0] + (effR[(size_t)k1] - effR[(size_t)k0]) * fr0;
                fb = gk[(size_t)k0] + (gk[(size_t)k1] - gk[(size_t)k0]) * fr0;
                wt = wetM[(size_t)k0] + (wetM[(size_t)k1] - wetM[(size_t)k0]) * fr0;
            }
            dDelayL[g].store(dl, std::memory_order_relaxed); dDelayR[g].store(dr, std::memory_order_relaxed);
            dFb[g].store(fb, std::memory_order_relaxed); dWet[g].store(wt, std::memory_order_relaxed);
        }
        timeFeed.store(std::exp(ltS), std::memory_order_relaxed);
        freezeFeed.store(frz, std::memory_order_relaxed);
        dispVer.store(dispVer.load(std::memory_order_relaxed) + 1, std::memory_order_release);
    }

    // ---- state ----
    Settings S;
    Transport tr;
    double sr = 48000.0;
    int maxN = 8192, N = 2048, H = 512, nb = 1025, dMax = 400, Fc = 403, wf = 0, curIdx = 2;
    STFT stft[kNumSizes];
    DelayLine dry[2];
    std::vector<float> ring[2];
    float dryB[2][kChunk];
    float sinT[4096], cosT[4096];

    bool settingsSeen = false, firstFrame = true, shiftWas = false;
    float mixS = 0.4f, outS = 1.0f, smoothK = 0.0f, fadeG = 1.0f, fadeStep = 0.0f, inG = 1.0f, inStep = 0.0f;
    int fadeState = 0, holdLeft = 0;
    float kT = 0, kP = 0, kSlew = 0, xfStep = 1.0f, frzStep = 0.0f;
    float ltS = 0, fbS = 0, fbtS = 0, dampS = 0, shiftS = 0, blurS = 0, widthS = 0, tiltS = 0, scatS = 0, lowS = 0, highS = 0, frz = 0, glS = 1.0f;
    int dispCounter = 0;
    std::atomic<uint32_t> seedReq { kDefaultSeed };
    uint32_t rndBuiltSeed = 0;

    std::vector<float> dcur[2], xf[2], blurM[2], lastPh[2], synPh[2], psi[2], tauMs[2];
    std::vector<int> idxCur[2], idxPrev[2];
    std::vector<uint32_t> rs[2];
    std::vector<float> lf, octK, uTab, fHz, rndA, rndB, mask, gk, fr, fi, outMag, outAdv, wetM, effL, effR;
    std::vector<float> gr[2], gi[2], zr[2], zi[2];   // per channel: the loop's signal and the output, before they are written
    std::vector<int> binCellLo, binCellHi;

    std::atomic<int> latencyNow { 2048 }, hopNow { 512 };
    std::atomic<float> dDelayL[kGrid], dDelayR[kGrid], dFb[kGrid], dWet[kGrid];
    std::atomic<uint32_t> dispVer { 0 };
    std::atomic<float> timeFeed { 400.0f }, freezeFeed { 0.0f };
};

}} // namespace pump::blur
