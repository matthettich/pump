// pump VAULT: the effect around the convolver, and the thread that makes responses.
//
// Engine (audio thread): input -> PRE-DELAY -> convolver -> FREEZE -> MOD -> GATE -> DUCK -> WIDTH -> MIX / OUTPUT.
// GATE and DUCK follow the dry input. MIX is equal power and exactly the dry input at 0. No latency: the convolver
// has none, so the wet and dry paths line up sample for sample.
//
// IrManager (its own thread): reads a file or renders a built-in space, reshapes it when a shaping parameter has
// settled, builds the convolver's spectra and the window's pictures, and hands the response over (the convolver
// crossfades to it). A file that is missing or damaged leaves the chosen built-in space in use, with the reason kept.
#pragma once

#include "VaultConv.hpp"
#include "dsp/Fx.hpp"
#include "dsp/Tempo.hpp"
#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

namespace pump { namespace vault {

struct Settings {
    double predelayMs = 0.0;
    bool sync = false;
    int note = kNote16;
    double width = 100.0, mod = 0.0;
    bool freeze = false;
    double duck = 0.0, duckRelease = 250.0, thresh = -30.0, gate = kGateOff;
    double mix = 30.0, outDb = 0.0;
};

class Engine {
public:
    Engine() = default;
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    // Not on the audio thread. Allocates the convolver for responses up to 20 s (at most kMaxIrTaps).
    void prepare(double sampleRate)
    {
        sr = sampleRate > 8000.0 ? sampleRate : 48000.0;
        maxTaps_ = (int)std::min<double>(kMaxIrTaps, std::floor(kMaxIrSeconds * sr));
        conv.prepare(maxTaps_);
        pdL.setMax((int)(0.5 * sr) + 8); pdR.setMax((int)(0.5 * sr) + 8);
        pdL.clear(); pdR.clear();
        modL.setMax((int)(0.012 * sr) + 8); modR.setMax((int)(0.012 * sr) + 8);
        modL.clear(); modR.clear();
        frzN = std::max(1024, (int)std::lround(2.0 * sr));
        frzBuf[0].assign((size_t)frzN, 0.0f); frzBuf[1].assign((size_t)frzN, 0.0f);
        frzX = std::max(64, (int)std::lround(0.4 * sr));
        frzW = 0; loopActive = false; loopU = 0; frz = 0.0;
        wanderL.setup(sr, 0x1111u); wanderR.setup(sr, 0x2222u);
        wanderL.setRate(0.27); wanderR.setRate(0.33);
        lfoL.reset(0.0); lfoR.reset(0.37); lfoL.setRate(0.19, sr); lfoR.setRate(0.23, sr);
        pdCur = 0.0; mixS.setRamp((int)(0.02 * sr)); outS.setRamp((int)(0.02 * sr));
        mixS.reset(0.0); outS.reset(1.0);
        modAmt = 0.0; gateG = 1.0; duckG = 1.0; dEnvGate = dEnvDuck = 0.0; holdLeft = 0; armed = true;
        settled = false;
        applySettings();
        gateOpenNow.store(0.0f); duckNow.store(1.0f);
    }
    int maxTaps() const { return maxTaps_; }
    int latency() const { return 0; }
    double sampleRate() const { return sr; }

    void setSettings(const Settings& s) { st = s; applySettings(); }
    void setTransport(const Transport& t)
    {
        if (t.bpm == tr.bpm) return;
        tr = t;
        if (st.sync) applySettings();
    }

    // In place: the dry stereo input in, the mix out. Any block size.
    void process(float* L, float* R, int n)
    {
        for (int off = 0; off < n; off += kScratch)
        {
            const int m = std::min(kScratch, n - off);
            run(L + off, R + off, m);
        }
    }

    Convolver conv;
    std::atomic<float> gateOpenNow { 0.0f }, duckNow { 1.0f };   // for the window (1 = open / no reduction)

private:
    static constexpr int kScratch = 1024;

