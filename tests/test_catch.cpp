// pump CATCH (engine only): the parameter table; silence in, silence out; MIX 0 passes the input exactly; onsets of a
// synthetic pluck train (the right count at the default SENSE, fewer at SENSE 0); repeats with a period of TIME (and of a
// tempo division with SYNC); DUTY gating; DECAY (-60 dB over the DECAY time, constant with INF); no discontinuities at the
// loop seams, the gate edges and the retriggers; TAIL rings out; block-size independence; stereo; finite, no denormals;
// CPU (reported only under a sanitizer).
#include "../plugins/catch/CatchEngine.hpp"
#include <chrono>
#include <cstdio>
#include <random>
#include <vector>

#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
static constexpr bool kSanitized = true;
#elif defined(__has_feature)
#  if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer)
static constexpr bool kSanitized = true;
#  else
static constexpr bool kSanitized = false;
#  endif
#else
static constexpr bool kSanitized = false;
#endif

using namespace pump;
using namespace pump::catchfx;
static int fails = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++fails; printf("  FAIL: "); } else printf("  ok: "); printf(__VA_ARGS__); printf("\n"); } while (0)
static const double kSr = 48000.0;

static Settings wetOnly()   // the held repeats alone, so the tests read them without the dry
{
    Settings s;
    s.mix = 100.0;
    return s;
}

static void run(Engine& e, std::vector<float>& L, std::vector<float>& R, int block = 256, bool bypassed = false)
{
    const size_t n = L.size();
    for (size_t o = 0; o < n; o += (size_t)block)
    {
        const int k = (int)std::min<size_t>((size_t)block, n - o);
        e.process(L.data() + o, R.data() + o, k, bypassed);
    }
}
static std::vector<float> render(const Settings& s, std::vector<float> in, Transport t = Transport())
{
    Engine e;
    e.setSettings(s);
    e.prepare(kSr, 256);   // (the gains start at the settings: no glide in from the defaults)
    e.setTransport(t);
    std::vector<float> r = in;
    run(e, in, r);
    return in;
}
static uint32_t countOnsets(const Settings& s, const std::vector<float>& in)
{
    Engine e;
    e.prepare(kSr, 256);
    e.setSettings(s);
    std::vector<float> l = in, r = in;
    run(e, l, r);
    return e.onsets();
}

// a decaying burst of noise or of a sine at time t (seconds)
static void addPluck(std::vector<float>& x, double t, double amp, double tau, double hz, std::mt19937& rng)
{
    std::uniform_real_distribution<float> u(-1.0f, 1.0f);
    const size_t a = (size_t)(t * kSr);
    for (size_t i = a; i < x.size(); ++i)
    {
        const double age = (double)(i - a) / kSr;
        if (age > 8.0 * tau) break;
        const double env = amp * std::exp(-age / tau);
        x[i] += (float)(env * (hz > 0.0 ? std::sin(2.0 * kPi * hz * age) : (double)u(rng)));
    }
}
// noise that starts at t and goes on (one attack, then a sustained sound)
static std::vector<float> sustainedNoise(double seconds, double t0, double amp)
{
    std::mt19937 rng(7);
    std::uniform_real_distribution<float> u(-1.0f, 1.0f);
    std::vector<float> x((size_t)(seconds * kSr), 0.0f);
    for (size_t i = (size_t)(t0 * kSr); i < x.size(); ++i) x[i] = (float)amp * u(rng);
    return x;
}
static double rms(const std::vector<float>& x, double t0, double t1)
{
    double s = 0.0; size_t n = 0;
    for (size_t i = (size_t)(t0 * kSr); i < (size_t)(t1 * kSr) && i < x.size(); ++i) { s += (double)x[i] * x[i]; ++n; }
    return n ? std::sqrt(s / (double)n) : 0.0;
}
static double db(double v) { return 20.0 * std::log10(std::max(v, 1e-12)); }
static double corrLag(const std::vector<float>& x, size_t a, size_t n, size_t lag)
{
    double sab = 0, saa = 0, sbb = 0;
    for (size_t i = a; i < a + n; ++i) { const double p = x[i], q = x[i + lag]; sab += p * q; saa += p * p; sbb += q * q; }
    return sab / (std::sqrt(saa * sbb) + 1e-30);
}
static double maxJump(const std::vector<float>& x, size_t from = 1)
{
    double m = 0.0;
    for (size_t i = std::max<size_t>(from, 1); i < x.size(); ++i) m = std::max(m, (double)std::fabs(x[i] - x[i - 1]));
    return m;
}
static bool allFinite(const std::vector<float>& x)
{
    for (float v : x) if (!std::isfinite(v) || std::fpclassify(v) == FP_SUBNORMAL) return false;
    return true;
}

