// pump VAULT: the convolver. Zero-latency, non-uniform partitioned convolution of a stereo input with a true-stereo
// (2 x 2) response of up to about 20 s.
//
// The response is split by lag:
//   lag 0 .. 127            a direct form FIR (the "head"), computed sample by sample, so nothing is delayed;
//   five FFT stages         blocks of 64, 256, 1024, 4096 and 16384 samples. A stage with blocks of B samples starts at
//                           lag 2B (stage 1: 128, then 512, 2048, 8192, 32768) and covers six partitions (the last stage
//                           as many as the response needs). Starting at 2B gives the stage a whole block to compute the
//                           result for the next one, so its work is spread over the block (a few FFT or multiply-add
//                           units per 64-sample tick) and no single call to the plugin ever does a big FFT.
// A response change is a crossfade: every stage swaps to the new response at its own block boundary and fades over
// max(B, 2048) samples (the head over 2048), so the new response arrives early part first and every stage is
// click-free. The input history in the stages is shared between the old and the new response, so the new response
// sounds as if it had been loaded all along. New responses come in through an atomic pointer; the ones the audio
// thread lets go of go back through a queue and are freed by the thread that sends the next one.
// Framework-free; prepare(), makeKernel() and setKernel() are for non-audio threads.
#pragma once

#include "VaultIr.hpp"
#include "dsp/FFT.hpp"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <memory>
#include <vector>

namespace pump { namespace vault {

constexpr int kTick = 64;
constexpr int kHeadTaps = 128;
constexpr int kStages = 5;
constexpr int kStageB[kStages] = { 64, 256, 1024, 4096, 16384 };
constexpr int kMidParts = 6;
constexpr int kGroup = 4;               // partitions per multiply-add unit
constexpr int kRingN = 1 << 16;         // input history (at least twice the largest block)
constexpr int kFadeTable = 16384;
constexpr int kHeadFade = 2048;

inline int stageStart(int s) { return 2 * kStageB[s]; }
inline int stageFade(int s) { return std::max(kStageB[s], 2048); }
// partitions of stage s for a response of `taps` samples
inline int stageParts(int taps, int s)
{
    const int S = stageStart(s);
    if (taps <= S) return 0;
    const int n = (taps - S + kStageB[s] - 1) / kStageB[s];
    return s < kStages - 1 ? std::min(n, kMidParts) : n;
}

inline const std::vector<float>& fadeTable()   // 0 -> 1, raised cosine, kFadeTable + 1 points
{
    static const std::vector<float> t = []() {
        std::vector<float> v((size_t)kFadeTable + 1);
        for (int i = 0; i <= kFadeTable; ++i) v[(size_t)i] = (float)(0.5 - 0.5 * std::cos(kPi * (double)i / kFadeTable));
        return v;
    }();
    return t;
}

struct Kernel {
    struct Stage { int n = 0; std::vector<AlignedBuffer> spec[4]; };
    int taps = 0, layout = 0, headLen = 0;      // layout: 0 none, 1 mono, 2 stereo, 3 true stereo
    std::vector<float> head[4];                 // [c], c = out * 2 + in
    Stage stage[kStages];
    bool has(int c) const { return layout == 3 || (layout >= 1 && (c == 0 || c == 3)); }
    int source(int c) const { return layout == 1 && c == 3 ? 0 : c; }   // a mono response is stored once
};
using KernelPtr = std::unique_ptr<Kernel>;

// Spectra of a shaped response. Any thread but the audio thread.
inline KernelPtr makeKernel(const Shaped& sh, int maxTaps)
{
    KernelPtr k(new Kernel());
    k->layout = sh.layout;
    k->taps = std::min(sh.taps, maxTaps);
    if (k->layout == 0 || k->taps <= 0) { k->layout = 0; k->taps = 0; return k; }
    k->headLen = std::min(k->taps, kHeadTaps);
    for (int c = 0; c < 4; ++c)
    {
        if (sh.ch[c].empty()) continue;
        k->head[c].assign((size_t)kHeadTaps, 0.0f);
        for (int i = 0; i < k->headLen; ++i) k->head[c][(size_t)i] = sh.ch[c][(size_t)i];
    }
    for (int s = 0; s < kStages; ++s)
    {
        Kernel::Stage& st = k->stage[s];
        st.n = stageParts(k->taps, s);
        if (st.n == 0) continue;
        const int B = kStageB[s], N = 2 * B;
        RealFFT fft(N);
        AlignedBuffer t((size_t)N);
        for (int c = 0; c < 4; ++c)
        {
            if (sh.ch[c].empty()) continue;
            st.spec[c].reserve((size_t)st.n);
            for (int p = 0; p < st.n; ++p)
            {
                t.clear();
                const long from = (long)stageStart(s) + (long)p * B;
                const long cnt = std::min<long>(B, (long)k->taps - from);
                for (long i = 0; i < cnt; ++i) t[(size_t)i] = sh.ch[c][(size_t)(from + i)];
                AlignedBuffer sp((size_t)N);
                fft.forwardU(t.data(), sp.data());
                st.spec[c].push_back(std::move(sp));
            }
        }
    }
    return k;
}

class Convolver {
public:
    Convolver() { fadeTable(); }
    Convolver(const Convolver&) = delete;
    Convolver& operator=(const Convolver&) = delete;
    ~Convolver() { dropKernels(); }

