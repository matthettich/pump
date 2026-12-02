// pump PAN: the parameter table is stable; depth 0 is transparent in Balance and Rotate (null against the input, aligned by
// the reported latency); Pan mode follows its pan law (-3 dB: constant power, sides at unity and the centre 3 dB down; -6 dB:
// linear); Haas delays the channel away from the position by up to 1.2 ms; the LFO period matches the tempo division (free
// and with LOCK against the song position), SYNC follows tempo changes; RETRIG restarts the LFO on a transient; BASS KEEP
// leaves a low sine equal in L and R while a high one is panned; the click test (a 1 kHz sine, RATE swept and MODE / SHAPE
// switched every 150 ms, every shape and mode) stays near the sine's own largest step; random settings, absurd input and
// tempo stay finite, bounded and free of denormals; bypass is the input exactly, latency-aligned. Also prints CPU.
#include "TestMix.hpp"
#include "dsp/Bypass.hpp"
#include "../plugins/pan/PanEngine.hpp"
#include <chrono>
#include <cstdio>
#include <random>

using namespace pump;
using namespace pump::pan;
static int fails = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++fails; printf("  FAIL: "); } else printf("  ok: "); printf(__VA_ARGS__); printf("\n"); } while (0)

static void run(Engine& e, std::vector<float>& L, std::vector<float>& R, int block = 256)
{
    const int n = (int)L.size();
    for (int off = 0; off < n; off += block) e.process(L.data() + off, R.data() + off, std::min(block, n - off));
}
static double db(double g) { return 20.0 * std::log10(g + 1e-30); }
static double rms(const std::vector<float>& x, size_t from, size_t to)
{
    to = std::min(to, x.size());
    double e = 0; for (size_t i = from; i < to; ++i) e += (double)x[i] * x[i];
    return std::sqrt(e / std::max<size_t>(1, to - from));
}
static bool bad(const std::vector<float>& x, bool& denormal)
{
    bool b = false;
    for (float v : x) { if (!std::isfinite(v)) b = true; if (std::fpclassify(v) == FP_SUBNORMAL) denormal = true; }
    return b;
}
static std::vector<float> sine(double sr, double seconds, double hz, double amp)
{
    std::vector<float> x((size_t)(sr * seconds));
    for (size_t i = 0; i < x.size(); ++i) x[i] = (float)(amp * std::sin(kTwoPi * hz * (double)i / sr));
    return x;
}
static std::vector<float> loadMix(const char* path)
{
    std::vector<float> v;
    if (FILE* f = std::fopen(path, "rb")) { std::fseek(f, 0, SEEK_END); v.resize((size_t)std::ftell(f) / 4); std::fseek(f, 0, SEEK_SET); if (std::fread(v.data(), 4, v.size(), f) != v.size()) v.clear(); std::fclose(f); }
    return v;
}
// the periods of a signal, from its rising crossings of the mean
static double period(const std::vector<float>& x, size_t from, size_t to, double sr, int* count = nullptr)
{
    double mean = 0; for (size_t i = from; i < to; ++i) mean += x[i]; mean /= (double)(to - from);
    double first = -1, last = -1; int c = 0;
    for (size_t i = from + 1; i < to; ++i)
        if (x[i - 1] < mean && x[i] >= mean)
        {
            const double t = (double)(i - 1) + ((double)mean - x[i - 1]) / ((double)x[i] - x[i - 1]);
            if (first < 0) first = t; else ++c;
            last = t;
        }
    if (count) *count = c;
    return c > 0 ? (last - first) / c / sr : 0.0;
}

