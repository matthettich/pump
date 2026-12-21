// pump VINTAGE (engine only): the parameter table, the mapping to the core's 0..255 values and the factory presets; each
// model's converter runs at its own rate (hold steps counted over a second at 44.1 / 48 / 96 kHz, scaled by RATE, never
// above the host's); 12-bit and 16-bit step sizes and the companded 8-bit curve; the level stays put across models and
// across positive DRIVE; FILTER 0 is raw and higher is darker; NOISE 0 keeps silence silent, above it there is hiss
// always and hum only on the models that have it; MIX 0 is the input, bit for bit; block-size independence without
// noise; the plugin's Engine is exactly Core with settled settings; every host rate; random settings and absurd input
// stay finite, bounded and free of denormals; the bypass passes the input. Also prints CPU.
#include "TestMix.hpp"
#include "../plugins/vintage/VintageEngine.hpp"
#include "dsp/Bypass.hpp"
#include <chrono>
#include <cstdio>
#include <random>

using namespace pump;
using namespace pump::vintage;
static int fails = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++fails; printf("  FAIL: "); } else printf("  ok: "); printf(__VA_ARGS__); printf("\n"); } while (0)

static double db(double g) { return 20.0 * std::log10(g + 1e-30); }
using Buf = std::vector<float>;

static void run(Core& c, Buf& L, Buf& R, const CoreParams& p, int block = 128)
{
    const int n = (int)L.size();
    for (int off = 0; off < n; off += block) c.process(L.data() + off, R.data() + off, std::min(block, n - off), p);
}
static Buf through(const CoreParams& p, const Buf& in, double sr = 48000.0, int block = 128, Buf* right = nullptr)
{
    Core c; c.prepare(sr);
    Buf L = in, R = in;
    run(c, L, R, p, block);
    if (right) *right = R;
    return L;
}
static double rms(const Buf& x, size_t from, size_t to)
{
    to = std::min(to, x.size());
    double e = 0; for (size_t i = from; i < to; ++i) e += (double)x[i] * x[i];
    return std::sqrt(e / std::max<size_t>(1, to - from));
}
// amplitude of the component at `hz` in [from, to) (Hann-windowed DFT bin; a sine of amplitude A reads A)
static double toneAmp(const Buf& x, size_t from, size_t to, double hz, double sr)
{
    to = std::min(to, x.size());
    double re = 0, im = 0, wsum = 0;
    const double N = (double)(to - from);
    for (size_t i = from; i < to; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos(kTwoPi * (double)(i - from) / N);
        const double ph = kTwoPi * hz * (double)i / sr;
        re += w * x[i] * std::cos(ph); im += w * x[i] * std::sin(ph); wsum += w;
    }
    return 2.0 * std::sqrt(re * re + im * im) / wsum;
}
static Buf sine(double seconds, double hz, double amp, double sr = 48000.0)
{
    Buf x((size_t)(sr * seconds));
    for (size_t i = 0; i < x.size(); ++i) x[i] = (float)(amp * std::sin(kTwoPi * hz * (double)i / sr));
    return x;
}
static Buf white(size_t n, double amp, unsigned seed)
{
    std::mt19937 g(seed); std::uniform_real_distribution<float> u(-(float)amp, (float)amp);
    Buf x(n); for (auto& v : x) v = u(g);
    return x;
}
static CoreParams clean(int model) { CoreParams p; p.model = model; p.filter = 0; p.noise = 0; return p; }
static float presetValue(const Preset& p, const char* sym, float def)
{
    for (const auto& v : p.values) if (std::strcmp(v.symbol, sym) == 0) return v.value;
    return def;
}
static CoreParams fromPreset(const Preset& pr, double* outDb = nullptr)
{
    const auto& ps = params();
    auto g = [&](int i) { return ps[(size_t)i].clamp(presetValue(pr, ps[(size_t)i].symbol, ps[(size_t)i].def)); };
    CoreParams p;
    p.model = (int)g(kModel); p.drive = coreDrive(g(kDrive)); p.filter = coreFilter(g(kFilter)); p.rate = coreRate(g(kRate));
    p.noise = coreUnit(g(kNoise)); p.mix = coreUnit(g(kMix));
    if (outDb) *outDb = g(kOutGain);
    return p;
}