    void applySettings()
    {
        double pd = st.predelayMs;
        if (st.sync) pd = std::min<double>(noteSeconds(std::min(st.note, kMaxSyncNote), tr.bpm) * 1000.0, kMaxSyncedMs);
        pd = std::min(pd, 480.0);
        pdTarget = pd * 0.001 * sr;
        mixS.setTarget(clampv(st.mix, 0.0, 100.0) * 0.01);
        outS.setTarget(dbToGain(clampv(st.outDb, -60.0, 24.0)));
        if (!settled) { mixS.reset(clampv(st.mix, 0.0, 100.0) * 0.01); outS.reset(dbToGain(clampv(st.outDb, -60.0, 24.0))); pdCur = pdTarget; settled = true; }
        widthG = clampv(st.width, 0.0, 200.0) * 0.01;
        modDepth = clampv(st.mod, 0.0, 100.0) * 0.01 * 0.003 * sr;
        modTarget = clampv(st.mod / 8.0, 0.0, 1.0);
        freezeOn = st.freeze;
        duckAmt = clampv(st.duck, 0.0, 100.0) * 0.01;
        duckRelK = tauCoef(clampv(st.duckRelease, 5.0, 3000.0) * 0.001, sr);
        thr = dbToGain(clampv(st.thresh, -80.0, 0.0));
        gateOn = gateActive(st.gate);
        gateHold = (int)(clampv(st.gate, 1.0, 5000.0) * 0.001 * sr);
        if (sr > 0)
        {
            frzStep = 1.0 / (0.08 * sr);
            pdCoef = tauCoef(0.03, sr);
            atkGate = tauCoef(0.0008, sr); relGateOpenK = tauCoef(0.0006, sr); relGateCloseK = tauCoef(0.012, sr);
            envAtk = tauCoef(0.003, sr); envRelGate = tauCoef(0.04, sr);
        }
    }

    static inline float clean(float v) { return std::fabs(v) < 1e6f ? v : 0.0f; }