int main()
{
    const double sr = 48000.0;
    // ---- the parameter table
    {
        const auto& p = params();
        CHECK((int)p.size() == kNumParams && kNumParams == 18, "18 parameters (%zu)", p.size());
        CHECK(std::string(p[kMode].symbol) == "mode" && std::string(p[kBassKeep].symbol) == "bass_keep" && std::string(p[kBypass].symbol) == "bypass", "symbols in their places");
        CHECK(presets().size() >= 10 && std::string(presets()[0].name) == "Default", "%zu presets, Default first", presets().size());
        CHECK(p[kRate].min == 0.01f && p[kRate].max == 40.0f && p[kBassKeep].max == 400.0f, "rate 0.01-40 Hz, bass keep up to 400 Hz");
    }
    // ---- depth 0 is transparent in Balance and Rotate (centre 0)
    {
        auto mix = loadMix(pump_test_mix());
        const size_t n = std::min<size_t>(mix.size() / 2, (size_t)(sr * 4));
        if (mix.size() < 2000) { for (size_t i = 0; i < 96000; ++i) mix.push_back((float)(0.4 * std::sin(0.01 * (double)i) + 0.2 * std::sin(0.37 * (double)i))); }
        for (int mode : { (int)kBalance, (int)kRotate })
        {
            Settings s; s.mode = mode; s.depth = 0; s.center = 0; s.mix = 100; s.envAmount = 0;
            Engine e; e.setSettings(s); e.prepare(sr, 512);
            const size_t m = std::max<size_t>(n, 48000);
            std::vector<float> L(m), R(m);
            for (size_t i = 0; i < m; ++i) { L[i] = mix[(2 * i) % mix.size()]; R[i] = mix[(2 * i + 1) % mix.size()]; }
            const std::vector<float> L0 = L, R0 = R;
            run(e, L, R, 300);
            double err = 0, ref = 0;
            for (size_t i = 4000; i < m; ++i)
            {
                const double a = L[i] - L0[i - (size_t)kLatency], b = R[i] - R0[i - (size_t)kLatency];
                err += a * a + b * b; ref += (double)L0[i] * L0[i] + (double)R0[i] * R0[i];
            }
            CHECK(db(std::sqrt(err / std::max(ref, 1e-30))) < -120.0, "%s, depth 0: null against the input, %.0f dB", mode == kBalance ? "Balance" : "Rotate", db(std::sqrt(err / std::max(ref, 1e-30))));
        }
    }
    // ---- the pan law: static positions via CENTER, depth 0
    {
        const double centers[] = { -100, -70, -35, 0, 35, 70, 100 };
        double worstPow = 0, worstLin = 0, centreDb = 0, sideDb = 0;
        for (int law = 0; law < 3; ++law)
            for (double c : centers)
            {
                Settings s; s.mode = kPan; s.depth = 0; s.center = c; s.law = law; s.smooth = 0;
                Engine e; e.setSettings(s); e.prepare(sr, 512);
                std::vector<float> L((size_t)(sr * 0.5), 0.5f), R = L;
                run(e, L, R, 256);
                const double gl = L.back() / 0.5, gr = R.back() / 0.5;
                const double t = 0.5 * (c * 0.01 + 1.0);
                if (law == kLaw3) worstPow = std::max(worstPow, std::fabs(gl * gl + gr * gr - 1.0));
                if (law == kLaw6) worstLin = std::max(worstLin, std::fabs(gl - (1.0 - t)) + std::fabs(gr - t));
                if (c == 0 && law == kLaw3) centreDb = db(gl);
                if (c == 100 && law == kLaw3) sideDb = db(gr);
                if (c == 0 && law == kLaw45) CHECK(std::fabs(db(gl) + 4.5) < 0.1, "-4.5 dB law: centre %.2f dB", db(gl));
                if (c == 0 && law == kLaw6) CHECK(std::fabs(db(gl) + 6.0) < 0.1, "-6 dB law: centre %.2f dB", db(gl));
            }
        CHECK(worstPow < 1e-3, "-3 dB law: L^2 + R^2 = 1 everywhere (worst %.1e)", worstPow);
        CHECK(std::fabs(centreDb + 3.0) < 0.05 && std::fabs(sideDb) < 0.05, "-3 dB law: centre %.2f dB, side %.2f dB", centreDb, sideDb);
        CHECK(worstLin < 1e-3, "-6 dB law is linear (worst %.1e)", worstLin);
    }
    // ---- Balance keeps the image; Rotate carries a mono source to the sides without gain
    {
        Settings s; s.mode = kBalance; s.depth = 0; s.center = 60; s.smooth = 0;
        Engine e; e.setSettings(s); e.prepare(sr, 512);
        std::vector<float> L((size_t)(sr * 0.3), 0.5f), R((size_t)(sr * 0.3), -0.25f);
        run(e, L, R);
        CHECK(std::fabs(L.back() - 0.5f * 0.4f) < 1e-4 && std::fabs(R.back() + 0.25f) < 1e-4, "Balance +60: left x0.4, right untouched (%.3f, %.3f)", L.back(), R.back());
        s.mode = kRotate; s.center = 100;
        Engine r; r.setSettings(s); r.prepare(sr, 512);
        std::vector<float> a((size_t)(sr * 0.3), 0.5f), b = a;
        run(r, a, b);
        CHECK(std::fabs(b.back() - 0.5f) < 1e-3 && std::fabs(a.back()) < 1e-3, "Rotate +100: a mono source sits hard right at unity (%.3f, %.3f)", a.back(), b.back());
        // opposite-polarity (pure side) content never exceeds its own level
        std::vector<float> c((size_t)(sr * 0.3), 0.5f), d((size_t)(sr * 0.3), -0.5f);
        run(r, c, d);
        CHECK(std::fabs(c.back()) <= 0.5001f && std::fabs(d.back()) <= 0.5001f, "Rotate: a pure side signal does not grow (%.3f, %.3f)", c.back(), d.back());
    }
    // ---- Haas: the delay between the channels
    {
        Settings s; s.mode = kHaas; s.depth = 0; s.center = 100; s.smooth = 0;
        Engine e; e.setSettings(s); e.prepare(sr, 512);
        const size_t n = (size_t)(sr * 0.3);
        std::vector<float> L(n, 0.0f), R(n, 0.0f);
        const size_t at = 4800;
        L[at] = R[at] = 1.0f;
        run(e, L, R);
        // the arrival of each channel: the centroid of its response (the cubic read spreads the impulse a little)
        double sl = 0, sr_ = 0, tl = 0, tr = 0;
        for (size_t i = 0; i < n; ++i) { sl += L[i]; sr_ += R[i]; tl += (double)i * L[i]; tr += (double)i * R[i]; }
        const double lag = (tl / sl - tr / sr_) / sr * 1000.0;
        CHECK(std::fabs(lag - kHaasMs) < 0.03 && std::fabs(sr_ - 1.0) < 0.01 && std::fabs(sl - 0.8) < 0.02, "Haas at +100: left %.2f ms after the right, right at unity, left %.1f dB", lag, db(sl));
    }
    // ---- the LFO period: free, with a note division, and locked to the song position
    {
        auto measure = [&](Settings s, const Transport& t, double secs, bool lockedStart) {
            s.depth = 100; s.smooth = 0; s.mode = kBalance;
            Engine e; e.setSettings(s); e.prepare(sr, 512);
            std::vector<float> L((size_t)(sr * secs), 0.8f), R = L;
            e.setTransport(t);
            for (size_t off = 0; off < L.size(); off += 480) { e.setTransport(t); e.process(L.data() + off, R.data() + off, (int)std::min<size_t>(480, L.size() - off)); }
            (void)lockedStart;
            std::vector<float> d(L.size()); for (size_t i = 0; i < d.size(); ++i) d[i] = R[i] - L[i];
            return period(d, 4800, d.size(), sr);
        };
        Settings s; s.shape = kSine; s.sync = true; s.note = kNote8;
        Transport t; t.bpm = 120.0; t.valid = false;
        double p1 = measure(s, t, 3.0, false);
        CHECK(std::fabs(p1 - 0.25) < 0.001, "1/8 at 120 BPM: period %.4f s (0.25)", p1);
        s.note = kNote4D; t.bpm = 90.0;
        p1 = measure(s, t, 4.0, false);
        CHECK(std::fabs(p1 - 1.5 * 60.0 / 90.0) < 0.002, "1/4 dotted at 90 BPM: period %.4f s (%.4f)", p1, 1.5 * 60.0 / 90.0);
        s.note = kNote16T; t.bpm = 133.0;
        p1 = measure(s, t, 2.0, false);
        CHECK(std::fabs(p1 - (1.0 / 6.0) * 60.0 / 133.0) < 0.001, "1/16 triplet at 133 BPM: period %.4f s", p1);
        Settings f; f.shape = kTriangle; f.sync = false; f.rate = 3.0;
        p1 = measure(f, t, 3.0, false);
        CHECK(std::fabs(p1 - 1.0 / 3.0) < 0.001, "free 3 Hz: period %.4f s", p1);
        // locked: the phase is the song position (a play from ppq 2.0 of a 1/1 sine = half a cycle in)
        Settings l; l.shape = kSawUp; l.sync = true; l.note = kNote1; l.depth = 100; l.smooth = 0; l.lock = true; l.mode = kBalance;
        Transport pt; pt.bpm = 120; pt.valid = true; pt.playing = true; pt.ppq = 2.0;
        Engine e; e.setSettings(l); e.prepare(sr, 512);
        std::vector<float> L(480, 0.8f), R(480, 0.8f);
        e.setTransport(pt); e.process(L.data(), R.data(), 480);
        const double want = 2.0 * 0.5 - 1.0;   // saw up at phase 0.5 = 0
        CHECK(std::fabs(e.lfoValue() - want) < 0.05 + 480.0 / (2.0 * sr) * 2.0 / 2.0 * 2, "LOCK: playing from ppq 2.0 of 1/1 starts half a cycle in (lfo %.3f)", e.lfoValue());
        Engine u; l.lock = false; u.setSettings(l); u.prepare(sr, 512);
        std::vector<float> L2(480, 0.8f), R2(480, 0.8f);
        u.setTransport(pt); u.process(L2.data(), R2.data(), 480);
        CHECK(u.lfoValue() < -0.9f, "LOCK off: the LFO starts from its own phase (lfo %.3f)", u.lfoValue());
        // a playing transport the next block continues without a jump (tempo constant)
        Engine k; l.lock = true; k.setSettings(l); k.prepare(sr, 512);
        double worst = 0; float prev = 0;
        Transport q = pt; q.ppq = 0.0;
        for (int b = 0; b < 200; ++b)
        {
            std::vector<float> a(480, 0.8f), c(480, 0.8f);
            q.ppq = 0.0 + (double)b * 480.0 / sr * 2.0;
            k.setTransport(q); k.process(a.data(), c.data(), 480);
            if (b > 10) worst = std::max(worst, (double)std::fabs(k.lfoValue() - prev) / 1.0);
            prev = k.lfoValue();
        }
        CHECK(worst < 0.2, "LOCK: no phase jumps while the transport plays on (largest block step %.3f)", worst);
    }
    // ---- RETRIG: a transient restarts the LFO at PHASE
    {
        Settings s; s.shape = kSawUp; s.rate = 0.5; s.depth = 100; s.smooth = 0; s.retrig = true; s.threshold = -30; s.mode = kBalance;
        Engine e; e.setSettings(s); e.prepare(sr, 512);
        const size_t n = (size_t)(sr * 3.0);
        std::vector<float> L(n, 0.0f), R(n, 0.0f);
        for (size_t i = 0; i < n; ++i) { const double t = (double)i / sr; L[i] = R[i] = (float)(0.001 * std::sin(1000.0 * t)); }
        for (size_t k : { (size_t)(sr * 0.7), (size_t)(sr * 1.9) }) for (size_t i = 0; i < 480; ++i) L[k + i] = R[k + i] = (float)(0.7 * std::sin(kTwoPi * 200.0 * (double)i / sr) * std::exp(-(double)i / 120.0));
        std::vector<float> v;
        for (size_t off = 0; off < n; off += 64) { e.process(L.data() + off, R.data() + off, 64); v.push_back(e.lfoValue()); }
        // the saw restarts (the value drops back to about -1) 2 times
        int drops = 0; for (size_t i = 1; i < v.size(); ++i) if (v[i] < v[i - 1] - 0.5f) ++drops;
        CHECK(drops == 2 && e.triggers() == 2, "RETRIG: two hits restart the saw twice (%d restarts, %u onsets)", drops, e.triggers());
        s.retrig = false; Engine f; f.setSettings(s); f.prepare(sr, 512);
        std::vector<float> L2(n, 0.0f), R2(n, 0.0f);
        for (size_t k : { (size_t)(sr * 0.7) }) for (size_t i = 0; i < 480; ++i) L2[k + i] = R2[k + i] = (float)(0.7 * std::sin(kTwoPi * 200.0 * (double)i / sr));
        run(f, L2, R2, 64);
        CHECK(f.triggers() == 0, "RETRIG off: no onsets counted");
    }
    // ---- ENV AMOUNT: the input level pushes the position
    {
        Settings s; s.depth = 0; s.envAmount = 100; s.smooth = 0; s.mode = kBalance;
        Engine e; e.setSettings(s); e.prepare(sr, 512);
        std::vector<float> L((size_t)(sr * 1.0), 0.0f), R = L;
        for (size_t i = 0; i < L.size(); ++i) L[i] = R[i] = (float)(i < L.size() / 2 ? 0.003 * std::sin(0.3 * (double)i) : 0.5 * std::sin(0.3 * (double)i));
        float quiet = 0; std::vector<float> a = L, b = R;
        for (size_t off = 0; off < a.size(); off += 256) { e.process(a.data() + off, b.data() + off, (int)std::min<size_t>(256, a.size() - off)); if (off == a.size() / 2 - 256) quiet = e.position(); }
        CHECK(quiet < 0.1f && e.position() > 0.8f, "ENV +100: quiet input stays near the centre (%.2f), a loud one goes right (%.2f)", quiet, e.position());
    }
    // ---- BASS KEEP: a low sine stays equal in L and R, a high one is panned
    {
        for (int mode : { (int)kBalance, (int)kPan, (int)kRotate, (int)kHaas })
        {
            Settings s; s.mode = mode; s.depth = 0; s.center = 100; s.smooth = 0; s.bassKeep = 200; s.law = kLaw3;
            Engine e; e.setSettings(s); e.prepare(sr, 512);
            const size_t n = (size_t)(sr * 1.0);
            std::vector<float> lo = sine(sr, 1.0, 40.0, 0.5), hi = sine(sr, 1.0, 4000.0, 0.5);
            std::vector<float> lo2 = lo, hi2 = hi;
            Engine e2; e2.setSettings(s); e2.prepare(sr, 512);
            run(e, lo, lo2); run(e2, hi, hi2);
            const double a = rms(lo, n / 2, n), b = rms(lo2, n / 2, n), c = rms(hi, n / 2, n), d = rms(hi2, n / 2, n);
            CHECK(std::fabs(db(a) - db(b)) < 0.1 && (mode == kPan ? true : db(a) > -9.5), "bass keep 200 Hz, %s: 40 Hz equal in L/R (%.2f / %.2f dB)", kModeNames[mode], db(a), db(b));
            CHECK(mode == kHaas ? std::fabs(db(c) - db(d)) < 3.0 : std::fabs(db(c) - db(d)) > 20.0, "bass keep 200 Hz, %s: 4 kHz is panned (%.1f / %.1f dB)", kModeNames[mode], db(c), db(d));
        }
        // OFF: the 40 Hz sine is panned like everything else
        Settings s; s.mode = kBalance; s.depth = 0; s.center = 100; s.smooth = 0; s.bassKeep = 0;
        Engine e; e.setSettings(s); e.prepare(sr, 512);
        std::vector<float> a = sine(sr, 1.0, 40.0, 0.5), b = a; run(e, a, b);
        CHECK(rms(a, 24000, 48000) < 1e-4 && rms(b, 24000, 48000) > 0.3, "bass keep OFF: 40 Hz goes hard right");
    }
    // ---- bypass: the input exactly, aligned by the latency
    {
        auto mix = loadMix(pump_test_mix());
        if (mix.size() < 2000) { mix.assign(96000, 0.0f); for (size_t i = 0; i < mix.size(); ++i) mix[i] = (float)(0.4 * std::sin(0.01 * (double)i)); }
        Settings s; s.mode = kPan; s.depth = 100; s.shape = kSquare;
        Engine e; e.setSettings(s); e.prepare(sr, 512);
        BypassMixer by; by.prepare(sr, 1024, 8192); by.setLatency(e.latency());
        const size_t n = 96000;
        std::vector<float> L(n), R(n); for (size_t i = 0; i < n; ++i) { L[i] = mix[(2 * i) % mix.size()]; R[i] = mix[(2 * i + 1) % mix.size()]; }
        const auto L0 = L, R0 = R;
        double worst = 0;
        for (size_t off = 0; off < n; off += 256)
        {
            const int m = (int)std::min<size_t>(256, n - off);
            by.capture(L.data() + off, R.data() + off, m);
            e.process(L.data() + off, R.data() + off, m);
            by.apply(L.data() + off, R.data() + off, m, true);
        }
        for (size_t i = 24000; i < n; ++i) worst = std::max(worst, (double)std::fabs(L[i] - L0[i - (size_t)e.latency()]) + std::fabs(R[i] - R0[i - (size_t)e.latency()]));
        CHECK(worst < 1e-6, "bypassed: the input exactly, %d samples late (worst difference %.1e)", e.latency(), worst);
        // MIX 0 is the aligned dry
        s.mix = 0; Engine m0; m0.setSettings(s); m0.prepare(sr, 512);
        std::vector<float> a(n), b(n); for (size_t i = 0; i < n; ++i) { a[i] = mix[(2 * i) % mix.size()]; b[i] = mix[(2 * i + 1) % mix.size()]; }
        run(m0, a, b);
        double w2 = 0; for (size_t i = 24000; i < n; ++i) w2 = std::max(w2, (double)std::fabs(a[i] - L0[i - (size_t)kLatency]));
        CHECK(w2 < 1e-6, "MIX 0 = the input, aligned (worst %.1e)", w2);
    }
    // ---- clicks: a sine, RATE swept, MODE and SHAPE switched
    {
        const double amp = 0.5;
        const double sineStep = amp * kTwoPi * 1000.0 / sr;
        for (int worstCase = 0; worstCase < 2; ++worstCase)
        {
            Settings s; s.depth = 100; s.smooth = worstCase ? 0 : 20; s.bassKeep = worstCase ? 150 : 0; s.envAmount = worstCase ? 60 : 0; s.retrig = worstCase;
            Engine e; e.setSettings(s); e.prepare(sr, 512);
            const size_t n = (size_t)(sr * 24.0);
            std::vector<float> L = sine(sr, 24.0, 1000.0, amp), R = L;
            for (size_t i = 0; i < R.size(); ++i) R[i] = (float)(amp * std::sin(kTwoPi * 1000.0 * (double)i / sr + 0.7));
            std::vector<float> oL(n), oR(n);
            const size_t seg = (size_t)(0.15 * sr);
            double worst = 0, wl = 0;
            float pl = 0, pr = 0; size_t k = 0;
            for (size_t off = 0; off < n; off += 128)
            {
                if (off % seg < 128)
                {
                    ++k;
                    s.mode = (int)(k % 4); s.shape = (int)((k * 3) % 8);
                    s.rate = (float)(0.05 * std::pow(40.0 / 0.05, 0.5 + 0.5 * std::sin((double)k * 0.37)));
                    s.sync = (k % 5) == 0; s.note = (int)(k * 7 % 18);
                    s.center = 60.0 * std::sin((double)k * 1.3);
                    e.setSettings(s);
                }
                float a[128], b[128];
                const int m = (int)std::min<size_t>(128, n - off);
                for (int i = 0; i < m; ++i) { a[i] = L[off + (size_t)i]; b[i] = R[off + (size_t)i]; }
                e.process(a, b, m);
                for (int i = 0; i < m; ++i)
                {
                    if (off + (size_t)i > 4800) { worst = std::max(worst, (double)std::fabs(a[i] - pl)); worst = std::max(worst, (double)std::fabs(b[i] - pr)); }
                    pl = a[i]; pr = b[i];
                }
            }
            (void)wl;
            CHECK(worst < 2.2 * sineStep, "click test%s: largest sample step %.3f (the sine's own %.3f)", worstCase ? " (smooth 0, bass keep, env, retrig)" : "", worst, sineStep);
        }
    }
    // ---- random settings, absurd input, tempo: finite, bounded, no denormals
    {
        auto mix = loadMix(pump_test_mix());
        if (mix.size() < 2000) mix.assign(96000, 0.1f);
        Engine e; e.prepare(sr, 512);
        std::mt19937 rng(7);
        std::uniform_real_distribution<double> u(0.0, 1.0);
        bool finite = true, den = false; double peak = 0; size_t pos = 0;
        std::vector<float> L(1300), R(1300);
        for (int it = 0; it < 2500; ++it)
        {
            if (it % 4 == 0)
            {
                Settings s; s.mode = (int)(u(rng) * 4) % 4; s.shape = (int)(u(rng) * 8) % 8; s.sync = u(rng) < 0.5; s.rate = 0.01 + u(rng) * 39.9; s.note = (int)(u(rng) * 18) % 18;
                s.phase = u(rng) * 360; s.depth = u(rng) * 100; s.center = -100 + u(rng) * 200; s.smooth = u(rng) * 100; s.envAmount = -100 + u(rng) * 200;
                s.retrig = u(rng) < 0.5; s.threshold = -48 + u(rng) * 48; s.lock = u(rng) < 0.5; s.bassKeep = u(rng) < 0.3 ? 0.0 : u(rng) * 400; s.law = (int)(u(rng) * 3) % 3;
                s.mix = u(rng) < 0.3 ? 100.0 : u(rng) * 100; s.outDb = -24 + u(rng) * 48;
                e.setSettings(s);
            }
            if (it % 11 == 3) { Transport t; t.bpm = 20.0 + u(rng) * 400.0; t.ppq = u(rng) * 4000.0; t.valid = u(rng) < 0.6; t.playing = u(rng) < 0.7; e.setTransport(t); }
            const int bs = 1 + (int)(u(rng) * 1290);
            for (int i = 0; i < bs; ++i)
            {
                L[(size_t)i] = mix[(pos * 2) % mix.size()]; R[(size_t)i] = mix[(pos * 2 + 1) % mix.size()]; ++pos;
                if (it == 1200 && i == 0) L[0] = 1000.0f;
            }
            e.process(L.data(), R.data(), bs);
            std::vector<float> a(L.begin(), L.begin() + bs), b(R.begin(), R.begin() + bs);
            finite = finite && !bad(a, den) && !bad(b, den);
            if (it < 1200) for (int i = 0; i < bs; ++i) peak = std::max(peak, (double)std::max(std::fabs(L[(size_t)i]), std::fabs(R[(size_t)i])));
        }
        CHECK(finite && !den && peak < 20.0, "random settings and tempo: finite and bounded, no denormals (peak %.2f)", peak);
        Settings q; q.bassKeep = 100; Engine f; f.setSettings(q); f.prepare(sr, 512);
        std::vector<float> x((size_t)(sr * 30.0), 0.0f), y = x;
        for (size_t i = 0; i < (size_t)(sr * 0.5); ++i) x[i] = y[i] = 0.9f * (float)std::sin(kTwoPi * 220.0 * (double)i / sr);
        bool d2 = false, nan2 = false;
        for (size_t off = 0; off < x.size(); off += 4800)
        {
            f.process(x.data() + off, y.data() + off, 4800);
            std::vector<float> c(x.begin() + (long)off, x.begin() + (long)(off + 4800));
            nan2 = nan2 || bad(c, d2);
        }
        CHECK(!nan2 && !d2 && rms(x, x.size() - (size_t)sr, x.size()) == 0.0, "30 s of silence after loud input: finite, no denormals, silent");
    }
    // ---- shapes: ranges and the bounce
    {
        double lo = 9, hi = -9; bool ok = true;
        for (int sh = 0; sh < kNumShapes; ++sh)
        {
            double mn = 9, mx = -9;
            for (int i = 0; i <= 1000; ++i) { const double v = shapeValue(sh, 5, (double)i / 1000.0, squareSharpness(0)); mn = std::min(mn, v); mx = std::max(mx, v); ok = ok && std::isfinite(v) && std::fabs(v) <= 1.0001; }
            lo = std::min(lo, mn); hi = std::max(hi, mx);
        }
        CHECK(ok && lo < -0.9 && hi > 0.9, "every shape stays in -1..1 and uses the range");
        // the bounce: successive turning points get closer in time and lower
        std::vector<double> turns; double prevV = shapeValue(kBounce, 0, 0.0, 1.0), prevD = 0;
        for (int i = 1; i <= 20000; ++i)
        {
            const double v = shapeValue(kBounce, 0, (double)i / 20000.0, 1.0), d = v - prevV;
            if (prevD != 0 && ((d > 0) != (prevD > 0)) && std::fabs(d) > 1e-12) turns.push_back((double)i / 20000.0);
            if (d != 0) prevD = d;
            prevV = v;
        }
        bool speeds = turns.size() >= 4;
        for (size_t i = 2; i < turns.size() && i < 8; ++i) speeds = speeds && (turns[i] - turns[i - 1]) < (turns[i - 1] - turns[i - 2]);
        CHECK(speeds, "bounce: each bounce is shorter than the last (%zu turning points)", turns.size());
        CHECK(std::fabs(shapeValue(kBounce, 0, 0.9999, 1.0)) < 0.1 && std::fabs(shapeValue(kBounce, 0, 0.0, 1.0)) < 0.05, "bounce: starts and ends near the centre");
        // random values are the same for the same cycle
        CHECK(shapeValue(kRandom, 12, 0.3, 1.0) == shapeValue(kRandom, 12, 0.9, 1.0) && shapeValue(kRandom, 12, 0.3, 1.0) != shapeValue(kRandom, 13, 0.3, 1.0), "random: one value per cycle, repeatable");
    }
    // ---- CPU
    {
        auto mix = loadMix(pump_test_mix());
        if (mix.size() < 2000) mix.assign(96000, 0.1f);
        const int n = (int)(sr * 4.0);
        for (int worstCase = 0; worstCase < 2; ++worstCase)
        {
            Settings s;
            if (worstCase) { s.bassKeep = 150; s.shape = kSquare; s.retrig = true; s.envAmount = 50; s.mode = kHaas; }
            Engine e; e.setSettings(s); e.prepare(sr, 512);
            std::vector<float> L((size_t)n), R((size_t)n);
            for (int i = 0; i < n; ++i) { L[(size_t)i] = mix[(size_t)(2 * i) % mix.size()]; R[(size_t)i] = mix[(size_t)(2 * i + 1) % mix.size()]; }
            const auto t0 = std::chrono::steady_clock::now();
            run(e, L, R, 512);
            const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            printf("  cpu: %-9s %.1f %% of one core\n", worstCase ? "worst case" : "defaults", 100.0 * secs / 4.0);
        }
    }
    if (fails) { printf("%d failure(s)\n", fails); return 1; }
    printf("all passed\n");
    return 0;
}