    // Not on the audio thread. maxTaps: the longest response that will be loaded.
    void prepare(int maxTaps)
    {
        dropKernels();
        maxTaps_ = std::max(maxTaps, 256);
        for (int s = 0; s < kStages; ++s)
        {
            St& st = st_[s];
            const int B = kStageB[s], N = 2 * B;
            st.B = B; st.N = N;
            st.D = std::max(1, stageParts(maxTaps_, s));
            st.fft.setup(N);
            for (int c = 0; c < 2; ++c)
            {
                st.fdl[c].clear();
                for (int p = 0; p < st.D; ++p) st.fdl[c].emplace_back((size_t)N);
                st.frame[c].resize((size_t)N);
            }
            st.acc.resize((size_t)N); st.tmp.resize((size_t)N);
            for (int a = 0; a < 2; ++a) for (int b = 0; b < 2; ++b) for (int o = 0; o < 2; ++o) st.res[a][b][o].resize((size_t)B);
        }
        for (int c = 0; c < 2; ++c) { std::fill(ring_[c], ring_[c] + kRingN, 0.0f); std::fill(hist_[c], hist_[c] + kHeadTaps - 1 + kTick, 0.0f); }
        cur_ = new Kernel();   // an empty response: silence until the first one arrives
        resetState();
    }
    int maxTaps() const { return maxTaps_; }
    int latency() const { return 0; }

    // Back to silence (no input history, no tail). Keeps the response. Not on the audio thread.
    void reset()
    {
        for (int c = 0; c < 2; ++c) { std::fill(ring_[c], ring_[c] + kRingN, 0.0f); std::fill(hist_[c], hist_[c] + kHeadTaps - 1 + kTick, 0.0f); }
        resetState();
    }

    // A new response, from a non-audio thread. Too long for prepare()'s maxTaps: dropped.
    void setKernel(KernelPtr k)
    {
        collect();
        if (!k || k->taps > maxTaps_) return;
        delete incoming_.exchange(k.release(), std::memory_order_acq_rel);
    }
    // Straight in (not while the audio thread runs).
    void installNow(KernelPtr k)
    {
        if (!k || k->taps > maxTaps_) return;
        collect();
        delete incoming_.exchange(nullptr);
        delete next_; next_ = nullptr;
        delete cur_; cur_ = k.release();
        resetState();
    }
    void collect() { Kernel* k = nullptr; while (retired_.pop(k)) delete k; }
    bool swapping() const { return next_ != nullptr || incoming_.load(std::memory_order_acquire) != nullptr; }
    int currentTaps() const { return cur_ ? cur_->taps : 0; }

