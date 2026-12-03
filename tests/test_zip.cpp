// pump ZIP (engine only): the parameter table and presets; STUCK + REFRESH NEVER loops exactly (period = LOOP samples, also
// resampled by OCTAVE), ignores the note's pitch but not its spectrum, and matches what a FREEZE voice does when its sound
// goes (the accident); NOTE mode's fundamental is the note's (x RATIO); REFRESH changes the loop at the expected sample
// (hops, tempo divisions); XFADE; EDGE lowers the seam's discontinuity; GRIT; File with no file is silent; note-off and
// voice stealing are click-free; every source and extreme settings stay finite; every preset plays; CPU over 16 voices.
// `test_zip render out.wav` writes 2 s of the Default preset holding C3 (16-bit stereo) instead of running the checks.
#include "../plugins/zip/ZipEngine.hpp"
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
static int fails = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++fails; printf("  FAIL: "); } else printf("  ok: "); printf(__VA_ARGS__); printf("\n"); } while (0)
static const double kSr = 48000.0;
using ZSettings = zip::Settings;

// a patch: every parameter at its default, the named preset's values on top, then by-symbol changes
struct Patch {
    std::vector<float> v;
    explicit Patch(const char* preset = "Default")
    {
        const auto& ps = zip::params();
        for (const auto& p : ps) v.push_back(p.def);
        for (const auto& pr : zip::presets()) if (std::strcmp(pr.name, preset) == 0) for (const auto& x : pr.values) set(x.symbol, x.value);
    }
    Patch& set(const char* sym, float val)
    {
        const auto& ps = zip::params();
        for (size_t i = 0; i < ps.size(); ++i) if (std::strcmp(ps[i].symbol, sym) == 0) { v[i] = ps[i].clamp(val); return *this; }
        printf("  (no parameter %s)\n", sym); ++fails;
        return *this;
    }
    ZSettings s() const { return zip::makeSettings([this](int i) { return v[(size_t)i]; }); }
};