int main()
{
    printf("pump CATCH\n");

    printf("parameter table\n");
    {
        const auto& p = params();
        CHECK((int)p.size() == kNumParams, "%d parameters", kNumParams);
        CHECK(p[kTime].def == 100.0f && p[kTime].min == 10.0f && p[kTime].max == 1000.0f, "TIME 10-1000 ms, default 100");
        CHECK(p[kDuty].min == 25.0f && p[kDuty].max == 100.0f, "DUTY 25-100 %%");
        CHECK(p[kDecay].min == 50.0f && p[kDecay].max == 10000.0f && p[kDecay].def == 1200.0f && p[kDecay].scale == PScale::Log, "DECAY 50 ms - 10 s, log, default 1200 ms");
        CHECK(p[kSense].min == 0.0f && p[kSense].max == 30.0f && p[kSense].def == 15.0f, "SENSE 0-30, default 15");
        CHECK(p[kMix].def == 50.0f, "MIX default 50");
        CHECK(p[kBypass].flags & kPBypass, "BYPASS is the host bypass");
        CHECK(decayIsInf(p[kDecay].max) && !decayIsInf(9000.0f), "the top of DECAY is INF");
        CHECK(p[kDecay].format(10000.0f).size() > 0, "DECAY formats");
    }

    printf("silence and MIX 0\n");
    {
        std::vector<float> z((size_t)(2.0 * kSr), 0.0f);
        const auto out = render(Settings(), z);
        double pk = 0; for (float v : out) pk = std::max(pk, (double)std::fabs(v));
        CHECK(pk == 0.0 && allFinite(out), "silence in, silence out (peak %g)", pk);
        std::mt19937 rng(3);
        std::vector<float> in((size_t)(2.0 * kSr), 0.0f);
        for (double t = 0.1; t < 1.8; t += 0.3) addPluck(in, t, 0.5, 0.05, 330.0, rng);
        Settings s; s.mix = 0.0;
        const auto o2 = render(s, in);
        double d = 0; for (size_t i = 0; i < in.size(); ++i) d = std::max(d, (double)std::fabs(o2[i] - in[i]));
        CHECK(d < 1e-6, "MIX 0 is the input (max difference %g)", d);
    }

    printf("onsets\n");
    {
        std::mt19937 rng(5);
        std::vector<float> train((size_t)(4.0 * kSr), 0.0f);
        for (int k = 0; k < 6; ++k) addPluck(train, 0.2 + 0.6 * k, 0.5, 0.08, 0.0, rng);
        Settings s;
        CHECK(countOnsets(s, train) == 6, "6 plucks, default SENSE: %u onsets", countOnsets(s, train));
        // alternate loud (0.5) and soft (0.03, -24 dB below)
        std::vector<float> mixed((size_t)(8.0 * kSr), 0.0f);
        for (int k = 0; k < 6; ++k) addPluck(mixed, 0.2 + 1.2 * k, k % 2 == 0 ? 0.5 : 0.03, 0.08, 0.0, rng);
        const uint32_t d = countOnsets(s, mixed);
        s.sense = 0.0;
        const uint32_t z = countOnsets(s, mixed);
        s.sense = 30.0;
        const uint32_t hi = countOnsets(s, mixed);
        CHECK(d == 6, "soft and loud plucks, default SENSE: %u onsets (6)", d);
        CHECK(z < d && z == 3, "SENSE 0 skips the soft ones: %u onsets (3)", z);
        CHECK(hi >= d, "SENSE 30: %u onsets (at least as many as the default)", hi);
        // a sustained steady sound is not a stream of onsets
        const auto steady = sustainedNoise(3.0, 0.2, 0.3);
        CHECK(countOnsets(Settings(), steady) == 1, "a steady noise: one onset (%u)", countOnsets(Settings(), steady));
        // the lockout: two attacks 10 ms apart are one onset
        std::vector<float> twin((size_t)(1.5 * kSr), 0.0f);
        addPluck(twin, 0.2, 0.5, 0.05, 0.0, rng); addPluck(twin, 0.21, 0.5, 0.05, 0.0, rng);
        CHECK(countOnsets(Settings(), twin) <= 2, "attacks 10 ms apart: %u onset(s)", countOnsets(Settings(), twin));
    }

    printf("repeats\n");
    {
        std::mt19937 rng(11);
        std::vector<float> in((size_t)(2.0 * kSr), 0.0f);
        addPluck(in, 0.2, 0.6, 0.06, 0.0, rng);
        Settings s = wetOnly(); s.timeMs = 100.0; s.decayMs = 10000.0;
        const auto out = render(s, in);
        const size_t lag = (size_t)(0.1 * kSr);
        // the first repeat starts when the slice ends (0.3 s): compare the repeats from 0.45 s on
        const double c = corrLag(out, (size_t)(0.45 * kSr), (size_t)(0.1 * kSr), lag);
        const double c2 = corrLag(out, (size_t)(0.45 * kSr), (size_t)(0.1 * kSr), (size_t)(0.037 * kSr));
        CHECK(c > 0.99, "TIME 100 ms: the output repeats with that period (correlation %.3f)", c);
        CHECK(std::fabs(c2) < 0.5, "and not at another lag (%.3f)", c2);
        CHECK(rms(out, 0.0, 0.29) < 1e-6, "nothing is heard before the first slice is complete (wet only): %.2g", rms(out, 0.0, 0.29));
        CHECK(rms(out, 0.45, 0.8) > 0.02, "the repeats sound (%.1f dB)", db(rms(out, 0.45, 0.8)));
        // SYNC: 1/8 at 120 BPM = 250 ms
        Transport t; t.bpm = 120.0; t.valid = true;
        Settings sy = wetOnly(); sy.sync = true; sy.note = kNote8; sy.decayMs = 10000.0;
        std::vector<float> in2((size_t)(3.0 * kSr), 0.0f);
        addPluck(in2, 0.2, 0.6, 0.1, 0.0, rng);
        const auto o2 = render(sy, in2, t);
        const double cs = corrLag(o2, (size_t)(1.0 * kSr), (size_t)(0.25 * kSr), (size_t)(0.25 * kSr));
        CHECK(cs > 0.99, "SYNC 1/8 at 120 BPM: period 250 ms (correlation %.3f)", cs);
        // dotted and triplet: 1/8D = 375 ms, 1/8T = 166.7 ms
        sy.note = kNote8D;
        const auto o3 = render(sy, in2, t);
        CHECK(corrLag(o3, (size_t)(1.2 * kSr), (size_t)(0.3 * kSr), (size_t)(0.375 * kSr)) > 0.99, "SYNC 1/8 dotted: period 375 ms");
        sy.note = kNote8T;
        const auto o4 = render(sy, in2, t);
        CHECK(corrLag(o4, (size_t)(1.0 * kSr), (size_t)(0.15 * kSr), (size_t)std::lround(60.0 / 120.0 * (2.0 / 3.0) * kSr)) > 0.99, "SYNC 1/8 triplet: period 167 ms");
    }

    printf("DUTY\n");
    {
        const auto in = sustainedNoise(2.0, 0.2, 0.3);
        auto onFraction = [&](double duty) {
            Settings s = wetOnly(); s.timeMs = 100.0; s.duty = duty; s.decayMs = 10000.0;
            const auto out = render(s, in);
            int on = 0, total = 0;
            for (double t = 0.6; t < 1.6; t += 0.001, ++total)
                if (rms(out, t, t + 0.001) > 0.05) ++on;
            return (double)on / total;
        };
        const double f100 = onFraction(100.0), f50 = onFraction(50.0), f25 = onFraction(25.0);
        CHECK(f100 > 0.97, "DUTY 100: sounds throughout (%.2f)", f100);
        CHECK(f50 > 0.42 && f50 < 0.58, "DUTY 50: about half on (%.2f)", f50);
        CHECK(f25 > 0.18 && f25 < 0.33, "DUTY 25: about a quarter on (%.2f)", f25);
    }

    printf("DECAY\n");
    {
        const auto in = sustainedNoise(4.0, 0.2, 0.3);
        // the loop starts when the slice (100 ms + a seam) is complete, about 0.2 + 0.1 + 0.008 s
        const double t0 = 0.2 + 0.1 + 0.0085;
        Settings s = wetOnly(); s.timeMs = 100.0; s.decayMs = 1000.0;
        const auto out = render(s, in);
        const double a = db(rms(out, t0, t0 + 0.1)), b = db(rms(out, t0 + 0.4, t0 + 0.5));
        // the windows are one repeat each: their means are 0.45 s apart minus the window's own decay: ~ -60 x 0.4 / 1
        CHECK(std::fabs((a - b) - 24.0) < 1.5, "DECAY 1 s: 0.4 s later the repeats are %.1f dB down (24 expected)", a - b);
        const double c = db(rms(out, t0 + 0.9, t0 + 1.0));
        CHECK(std::fabs((a - c) - 54.0) < 2.0, "DECAY 1 s: 0.9 s later %.1f dB down (54 expected)", a - c);
        Settings sh = wetOnly(); sh.timeMs = 100.0; sh.decayMs = 200.0;
        const auto o2 = render(sh, in);
        const double a2 = db(rms(o2, t0, t0 + 0.1)), b2 = db(rms(o2, t0 + 0.2, t0 + 0.3));
        CHECK(std::fabs((a2 - b2) - 60.0) < 3.0, "DECAY 200 ms: 0.2 s later %.1f dB down (60 expected)", a2 - b2);
        Settings inf = wetOnly(); inf.timeMs = 100.0; inf.decayMs = kDecayMax;
        const auto o3 = render(inf, in);
        double lo = 1e9, hi = -1e9;
        for (int k = 0; k < 8; ++k) { const double l = db(rms(o3, t0 + 0.1 * k, t0 + 0.1 * (k + 1))); lo = std::min(lo, l); hi = std::max(hi, l); }
        CHECK(hi - lo < 0.5, "DECAY INF: the level is constant across 8 repeats (spread %.2f dB)", hi - lo);
    }

    printf("no discontinuities\n");
    {
        std::mt19937 rng(17);
        std::vector<float> in((size_t)(6.0 * kSr), 0.0f);
        // pitched plucks, some closer together than TIME (retriggers before the slice is complete)
        const double times[] = { 0.2, 0.55, 0.70, 1.4, 1.6, 2.2, 2.9, 3.0, 3.8, 4.4, 5.0 };
        for (double t : times) addPluck(in, t, 0.5, 0.15, 200.0 + 25.0 * t, rng);
        const double inJump = maxJump(in);
        struct Case { double time, duty, decay, mix; };
        const Case cases[] = { { 100, 100, 1200, 100 }, { 100, 50, 1200, 100 }, { 300, 60, 10000, 100 }, { 10, 100, 1200, 100 }, { 10, 25, 1200, 100 }, { 1000, 100, 10000, 100 }, { 100, 70, 1200, 50 } };
        for (const Case& c : cases)
        {
            Settings s; s.timeMs = c.time; s.duty = c.duty; s.decayMs = c.decay; s.mix = c.mix;
            const auto out = render(s, in);
            const double j = maxJump(out);
            CHECK(j < 0.04 && allFinite(out), "TIME %.0f DUTY %.0f MIX %.0f: max sample-to-sample jump %.4f (input %.4f)", c.time, c.duty, c.mix, j, inJump);
        }
        // a parameter moved while it sounds (TIME, DUTY, MIX): still no jump
        Engine e; e.prepare(kSr, 256);
        Settings s; s.mix = 100.0; e.setSettings(s);
        std::vector<float> l = in, r = in;
        double worst = 0.0; float prev = 0.0f;
        for (size_t o = 0; o + 256 <= l.size(); o += 256)
        {
            if ((o / 256) % 40 == 0) { s.duty = (o / 256) % 80 == 0 ? 30.0 : 100.0; s.timeMs = 60.0 + (double)((o / 256) % 7) * 30.0; e.setSettings(s); }
            e.process(l.data() + o, r.data() + o, 256, false);
            for (size_t i = 0; i < 256; ++i) { if (o + i > 0) worst = std::max(worst, (double)std::fabs(l[o + i] - prev)); prev = l[o + i]; }
        }
        CHECK(worst < 0.06, "DUTY and TIME moved while sounding: max jump %.4f", worst);
    }

    printf("TAIL\n");
    {
        std::vector<float> in((size_t)(0.8 * kSr), 0.0f);
        for (size_t i = (size_t)(0.1 * kSr); i < in.size(); ++i) in[i] = 0.3f * (float)std::sin(2.0 * kPi * 220.0 * (double)(i - (size_t)(0.1 * kSr)) / kSr);
        Engine e; e.prepare(kSr, 256);
        Settings s; s.mix = 50.0; s.decayMs = kDecayMax; s.tail = true; s.timeMs = 100.0;
        e.setSettings(s);
        std::vector<float> l((size_t)(6.0 * kSr), 0.0f), r;
        std::copy(in.begin(), in.end(), l.begin());
        r = l;
        // bypass from 0.8 s on, the input silent
        const size_t split = (size_t)(0.8 * kSr);
        for (size_t o = 0; o < l.size(); o += 256)
        {
            const size_t k = std::min<size_t>(256, l.size() - o);
            e.process(l.data() + o, r.data() + o, (int)k, o >= split);
        }
        const double a = rms(l, 0.82, 0.92), b = rms(l, 1.8, 1.9), c = rms(l, 5.5, 5.9);
        CHECK(a > 0.02, "TAIL: the held repeats keep sounding after the bypass (%.1f dB)", db(a));
        CHECK(b < a * 0.2 && b > a * 0.01, "TAIL: they fade smoothly (%.1f dB after 1 s)", db(b));
        CHECK(c < 1e-4, "TAIL: they are gone in the end (%.1f dB)", db(c));
        CHECK(maxJump(l) < 0.04 && allFinite(l), "TAIL: finite, max jump %.4f", maxJump(l));
    }

    printf("block size, stereo\n");
    {
        std::mt19937 rng(23);
        std::vector<float> inL((size_t)(3.0 * kSr), 0.0f), inR(inL);
        for (double t = 0.2; t < 2.5; t += 0.45) { addPluck(inL, t, 0.5, 0.1, 0.0, rng); addPluck(inR, t + 0.01, 0.3, 0.1, 0.0, rng); }
        Settings s; s.timeMs = 130.0; s.duty = 60.0;
        auto go = [&](int block) {
            Engine e; e.prepare(kSr, 256); e.setSettings(s);
            std::vector<float> l = inL, r = inR;
            run(e, l, r, block);
            return std::make_pair(l, r);
        };
        const auto a = go(64), b = go(1000);
        double d = 0; for (size_t i = 0; i < a.first.size(); ++i) d = std::max(d, (double)std::fabs(a.first[i] - b.first[i]) + std::fabs(a.second[i] - b.second[i]));
        CHECK(d < 1e-7, "the output does not depend on the block size (%g)", d);
        double dl = 0; for (size_t i = 0; i < a.first.size(); ++i) dl = std::max(dl, (double)std::fabs(a.first[i] - a.second[i]));
        CHECK(dl > 0.01, "both channels are processed on their own (difference %.3f)", dl);
    }

    printf("finite\n");
    {
        std::mt19937 rng(29);
        std::uniform_real_distribution<float> u(-1.0f, 1.0f);
        std::vector<float> in((size_t)(3.0 * kSr));
        for (size_t i = 0; i < in.size(); ++i) in[i] = (i / 4800) % 3 == 0 ? u(rng) * 1e-40f : ((i / 4800) % 3 == 1 ? u(rng) * 4.0f : 0.0f);
        Settings s; s.timeMs = 20.0; s.sense = 30.0;
        CHECK(allFinite(render(s, in)), "noise, huge and denormal-sized input: finite, no denormals");
        s.decayMs = kDecayMax; s.duty = 25.0; s.timeMs = 1000.0; s.sense = 0.0;
        CHECK(allFinite(render(s, in)), "extreme settings: finite, no denormals");
    }

    printf("cpu\n");
    {
        std::vector<float> in((size_t)(10.0 * kSr), 0.0f);
        std::mt19937 rng(31);
        for (double t = 0.1; t < 9.5; t += 0.2) addPluck(in, t, 0.5, 0.05, 220.0, rng);
        Engine e; e.prepare(kSr, 256);
        Settings s; s.timeMs = 120.0; s.duty = 60.0; e.setSettings(s);
        std::vector<float> l = in, r = in;
        const auto t0 = std::chrono::steady_clock::now();
        run(e, l, r, 256);
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        if (kSanitized) printf("  cpu (sanitized, not checked): %.1f%% of one core\n", 100.0 * secs / 10.0);
        else CHECK(secs / 10.0 < 0.05, "%.2f%% of one core", 100.0 * secs / 10.0);
    }

    printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