    // Wet output of the two inputs, in place or not (outputs are overwritten). Any block size.
    void process(const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        int done = 0;
        while (done < n)
        {
            if (!next_) pollIncoming();
            const int chunk = std::min(n - done, kTick - phase_);
            chunk_(inL + done, inR + done, outL + done, outR + done, chunk);
            phase_ += chunk; pos_ += chunk; done += chunk;
            if (phase_ == kTick) { phase_ = 0; onTick(); }
        }
    }

private:
    struct St {
        int B = 64, N = 128, D = 1;
        RealFFT fft;
        std::vector<AlignedBuffer> fdl[2];
        AlignedBuffer frame[2], acc, tmp;
        AlignedBuffer res[2][2][2];          // [set][kernel slot][out]; set rsel is being read, the other written
        int rsel = 0, fdlPos = 0;
        // the running cycle
        int cycK = 1, cycFadePos = 0;
        const Kernel* kk[2] = { nullptr, nullptr };
        int readyK = 1, readyFadePos = 0;
        int U = 0, unitsDone = 0;
        int taskO[4] = {}, taskSlot[4] = {}, taskGroups[4] = {}, taskStart[4] = {}, numTasks = 0;
        // response change
        bool fading = false, adopted = false, clean = false;
        int fadePos = 0;
    };

    void dropKernels()
    {
        collect();
        delete incoming_.exchange(nullptr);
        if (next_ && next_ != cur_) delete next_;
        next_ = nullptr;
        delete cur_; cur_ = nullptr;
        delete limbo_; limbo_ = nullptr;
    }

    void resetState()
    {
        pos_ = 0; phase_ = 0;
        for (int s = 0; s < kStages; ++s)
        {
            St& st = st_[s];
            for (int c = 0; c < 2; ++c) { for (auto& b : st.fdl[c]) b.clear(); st.frame[c].clear(); }
            st.acc.clear(); st.tmp.clear();
            for (int a = 0; a < 2; ++a) for (int b = 0; b < 2; ++b) for (int o = 0; o < 2; ++o) st.res[a][b][o].clear();
            st.rsel = 0; st.fdlPos = 0; st.readyK = 1; st.readyFadePos = 0;
            st.fading = st.adopted = st.clean = false; st.fadePos = 0;
        }
        headFadePos_ = 0; headAdopted_ = false;
        if (next_) { delete next_; next_ = nullptr; }
        for (int s = 0; s < kStages; ++s) startCycle(s);
    }

    void pollIncoming()
    {
        if (limbo_ && retired_.push(limbo_)) limbo_ = nullptr;
        if (limbo_ || !retired_.hasSpace() || incoming_.load(std::memory_order_relaxed) == nullptr) return;
        next_ = incoming_.exchange(nullptr, std::memory_order_acq_rel);
        if (!next_) return;
        headFadePos_ = 0; headAdopted_ = false;
        for (auto& st : st_) { st.fading = st.adopted = st.clean = false; st.fadePos = 0; }
    }

    void finishSwap()
    {
        Kernel* old = cur_;
        cur_ = next_; next_ = nullptr;
        for (auto& st : st_) { st.fading = st.adopted = st.clean = false; st.fadePos = 0; }
        headAdopted_ = false; headFadePos_ = 0;
        if (!retired_.push(old)) limbo_ = old;
    }

    // ---- per chunk (up to 64 samples, never across a tick) ----
    void headRun(const Kernel* k, int chunk, float out[2][kTick])
    {
        for (int o = 0; o < 2; ++o) std::fill(out[o], out[o] + chunk, 0.0f);
        if (!k || k->layout == 0) return;
        for (int c = 0; c < 4; ++c)
        {
            if (!k->has(c)) continue;
            const float* h = k->head[k->source(c)].data();
            const float* x = hist_[c & 1] + (kHeadTaps - 1);
            float* y = out[c >> 1];
            for (int t = 0; t < k->headLen; ++t)
            {
                const float a = h[t];
                if (a == 0.0f) continue;
                const float* xs = x - t;
                for (int j = 0; j < chunk; ++j) y[j] += a * xs[j];
            }
        }
    }