int main()
{
    printf("pump VINTAGE\n");
    const pump::DenormalGuard dg;   // as the plugin runs

    // ---- the table, the mapping, the presets
    {
        const auto& ps = params();
        CHECK((int)ps.size() == kNumParams && std::strcmp(ps[kModel].symbol, "model") == 0 && (ps[kBypass].flags & kPBypass), "%d parameters, MODEL first, BYPASS last", (int)ps.size());
        const CoreParams d = fromPreset(presets()[0]), o;
        CHECK(std::strcmp(presets()[0].name, "Default") == 0 && d.model == 0 && d.drive == 128.0 && d.filter == 120.0 && d.rate == 1.0 && d.noise == 70.0 / 255.0 && d.mix == 1.0
              && o.model == d.model && o.drive == d.drive && o.filter == d.filter && o.noise == d.noise,
              "Default is the original's defaults exactly (drive %g, filter %g, rate %g, noise %.17g, mix %g)", d.drive, d.filter, d.rate, d.noise, d.mix);
        bool steps = true;
        for (int n = 0; n <= 255; ++n)
            steps = steps && coreUnit(step255(n)) == n / 255.0 && coreFilter(step255(n)) == n && coreDrive(driveDbOf(n)) == n;
        CHECK(steps, "every 0..255 step survives the round trip through a float parameter (DRIVE, FILTER, NOISE / MIX)");
        CHECK(coreDrive(-12) == 0 && coreDrive(12) == 255 && coreFilter(0) == 0 && coreFilter(0.01) == 1 && coreFilter(100) == 255 && coreRate(25) == 0.25,
              "end stops: drive 0..255, filter RAW / 1 / 255, rate 0.25");
        // Thunder Plus's FX_FACTORY.vsamp: { model, drive, filter, rate (0..255), noise }
        static const int tp[9][5] = { { 0, 128, 150, 255, 70 }, { 0, 128, 0, 255, 70 }, { 0, 128, 110, 0, 70 }, { 2, 170, 120, 255, 70 }, { 4, 128, 90, 255, 70 },
                                      { 5, 128, 60, 255, 110 }, { 6, 128, 40, 255, 130 }, { 7, 128, 110, 255, 70 }, { 1, 128, 130, 255, 150 } };
        bool same = true;
        for (int i = 0; i < 9; ++i)
        {
            const CoreParams p = fromPreset(presets()[(size_t)i + 1]);
            const double rate = 0.25 + (tp[i][3] / 255.0) * 0.75;
            if (p.model != tp[i][0] || p.drive != tp[i][1] || p.filter != tp[i][2] || p.rate != rate || p.noise != tp[i][4] / 255.0 || p.mix != 1.0)
            { same = false; printf("    preset %s differs\n", presets()[(size_t)i + 1].name); }
        }
        CHECK(same, "the nine ported presets land on the original's numbers exactly");
        bool inRange = true;
        for (const auto& pr : presets())
            for (const auto& v : pr.values)
            {
                const ParamSpec* sp = nullptr;
                for (const auto& p : ps) if (std::strcmp(p.symbol, v.symbol) == 0) sp = &p;
                if (!sp || v.value < sp->min || v.value > sp->max) inRange = false;
            }
        CHECK(inRange, "%d presets name known parameters, inside their ranges", (int)presets().size());
    }

    // ---- each converter runs at its own rate: hold steps counted over one second of white noise
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        const Buf in = white((size_t)sr * 2, 0.7, 7);
        bool ok = true; double worst = 0;
        for (int m = 0; m < kNumModels; ++m)
            for (double rate : { 1.0, 0.5, 0.25 })
            {
                CoreParams p = clean(m); p.rate = rate;
                const Buf y = through(p, in, sr);
                int steps = 0;
                // (between steps only the DC block moves the output, far less than this)
                for (size_t i = (size_t)sr; i < (size_t)sr * 2; ++i) if (std::fabs(y[i] - y[i - 1]) > 0.0015f) ++steps;
                const double want = std::min(sr, kModels[m].rate * rate), err = std::fabs(steps - want) / want;
                worst = std::max(worst, err);
                if (err > 0.03 || Core::effectiveRate(m, rate, sr) != want || steps > (int)sr) { ok = false; printf("    %s rate %.2f: %d steps, want %.0f\n", kModelNames[m], rate, steps, want); }
            }
        CHECK(ok, "%.1f kHz host: all 8 models step at their rate x RATE (100 / 50 / 25 %%), never above the host's (worst %.2f %% off)", sr / 1000.0, 100.0 * worst);
    }

    // ---- word lengths
    {
        auto stepNear = [](double x, int bits, bool comp) {
            const double a = Core::quantise(x, bits, comp);
            double t = x; while (Core::quantise(t, bits, comp) == a) t += 1e-7;
            return Core::quantise(t, bits, comp) - a;
        };
        CHECK(std::fabs(stepNear(0.3, 12, false) - 1.0 / 2048.0) < 1e-12 && std::fabs(stepNear(0.3, 16, false) - 1.0 / 32768.0) < 1e-12,
              "12-bit steps are 1/2048, 16-bit 1/32768");
        CHECK(Core::quantise(1.0, 12, false) == 2047.0 / 2048.0 && Core::quantise(-1.0, 12, false) == -1.0, "full scale: -1 .. 2047/2048");
        const double quiet = stepNear(0.01, 8, true), loud = stepNear(0.9, 8, true);
        CHECK(quiet < 0.002 && loud > 0.02 && loud > 10.0 * quiet && std::fabs(Core::quantise(1.0, 8, true) - 1.0) < 1e-12 && Core::quantise(0.0, 8, true) == 0.0,
              "companded 8-bit: steps of %.5f near 0.01, %.4f near 0.9 (finer when quiet)", quiet, loud);
    }

    // ---- level
    {
        bool ok = true; double lo = 0, hi = 0;
        const Buf in = sine(1.0, 220.0, 0.3);
        for (int m = 0; m < kNumModels; ++m)
        {
            const Buf y = through(clean(m), in);
            const double g = db(rms(y, 24000, 48000) / rms(in, 24000, 48000));
            lo = std::min(lo, g); hi = std::max(hi, g);
            if (std::fabs(g) > 1.0) { ok = false; printf("    %s: %+.2f dB\n", kModelNames[m], g); }
        }
        CHECK(ok, "a 220 Hz sine keeps its level through every model (%+.2f .. %+.2f dB)", lo, hi);
        const Buf soft = sine(1.0, 220.0, 0.1);
        const double ref = rms(through(clean(0), soft), 24000, 48000);
        double up = 0;
        for (int d : { 140, 170, 200, 255 }) { CoreParams p = clean(0); p.drive = d; up = std::max(up, std::fabs(db(rms(through(p, soft), 24000, 48000) / ref))); }
        CHECK(up < 0.05, "DRIVE above 0 dB is taken off again (%.3f dB at most, below clipping)", up);
        CoreParams p = clean(0); p.drive = 0;
        const double down = db(rms(through(p, soft), 24000, 48000) / ref);
        CHECK(std::fabs(down + 12.0) < 0.1, "DRIVE below 0 dB lowers the level, as in the original (%.2f dB at the bottom)", down);
        p = clean(0); p.drive = 255;
        const Buf hot = through(p, sine(1.0, 220.0, 0.9));
        CHECK(rms(hot, 24000, 48000) < 0.3, "DRIVE clips a loud input, then compensates (rms %.3f)", rms(hot, 24000, 48000));
    }

    // ---- FILTER
    {
        const Buf in = sine(1.0, 9000.0, 0.5);
        for (int m : { 0, 3 })
        {
            double a[4]; int k = 0;
            for (int f : { 0, 1, 120, 255 }) { CoreParams p = clean(m); p.filter = f; a[k++] = toneAmp(through(p, in), 12000, 48000, 9000.0, 48000.0); }
            CHECK(a[0] > a[1] && a[1] > a[2] && a[2] > a[3] && a[3] < 0.1 * a[0], "%s: FILTER 0 / 1 / 120 / 255 leave a 9 kHz sine at %.1f / %.1f / %.1f / %.1f dB",
                  kModelNames[m], db(a[0]), db(a[1]), db(a[2]), db(a[3]));
        }
        // the images of the raw converter above its Nyquist: 1 kHz at 7.8 kHz images at 6.81 kHz
        const Buf low = sine(1.0, 1000.0, 0.5);
        CoreParams p = clean(5);
        const double raw = toneAmp(through(p, low), 12000, 48000, 6810.0, 48000.0);
        p.filter = 120;
        const double filtered = toneAmp(through(p, low), 12000, 48000, 6810.0, 48000.0);
        CHECK(raw > 0.02 && filtered < 0.25 * raw, "RAW keeps the converter's images (%.1f dB), FILTER removes them (%.1f dB)", db(raw), db(filtered));
    }

    // ---- NOISE
    {
        const Buf zero(48000, 0.0f);
        bool silent = true;
        for (int m = 0; m < kNumModels; ++m)
        {
            CoreParams p; p.model = m; p.noise = 0;
            Buf R; const Buf L = through(p, zero, 48000.0, 128, &R);
            for (size_t i = 0; i < L.size(); ++i) if (L[i] != 0.0f || R[i] != 0.0f) silent = false;
        }
        CHECK(silent, "NOISE 0: silence in is exactly silence out, every model");
        bool hissOk = true, humOk = true;
        for (int m = 0; m < kNumModels; ++m)
        {
            CoreParams p; p.model = m; p.noise = 1.0; p.filter = 0;
            const Buf L = through(p, zero);
            const double level = rms(L, 12000, 48000), hum = toneAmp(L, 12000, 48000, 60.0, 48000.0), want = kModels[m].hum * 0.004;
            if (level < kModels[m].hiss * 0.01 * 0.4) hissOk = false;
            if (want > 0 ? std::fabs(hum - want) > 0.25 * want : hum > 1.5e-4) { humOk = false; printf("    %s: 60 Hz at %.2g, want %.2g\n", kModelNames[m], hum, want); }
        }
        CHECK(hissOk, "NOISE: every model hisses");
        CHECK(humOk, "NOISE: 60 Hz hum only on the models that have it (both 12-bit drum samplers, the soft one, the companded one)");
    }

    // ---- MIX 0 is the input
    {
        const Buf in = white(48000, 1.3, 3);
        bool exact = true;
        for (int m = 0; m < kNumModels; ++m)
        {
            CoreParams p; p.model = m; p.mix = 0; p.noise = 1; p.drive = 230;
            Buf R; const Buf L = through(p, in, 48000.0, 100, &R);
            exact = exact && L == in && R == in;
        }
        CHECK(exact, "MIX 0: the output is the input, bit for bit");
    }

    // ---- block size (without noise), and Engine == Core
    {
        const Buf in = white(48000, 0.8, 11);
        bool ok = true;
        for (int m = 0; m < kNumModels; ++m)
        {
            CoreParams p; p.model = m; p.noise = 0; p.drive = 160;
            const Buf a = through(p, in, 48000.0, 128);
            for (int block : { 1, 17, 512, 48000 }) ok = ok && a == through(p, in, 48000.0, block);
        }
        CHECK(ok, "NOISE 0: identical output for blocks of 1, 17, 128, 512 and 48000");
        bool same = true;
        for (const auto& pr : presets())
        {
            const CoreParams p = fromPreset(pr);
            Core c; c.prepare(48000.0);
            Engine e; e.setSettings(p, 0.0); e.prepare(48000.0, 512);
            Buf a = in, b = in, x = in, y = in;
            run(c, a, b, p, 128);
            for (size_t off = 0; off < x.size(); off += 512) { const int n = (int)std::min<size_t>(512, x.size() - off); e.setSettings(p, 0.0); e.process(x.data() + off, y.data() + off, n); }
            same = same && a == x && b == y;
        }
        CHECK(same, "the plugin's Engine (512-sample host blocks) is bit for bit the Core at 128, every preset");
        // a MIX change is ramped, and ends exactly on the new value
        CoreParams p = clean(0);
        Engine e; e.setSettings(p, 0.0); e.prepare(48000.0, 128);
        Buf L = in, R = in;
        e.process(L.data(), R.data(), 4800);
        p.mix = 0; e.setSettings(p, 0.0);
        e.process(L.data() + 4800, R.data() + 4800, 4800);
        bool landed = true; for (size_t i = 4800 + 1100; i < 9600; ++i) landed = landed && L[i] == in[i];
        CHECK(landed && std::fabs(L[4800] - in[4800]) > 0.0f, "a MIX change ramps over 20 ms and lands exactly");
        e.setSettings(p, -6.0); Buf l = sine(0.5, 100.0, 0.5), r = l; const Buf ref = l;
        e.process(l.data(), r.data(), (int)l.size());
        CHECK(std::fabs(db(rms(l, 12000, l.size()) / rms(ref, 12000, ref.size())) + 6.0) < 0.01, "OUTPUT -6 dB");
    }

    // ---- host rates, every preset, absurd input, random settings
    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        bool ok = true; float peak = 0;
        const Buf in = white((size_t)(sr * 0.5), 1.0, 5);
        for (const auto& pr : presets())
        {
            const Buf y = through(fromPreset(pr), in, sr);
            float pk = 0; for (float v : y) { if (!std::isfinite(v)) ok = false; pk = std::max(pk, std::fabs(v)); }
            peak = std::max(peak, pk);
            if (pk < 0.02f) ok = false;
        }
        CHECK(ok && peak < 4.0f, "%.1f kHz: every preset sounds and stays finite (peak %.2f)", sr / 1000.0, peak);
    }
    {
        std::mt19937 g(1); std::uniform_real_distribution<double> u(0.0, 1.0);
        Core c; c.prepare(48000.0);
        bool finite = true, denormal = false;
        for (int it = 0; it < 2000; ++it)
        {
            CoreParams p; p.model = (int)(u(g) * 8); p.drive = std::floor(u(g) * 256); p.filter = std::floor(u(g) * 256); p.rate = 0.25 + 0.75 * u(g); p.noise = u(g); p.mix = u(g);
            const int n = 1 + (int)(u(g) * 300);
            const float amp = it % 7 == 0 ? 9.0e5f : (it % 5 == 0 ? 1e-39f : (it % 3 == 0 ? 0.0f : 1.0f));
            Buf L((size_t)n), R((size_t)n);
            for (int i = 0; i < n; ++i) { L[(size_t)i] = amp * (float)(2 * u(g) - 1); R[(size_t)i] = amp * (float)(2 * u(g) - 1); }
            c.process(L.data(), R.data(), n, p);
            for (float v : L) { if (!std::isfinite(v) || std::fabs(v) > 2.0e6f) finite = false; if (amp != 1e-39f && std::fpclassify(v) == FP_SUBNORMAL) denormal = true; }
        }
        CHECK(finite && !denormal, "2000 random settings, block sizes and levels: finite, bounded, no denormals");
        CoreParams p; p.noise = 0;
        Buf L = sine(0.1, 200, 0.5), R = L; c.process(L.data(), R.data(), (int)L.size(), p);
        Buf zl((size_t)48000 * 20, 0.0f), zr = zl; run(c, zl, zr, p);
        bool sub = false; for (float v : zl) if (std::fpclassify(v) == FP_SUBNORMAL) sub = true;
        CHECK(!sub && std::fabs(zl.back()) < 1e-6f, "20 s of silence after sound: the tail dies away without denormals");
    }

    // ---- bypass (no latency): the input exactly
    {
        Engine e; e.setSettings(CoreParams(), 0.0); e.prepare(48000.0, 256);
        BypassMixer bp; bp.prepare(48000.0, 1 << 12, 8192); bp.setLatency(e.latency());
        const Buf x = white(48000, 0.5, 9);
        Buf L = x, R = x;
        bool exact = true;
        for (size_t off = 0; off + 256 <= L.size(); off += 256)
        {
            bp.capture(L.data() + off, R.data() + off, 256);
            e.process(L.data() + off, R.data() + off, 256);
            bp.apply(L.data() + off, R.data() + off, 256, true);
            if (off > 4800) for (size_t i = off; i < off + 256; ++i) exact = exact && L[i] == x[i] && R[i] == x[i];
        }
        CHECK(exact && e.latency() == 0, "bypassed: the input, bit for bit, no latency");
    }

    // ---- CPU
    {
        Core c; c.prepare(48000.0);
        Buf L = white(48000 * 10, 0.5, 2), R = L;
        CoreParams p; p.model = 7;
        const auto t0 = std::chrono::steady_clock::now();
        run(c, L, R, p);
        printf("  cpu: %.2f %% of one core\n", 10.0 * std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    }
    if (fails) { printf("%d failure(s)\n", fails); return 1; }
    printf("all passed\n");
    return 0;
}
