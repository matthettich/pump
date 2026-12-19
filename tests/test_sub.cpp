// pump SUB (engine only): the parameter table and the factory presets (every value inside its range, names that parse back,
// the round trip through the normalised value); silence in is exactly silence out in every mode; a 100 Hz sine gives strong
// 50 Hz (and 25 Hz at -2) in DIVIDE and in TRACK, and the input's own 100 Hz stays out with DRY at OFF; HIT answers a click
// train with a decaying tone at NOTE, one hit per click; the gate closes below its threshold (and OFF leaves it open); mode,
// octave and level switches make no step clicks; DRY LOW CUT removes the low end of the dry signal and nothing above it; the sub
// is the same in both channels; DRIVE keeps the level; random settings and absurd input stay finite, bounded and free of
// denormals; the bypass is latency-matched. Also prints CPU.
#include "TestMix.hpp"
#include "../plugins/sub/SubEngine.hpp"
#include "dsp/Bypass.hpp"
#include <chrono>
#include <cstdio>
#include <random>

using namespace pump;
using namespace pump::sub;
static int fails = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++fails; printf("  FAIL: "); } else printf("  ok: "); printf(__VA_ARGS__); printf("\n"); } while (0)

static const double sr = 48000.0;
static double db(double g) { return 20.0 * std::log10(g + 1e-30); }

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
static double rms(const std::vector<float>& x, size_t from, size_t to)
{
    to = std::min(to, x.size());
    double e = 0; for (size_t i = from; i < to; ++i) e += (double)x[i] * x[i];
    return std::sqrt(e / std::max<size_t>(1, to - from));
}
// the amplitude of the component at `hz` in [from, to) (a Hann-windowed DFT bin; a sine of amplitude A reads A)
static double toneAmp(const std::vector<float>& x, size_t from, size_t to, double hz)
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
static double zcFreq(const std::vector<float>& x, size_t from, size_t to)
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
static bool bad(const std::vector<float>& x, bool& denormal)
{
    bool b = false;
    for (float v : x) { if (!std::isfinite(v)) b = true; if (std::fpclassify(v) == FP_SUBNORMAL) denormal = true; }
    return b;
}
static std::vector<float> sine(double seconds, double hz, double amp)
{
    std::vector<float> x((size_t)(sr * seconds));
    for (size_t i = 0; i < x.size(); ++i) x[i] = (float)(amp * std::sin(kTwoPi * hz * (double)i / sr));
    return x;
}
static double maxStep(const std::vector<float>& x, size_t from, size_t to)
{
    double m = 0;
    for (size_t i = std::max<size_t>(from, 1); i < std::min(to, x.size()); ++i) m = std::max(m, (double)std::fabs(x[i] - x[i - 1]));
    return m;
}
// the sub alone (DRY at OFF) for a mono input
static std::vector<float> subOf(const Settings& s0, const std::vector<float>& in, int block = 256)
{
    Settings s = s0; s.dryDb = kDryOff;
    Engine e; e.setSettings(s); e.prepare(sr, block);
    std::vector<float> L = in, R = in;
    run(e, L, R, block);
    return L;
}
static Settings base(int mode, int octave)
{
    Settings s; s.mode = mode; s.octave = octave; s.gateDb = kGateOff; s.shape = 0.8; s.drive = 0.0; s.toneHz = 400.0;
    return s;
}
static float presetValue(const Preset& p, const char* sym, float def)
{
    for (const auto& v : p.values) if (std::strcmp(v.symbol, sym) == 0) return v.value;
    return def;
}
static Settings fromPreset(const Preset& p)
{
    const auto& ps = params();
    auto g = [&](int i) { return ps[(size_t)i].clamp(presetValue(p, ps[(size_t)i].symbol, ps[(size_t)i].def)); };
    Settings s;
    s.mode = (int)g(kMode); s.octave = (int)g(kOctave); s.rangeLo = g(kRangeLo); s.rangeHi = g(kRangeHi);
    s.attackMs = g(kAttack); s.releaseMs = g(kRelease); s.gateDb = g(kGate); s.shape = g(kShape) * 0.01; s.glideMs = g(kGlide);
    s.note = kFirstNote + (int)g(kNote); s.punch = g(kPunch) * 0.01; s.punchMs = g(kPunchTime); s.decayMs = g(kDecay);
    s.drive = g(kDrive) * 0.01; s.toneHz = g(kTone); s.subDb = g(kSubLevel); s.dryDb = g(kDryLevel); s.dryLowCut = g(kDryLowCut);
    return s;
}