    void run(float* L, float* R, int n)
    {
        // the dry input, the pre-delay and the convolver
        for (int i = 0; i < n; ++i)
        {
            const float xl = clean(L[i]), xr = clean(R[i]);
            dryL[i] = xl; dryR[i] = xr;
            pdL.push(xl); pdR.push(xr);
            // glide to the pre-delay (a straight integer read once it has arrived)
            if (pdCur != pdTarget)
            {
                pdCur = pdTarget + (pdCur - pdTarget) * pdCoef;
                if (std::fabs(pdCur - pdTarget) < 0.05) pdCur = pdTarget;
            }
            if (pdCur <= 0.0) { inL[i] = xl; inR[i] = xr; }
            else { inL[i] = pdL.readLinear(pdCur); inR[i] = pdR.readLinear(pdCur); }
        }
        conv.process(inL, inR, wetL, wetR, n);
        for (int i = 0; i < n; ++i)
        {
            float wl = clean(wetL[i]), wr = clean(wetR[i]);
            // FREEZE: the last two seconds of the wet signal, looped
            if (freezeOn && !loopActive) { loopActive = true; loopU = 0; loopBase = frzW; }
            if (loopActive)
            {
                frz += freezeOn ? frzStep : -frzStep;
                if (frz >= 1.0) frz = 1.0;
                if (frz <= 0.0) { frz = 0.0; if (!freezeOn) loopActive = false; }
            }
            if (!loopActive) { frzBuf[0][(size_t)frzW] = wl; frzBuf[1][(size_t)frzW] = wr; if (++frzW >= frzN) frzW = 0; }
            else
            {
                const int P = frzN - frzX;
                auto at = [&](int ch, int k) { return frzBuf[ch][(size_t)((loopBase + k) % frzN)]; };
                float ll, lr;
                if (loopU < frzX)
                {
                    const double a = 1.5707963267948966 * (double)loopU / (double)frzX;
                    const float fi = (float)std::sin(a), fo = (float)std::cos(a);
                    ll = at(0, loopU) * fi + at(0, P + loopU) * fo;
                    lr = at(1, loopU) * fi + at(1, P + loopU) * fo;
                }
                else { ll = at(0, loopU); lr = at(1, loopU); }
                if (++loopU >= P) loopU = 0;
                const float f = (float)frz;
                wl += (ll - wl) * f; wr += (lr - wr) * f;
            }
            // MOD: a slowly wandering short delay on each side (un-freezes a static response)
            modL.push(wl); modR.push(wr);
            modAmt += (modTarget - modAmt) * 0.0005;
            if (modTarget == 0.0 && modAmt < 1e-4) modAmt = 0.0;
            if (modAmt > 0.0 || modTarget > 0.0)
            {
                lfoL.advance(); lfoR.advance();
                const double vl = 0.6 * lfoL.sine() + 0.4 * wanderL.next(), vr = 0.6 * lfoR.sine() + 0.4 * wanderR.next();
                const float dl = modL.read(1.0 + modDepth * (1.0 + vl)), dr = modR.read(1.0 + modDepth * (1.0 + vr));
                wl += (dl - wl) * (float)modAmt; wr += (dr - wr) * (float)modAmt;
            }
            // the dry input's level, for GATE and DUCK
            const double a = std::max(std::fabs((double)dryL[i]), std::fabs((double)dryR[i]));
            // GATE: opens on an attack, stays open for its length, closes quickly
            double gTarget = 1.0;
            if (gateOn)
            {
                dEnvGate = a > dEnvGate ? a + (dEnvGate - a) * atkGate : a + (dEnvGate - a) * envRelGate;
                if (dEnvGate >= thr && armed) { armed = false; holdLeft = gateHold; }
                if (dEnvGate < thr * 0.5) armed = true;
                if (holdLeft > 0) --holdLeft;
                gTarget = holdLeft > 0 ? 1.0 : 0.0;
            }
            else { holdLeft = 0; armed = true; }
            gateG = gTarget + (gateG - gTarget) * (gTarget > gateG ? relGateOpenK : relGateCloseK);
            if (gateG < 1e-6 && gTarget == 0.0) gateG = 0.0;
            if (gateG > 0.999999) gateG = 1.0;
            // DUCK: the wet signal gives way to the dry one
            double dg = 1.0;
            if (duckAmt > 0.0)
            {
                dEnvDuck = a > dEnvDuck ? a + (dEnvDuck - a) * envAtk : a + (dEnvDuck - a) * duckRelK;
                const double lvl = 20.0 * std::log10(std::max(dEnvDuck, 1e-9));
                const double over = clampv((lvl - st.thresh) / 12.0, 0.0, 1.0);
                const double s = over * over * (3.0 - 2.0 * over);
                dg = dbToGain(-30.0 * duckAmt * s);
            }
            else dEnvDuck = a;
            duckG = dg;
            const float g = (float)(gateG * duckG);
            wl *= g; wr *= g;
            // WIDTH
            if (widthG != 1.0)
            {
                const float m = 0.5f * (wl + wr), s = 0.5f * (wl - wr) * (float)widthG;
                wl = m + s; wr = m - s;
            }
            // MIX (equal power; the dry input untouched at 0) and OUTPUT
            const double mx = mixS.next();
            const float dg2 = mx <= 0.0 ? 1.0f : (mx >= 1.0 ? 0.0f : (float)std::cos(1.5707963267948966 * mx));
            const float wg = mx <= 0.0 ? 0.0f : (mx >= 1.0 ? 1.0f : (float)std::sin(1.5707963267948966 * mx));
            const float og = (float)outS.next();
            float ol = (dg2 * dryL[i] + wg * wl) * og, orr = (dg2 * dryR[i] + wg * wr) * og;
            if (!(std::fabs(ol) < 1e6f)) ol = 0.0f;
            if (!(std::fabs(orr) < 1e6f)) orr = 0.0f;
            if (std::fabs(ol) < 1e-30f) ol = 0.0f;
            if (std::fabs(orr) < 1e-30f) orr = 0.0f;
            L[i] = ol; R[i] = orr;
        }
        gateOpenNow.store((float)gateG, std::memory_order_relaxed);
        duckNow.store((float)duckG, std::memory_order_relaxed);
    }