static void play(zip::Engine& e, std::initializer_list<int> notes, int n, std::vector<float>& L, std::vector<float>& R, int offAt = -1)
{
    L.assign((size_t)n + 256, 0.0f); R.assign((size_t)n + 256, 0.0f);
    for (int o = 0; o < n; o += 256)
    {
        synth::Midi ev[40]; int ne = 0;
        if (o == 0) for (int nn : notes) ev[ne++] = { 0, 0x90, (uint8_t)nn, 127 };
        if (offAt >= 0 && o == (offAt / 256) * 256) for (int nn : notes) ev[ne++] = { (uint32_t)(offAt - o), 0x80, (uint8_t)nn, 0 };
        e.process(L.data() + o, R.data() + o, 256, ev, ne);
    }
    L.resize((size_t)n); R.resize((size_t)n);
}
// like play(), but the host transport moves on with every block
static void playLocked(zip::Engine& e, int note, int n, std::vector<float>& L, std::vector<float>& R, Transport t)
{
    L.assign((size_t)n + 256, 0.0f); R.assign((size_t)n + 256, 0.0f);
    for (int o = 0; o < n; o += 256)
    {
        e.setTransport(t);
        synth::Midi on { 0, 0x90, (uint8_t)note, 127 };
        e.process(L.data() + o, R.data() + o, 256, o == 0 ? &on : nullptr, o == 0 ? 1 : 0);
        t.ppq += 256.0 * t.bpm / (60.0 * kSr);
    }
    L.resize((size_t)n); R.resize((size_t)n);
}
static double corrLag(const std::vector<float>& x, size_t a, size_t n, double lag)
{
    // normalised correlation of x with itself `lag` samples later (a fractional lag reads between samples)
    double sab = 0, saa = 0, sbb = 0;
    for (size_t i = a; i < a + n; ++i)
    {
        const double p = (double)i + lag; const size_t j = (size_t)p; const double f = p - (double)j;
        const double b = x[j] * (1.0 - f) + x[j + 1] * f;
        sab += x[i] * b; saa += (double)x[i] * x[i]; sbb += b * b;
    }
    return sab / std::sqrt(saa * sbb + 1e-30);
}
// the period (samples) of a periodic signal: the best lag in [lo, hi], refined
static double period(const std::vector<float>& x, size_t a, size_t n, int lo, int hi)
{
    int best = lo; double bc = -2.0;
    for (int lag = lo; lag <= hi; ++lag) { const double c = corrLag(x, a, n, lag); if (c > bc) { bc = c; best = lag; } }
    const double c0 = corrLag(x, a, n, best - 1), c1 = corrLag(x, a, n, best), c2 = corrLag(x, a, n, best + 1);
    const double d = c0 - 2.0 * c1 + c2;
    return best + (std::fabs(d) > 1e-12 ? 0.5 * (c0 - c2) / d : 0.0);
}
static double harm(const std::vector<float>& x, size_t a, size_t n, double f)
{
    double re = 0, im = 0;
    for (size_t i = a; i < a + n; ++i) { const double w = 0.5 - 0.5 * std::cos(kTwoPi * (i - a) / n); re += x[i] * w * std::cos(kTwoPi * f * i / kSr); im += x[i] * w * std::sin(kTwoPi * f * i / kSr); }
    return 2.0 * std::sqrt(re * re + im * im) / (0.5 * n);
}
static double rms(const std::vector<float>& x, size_t a, size_t b) { double e = 0; for (size_t i = a; i < b; ++i) e += (double)x[i] * x[i]; return std::sqrt(e / (double)(b - a)); }
static double peakAbs(const std::vector<float>& x, size_t a, size_t b) { double p = 0; for (size_t i = a; i < b; ++i) p = std::max(p, (double)std::fabs(x[i])); return p; }
static double maxStep(const std::vector<float>& x, size_t a, size_t b) { double p = 0; for (size_t i = std::max<size_t>(a, 1); i < b; ++i) p = std::max(p, (double)std::fabs(x[i] - x[i - 1])); return p; }
// the energy at the loop's seams against the rest, in dB (the squared sample-to-sample step)
static double seamDb(const std::vector<float>& x, size_t a, size_t b, int loop)
{
    double seam = 0, rest = 0; size_t ns = 0, nr = 0;
    for (size_t i = a; i < b; ++i)
    {
        const double d = (double)x[i] - x[i - 1], d2 = d * d;
        if (i % (size_t)loop == 0) { seam += d2; ++ns; } else { rest += d2; ++nr; }
    }
    return 10.0 * std::log10((seam / ns) / (rest / nr + 1e-30));
}
static double seamAbsDb(const std::vector<float>& x, size_t a, size_t b, int loop)
{
    double seam = 0; size_t ns = 0;
    for (size_t i = a; i < b; ++i) if (i % (size_t)loop == 0) { const double d = (double)x[i] - x[i - 1]; seam += d * d; ++ns; }
    return 10.0 * std::log10(seam / ns + 1e-30);
}
// the first index at or after `from` where x differs from x `lag` samples earlier
static long firstChange(const std::vector<float>& x, size_t from, int lag, double thr)
{
    for (size_t i = from; i < x.size(); ++i) if (std::fabs(x[i] - x[i - (size_t)lag]) > thr) return (long)i;
    return -1;
}
static double centroid(const std::vector<float>& x, size_t a, size_t n)
{
    RealFFT fft((int)n); std::vector<float> in(n), out(n);
    for (size_t i = 0; i < n; ++i) in[i] = x[a + i] * (float)(0.5 - 0.5 * std::cos(kTwoPi * i / n));
    fft.forward(in.data(), out.data());
    double sm = 0, s = 0;
    for (size_t k = 1; k < n / 2; ++k) { const double m = std::hypot(out[2 * k], out[2 * k + 1]); sm += m * k * kSr / n; s += m; }
    return sm / (s + 1e-30);
}
static zip::Engine* make(const ZSettings& s, int source = 6)
{
    zip::Engine* e = new zip::Engine();
    e->prepare(kSr, 256); e->setSettings(s); e->setSource(zip::Builtins::get().source(source));
    return e;
}

// the spectral centroid of a patch's loop, averaged over several positions in the sound (a loop's random phases make one noisy)
static double meanPeakHz(Patch p, int note)
{
    std::vector<double> pw(33, 0.0);
    for (int k = 0; k < 8; ++k)
    {
        p.set("position", 20.0f + 8.0f * k);
        std::unique_ptr<zip::Engine> e(make(p.s()));
        std::vector<float> L, R;
        play(*e, { note }, 30000, L, R);
        for (int h = 1; h <= 32; ++h) { const double a = harm(L, 10000, 16384, h * kSr / 1024.0); pw[(size_t)h] += a * a; }   // 16 whole loops: harmonic h of 46.875 Hz
    }
    int best = 1; for (int h = 2; h <= 32; ++h) if (pw[(size_t)h] > pw[(size_t)best]) best = h;
    return best * kSr / 1024.0;
}
static double meanCentroid(Patch p, int note)
{
    double sum = 0; const int n = 8;
    for (int k = 0; k < n; ++k)
    {
        p.set("position", 20.0f + 8.0f * k);
        std::unique_ptr<zip::Engine> e(make(p.s()));
        std::vector<float> L, R;
        play(*e, { note }, 30000, L, R);
        sum += centroid(L, 10000, 16384);
    }
    return sum / n;
}