int main()
{
    printf("pump SUB\n");
    const pump::DenormalGuard dg;   // as the plugin runs
    const std::vector<float> mix = loadMix(pump_test_mix());
    if (mix.empty()) { printf("FAIL: test mix is empty or missing: %s\n", pump_test_mix()); return 1; }

    // ---- the parameter table and the presets
    {
        const auto& ps = params();
        CHECK((int)ps.size() == kNumParams && std::strcmp(ps[kMode].symbol, "mode") == 0 && std::strcmp(ps[kBypass].symbol, "bypass") == 0 && (ps[kBypass].flags & kPBypass),
              "%d parameters, MODE first, BYPASS last and the host bypass", (int)ps.size());
        bool inRange = true, rt = true, defOk = true;
        for (const auto& p : ps) { if (p.def < p.min || p.def > p.max) defOk = false; }
        for (const auto& pr : presets())
            for (const auto& pv : pr.values)
            {
                const ParamSpec* sp = nullptr;
                for (const auto& p : ps) if (std::strcmp(p.symbol, pv.symbol) == 0) sp = &p;
                if (!sp) { inRange = false; printf("    unknown symbol %s in %s\n", pv.symbol, pr.name); continue; }
                if (pv.value < sp->min || pv.value > sp->max) { inRange = false; printf("    %s: %s = %g out of range\n", pr.name, pv.symbol, pv.value); }
                // the round trip through the normalised value, and through the text
                const float v = sp->clamp(pv.value);
                const float back = sp->fromNorm(sp->toNorm(v));
                if (std::fabs(back - v) > 1e-3f * std::max(1.0f, std::fabs(v))) { rt = false; printf("    %s: %s %g -> %g\n", pr.name, pv.symbol, v, back); }
                if (sp->choices) { float t = 0; if (!sp->parse(sp->format(v).c_str(), t) || std::fabs(t - v) > 0.01f) { rt = false; printf("    %s: %s text round trip\n", pr.name, pv.symbol); } }
            }
        CHECK(defOk && inRange && rt, "every default and preset value is inside its range and survives the normalised / text round trip (%d presets)", (int)presets().size());
        CHECK(presets().size() >= 8 && std::strcmp(presets()[0].name, "Default") == 0, "first preset is Default");
        CHECK(std::strcmp(kNoteChoices[noteIndex(33)], "A1") == 0 && std::strcmp(kNoteChoices[noteIndex(60)], "C4") == 0 && std::strcmp(kNoteChoices[0], "A0") == 0, "NOTE shows names (A0 .. C4)");
        // every preset, on the test mix: finite and bounded
        bool fin = true; double pk = 0.0;
        for (const auto& pr : presets())
        {
            Engine e; e.setSettings(fromPreset(pr)); e.prepare(sr, 512);
            std::vector<float> L((size_t)(sr * 4)), R = L;
            for (size_t i = 0; i < L.size(); ++i) { L[i] = mix[(2 * i) % mix.size()]; R[i] = mix[(2 * i + 1) % mix.size()]; }
            run(e, L, R, 512);
            bool den = false;
            fin = fin && !bad(L, den) && !bad(R, den);
            for (float v : L) pk = std::max(pk, (double)std::fabs(v));
        }
        CHECK(fin && pk < 4.0, "every preset on the test mix: finite, peak %.2f", pk);
    }

    // ---- silence in, silence out (every mode and octave, drive at maximum)
    {
        bool silent = true;
        for (int m = 0; m < kNumModes; ++m)
            for (int o = 0; o < kNumOctaves; ++o)
            {
                Settings s = base(m, o); s.drive = 1.0; s.subDb = 12.0;
                const auto y = subOf(s, std::vector<float>((size_t)(sr * 1.0), 0.0f));
                for (float v : y) if (v != 0.0f) silent = false;
            }
        CHECK(silent, "silence in -> exactly silence out, in every mode and octave");
    }

    // ---- DIVIDE and TRACK: a 100 Hz sine gives 50 Hz (-1) and 25 Hz (-2)
    for (int mode = kDivide; mode <= kTrack; ++mode)
    {
        const char* nm = kModeNames[mode];
        const auto x = sine(3.0, 100.0, 0.5);
        const size_t a = (size_t)(sr * 1.5), b = (size_t)(sr * 2.9);
        {
            const auto y = subOf(base(mode, kOct1), x);
            const double f50 = toneAmp(y, a, b, 50.0), f100 = toneAmp(y, a, b, 100.0), f25 = toneAmp(y, a, b, 25.0);
            CHECK(f50 > 0.25 && f50 > 3.0 * f100 && f50 > 3.0 * f25, "%s -1: 50 Hz %.2f (%.1f dB re the input), 100 Hz %.3f, 25 Hz %.3f", nm, f50, db(f50 / 0.5), f100, f25);
        }
        {
            const auto y = subOf(base(mode, kOct2), x);
            const double f25 = toneAmp(y, a, b, 25.0), f50 = toneAmp(y, a, b, 50.0), f100 = toneAmp(y, a, b, 100.0);
            CHECK(f25 > 0.25 && f25 > 3.0 * f50 && f25 > 3.0 * f100, "%s -2: 25 Hz %.2f (%.1f dB re the input), 50 Hz %.3f, 100 Hz %.3f", nm, f25, db(f25 / 0.5), f50, f100);
        }
        {
            const auto y = subOf(base(mode, kOctBoth), x);
            const double f25 = toneAmp(y, a, b, 25.0), f50 = toneAmp(y, a, b, 50.0);
            CHECK(f25 > 0.15 && f50 > 0.15, "%s BOTH: 50 Hz %.2f and 25 Hz %.2f", nm, f50, f25);
        }
        {   // with DRY on, the input's own 100 Hz is still there beside the sub
            Settings s = base(mode, kOct1);
            Engine e; e.setSettings(s); e.prepare(sr, 256);
            std::vector<float> L = x, R = x; run(e, L, R);
            CHECK(toneAmp(L, a, b, 100.0) > 0.45 && toneAmp(L, a, b, 50.0) > 0.2, "%s with DRY at 0 dB: the 100 Hz stays (%.2f) and the 50 Hz joins it (%.2f)", nm, toneAmp(L, a, b, 100.0), toneAmp(L, a, b, 50.0));
        }
    }
    {   // DIVIDE with SHAPE at 0 is the raw square: odd harmonics (3 x 50 Hz) at a third of the fundamental; at 100 it is nearly a sine
        const auto x = sine(3.0, 100.0, 0.5);
        const size_t a = (size_t)(sr * 1.5), b = (size_t)(sr * 2.9);
        Settings s = base(kDivide, kOct1); s.shape = 0.0; s.toneHz = 400.0;
        const auto raw = subOf(s, x);
        s.shape = 1.0;
        const auto round = subOf(s, x);
        const double r3 = toneAmp(raw, a, b, 150.0) / toneAmp(raw, a, b, 50.0), s3 = toneAmp(round, a, b, 150.0) / toneAmp(round, a, b, 50.0);
        CHECK(r3 > 0.15 && s3 < 0.5 * r3, "DIVIDE SHAPE: 3rd harmonic / fundamental %.2f at 0 (square), %.2f at 100", r3, s3);
    }
    {   // TRACK follows a glide: a sine sliding 80 -> 120 Hz over 2 s
        std::vector<float> x((size_t)(sr * 3.0));
        double ph = 0.0;
        for (size_t i = 0; i < x.size(); ++i) { const double t = (double)i / sr; const double f = t < 0.5 ? 80.0 : (t < 2.5 ? 80.0 + 20.0 * (t - 0.5) : 120.0); ph += f / sr; x[i] = (float)(0.5 * std::sin(kTwoPi * ph)); }
        Settings s = base(kTrack, kOct1); s.glideMs = 40.0;
        const auto y = subOf(s, x);
        const double f0 = zcFreq(y, (size_t)(sr * 0.8), (size_t)(sr * 1.3)), f1 = zcFreq(y, (size_t)(sr * 2.7), (size_t)(sr * 2.95));
        CHECK(std::fabs(f0 - 40.0 - 4.0 * 0.5 * 2.0) < 4.0 && std::fabs(f1 - 60.0) < 2.5, "TRACK follows a glide (sub %.1f Hz while the input is near 90 Hz, then %.1f Hz at 120 Hz)", f0, f1);
    }
    {   // TRACK holds its pitch through a short gap and fades after it
        std::vector<float> x = sine(3.0, 100.0, 0.5);
        for (size_t i = (size_t)(sr * 1.5); i < (size_t)(sr * 1.62); ++i) x[i] = 0.0f;   // a 120 ms hole
        Settings s = base(kTrack, kOct1); s.gateDb = kGateOff; s.releaseMs = 400.0;
        const auto y = subOf(s, x);
        const double during = rms(y, (size_t)(sr * 1.55), (size_t)(sr * 1.61)), before = rms(y, (size_t)(sr * 1.3), (size_t)(sr * 1.45));
        CHECK(during > 0.3 * before, "TRACK across a 120 ms gap: the sub carries on (%.1f dB under the steady level)", db(before / during));
    }

    // ---- HIT: a click train
    {
        std::vector<float> x((size_t)(sr * 4.0), 0.0f);
        const int clicks = 6;
        for (int k = 0; k < clicks; ++k) x[(size_t)(sr * (0.3 + 0.6 * k))] = 1.0f;
        Settings s = base(kHit, kOct1); s.punch = 0.0; s.decayMs = 400.0; s.note = 33 /* A1 = 55 Hz */; s.toneHz = 400.0; s.gateDb = -70.0;
        Engine e; Settings q = s; q.dryDb = kDryOff; e.setSettings(q); e.prepare(sr, 256);
        std::vector<float> L = x, R = x; run(e, L, R);
        const size_t c = (size_t)(sr * (0.3 + 0.6 * 2));
        const double f = zcFreq(L, c + (size_t)(sr * 0.05), c + (size_t)(sr * 0.30));
        const double early = rms(L, c + (size_t)(sr * 0.04), c + (size_t)(sr * 0.14)), late = rms(L, c + (size_t)(sr * 0.30), c + (size_t)(sr * 0.40));
        CHECK(e.hits.load() == (uint32_t)clicks, "HIT: one hit per click (%u of %d)", (unsigned)e.hits.load(), clicks);
        CHECK(std::fabs(f - 55.0) < 3.0, "HIT: the tone is at NOTE (A1 = 55 Hz): %.1f Hz", f);
        CHECK(early > 0.01 && late < 0.55 * early, "HIT: it decays (%.1f dB between 40-140 ms and 300-400 ms after the click)", db(late / early));
        CHECK(rms(L, c + (size_t)(sr * 0.55), c + (size_t)(sr * 0.59)) < 0.4 * early, "HIT: quiet again before the next click");
    }
    {   // a kick-like burst (a 60 ms 80 Hz sine) and PUNCH: the pitch starts above NOTE and settles on it
        std::vector<float> x((size_t)(sr * 2.0), 0.0f);
        for (size_t i = 0; i < (size_t)(sr * 0.06); ++i) x[(size_t)(sr * 0.3) + i] = (float)(0.8 * std::sin(kTwoPi * 80.0 * (double)i / sr) * (1.0 - (double)i / (sr * 0.06)));
        Settings s = base(kHit, kOct1); s.note = 33; s.punch = 1.0; s.punchMs = 40.0; s.decayMs = 600.0; s.gateDb = -50.0;
        const auto y = subOf(s, x);
        const size_t c = (size_t)(sr * 0.3);
        const double fStart = zcFreq(y, c + (size_t)(sr * 0.005), c + (size_t)(sr * 0.04)), fEnd = zcFreq(y, c + (size_t)(sr * 0.25), c + (size_t)(sr * 0.45));
        CHECK(fStart > 1.5 * fEnd && std::fabs(fEnd - 55.0) < 3.0, "HIT PUNCH: %.0f Hz at the start falling to %.1f Hz", fStart, fEnd);
    }
    {   // a retrigger on a sounding voice is phase-continuous: no step bigger than the tone's own slope
        std::vector<float> x((size_t)(sr * 2.0), 0.0f);
        for (int k = 0; k < 8; ++k) x[(size_t)(sr * (0.3 + 0.12 * k))] = 1.0f;
        Settings s = base(kHit, kOct1); s.punch = 0.0; s.decayMs = 1500.0; s.gateDb = -70.0; s.toneHz = 400.0;
        const auto y = subOf(s, x);
        const double step = maxStep(y, (size_t)(sr * 0.25), (size_t)(sr * 1.6));
        CHECK(step < 0.02, "HIT retriggers (8 hits 120 ms apart on a sounding voice): largest sample step %.4f", step);
    }

    // ---- the gate
    {
        std::vector<float> x = sine(2.0, 100.0, 0.5);
        for (size_t i = (size_t)(sr * 1.0); i < x.size(); ++i) x[i] *= 0.01f;   // -40 dB lower from 1 s on
        Settings s = base(kDivide, kOct1); s.gateDb = -30.0;
        const auto y = subOf(s, x);
        const double open = rms(y, (size_t)(sr * 0.6), (size_t)(sr * 0.95)), closed = rms(y, (size_t)(sr * 1.5), (size_t)(sr * 1.95));
        s.gateDb = kGateOff;
        const auto z = subOf(s, x);
        const double off = rms(z, (size_t)(sr * 1.5), (size_t)(sr * 1.95));
        CHECK(open > 0.1 && closed < 1e-4 && off > 5.0 * closed, "gate: open %.3f, closed %.2g (< -80 dB) below -30 dB; with the gate OFF the quiet sub stays (%.2g)", open, closed, off);
    }

    // ---- no step clicks on switches: DIVIDE and TRACK at SHAPE 100 (sines), a sine in, one setting changed every 0.4 s
    {
        const auto x = sine(5.0, 100.0, 0.5);
        auto test = [&](const char* what, int param, std::vector<int> values) {
            Settings s = base(kTrack, kOct1); s.shape = 1.0; s.toneHz = 400.0;
            Engine e; Settings q = s; q.dryDb = kDryOff; e.setSettings(q); e.prepare(sr, 128);
            std::vector<float> L = x, R = x;
            double worst = 0.0, steady = 0.0;
            const size_t seg = (size_t)(sr * 0.4);
            size_t k = 0;
            for (size_t off = 0; off + 128 <= L.size(); off += 128)
            {
                if (off % seg < 128 && off >= seg)
                {
                    const int v = values[k++ % values.size()];
                    if (param == 0) q.mode = v; else q.octave = v;
                    e.setSettings(q);
                }
                e.process(L.data() + off, R.data() + off, 128);
            }
            for (size_t i = (size_t)(sr * 1.2); i + 1 < L.size(); ++i) worst = std::max(worst, (double)std::fabs(L[i + 1] - L[i]));
            steady = maxStep(L, (size_t)(sr * 0.3), (size_t)(sr * 0.38));
            CHECK(worst < 0.02, "%s: largest sample step %.4f over 5 s of switching (steady state %.4f)", what, worst, steady);
        };
        test("MODE DIVIDE <-> TRACK <-> HIT", 0, { kDivide, kTrack, kHit, kTrack, kDivide, kHit });
        test("OCTAVE -1 <-> -2 <-> BOTH", 1, { kOct2, kOctBoth, kOct1, kOctBoth, kOct2 });
    }

    // ---- DRY and DRY LOW CUT, the sub is mono, DRIVE keeps the level, SUB level
    {
        const auto lo = sine(2.0, 30.0, 0.5), hi = sine(2.0, 1000.0, 0.5);
        Settings s = base(kTrack, kOct1); s.subDb = -60.0;   // (the sub out of the way: only the dry high-pass is measured)
        s.dryLowCut = 120.0;
        Engine e1; e1.setSettings(s); e1.prepare(sr, 256);
        std::vector<float> a = lo, ar = lo; run(e1, a, ar);
        Engine e2; e2.setSettings(s); e2.prepare(sr, 256);
        std::vector<float> b = hi, br = hi; run(e2, b, br);
        const double lowOut = toneAmp(a, (size_t)(sr * 1.0), (size_t)(sr * 1.9), 30.0), highOut = toneAmp(b, (size_t)(sr * 1.0), (size_t)(sr * 1.9), 1000.0);
        CHECK(db(lowOut / 0.5) < -30.0 && std::fabs(db(highOut / 0.5)) < 0.3, "DRY LOW CUT 120 Hz: the dry 30 Hz is %.1f dB, the dry 1 kHz %.2f dB", db(lowOut / 0.5), db(highOut / 0.5));
        s.dryLowCut = kDryLowCutOff; s.subDb = -60.0;
        Engine e3; e3.setSettings(s); e3.prepare(sr, 256);
        std::vector<float> c = lo, cr = lo; run(e3, c, cr);
        CHECK(std::fabs(db(toneAmp(c, (size_t)(sr * 1.0), (size_t)(sr * 1.9), 30.0) / 0.5)) < 0.3, "DRY LOW CUT OFF leaves the dry as it is (30 Hz %.2f dB)", db(toneAmp(c, (size_t)(sr * 1.0), (size_t)(sr * 1.9), 30.0) / 0.5));
    }
    {   // the sub is mono: a different signal on each channel, dry at OFF, the two outputs are the same
        std::vector<float> L = sine(1.5, 100.0, 0.4), R = sine(1.5, 130.0, 0.4);
        Settings s = base(kDivide, kOct1); s.dryDb = kDryOff;
        Engine e; e.setSettings(s); e.prepare(sr, 256); run(e, L, R);
        bool same = true; for (size_t i = 0; i < L.size(); ++i) if (L[i] != R[i]) same = false;
        CHECK(same && rms(L, (size_t)(sr * 1.0), L.size()) > 0.05, "the sub is the same in both channels (rms %.3f)", rms(L, (size_t)(sr * 1.0), L.size()));
    }
    {
        const auto x = sine(3.0, 100.0, 0.3);
        Settings s = base(kTrack, kOct1); s.shape = 1.0;
        s.drive = 0.0; const auto y0 = subOf(s, x);
        s.drive = 1.0; const auto y1 = subOf(s, x);
        s.drive = 0.5; const auto y5 = subOf(s, x);
        const size_t a = (size_t)(sr * 1.5), b = (size_t)(sr * 2.9);
        const double d1 = db(rms(y1, a, b) / rms(y0, a, b)), d5 = db(rms(y5, a, b) / rms(y0, a, b));
        CHECK(std::fabs(d1) < 5.0 && std::fabs(d5) < 5.0, "DRIVE is level-compensated: %+.1f dB at 50 %%, %+.1f dB at 100 %% against 0", d5, d1);
        s.drive = 0.0; s.subDb = 6.0; const auto y6 = subOf(s, x);
        CHECK(std::fabs(db(rms(y6, a, b) / rms(y0, a, b)) - 6.0) < 0.1, "SUB level +6 dB is +%.2f dB", db(rms(y6, a, b) / rms(y0, a, b)));
    }

    // ---- fuzz: random settings every 512 samples, then absurd input
    {
        std::mt19937 rng(7);
        auto U = [&](double lo, double hi) { return lo + (hi - lo) * ((rng() >> 8) * (1.0 / 16777216.0)); };
        bool finite = true, den = false; double peak = 0.0;
        Engine e; e.prepare(sr, 512);
        const int bs = 512, blocks = (int)(sr * 30.0 / bs);
        std::vector<float> L((size_t)bs), R((size_t)bs);
        for (int it = 0; it < blocks; ++it)
        {
            Settings s;
            s.mode = (int)(rng() % 3); s.octave = (int)(rng() % 3); s.rangeLo = U(30, 300); s.rangeHi = U(30, 300);
            s.attackMs = U(0.5, 50); s.releaseMs = U(10, 500); s.gateDb = U(-80, -20); s.shape = U(0, 1); s.glideMs = U(0, 300);
            s.note = kFirstNote + (int)(rng() % kNumNoteChoices); s.punch = U(0, 1); s.punchMs = U(5, 300); s.decayMs = U(50, 2000);
            s.drive = U(0, 1); s.toneHz = U(40, 400); s.subDb = U(-24, 12); s.dryDb = U(-60, 6); s.dryLowCut = U(20, 200);
            e.setSettings(s);
            for (int i = 0; i < bs; ++i)
            {
                const size_t k = (size_t)it * bs + (size_t)i;
                L[(size_t)i] = it > blocks - 60 ? (float)U(-60, 60) * (rng() % 50 == 0) : mix[(2 * k) % mix.size()];
                R[(size_t)i] = it > blocks - 60 ? (float)U(-60, 60) * (rng() % 50 == 0) : mix[(2 * k + 1) % mix.size()];
            }
            e.process(L.data(), R.data(), bs);
            finite = finite && !bad(L, den) && !bad(R, den);
            if (it < blocks - 60) for (int i = 0; i < bs; ++i) peak = std::max(peak, (double)std::max(std::fabs(L[(size_t)i]), std::fabs(R[(size_t)i])));
        }
        CHECK(finite && !den && peak < 12.0, "random settings (and a +36 dB spiky input at the end): finite, bounded, no denormals (peak %.2f)", peak);
        std::vector<float> x((size_t)(sr * 40.0), 0.0f), y = x;
        for (size_t i = 0; i < (size_t)(sr * 0.5); ++i) x[i] = y[i] = 0.9f * (float)std::sin(kTwoPi * 60.0 * (double)i / sr);
        Settings q; q.drive = 1.0; q.mode = kTrack; Engine f; f.setSettings(q); f.prepare(sr, 512);
        bool d2 = false, nan2 = false;
        for (size_t off = 0; off < x.size(); off += 4800)
        {
            const size_t m = std::min<size_t>(4800, x.size() - off);
            f.process(x.data() + off, y.data() + off, (int)m);
            std::vector<float> c(x.begin() + (long)off, x.begin() + (long)(off + m));
            nan2 = nan2 || bad(c, d2);
        }
        CHECK(!nan2 && !d2 && rms(x, x.size() - (size_t)sr, x.size()) == 0.0, "40 s of silence after loud input: finite, no denormals, silent in the end");
    }

    // ---- the bypass is latency-matched: bypassed output is the input delayed by the reported latency, exactly
    {
        Settings s = base(kTrack, kOct2); s.dryDb = 0.0;
        Engine e; e.setSettings(s); e.prepare(sr, 256);
        BypassMixer bp; bp.prepare(sr, 1 << 12, 8192); bp.setLatency(e.latency());
        const auto x = sine(2.0, 100.0, 0.5);
        std::vector<float> L = x, R = x;
        double worst = 0.0; double maxDiffOn = 0.0;
        for (size_t off = 0; off + 256 <= L.size(); off += 256)
        {
            bp.capture(L.data() + off, R.data() + off, 256);
            e.process(L.data() + off, R.data() + off, 256);
            const bool byp = off >= (size_t)(sr * 1.0);
            bp.apply(L.data() + off, R.data() + off, 256, byp);
            if (byp && off >= (size_t)(sr * 1.1))
                for (size_t i = off; i < off + 256; ++i) worst = std::max(worst, (double)std::fabs(L[i] - (i >= (size_t)e.latency() ? x[i - (size_t)e.latency()] : 0.0f)));
            else if (!byp) for (size_t i = off; i < off + 256; ++i) maxDiffOn = std::max(maxDiffOn, (double)std::fabs(L[i] - x[i]));
        }
        CHECK(worst < 1e-6 && maxDiffOn > 0.1, "bypass: the dry signal delayed by the reported latency (%d samples), exact to %.1e; the effect itself differs from it by %.2f", e.latency(), worst, maxDiffOn);
    }

    // ---- CPU
    {
        const int n = (int)(sr * 4.0);
        for (int mode = 0; mode < 3; ++mode)
        {
            Settings s; s.mode = mode; s.drive = 0.5;
            Engine e; e.setSettings(s); e.prepare(sr, 512);
            std::vector<float> L((size_t)n), R((size_t)n);
            for (int i = 0; i < n; ++i) { L[(size_t)i] = mix[(size_t)(2 * i) % mix.size()]; R[(size_t)i] = mix[(size_t)(2 * i + 1) % mix.size()]; }
            const auto t0 = std::chrono::steady_clock::now();
            run(e, L, R, 512);
            const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            printf("  cpu: %-7s %.2f %% of one core (all three generators always run)\n", kModeNames[mode], 100.0 * secs / 4.0);
        }
    }
    if (fails) { printf("%d failure(s)\n", fails); return 1; }
    printf("all passed\n");
    return 0;
}