    void chunk_(const float* inL, const float* inR, float* outL, float* outR, int chunk)
    {
        const float* in[2] = { inL, inR };
        // input history
        for (int c = 0; c < 2; ++c)
        {
            for (int j = 0; j < chunk; ++j) ring_[c][(size_t)((pos_ + j) & (kRingN - 1))] = in[c][j];
            std::memcpy(hist_[c] + (kHeadTaps - 1), in[c], sizeof(float) * (size_t)chunk);
        }
        float out[2][kTick];
        // the head, with a crossfade while a new response comes in
        if (next_ && !headAdopted_)
        {
            float o2[2][kTick];
            headRun(cur_, chunk, out);
            headRun(next_, chunk, o2);
            const std::vector<float>& tb = fadeTable();
            for (int j = 0; j < chunk; ++j)
            {
                const float w = tb[(size_t)(std::min(headFadePos_ + j, kHeadFade) * (kFadeTable / kHeadFade))];
                out[0][j] += (o2[0][j] - out[0][j]) * w; out[1][j] += (o2[1][j] - out[1][j]) * w;
            }
            headFadePos_ += chunk;
            if (headFadePos_ >= kHeadFade) { headAdopted_ = true; checkSwapDone(); }
        }
        else headRun(next_ && headAdopted_ ? next_ : cur_, chunk, out);
        // the stages' results for this block
        for (int s = 0; s < kStages; ++s)
        {
            St& st = st_[s];
            const int q = (int)(pos_ & (st.B - 1));
            AlignedBuffer(*r)[2] = st.res[st.rsel];
            if (st.readyK == 1)
            {
                for (int o = 0; o < 2; ++o)
                {
                    const float* a = r[0][o].data() + q;
                    float* y = out[o];
                    for (int j = 0; j < chunk; ++j) y[j] += a[j];
                }
            }
            else
            {
                const std::vector<float>& tb = fadeTable();
                const int F = stageFade(s), mul = kFadeTable / F;
                for (int o = 0; o < 2; ++o)
                {
                    const float* a = r[0][o].data() + q;
                    const float* b = r[1][o].data() + q;
                    float* y = out[o];
                    for (int j = 0; j < chunk; ++j)
                    {
                        const float w = tb[(size_t)(std::min(st.readyFadePos + q + j, F) * mul)];
                        y[j] += a[j] + (b[j] - a[j]) * w;
                    }
                }
            }
        }
        std::memcpy(outL, out[0], sizeof(float) * (size_t)chunk);
        std::memcpy(outR, out[1], sizeof(float) * (size_t)chunk);
        // slide the head's history
        for (int c = 0; c < 2; ++c) std::memmove(hist_[c], hist_[c] + chunk, sizeof(float) * (size_t)(kHeadTaps - 1));
    }

    void checkSwapDone()
    {
        if (!next_ || !headAdopted_) return;
        for (const auto& st : st_) if (!st.clean) return;
        finishSwap();
    }

    // ---- per tick ----
    void onTick()
    {
        for (int s = 0; s < kStages; ++s)
        {
            St& st = st_[s];
            const int inBlock = (int)(pos_ & (st.B - 1));
            if (inBlock == 0)
            {
                runUnitsTo(st, s, st.U);   // finish this cycle
                st.rsel ^= 1;              // its results are now the ones being read...
                st.readyK = st.cycK; st.readyFadePos = st.cycFadePos;
                startCycle(s);             // ...and the next cycle starts, into the other set
            }
            else
            {
                const int ticks = st.B / kTick, t = inBlock / kTick;
                runUnitsTo(st, s, (st.U * t + ticks - 1) / ticks);
            }
        }
        checkSwapDone();
    }

