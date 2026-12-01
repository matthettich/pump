// pump WARBLE: the parameter table is stable (count, symbols, ranges, the BLOOM button a momentary parameter); silence in is
// exactly silence out (hiss off) at every setting; MIX 0 is the input exactly, aligned by the reported latency; the output is
// the same for every block size (with settings, BLOOM and STOP changed at fixed samples); STEREO 0 is the same warble on both
// channels and 100 is not; the warble's pitch swing stays inside its caps and the wow rate and BLOOM time follow the tempo;
// BLOOM ramps the modulation depth and the wet amount from nearly nothing to their set values over BLOOM TIME along an eased
// curve, and restarts; the tape stop slows the pitch to nothing, goes silent and comes back at pitch and level; AGE pushes
// the warble, the hiss and the dropouts up; random settings, tempo and triggers and absurd input stay finite, bounded and
// free of denormals; and the click check: a faded-in 1 kHz sine with every parameter jumped every 0.5 s (toggles, BLOOM and
// STOP too), high-passed at 5 kHz, stays under -50 dBFS with saturation, hiss and dropouts at 0 (and with dropouts at 100,
// whose dips must not click either). Also prints CPU.
#include "TestMix.hpp"
#include "../plugins/warble/WarbleEngine.hpp"
#include <chrono>
#include <cstdio>
#include <random>

using namespace pump;
using namespace pump::warble;
static int fails = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++fails; printf("  FAIL: "); } else printf("  ok: "); printf(__VA_ARGS__); printf("\n"); } while (0)

