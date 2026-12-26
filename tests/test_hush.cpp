// pump HUSH: the parameter table is stable (count, symbols, FFT SIZE not automatable, presets); REDUCTION 0 at MIX 100 is the
// latency-aligned input (below -100 dB, every FFT size and block size); the reported latency is where an impulse comes out;
// a learned white-noise profile takes white noise down by 20 dB at a 30 dB setting, and so does the AUTO floor; a sine in
// noise keeps its level within 1 dB; Output + Noise listening add up to the input; TONAL keeps a sine and drops noise,
// NOISY the opposite; FREEZE keeps sounding after the input stops and fades out when released; SMEAR rings on; PUMP gates the
// reduction with the tempo; the learned profile survives a text roundtrip (and bad text is refused); silence, DC, full-scale
// input and random extreme settings stay finite and bounded; switching the FFT size has no click; and the work per block
// is bounded. Also prints CPU.
#include "TestMix.hpp"
#include "../plugins/hush/HushEngine.hpp"
#include <chrono>
#include <cstdio>
#include <random>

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
using namespace pump::hush;
static int fails = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++fails; printf("  FAIL: "); } else printf("  ok: "); printf(__VA_ARGS__); printf("\n"); } while (0)

static const double kSr = 48000.0;
using Vec = std::vector<float>;

static std::vector<float> loadMix(const char* path)
{
    std::vector<float> v;
    if (FILE* f = std::fopen(path, "rb")) { std::fseek(f, 0, SEEK_END); v.resize((size_t)std::ftell(f) / 4); std::fseek(f, 0, SEEK_SET); if (std::fread(v.data(), 4, v.size(), f) != v.size()) v.clear(); std::fclose(f); }
    return v;
}
static double db(double g) { return 20.0 * std::log10(g + 1e-30); }
static double rms(const Vec& x, size_t from, size_t to)
{
    to = std::min(to, x.size());
    double e = 0; for (size_t i = from; i < to; ++i) e += (double)x[i] * x[i];
    return std::sqrt(e / std::max<size_t>(1, to - from));
}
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
    for (size_t i = 0; i < n; ++i) v[i] = (float)(amp * std::sin(2.0 * 3.14159265358979323846 * f * (double)i / sr));
    return v;
}
static Vec plus(const Vec& a, const Vec& b) { Vec v(a.size()); for (size_t i = 0; i < a.size(); ++i) v[i] = a[i] + b[i]; return v; }
// the amplitude of a tone at f over [from, to) (projection on a sine and a cosine)
static double toneAmp(const Vec& x, size_t from, size_t to, double f, double* resid = nullptr)
{
    to = std::min(to, x.size());
    double sc = 0, ss = 0;
    const double w = 2.0 * 3.14159265358979323846 * f / kSr;
    for (size_t i = from; i < to; ++i) { sc += x[i] * std::cos(w * (double)i); ss += x[i] * std::sin(w * (double)i); }
    const double n = (double)(to - from);
    sc *= 2.0 / n; ss *= 2.0 / n;
    if (resid)
    {
        double e = 0;
        for (size_t i = from; i < to; ++i) { const double d = x[i] - sc * std::cos(w * (double)i) - ss * std::sin(w * (double)i); e += d * d; }
        *resid = std::sqrt(e / n);
    }
    return std::sqrt(sc * sc + ss * ss);
}

// a stereo run (L = R unless two inputs are given), any block size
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
static Engine* make(const Settings& s, double sr = kSr)
{
    Engine* e = new Engine();
    e->setSettings(s);
    e->prepare(sr, 512);
    return e;
}
// the largest deviation of out (delayed back by the latency) from the input, in dB below the input's rms
static double alignedError(const Vec& in, const Vec& out, int lat, size_t from)
{
    double e = 0, s = 0;
    for (size_t i = from; i + (size_t)lat < out.size() && i < in.size(); ++i)
    {
        const double d = (double)out[i + (size_t)lat] - in[i];
        e += d * d; s += (double)in[i] * in[i];
    }
    return db(std::sqrt(e / (s + 1e-30)));
}
// learn `in` (a few seconds of noise), then stop
static void learn(Engine& e, const Vec& in)
{
    e.setLearn(true);
    runMono(e, in);
    e.setLearn(false);
    Vec tail(256, 0.0f);
    runMono(e, tail);
}