static void writeWav(const char* path, const std::vector<float>& L, const std::vector<float>& R)
{
    FILE* f = std::fopen(path, "wb"); if (!f) { printf("can't write %s\n", path); return; }
    const uint32_t n = (uint32_t)L.size(), bytes = n * 4, rate = (uint32_t)kSr;
    auto w32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto w16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); w32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f); w32(16); w16(1); w16(2); w32(rate); w32(rate * 4); w16(4); w16(16);
    std::fwrite("data", 1, 4, f); w32(bytes);
    for (uint32_t i = 0; i < n; ++i) { for (float v : { L[i], R[i] }) { const int16_t q = (int16_t)std::lround(clampv(v, -1.0f, 1.0f) * 32767.0f); std::fwrite(&q, 2, 1, f); } }
    std::fclose(f);
}

int main(int argc, char** argv)
{
    zip::Builtins::get().start(); zip::Builtins::get().waitReady();
    if (argc > 2 && std::strcmp(argv[1], "render") == 0)
    {
        std::unique_ptr<zip::Engine> e(make(Patch().s()));
        std::vector<float> L, R;
        play(*e, { 48 }, (int)(2.0 * kSr), L, R);
        writeWav(argv[2], L, R);
        printf("wrote %s: peak %.3f, rms %.4f\n", argv[2], peakAbs(L, 0, L.size()), rms(L, 0, L.size()));
        return 0;
    }

    printf("== parameters and presets\n");
    {
        const auto& ps = zip::params();
        const auto& pr = zip::presets();
        CHECK((int)ps.size() == zip::kNumParams, "%zu parameters in the table", ps.size());
        CHECK(pr.size() >= 12 && std::strcmp(pr[0].name, "Default") == 0 && pr[0].values.empty(), "%zu presets, Default first and plain", pr.size());
        const ZSettings d = Patch().s(), b = Patch("Breath zipper").s();
        CHECK(d.loopLen == 1024 && d.pitchMode == 0 && d.refreshMode == 0 && d.edge == 0.0 && d.speed == 0.08 && d.spray == 0.4 && d.shimmer == 0.5 && d.high == 9000.0 && d.width == 1.0 && Patch().v[zip::kSource] == 6,
              "Default is Breath flute, speed 8, spray 40, shimmer 50, high 9000, width 100, loop 1024, STUCK, NEVER, edge 0");
        CHECK(std::memcmp(&d, &b, sizeof d) == 0, "\"Breath zipper\" is the same patch as Default");
    }

    printf("== the accident: STUCK + NEVER\n");
    {
        Patch p; p.set("attack", 2).set("voices", 1);
        std::unique_ptr<zip::Engine> e(make(p.s()));
        std::vector<float> L, R;
        play(*e, { 48 }, (int)(1.5 * kSr), L, R);
        const size_t a = (size_t)(0.3 * kSr), n = 24000;
        const double cl = corrLag(L, a, n, 1024), cr = corrLag(R, a, n, 1024), half = corrLag(L, a, n, 512);
        double maxd = 0; for (size_t i = a; i < a + n; ++i) maxd = std::max(maxd, (double)std::fabs(L[i] - L[i + 1024]));
        CHECK(cl > 0.99999 && cr > 0.99999 && maxd < 1e-6, "the output repeats every 1024 samples exactly (L %.6f, R %.6f, worst difference %.1e); half a loop only %.2f", cl, cr, maxd, half);
        CHECK(rms(L, a, a + n) > 0.01 && peakAbs(L, 0, L.size()) < 1.0, "and it sounds (rms %.3f)", rms(L, a, a + n));
        // other lengths and notes: the same, and the note's pitch is ignored
        Patch q = p; q.set("loop", 700);
        std::unique_ptr<zip::Engine> e2(make(q.s()));
        play(*e2, { 72 }, (int)(1.0 * kSr), L, R);
        CHECK(corrLag(L, a, n, 700) > 0.99999, "LOOP 700 on C5: period 700 (%.6f)", corrLag(L, a, n, 700));
        Patch o = p; o.set("octave", 1);
        std::unique_ptr<zip::Engine> e3(make(o.s()));
        play(*e3, { 48 }, (int)(1.0 * kSr), L, R);
        CHECK(corrLag(L, a, n, 512) > 0.9999, "OCTAVE +1 resamples it: period 512 (%.5f)", corrLag(L, a, n, 512));
        Patch t = p; t.set("tune", -12.0f);
        std::unique_ptr<zip::Engine> e4(make(t.s()));
        play(*e4, { 48 }, (int)(1.0 * kSr), L, R);
        CHECK(corrLag(L, a, n, 2048) > 0.99, "TUNE -12 does the same downward: period 2048 (%.4f)", corrLag(L, a, n, 2048));
        // the spectrum: STUCK with TRACK 0 plays one sound on every key; BOTH always follows the key
        Patch s0 = p; s0.set("track", 0);
        std::vector<float> A, B, Rx;
        { std::unique_ptr<zip::Engine> x(make(s0.s())); play(*x, { 48 }, 30000, A, Rx); }
        { std::unique_ptr<zip::Engine> x(make(s0.s())); play(*x, { 72 }, 30000, B, Rx); }
        double dmax = 0; for (size_t i = 10000; i < 30000; ++i) dmax = std::max(dmax, (double)std::fabs(A[i] - B[i]));
        CHECK(dmax < 1e-6, "STUCK with TRACK 0 ignores the key altogether (worst difference %.1e)", dmax);
        Patch bo = s0; bo.set("pitch_mode", 2);
        { std::unique_ptr<zip::Engine> x(make(bo.s())); play(*x, { 48 }, 30000, A, Rx); }
        { std::unique_ptr<zip::Engine> x(make(bo.s())); play(*x, { 72 }, 30000, B, Rx); }
        const double ca = meanPeakHz(bo, 48), cb = meanPeakHz(bo, 72);
        CHECK(cb > 2.0 * ca && corrLag(A, 10000, 8000, 1024) > 0.99999 && corrLag(B, 10000, 8000, 1024) > 0.99999,
              "BOTH follows the key even with TRACK 0 (strongest harmonic of the buzz %.0f -> %.0f Hz) with the buzz still at 1024", ca, cb);
        const double sa = meanPeakHz(p, 48), sb = meanPeakHz(p, 72);
        CHECK(sb > 2.0 * sa, "STUCK with TRACK 100 (the accident) has the key's spectrum (strongest harmonic %.0f -> %.0f Hz)", sa, sb);
    }

    printf("== against FREEZE: the voice whose sound goes\n");
    {
        // FREEZE with SOURCE -> File and no file, right after its fourth hop (the first whose overlap-add is full): every
        // voice replays its last 1024 samples for ever. ZIP's Default grabs those same samples at the note: with the same
        // random numbers (seedVoice) they are FREEZE's samples (to the 16384-point phase table: -78 dB), with position still
        // (SPEED 0: FREEZE moves on during its four hops, ZIP doesn't), in several voices, notes and configurations.
        using namespace pump::freeze;
        double worst = 0, fper = 1.0; int cnt = 0;
        struct Cfg { const char* name; double spray, shimmer, blur, phase, width; int grains; };
        const Cfg cfgs[] = { { "Breath fog", 0.4, 0.5, 0.3, 0.0, 1.0, 3 }, { "coherent", 0.0, 0.0, 0.0, 1.0, 0.0, 1 }, { "blurred", 0.2, 0.3, 0.9, 0.5, 0.6, 6 } };
        for (const Cfg& cf : cfgs)
            for (int note : { 36, 48, 60, 72 })
            {
                Settings fs; fs.position = 0.35; fs.speed = 0.0; fs.spray = cf.spray; fs.shimmer = cf.shimmer; fs.blur = cf.blur; fs.phase = cf.phase; fs.width = cf.width; fs.grains = cf.grains;
                fs.high = 9000.0; fs.attack = 0.002; fs.velocity = 0.0;
                Engine fe; fe.prepare(kSr, 256); fe.setSettings(fs); fe.setSource(Builtins::get().source(6));
                std::vector<float> L(24000), R(24000);
                synth::Midi ev[3] = { { 0, 0x90, (uint8_t)note, 127 }, { 0, 0x90, (uint8_t)(note + 7), 127 }, { 0, 0x90, (uint8_t)(note + 12), 127 } };   // a chord: voices 0, 1, 2
                for (size_t o = 0; o + 256 <= L.size(); o += 256)
                {
                    if (o == 3328) fe.setSource(nullptr);   // SOURCE -> File, no file loaded
                    fe.process(L.data() + o, R.data() + o, 256, o == 0 ? ev : nullptr, o == 0 ? 3 : 0);
                }
                fper = std::min(fper, corrLag(L, 8000, 12000, 1024));
                Patch p; p.set("attack", 2).set("velocity", 0).set("speed", 0).set("position", 35).set("spray", (float)(cf.spray * 100)).set("shimmer", (float)(cf.shimmer * 100)).set("blur", (float)(cf.blur * 100))
                    .set("phase", (float)(cf.phase * 100)).set("width", (float)(cf.width * 100)).set("grains", (float)cf.grains);
                std::unique_ptr<zip::Engine> e(make(p.s()));
                for (int i = 0; i < 16; ++i) e->seedVoice(i, 0xF2EEu + 7919u * (uint32_t)i);
                std::vector<float> ZL(24000, 0.0f), ZR(24000, 0.0f);
                for (size_t o = 0; o + 256 <= ZL.size(); o += 256) e->process(ZL.data() + o, ZR.data() + o, 256, o == 0 ? ev : nullptr, o == 0 ? 3 : 0);
                double d = 0, f = 0; for (size_t i = 8000; i < 20000; ++i) { d += (double)(ZL[i] - L[i]) * (ZL[i] - L[i]) + (double)(ZR[i] - R[i]) * (ZR[i] - R[i]); f += (double)L[i] * L[i] + (double)R[i] * R[i]; }
                worst = std::max(worst, std::sqrt(d / f)); ++cnt;
            }
        CHECK(fper > 0.99999, "FREEZE's stuck voices repeat every 1024 samples too (%.6f)", fper);
        CHECK(worst < 1e-3, "ZIP's Default is that accident, sample for sample: in %d chords (3 configurations x 4 notes, 3 voices) the worst difference is %.1f dB of the signal", cnt, 20.0 * std::log10(worst));
    }

    printf("== NOTE mode\n");
    {
        Patch p; p.set("pitch_mode", 1).set("attack", 2).set("voices", 1).set("spray", 0).set("shimmer", 0).set("speed", 0);
        for (int note : { 69, 48, 81 })
        {
            std::unique_ptr<zip::Engine> e(make(p.s()));
            std::vector<float> L, R;
            play(*e, { note }, (int)(1.0 * kSr), L, R);
            const double f0 = synth::midiToHz(note), want = kSr / f0;
            const double per = period(L, 12000, 8192, (int)(want * 0.6), (int)(want * 1.4));
            const double hz = kSr / per;
            CHECK(std::fabs(hz / f0 - 1.0) < 0.01, "note %d: the loop repeats at %.2f Hz (want %.2f)", note, hz, f0);
            if (note == 69) CHECK(harm(L, 12000, 16384, 440.0) > 4.0 * harm(L, 12000, 16384, 467.0), "A4 has a real 440 Hz component (%.4f vs %.4f at 467 Hz)", harm(L, 12000, 16384, 440.0), harm(L, 12000, 16384, 467.0));
        }
        Patch r = p; r.set("ratio", 3);   // 2
        std::unique_ptr<zip::Engine> e(make(r.s()));
        std::vector<float> L, R;
        play(*e, { 69 }, (int)(1.0 * kSr), L, R);
        const double hz = kSr / period(L, 12000, 8192, 30, 90);
        CHECK(std::fabs(hz / 880.0 - 1.0) < 0.01, "RATIO 2 on A4: %.2f Hz", hz);
        r.set("ratio", 1);   // 1/2
        std::unique_ptr<zip::Engine> e2(make(r.s()));
        play(*e2, { 69 }, (int)(1.0 * kSr), L, R);
        const double hz2 = kSr / period(L, 12000, 16000, 150, 300);
        CHECK(std::fabs(hz2 / 220.0 - 1.0) < 0.01, "RATIO 1/2 on A4: %.2f Hz", hz2);
    }

    printf("== REFRESH\n");
    {
        Patch p; p.set("attack", 1).set("voices", 1).set("loop", 1000).set("velocity", 0);
        std::vector<float> L, R;
        { std::unique_ptr<zip::Engine> e(make(p.s())); play(*e, { 48 }, (int)(1.0 * kSr), L, R); CHECK(firstChange(L, 3000, 1000, 1e-6) < 0, "NEVER: the loop never changes in a second"); }
        Patch h = p; h.set("refresh", 1).set("refresh_hops", 3);
        { std::unique_ptr<zip::Engine> e(make(h.s())); play(*e, { 48 }, 30000, L, R);
          const long c = firstChange(L, 1500, 1000, 1e-5);
          CHECK(c >= 3072 && c <= 3074, "every 3 hops: the loop changes at sample %ld (3072)", c);
          const long c2 = firstChange(L, (size_t)c + 2000, 1000, 1e-5);
          CHECK(c2 >= 6144 && c2 <= 6146, "and again at %ld (6144)", c2); }
        Patch h1 = p; h1.set("refresh", 1).set("refresh_hops", 1).set("loop", 512);
        { std::unique_ptr<zip::Engine> e(make(h1.s())); play(*e, { 48 }, 30000, L, R);
          const long c = firstChange(L, 700, 512, 1e-5);
          CHECK(c >= 1024 && c <= 1026, "every hop: at %ld (1024)", c); }
        Patch sy = p; sy.set("refresh", 2).set("refresh_note", 5);   // 1/16 at 120 BPM: 6000 samples
        { std::unique_ptr<zip::Engine> e(make(sy.s())); play(*e, { 48 }, 30000, L, R);
          const long c = firstChange(L, 1500, 1000, 1e-5);
          CHECK(c >= 6000 && c <= 6002, "SYNC 1/16 free-running at 120 BPM: changes at %ld (6000)", c); }
        { std::unique_ptr<zip::Engine> e(make(sy.s())); Transport t; t.bpm = 60.0; t.playing = true; t.valid = true; t.ppq = 0.1;   // 1/16 at 60 BPM: 12000; the next edge is at 0.25
          playLocked(*e, 48, 30000, L, R, t);
          const long c = firstChange(L, 1500, 1000, 1e-5);
          CHECK(c >= 7200 && c <= 7202, "SYNC locked to the song position (60 BPM, from 0.1 q): the first edge at %ld (7200)", c); }
        Patch xf = h; xf.set("xfade", 100);
        { std::unique_ptr<zip::Engine> e(make(xf.s())); play(*e, { 48 }, 30000, L, R);
          const long c = firstChange(L, 1500, 1000, 1e-5);
          double stepHard = 0, stepSoft = 0; std::vector<float> L2;
          { std::unique_ptr<zip::Engine> e2(make(h.s())); play(*e2, { 48 }, 30000, L2, R); stepHard = maxStep(L2, 3060, 3090); }
          stepSoft = maxStep(L, 3060, 3090);
          CHECK(c >= 3072 && c <= 3076 && stepSoft < 0.8 * stepHard, "XFADE 100: the new loop comes in over the interval, not with a tick (step %.4f vs %.4f hard)", stepSoft, stepHard); }
        // moving a frame control in NEVER grabs again, within a hop or so
        { std::unique_ptr<zip::Engine> e(make(p.s()));
          std::vector<float> A(1), B(1); L.assign(30000, 0.0f); R.assign(30000, 0.0f);
          synth::Midi on { 0, 0x90, 48, 127 };
          for (int o = 0; o < 30000 - 256; o += 256)
          {
              if (o == 12288) { Patch q = p; q.set("position", 80); e->setSettings(q.s()); }
              e->process(L.data() + o, R.data() + o, 256, o == 0 ? &on : nullptr, o == 0 ? 1 : 0);
          }
          const long c = firstChange(L, 3000, 1000, 1e-5);
          CHECK(c >= 12288 && c < 12288 + 2200, "NEVER, POSITION moved at 12288: the loop changes at %ld", c); }
    }

    printf("== EDGE and GRIT\n");
    {
        Patch p; p.set("attack", 1).set("voices", 1).set("velocity", 0);
        std::vector<float> L, R, L2;
        { std::unique_ptr<zip::Engine> e(make(p.s())); play(*e, { 48 }, 40000, L, R); }
        Patch ed = p; ed.set("edge", 100);
        { std::unique_ptr<zip::Engine> e(make(ed.s())); play(*e, { 48 }, 40000, L2, R); }
        const double h = seamDb(L, 8192, 40000, 1024), s = seamDb(L2, 8192, 40000, 1024), hAbs = seamAbsDb(L, 8192, 40000, 1024);
        CHECK(h > 6.0 && s < h - 6.0 && s < 3.0, "the seam's step against the rest: %.1f dB with EDGE 0, %.1f dB with EDGE 100", h, s);
        CHECK(corrLag(L2, 8192, 20000, 1024) > 0.99999, "and EDGE keeps the period at 1024");
        Patch g = p; g.set("grit", 100);
        std::vector<float> L3;
        { std::unique_ptr<zip::Engine> e(make(g.s())); play(*e, { 48 }, 40000, L3, R); }
        const double sg = seamAbsDb(L3, 8192, 40000, 1024);
        CHECK(sg > hAbs + 4.0 && corrLag(L3, 8192, 20000, 1024) > 0.9999 && peakAbs(L3, 0, L3.size()) < 2.0, "GRIT 100 adds to the seam click: %.1f dB of step power (from %.1f); still periodic and bounded", sg, hAbs);
    }

    printf("== silence, File without a file, release\n");
    {
        Patch p;
        std::unique_ptr<zip::Engine> e(make(p.s()));
        std::vector<float> L, R;
        play(*e, {}, 24000, L, R);
        CHECK(peakAbs(L, 0, L.size()) == 0.0 && peakAbs(R, 0, R.size()) == 0.0, "no note, no sound");
        std::unique_ptr<zip::Engine> f(make(p.s(), 0));   // SOURCE: File, nothing loaded
        play(*f, { 48, 55 }, 48000, L, R);
        CHECK(peakAbs(L, 0, L.size()) == 0.0 && peakAbs(R, 0, R.size()) == 0.0, "File with no file is silent (peak %.1e)", peakAbs(L, 0, L.size()));
        // a sound that goes while it plays fades out clean; one that comes back is heard again
        Patch q; q.set("attack", 2).set("voices", 1);
        std::unique_ptr<zip::Engine> g(make(q.s()));
        L.assign(96000, 0.0f); R.assign(96000, 0.0f);
        synth::Midi on { 0, 0x90, 48, 127 };
        for (int o = 0; o + 256 <= 96000; o += 256)
        {
            if (o == 24576) g->setSource(nullptr);
            if (o == 61440) g->setSource(zip::Builtins::get().source(6));
            g->process(L.data() + o, R.data() + o, 256, o == 0 ? &on : nullptr, o == 0 ? 1 : 0);
        }
        CHECK(peakAbs(L, 25600, 61440) == 0.0 && rms(L, 20000, 24000) > 0.01 && rms(L, 80000, 96000) > 0.01, "the sound going and coming back: silent in between, heard before and after");
        CHECK(maxStep(L, 24500, 26000) < 3.0 * maxStep(L, 12000, 20000), "and it fades out without a tick (step %.4f, normally %.4f)", maxStep(L, 24500, 26000), maxStep(L, 12000, 20000));
        Patch r = p; r.set("release", 50).set("attack", 2);
        std::unique_ptr<zip::Engine> h(make(r.s()));
        play(*h, { 48, 52 }, 48000, L, R, 12000);
        std::vector<float> l(256), rr(256);
        for (int i = 0; i < 4; ++i) h->process(l.data(), rr.data(), 256, nullptr, 0);
        CHECK(peakAbs(L, 24000, L.size()) < 1e-4 && peakAbs(R, 24000, R.size()) < 1e-4 && h->activeVoices() == 0, "note-off: released to silence (%.1e), voices free", peakAbs(L, 24000, L.size()));
    }

    printf("== no clicks at note on, note off and voice stealing\n");
    {
        // a smooth loop (a low-passed source, EDGE up): the only steps that matter are the ones a note's start, end or steal would add
        Patch p; p.set("high", 1500).set("edge", 100).set("attack", 1).set("release", 8).set("voices", 1).set("shimmer", 0).set("spray", 0).set("velocity", 0).set("sustain", 100);
        std::unique_ptr<zip::Engine> e(make(p.s()));
        std::vector<float> L(60000, 0.0f), R(60000, 0.0f);
        for (int o = 0; o + 256 <= 60000; o += 256)
        {
            synth::Midi ev[2]; int ne = 0;
            if (o == 0) ev[ne++] = { 0, 0x90, 48, 127 };
            if (o == 20480) ev[ne++] = { 0, 0x90, 55, 127 };   // steals the only voice
            if (o == 40960) ev[ne++] = { 100, 0x80, 55, 0 };
            e->process(L.data() + o, R.data() + o, 256, ev, ne);
        }
        // (a step may be a bit more than a steady one: the ramp of the gain adds to the loop's own slope. A zipper seam is ten times that)
        const double steady = maxStep(L, 8192, 20000), steady2 = maxStep(L, 30000, 40000);
        CHECK(maxStep(L, 0, 600) < 1.3 * steady, "note on: largest step %.5f against %.5f steady", maxStep(L, 0, 600), steady);
        CHECK(maxStep(L, 20400, 21400) < 2.0 * steady2, "stolen voice: largest step %.5f against %.5f", maxStep(L, 20400, 21400), steady2);
        CHECK(maxStep(L, 41000, 43000) < 1.3 * steady2, "note off: largest step %.5f against %.5f", maxStep(L, 41000, 43000), steady2);
        // a poly retrigger of the same note
        Patch q = p; q.set("voices", 4);
        std::unique_ptr<zip::Engine> f(make(q.s()));
        std::vector<float> A(40000, 0.0f), B(40000, 0.0f);
        for (int o = 0; o + 256 <= 40000; o += 256)
        {
            synth::Midi ev; int ne = 0;
            if (o == 0) { ev = { 0, 0x90, 48, 127 }; ne = 1; }
            if (o == 20480) { ev = { 7, 0x90, 48, 127 }; ne = 1; }
            f->process(A.data() + o, B.data() + o, 256, &ev, ne);
        }
        CHECK(maxStep(A, 20400, 21400) < 2.0 * maxStep(A, 8192, 20000), "the same note again: largest step %.5f", maxStep(A, 20400, 21400));
    }

    printf("== every source, every preset, extremes\n");
    {
        bool fin = true; double worst = 0;
        for (int src = 0; src < zip::kNumSources; ++src)
            for (int mode = 0; mode < 3; ++mode)
            {
                Patch p; p.set("pitch_mode", (float)mode).set("refresh", (float)(src % 3));
                std::unique_ptr<zip::Engine> e(make(p.s(), src));
                std::vector<float> L, R;
                play(*e, { 36, 60, 84 }, 24000, L, R);
                for (size_t i = 0; i < L.size(); ++i) { fin = fin && std::isfinite(L[i]) && std::isfinite(R[i]); worst = std::max(worst, (double)std::fabs(L[i])); }
                if (src == 0) fin = fin && peakAbs(L, 0, L.size()) == 0.0;
            }
        CHECK(fin && worst < 4.0, "8 sources x 3 pitch modes finite (loudest %.2f)", worst);
        bool pre = true;
        for (const auto& pr : zip::presets())
        {
            Patch p(pr.name);
            std::unique_ptr<zip::Engine> e(make(p.s(), (int)p.v[zip::kSource]));
            std::vector<float> L, R;
            play(*e, { 40, 52, 59 }, 48000, L, R, 36000);
            bool ok = true; double pk = 0;
            for (size_t i = 0; i < L.size(); ++i) { ok = ok && std::isfinite(L[i]) && std::isfinite(R[i]); pk = std::max(pk, (double)std::fabs(L[i])); }
            const bool loud = pk > 0.003 && pk < 4.0;
            if (!ok || !loud) printf("    %-22s peak %.3f %s\n", pr.name, pk, ok ? "" : "NOT FINITE");
            pre = pre && ok && loud;
        }
        CHECK(pre, "every factory preset plays: finite, audible, bounded");
        std::mt19937 rng(7);
        std::uniform_real_distribution<double> u(0.0, 1.0);
        bool rf = true; double rw = 0;
        for (int t = 0; t < 40; ++t)
        {
            const auto& ps = zip::params();
            Patch p;
            for (size_t i = 0; i < ps.size(); ++i) { const double r = u(rng); p.v[i] = ps[i].fromNorm(r < 0.2 ? 0.0f : r > 0.8 ? 1.0f : (float)u(rng)); }
            std::unique_ptr<zip::Engine> e(make(p.s(), 1 + t % 7));
            Transport tp; tp.playing = t % 2 == 0; tp.valid = true; tp.bpm = 20 + 400 * u(rng); tp.ppq = 100.0 * u(rng); e->setTransport(tp);
            std::vector<float> L(256), R(256);
            for (int b = 0; b < 160; ++b)
            {
                synth::Midi ev[4] = { { 0, 0x90, (uint8_t)(12 + (b * 17) % 100), 110 }, { 60, 0x80, (uint8_t)(12 + ((b + 4) * 17) % 100), 0 }, { 90, 0xE0, 0, 100 }, { 120, 0xB0, 123, 0 } };
                if (b % 40 == 39) { Patch q = p; for (size_t i = 0; i < ps.size(); ++i) q.v[i] = ps[i].fromNorm((float)u(rng)); e->setSettings(q.s()); }
                e->process(L.data(), R.data(), 256, ev, (b % 5) == 0 ? 4 : (b % 3 ? 2 : 0));
                for (int i = 0; i < 256; ++i) { rf = rf && std::isfinite(L[i]) && std::isfinite(R[i]); rw = std::max(rw, (double)std::fabs(L[i])); }
            }
        }
        CHECK(rf && rw < 50.0, "40 random patches with notes, bends, panics and settings changes stay finite (loudest %.2f)", rw);
    }

    printf("== CPU\n");
    {
        auto bench = [&](const char* what, Patch p, double limit) {
            p.set("voices", 16).set("attack", 5);
            std::unique_ptr<zip::Engine> e(make(p.s()));
            std::vector<float> L(256), R(256);
            for (int n = 0; n < 16; ++n) { synth::Midi on { 0, 0x90, (uint8_t)(36 + n * 3), 100 }; e->process(L.data(), R.data(), 256, &on, 1); }
            const int blocks = (int)(3.0 * kSr / 256);
            double worstBlock = 0;
            const auto t0 = std::chrono::steady_clock::now();
            for (int b = 0; b < blocks; ++b)
            {
                const auto b0 = std::chrono::steady_clock::now();
                e->process(L.data(), R.data(), 256, nullptr, 0);
                worstBlock = std::max(worstBlock, std::chrono::duration<double>(std::chrono::steady_clock::now() - b0).count());
            }
            const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            if (kSanitized)   // a sanitizer runs the code several times slower: report, don't judge
                printf("  cpu (sanitized, not checked): %s, 16 voices: %.1f%% of one core (worst block %.2f ms)\n", what, 100.0 * secs / 3.0, worstBlock * 1000.0);
            else
                CHECK(secs / 3.0 < limit, "%s, 16 voices: %.1f%% of one core (worst block %.2f ms of 5.33)", what, 100.0 * secs / 3.0, worstBlock * 1000.0);
        };
        bench("Default (stuck)", Patch(), 0.15);
        bench("refresh every hop, loop 4096", Patch().set("refresh", 1).set("refresh_hops", 1).set("loop", 4096), 1.5);
        bench("refresh every 2 hops, filter, grit, xfade", Patch().set("refresh", 1).set("refresh_hops", 2).set("cutoff", 2000).set("reso", 50).set("grit", 50).set("xfade", 60), 0.8);
        // the cost of a chord of 16 at once (the priming of four frames each) in one block
        {
            std::unique_ptr<zip::Engine> e(make(Patch().set("voices", 16).s()));
            std::vector<float> L(256), R(256);
            synth::Midi ch[16]; for (int n = 0; n < 16; ++n) ch[n] = { 0, 0x90, (uint8_t)(36 + n * 3), 100 };
            const auto t0 = std::chrono::steady_clock::now();
            e->process(L.data(), R.data(), 256, ch, 16);
            printf("    a 16-note chord in one block takes %.1f ms\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() * 1000.0);
        }
    }
    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails ? 1 : 0;
}
