// pump MIST (engine only): the parameter table and the factory presets; silence in, silence out; MIX 0 passes the input
// exactly; bounded, finite output at the extreme settings (also with INF and FREEZE on a sustained input) and no
// denormals; no NaN under parameter sweeps and bad input; mono and stereo input; DECAY sets the tail's length; the
// level stays about the same at any DECAY and DENSITY; SPREAD decorrelates the channels; SCALE lengthens the build-up;
// DISPERSE smears an impulse; MOTION moves the sound; FREEZE holds the tail; LOW CUT removes DC; SYNC takes its rate
// from the host tempo; block-size independence; 44.1 - 192 kHz; no latency; CPU (reported only under a sanitizer).
#include "../plugins/mist/MistEngine.hpp"
#include <chrono>
#include <cstdio>
#include <functional>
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
using namespace pump::mist;
static int fails = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++fails; printf("  FAIL: "); } else printf("  ok: "); printf(__VA_ARGS__); printf("\n"); } while (0)

struct Stereo { std::vector<float> l, r; };

static Stereo run(const Settings& s, Stereo in, double sr = 48000.0, int block = 256, Transport t = Transport())
{
    Engine e;
    e.setSettings(s);
    e.prepare(sr, block);
    e.setTransport(t);
    const size_t n = in.l.size();
    for (size_t o = 0; o < n; o += (size_t)block)
    {
        const int k = (int)std::min<size_t>((size_t)block, n - o);
        e.process(in.l.data() + o, in.r.data() + o, k);
    }
    return in;
}
static Stereo noise(double seconds, double amp, uint32_t seed, double sr = 48000.0, bool mono = true)
{
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> u(-1.0f, 1.0f);
    Stereo s;
    const size_t n = (size_t)(seconds * sr);
    s.l.resize(n); s.r.resize(n);
    for (size_t i = 0; i < n; ++i) { s.l[i] = (float)amp * u(rng); s.r[i] = mono ? s.l[i] : (float)amp * u(rng); }
    return s;
}
static Stereo burst(double total, double burstSec, double amp, uint32_t seed, double sr = 48000.0)
{
    Stereo s = noise(total, amp, seed, sr);
    for (size_t i = (size_t)(burstSec * sr); i < s.l.size(); ++i) s.l[i] = s.r[i] = 0.0f;
    return s;
}
static Stereo impulse(double total, double sr = 48000.0)
{
    Stereo s;
    s.l.assign((size_t)(total * sr), 0.0f); s.r = s.l;
    s.l[0] = s.r[0] = 1.0f;
    return s;
}
static double rmsOf(const std::vector<float>& x, double t0, double t1, double sr = 48000.0)
{
    double s = 0.0; size_t n = 0;
    for (size_t i = (size_t)(t0 * sr); i < (size_t)(t1 * sr) && i < x.size(); ++i) { s += (double)x[i] * x[i]; ++n; }
    return n ? std::sqrt(s / (double)n) : 0.0;
}
static double db(double v) { return 20.0 * std::log10(std::max(v, 1e-12)); }
static double peakOf(const Stereo& s)
{
    double p = 0.0;
    for (size_t i = 0; i < s.l.size(); ++i) p = std::max(p, std::max(std::fabs((double)s.l[i]), std::fabs((double)s.r[i])));
    return p;
}
static bool allFinite(const Stereo& s)
{
    for (size_t i = 0; i < s.l.size(); ++i)
        for (float v : { s.l[i], s.r[i] })
            if (!std::isfinite(v) || std::fpclassify(v) == FP_SUBNORMAL) return false;
    return true;
}
static double corr(const Stereo& s, double t0, double t1, double sr = 48000.0)
{
    double sab = 0, saa = 0, sbb = 0;
    for (size_t i = (size_t)(t0 * sr); i < (size_t)(t1 * sr) && i < s.l.size(); ++i)
    { sab += (double)s.l[i] * s.r[i]; saa += (double)s.l[i] * s.l[i]; sbb += (double)s.r[i] * s.r[i]; }
    return sab / (std::sqrt(saa * sbb) + 1e-30);
}
static Settings wetOnly()
{
    Settings s;
    s.mix = 100.0; s.lowCut = kLowCutOff; s.disperse = 0.0; s.motion = 0.0;
    return s;
}
// the time to -60 dB from an impulse response: Schroeder backward integration, a fit of -5 .. -25 dB (T20 x 3)
static double t60Of(const Stereo& ir, double sr = 48000.0)
{
    const size_t n = ir.l.size();
    std::vector<double> e(n);
    double acc = 0.0;
    for (size_t i = n; i-- > 0;) { acc += (double)ir.l[i] * ir.l[i] + (double)ir.r[i] * ir.r[i]; e[i] = acc; }
    // from 60 ms on: the first echoes of the chorus voices are not part of the tail
    const size_t from = (size_t)(0.06 * sr);
    const double tot = e[from];
    double t5 = -1.0, t25 = -1.0;
    for (size_t i = from; i < n; ++i)
    {
        const double d = 10.0 * std::log10(std::max(e[i] / tot, 1e-30));
        if (t5 < 0.0 && d <= -5.0) t5 = (double)i / sr;
        if (t25 < 0.0 && d <= -25.0) { t25 = (double)i / sr; break; }
    }
    if (t5 < 0.0 || t25 < 0.0) return -1.0;
    return 3.0 * (t25 - t5);
}

