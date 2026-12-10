// pump BLUR: the parameter table is stable (count, symbols, FFT SIZE not automatable, presets); the reported latency is where the
// dry comes out, at every FFT size and sample rate, and MIX 0 is the latency-aligned input (exact, any block size); an impulse
// comes back at TIME (whole hops) in every FFT size, with the shapes (tilt both ways, scatter, steps, zigzag) each putting a
// frequency at the delay its curve says; FEEDBACK 50 % repeats at half the level; the loop with FEEDBACK 110 % and every SHIFT,
// BLUR and PHASE stays finite and bounded; FREEZE holds a texture for seconds and lets go; SHIFT moves the repeats up an octave;
// LOW / HIGH delay only their range (the rest passes or is muted); WIDTH separates the channels; the seed is reproducible; blocks
// of any size render the same samples; silence in is silence out; TIME / SHAPE / FEEDBACK / SHIFT sweeps and FFT size switches
// are finite and click-free. Also prints CPU.
#include "TestMix.hpp"
#include "../plugins/blur/BlurEngine.hpp"
#include <functional>
#include <memory>
#include <chrono>
#include <cstdio>
#include <random>

using namespace pump;
using namespace pump::blur;
static int fails = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++fails; printf("  FAIL: "); } else printf("  ok: "); printf(__VA_ARGS__); printf("\n"); } while (0)

static const double kSr = 48000.0;
static const double kPiD = 3.14159265358979323846;
using Vec = std::vector<float>;

static double db(double g) { return 20.0 * std::log10(g + 1e-30); }
static double rms(const Vec& x, size_t from, size_t to)
{
    to = std::min(to, x.size());
    double e = 0; for (size_t i = from; i < to; ++i) e += (double)x[i] * x[i];
    return std::sqrt(e / std::max<size_t>(1, to - from));
}
static float peakOf(const Vec& x, size_t from = 0, size_t to = (size_t)-1)
{
    to = std::min(to, x.size());
    float p = 0; for (size_t i = from; i < to; ++i) p = std::max(p, std::fabs(x[i]));
    return p;
}
static bool allFinite(const Vec& x) { for (float v : x) if (!std::isfinite(v)) return false; return true; }
static Vec noise(size_t n, double sigma, uint32_t seed)
{
    std::mt19937 rng(seed);
    std::normal_distribution<double> d(0.0, sigma);
    Vec v(n);
    for (auto& x : v) x = (float)d(rng);
    return v;
}
static Vec sine(size_t n, double f, double amp, double sr = kSr)
{
    Vec v(n);
    for (size_t i = 0; i < n; ++i) v[i] = (float)(amp * std::sin(2.0 * kPiD * f * (double)i / sr));
    return v;
}
static Vec impulse(size_t n, size_t at, float a = 1.0f) { Vec v(n, 0.0f); v[at] = a; return v; }
// the amplitude of a tone at f over [from, to)
static double toneAmp(const Vec& x, size_t from, size_t to, double f, double sr = kSr)
{
    to = std::min(to, x.size());
    double sc = 0, ss = 0;
    const double w = 2.0 * kPiD * f / sr;
    for (size_t i = from; i < to; ++i) { sc += x[i] * std::cos(w * (double)i); ss += x[i] * std::sin(w * (double)i); }
    const double n = (double)(to - from);
    return std::sqrt(sc * sc + ss * ss) * 2.0 / n;
}
// the time of the loudest moment of x band-passed around f (a two-pole resonator, Q), within [from, to)
static size_t bandPeak(const Vec& x, double f, double Q, size_t from, size_t to, double sr = kSr)
{
    const double w0 = 2.0 * kPiD * f / sr, alpha = std::sin(w0) / (2.0 * Q);
    const double b0 = alpha, b2 = -alpha, a0 = 1.0 + alpha, a1 = -2.0 * std::cos(w0), a2 = 1.0 - alpha;
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0, best = -1.0;
    size_t at = from;
    to = std::min(to, x.size());
    for (size_t i = 0; i < to; ++i)
    {
        const double xi = x[i];
        const double y = (b0 * xi + b2 * x2 - a1 * y1 - a2 * y2) / a0;
        x2 = x1; x1 = xi; y2 = y1; y1 = y;
        if (i >= from && std::fabs(y) > best) { best = std::fabs(y); at = i; }
    }
    return at;
}

static void run(Engine& e, Vec& L, Vec& R, int block = 256)
{
    const int n = (int)L.size();
    for (int off = 0; off < n; off += block) e.process(L.data() + off, R.data() + off, std::min(block, n - off));
}
static Vec runMono(Engine& e, const Vec& in, int block = 256)
{
    Vec L = in, R = in;
    run(e, L, R, block);
    return L;
}
static Settings flat(double timeMs = 200.0)
{
    Settings s;
    s.timeMs = (float)timeMs; s.shape = kFlat; s.feedback = 0; s.damp = 0; s.width = 0; s.mix = 100; s.fft = 2;
    return s;
}
static Engine* make(const Settings& s, double sr = kSr)
{
    Engine* e = new Engine();
    e->setSettings(s);
    e->prepare(sr, 512);
    return e;
}
static std::vector<float> loadMix(const char* path)
{
    std::vector<float> v;
    if (FILE* f = std::fopen(path, "rb")) { std::fseek(f, 0, SEEK_END); v.resize((size_t)std::ftell(f) / 4); std::fseek(f, 0, SEEK_SET); if (std::fread(v.data(), 4, v.size(), f) != v.size()) v.clear(); std::fclose(f); }
    return v;
}