    double sr = 48000.0;
    int maxTaps_ = 0;
    Settings st;
    Transport tr;
    bool settled = false;
    fx::FracDelay pdL, pdR, modL, modR;
    double pdTarget = 0.0, pdCur = 0.0, pdCoef = 0.0;
    LinearSmoother mixS, outS;
    double widthG = 1.0, modDepth = 0.0, modTarget = 0.0, modAmt = 0.0;
    fx::Lfo lfoL, lfoR;
    fx::Wander wanderL, wanderR;
    // freeze
    std::vector<float> frzBuf[2];
    int frzN = 1, frzX = 1, frzW = 0, loopU = 0, loopBase = 0;
    bool loopActive = false, freezeOn = false;
    double frz = 0.0, frzStep = 0.001;
    // dynamics
    double duckAmt = 0.0, duckRelK = 0.0, thr = 0.03, envAtk = 0.0, envRelGate = 0.0, atkGate = 0.0, relGateOpenK = 0.0, relGateCloseK = 0.0;
    double dEnvGate = 0.0, dEnvDuck = 0.0, gateG = 0.0, duckG = 1.0;
    bool gateOn = false, armed = true;
    int gateHold = 0, holdLeft = 0;
    float dryL[kScratch], dryR[kScratch], inL[kScratch], inR[kScratch], wetL[kScratch], wetR[kScratch];
};

// ------------------------------------------------------------------------------------------------------------------------

class IrManager {
public:
    struct Info {
        std::string name, path, error;
        bool fileLoaded = false, fallback = false;
        int channels = 0, taps = 0;
        double fileRate = 0.0, seconds = 0.0;
        unsigned serial = 0;
    };

    // `shapeFn` is read on the worker thread: it must only read atomics.
    IrManager(Convolver& c, std::function<Shape()> shapeFn) : conv(c), shapeFn_(std::move(shapeFn)) {}
    IrManager(const IrManager&) = delete;
    IrManager& operator=(const IrManager&) = delete;
    ~IrManager() { stop(); }

    void start()
    {
        if (worker_.joinable()) return;
        quit_ = false;
        worker_ = std::thread([this] { loop(); });
    }
    void stop()
    {
        { std::lock_guard<std::mutex> g(m_); quit_ = true; }
        cv_.notify_all();
        if (worker_.joinable()) worker_.join();
    }

    // The host rate and the longest response the convolver takes (after Engine::prepare).
    void setFormat(double sr, int maxTaps)
    {
        { std::lock_guard<std::mutex> g(m_); rate_ = sr; maxTaps_ = maxTaps; dirty_ = true; }
        cv_.notify_all();
    }
    // The file the FILE source uses ("" = none). Read and decoded on the worker thread.
    void setFile(const std::string& path)
    {
        { std::lock_guard<std::mutex> g(m_); path_ = path; fileGen_++; dirty_ = true; }
        cv_.notify_all();
    }
    void poke() { { std::lock_guard<std::mutex> g(m_); dirty_ = true; } cv_.notify_all(); }
    std::mutex& engineMutex() { return em_; }