int main()
{
    printf("pump MIST\n");

    printf("parameter table and presets\n");
    {
        const auto& p = params();
        CHECK((int)p.size() == kNumParams, "%d parameters", kNumParams);
        CHECK(p[kDecay].min == 0.05f && p[kDecay].max == 60.0f && p[kDecay].scale == PScale::Log, "DECAY 50 ms - 60 s (INF), log");
        CHECK(decayIsInf(p[kDecay].max) && !decayIsInf(50.0), "the top of DECAY is INF");
        CHECK(p[kDensity].def == 60.0f && p[kSpread].def == 75.0f && p[kScale].def == 45.0f && p[kMotion].def == 35.0f, "defaults");
        CHECK(p[kResonance].min == -95.0f && p[kResonance].max == 95.0f && p[kResonance].def == 0.0f, "RESONANCE -95 .. 95 %%, default 0");
        CHECK(p[kLowCut].min == kLowCutOff && !lowCutActive(kLowCutOff) && lowCutActive(80.0), "LOW CUT: 20 Hz only removes DC");
        CHECK(p[kBypass].flags & kPBypass, "BYPASS is the host bypass");
        CHECK(p[kFreeze].flags & kPBoolean && p[kSync].flags & kPBoolean, "FREEZE and SYNC are switches");
        bool uniq = true;
        for (size_t i = 0; i < p.size(); ++i) for (size_t j = i + 1; j < p.size(); ++j) if (!std::strcmp(p[i].symbol, p[j].symbol)) uniq = false;
        CHECK(uniq, "symbols are unique");
        const auto& pr = presets();
        CHECK(pr.size() >= 16 && pr.size() <= 24 && !std::strcmp(pr[0].name, "Default"), "%zu presets, the first is Default", pr.size());
        bool names = true, syms = true;
        for (const auto& q : pr)
        {
            for (const auto& v : q.values)
            {
                bool found = false;
                for (const auto& s : p) if (!std::strcmp(s.symbol, v.symbol)) { found = true; if (v.value < s.min || v.value > s.max) syms = false; }
                if (!found) syms = false;
            }
            if (!q.name || !q.name[0]) names = false;
        }
        CHECK(names && syms, "every preset names real parameters with values in range");
    }

    printf("silence and MIX 0\n");
    {
        Stereo z; z.l.assign((size_t)(3.0 * 48000), 0.0f); z.r = z.l;
        Settings s;
        const auto o = run(s, z);
        CHECK(peakOf(o) == 0.0 && allFinite(o), "silence in, silence out (default; peak %g)", peakOf(o));
        s.decay = 60.0; s.density = 100; s.spread = 100; s.scale = 100; s.motion = 100; s.disperse = 100; s.resonance = 95; s.mix = 100;
        const auto o2 = run(s, z);
        CHECK(peakOf(o2) == 0.0 && allFinite(o2), "and at the extremes (peak %g)", peakOf(o2));

        const Stereo in = noise(2.0, 0.5, 3, 48000.0, false);
        Settings m; m.mix = 0.0;
        const auto d = run(m, in);
        double diff = 0; for (size_t i = 0; i < in.l.size(); ++i) diff = std::max(diff, std::max(std::fabs((double)d.l[i] - in.l[i]), std::fabs((double)d.r[i] - in.r[i])));
        CHECK(diff == 0.0, "MIX 0 is the input exactly (max difference %g)", diff);
        Settings m2 = m; m2.decay = 30.0; m2.resonance = 80.0; m2.disperse = 90.0; m2.freeze = true; m2.tone = 70.0; m2.lowCut = 400.0;
        const auto d2 = run(m2, in);
        double diff2 = 0; for (size_t i = 0; i < in.l.size(); ++i) diff2 = std::max(diff2, std::max(std::fabs((double)d2.l[i] - in.l[i]), std::fabs((double)d2.r[i] - in.r[i])));
        CHECK(diff2 == 0.0, "also with every other setting turned up (max difference %g)", diff2);
        // the dry stays at full level up to 50 %: the wet is added
        Settings h; h.mix = 50.0;
        const auto dh = run(h, burst(1.0, 0.5, 0.5, 4));
        CHECK(std::fabs(rmsOf(dh.l, 0.0, 0.5) / std::max(1e-9, rmsOf(burst(1.0, 0.5, 0.5, 4).l, 0.0, 0.5))) > 1.0, "MIX 50 %%: the dry plus the wet");
        // output gain is applied to the dry too
        Settings g = m; g.outDb = -6.0;
        const auto dg = run(g, in);
        CHECK(std::fabs(rmsOf(dg.l, 0.5, 1.5) / rmsOf(in.l, 0.5, 1.5) - 0.501) < 0.01, "OUTPUT -6 dB");
    }

    printf("no latency\n");
    {
        Engine e; e.prepare(48000.0, 256);
        CHECK(e.latency() == 0, "latency 0");
        Settings s; s.mix = 0.0;
        const auto o = run(s, impulse(0.1));
        CHECK(o.l[0] == 1.0f && o.r[0] == 1.0f, "an impulse at MIX 0 comes out at the same sample");
    }

    printf("bounded and finite at the extremes\n");
    {
        const Stereo in = noise(12.0, 1.0, 7, 48000.0, false);
        Settings s;
        s.decay = 60.0; s.density = 100; s.spread = 100; s.scale = 100; s.motion = 100; s.disperse = 100; s.resonance = 95; s.tone = 100;
        s.lowCut = 20.0; s.mix = 100; s.outDb = 0.0;
        auto o = run(s, in);
        CHECK(allFinite(o) && peakOf(o) < 8.0, "everything at the maximum, full-scale noise: peak %.2f", peakOf(o));
        s.resonance = -95; s.tone = -100;
        o = run(s, in);
        CHECK(allFinite(o) && peakOf(o) < 8.0, "RESONANCE -95, TONE -100: peak %.2f", peakOf(o));
        s.freeze = true; s.resonance = 0;
        o = run(s, in);
        CHECK(allFinite(o) && peakOf(o) < 8.0, "FREEZE on full-scale noise: peak %.2f", peakOf(o));
        // INF and a sustained sound: the level settles instead of building without end
        Settings inf; inf.decay = 60.0; inf.mix = 100; inf.lowCut = kLowCutOff;
        const Stereo longIn = noise(40.0, 0.5, 9, 48000.0, false);
        o = run(inf, longIn);
        const double a = rmsOf(o.l, 10.0, 15.0), b = rmsOf(o.l, 35.0, 40.0);
        CHECK(allFinite(o) && b < 2.0 * a + 0.1 && b < 2.0, "INF with 40 s of noise: %.1f dB at 10 s, %.1f dB at 40 s", db(a), db(b));
        // a mono source: the same
        Stereo mono = noise(8.0, 1.0, 11, 48000.0, true);
        Settings m = s; m.freeze = false; m.spread = 0.0;
        o = run(m, mono);
        CHECK(allFinite(o) && peakOf(o) < 8.0, "mono noise at the maximum, SPREAD 0: peak %.2f", peakOf(o));
        // the tail dies away into silence with no denormals
        Settings t = wetOnly(); t.decay = 0.3;
        o = run(t, burst(8.0, 0.2, 0.5, 13));
        CHECK(allFinite(o) && rmsOf(o.l, 6.0, 8.0) < 1e-6, "a short tail ends in clean silence (%.0f dB)", db(rmsOf(o.l, 6.0, 8.0)));
    }

    printf("parameter sweeps\n");
    {
        std::mt19937 rng(21);
        std::uniform_real_distribution<double> u(0.0, 1.0);
        Engine e;
        Settings s;
        e.setSettings(s); e.prepare(48000.0, 256);
        Stereo in = noise(60.0, 0.7, 23, 48000.0, false);
        // hot and tiny passages
        for (size_t i = 0; i < in.l.size(); ++i) { const size_t sec = i / 48000; if (sec % 7 == 3) { in.l[i] *= 4.0f; in.r[i] *= 4.0f; } if (sec % 11 == 5) { in.l[i] *= 1e-30f; in.r[i] = 0.0f; } }
        bool fin = true; double pk = 0.0;
        for (size_t o = 0; o < in.l.size(); o += 128)
        {
            if ((o / 128) % 4 == 0)
            {
                const auto& p = params();
                s.decay = p[kDecay].fromNorm((float)u(rng)); s.density = u(rng) * 100; s.spread = u(rng) * 100; s.scale = u(rng) * 100;
                s.motion = u(rng) * 100; s.sync = u(rng) < 0.3; s.division = (int)(u(rng) * 17.99); s.disperse = u(rng) * 100;
                s.resonance = (u(rng) * 2 - 1) * 95; s.tone = (u(rng) * 2 - 1) * 100; s.lowCut = p[kLowCut].fromNorm((float)u(rng));
                s.mix = u(rng) * 100; s.outDb = (u(rng) * 2 - 1) * 24; s.freeze = u(rng) < 0.2;
                e.setSettings(s);
            }
            const int k = (int)std::min<size_t>(128, in.l.size() - o);
            e.process(in.l.data() + o, in.r.data() + o, k);
            for (int i = 0; i < k; ++i)
                for (float v : { in.l[o + i], in.r[o + i] }) { if (!std::isfinite(v) || std::fpclassify(v) == FP_SUBNORMAL) fin = false; pk = std::max(pk, (double)std::fabs(v)); }
        }
        CHECK(fin, "60 s of random settings changed every 512 samples: finite, no denormals (peak %.1f)", pk);
        CHECK(pk < 4.0 * 16.0 * 2.0, "and bounded");
        // NaN and infinity in the input: the engine resets and goes on
        Engine e2; { Settings w = wetOnly(); w.decay = 1.0; e2.setSettings(w); } e2.prepare(48000.0, 256);
        Stereo bad = noise(2.0, 0.5, 25, 48000.0, false);
        bad.l[5000] = std::nanf(""); bad.r[20000] = INFINITY;
        for (size_t o = 0; o < bad.l.size(); o += 256) e2.process(bad.l.data() + o, bad.r.data() + o, (int)std::min<size_t>(256, bad.l.size() - o));
        Stereo after = noise(2.0, 0.5, 27, 48000.0, false);
        for (size_t o = 0; o < after.l.size(); o += 256) e2.process(after.l.data() + o, after.r.data() + o, (int)std::min<size_t>(256, after.l.size() - o));
        CHECK(allFinite(after) && rmsOf(after.l, 1.0, 2.0) > 0.01, "after a NaN and an infinity in the input the output is finite and sounds (%.1f dB)", db(rmsOf(after.l, 1.0, 2.0)));
    }

    printf("mono and stereo\n");
    {
        Settings s = wetOnly(); s.spread = 0.0; s.disperse = 40.0; s.motion = 40.0;
        const Stereo mono = noise(4.0, 0.4, 31, 48000.0, true);
        auto o = run(s, mono);
        double d = 0; for (size_t i = 0; i < o.l.size(); ++i) d = std::max(d, (double)std::fabs(o.l[i] - o.r[i]));
        CHECK(d < 1e-6, "mono in, SPREAD 0: left and right are the same (max difference %g)", d);
        s.spread = 100.0;
        o = run(s, mono);
        CHECK(corr(o, 1.0, 4.0) < 0.6 && rmsOf(o.l, 1.0, 4.0) > 0.05 && rmsOf(o.r, 1.0, 4.0) > 0.05, "mono in, SPREAD 100: wide on both sides (L/R correlation %.2f)", corr(o, 1.0, 4.0));
        // a source on the left only fills both sides
        Stereo left = noise(4.0, 0.4, 33, 48000.0, true);
        for (auto& v : left.r) v = 0.0f;
        o = run(s, left);
        CHECK(rmsOf(o.r, 1.0, 4.0) > 0.03 && allFinite(o), "a left-only source reaches the right (%.1f dB)", db(rmsOf(o.r, 1.0, 4.0)));
        // equal levels left and right for a mono source
        o = run(s, mono);
        CHECK(std::fabs(db(rmsOf(o.l, 1.0, 4.0)) - db(rmsOf(o.r, 1.0, 4.0))) < 3.0, "the sides are balanced (%.1f / %.1f dB)", db(rmsOf(o.l, 1.0, 4.0)), db(rmsOf(o.r, 1.0, 4.0)));
    }

    printf("SPREAD decorrelates\n");
    {
        const Stereo mono = noise(6.0, 0.4, 35, 48000.0, true);
        double c[5]; const double sp[5] = { 0, 25, 50, 75, 100 };
        for (int i = 0; i < 5; ++i)
        {
            Settings s = wetOnly(); s.spread = sp[i]; s.decay = 3.0; s.motion = 30.0;
            c[i] = corr(run(s, mono), 1.5, 6.0);
        }
        CHECK(c[0] > 0.99, "SPREAD 0: correlation %.3f", c[0]);
        bool mono_ = true; for (int i = 1; i < 5; ++i) if (!(c[i] < c[i - 1])) mono_ = false;
        CHECK(mono_ && c[4] < 0.45, "the correlation falls with SPREAD: %.2f %.2f %.2f %.2f %.2f", c[0], c[1], c[2], c[3], c[4]);
    }

    printf("DECAY sets the tail\n");
    {
        double t[5]; const double dec[5] = { 0.5, 1.0, 2.0, 4.0, 8.0 };
        for (int i = 0; i < 5; ++i)
        {
            Settings s = wetOnly(); s.decay = dec[i]; s.density = 80; s.spread = 100;
            t[i] = t60Of(run(s, impulse(dec[i] * 2.0 + 3.0)));
        }
        bool ok = true;
        for (int i = 0; i < 5; ++i) if (!(t[i] > dec[i] * 0.6 && t[i] < dec[i] * 1.5)) ok = false;
        CHECK(ok, "the measured time to -60 dB follows DECAY: %.2f %.2f %.2f %.2f %.2f s for 0.5 1 2 4 8 s", t[0], t[1], t[2], t[3], t[4]);
        bool inc = true; for (int i = 1; i < 5; ++i) if (!(t[i] > t[i - 1] * 1.4)) inc = false;
        CHECK(inc, "and each doubling of DECAY gives a clearly longer tail");
        // the same at other scales, tones and sample rates
        for (double sc : { 10.0, 80.0 })
        {
            Settings s = wetOnly(); s.decay = 2.0; s.scale = sc; s.density = 80;
            const double tt = t60Of(run(s, impulse(8.0)));
            CHECK(tt > 1.2 && tt < 3.2, "DECAY 2 s at SCALE %.0f: %.2f s", sc, tt);
        }
        for (double sr : { 44100.0, 96000.0, 192000.0 })
        {
            Settings s = wetOnly(); s.decay = 2.0;
            const double tt = t60Of(run(s, impulse(7.0, sr), sr), sr);
            CHECK(tt > 1.2 && tt < 3.2, "DECAY 2 s at %.0f Hz: %.2f s", sr, tt);
        }
        // the shortest DECAY is the chorus alone: almost nothing is left 0.4 s after a burst
        Settings s = wetOnly(); s.decay = 0.05; s.density = 60;
        const auto o = run(s, burst(3.0, 0.5, 0.5, 37));
        CHECK(db(rmsOf(o.l, 1.0, 2.0)) < -70.0 && db(rmsOf(o.l, 0.2, 0.45)) > -30.0, "DECAY 50 ms: the chorus, no wash (%.0f dB while the sound plays, %.0f dB after 0.5 s)",
              db(rmsOf(o.l, 0.2, 0.45)), db(rmsOf(o.l, 0.7, 0.9)));
    }

    printf("level\n");
    {
        const Stereo in = noise(8.0, 0.3, 39, 48000.0, false);
        const double inR = rmsOf(in.l, 2.0, 8.0);
        double lo = 1e9, hi = -1e9;
        for (double dec : { 0.05, 0.3, 1.0, 4.0, 15.0, 60.0 })
            for (double dens : { 0.0, 50.0, 100.0 })
            {
                Settings s = wetOnly(); s.decay = dec; s.density = dens;
                const double g = db(rmsOf(run(s, in).l, 2.0, 8.0) / inR);
                lo = std::min(lo, g); hi = std::max(hi, g);
            }
        CHECK(lo > -9.0 && hi < 6.0, "wet level against the input over DECAY 50 ms .. INF and DENSITY 0 .. 100: %.1f .. %.1f dB", lo, hi);
        lo = 1e9; hi = -1e9;
        for (double sc : { 0.0, 50.0, 100.0 })
            for (double dis : { 0.0, 100.0 })
            {
                Settings s = wetOnly(); s.scale = sc; s.disperse = dis; s.decay = 3.0;
                const double g = db(rmsOf(run(s, in).l, 2.0, 8.0) / inR);
                lo = std::min(lo, g); hi = std::max(hi, g);
            }
        CHECK(lo > -9.0 && hi < 6.0, "and over SCALE and DISPERSE: %.1f .. %.1f dB", lo, hi);
    }

    printf("SCALE\n");
    {
        // the time by which half of the tail's energy has arrived grows with SCALE
        double half[3]; const double sc[3] = { 0.0, 50.0, 100.0 };
        for (int i = 0; i < 3; ++i)
        {
            Settings s = wetOnly(); s.scale = sc[i]; s.decay = 6.0; s.density = 50;
            const Stereo o = run(s, impulse(2.0));
            double tot = 0.0; for (size_t k = 0; k < o.l.size(); ++k) tot += (double)o.l[k] * o.l[k];
            double acc = 0.0; half[i] = 2.0;
            for (size_t k = 0; k < o.l.size(); ++k) { acc += (double)o.l[k] * o.l[k]; if (acc >= 0.5 * tot) { half[i] = (double)k / 48000.0; break; } }
        }
        CHECK(half[0] < half[1] && half[1] < half[2], "half of the energy has arrived by %.0f ms, %.0f ms, %.0f ms at SCALE 0 / 50 / 100", half[0] * 1000, half[1] * 1000, half[2] * 1000);
        // moving SCALE slides the delays (no jump): a sine through it keeps its level while the scale changes
        Engine e; Settings s = wetOnly(); s.scale = 10.0; s.decay = 1.0; e.setSettings(s); e.prepare(48000.0, 256);
        Stereo in = noise(4.0, 0.3, 41, 48000.0, true);
        double worst = 0.0; float last = 0.0f; bool swept = false;
        for (size_t o = 0; o < in.l.size(); o += 256)
        {
            if (o >= 48000 && !swept) { swept = true; s.scale = 90.0; e.setSettings(s); }
            e.process(in.l.data() + o, in.r.data() + o, 256);
            for (int i = 0; i < 256; ++i) { if (o > 4096) worst = std::max(worst, (double)std::fabs(in.l[o + i] - last)); last = in.l[o + i]; }
        }
        CHECK(swept && worst < 1.5, "a SCALE sweep from 10 to 90 %% has no jump (largest step %.2f)", worst);
    }

    printf("DISPERSE smears\n");
    {
        // the crest factor of an impulse's wet response: the all-passes spread the energy in time
        auto crest = [](double disperse) {
            Settings s = wetOnly(); s.decay = 0.05; s.density = 0.0; s.disperse = disperse; s.spread = 0.0;
            const Stereo o = run(s, impulse(0.5));
            double e = 0.0, pk = 0.0; for (float v : o.l) { e += (double)v * v; pk = std::max(pk, (double)std::fabs(v)); }
            return pk * pk / e;
        };
        const double c0 = crest(0.0), c100 = crest(100.0);
        CHECK(c100 < 0.8 * c0, "an impulse's peak-to-energy ratio: %.3f at DISPERSE 0, %.3f at 100 (smeared)", c0, c100);
        // the phasing: a swept notch pattern moves the spectrum (the level at 1 kHz changes in time)
        auto flutter = [](double motion, double disperse) {
            Settings s = wetOnly(); s.decay = 0.05; s.motion = motion; s.disperse = disperse; s.density = 100.0;
            const Stereo in = noise(10.0, 0.3, 43, 48000.0, true);
            const Stereo o = run(s, in);
            // the level of 0.1 s windows
            std::vector<double> lv;
            for (double t = 2.0; t < 9.9; t += 0.1) lv.push_back(db(rmsOf(o.l, t, t + 0.1)));
            double m = 0; for (double v : lv) m += v; m /= (double)lv.size();
            double sd = 0; for (double v : lv) sd += (v - m) * (v - m);
            return std::sqrt(sd / (double)lv.size());
        };
        const double fl0 = flutter(0.0, 0.0), fl1 = flutter(100.0, 100.0);
        CHECK(fl1 >= fl0, "level movement: %.2f dB at MOTION 0 / DISPERSE 0, %.2f dB at 100 / 100", fl0, fl1);
    }

    printf("MOTION and SYNC\n");
    {
        // still: a sine comes through with a steady level; seasick: the level drifts
        auto sineLevelSd = [](double motion) {
            Settings s = wetOnly(); s.decay = 0.05; s.motion = motion; s.density = 100.0; s.spread = 0.0;
            Stereo in; in.l.resize(48000 * 12); for (size_t i = 0; i < in.l.size(); ++i) in.l[i] = 0.4f * (float)std::sin(2.0 * kPi * 1000.0 * (double)i / 48000.0);
            in.r = in.l;
            const Stereo o = run(s, in);
            std::vector<double> lv;
            for (double t = 3.0; t < 11.9; t += 0.05) lv.push_back(db(rmsOf(o.l, t, t + 0.05)));
            double m = 0; for (double v : lv) m += v; m /= (double)lv.size();
            double sd = 0; for (double v : lv) sd += (v - m) * (v - m);
            return std::sqrt(sd / (double)lv.size());
        };
        const double s0 = sineLevelSd(0.0), s1 = sineLevelSd(100.0);
        CHECK(s1 > s0 + 0.5, "a held tone's level moves %.2f dB (sd) at MOTION 0 and %.2f dB at 100", s0, s1);

        Transport t; t.bpm = 120.0; t.valid = true;
        Engine e; Settings s; s.sync = true; s.division = kNote4; s.mix = 100.0;
        e.setSettings(s); e.prepare(48000.0, 256); e.setTransport(t);
        Stereo in = noise(0.5, 0.2, 45);
        e.process(in.l.data(), in.r.data(), 256);
        const float r1 = e.viz.rate.load();
        CHECK(std::fabs(r1 - 2.0f) < 0.01f, "SYNC 1/4 at 120 BPM: a 2 Hz cycle (%.3f Hz)", r1);
        t.bpm = 90.0; e.setTransport(t);
        e.process(in.l.data() + 256, in.r.data() + 256, 256);
        CHECK(std::fabs(e.viz.rate.load() - 1.5f) < 0.01f, "at 90 BPM: 1.5 Hz (%.3f Hz)", e.viz.rate.load());
        s.division = kNote1; e.setSettings(s);
        e.process(in.l.data() + 512, in.r.data() + 512, 256);
        CHECK(std::fabs(e.viz.rate.load() - 0.375f) < 0.01f, "1/1 at 90 BPM: 0.375 Hz (%.3f Hz)", e.viz.rate.load());
        // the free rate rises with MOTION
        Settings f1; f1.motion = 10; Settings f2; f2.motion = 90;
        Engine a, b; a.setSettings(f1); a.prepare(48000.0, 256); b.setSettings(f2); b.prepare(48000.0, 256);
        a.process(in.l.data(), in.r.data(), 256); b.process(in.l.data(), in.r.data(), 256);
        CHECK(b.viz.rate.load() > 10.0f * a.viz.rate.load(), "MOTION 10 -> 90: %.2f Hz -> %.2f Hz", a.viz.rate.load(), b.viz.rate.load());
        // a song position: two renders started a bar apart are in the same place of the cycle
        Transport p1; p1.bpm = 120.0; p1.valid = true; p1.playing = true; p1.ppq = 0.0;
        Transport p2 = p1; p2.ppq = 16.0;
        Settings sy = wetOnly(); sy.sync = true; sy.division = kNote1; sy.decay = 0.05; sy.motion = 60.0; sy.density = 100.0;
        Engine q1, q2; q1.setSettings(sy); q2.setSettings(sy); q1.prepare(48000.0, 256); q2.prepare(48000.0, 256);
        q1.setTransport(p1); q2.setTransport(p2);
        Stereo i1 = noise(3.0, 0.3, 47), i2 = i1;
        for (size_t o = 0; o < i1.l.size(); o += 256)
        {
            p1.ppq = (double)o / 48000.0 * 2.0; p2.ppq = 16.0 + p1.ppq;
            q1.setTransport(p1); q2.setTransport(p2);
            const int k = (int)std::min<size_t>(256, i1.l.size() - o);
            q1.process(i1.l.data() + o, i1.r.data() + o, k); q2.process(i2.l.data() + o, i2.r.data() + o, k);
        }
        double dd = 0; for (size_t i = 48000; i < i1.l.size(); ++i) dd = std::max(dd, (double)std::fabs(i1.l[i] - i2.l[i]));
        CHECK(dd < 0.02, "synced, two runs started 4 bars apart match after the first second (max difference %.4f)", dd);
    }

    printf("FREEZE\n");
    {
        Settings s = wetOnly(); s.decay = 1.0; s.density = 80;
        Stereo in = burst(14.0, 2.0, 0.4, 49);
        Engine e; e.setSettings(s); e.prepare(48000.0, 256);
        double lvOff = 0, lvOn1 = 0, lvOn2 = 0;
        for (size_t o = 0; o < in.l.size(); o += 256)
        {
            if (o == (size_t)(1.8 * 48000) / 256 * 256) { s.freeze = true; e.setSettings(s); }
            e.process(in.l.data() + o, in.r.data() + o, 256);
        }
        lvOn1 = rmsOf(in.l, 4.0, 5.0); lvOn2 = rmsOf(in.l, 12.0, 13.0);
        CHECK(lvOn1 > 0.01 && std::fabs(db(lvOn2) - db(lvOn1)) < 3.0, "frozen, the tail holds: %.1f dB at 4 s, %.1f dB at 12 s", db(lvOn1), db(lvOn2));
        const Stereo ref = run(s = [&] { Settings q = wetOnly(); q.decay = 1.0; q.density = 80; return q; }(), burst(14.0, 2.0, 0.4, 49));
        lvOff = rmsOf(ref.l, 6.0, 7.0);
        CHECK(db(lvOff) < db(lvOn2) - 30.0, "not frozen, it has faded (%.1f dB)", db(lvOff));
        // new sound does not enter while frozen
        Settings f = wetOnly(); f.freeze = true; f.decay = 5.0;
        const Stereo o = run(f, noise(3.0, 0.4, 51));
        CHECK(rmsOf(o.l, 1.0, 3.0) < 0.02, "FREEZE closes the input (%.1f dB)", db(rmsOf(o.l, 1.0, 3.0)));
    }

    printf("LOW CUT and TONE\n");
    {
        Stereo dc; dc.l.assign(48000 * 6, 0.4f); dc.r = dc.l;
        Settings s = wetOnly(); s.decay = 2.0; s.lowCut = kLowCutOff;
        const auto o = run(s, dc);
        double mean = 0; for (size_t i = 48000 * 4; i < o.l.size(); ++i) mean += o.l[i]; mean /= (double)(o.l.size() - 48000 * 4);
        CHECK(std::fabs(mean) < 0.01, "DC is removed even at LOW CUT 20 Hz (mean %.4f)", mean);
        // LOW CUT 400 Hz takes the 50 Hz hum down and leaves 2 kHz
        auto tone = [](double hz, double lc, double tonePct) {
            Settings q = wetOnly(); q.decay = 0.3; q.lowCut = lc; q.tone = tonePct; q.density = 100.0;
            Stereo in; in.l.resize(48000 * 4); for (size_t i = 0; i < in.l.size(); ++i) in.l[i] = 0.3f * (float)std::sin(2.0 * kPi * hz * (double)i / 48000.0);
            in.r = in.l;
            return rmsOf(run(q, in).l, 2.0, 4.0);
        };
        CHECK(db(tone(50.0, 400.0, 0.0)) < db(tone(50.0, kLowCutOff, 0.0)) - 15.0 && std::fabs(db(tone(2000.0, 400.0, 0.0)) - db(tone(2000.0, kLowCutOff, 0.0))) < 1.5, "LOW CUT 400 Hz: 50 Hz down %.0f dB, 2 kHz unchanged",
              db(tone(50.0, kLowCutOff, 0.0)) - db(tone(50.0, 400.0, 0.0)));
        CHECK(db(tone(6000.0, 80.0, 100.0)) > db(tone(6000.0, 80.0, -100.0)) + 10.0, "TONE: bright is above dark at 6 kHz by %.0f dB", db(tone(6000.0, 80.0, 100.0)) - db(tone(6000.0, 80.0, -100.0)));
    }

    printf("block sizes and sample rates\n");
    {
        const Stereo in = noise(3.0, 0.4, 53, 48000.0, false);
        Settings s; s.mix = 70.0; s.motion = 70.0; s.disperse = 70.0; s.resonance = 40.0; s.decay = 2.0;
        const Stereo a = run(s, in, 48000.0, 256);
        double worst = 0.0;
        for (int blk : { 1, 7, 64, 480, 4096 })
        {
            const Stereo b = run(s, in, 48000.0, blk);
            double d = 0; for (size_t i = 0; i < a.l.size(); ++i) d = std::max(d, std::max(std::fabs((double)a.l[i] - b.l[i]), std::fabs((double)a.r[i] - b.r[i])));
            worst = std::max(worst, d);
        }
        CHECK(worst < 1e-5, "blocks of 1 to 4096 render the same samples (max difference %g)", worst);
        for (double sr : { 22050.0, 44100.0, 88200.0, 96000.0, 192000.0 })
        {
            const Stereo x = noise(3.0, 0.4, 55, sr, false);
            const Stereo o = run(s, x, sr);
            CHECK(allFinite(o) && rmsOf(o.l, 1.0, 3.0, sr) > 0.05 && peakOf(o) < 8.0, "%.0f Hz: finite, sounds (%.1f dB), peak %.2f", sr, db(rmsOf(o.l, 1.0, 3.0, sr)), peakOf(o));
        }
        // a sample rate change on a running engine
        Engine e; e.setSettings(s); e.prepare(48000.0, 256);
        Stereo x = noise(1.0, 0.4, 57, 48000.0, false);
        e.process(x.l.data(), x.r.data(), 256);
        e.prepare(96000.0, 512);
        Stereo y = noise(1.0, 0.4, 59, 96000.0, false);
        for (size_t o = 0; o + 512 <= y.l.size(); o += 512) e.process(y.l.data() + o, y.r.data() + o, 512);
        CHECK(allFinite(y), "prepare again at another rate: finite");
    }

    printf("factory presets\n");
    {
        const auto& p = params();
        const Stereo in = noise(10.0, 0.3, 61, 48000.0, false);
        bool all = true; double worstPk = 0.0; double lowest = 1e9, highest = -1e9;
        for (const auto& pr : presets())
        {
            Settings s;
            auto set = [&](const char* sym, float v) {
                if (!std::strcmp(sym, "decay")) s.decay = v; else if (!std::strcmp(sym, "density")) s.density = v;
                else if (!std::strcmp(sym, "spread")) s.spread = v; else if (!std::strcmp(sym, "scale")) s.scale = v;
                else if (!std::strcmp(sym, "motion")) s.motion = v; else if (!std::strcmp(sym, "sync")) s.sync = v >= 0.5f;
                else if (!std::strcmp(sym, "division")) s.division = (int)v; else if (!std::strcmp(sym, "disperse")) s.disperse = v;
                else if (!std::strcmp(sym, "resonance")) s.resonance = v; else if (!std::strcmp(sym, "tone")) s.tone = v;
                else if (!std::strcmp(sym, "low_cut")) s.lowCut = v; else if (!std::strcmp(sym, "mix")) s.mix = v;
                else if (!std::strcmp(sym, "out_gain")) s.outDb = v; else if (!std::strcmp(sym, "freeze")) s.freeze = v >= 0.5f;
            };
            for (const auto& d : p) set(d.symbol, d.def);
            for (const auto& v : pr.values) set(v.symbol, v.value);
            Transport t; t.bpm = 110.0; t.valid = true;
            const Stereo o = run(s, in, 48000.0, 256, t);
            Stereo z; z.l.assign(48000, 0.0f); z.r = z.l;
            const Stereo oz = run(s, z);
            if (!allFinite(o) || peakOf(oz) != 0.0) { all = false; printf("  preset %s fails\n", pr.name); }
            worstPk = std::max(worstPk, peakOf(o));
            const double g = db(rmsOf(o.l, 4.0, 10.0) / rmsOf(in.l, 4.0, 10.0));
            lowest = std::min(lowest, g); highest = std::max(highest, g);
            if (g < -6.0 || g > 6.0) { all = false; printf("  preset %s level %.1f dB\n", pr.name, g); }
        }
        CHECK(all, "every preset: finite, silent for silence, level %.1f .. %.1f dB of the input, peak %.2f", lowest, highest, worstPk);
    }

    printf("no clicks\n");
    {
        // a 220 Hz sine through the wet path, then a steep high-pass at 8 kHz: a step in any gain, coefficient or delay
        // shows as a spike far above the floor (a clean run sits below -85 dB). `change` is called before every block.
        auto hfPeak = [](Settings s, Transport t, double loopQuarters, const std::function<void(Engine&, Settings&, size_t)>& change) {
            const double sr = 48000.0; const int block = 512;
            Engine e; s.mix = 100.0; e.setSettings(s); e.prepare(sr, block);
            double c[5], z[4][2] = {};
            { const double w = kTwoPi * 8000.0 / sr, cs = std::cos(w), al = std::sin(w) / 1.41421356, a0 = 1.0 + al;
              c[0] = (1.0 + cs) / 2.0 / a0; c[1] = -(1.0 + cs) / a0; c[2] = c[0]; c[3] = -2.0 * cs / a0; c[4] = (1.0 - al) / a0; }
            std::vector<float> L((size_t)block), R((size_t)block);
            double ph = 0.0, ppq = 0.0, pk = 0.0;
            for (size_t o = 0; o < (size_t)(12.0 * sr); o += (size_t)block)
            {
                if (loopQuarters > 0.0 && ppq >= loopQuarters) ppq -= loopQuarters;
                t.ppq = ppq; e.setTransport(t);
                change(e, s, o);
                for (int i = 0; i < block; ++i) { L[(size_t)i] = R[(size_t)i] = (float)(0.5 * std::sin(ph)); ph += kTwoPi * 220.0 / sr; }
                e.process(L.data(), R.data(), block);
                for (int i = 0; i < block; ++i)
                {
                    double y = L[(size_t)i];
                    for (auto& st : z) { const double x = y; y = c[0] * x + st[0]; st[0] = c[1] * x - c[3] * y + st[1]; st[1] = c[2] * x - c[4] * y; }
                    if (o > 9600) pk = std::max(pk, std::fabs(y));
                }
                ppq += block * t.bpm / (60.0 * sr);
            }
            return db(pk);
        };
        const auto none = [](Engine&, Settings&, size_t) {};
        Settings s = wetOnly(); s.decay = 4.0; s.motion = 55.0; s.disperse = 50.0; s.density = 65.0;
        const double steady = hfPeak(s, Transport(), 0.0, none);
        CHECK(steady < -80.0, "a steady sine: %.1f dB above 8 kHz", steady);
        const double frz = hfPeak(s, Transport(), 0.0, [](Engine& e, Settings& st, size_t o) { st.freeze = ((o / 96000) & 1) != 0; e.setSettings(st); });
        CHECK(frz < -80.0, "FREEZE switched every 2 s: %.1f dB (no zipper, nothing held in the loop)", frz);
        const double knobs = hfPeak(s, Transport(), 0.0, [](Engine& e, Settings& st, size_t o) {
            const bool b = ((o / 48000) & 1) != 0;
            st.density = b ? 10.0 : 90.0; st.spread = b ? 20.0 : 100.0; st.disperse = b ? 90.0 : 20.0; st.resonance = b ? 60.0 : -40.0;
            st.tone = b ? 40.0 : -40.0; st.decay = b ? 0.3 : 12.0; e.setSettings(st); });
        CHECK(knobs < -75.0, "DENSITY, SPREAD, DISPERSE, RESONANCE, TONE and DECAY jumping every second: %.1f dB", knobs);
        Settings sy = s; sy.sync = true; sy.division = 8;
        Transport t; t.bpm = 128.0; t.valid = true; t.playing = true;
        const double loop = hfPeak(sy, t, 3.0, none);
        CHECK(loop < -95.0, "SYNC with the host looping 3 quarters against a 1/8 rate: %.1f dB at the loop points", loop);
    }

    printf("cpu\n");
    {
        const Stereo in = noise(10.0, 0.4, 63, 48000.0, false);
        Settings s; s.mix = 60.0; s.motion = 60.0; s.density = 100.0; s.disperse = 80.0; s.resonance = 40.0; s.decay = 8.0;
        Engine e; e.setSettings(s); e.prepare(48000.0, 256);
        Stereo x = in;
        const auto t0 = std::chrono::steady_clock::now();
        for (size_t o = 0; o + 256 <= x.l.size(); o += 256) e.process(x.l.data() + o, x.r.data() + o, 256);
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        if (kSanitized) printf("  cpu (sanitized, not checked): %.1f%% of one core\n", 100.0 * secs / 10.0);
        else CHECK(secs / 10.0 < 0.12, "%.2f%% of one core", 100.0 * secs / 10.0);
    }

    printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