static std::vector<float> loadMix(const char* path)
{
    std::vector<float> v;
    if (FILE* f = std::fopen(path, "rb")) { std::fseek(f, 0, SEEK_END); v.resize((size_t)std::ftell(f) / 4); std::fseek(f, 0, SEEK_SET); if (std::fread(v.data(), 4, v.size(), f) != v.size()) v.clear(); std::fclose(f); }
    return v;
}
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
// the frequency of a tone from its rising zero crossings in [from, to)
static double zcFreq(const std::vector<float>& x, size_t from, size_t to, double sr)
{
    double first = -1, last = -1; int count = 0;
    for (size_t i = from + 1; i < std::min(to, x.size()); ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f)
        {
            const double t = (double)(i - 1) + (double)x[i - 1] / ((double)x[i - 1] - x[i]);
            if (first < 0) first = t; else ++count;
            last = t;
        }
    return count > 0 ? sr * count / (last - first) : 0.0;
}
// the range of the frequency of a tone over [from, to), in windows of 40 ms
static double freqSpread(const std::vector<float>& x, size_t from, size_t to, double sr)
{
    const size_t w = (size_t)(0.04 * sr);
    double lo = 1e9, hi = 0.0;
    for (size_t i = from; i + w <= to; i += w / 2)
    {
        const double f = zcFreq(x, i, i + w, sr);
        if (f > 0) { lo = std::min(lo, f); hi = std::max(hi, f); }
    }
    return hi > lo ? hi - lo : 0.0;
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
// a settings change, BLOOM or a transport at a given sample
struct Event { size_t at; int kind; Settings s; Transport t; };   // kind 0 settings, 1 bloom, 2 transport
static void runEvents(Engine& e, std::vector<float>& L, std::vector<float>& R, int block, const std::vector<Event>& ev)
{
    const size_t n = L.size();
    size_t i = 0, k = 0;
    while (i < n)
    {
        while (k < ev.size() && ev[k].at <= i)
        {
            if (ev[k].kind == 0) e.setSettings(ev[k].s); else if (ev[k].kind == 1) e.triggerBloom(); else e.setTransport(ev[k].t);
            ++k;
        }
        size_t end = std::min(n, i + (size_t)block);
        if (k < ev.size()) end = std::min(end, std::max(ev[k].at, i + 1));
        e.process(L.data() + i, R.data() + i, (int)(end - i));
        i = end;
    }
}
// a Settings with every control at a random value in its range (the symbols' order is the parameter table's)
static Settings randomSettings(std::mt19937& rng, bool clean)
{
    std::uniform_real_distribution<double> u(0.0, 1.0);
    auto lg = [&](double lo, double hi) { return lo * std::pow(hi / lo, u(rng)); };
    Settings s;
    s.wow = 100.0 * u(rng); s.wowRate = lg(kWowRateMin, kWowRateMax); s.sync = u(rng) < 0.3; s.note = (int)(u(rng) * kNumNotes);
    s.flutter = 100.0 * u(rng); s.flutterRate = lg(kFlutterRateMin, kFlutterRateMax);
    s.drift = 100.0 * u(rng); s.driftSpeed = lg(kDriftSpeedMin, kDriftSpeedMax); s.stereo = 100.0 * u(rng);
    s.saturation = clean ? 0.0 : 100.0 * u(rng); s.tone = 100.0 * u(rng);
    s.hiss = clean ? 0.0 : 100.0 * u(rng); s.dropouts = clean ? 0.0 : 100.0 * u(rng); s.age = clean ? 0.0 : 100.0 * u(rng);
    s.bloomOn = u(rng) < 0.5; s.bloomTime = lg(kBloomMin, kBloomMax);
    s.stop = u(rng) < 0.3; s.stopTime = lg(kStopMin, kStopMax);
    s.mix = 100.0 * u(rng); s.outDb = -24.0 + 48.0 * u(rng);
    return s;
}

// an 8th-order Butterworth high-pass at 5 kHz: four biquads (RBJ) with the Q of each pole pair
struct HighPass8 {
    struct Bq { double b0, b1, b2, a1, a2, z1 = 0, z2 = 0; double run(double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; } } q[4];
    explicit HighPass8(double sr, double fc = 5000.0)
    {
        const double Q[4] = { 0.5098, 0.6013, 0.9000, 2.5629 };
        for (int k = 0; k < 4; ++k)
        {
            const double w = kTwoPi * fc / sr, c = std::cos(w), al = std::sin(w) / (2.0 * Q[k]), a0 = 1.0 + al;
            q[k].b0 = (1.0 + c) * 0.5 / a0; q[k].b1 = -(1.0 + c) / a0; q[k].b2 = q[k].b0; q[k].a1 = -2.0 * c / a0; q[k].a2 = (1.0 - al) / a0;
        }
    }
    double run(double x) { for (Bq& b : q) x = b.run(x); return x; }
};
// the click check: a faded-in 1 kHz sine, every parameter jumped every 0.5 s; the peak of what is above 5 kHz, in dBFS
static double clickPeakDb(double sr, bool clean, uint32_t seed, double seconds, double dropouts, double* low = nullptr)
{
    std::mt19937 rng(seed);
    Engine e; Settings s = randomSettings(rng, clean); s.dropouts = dropouts; e.setSettings(s); e.prepare(sr, 512);
    const int n = (int)(sr * seconds), jump = (int)(0.5 * sr);
    std::vector<float> L((size_t)n), R((size_t)n);
    for (int i = 0; i < n; ++i)
    {
        const double fade = std::min(1.0, (double)i / (0.5 * sr));
        L[(size_t)i] = R[(size_t)i] = (float)(0.5 * fade * fade * std::sin(kTwoPi * 1000.0 * i / sr));
    }
    HighPass8 hl(sr), hr(sr);
    double pk = 0.0, lo = 1e9;
    int pos = 0, next = jump;
    while (pos < n)
    {
        if (pos >= next)
        {
            Settings t = randomSettings(rng, clean);
            t.dropouts = dropouts;
            e.setSettings(t);
            if (rng() % 3 == 0) e.triggerBloom();
            next += jump;
        }
        const int m = std::min(n - pos, std::min(next - pos, 100));
        e.process(L.data() + pos, R.data() + pos, m);
        for (int i = pos; i < pos + m; ++i)
        {
            const double a = hl.run(L[(size_t)i]), b = hr.run(R[(size_t)i]);
            if (i > (int)(0.8 * sr)) pk = std::max(pk, std::max(std::fabs(a), std::fabs(b)));
        }
        pos += m;
    }
    if (low) *low = lo;
    return db(pk);
}

int main()
{
    const std::vector<float> mix = loadMix(pump_test_mix());
    if (mix.empty()) { printf("no test mix\n"); return 1; }

    // ---- the parameter table: count, symbols (append only), defaults, ranges, presets
    {
        const char* const sym[] = { "wow", "wow_rate", "sync", "wow_note", "flutter", "flutter_rate", "drift", "drift_speed", "stereo", "saturation", "tone",
                                    "hiss", "dropouts", "age", "bloom_on", "bloom", "bloom_time", "stop", "stop_time", "mix", "out_gain", "bypass" };
        const auto& p = params();
        bool same = (int)p.size() == kNumParams && kNumParams == (int)(sizeof sym / sizeof sym[0]);
        for (size_t i = 0; same && i < p.size(); ++i) same = std::strcmp(p[i].symbol, sym[i]) == 0 && p[i].def >= p[i].min && p[i].def <= p[i].max;
        CHECK(same, "%zu parameters, symbols and indices as released", p.size());
        CHECK((p[kBloom].flags & kPNoUndo) && (p[kBloom].flags & kPBoolean) && (p[kBloom].flags & kPAutomatable), "BLOOM is a momentary, automatable parameter (not in undo, A/B or presets)");
        CHECK((p[kStop].flags & kPBoolean) && p[kBypass].flags & kPBypass, "STOP is a toggle, BYPASS the host bypass");
        CHECK(p[kWowRate].min == 0.1f && p[kWowRate].max == 4.0f && p[kFlutterRate].min == 4.0f && p[kFlutterRate].max == 20.0f && p[kBloomTime].min == 1.0f && p[kBloomTime].max == 64.0f &&
              p[kHiss].def == 0.0f && p[kDropouts].def == 0.0f && p[kAge].def == 0.0f && p[kBloomOn].def == 0.0f,
              "ranges: wow 0.1-4 Hz, flutter 4-20 Hz, bloom time 1-64; hiss, dropouts, age and bloom off by default");
        CHECK(presets().size() >= 9 && presets().size() <= 13 && std::strcmp(presets()[0].name, "Default") == 0, "%zu factory presets, Default first", presets().size());
        bool names = true;
        for (const char* n : { "Come Up", "Melting Cassette", "Seasick", "Warm Dissolve", "Dream Reel", "Slow Bloom", "Subtle Wow", "Broken Pocket Player" })
        {
            bool f = false; for (const Preset& pr : presets()) f = f || std::strcmp(pr.name, n) == 0;
            names = names && f;
        }
        CHECK(names, "the dream and subtle presets are there");
    }
    // ---- pure functions: the tempo, the bloom curve, the caps
    {
        CHECK(std::fabs(wowHz(true, kNote2, 0.6, 120.0) - 1.0) < 1e-9 && std::fabs(wowHz(true, kNote4, 0.6, 120.0) - 2.0) < 1e-9 && std::fabs(wowHz(false, kNote2, 7.0, 120.0) - 4.0) < 1e-9,
              "wow rate: a 1/2 note at 120 BPM is 1 Hz, a 1/4 is 2 Hz, free rates clamp to 4 Hz");
        CHECK(std::fabs(bloomSeconds(true, 8.0, 120.0, 4.0) - 16.0) < 1e-9 && std::fabs(bloomSeconds(false, 8.0, 120.0, 4.0) - 8.0) < 1e-9 && std::fabs(bloomSeconds(true, 2.4, 60.0, 3.0) - 6.0) < 1e-9,
              "bloom time: 8 bars at 120 BPM is 16 s, 2 bars of 3/4 at 60 BPM is 6 s, free it is seconds");
        bool mono = true; for (int i = 1; i <= 100; ++i) mono = mono && bloomEase(i / 100.0) >= bloomEase((i - 1) / 100.0);
        CHECK(mono && bloomEase(0.0) == 0.0 && bloomEase(1.0) == 1.0 && bloomEase(0.25) < 0.1 && bloomEase(0.5) < 0.4 && bloomEase(0.75) > 0.7, "bloom curve: 0 to 1, slow at first (%.3f at 25%%, %.3f at 50%%), then rising", bloomEase(0.25), bloomEase(0.5));
        bool cap = true;
        for (double hz = kWowRateMin; hz <= kWowRateMax; hz *= 1.05) cap = cap && excursionMs(1.0, kWowMaxMs, kWowCents, hz * 1.2) <= kWowMaxMs && kTwoPi * hz * 0.8 * excursionMs(1.0, kWowMaxMs, kWowCents, hz * 1.2) * 0.001 <= std::exp2(kWowCents / 1200.0) - 1.0 + 1e-9;
        for (double hz = kFlutterRateMin; hz <= kFlutterRateMax; hz *= 1.05) cap = cap && kTwoPi * hz * 1.54 * excursionMs(1.0, kFlutterMaxMs, kFlutterCents, hz * 1.55) * 0.001 <= std::exp2(kFlutterCents / 1200.0) - 1.0 + 1e-9;
        CHECK(cap && kWowMaxMs + kFlutterMaxMs + kDriftMaxMs < kBaseMs, "the excursions stay inside their pitch caps and (all together, %.1f ms) inside the %.1f ms base delay", kWowMaxMs + kFlutterMaxMs + kDriftMaxMs, kBaseMs);
        CHECK(aged(25.0, 0.0, 0.7) == 0.25 && aged(25.0, 100.0, 0.7) > 0.7 && aged(100.0, 100.0, 1.0) == 1.0 && aged(0.0, 100.0, 0.5) == 0.5, "AGE adds to what is set and never past the top");
    }

    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        printf("== %.0f Hz\n", sr);
        // ---- silence in is silence out (hiss off), at defaults and at random settings, with BLOOM and STOP
        {
            bool exact = true; size_t worst = 0;
            std::mt19937 rng(7);
            for (int k = 0; k < 12; ++k)
            {
                Settings s = k == 0 ? Settings() : randomSettings(rng, false);
                s.hiss = 0.0; if (k > 0) s.age = 0.0;
                Engine e; e.setSettings(s); e.prepare(sr, 512);
                std::vector<float> L((size_t)(sr * 3.0), 0.0f), R = L;
                runEvents(e, L, R, 480, { { (size_t)(sr * 1.0), 1, s, {} } });
                for (size_t i = 0; i < L.size(); ++i) if (L[i] != 0.0f || R[i] != 0.0f) { exact = false; worst = i; break; }
            }
            CHECK(exact, "silence in, silence out: exactly zero at the defaults and at 11 random settings (hiss off)%s", exact ? "" : " (first sample off shown in the log)");
            (void)worst;
        }
        // ---- MIX 0 is the input exactly, delayed by the latency
        {
            Settings s; s.mix = 0.0; s.wow = 100; s.flutter = 100; s.drift = 100; s.saturation = 100; s.hiss = 100; s.dropouts = 100; s.age = 100; s.tone = 100; s.stereo = 100;
            s.bloomOn = true; s.outDb = 0.0;
            Engine e; e.setSettings(s); e.prepare(sr, 512);
            const int n = (int)(sr * 2.0);
            std::vector<float> L((size_t)n), R((size_t)n), L0, R0;
            for (int i = 0; i < n; ++i) { L[(size_t)i] = mix[(size_t)(2 * i) % mix.size()]; R[(size_t)i] = mix[(size_t)(2 * i + 1) % mix.size()]; }
            L0 = L; R0 = R;
            runEvents(e, L, R, 333, { { (size_t)(sr * 0.5), 1, s, {} } });
            const int lat = e.latency();
            bool same = true;
            for (int i = 0; i < n; ++i)
            {
                const float wl = i >= lat ? L0[(size_t)(i - lat)] : 0.0f, wr = i >= lat ? R0[(size_t)(i - lat)] : 0.0f;
                if (L[(size_t)i] != wl || R[(size_t)i] != wr) { same = false; break; }
            }
            CHECK(same && lat == (int)std::lround(0.0215 * sr), "mix 0 = the input exactly, %d samples late (%.1f ms), however hard everything else is set", lat, 1000.0 * lat / sr);
        }
        // ---- block-size independence: settings, BLOOM and STOP changed at fixed samples
        {
            std::mt19937 rng(11);
            const int n = (int)(sr * 8.0);
            std::vector<Event> ev;
            Settings s0 = randomSettings(rng, false); s0.bloomOn = true; s0.mix = 80; s0.stop = false; s0.dropouts = 60; s0.hiss = 20;
            for (int k = 1; k <= 7; ++k)
            {
                Settings s = randomSettings(rng, false); s.bloomOn = k % 2 == 1; s.stop = k == 3 || k == 4; s.stopTime = 0.6; s.dropouts = 70; s.hiss = 15;
                ev.push_back({ (size_t)(sr * (double)k * 1.0 + 17 * k), 0, s, {} });
                if (k % 2 == 1) ev.push_back({ (size_t)(sr * (double)k * 1.0 + 40 * k + 3), 1, {}, {} });
                Transport t; t.bpm = 70.0 + 20.0 * k; t.valid = true; t.playing = true; t.barQuarters = 4.0;
                ev.push_back({ (size_t)(sr * (double)k * 1.0 + 100), 2, {}, t });
            }
            std::sort(ev.begin(), ev.end(), [](const Event& a, const Event& b) { return a.at < b.at; });
            std::vector<float> ref; double worst = 0;
            for (int block : { 1, 7, 64, 333, 4096 })
            {
                Engine e; e.setSettings(s0); e.prepare(sr, 512);
                std::vector<float> L((size_t)n), R((size_t)n);
                for (int i = 0; i < n; ++i) { L[(size_t)i] = mix[(size_t)(2 * i) % mix.size()]; R[(size_t)i] = mix[(size_t)(2 * i + 1) % mix.size()]; }
                runEvents(e, L, R, block, ev);
                if (ref.empty()) ref = L;
                else for (int i = 0; i < n; ++i) worst = std::max(worst, (double)std::fabs(L[(size_t)i] - ref[(size_t)i]));
            }
            CHECK(worst == 0.0, "block sizes 1, 7, 64, 333 and 4096 give the same output with settings, BLOOM, STOP and tempo changed at fixed samples (max difference %.2g)", worst);
        }
        // ---- STEREO: 0 is one warble on both channels, 100 is two
        {
            Settings s; s.mix = 100; s.wow = 80; s.flutter = 60; s.drift = 80; s.saturation = 0; s.hiss = 0;
            double d0 = 0, d100 = 0;
            for (int st : { 0, 100 })
            {
                s.stereo = st;
                Engine e; e.setSettings(s); e.prepare(sr, 512);
                std::vector<float> L = sine(sr, 6.0, 1000.0, 0.4), R = L;
                run(e, L, R, 256);
                double d = 0; for (size_t i = (size_t)(sr * 1.0); i < L.size(); ++i) d = std::max(d, (double)std::fabs(L[i] - R[i]));
                (st == 0 ? d0 : d100) = d;
            }
            CHECK(d0 == 0.0 && d100 > 0.2, "STEREO 0: left and right identical (max difference %.2g); 100: independent warbles (max difference %.2f)", d0, d100);
        }
        // ---- the warble's size: the pitch swing at full depth stays inside the caps, and is there
        {
            Settings s; s.mix = 100; s.wow = 100; s.flutter = 100; s.drift = 100; s.stereo = 100; s.saturation = 0; s.tone = 0;
            Engine e; e.setSettings(s); e.prepare(sr, 512);
            std::vector<float> L = sine(sr, 20.0, 1000.0, 0.4), R = L;
            run(e, L, R, 256);
            const int cnt = 2048;
            std::vector<float> c(cnt);
            double mx = 0;
            for (int ch = 0; ch < 2; ++ch) { e.pitchRing[ch].readLatest(c.data(), cnt); for (float v : c) mx = std::max(mx, (double)std::fabs(v)); }
            const double spread = freqSpread(L, (size_t)(sr * 2.0), L.size(), sr);
            CHECK(mx > 60.0 && mx < kWowCents + kFlutterCents + kDriftCents + 30.0, "all three at 100 %%: the pitch swings %.0f cents at most (caps %.0f + %.0f + %.0f); the tone's frequency spreads %.0f Hz", mx, kWowCents, kFlutterCents, kDriftCents, spread);
        }
        // ---- BLOOM: the depth and the wet amount come up from nearly nothing along the eased curve, and it restarts
        {
            Settings s; s.mix = 100; s.wow = 100; s.wowRate = 0.5; s.flutter = 0; s.drift = 0; s.stereo = 0; s.saturation = 0; s.tone = 0; s.bloomOn = true; s.bloomTime = 4.0;
            Engine e; e.setSettings(s); e.prepare(sr, 512);
            const int n = (int)(sr * 12.0);
            std::vector<float> L = sine(sr, 12.0, 1000.0, 0.4), R = L;
            std::vector<double> bs;   // the eased amount, every 0.25 s
            const int step = (int)(0.25 * sr);
            for (int off = 0; off < n; off += step)
            {
                if (off == (int)(1.0 * sr) || off == (int)(7.0 * sr)) e.triggerBloom();
                e.process(L.data() + off, R.data() + off, std::min(step, n - off));
                bs.push_back(e.bloomAmount());
            }
            // triggered at 1.0 s: the amount 0.5 s, 2 s (p = 0.5), 4 s and 5.5 s later; triggered again at 7.0 s: 0.5 s and 3 s later
            const double b15 = bs[5], b30 = bs[11], b50 = bs[19], b65 = bs[25], b72 = bs[29], b100 = bs[45];
            CHECK(b15 < 0.05 && std::fabs(b30 - bloomEase(0.5)) < 0.1 && b50 > 0.95 && b65 > 0.99, "BLOOM TIME 4 s: the amount is %.3f at 0.5 s, %.3f at 2 s (p = 0.5: the curve says %.3f), %.3f at 4 s, %.3f at 5.5 s", b15, b30, bloomEase(0.5), b50, b65);
            CHECK(b72 < 0.15 && b100 > 0.97, "BLOOM again at 7 s: it is back down (%.3f at 7.5 s) and up again (%.3f at 11.5 s)", b72, b100);
            // the audio: the frequency of the tone moves a little at first, a lot at the end
            const double early = freqSpread(L, (size_t)(1.2 * sr), (size_t)(1.9 * sr), sr), late = freqSpread(L, (size_t)(5.0 * sr), (size_t)(6.8 * sr), sr);
            CHECK(early < 0.2 * late && late > 35.0, "the tone's frequency spreads %.1f Hz in the first second of the bloom, %.0f Hz once it has taken hold", early, late);
            // the wet amount: the same at MIX 50, the output is the delayed dry at first and the warble later
            Settings m = s; m.mix = 50.0; m.wow = 100; m.bloomTime = 8.0;
            Engine f; f.setSettings(m); f.prepare(sr, 512);
            std::vector<float> a = sine(sr, 8.0, 1000.0, 0.4), b = a;
            const std::vector<float> dryIn = a;
            f.triggerBloom();
            run(f, a, b, 256);
            const int lat = f.latency();
            auto err = [&](double t0, double t1) {
                double e2 = 0; size_t k = 0;
                for (size_t i = (size_t)(t0 * sr); i < (size_t)(t1 * sr); ++i, ++k) { const double d = (double)a[i] - dryIn[i - (size_t)lat]; e2 += d * d; }
                return std::sqrt(e2 / (double)std::max<size_t>(1, k)) / 0.2828;
            };
            const double e0 = err(0.4, 0.7), e1 = err(7.2, 7.95);
            CHECK(e0 < 0.1 * e1 && e1 > 0.15, "wet amount at MIX 50: the output differs from the delayed dry by %.3f at the start of the bloom and %.3f once it has bloomed (of the signal)", e0, e1);
            // BLOOM ON off: the warble is there at once, and the button does nothing
            Settings o = s; o.bloomOn = false;
            Engine g; g.setSettings(o); g.prepare(sr, 512);
            std::vector<float> c = sine(sr, 3.0, 1000.0, 0.4), d = c;
            g.triggerBloom();
            run(g, c, d, 256);
            CHECK(g.bloomAmount() > 0.999f && freqSpread(c, (size_t)(0.5 * sr), (size_t)(2.5 * sr), sr) > 35.0, "BLOOM ON off: full depth from the start, BLOOM does nothing");
        }
        // ---- the tape stop: the pitch slows to nothing, silence, then back at pitch and level
        {
            Settings s; s.mix = 100; s.wow = 0; s.flutter = 0; s.drift = 0; s.saturation = 0; s.tone = 0; s.stopTime = 1.0; s.stop = false;
            Engine e; e.setSettings(s); e.prepare(sr, 512);
            const int n = (int)(sr * 7.0);
            std::vector<float> L = sine(sr, 7.0, 1000.0, 0.4), R = L;
            std::vector<Event> ev;
            Settings st = s; st.stop = true; ev.push_back({ (size_t)(1.0 * sr), 0, st, {} });
            ev.push_back({ (size_t)(4.0 * sr), 0, s, {} });
            std::vector<float> spd;
            // run in 10 ms slices and keep the speed feed
            {
                size_t i = 0, k = 0;
                while (i < (size_t)n)
                {
                    while (k < ev.size() && ev[k].at <= i) e.setSettings(ev[k++].s);
                    const size_t m = std::min((size_t)(0.01 * sr), (size_t)n - i);
                    e.process(L.data() + i, R.data() + i, (int)m);
                    spd.push_back(e.speed());
                    i += m;
                }
            }
            // the stop starts at 1.0 s and takes 1 s: u = 0.3 at 1.3 s
            const double f13 = zcFreq(L, (size_t)(1.28 * sr), (size_t)(1.32 * sr), sr);
            double minSpeed = 1.0; for (size_t k = 100; k < 200; ++k) minSpeed = std::min(minSpeed, (double)spd[k]);
            CHECK(minSpeed < 0.001 && std::fabs(spd[129] - tapeSpeed(0.3)) < 0.02, "STOP: the speed reaches %.4f after STOP TIME and is %.2f at 30%% of it (the curve says %.2f)", minSpeed, spd[129], tapeSpeed(0.3));
            CHECK(std::fabs(f13 - 1000.0 * tapeSpeed(0.3)) < 60.0, "STOP: the 1 kHz tone is at %.0f Hz where the tape runs at %.0f %% speed", f13, 100.0 * tapeSpeed(0.3));
            const double quiet = rms(L, (size_t)(2.2 * sr), (size_t)(3.9 * sr));
            CHECK(quiet < 1e-6, "STOP: silent while stopped (rms %.2g)", quiet);
            // released at 4.0 s: back to pitch and level after STOP TIME and the 60 ms resync
            const double fb = zcFreq(L, (size_t)(5.4 * sr), (size_t)(6.6 * sr), sr);
            const double lvl = rms(L, (size_t)(5.4 * sr), (size_t)(6.6 * sr)) / (0.4 / std::sqrt(2.0));
            CHECK(std::fabs(fb - 1000.0) < 3.0 && std::fabs(db(lvl)) < 0.5, "STOP released: back at %.1f Hz and %.2f dB of the level", fb, db(lvl));
            // the head that was left behind joined the live signal: the output is the input delayed by the latency again
            double dev = 0; const int lat = e.latency();
            const std::vector<float> in = sine(sr, 7.0, 1000.0, 0.4);
            for (size_t i = (size_t)(6.0 * sr); i < (size_t)(6.5 * sr); ++i) dev = std::max(dev, (double)std::fabs(L[i] - in[i - (size_t)lat]));
            CHECK(dev < 0.05, "STOP released: the wet is the live signal again, %d samples late (max difference %.3f of 0.4)", lat, dev);
        }
        // ---- AGE: the warble, hiss and dropouts grow
        {
            double spread[2] = {}, hissRms[2] = {}, dips[2] = {};
            for (int a = 0; a < 2; ++a)
            {
                Settings s; s.mix = 100; s.wow = 20; s.flutter = 10; s.drift = 10; s.stereo = 0; s.saturation = 0; s.tone = 0; s.hiss = 0; s.dropouts = 0; s.age = a ? 100.0 : 0.0;
                Engine e; e.setSettings(s); e.prepare(sr, 512);
                std::vector<float> L = sine(sr, 30.0, 1000.0, 0.4), R = L;
                run(e, L, R, 256);
                spread[a] = freqSpread(L, (size_t)(sr * 2.0), (size_t)(sr * 12.0), sr);
                // the envelope in 20 ms windows: dips below -6 dB of the typical level
                const size_t w = (size_t)(0.02 * sr); int cnt = 0; bool in = false;
                for (size_t i = (size_t)(sr * 2.0); i + w <= L.size(); i += w)
                {
                    const double r = rms(L, i, i + w) / (0.4 / std::sqrt(2.0));
                    if (r < 0.5 && !in) { ++cnt; in = true; } else if (r >= 0.7) in = false;
                }
                dips[a] = cnt;
                Engine h; h.setSettings(s); h.prepare(sr, 512);
                std::vector<float> Z((size_t)(sr * 2.0), 0.0f), Z2 = Z;
                run(h, Z, Z2, 256);
                hissRms[a] = rms(Z, (size_t)(sr * 0.5), Z.size());
            }
            CHECK(spread[1] > 2.5 * spread[0] + 5.0 && hissRms[0] == 0.0 && hissRms[1] > 1e-4 && dips[0] == 0 && dips[1] >= 3,
                  "AGE 0 -> 100: the tone's frequency spreads %.1f -> %.1f Hz, hiss %.0f -> %.1f dBFS, dropouts %.0f -> %.0f in 28 s", spread[0], spread[1], db(hissRms[0]), db(hissRms[1]), dips[0], dips[1]);
        }
        // ---- hiss: off is silent, on is noise at a level that rises with the knob, and it is not a tone
        {
            double r[3];
            int k = 0;
            for (double h : { 0.0, 30.0, 100.0 })
            {
                Settings s; s.hiss = h; s.mix = 100.0;
                Engine e; e.setSettings(s); e.prepare(sr, 512);
                std::vector<float> L((size_t)(sr * 2.0), 0.0f), R = L;
                run(e, L, R, 256);
                r[k++] = rms(L, (size_t)(sr * 0.5), L.size());
            }
            CHECK(r[0] == 0.0 && r[1] > 1e-5 && r[2] > 5.0 * r[1] && r[2] < 0.05, "HISS 0 / 30 / 100: %.0f / %.1f / %.1f dBFS", db(r[0]), db(r[1]), db(r[2]));
        }
        // ---- the click check: every parameter jumped every 0.5 s, the output above 5 kHz stays under -50 dBFS
        {
            double worst = -200.0; bool ok = true;
            for (uint32_t seed : { 1u, 2u, 3u, 4u })
            {
                const double pk = clickPeakDb(sr, true, seed, 20.0, 0.0);
                worst = std::max(worst, pk);
                if (pk >= -50.0) ok = false;
            }
            CHECK(ok, "click check (saturation, hiss, dropouts, age at 0): a faded-in 1 kHz sine, every parameter jumped every 0.5 s for 80 s, the part above 5 kHz peaks at %.1f dBFS (limit -50)", worst);
            double pk2 = -200.0;
            for (uint32_t seed : { 5u, 6u }) pk2 = std::max(pk2, clickPeakDb(sr, true, seed, 20.0, 100.0));
            CHECK(pk2 < -50.0, "click check with DROPOUTS at 100: the dips are smooth (the part above 5 kHz peaks at %.1f dBFS)", pk2);
        }
        // ---- random settings, tempo, BLOOM and STOP changes, absurd input: finite, bounded, no denormals
        {
            Engine e; Settings s; e.setSettings(s); e.prepare(sr, 512);
            std::mt19937 rng(42);
            std::uniform_real_distribution<double> u(0.0, 1.0);
            bool finite = true, den = false; double peak = 0; size_t pos = 0;
            std::vector<float> L(1300), R(1300);
            for (int it = 0; it < 2500; ++it)
            {
                if (it % 4 == 0) { s = randomSettings(rng, false); s.mix = it % 8 == 0 ? 100.0 : s.mix; e.setSettings(s); }
                if (it % 11 == 3) { Transport t; t.bpm = 40.0 + u(rng) * 200.0; t.ppq = u(rng) * 64.0; t.valid = u(rng) < 0.6; t.playing = u(rng) < 0.7; t.barQuarters = u(rng) < 0.5 ? 4.0 : 3.0; e.setTransport(t); }
                if (it % 13 == 5) e.triggerBloom();
                const int bs = 1 + (int)(u(rng) * 1290);
                for (int i = 0; i < bs; ++i)
                {
                    L[(size_t)i] = mix[(pos * 2) % mix.size()]; R[(size_t)i] = mix[(pos * 2 + 1) % mix.size()]; ++pos;
                    if (it == 1200 && i == 0) L[0] = 1000.0f;   // absurd (but finite) input
                }
                e.process(L.data(), R.data(), bs);
                std::vector<float> a(L.begin(), L.begin() + bs), b(R.begin(), R.begin() + bs);
                finite = finite && !bad(a, den) && !bad(b, den);
                if (it < 1200) for (int i = 0; i < bs; ++i) peak = std::max(peak, (double)std::max(std::fabs(L[(size_t)i]), std::fabs(R[(size_t)i])));
            }
            CHECK(finite && !den && peak < 70.0, "random settings, tempo, BLOOM and STOP: finite and bounded, no denormals (peak %.1f; then a +60 dB input spike, still finite)", peak);
            // a long tail of silence after loud input: the filters and the line run out to nothing without denormals
            Settings q; q.saturation = 100; q.hiss = 0; q.mix = 100; q.stereo = 100;
            Engine f; f.setSettings(q); f.prepare(sr, 512);
            std::vector<float> x((size_t)(sr * 40.0), 0.0f), y = x;
            for (size_t i = 0; i < (size_t)(sr * 0.5); ++i) x[i] = y[i] = 0.9f * (float)std::sin(kTwoPi * 220.0 * (double)i / sr);
            bool d2 = false, nan2 = false;
            for (size_t off = 0; off < x.size(); off += 4800)
            {
                const size_t m = std::min<size_t>(4800, x.size() - off);
                f.process(x.data() + off, y.data() + off, (int)m);
                std::vector<float> c(x.begin() + (long)off, x.begin() + (long)(off + m));
                nan2 = nan2 || bad(c, d2);
            }
            CHECK(!nan2 && !d2 && rms(x, x.size() - (size_t)sr, x.size()) == 0.0, "40 s of silence after loud input: finite, no denormals, and silent in the end");
        }
        // ---- CPU
        {
            const int n = (int)(sr * 4.0);
            for (int worstCase = 0; worstCase < 2; ++worstCase)
            {
                Settings s;
                if (worstCase) { s.wow = s.flutter = s.drift = s.stereo = s.saturation = s.tone = s.hiss = s.dropouts = 100; s.age = 50; s.bloomOn = true; }
                Engine e; e.setSettings(s); e.prepare(sr, 512);
                std::vector<float> L((size_t)n), R((size_t)n);
                for (int i = 0; i < n; ++i) { L[(size_t)i] = mix[(size_t)(2 * i) % mix.size()]; R[(size_t)i] = mix[(size_t)(2 * i + 1) % mix.size()]; }
                const auto t0 = std::chrono::steady_clock::now();
                run(e, L, R, 512);
                const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                printf("  cpu: %-9s %.1f %% of one core\n", worstCase ? "worst case" : "defaults", 100.0 * secs / 4.0);
            }
        }
    }
    if (fails) { printf("%d failure(s)\n", fails); return 1; }
    printf("all passed\n");
    return 0;
}