    Info info() const { std::lock_guard<std::mutex> g(m_); return info_; }
    unsigned serial() const { return serial_.load(std::memory_order_acquire); }
    std::shared_ptr<const Display> display() const { std::lock_guard<std::mutex> g(m_); return display_; }
    // True when the response in use is the one the current settings ask for.
    bool settled() const
    {
        std::lock_guard<std::mutex> g(m_);
        return !busy_ && !dirty_ && built_ && lastShape_ == shapeFn_();
    }
    bool waitSettled(int timeoutMs) const
    {
        const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        while (std::chrono::steady_clock::now() < end)
        {
            if (settled()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        return settled();
    }

    // One build on the calling thread (for tests and tools; not while the worker runs).
    void buildNow() { build(shapeFn_()); }

private:
    void loop()
    {
        std::unique_lock<std::mutex> lk(m_);
        while (!quit_)
        {
            cv_.wait_for(lk, std::chrono::milliseconds(12));
            if (quit_) break;
            if (rate_ < 8000.0 || maxTaps_ < 256) continue;   // not set up yet
            Shape s = shapeFn_();
            const bool force = dirty_;
            if (!force && built_ && s == lastShape_) continue;
            busy_ = true;
            // a moving control: wait until it has stopped for a moment
            for (;;)
            {
                cv_.wait_for(lk, std::chrono::milliseconds(30));
                if (quit_) break;
                const Shape s2 = shapeFn_();
                if (s2 == s) break;
                s = s2;
            }
            if (quit_) break;
            dirty_ = false;
            lk.unlock();
            build(s);
            lk.lock();
            busy_ = false;
        }
        busy_ = false;
    }

    void build(const Shape& s)
    {
        double sr; int maxTaps; std::string path; unsigned gen;
        { std::lock_guard<std::mutex> g(m_); sr = rate_; maxTaps = maxTaps_; path = path_; gen = fileGen_; }
        Info info;
        info.path = path;
        try
        {
            if (sr < 8000.0 || maxTaps < 256) return;
            const Raw* raw = nullptr;
            int srcKey = -1;
            if (s.source == kFromFile)
            {
                if (path.empty()) info.error = "no file chosen: using the built-in space";
                else
                {
                    if (gen != loadedGen_)
                    {
                        std::string why;
                        fileRaw_ = readIrFile(path, why);
                        fileErr_ = fileRaw_.ok() ? std::string() : (why.empty() ? std::string("couldn't read the file") : why);
                        if (!fileRaw_.ok()) fileRaw_ = Raw();
                        loadedGen_ = gen;
                        cacheKey_ = -2;
                    }
                    if (fileRaw_.ok()) { raw = &fileRaw_; srcKey = 1000000 + (int)(loadedGen_ & 0xFFFFF); }
                    else info.error = fileErr_ + ": using the built-in space";
                }
            }
            if (!raw)
            {
                const int li = clampv(s.lib, 0, (int)kNumLib - 1);
                if (libIdx_ != li || libRate_ != sr || !libRaw_.ok()) { libRaw_ = generateLibrary(li, sr); libIdx_ = li; libRate_ = sr; }
                raw = &libRaw_; srcKey = li;
                info.name = kLibNames[li];
                info.fallback = s.source == kFromFile;
            }
            else
            {
                info.name = pathUtf8(utf8Path(path).stem());
                info.fileLoaded = true;
            }
            info.channels = (int)raw->ch.size();
            info.fileRate = raw->rate;
            // resample + stretch (cached: only a change of source, rate or STRETCH redoes it)
            const long skey = (long)srcKey * 100003L + (long)std::lround(std::log2((double)s.stretch) * 1000.0 + 5000.0);
            if (cacheKey_ != skey || cacheRate_ != sr || cache_.ch.empty()) { cache_ = resampleSource(*raw, sr, (double)s.stretch); cacheKey_ = skey; cacheRate_ = sr; }
            const Shaped sh = shapeIr(cache_, s, maxTaps);
            auto disp = makeDisplay(sh);
            KernelPtr k = makeKernel(sh, maxTaps);
            info.taps = sh.taps; info.seconds = sh.rate > 0 ? (double)sh.taps / sh.rate : 0.0;
            {
                std::lock_guard<std::mutex> eg(em_);
                conv.setKernel(std::move(k));
            }
            std::lock_guard<std::mutex> g(m_);
            display_ = disp;
            info.serial = ++serialN_;
            info_ = info;
            lastShape_ = s; built_ = true;
            serial_.store(info.serial, std::memory_order_release);
        }
        catch (const std::exception& e)
        {
            std::lock_guard<std::mutex> g(m_);
            info_.error = std::string("couldn't build the response: ") + e.what();
            info_.serial = ++serialN_; serial_.store(info_.serial, std::memory_order_release);
            lastShape_ = s; built_ = true;
        }
        catch (...)
        {
            std::lock_guard<std::mutex> g(m_);
            info_.error = "couldn't build the response";
            info_.serial = ++serialN_; serial_.store(info_.serial, std::memory_order_release);
            lastShape_ = s; built_ = true;
        }
    }

    Convolver& conv;
    std::function<Shape()> shapeFn_;
    mutable std::mutex m_;
    std::mutex em_;
    std::condition_variable cv_;
    std::thread worker_;
    bool quit_ = false, dirty_ = true, busy_ = false, built_ = false;
    double rate_ = 0.0;
    int maxTaps_ = 0;
    std::string path_;
    unsigned fileGen_ = 1;
    Shape lastShape_;
    Info info_;
    std::shared_ptr<const Display> display_;
    std::atomic<unsigned> serial_ { 0 };
    unsigned serialN_ = 0;
    // (worker thread only)
    Raw fileRaw_, libRaw_;
    std::string fileErr_;
    unsigned loadedGen_ = 0;
    int libIdx_ = -1;
    double libRate_ = 0.0, cacheRate_ = 0.0;
    long cacheKey_ = -1;
    Resampled cache_;
};

}} // namespace pump::vault