int main()
{
    // ---- the table
    {
        const auto& p = params();
        CHECK((int)p.size() == kNumParams && kNumParams == 23, "23 parameters (%d)", (int)p.size());
        CHECK(std::strcmp(p[kTime].symbol, "time") == 0 && std::strcmp(p[kFftSize].symbol, "fft_size") == 0 && std::strcmp(p[kBypass].symbol, "bypass") == 0, "symbols in place");
        CHECK(!(p[kFftSize].flags & kPAutomatable), "FFT SIZE is not automatable");
        CHECK((p[kFeedback].flags & kPAutomatable) && (p[kShape].flags & kPAutomatable) && (p[kShift].flags & kPAutomatable), "the rest is automatable");
        CHECK(presets().size() == 13 && std::strcmp(presets()[0].name, "Default") == 0, "Default and 12 presets (%d)", (int)presets().size());
        CHECK(p[kTime].min == 10.0f && p[kTime].max == 4000.0f && p[kFeedback].max == 110.0f && p[kShift].min == -12.0f && p[kShift].max == 12.0f, "ranges: TIME 10 ms - 4 s, FEEDBACK to 110 %%, SHIFT +-12");
    }

    // ---- latency: the dry comes out at the reported latency, MIX 0 is the aligned input, any size, rate and block
    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (int fft = 0; fft < kNumSizes; ++fft)
        {
            Settings s = flat(); s.fft = fft; s.mix = 0; s.feedback = 100; s.shift = 7; s.phase = 2; s.blur = 80;   // (all of it behind MIX 0)
            std::unique_ptr<Engine> e(make(s, sr));
            const int lat = e->latency();
            const size_t n = (size_t)(sr * 0.5) + 4096;
            Vec in = impulse(n, 3000);
            Vec out = runMono(*e, in, 333);
            size_t at = 0; for (size_t i = 0; i < out.size(); ++i) if (std::fabs(out[i]) > std::fabs(out[at])) at = i;
            if (fft == 0 || fft == 4 || sr == 48000.0)
                CHECK(lat == sizeFor(sr, fft) && at == 3000 + (size_t)lat && std::fabs(out[at] - 1.0f) < 1e-6f, "%.0f Hz FFT %d: latency %d is where the dry comes out (%zu)", sr, sizeFor(sr, fft), lat, at - 3000);
            else if (!(lat == sizeFor(sr, fft) && at == 3000 + (size_t)lat)) CHECK(false, "%.0f Hz FFT %d latency", sr, fft);
        }
    {
        // MIX 0 against the input over a noise signal, with the loop doing everything it can; blocks of 1, 64, 999 and 4096
        for (int block : { 1, 64, 999, 4096 })
        {
            Settings s = flat(); s.mix = 0; s.feedback = 110; s.shift = -5; s.phase = 1; s.shape = kScatterShape; s.blur = 60;
            std::unique_ptr<Engine> e(make(s));
            const size_t n = block == 1 ? 9000 : 60000;
            Vec in = noise(n, 0.2, 5), out = runMono(*e, in, block);
            double err = 0; const int lat = e->latency();
            for (size_t i = (size_t)lat; i < n; ++i) err = std::max(err, (double)std::fabs(out[i] - in[i - (size_t)lat]));
            CHECK(err < 1e-6, "MIX 0 is the input delayed by the latency, blocks of %d (error %.1e)", block, err);
        }
    }

    // ---- an impulse comes back at TIME, in every FFT size and sample rate
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (int fft = 0; fft < kNumSizes; ++fft)
        {
            const double timeMs = 250.0;
            Settings s = flat(timeMs); s.fft = fft;
            std::unique_ptr<Engine> e(make(s, sr));
            const int lat = e->latency(), hop = lat / 4;
            Vec in = impulse((size_t)(sr * 0.9), 1000);
            Vec out = runMono(*e, in);
            size_t at = 0; for (size_t i = 0; i < out.size(); ++i) if (std::fabs(out[i]) > std::fabs(out[at])) at = i;
            const double got = (double)(at - 1000 - (size_t)lat) * 1000.0 / sr;
            const double want = std::floor(timeMs * 0.001 * sr / hop + 0.5) * hop * 1000.0 / sr;   // whole hops
            CHECK(std::fabs(got - want) < 0.05 && std::fabs(got - timeMs) <= 0.5 * hop * 1000.0 / sr + 0.05 && std::fabs(out[at] - 1.0f) < 1e-3f,
                  "%.0f Hz FFT %d: the impulse returns after %.2f ms (TIME %.0f, hop %.2f ms), level %.4f", sr, sizeFor(sr, fft), got, timeMs, hop * 1000.0 / sr, out[at]);
        }
    {
        // the shortest delay is one hop; the longest, 4 s
        Settings s = flat(10.0); s.fft = 3;
        std::unique_ptr<Engine> e(make(s));
        Vec out = runMono(*e, impulse(30000, 500));
        size_t at = 0; for (size_t i = 0; i < out.size(); ++i) if (std::fabs(out[i]) > std::fabs(out[at])) at = i;
        CHECK(at - 500 - (size_t)e->latency() == (size_t)(e->latency() / 4), "TIME 10 ms at FFT 4096 is one hop (%zu samples)", at - 500 - (size_t)e->latency());
        Settings s4 = flat(4000.0); s4.fft = 2;
        std::unique_ptr<Engine> e4(make(s4));
        Vec o4 = runMono(*e4, impulse((size_t)(kSr * 4.3), 100));
        size_t a4 = 0; for (size_t i = 0; i < o4.size(); ++i) if (std::fabs(o4[i]) > std::fabs(o4[a4])) a4 = i;
        CHECK(std::fabs((double)(a4 - 100 - (size_t)e4->latency()) / kSr - 4.0) < 0.01, "TIME 4 s returns after %.3f s", (double)(a4 - 100 - (size_t)e4->latency()) / kSr);
    }
    {
        // the first repeat is the input: a noise burst comes back unchanged, whole-hop delay, the dry level
        Settings s = flat(300.0); s.fft = 3;
        std::unique_ptr<Engine> e(make(s));
        Vec in = noise(40000, 0.2, 9); in.resize(80000, 0.0f);
        Vec out = runMono(*e, in);
        const size_t d = (size_t)(e->latency() + e->latency() / 4 * (int)std::lround(300.0 * 0.001 * kSr / (e->latency() / 4)));
        double err = 0; for (size_t i = 0; i + d < out.size() && i < 40000; ++i) err = std::max(err, (double)std::fabs(out[i + d] - in[i]));
        CHECK(err < 2e-5, "the repeat is the input delayed by whole hops, sample for sample (error %.1e)", err);
    }

    // ---- the shapes: a frequency comes back at the delay its curve says (impulse in, band-passed)
    {
        struct Probe { double f; };
        const double probes[] = { 400.0, 1200.0, 4000.0, 9000.0 };
        auto arrivals = [&](const Settings& s, double* got, int fft = 2) {
            Settings t = s; t.fft = fft;
            std::unique_ptr<Engine> e(make(t));
            const size_t pos = 2000;
            Vec out = runMono(*e, impulse((size_t)(kSr * 1.7), pos));
            const int lat = e->latency();
            for (int i = 0; i < 4; ++i)
                got[i] = (double)((long)bandPeak(out, probes[i], 6.0, pos + (size_t)lat, out.size()) - (long)pos - lat) * 1000.0 / kSr;
        };
        auto expected = [&](const Settings& s, int i, int hop) {
            const float u = (float)((std::log2(probes[i]) - std::log2(20.0)) / (std::log2(20000.0) - std::log2(20.0)));
            double ms = s.timeMs * (double)curveAt(s.shape, u, 0.5f, s.tilt, s.scatter, s.steps, s.zigzag);
            return std::max(ms, hop * 1000.0 / kSr);
        };
        const int hop = 2048 / 4;
        {
            Settings s = flat(800.0); s.shape = kTiltShape; s.tilt = 100;
            double g[4]; arrivals(s, g);
            CHECK(g[0] < g[1] && g[1] < g[2] && g[2] < g[3], "TILT +100: higher frequencies come later (%.0f %.0f %.0f %.0f ms)", g[0], g[1], g[2], g[3]);
            bool ok = true; for (int i = 0; i < 4; ++i) ok = ok && std::fabs(g[i] - expected(s, i, hop)) < 40.0;
            CHECK(ok, "TILT +100: each frequency at its curve's time (%.0f %.0f %.0f %.0f ms; %.0f %.0f %.0f %.0f)", g[0], g[1], g[2], g[3], expected(s, 0, hop), expected(s, 1, hop), expected(s, 2, hop), expected(s, 3, hop));
            s.tilt = -100; arrivals(s, g);
            CHECK(g[0] > g[1] && g[1] > g[2] && g[2] > g[3], "TILT -100: lower frequencies come later (%.0f %.0f %.0f %.0f ms)", g[0], g[1], g[2], g[3]);
            s.tilt = 0; arrivals(s, g);
            CHECK(std::fabs(g[0] - 800.0) < 40.0 && std::fabs(g[3] - 800.0) < 40.0, "TILT 0 is flat (%.0f .. %.0f ms)", g[0], g[3]);
        }
        {
            Settings s = flat(800.0); s.shape = kStepsShape; s.steps = 4;
            double g[4]; arrivals(s, g);
            bool ok = true; for (int i = 0; i < 4; ++i) ok = ok && std::fabs(g[i] - expected(s, i, hop)) < 40.0;
            CHECK(ok && g[0] < g[2] && g[2] < g[3] + 1.0, "STEPS 4: the bands come at their stepped times (%.0f %.0f %.0f %.0f ms; %.0f %.0f %.0f %.0f)", g[0], g[1], g[2], g[3], expected(s, 0, hop), expected(s, 1, hop), expected(s, 2, hop), expected(s, 3, hop));
        }
        {
            Settings s = flat(800.0); s.shape = kZigzagShape; s.zigzag = 2;
            double g[4]; arrivals(s, g);
            bool ok = true; for (int i = 0; i < 4; ++i) ok = ok && std::fabs(g[i] - expected(s, i, hop)) < 40.0;
            CHECK(ok, "ZIGZAG 2: the triangle across frequency (%.0f %.0f %.0f %.0f ms; %.0f %.0f %.0f %.0f)", g[0], g[1], g[2], g[3], expected(s, 0, hop), expected(s, 1, hop), expected(s, 2, hop), expected(s, 3, hop));
        }
        {
            // SCATTER: the delays spread over the whole range, and are the same with the same seed
            Settings s = flat(800.0); s.shape = kScatterShape; s.scatter = 100;
            std::unique_ptr<Engine> e(make(s));
            Vec out = runMono(*e, impulse((size_t)(kSr * 1.2), 1000));
            const size_t d0 = 1000 + (size_t)e->latency();
            double e1 = 0, e2 = 0, e3 = 0, e4 = 0;   // energy in four quarters of 0..800 ms
            for (size_t i = d0; i < out.size(); ++i)
            {
                const double ms = (double)(i - d0) * 1000.0 / kSr, v = (double)out[i] * out[i];
                if (ms < 200) e1 += v; else if (ms < 400) e2 += v; else if (ms < 600) e3 += v; else if (ms < 850) e4 += v;
            }
            const double tot = e1 + e2 + e3 + e4;
            CHECK(e1 > 0.12 * tot && e2 > 0.12 * tot && e3 > 0.12 * tot && e4 > 0.12 * tot, "SCATTER 100 %%: the energy is spread over the delay range (%.0f %.0f %.0f %.0f %%)", 100 * e1 / tot, 100 * e2 / tot, 100 * e3 / tot, 100 * e4 / tot);
            CHECK(peakOf(out) < 0.35f, "SCATTER: no spike (peak %.3f)", peakOf(out));
            std::unique_ptr<Engine> e2e(make(s));
            Vec again = runMono(*e2e, impulse((size_t)(kSr * 1.2), 1000));
            CHECK(again == out, "the same seed gives the same delays");
            std::unique_ptr<Engine> e3e(make(s));
            e3e->setSeed(12345u);
            Vec other = runMono(*e3e, impulse((size_t)(kSr * 1.2), 1000));
            double dif = 0; for (size_t i = 0; i < out.size(); ++i) dif += std::fabs(out[i] - other[i]);
            CHECK(dif > 1.0 && e3e->seed() == 12345u, "another seed gives other delays (difference %.1f)", dif);
        }
    }

    // ---- feedback: 50 % is half the level per repeat
    {
        Settings s = flat(100.0); s.feedback = 50; s.fft = 2;
        std::unique_ptr<Engine> e(make(s));
        const size_t pos = 1000;
        Vec out = runMono(*e, impulse((size_t)(kSr * 1.0), pos));
        const int lat = e->latency(), hop = lat / 4, d = (int)std::lround(100.0 * 0.001 * kSr / hop) * hop;
        const double a1 = std::fabs(out[pos + (size_t)lat + (size_t)d]), a2 = std::fabs(out[pos + (size_t)lat + 2 * (size_t)d]), a3 = std::fabs(out[pos + (size_t)lat + 3 * (size_t)d]);
        CHECK(std::fabs(db(a2 / a1) + 6.02) < 0.2 && std::fabs(db(a3 / a2) + 6.02) < 0.2, "FEEDBACK 50 %%: every repeat -6 dB (%.3f %.3f %.3f)", a1, a2, a3);
        Settings s0 = flat(100.0); s0.feedback = 100;
        std::unique_ptr<Engine> e0(make(s0));
        Vec o0 = runMono(*e0, impulse((size_t)(kSr * 1.0), pos));
        const double b1 = std::fabs(o0[pos + (size_t)lat + (size_t)d]), b5 = std::fabs(o0[pos + (size_t)lat + 5 * (size_t)d]);
        CHECK(std::fabs(db(b5 / b1)) < 0.2, "FEEDBACK 100 %%: the repeats keep their level (%.3f, %.3f)", b1, b5);
    }
    {
        // FB TILT: + the highs ring longer, - the lows
        auto ring = [&](float tilt, double f) {
            Settings s = flat(120.0); s.feedback = 95; s.fbTilt = tilt; s.fft = 2;
            std::unique_ptr<Engine> e(make(s));
            Vec in = sine((size_t)(kSr * 0.15), f, 0.3); in.resize((size_t)(kSr * 2.0), 0.0f);
            Vec out = runMono(*e, in);
            return toneAmp(out, (size_t)(kSr * 0.9), (size_t)(kSr * 1.4), f);
        };
        CHECK(ring(100, 8000) > 4.0 * ring(100, 400) && ring(-100, 400) > 4.0 * ring(-100, 8000), "FB TILT: + rings the highs longer, - the lows (8k %.4f / 400 %.4f; %.4f / %.4f)", ring(100, 8000), ring(100, 400), ring(-100, 8000), ring(-100, 400));
        Settings sd = flat(120.0); sd.feedback = 80; sd.damp = 100;
        std::unique_ptr<Engine> ed(make(sd));
        Vec ind = sine((size_t)(kSr * 0.15), 6000, 0.3); ind.resize((size_t)(kSr * 1.0), 0.0f);
        Vec od = runMono(*ed, ind);
        Settings sn = sd; sn.damp = 0;
        std::unique_ptr<Engine> en(make(sn));
        Vec on = runMono(*en, ind);
        CHECK(toneAmp(od, (size_t)(kSr * 0.5), (size_t)(kSr * 0.9), 6000) < 0.25 * toneAmp(on, (size_t)(kSr * 0.5), (size_t)(kSr * 0.9), 6000), "DAMP 100 %% takes the repeats' highs down");
    }

    // ---- bounded: FEEDBACK 110 % with every SHIFT, PHASE, BLUR, shape and size, loud input
    {
        int combos = 0; bool ok = true; float worst = 0.0f; double worstRms = 0.0;
        Vec in = noise((size_t)(kSr * 3.0), 0.4, 77);
        for (size_t i = 0; i < in.size(); i += 5000) in[i] = 0.99f;   // clicks too
        in.resize((size_t)(kSr * 10.0), 0.0f);
        for (float shift : { -12.0f, -5.0f, 3.0f, 7.0f, 12.0f })
            for (int phase = 0; phase < 3; ++phase)
            {
                Settings s = flat(300.0); s.feedback = 110; s.damp = 0; s.fft = (combos % 3) + 1; s.shift = shift; s.phase = phase;
                s.blur = (combos % 2) ? 100.0f : 0.0f; s.shape = combos % kNumShapes; s.width = 50; s.fbTilt = (combos % 4 - 1) * 40.0f;
                std::unique_ptr<Engine> e(make(s));
                Vec o = runMono(*e, in);
                ok = ok && allFinite(o);
                worst = std::max(worst, peakOf(o));
                worstRms = std::max(worstRms, rms(o, (size_t)(kSr * 6.0), o.size()));
                ++combos;
            }
        CHECK(ok && worst <= 4.0f && worstRms < 1.0, "FEEDBACK 110 %% with SHIFT +-12, every PHASE, BLUR, shape and size: finite, peak %.2f (<= 4), late rms %.3f", worst, worstRms);
        // it rings on its own (self-oscillation) without input, and is still bounded
        Settings s = flat(200.0); s.feedback = 110; s.damp = 0; s.shift = 7; s.phase = 1; s.fft = 2;
        std::unique_ptr<Engine> e(make(s));
        Vec burst = noise(4800, 0.5, 3); burst.resize((size_t)(kSr * 10.0), 0.0f);
        Vec o = runMono(*e, burst);
        CHECK(allFinite(o) && peakOf(o) <= 4.0f, "110 %% with a short burst and SHIFT +7 stays bounded (peak %.2f, rms at 9 s %.4f)", peakOf(o), rms(o, (size_t)(kSr * 9), o.size()));
        // and 100 % / 110 % with a full-scale square wave
        Vec sq((size_t)(kSr * 6.0)); for (size_t i = 0; i < sq.size(); ++i) sq[i] = ((i / 100) & 1) ? 1.0f : -1.0f;
        Settings sf = flat(150.0); sf.feedback = 110; sf.damp = 0; sf.shift = -12; sf.fft = 3;
        std::unique_ptr<Engine> ef(make(sf));
        Vec of = runMono(*ef, sq);
        CHECK(allFinite(of) && peakOf(of) <= 4.0f, "a full-scale square into 110 %% and SHIFT -12: peak %.2f", peakOf(of));
    }

    // ---- freeze
    {
        Settings s = flat(300.0); s.feedback = 50; s.damp = 0; s.fft = 2; s.shape = kScatterShape; s.scatter = 100;
        std::unique_ptr<Engine> e(make(s));
        Vec in = noise((size_t)(kSr * 3.0), 0.05, 21); in.resize((size_t)(kSr * 14.0), 0.0f);
        Vec out(in.size());
        {
            Vec L = in, R = in;
            const int block = 256;
            for (int off = 0; off < (int)L.size(); off += block)
            {
                if (off >= (int)(kSr * 2.0) && !s.freeze) { s.freeze = true; e->setSettings(s); }
                e->process(L.data() + off, R.data() + off, std::min(block, (int)L.size() - off));
            }
            out = L;
        }
        const double r1 = rms(out, (size_t)(kSr * 3.5), (size_t)(kSr * 4.5)), r2 = rms(out, (size_t)(kSr * 7.0), (size_t)(kSr * 8.0)), r3 = rms(out, (size_t)(kSr * 12.0), (size_t)(kSr * 13.0));
        CHECK(r1 > 0.01 && std::fabs(db(r2 / r1)) < 1.5 && std::fabs(db(r3 / r1)) < 1.5, "FREEZE holds the texture for 10 s with the input gone (%.4f %.4f %.4f)", r1, r2, r3);
        // without it the same settings die away
        Settings s2 = s; s2.freeze = false;
        std::unique_ptr<Engine> e2(make(s2));
        Vec o2 = runMono(*e2, in);
        CHECK(rms(o2, (size_t)(kSr * 12.0), (size_t)(kSr * 13.0)) < 1e-4, "no freeze: the repeats are gone after 10 s (%.2e)", rms(o2, (size_t)(kSr * 12.0), (size_t)(kSr * 13.0)));
        // letting go: the frozen sound fades out with FEEDBACK 50 %
        Settings s3 = s; s3.freeze = false;
        std::unique_ptr<Engine> e3(make(s3));
        Vec L = in, R = in; Settings t = s3; t.freeze = true;
        for (int off = 0; off < (int)L.size(); off += 256)
        {
            if (off >= (int)(kSr * 2.0) && off < (int)(kSr * 2.0) + 256) e3->setSettings(t);
            if (off >= (int)(kSr * 6.0) && off < (int)(kSr * 6.0) + 256) { t.freeze = false; e3->setSettings(t); }
            e3->process(L.data() + off, R.data() + off, std::min(256, (int)L.size() - off));
        }
        CHECK(rms(L, (size_t)(kSr * 5.0), (size_t)(kSr * 6.0)) > 0.01 && rms(L, (size_t)(kSr * 12.0), (size_t)(kSr * 13.0)) < 0.1 * rms(L, (size_t)(kSr * 5.0), (size_t)(kSr * 6.0)),
              "releasing FREEZE lets it fade (%.4f -> %.4f)", rms(L, (size_t)(kSr * 5.0), (size_t)(kSr * 6.0)), rms(L, (size_t)(kSr * 12.0), (size_t)(kSr * 13.0)));
        // the fade: engaging freeze does not click
        double jump = 0, base = 0;
        for (size_t i = (size_t)(kSr * 1.9) + 1; i < (size_t)(kSr * 2.3); ++i) jump = std::max(jump, (double)std::fabs(out[i] - out[i - 1]));
        for (size_t i = (size_t)(kSr * 1.2) + 1; i < (size_t)(kSr * 1.6); ++i) base = std::max(base, (double)std::fabs(out[i] - out[i - 1]));
        CHECK(jump < 2.5 * base, "engaging FREEZE has no click (largest step %.4f against %.4f)", jump, base);
    }

    // ---- SHIFT: the repeats climb
    {
        Settings s = flat(100.0); s.feedback = 80; s.shift = 12; s.fft = 3;
        std::unique_ptr<Engine> e(make(s));
        Vec in = sine((size_t)(kSr * 0.5), 1000.0, 0.3); in.resize((size_t)(kSr * 2.0), 0.0f);
        Vec out = runMono(*e, in);
        const size_t from = (size_t)(kSr * 0.5) + (size_t)e->latency() + 2000, to = from + 4800;   // after the unshifted first repeat
        const double a1 = toneAmp(out, from + 4800, from + 9600, 1000.0), a2 = toneAmp(out, from + 4800, from + 9600, 2000.0), a4 = toneAmp(out, from + 14400, from + 19200, 4000.0);
        (void)to;
        CHECK(a2 > 0.03 && a2 > 3.0 * a1, "SHIFT +12: the repeats come back an octave up (2 kHz %.4f, 1 kHz %.4f, later 4 kHz %.4f)", a2, a1, a4);
        Settings sd = s; sd.shift = -12;
        std::unique_ptr<Engine> ed(make(sd));
        Vec in2 = sine((size_t)(kSr * 0.5), 2000.0, 0.3); in2.resize((size_t)(kSr * 2.0), 0.0f);
        Vec od = runMono(*ed, in2);
        const double d1 = toneAmp(od, from + 4800, from + 9600, 1000.0), d2 = toneAmp(od, from + 4800, from + 9600, 2000.0);
        CHECK(d1 > 0.03 && d1 > 3.0 * d2, "SHIFT -12: the repeats come back an octave down (1 kHz %.4f, 2 kHz %.4f)", d1, d2);
        // SHIFT 0 leaves the repeats where they were
        Settings s0 = s; s0.shift = 0;
        std::unique_ptr<Engine> e0(make(s0));
        Vec o0 = runMono(*e0, in);
        CHECK(toneAmp(o0, from + 4800, from + 9600, 1000.0) > 0.1, "SHIFT 0: the repeats stay at 1 kHz");
    }

    // ---- BLUR and PHASE
    {
        Vec in = noise(24000, 0.2, 31); in.resize((size_t)(kSr * 3.0), 0.0f);
        Settings s = flat(150.0); s.feedback = 85; s.damp = 10; s.fft = 2;
        std::unique_ptr<Engine> e(make(s));
        Vec k = runMono(*e, in);
        Settings sb = s; sb.blur = 100;
        std::unique_ptr<Engine> eb(make(sb));
        Vec b = runMono(*eb, in);
        CHECK(allFinite(b) && rms(b, 20000, 60000) > 0.2 * rms(k, 20000, 60000), "BLUR 100 %% keeps the repeats alive (%.4f against %.4f)", rms(b, 20000, 60000), rms(k, 20000, 60000));
        // a tone through random phases: the repeats lose the pure tone (a wash) but keep their level
        Vec tone = sine((size_t)(kSr * 0.4), 1500.0, 0.3); tone.resize((size_t)(kSr * 2.0), 0.0f);
        Settings sk = flat(120.0); sk.feedback = 80; sk.damp = 0; sk.fft = 2;
        Settings sr_ = sk; sr_.phase = 2;
        std::unique_ptr<Engine> ek(make(sk)), er(make(sr_));
        Vec ok = runMono(*ek, tone), orr = runMono(*er, tone);
        const size_t f0 = (size_t)(kSr * 0.7), f1 = (size_t)(kSr * 0.95);
        double resK = 0, resR = 0;
        const double ak = toneAmp(ok, f0, f1, 1500.0), ar = toneAmp(orr, f0, f1, 1500.0);
        // (the part of the window that is not the tone)
        { double e1 = 0, e2 = 0; const double w = 2.0 * kPiD * 1500.0 / kSr; double sc = 0, ss = 0, sc2 = 0, ss2 = 0;
          for (size_t i = f0; i < f1; ++i) { sc += ok[i] * std::cos(w * (double)i); ss += ok[i] * std::sin(w * (double)i); sc2 += orr[i] * std::cos(w * (double)i); ss2 += orr[i] * std::sin(w * (double)i); }
          const double n = (double)(f1 - f0); sc *= 2 / n; ss *= 2 / n; sc2 *= 2 / n; ss2 *= 2 / n;
          for (size_t i = f0; i < f1; ++i) { const double d1 = ok[i] - sc * std::cos(w * (double)i) - ss * std::sin(w * (double)i), d2 = orr[i] - sc2 * std::cos(w * (double)i) - ss2 * std::sin(w * (double)i); e1 += d1 * d1; e2 += d2 * d2; }
          resK = std::sqrt(e1 / n); resR = std::sqrt(e2 / n); }
        const double purK = ak / (std::sqrt(2.0) * rms(ok, f0, f1)), purR = ar / (std::sqrt(2.0) * rms(orr, f0, f1));
        CHECK(allFinite(orr) && rms(orr, f0, f1) > 0.3 * rms(ok, f0, f1) && purK > 0.9 && purR < 0.5, "PHASE Random washes the repeats (the tone is %.0f %% of the signal, was %.0f %%; level %.4f against %.4f)", 100 * purR, 100 * purK, rms(orr, f0, f1), rms(ok, f0, f1));
        (void)resK; (void)resR;
    }

    // ---- LOW / HIGH
    {
        for (int outside = 0; outside < 2; ++outside)
        {
            Settings s = flat(300.0); s.low = 2000; s.high = 20000; s.outside = outside; s.fft = 2;
            std::unique_ptr<Engine> e(make(s));
            Vec lowTone = sine((size_t)(kSr * 1.2), 500.0, 0.3), hiTone = sine((size_t)(kSr * 1.2), 5000.0, 0.3);
            Vec ol = runMono(*e, lowTone);
            std::unique_ptr<Engine> e2(make(s));
            Vec oh = runMono(*e2, hiTone);
            const size_t a = (size_t)(kSr * 0.2), b = (size_t)(kSr * 0.3);   // before the first repeat has come (latency + 300 ms)
            const size_t c = (size_t)(kSr * 0.6), d = (size_t)(kSr * 0.9);
            const double lowIn = toneAmp(ol, c, d, 500.0), hiEarly = toneAmp(oh, a, b, 5000.0), hiLate = toneAmp(oh, c, d, 5000.0);
            if (outside == 0) CHECK(std::fabs(db(lowIn / 0.3)) < 1.0 && hiEarly < 0.01 && std::fabs(db(hiLate / 0.3)) < 1.0, "OUTSIDE pass: 500 Hz stays (%.3f), 5 kHz is held back (%.4f) and comes later (%.3f)", lowIn, hiEarly, hiLate);
            else CHECK(lowIn < 0.003 && hiEarly < 0.01 && std::fabs(db(hiLate / 0.3)) < 1.0, "OUTSIDE mute: 500 Hz is gone (%.4f), 5 kHz comes later (%.3f)", lowIn, hiLate);
        }
        // a range that is open (the defaults) delays everything: nothing passes early
        Settings s = flat(300.0);
        std::unique_ptr<Engine> e(make(s));
        Vec out = runMono(*e, noise((size_t)(kSr * 0.6), 0.2, 4));
        CHECK(rms(out, (size_t)(kSr * 0.1), (size_t)(kSr * 0.3)) < 1e-4, "an open range delays every bin (nothing comes out before TIME: %.2e)", rms(out, (size_t)(kSr * 0.1), (size_t)(kSr * 0.3)));
    }

    // ---- WIDTH and stereo
    {
        Settings s = flat(300.0); s.width = 0; s.shape = kTiltShape; s.tilt = 100;
        std::unique_ptr<Engine> e(make(s));
        Vec l = noise((size_t)(kSr * 1.0), 0.2, 8), r = l;
        run(*e, l, r);
        CHECK(l == r, "WIDTH 0 with the same input on both channels gives the same output");
        s.width = 100;
        std::unique_ptr<Engine> e2(make(s));
        Vec l2 = noise((size_t)(kSr * 1.0), 0.2, 8), r2 = l2;
        run(*e2, l2, r2);
        double dif = 0, tot = 0; for (size_t i = 0; i < l2.size(); ++i) { dif += std::fabs(l2[i] - r2[i]); tot += std::fabs(l2[i]); }
        CHECK(dif > 0.3 * tot, "WIDTH 100 %% makes the channels different (%.0f %%)", 100 * dif / tot);
        // the channels are independent: nothing on the right, nothing out on the right
        Settings s3 = flat(200.0); s3.feedback = 70; s3.shift = 5; s3.phase = 1;
        std::unique_ptr<Engine> e3(make(s3));
        Vec l3 = noise((size_t)(kSr * 1.0), 0.2, 12), r3(l3.size(), 0.0f);
        run(*e3, l3, r3);
        CHECK(peakOf(r3) == 0.0f && peakOf(l3) > 0.01f, "a silent right channel stays silent");
    }

    // ---- block sizes render the same samples, odd ones included; mono/stereo
    {
        Settings s = flat(220.0); s.feedback = 85; s.shape = kScatterShape; s.shift = 4; s.phase = 1; s.blur = 30; s.width = 60; s.mix = 70; s.fft = 1;
        Vec in = noise((size_t)(kSr * 1.5), 0.25, 17);
        std::unique_ptr<Engine> a(make(s));
        Vec ref = runMono(*a, in, 256);
        bool same = true;
        for (int block : { 1, 7, 64, 999, 4096 })
        {
            std::unique_ptr<Engine> b(make(s));
            Vec o = runMono(*b, in, block);
            same = same && (o == ref);
        }
        CHECK(same, "blocks of 1, 7, 64, 999 and 4096 render the same samples as 256");
    }

    // ---- silence in, silence out; hot, odd input stays finite
    {
        Settings s = flat(100.0); s.feedback = 110; s.shift = 7; s.phase = 2; s.blur = 100; s.shape = kScatterShape; s.mix = 100;
        std::unique_ptr<Engine> e(make(s));
        Vec z((size_t)(kSr * 3.0), 0.0f);
        Vec o = runMono(*e, z);
        CHECK(peakOf(o) == 0.0f, "silence in, silence out (peak %.2e)", peakOf(o));
        Vec hot = noise((size_t)(kSr * 2.0), 3000.0, 2);
        Vec oh = runMono(*e, hot);
        Vec tail((size_t)(kSr * 6.0), 0.0f);
        Vec ot = runMono(*e, tail);
        CHECK(allFinite(oh) && allFinite(ot) && peakOf(oh) <= 4.0f * 1.0f + 1e-3f + 1.0f && peakOf(ot) <= 4.0f, "huge input (sigma 3000) stays finite and bounded (peak %.2f, tail %.2f)", peakOf(oh), peakOf(ot));
        Vec dc((size_t)(kSr * 2.0), 1.0f);
        Settings sd = flat(200.0); sd.feedback = 100;
        std::unique_ptr<Engine> ed(make(sd));
        Vec od = runMono(*ed, dc);
        CHECK(allFinite(od) && peakOf(od) <= 4.0f, "DC in stays bounded (peak %.2f)", peakOf(od));
        Settings sn; sn.timeMs = NAN; sn.feedback = NAN; sn.shift = INFINITY; sn.low = NAN; sn.mix = NAN; sn.outDb = NAN; sn.width = -INFINITY;
        std::unique_ptr<Engine> en(make(sn));
        Vec on = runMono(*en, noise(48000, 0.2, 6));
        CHECK(allFinite(on), "NaN and infinite settings are made safe");
    }

    // ---- sweeps: finite and click-free
    {
        // a 220 Hz tone: any click is a step far above the tone's own slope
        const size_t n = (size_t)(kSr * 10.0);
        Vec in = sine(n, 220.0, 0.3);
        const double slope = 0.3 * 2.0 * kPiD * 220.0 / kSr;
        auto sweep = [&](const char* name, std::function<void(Settings&, double)> f, double limit) {
            Settings s = flat(300.0); s.feedback = 40; s.mix = 100;
            std::unique_ptr<Engine> e(make(s));
            Vec L = in, R = in;
            for (size_t off = 0; off < n; off += 128)
            {
                f(s, (double)off / (double)n);
                e->setSettings(s);
                e->process(L.data() + off, R.data() + off, (int)std::min<size_t>(128, n - off));
            }
            double worst = 0; for (size_t i = (size_t)(kSr * 1.0); i < n; ++i) worst = std::max(worst, (double)std::fabs(L[i] - L[i - 1]));
            CHECK(allFinite(L) && worst < limit * slope, "%s sweep: finite, largest step %.1f x the tone's slope (limit %.0f)", name, worst / slope, limit);
        };
        sweep("TIME", [](Settings& s, double t) { s.timeMs = (float)(10.0 * std::pow(400.0, 0.5 - 0.5 * std::cos(2.0 * kPiD * t * 2.0))); }, 6.0);
        sweep("SYNC TIME", [](Settings& s, double t) { s.sync = true; s.note = (int)(t * 40.0) % kNumNotes; }, 6.0);
        sweep("SHAPE", [](Settings& s, double t) { s.shape = (int)(t * 25.0) % kNumShapes; s.tilt = (float)(100.0 * std::sin(t * 30.0)); s.steps = 2 + (int)(t * 300.0) % 31; s.zigzag = 1 + (int)(t * 200.0) % 16; }, 6.0);
        sweep("FEEDBACK", [](Settings& s, double t) { s.feedback = (float)(110.0 * (0.5 - 0.5 * std::cos(2.0 * kPiD * t * 6.0))); s.shape = kTiltShape; }, 6.0);
        sweep("SHIFT", [](Settings& s, double t) { s.shift = (float)(12.0 * std::sin(t * 40.0)); s.feedback = 70; }, 6.0);
        sweep("WIDTH, LOW, HIGH", [](Settings& s, double t) { s.width = (float)(50.0 + 50.0 * std::sin(t * 20.0)); s.low = (float)(20.0 * std::pow(300.0, 0.5 + 0.5 * std::sin(t * 25.0))); s.high = 20000.0f; s.shape = kTiltShape; }, 6.0);
        sweep("FREEZE, BLUR, PHASE", [](Settings& s, double t) { s.freeze = ((int)(t * 12.0) % 2) == 1; s.blur = (float)(100.0 * t); s.phase = (int)(t * 9.0) % 3; s.feedback = 60; }, 6.0);
        // random settings, odd blocks: finite, bounded
        std::mt19937 rng(99);
        auto U = [&](double a, double b) { return a + (b - a) * (double)(rng() & 0xFFFFFF) / 16777216.0; };
        Settings s = flat(300.0);
        std::unique_ptr<Engine> e(make(s));
        Vec L = noise((size_t)(kSr * 20.0), 0.3, 41), R = L;
        bool fin = true; float pk = 0.0f;
        for (size_t off = 0; off < L.size(); )
        {
            const int blk = 1 + (int)(rng() % 700);
            if (rng() % 7 == 0)
            {
                s.timeMs = (float)U(10, 4000); s.shape = (int)(rng() % kNumShapes); s.tilt = (float)U(-100, 100); s.scatter = (float)U(0, 100);
                s.steps = 2 + (int)(rng() % 31); s.zigzag = 1 + (int)(rng() % 16); s.feedback = (float)U(0, 110); s.fbTilt = (float)U(-100, 100);
                s.damp = (float)U(0, 100); s.freeze = (rng() % 5) == 0; s.shift = (float)U(-12, 12); s.blur = (float)U(0, 100); s.phase = (int)(rng() % 3);
                s.low = (float)U(20, 20000); s.high = (float)U(20, 20000); s.outside = (int)(rng() % 2); s.width = (float)U(0, 100);
                s.fft = (int)(rng() % kNumSizes); s.mix = (float)U(0, 100); s.outDb = (float)U(-24, 6); s.sync = (rng() % 3) == 0; s.note = (int)(rng() % kNumNotes);
                e->setSettings(s);
            }
            const int m = (int)std::min<size_t>((size_t)blk, L.size() - off);
            e->process(L.data() + off, R.data() + off, m);
            off += (size_t)m;
        }
        for (size_t i = 0; i < L.size(); ++i) { fin = fin && std::isfinite(L[i]) && std::isfinite(R[i]); pk = std::max(pk, std::max(std::fabs(L[i]), std::fabs(R[i]))); }
        CHECK(fin && pk < 10.0f, "20 s of random settings (every FFT size, odd blocks): finite, peak %.2f", pk);
    }

    // ---- FFT SIZE switching fades and does not click
    {
        Vec in = sine((size_t)(kSr * 6.0), 220.0, 0.3);
        Settings s = flat(100.0); s.feedback = 30; s.mix = 100;
        std::unique_ptr<Engine> e(make(s));
        Vec L = in, R = in; std::vector<int> lats;
        for (size_t off = 0; off < L.size(); off += 256)
        {
            if (off % (size_t)(kSr * 0.5) < 256) { s.fft = (int)((off / (size_t)(kSr * 0.5)) % kNumSizes); e->setSettings(s); }
            e->process(L.data() + off, R.data() + off, (int)std::min<size_t>(256, L.size() - off));
            lats.push_back(e->latency());
        }
        double worst = 0; const double slope = 0.3 * 2.0 * kPiD * 220.0 / kSr;
        for (size_t i = 1; i < L.size(); ++i) worst = std::max(worst, (double)std::fabs(L[i] - L[i - 1]));
        CHECK(allFinite(L) && worst < 4.0 * slope, "switching the FFT size every 0.5 s: no click (largest step %.1f x the tone's slope)", worst / slope);
        bool seen = false; for (int l : lats) seen = seen || l == 8192;
        CHECK(seen && e->latency() > 0, "the latency follows the size (reached %d)", e->latency());
    }

    // ---- other sample rates: the tempo-synced time
    {
        for (double sr : { 44100.0, 96000.0 })
        {
            Settings s = flat(); s.sync = true; s.note = kNote8; s.fft = 1;
            std::unique_ptr<Engine> e(make(s, sr));
            Transport t; t.bpm = 120.0; e->setTransport(t);
            Vec out = runMono(*e, impulse((size_t)(sr * 1.0), 100));
            size_t at = 0; for (size_t i = 0; i < out.size(); ++i) if (std::fabs(out[i]) > std::fabs(out[at])) at = i;
            const double got = (double)(at - 100 - (size_t)e->latency()) / sr;
            CHECK(std::fabs(got - 0.25) < 0.5 * (e->latency() / 4) / sr + 1e-4, "%.0f Hz: 1/8 at 120 BPM returns after %.4f s", sr, got);
        }
        Settings s = flat(); s.sync = true; s.note = kNote4; s.fft = 1;
        std::unique_ptr<Engine> e(make(s));
        Transport t; t.bpm = 60.0; e->setTransport(t);
        Vec out = runMono(*e, impulse((size_t)(kSr * 2.0), 100));
        size_t at = 0; for (size_t i = 0; i < out.size(); ++i) if (std::fabs(out[i]) > std::fabs(out[at])) at = i;
        CHECK(std::fabs((double)(at - 100 - (size_t)e->latency()) / kSr - 1.0) < 0.02, "1/4 at 60 BPM returns after %.3f s", (double)(at - 100 - (size_t)e->latency()) / kSr);
    }

    // ---- the presets run: finite, bounded, and they do something
    {
        const auto& pr = presets();
        const auto& ps = params();
        bool ok = true; float worst = 0.0f;
        std::vector<float> mix = loadMix(pump_test_mix());
        for (const Preset& p : pr)
        {
            Settings s;
            float v[kNumParams];
            for (int i = 0; i < kNumParams; ++i) v[i] = ps[(size_t)i].def;
            for (const auto& pv : p.values) for (int i = 0; i < kNumParams; ++i) if (std::strcmp(ps[(size_t)i].symbol, pv.symbol) == 0) v[i] = pv.value;
            s.timeMs = v[kTime]; s.sync = v[kSync] >= 0.5f; s.note = (int)v[kDivision]; s.shape = (int)v[kShape]; s.tilt = v[kTilt]; s.scatter = v[kScatter];
            s.steps = (int)v[kSteps]; s.zigzag = (int)v[kZigzag]; s.feedback = v[kFeedback]; s.fbTilt = v[kFbTilt]; s.damp = v[kDamp]; s.freeze = v[kFreeze] >= 0.5f;
            s.shift = v[kShift]; s.blur = v[kBlur]; s.phase = (int)v[kPhase]; s.low = v[kLow]; s.high = v[kHigh]; s.outside = (int)v[kOutside]; s.width = v[kWidth];
            s.fft = (int)v[kFftSize]; s.mix = v[kMix]; s.outDb = v[kOutGain];
            std::unique_ptr<Engine> e(make(s));
            Vec L, R;
            if (mix.size() >= 2 * 48000 * 8) { L.resize(48000 * 8); R.resize(48000 * 8); for (size_t i = 0; i < L.size(); ++i) { L[i] = mix[2 * i]; R[i] = mix[2 * i + 1]; } }
            else { L = noise(48000 * 8, 0.2, 5); R = L; }
            run(*e, L, R);
            ok = ok && allFinite(L) && allFinite(R);
            const float pk = std::max(peakOf(L), peakOf(R));
            worst = std::max(worst, pk);
            if (pk > 4.5f) { ok = false; printf("  preset %s peak %.2f\n", p.name, pk); }
        }
        CHECK(ok, "every factory preset renders the test mix finite and bounded (worst peak %.2f)", worst);
    }

    // ---- CPU
    {
        Settings s = flat(400.0); s.feedback = 80; s.shift = 7; s.phase = 1; s.blur = 50; s.shape = kScatterShape; s.fft = 2;
        for (int fft : { 0, 2, 4 })
        {
            s.fft = fft;
            std::unique_ptr<Engine> e(make(s));
            Vec L = noise((size_t)(kSr * 10.0), 0.2, 3), R = L;
            const auto t0 = std::chrono::steady_clock::now();
            run(*e, L, R, 128);
            const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            printf("  cpu: FFT %d, everything on: %.1f ms of CPU per second of audio\n", sizeFor(kSr, fft), sec * 100.0);
        }
    }

    printf(fails ? "\n%d FAILED\n" : "\nall ok\n", fails);
    return fails ? 1 : 0;
}