    void startCycle(int s)
    {
        St& st = st_[s];
        // response change: this stage joins it at the start of a cycle
        if (next_ && !st.adopted && !st.fading) { st.fading = true; st.fadePos = 0; }
        if (st.fading)
        {
            st.cycK = 2; st.kk[0] = cur_; st.kk[1] = next_; st.cycFadePos = st.fadePos;
            st.fadePos += st.B;
            if (st.fadePos >= stageFade(s)) { st.fading = false; st.adopted = true; }
        }
        else
        {
            st.cycK = 1; st.kk[0] = (next_ && st.adopted) ? next_ : cur_; st.kk[1] = nullptr; st.cycFadePos = 0;
            if (st.adopted) st.clean = true;
        }
        // the frame: the last 2B samples of input
        for (int c = 0; c < 2; ++c)
        {
            float* f = st.frame[c].data();
            const long start = (long)pos_ - st.N;
            for (int i = 0; i < st.N; ++i) f[i] = ring_[c][(size_t)((start + i) & (kRingN - 1))];
        }
        st.fdlPos = (st.fdlPos + 1) % st.D;
        // the work of this cycle: two forward transforms, then per output side and response a few multiply-add
        // groups and an inverse transform
        AlignedBuffer(*w)[2] = st.res[st.rsel ^ 1];
        st.numTasks = 0; st.U = 2;
        for (int o = 0; o < 2; ++o)
            for (int k = 0; k < st.cycK; ++k)
            {
                const Kernel* kn = st.kk[k];
                if (!kn || kn->layout == 0 || kn->stage[s].n == 0) { w[k][o].clear(); continue; }
                const int t = st.numTasks++;
                st.taskO[t] = o; st.taskSlot[t] = k;
                st.taskGroups[t] = (kn->stage[s].n + kGroup - 1) / kGroup;
                st.taskStart[t] = st.U;
                st.U += st.taskGroups[t] + 1;
            }
        st.unitsDone = 0;
    }

    void runUnitsTo(St& st, int s, int target)
    {
        target = std::min(target, st.U);
        while (st.unitsDone < target) { runUnit(st, s, st.unitsDone); ++st.unitsDone; }
    }

    void runUnit(St& st, int s, int u)
    {
        if (u < 2) { st.fft.forwardU(st.frame[u].data(), st.fdl[u][(size_t)st.fdlPos].data()); return; }
        int t = st.numTasks - 1;
        while (t > 0 && st.taskStart[t] > u) --t;
        const int g = u - st.taskStart[t];
        const int o = st.taskO[t];
        const Kernel* kn = st.kk[st.taskSlot[t]];
        const Kernel::Stage& ks = kn->stage[s];
        if (g == st.taskGroups[t])
        {
            st.fft.inverseU(st.acc.data(), st.tmp.data());
            AlignedBuffer& dst = st.res[st.rsel ^ 1][st.taskSlot[t]][o];
            std::memcpy(dst.data(), st.tmp.data() + st.B, sizeof(float) * (size_t)st.B);
            return;
        }
        if (g == 0) st.acc.clear();
        const float scale = 1.0f / (float)st.N;
        const int p1 = std::min(ks.n, (g + 1) * kGroup);
        for (int p = g * kGroup; p < p1; ++p)
        {
            const int slot = ((st.fdlPos - p) % st.D + st.D) % st.D;
            for (int in = 0; in < 2; ++in)
            {
                const int c = o * 2 + in;
                if (!kn->has(c)) continue;
                st.fft.convolveAccumulate(st.fdl[in][(size_t)slot].data(), ks.spec[kn->source(c)][(size_t)p].data(), st.acc.data(), scale);
            }
        }
    }

    St st_[kStages];
    float ring_[2][kRingN] = {};
    float hist_[2][kHeadTaps - 1 + kTick] = {};
    int64_t pos_ = 0;
    int phase_ = 0, maxTaps_ = 0, headFadePos_ = 0;
    bool headAdopted_ = false;
    Kernel* cur_ = nullptr;                     // owned; the audio thread's
    Kernel* next_ = nullptr;                    // a response being faded in
    Kernel* limbo_ = nullptr;                   // let go of, waiting for room in the queue
    std::atomic<Kernel*> incoming_ { nullptr }; // the next one, waiting for the audio thread
    SpscPtrQueue<Kernel, 16> retired_;
};

}} // namespace pump::vault