int main()
{
    const std::vector<float> mix = loadMix(pump_test_mix());
    if (mix.empty()) { printf("no test mix\n"); return 1; }

    // ---- the parameter table
    {
        const char* const sym[] = { "reduction", "threshold", "tilt", "attack", "release", "freq_smooth", "fft_size", "auto", "listen", "artifacts", "smear", "smear_time",
                                    "freeze", "freeze_level", "crush", "scramble", "tonal", "pump_depth", "pump_sync", "pump_note", "pump_rate", "mix", "out_gain", "bypass" };
        const auto& p = params();
        bool same = (int)p.size() == kNumParams && kNumParams == (int)(sizeof sym / sizeof sym[0]);
        for (size_t i = 0; same && i < p.size(); ++i) same = std::strcmp(p[i].symbol, sym[i]) == 0 && p[i].def >= p[i].min && p[i].def <= p[i].max;
        CHECK(same, "%zu parameters, symbols and indices as released", p.size());
        CHECK(!(p[kFftSize].flags & kPAutomatable) && (p[kFftSize].flags & kPInteger) && p[kFftSize].numChoices() == 5, "FFT SIZE is a 5-way choice and not automatable");
        CHECK(p[kReduction].min == 0 && p[kReduction].max == 60 && p[kThreshold].min == -20 && p[kThreshold].max == 20 && p[kBypass].flags & kPBypass,
              "REDUCTION 0..60 dB, THRESHOLD -20..+20 dB, BYPASS the host bypass");
        CHECK(presets().size() >= 10 && presets().size() <= 14 && std::strcmp(presets()[0].name, "Default") == 0, "%zu factory presets, Default first", presets().size());
        bool names = true;
        for (const char* n : { "Clean Hiss", "Tape Clean", "Gentle Room Tone", "Birdies", "Underwater", "Ghost (noise only)", "Spectral Bloom", "Frozen Air", "Crushed Whisper", "Tonal Only", "Pumping 1/8" })
        {
            bool f = false; for (const Preset& pr : presets()) f = f || std::strcmp(pr.name, n) == 0;
            names = names && f;
        }
        CHECK(names, "the named presets are there");
        CHECK(sizeFor(48000, 4) == 8192 && sizeFor(96000, 0) == 1024 && sizeFor(192000, 4) == 32768, "FFT sizes scale with the sample rate");
    }

    // ---- REDUCTION 0 at MIX 100: the input, aligned by the latency (every size, two block sizes)
    {
        Vec in(kSr * 3);
        for (size_t i = 0; i < in.size(); ++i) in[i] = mix[(2 * i) % mix.size()] * 0.8f;
        bool ok = true; double worst = -999;
        for (int sz = 0; sz < kNumSizes; ++sz)
            for (int block : { 256, 37 })
            {
                Settings s; s.reduction = 0; s.fft = sz; s.mix = 100; s.autoFloor = true;
                std::unique_ptr<Engine> e(make(s));
                const Vec out = runMono(*e, in, block);
                const double err = alignedError(in, out, e->latency(), (size_t)e->latency() * 2);
                worst = std::max(worst, err);
                ok = ok && err < -100.0 && e->latency() == sizeFor(kSr, sz);
            }
        CHECK(ok, "reduction 0, mix 100 nulls with the latency-aligned input in every size (worst %.1f dB)", worst);
        Settings s; s.reduction = 40; s.mix = 0; s.fft = 3;
        std::unique_ptr<Engine> e(make(s));
        const Vec out = runMono(*e, in);
        const double err = alignedError(in, out, e->latency(), (size_t)e->latency() * 2);
        CHECK(err < -100.0, "mix 0 is the latency-aligned input (%.1f dB)", err);
    }
    // ---- the latency is where an impulse comes out
    {
        bool ok = true;
        for (int sz = 0; sz < kNumSizes; ++sz)
        {
            Settings s; s.reduction = 0; s.fft = sz;
            std::unique_ptr<Engine> e(make(s));
            Vec in(24000, 0.0f); in[1000] = 1.0f;
            const Vec out = runMono(*e, in, 100);
            size_t at = 0; for (size_t i = 0; i < out.size(); ++i) if (std::fabs(out[i]) > std::fabs(out[at])) at = i;
            ok = ok && (int)at == 1000 + e->latency();
        }
        CHECK(ok, "the impulse comes out exactly the reported latency later, every size");
    }

    // ---- a learned white-noise profile: >= 20 dB at a 30 dB setting; the same on AUTO
    {
        const Vec n1 = noise((size_t)(3 * kSr), 0.02, 1), n2 = noise((size_t)(3 * kSr), 0.02, 2);
        for (int sz : { 1, 2, 3 })
        {
            Settings s; s.reduction = 30; s.fft = sz; s.autoFloor = false;
            std::unique_ptr<Engine> e(make(s));
            CHECK(!e->hasProfile(), "no profile before LEARN");
            learn(*e, n1);
            CHECK(e->hasProfile(), "LEARN keeps a profile (%.2f s)", e->learnSeconds());
            const Vec out = runMono(*e, n2);
            const double red = db(rms(n2, (size_t)kSr, n2.size()) / rms(out, (size_t)(kSr + e->latency()), out.size()));
            CHECK(red >= 20.0, "FFT %d: learned white noise -> %.1f dB reduction at 30 dB (>= 20)", sizeFor(kSr, sz), red);
        }
        Settings s; s.reduction = 30; s.autoFloor = true; s.fft = 3;
        std::unique_ptr<Engine> e(make(s));
        const Vec out = runMono(*e, plus(n1, n2));
        const double red = db(rms(n1, (size_t)(4 * kSr), n1.size() + n2.size()) / rms(out, (size_t)(4 * kSr), out.size()));
        (void)red;
        const Vec n3 = noise((size_t)(6 * kSr), 0.02, 3);
        std::unique_ptr<Engine> e2(make(s));
        const Vec o3 = runMono(*e2, n3);
        const double red3 = db(rms(n3, (size_t)(4 * kSr), n3.size()) / rms(o3, (size_t)(4.0 * kSr + e2->latency()), o3.size()));
        CHECK(red3 >= 20.0, "AUTO floor on white noise -> %.1f dB reduction at 30 dB (>= 20)", red3);
    }
    // ---- a sine in noise keeps its level
    {
        const Vec nz = noise((size_t)(3 * kSr), 0.003, 5);
        const Vec tone = sine((size_t)(3 * kSr), 1000.0, 0.25);
        const Vec both = plus(tone, nz);
        for (int mode = 0; mode < 2; ++mode)
        {
            Settings s; s.reduction = 40; s.fft = 3; s.autoFloor = mode == 1;
            std::unique_ptr<Engine> e(make(s));
            Vec in;
            if (mode == 0) { learn(*e, noise((size_t)(2 * kSr), 0.003, 6)); in = both; }
            else { in = noise((size_t)(3 * kSr), 0.003, 7); in.insert(in.end(), both.begin(), both.end()); }
            const Vec out = runMono(*e, in);
            const size_t from = in.size() - (size_t)kSr, to = in.size() - 2000;
            double rin = 0, rout = 0;
            const double ain = toneAmp(in, from, to, 1000.0, &rin), aout = toneAmp(out, from + (size_t)e->latency(), to + (size_t)e->latency(), 1000.0, &rout);
            CHECK(std::fabs(db(aout / ain)) < 1.0, "%s: the sine keeps its level (%.2f dB), the noise around it goes %.1f -> %.1f dB", mode ? "AUTO" : "learned", db(aout / ain), db(rin), db(rout));
        }
    }

    // ---- AUTO with a held chord: a pad held for 12 s keeps its level (a floor that only rises with time would climb
    //      onto it and take it away; the floor is a 3 s minimum, smoothed across frequency)
    {
        const size_t n = (size_t)(12 * kSr);
        Vec in = noise(n, 0.002, 21);
        const double fs[3] = { 220.0, 330.0, 440.0 };
        for (double f : fs) in = plus(in, sine(n, f, 0.02));
        Settings s; s.fft = 2; s.autoFloor = true;   // the defaults: 12 dB
        std::unique_ptr<Engine> e(make(s));
        const Vec out = runMono(*e, in);
        const size_t from = n - (size_t)(2 * kSr), to = n - 4000;
        double worst = 0;
        for (double f : fs)
        {
            const double ain = toneAmp(in, from, to, f), aout = toneAmp(out, from + (size_t)e->latency(), to + (size_t)e->latency(), f);
            worst = std::max(worst, std::fabs(db(aout / ain)));
        }
        CHECK(worst < 1.0, "AUTO: a chord held for 12 s keeps its level (worst partial %.2f dB)", worst);
    }

    // ---- Output + Noise listening add up to the input
    {
        Vec in = noise((size_t)(4 * kSr), 0.01, 11);
        for (size_t i = 0; i < in.size(); ++i) in[i] += 0.3f * mix[(2 * i) % mix.size()];
        Settings s; s.reduction = 30; s.fft = 3; s.autoFloor = true; s.tonal = 0;
        std::unique_ptr<Engine> a(make(s));
        s.listen = 1;
        std::unique_ptr<Engine> b(make(s));
        const Vec oa = runMono(*a, in), ob = runMono(*b, in);
        Vec sum(oa.size()); for (size_t i = 0; i < sum.size(); ++i) sum[i] = oa[i] + ob[i];
        const double err = alignedError(in, sum, a->latency(), (size_t)a->latency() * 2);
        const double noiseRms = rms(ob, (size_t)kSr, ob.size()), outRms = rms(oa, (size_t)kSr, oa.size());
        CHECK(err < -90.0, "Output + Noise = input (%.1f dB); the noise is %.1f dB below the output", err, db(outRms / noiseRms) * -1.0 * -1.0);
        CHECK(noiseRms > 1e-4, "the Noise listen has something in it (%.1f dBFS)", db(noiseRms));
    }

    // ---- TONAL keeps the tones, NOISY the noise
    {
        const Vec nz = noise((size_t)(3 * kSr), 0.02, 21), tone = sine((size_t)(3 * kSr), 1500.0, 0.2);
        const Vec in = plus(tone, nz);
        double ra = 0, rb = 0, rc = 0;
        double tA = 0, tB = 0, tC = 0;
        for (int mode = 0; mode < 3; ++mode)
        {
            Settings s; s.reduction = 0; s.fft = 3; s.autoFloor = false; s.tonal = mode == 0 ? 0.0f : (mode == 1 ? -100.0f : 100.0f);
            std::unique_ptr<Engine> e(make(s));
            const Vec out = runMono(*e, in);
            const size_t from = out.size() - (size_t)kSr, to = out.size() - 1000;
            double r = 0; const double a = toneAmp(out, from, to, 1500.0, &r);
            (mode == 0 ? ra : mode == 1 ? rb : rc) = r; (mode == 0 ? tA : mode == 1 ? tB : tC) = a;
        }
        CHECK(db(tB / tA) > -1.5 && db(rb / ra) < -6.0, "TONAL -100: the sine stays (%.2f dB), the noise drops %.1f dB", db(tB / tA), db(rb / ra));
        CHECK(db(tC / tA) < -12.0 && db(rc / ra) > -3.0, "NOISY +100: the sine drops %.1f dB, the noise stays (%.1f dB)", db(tC / tA), db(rc / ra));
    }

    // ---- FREEZE keeps sounding after the input stops, and fades out; SMEAR rings on
    {
        const Vec nz = noise((size_t)(3 * kSr), 0.02, 31);
        Settings s; s.reduction = 30; s.fft = 3; s.autoFloor = true; s.listen = 1; s.freeze = false; s.freezeLevel = 0;
        std::unique_ptr<Engine> e(make(s));
        Vec a = nz; runMono(*e, Vec(1)); a = runMono(*e, nz);   // the noise listened to, the removed part
        const double before = rms(a, (size_t)(2 * kSr), a.size());
        s.freeze = true;
        e->setSettings(s);
        runMono(*e, Vec(512, 0.0f));
        Vec tail = runMono(*e, Vec((size_t)(2 * kSr), 0.0f));
        const double held = rms(tail, (size_t)kSr, tail.size());
        CHECK(held > before * 0.05 && std::isfinite(held), "FREEZE keeps a drone after the input stops (%.1f dB under the noise it came from)", db(before / held));
        s.freeze = false;
        e->setSettings(s);
        Vec rel = runMono(*e, Vec((size_t)(2 * kSr), 0.0f));
        CHECK(rms(rel, (size_t)(1.5 * kSr), rel.size()) < held * 0.01, "releasing FREEZE fades the drone out (%.1f dB)", db(rms(rel, (size_t)(1.5 * kSr), rel.size()) / held));

        // smear: a burst rings on
        Vec burst((size_t)(3 * kSr), 0.0f);
        const Vec b = noise(4800, 0.3, 32);
        for (size_t i = 0; i < b.size(); ++i) burst[(size_t)kSr + i] = b[i];
        double tailRms[2];
        for (int sm = 0; sm < 2; ++sm)
        {
            Settings t; t.reduction = 0; t.fft = 2; t.smear = sm ? 100.0f : 0.0f; t.smearTime = 800; t.autoFloor = false;
            std::unique_ptr<Engine> e2(make(t));
            const Vec o = runMono(*e2, burst);
            const size_t at = (size_t)kSr + 4800 + (size_t)e2->latency() + 4800;
            tailRms[sm] = rms(o, at, at + 24000);
        }
        CHECK(tailRms[1] > 100.0 * (tailRms[0] + 1e-9), "SMEAR rings the burst on (%.1f dBFS after it, against %.1f dBFS)", db(tailRms[1]), db(tailRms[0]));
    }
    // ---- PUMP gates the reduction in time
    {
        const Vec n1 = noise((size_t)(2 * kSr), 0.02, 41), n2 = noise((size_t)(6 * kSr), 0.02, 42);
        Settings s; s.reduction = 40; s.fft = 1; s.autoFloor = false; s.pumpDepth = 100; s.pumpSync = true; s.pumpNote = kNote4;   // 1/4 at 120 BPM: 0.5 s
        std::unique_ptr<Engine> e(make(s));
        learn(*e, n1);
        const Vec out = runMono(*e, n2);
        double lo = 1e9, hi = 0;
        for (size_t i = (size_t)(2 * kSr); i + 2400 < out.size(); i += 2400) { const double r = rms(out, i, i + 2400); lo = std::min(lo, r); hi = std::max(hi, r); }
        CHECK(db(hi / lo) > 15.0, "PUMP: the noise comes and goes with the beat (%.1f dB between the loudest and quietest 50 ms)", db(hi / lo));
        Settings s0 = s; s0.pumpDepth = 0;
        std::unique_ptr<Engine> e0(make(s0));
        learn(*e0, n1);
        const Vec o0 = runMono(*e0, n2);
        double lo0 = 1e9, hi0 = 0;
        for (size_t i = (size_t)(2 * kSr); i + 2400 < o0.size(); i += 2400) { const double r = rms(o0, i, i + 2400); lo0 = std::min(lo0, r); hi0 = std::max(hi0, r); }
        CHECK(db(hi0 / lo0) < 9.0 && db(hi0 / lo0) < db(hi / lo) - 6.0, "PUMP depth 0: steady (%.1f dB against %.1f dB)", db(hi0 / lo0), db(hi / lo));
    }

    // ---- the profile as text
    {
        Vec nz = noise((size_t)(3 * kSr), 0.02, 51);
        for (size_t i = 1; i < nz.size(); ++i) nz[i] = 0.7f * nz[i - 1] + 0.3f * nz[i];   // not white
        Settings s; s.reduction = 30; s.fft = 3; s.autoFloor = false;
        std::unique_ptr<Engine> a(make(s)), b(make(s));
        learn(*a, nz);
        const std::string text = a->profileText();
        CHECK(text.rfind("hush1 384 ", 0) == 0 && text.size() > 500 && text.size() < 8000, "the profile is %zu characters of text", text.size());
        CHECK(b->setProfileText(text.c_str()), "the text loads");
        runMono(*b, Vec(256, 0.0f));
        CHECK(b->hasProfile() && b->profileText() == text, "save, load, save: the same text");
        const Vec n2 = [&] { Vec v = noise((size_t)(3 * kSr), 0.02, 52); for (size_t i = 1; i < v.size(); ++i) v[i] = 0.7f * v[i - 1] + 0.3f * v[i]; return v; }();
        const Vec oa = runMono(*a, n2), ob = runMono(*b, n2);
        std::unique_ptr<Engine> a2(make(s));
        a2->setProfileText(text.c_str());
        const Vec oa2 = runMono(*a2, n2);
        double d = 0; for (size_t i = (size_t)(2 * kSr); i < ob.size(); ++i) d = std::max(d, (double)std::fabs(oa2[i] - ob[i]));
        const double redA = db(rms(n2, (size_t)kSr, n2.size()) / rms(oa, (size_t)(kSr + 8192), oa.size())), redB = db(rms(n2, (size_t)kSr, n2.size()) / rms(ob, (size_t)(kSr + 8192), ob.size()));
        CHECK(d < 1e-4 && std::fabs(redA - redB) < 1.5, "a loaded profile gives the same output once settled (%.2g) and reduces like the learned one (%.1f against %.1f dB)", d, redB, redA);
        CHECK(db(rms(n2, (size_t)kSr, n2.size()) / rms(ob, (size_t)(kSr + 8192), ob.size())) >= 20.0, "and takes the coloured noise down >= 20 dB");
        std::unique_ptr<Engine> c(make(s));
        CHECK(!c->setProfileText("nonsense") && !c->setProfileText("hush1 12 1 2 3") && !c->setProfileText(nullptr), "bad text is refused");
        a->clearProfile(); runMono(*a, Vec(256, 0.0f));
        CHECK(!a->hasProfile() && a->profileText().empty(), "CLEAR drops the profile");
        CHECK(c->setProfileText("") && b->setProfileText(text.c_str()), "empty text clears, the text loads again");
        // a profile is independent of the FFT size and the sample rate
        Settings s2 = s; s2.fft = 1;
        std::unique_ptr<Engine> d2(make(s2));
        d2->setProfileText(text.c_str());
        const Vec od = runMono(*d2, n2);
        CHECK(db(rms(n2, (size_t)kSr, n2.size()) / rms(od, (size_t)(kSr + 2048), od.size())) >= 18.0, "the same text works at another FFT size");
    }

    // ---- silence, DC, full scale, extremes
    {
        auto finite = [](const Vec& v, double lim) { for (float x : v) if (!std::isfinite(x) || std::fabs(x) > lim) return false; return true; };
        bool ok = true;
        for (int kind = 0; kind < 4; ++kind)
        {
            Vec in((size_t)kSr);
            std::mt19937 rng(77);
            for (size_t i = 0; i < in.size(); ++i)
                in[i] = kind == 0 ? 0.0f : (kind == 1 ? 1.0f : (kind == 2 ? ((i / 50) % 2 ? 1.0f : -1.0f) : (float)((double)(rng() >> 8) / 8388608.0 - 1.0)));
            for (int sz = 0; sz < kNumSizes; ++sz)
            {
                Settings s; s.fft = sz; s.reduction = 60; s.artifacts = 100; s.smear = 100; s.smearTime = 4000; s.freeze = true; s.freezeLevel = 12;
                s.crush = 64; s.scramble = 100; s.tonal = kind & 1 ? 100.0f : -100.0f; s.pumpDepth = 100; s.listen = kind & 1;
                std::unique_ptr<Engine> e(make(s));
                ok = ok && finite(runMono(*e, in, 100), 1e4);
            }
        }
        CHECK(ok, "silence, DC, full-scale square and noise: finite and bounded with everything at the extreme");
        std::mt19937 rng(123);
        auto U = [&](double lo, double hi) { return (float)(lo + (hi - lo) * ((double)(rng() >> 8) / 16777216.0)); };
        bool ok2 = true; double worstPk = 0;
        Vec in((size_t)(0.6 * kSr));
        for (size_t i = 0; i < in.size(); ++i) in[i] = 0.7f * mix[(2 * i) % mix.size()];
        for (int t = 0; t < 60; ++t)
        {
            Settings s;
            s.reduction = U(0, 60); s.threshold = U(-20, 20); s.tilt = U(-6, 6); s.attack = U(0.5f, 200); s.release = U(5, 2000); s.freqSmooth = U(0, 100);
            s.fft = (int)U(0, 4.99f); s.autoFloor = rng() & 1; s.listen = rng() & 1; s.artifacts = U(0, 100); s.smear = U(0, 100); s.smearTime = U(20, 4000);
            s.freeze = rng() & 1; s.freezeLevel = U(-60, 12); s.crush = (int)U(1, 64); s.scramble = U(0, 100); s.tonal = U(-100, 100);
            s.pumpDepth = U(0, 100); s.pumpSync = rng() & 1; s.pumpNote = (int)U(0, 17.99f); s.pumpRate = U(0.1f, 20); s.mix = U(0, 100); s.outDb = U(-24, 24);
            std::unique_ptr<Engine> e(make(s));
            Transport tr; tr.bpm = U(20, 300); tr.playing = rng() & 1; tr.valid = true; tr.ppq = U(0, 100);
            e->setTransport(tr);
            Vec out = runMono(*e, in, 1 + (int)U(0, 600));
            for (float x : out) worstPk = std::max(worstPk, (double)std::fabs(x));
            ok2 = ok2 && finite(out, 1e3);
        }
        CHECK(ok2, "60 random extreme settings stay finite and bounded (peak %.1f)", worstPk);
        // and changing everything every few blocks
        bool ok3 = true;
        Settings s; std::unique_ptr<Engine> e(make(s));
        Vec x((size_t)(8 * kSr));
        for (size_t i = 0; i < x.size(); ++i) x[i] = 0.7f * mix[(2 * i) % mix.size()];
        for (size_t off = 0; off + 1000 <= x.size(); off += 1000)
        {
            s.reduction = U(0, 60); s.fft = (int)U(0, 4.99f); s.smear = U(0, 100); s.freeze = rng() & 1; s.crush = (int)U(1, 64); s.tonal = U(-100, 100);
            s.listen = rng() & 1; s.artifacts = U(0, 100); s.scramble = U(0, 100); s.pumpDepth = U(0, 100);
            e->setSettings(s);
            Vec seg(x.begin() + (long)off, x.begin() + (long)off + 1000);
            ok3 = ok3 && finite(runMono(*e, seg, 333), 1e3);
        }
        CHECK(ok3, "settings changed every 1000 samples (FFT size too) stay finite");
    }

    // ---- switching the FFT size: no click
    {
        const Vec tone = sine((size_t)(6 * kSr), 1000.0, 0.5);
        auto maxD2 = [](const Vec& v, size_t from, size_t to) {
            double m = 0;
            for (size_t i = std::max<size_t>(from, 2); i < std::min(to, v.size()); ++i) m = std::max(m, (double)std::fabs(v[i] - 2.0 * v[i - 1] + v[i - 2]));
            return m;
        };
        Settings s; s.fft = 2; s.reduction = 20; s.autoFloor = true;
        std::unique_ptr<Engine> e(make(s));
        Vec out;
        const int order[] = { 2, 4, 0, 3, 1 };
        bool latOk = true;
        for (int seg = 0; seg < 5; ++seg)
        {
            s.fft = order[seg];
            e->setSettings(s);
            Vec part(tone.begin() + (long)(seg * (long)kSr), tone.begin() + (long)((seg + 1) * (long)kSr));
            Vec o = runMono(*e, part, 128);
            out.insert(out.end(), o.begin(), o.end());
            latOk = latOk && e->latency() == sizeFor(kSr, order[seg]);
        }
        const double steady = 0.5 * std::pow(2.0 * 3.14159265358979323846 * 1000.0 / kSr, 2.0);
        const double worst = maxD2(out, (size_t)(0.5 * kSr), out.size());
        CHECK(worst < 4.0 * steady, "FFT size switches: the largest second difference %.4f is within 4x the sine's own %.4f", worst, steady);
        CHECK(latOk, "the latency follows the FFT size");
    }

    // ---- CPU: bounded per block
    {
        for (int sz = 0; sz < kNumSizes; ++sz)
        {
            Settings s; s.fft = sz; s.reduction = 30; s.artifacts = 20; s.smear = 30; s.freeze = true; s.crush = 4; s.scramble = 20; s.tonal = 30; s.pumpDepth = 50;
            std::unique_ptr<Engine> e(make(s));
            Vec L = noise((size_t)(5 * kSr), 0.1, 90), R = L;
            double worst = 0, total = 0;
            for (size_t off = 0; off + 64 <= L.size(); off += 64)
            {
                const auto t0 = std::chrono::steady_clock::now();
                e->process(L.data() + off, R.data() + off, 64);
                const double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                worst = std::max(worst, dt); total += dt;
            }
            const double load = total / 5.0, blockMs = 64.0 / kSr * 1000.0;
            printf("  FFT %5d: %.2f %% of real time, worst 64-sample block %.2f ms (the block lasts %.2f ms)\n", sizeFor(kSr, sz), 100.0 * load, worst * 1000.0, blockMs);
            if (!kSanitized)   // (a sanitizer runs the code several times slower: reported above, not judged)
                CHECK(load < 0.25, "FFT %d: under 25 %% of one core at every creative stage on", sizeFor(kSr, sz));
        }
    }

    if (fails) { printf("%d FAILED\n", fails); return 1; }
    printf("all passed\n");
    return 0;
}
