// pump MASTER engine: nothing changes before LEARN or with every stage at zero (null against the delayed input);
// after learning the test mix the output lands on the loudness target (-13.5 by default) under the true-peak ceiling; medium stays
// subtle (tone moves within a few dB, compression of a couple of dB); intensity scales the tone curve; the tone
// stage moves the spectrum toward the target and cuts a deliberate bump in pink noise; an already loud song is
// turned down; COMPARE is level matched; the analysis survives its text form and garbage is rejected; stage
// switches and setting jumps never click or blow up; 44.1 and 96 kHz work.
#include "TestMix.hpp"
#include "../plugins/master/MasterEngine.hpp"
#include "dsp/Loudness.hpp"
#include <cstdio>
#include <random>
#include <cstring>
#include <utility>

using namespace pump;
using namespace pump::master;
static int fails = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++fails; printf("  FAIL: "); } else printf("  ok: "); printf(__VA_ARGS__); printf("\n"); } while (0)

struct Stereo { std::vector<float> L, R; };
static Stereo loadMix(const char* path)
{
    std::vector<float> v;
    if (FILE* f = std::fopen(path, "rb"))
    {
        std::fseek(f, 0, SEEK_END); v.resize((size_t)std::ftell(f) / 4); std::fseek(f, 0, SEEK_SET);
        if (std::fread(v.data(), 4, v.size(), f) != v.size()) v.clear();
        std::fclose(f);
    }
    Stereo s; s.L.resize(v.size() / 2); s.R.resize(v.size() / 2);
    for (size_t i = 0; i < s.L.size(); ++i) { s.L[i] = v[2 * i]; s.R[i] = v[2 * i + 1]; }
    return s;
}
static Stereo run(Engine& e, const Stereo& in, int block = 512)
{
    Stereo o = in;
    const int n = (int)o.L.size();
    for (int off = 0; off < n; off += block) e.process(o.L.data() + off, o.R.data() + off, std::min(block, n - off));
    return o;
}
static Stereo twice(const Stereo& s) { Stereo o = s; o.L.insert(o.L.end(), s.L.begin(), s.L.end()); o.R.insert(o.R.end(), s.R.begin(), s.R.end()); return o; }
static Stereo scaled(const Stereo& s, float g) { Stereo o = s; for (auto& x : o.L) x *= g; for (auto& x : o.R) x *= g; return o; }
static double nullDiff(const Stereo& in, const Stereo& out, int lat)
{
    double mx = 0.0;
    for (size_t i = (size_t)lat; i < out.L.size(); ++i)
        mx = std::max(mx, (double)std::max(std::fabs(out.L[i] - in.L[i - lat]), std::fabs(out.R[i] - in.R[i - lat])));
    return mx;
}
struct Loud { double I, tp; };
static Loud measure(const Stereo& s, double sr, size_t from = 0)
{
    LoudnessMeter m; m.prepare(sr);
    m.process(s.L.data() + from, s.R.data() + from, (int)(s.L.size() - from));
    return { m.getIntegrated(), m.getTruePeakDb() };
}
static Stereo pinkStereo(size_t n, unsigned seed, float gain)
{
    Stereo s; s.L.resize(n); s.R.resize(n);
    std::mt19937 rng(seed); std::normal_distribution<float> nd(0, 1);
    double st[2][7] = {};
    for (size_t i = 0; i < n; ++i)
        for (int c = 0; c < 2; ++c)
        {
            double* b = st[c];
            const double w = nd(rng);
            b[0] = 0.99886 * b[0] + w * 0.0555179; b[1] = 0.99332 * b[1] + w * 0.0750759; b[2] = 0.96900 * b[2] + w * 0.1538520;
            b[3] = 0.86650 * b[3] + w * 0.3104856; b[4] = 0.55000 * b[4] + w * 0.5329522; b[5] = -0.7616 * b[5] - w * 0.0168980;
            const double p = b[0] + b[1] + b[2] + b[3] + b[4] + b[5] + b[6] + w * 0.5362; b[6] = w * 0.115926;
            (c == 0 ? s.L : s.R)[i] = (float)(p * gain);
        }
    return s;
}
// rms (dB) of the analysis's smoothed spectrum minus the aligned target, 60 Hz .. 10 kHz
static double deviation(const Plan& p)
{
    double s = 0.0; int n = 0;
    for (int b = 0; b < kBands; ++b)
    {
        const double f = bandFreq(b);
        if (f < 60.0 || f > 10000.0) continue;
        const double d = p.measured[b] - p.target[b];
        s += d * d; ++n;
    }
    return std::sqrt(s / std::max(1, n));
}
static double maxAbsCurve(const Engine& e)
{
    double m = 0.0;
    for (int k = 0; k < kCurvePts; ++k) m = std::max(m, (double)std::fabs(e.uiCurve[k].load()));
    return m;
}

int main()
{
    const double sr = 48000.0;
    const Stereo mix = loadMix(pump_test_mix());
    if (mix.L.empty()) { printf("no test mix\n"); return 1; }
    const Stereo mix2 = twice(mix);
    printf("== pump MASTER\n");

    // ---- before LEARN: the delayed input, exactly
    {
        Engine e; e.prepare(sr);
        const Stereo o = run(e, mix);
        const int calmLat = calm::fftSizeFor(2, sr);
        CHECK(e.latency() > calmLat && e.latency() < calmLat + 2000, "latency %d samples (RESONANCE's %d, the limiter's the rest)", e.latency(), calmLat);
        CHECK(nullDiff(mix, o, e.latency()) == 0.0, "no analysis: output is the input delayed (max diff %.3g)", nullDiff(mix, o, e.latency()));
    }

    // ---- learn the mix at the defaults
    Engine e; e.prepare(sr);
    e.learnBuffer(mix.L.data(), mix.R.data(), (int)mix.L.size());
    const Analysis a = e.analysis();
    const Loud in = measure(mix, sr);
    CHECK(a.valid && std::fabs(a.seconds - mix.L.size() / sr) < 0.01, "learned %.2f s", a.seconds);
    CHECK(std::fabs(a.lufs - in.I) < 0.05, "learned loudness %.2f LUFS (meter %.2f)", a.lufs, in.I);
    CHECK(a.q[0] < a.q[9] && a.q[9] < a.q[kQuantiles - 1], "level quantiles rise: 5%% %.1f, 50%% %.1f, 95%% %.1f dB", a.q[0], a.q[9], a.q[kQuantiles - 1]);
    CHECK(a.crest > 6.0f && a.crest < 25.0f, "crest %.1f dB", a.crest);
    {
        const Plan& p = e.plan();
        double mg = 0.0; for (double g : p.eqGain) mg = std::max(mg, std::fabs(g));
        CHECK(p.valid && maxAbsCurve(e) < 3.5, "medium: tone curve within %.2f dB (filters up to %.2f dB)", maxAbsCurve(e), mg);
        CHECK(p.ratio == 1.0 && p.lift > 0.5 && p.lift <= 1.0 && std::fabs(p.compDeltaDb) < 1.0,
              "Balanced at medium: no downward compression, quiet sections lifted up to %.2f dB (loudness %+.2f dB)", p.lift, p.compDeltaDb);
        Engine pu; pu.prepare(sr); Settings ps; ps.style = kPunch; pu.set(ps); pu.setAnalysis(a);
        CHECK(pu.plan().ratio > 1.1 && pu.plan().compDeltaDb < 0.5 && pu.plan().compDeltaDb > -3.0,
              "Punch at medium: glue %.2f:1 at %.1f dB, loudness %+.2f dB", pu.plan().ratio, pu.plan().thr, pu.plan().compDeltaDb);
        CHECK(p.sideHi > dbToGain(-1.6) && p.sideHi < dbToGain(1.6), "medium: width change %.2f dB", gainToDb(p.sideHi));
        printf("     plan: tone %+.2f dB on loudness, makeup %+.2f dB, predicted %.2f LUFS, peaks over the ceiling by %.1f dB\n",
               p.eqDeltaDb, p.makeupDb, p.outLufs, p.peakOverDb);
        printf("     tone filters:"); for (double g : p.eqGain) printf(" %+.2f", g); printf("\n");
    }
    {
        Engine r; r.prepare(sr); Settings ts; ts.loudMode = kToTarget; r.set(ts); r.setAnalysis(a);
        const Stereo o = run(r, mix2);
        const Loud out = measure(o, sr, mix.L.size());   // the second pass (the limiter and compressor settled)
        CHECK(std::fabs(out.I - ts.target) < 1.0, "output %.2f LUFS (target %.1f)", out.I, ts.target);
        CHECK(out.tp <= -1.0 + 0.15, "true peak %.2f dBTP (ceiling -1)", out.tp);
        float gr = r.compGR.exchange(0.0f);
        CHECK(gr < 6.0f, "largest compressor reduction %.2f dB", gr);
        // COMPARE is level matched
        Settings s; s.compare = true; s.loudMode = kToTarget;
        Engine c; c.prepare(sr); c.setAnalysis(a); c.set(s);
        const Stereo oc = run(c, mix2);
        const Loud lc = measure(oc, sr, mix.L.size());
        CHECK(std::fabs(lc.I - out.I) < 1.0, "compare: %.2f LUFS against %.2f processed", lc.I, out.I);
        // and it is the input
        double mx = 0.0; const double g = dbToGain(c.plan().compareDb);
        for (size_t i = mix.L.size(); i < oc.L.size(); ++i) mx = std::max(mx, (double)std::fabs(oc.L[i] - g * mix2.L[i - c.latency()]));
        CHECK(mx < 1e-5, "compare plays the input, gain %+.2f dB (diff %.2g)", c.plan().compareDb, mx);
    }

    // ---- GENTLE: only as loud as the peaks allow (at most 2 dB of peak limiting at medium), never past the target
    {
        Engine g; g.prepare(sr); Settings gs; gs.loudMode = kGentle; g.set(gs); g.setAnalysis(a);
        const Stereo o = run(g, mix2);
        const Loud lo = measure(o, sr, mix.L.size());
        const Plan& p = g.plan();
        CHECK(p.peakOverDb <= 2.01 && p.limitLossDb > -0.6 && lo.tp <= -0.85 && lo.I < -12.0,
              "gentle: makeup %+.2f dB, peaks %.2f dB into the limiter, loudness cost %.2f dB, output %.2f LUFS at %.2f dBTP",
              p.makeupDb, p.peakOverDb, p.limitLossDb, lo.I, lo.tp);
        Settings s; s.intensity = 25.0f; s.loudMode = kGentle; g.set(s); g.replan();
        CHECK(g.plan().peakOverDb <= 1.01, "gentle at 25 %%: at most %.2f dB into the limiter", g.plan().peakOverDb);
    }

    // ---- intensity scales the tone; zero and loudness off: transparent again
    {
        Engine m; m.prepare(sr); m.setAnalysis(a);
        const double med = maxAbsCurve(m);
        Settings s; s.intensity = 100.0f; m.set(s); m.setAnalysis(a);
        const double hi = maxAbsCurve(m);
        s.intensity = 25.0f; m.set(s); m.setAnalysis(a);
        const double lo = maxAbsCurve(m);
        CHECK(hi > 1.6 * med && lo < 0.65 * med, "tone curve: %.2f dB at 25 %%, %.2f at 50 %%, %.2f at 100 %%", lo, med, hi);
        Engine z; z.prepare(sr); Settings zs; zs.intensity = 0.0f; zs.loudOn = false; z.set(zs); z.setAnalysis(a);
        const Stereo o = run(z, mix);
        CHECK(nullDiff(mix, o, z.latency()) < 1e-6, "intensity 0, loudness off: transparent (max diff %.3g)", nullDiff(mix, o, z.latency()));
        Engine off; off.prepare(sr); Settings os; os.toneOn = os.dynOn = os.stereoOn = os.loudOn = false; off.set(os); off.setAnalysis(a);
        const Stereo o2 = run(off, mix);
        CHECK(nullDiff(mix, o2, off.latency()) < 1e-6, "every stage off: transparent (max diff %.3g)", nullDiff(mix, o2, off.latency()));
    }

    // ---- RESONANCE: off by default and at the end of the parameter list; on, it calms steady ringing a little; the latency
    // is the same on and off, so switching never shifts the timing
    {
        CHECK(params().size() == (size_t)kNumParams && kResOn == bandParam(kNumUserBands - 1, kBQ) + 1 && params()[kResOn].def == 0.0f
              && !Settings().resOn, "RESONANCE: two parameters after the free bands, off by default");
        const size_t N = (size_t)(sr * 12);
        Stereo x = pinkStereo(N, 11, 0.05f);
        for (size_t i = 0; i < N; ++i)   // two steady narrow peaks: 1.3 kHz and 4.1 kHz
        {
            const float v = 0.08f * (float)std::sin(kTwoPi * 1300.0 * i / sr) + 0.06f * (float)std::sin(kTwoPi * 4100.0 * i / sr);
            x.L[i] += v; x.R[i] += v;
        }
        Engine r; r.prepare(sr);
        Settings s; s.toneOn = s.dynOn = s.stereoOn = s.loudOn = false; s.resOn = true; r.set(s); r.setAnalysis(a);
        const int latOn = r.latency();
        Stereo o = x;
        const size_t split = (size_t)(sr * 9), blk = 512;
        for (size_t off = 0; off < split; off += blk) r.process(o.L.data() + off, o.R.data() + off, (int)std::min(blk, split - off));
        const float gr = r.resGR.exchange(0.0f);
        auto goertzel = [&](const std::vector<float>& v, size_t from, size_t to, double f) {
            double re = 0.0, im = 0.0;
            for (size_t i = from; i < to; ++i) { re += v[i] * std::cos(kTwoPi * f * i / sr); im += v[i] * std::sin(kTwoPi * f * i / sr); }
            return 20.0 * std::log10(std::sqrt(re * re + im * im) + 1e-12);
        };
        const size_t lat = (size_t)latOn, from = (size_t)(sr * 6), to = split;
        double dd = 0.0, ee = 0.0;
        for (size_t i = from; i < to; ++i) { const double d = o.L[i] - x.L[i - lat]; dd += d * d; ee += (double)x.L[i - lat] * x.L[i - lat]; }
        const double cut1 = goertzel(x.L, from - lat, to - lat, 1300.0) - goertzel(o.L, from, to, 1300.0);
        CHECK(cut1 > 0.3 && cut1 < 6.0 && gr > 0.05f && gr < 6.0f, "RESONANCE at medium: a steady 1.3 kHz peak comes down %.2f dB (reduction meter %.2f dB)", cut1, gr);
        CHECK(10.0 * std::log10(dd / ee) < -14.0 && dd > 0.0, "RESONANCE at medium: the whole signal moves only %.1f dB rms under itself", 10.0 * std::log10(dd / ee));
        // switch it off: the same latency, and the delayed input again once the glide is over
        s.resOn = false; r.set(s);
        for (size_t off = split; off < N; off += blk) r.process(o.L.data() + off, o.R.data() + off, (int)std::min(blk, N - off));
        CHECK(r.latency() == latOn, "latency %d samples on and off", r.latency());
        double mx = 0.0;
        for (size_t i = (size_t)(sr * 11); i < N; ++i) mx = std::max(mx, (double)std::max(std::fabs(o.L[i] - x.L[i - lat]), std::fabs(o.R[i] - x.R[i - lat])));
        CHECK(mx < 1e-6, "RESONANCE switched off: the delayed input again (max diff %.3g)", mx);
        // depth scales with INTENSITY x AMOUNT
        Settings s2; s2.resOn = true; s2.intensity = 100.0f; s2.resAmt = 100.0f; r.set(s2); r.replan();
        const double d100 = r.plan().resDepth;
        s2.intensity = 50.0f; s2.resAmt = 50.0f; r.set(s2); r.replan();
        const double d25 = r.plan().resDepth;
        s2.resAmt = 100.0f; r.set(s2); r.replan();
        CHECK(std::fabs(r.plan().resDepth - 18.0) < 1e-9 && std::fabs(d100 - 36.0) < 1e-9 && std::fabs(d25 - 9.0) < 1e-9,
              "RESONANCE depth: %.1f %% at medium, %.1f at 25 %% of full, %.1f at 100 %%", r.plan().resDepth, d25, d100);
    }

    // ---- the tone stage moves the balance toward the target; it cuts a bump in pink noise
    {
        Engine t; t.prepare(sr);
        Settings s; s.dynOn = s.stereoOn = s.loudOn = false; s.intensity = 100.0f; t.set(s);
        t.learnBuffer(mix.L.data(), mix.R.data(), (int)mix.L.size());
        const double before = deviation(t.plan());
        const Stereo o = run(t, mix);
        Engine t2; t2.prepare(sr);
        t2.learnBuffer(o.L.data(), o.R.data(), (int)o.L.size());
        const double after = deviation(t2.plan());
        CHECK(after < before, "tone at 100 %%: balance deviation from the target %.2f -> %.2f dB rms", before, after);

        Stereo pn = pinkStereo((size_t)(sr * 12), 7, 0.05f);
        // +7 dB bell at 3 kHz, one octave wide
        BandFilter<2> bump; bump.d.design(analogPrototype(BandSpec{ Shape::Bell, 3000.0, 7.0, 1.4, 12 }, sr), sr);
        for (size_t i = 0; i < pn.L.size(); ++i) { pn.L[i] = (float)bump.process(0, pn.L[i]); pn.R[i] = (float)bump.process(1, pn.R[i]); }
        Engine b; b.prepare(sr);
        b.learnBuffer(pn.L.data(), pn.R.data(), (int)pn.L.size());
        double at3k = 0.0;
        for (int k = 0; k < kCurvePts; ++k) if (std::fabs(std::log2(Engine::curveFreq(k) / 3000.0)) < 0.1) at3k = b.uiCurve[k].load();
        CHECK(at3k < -1.0, "a +7 dB bump at 3 kHz in pink noise: the tone curve cuts %.2f dB there", at3k);
    }

    // ---- an already loud master (about -10.5 LUFS at -1 dBTP: this engine's own output) is turned down to -14
    {
        Engine m; m.prepare(sr); m.setAnalysis(a);
        Settings ms; ms.target = -9.0f; ms.loudMode = kToTarget; m.set(ms);
        const Stereo o0 = run(m, mix2);
        Stereo loud; loud.L.assign(o0.L.begin() + (long)mix.L.size(), o0.L.end()); loud.R.assign(o0.R.begin() + (long)mix.L.size(), o0.R.end());
        Engine l; l.prepare(sr);
        Settings ls; ls.target = -14.0f; ls.loudMode = kToTarget; l.set(ls);
        l.learnBuffer(loud.L.data(), loud.R.data(), (int)loud.L.size());
        const Stereo o = run(l, twice(loud));
        const Loud lo = measure(o, sr, loud.L.size());
        CHECK(l.plan().makeupDb < -1.0 && std::fabs(lo.I + 14.0) < 1.0 && l.plan().limitLossDb > -0.5,
              "a loud master (%.1f LUFS): makeup %+.2f dB, limiting %.2f dB, output %.2f LUFS",
              l.analysis().lufs, l.plan().makeupDb, l.plan().limitLossDb, lo.I);
    }

    // ---- ADVANCED: offsets land on top of auto; the free bands are an EQ of their own
    {
        Engine e2; e2.prepare(sr); e2.setAnalysis(a);
        const Plan base = e2.plan();
        Settings s; s.toneTrim[3] = 2.0f; s.gainTrim = 1.5f; s.ratioTrim = 0.5f; s.liftTrim = -0.3f; s.widthTrim = 1.0f; s.lowMonoTrim = 40.0f;
        e2.set(s); e2.replan();
        const Plan& p = e2.plan();
        CHECK(std::fabs(p.eqGain[3] - (base.eqGain[3] + 2.0)) < 1e-9 && std::fabs(p.autoEq[3] - base.eqGain[3]) < 1e-9,
              "tone trim: %+.2f auto + 2 = %+.2f", p.autoEq[3], p.eqGain[3]);
        CHECK(std::fabs(p.makeupDb - (p.autoMakeup + 1.5)) < 1e-6 && std::fabs(p.ratio - 1.5) < 1e-6 && std::fabs(p.lift - (base.lift - 0.3)) < 1e-6
              && std::fabs(gainToDb(p.sideHi) - (gainToDb(p.autoSideHi) + 1.0)) < 1e-6 && std::fabs(p.sideLo - (p.autoSideLo - 0.4)) < 1e-6,
              "gain, glue ratio, lift, width and low-mono trims add to auto (makeup %+.2f = %+.2f + 1.5, ratio %.2f, lift %.2f, width %+.2f dB on %+.2f, side lo %.2f on %.2f)",
              p.makeupDb, p.autoMakeup, p.ratio, p.lift, gainToDb(p.sideHi), gainToDb(p.autoSideHi), p.sideLo, p.autoSideLo);
        // a +6 dB bell at 1 kHz, Q 1, with no analysis (bands work before LEARN): a 1 kHz tone comes out 6 dB up
        Engine b; b.prepare(sr);
        Settings bs; bs.band[2].on = true; bs.band[2].freq = 1000.0f; bs.band[2].gain = 6.0f; bs.band[2].q = 1.0f; b.set(bs);
        const int n = (int)sr;
        Stereo t; t.L.resize((size_t)n); for (int i = 0; i < n; ++i) t.L[i] = 0.1f * (float)std::sin(kTwoPi * 1000.0 * i / sr); t.R = t.L;
        const Stereo o = run(b, t);
        double pk = 0.0; for (int i = n / 2; i < n; ++i) pk = std::max(pk, (double)std::fabs(o.L[i]));
        CHECK(std::fabs(gainToDb(pk / 0.1) - 6.0) < 0.1, "free band: +6 dB bell at 1 kHz gives %+.2f dB", gainToDb(pk / 0.1));
        bs.band[2].on = false; b.set(bs);
        const Stereo o2 = run(b, t);
        double mx = 0.0; for (int i = n / 2; i < n; ++i) mx = std::max(mx, (double)std::fabs(o2.L[i] - t.L[i - b.latency()]));
        CHECK(mx < 1e-6, "free band off: transparent again (diff %.2g)", mx);
    }

    // ---- the analysis as text
    {
        const std::string t = serializeAnalysis(a);
        Analysis b;
        const bool ok = parseAnalysis(t.c_str(), b);
        double md = 0.0;
        for (int i = 0; i < kBands; ++i) md = std::max(md, (double)std::fabs(b.mid[i] - a.mid[i]) + std::fabs(b.side[i] - a.side[i]));
        CHECK(ok && b.valid && std::fabs(b.lufs - a.lufs) < 0.001 && md < 0.011 && std::fabs(b.q[5] - a.q[5]) < 0.006,
              "text round trip (%zu chars)", t.size());
        Analysis c;
        const bool bad1 = parseAnalysis("pumpmaster1;sec=3;lufs=-14", c);
        const bool bad2 = parseAnalysis("hello", c);
        std::string cut = t.substr(0, t.size() / 2);
        const bool bad3 = parseAnalysis(cut.c_str(), c);
        CHECK(!bad1 && !bad2 && !bad3 && !c.valid, "incomplete or foreign text is rejected");
        CHECK(serializeAnalysis(Analysis()).empty(), "no analysis: empty text");
        // the plugin's path: an analysis loaded through `incoming` reaches the plan at the next block
        Engine l; l.prepare(sr);
        l.incoming.store(b); l.incomingSerial.fetch_add(1);
        float x[64] = {}, y[64] = {};
        l.process(x, y, 64);
        Analysis pub;
        CHECK(l.plan().valid && l.published.load(pub) && pub.valid && std::fabs(pub.lufs - a.lufs) < 0.001, "loaded analysis in use and published");
    }

    // ---- LEARN through process(): start, play, finish
    {
        Engine l; l.prepare(sr);
        l.learnCmd.store(1);
        run(l, mix);
        l.learnCmd.store(2);
        float x[64] = {}, y[64] = {};
        l.process(x, y, 64);
        CHECK(l.hasAnalysis() && std::fabs(l.analysis().lufs - a.lufs) < 0.05 && !l.uiLearning.load(), "LEARN while playing: %.2f LUFS", l.analysis().lufs);
        // LEARN pressed with the song stopped: silence first doesn't start the clock or change the result
        {
            Engine w; w.prepare(sr);
            w.learnCmd.store(1);
            Stereo pre; pre.L.assign((size_t)sr * 2, 0.0f); pre.R = pre.L;
            run(w, pre);
            const bool waiting = w.uiLearnWaiting.load();
            run(w, mix);
            w.learnCmd.store(2);
            float x2[64] = {}, y2[64] = {};
            w.process(x2, y2, 64);
            CHECK(waiting && !w.uiLearnWaiting.load() && std::fabs(w.analysis().seconds - mix.L.size() / sr) < 0.05
                  && std::fabs(w.analysis().lufs - a.lufs) < 0.05,
                  "2 s of silence before the song: LEARN waits for it (%.2f s learned, %.2f LUFS)", w.analysis().seconds, w.analysis().lufs);
        }
        // a learn on silence keeps the old analysis
        l.learnCmd.store(1);
        Stereo quiet; quiet.L.assign((size_t)sr * 3, 0.0f); quiet.R = quiet.L;
        run(l, quiet);
        l.learnCmd.store(2);
        l.process(x, y, 64);
        CHECK(l.hasAnalysis() && std::fabs(l.analysis().lufs - a.lufs) < 0.05, "learning silence keeps the previous analysis");
    }

    // ---- stage switches and jumps: no clicks, always finite
    {
        Engine j; j.prepare(sr); j.setAnalysis(a);
        Stereo padded = mix;   // plus the chain's latency of silence, so every sample of the song comes out
        padded.L.resize(padded.L.size() + (size_t)j.latency() + 480, 0.0f); padded.R.resize(padded.L.size(), 0.0f);
        Stereo o = padded;
        std::mt19937 rng(3); std::uniform_real_distribution<float> u(0, 1);
        const int blk = 480;
        double maxStep = 0.0, refStep = 0.0;
        float pl = 0, pr = 0;
        bool finite = true;
        for (size_t off = 0; off + blk <= o.L.size(); off += blk)
        {
            if ((off / blk) % 20 == 0)
            {
                Settings s;
                s.toneOn = u(rng) < 0.5f; s.dynOn = u(rng) < 0.5f; s.stereoOn = u(rng) < 0.5f; s.loudOn = u(rng) < 0.7f;
                s.intensity = 100 * u(rng); s.style = (int)(u(rng) * 4); s.toneAmt = 200 * u(rng);
                s.compare = u(rng) < 0.2f; s.target = -20 + 14 * u(rng); s.loudMode = u(rng) < 0.5f ? kGentle : kToTarget;
                j.set(s);
            }
            j.process(o.L.data() + off, o.R.data() + off, blk);
            for (int i = 0; i < blk; ++i)
            {
                const float l = o.L[off + i], r = o.R[off + i];
                finite = finite && std::isfinite(l) && std::isfinite(r);
                const double st = std::max(std::fabs(l - pl), std::fabs(r - pr));
                maxStep = std::max(maxStep, st);
                pl = l; pr = r;
            }
        }
        // the reference: the loudest these settings can make it, held steady (target -6, everything at 100 %, each style)
        for (int style = 0; style < kNumStyles; ++style)
        {
            Engine ref; ref.prepare(sr);
            Settings s; s.target = -6.0f; s.intensity = 100.0f; s.toneAmt = 200.0f; s.loudMode = kToTarget; s.style = style;
            // the analysis and the loudest settings arrive as the song reaches the chain (after the latency, which
            // is silence at the output): the gains start from their rest values and glide up under the music
            const size_t lat0 = (size_t)ref.latency();
            Stereo head, tail;
            head.L.assign(padded.L.begin(), padded.L.begin() + (long)lat0); head.R.assign(padded.R.begin(), padded.R.begin() + (long)lat0);
            tail.L.assign(padded.L.begin() + (long)lat0, padded.L.end()); tail.R.assign(padded.R.begin() + (long)lat0, padded.R.end());
            run(ref, head);
            ref.setAnalysis(a); ref.set(s);
            const Stereo o2 = run(ref, tail);
            float ql = 0, qr = 0;
            for (size_t i = 0; i < o2.L.size(); ++i) { refStep = std::max(refStep, (double)std::max(std::fabs(o2.L[i] - ql), std::fabs(o2.R[i] - qr))); ql = o2.L[i]; qr = o2.R[i]; }
        }
        CHECK(finite && maxStep < 1.3 * refStep, "random settings every 200 ms: finite, largest step %.3f (steady at the loudest settings %.3f)", maxStep, refStep);
    }

    // ---- LOW LATENCY (a host's real-time mode): off changes nothing; on drops RESONANCE's STFT (when it is not latched in) and
    //      most of the limiter's lookahead, the path never moves with set(), and no sample passes the ceiling on loud material
    {
        Settings ls; ls.loudMode = kToTarget; ls.target = -6.0f; ls.intensity = 100.0f;
        const Stereo loud = scaled(mix2, 4.0f);   // +12 dB: peaks far over full scale
        auto render = [&](int mode, bool resOn) {   // 0 never called, 1 setLowLatency(false) only, 2 on then off, 3 on, 4 on with RESONANCE kept
            Engine x; x.prepare(sr);
            if (mode == 1) x.setLowLatency(false, false);
            if (mode == 2) { x.setLowLatency(true, false); x.setLowLatency(false, false); }
            if (mode == 3) x.setLowLatency(true, false);
            if (mode == 4) x.setLowLatency(true, true);
            Settings t = ls; t.resOn = resOn; x.set(t);
            x.learnBuffer(loud.L.data(), loud.R.data(), (int)loud.L.size());
            Stereo o = run(x, loud);
            return std::make_pair(x.latency(), o);
        };
        const auto ref = render(0, false), off1 = render(1, false), off2 = render(2, false), on = render(3, false), onRes = render(4, true), onResLate = render(3, true);
        auto same = [](const Stereo& a, const Stereo& b) { return a.L.size() == b.L.size() && std::memcmp(a.L.data(), b.L.data(), a.L.size() * 4) == 0 && std::memcmp(a.R.data(), b.R.data(), a.R.size() * 4) == 0; };
        CHECK(same(ref.second, off1.second) && off1.first == ref.first, "low latency off (never switched on): bit-identical output, latency %d", off1.first);
        CHECK(same(ref.second, off2.second) && off2.first == ref.first, "low latency on then off before the first block: bit-identical output");
        const int calmLat = calm::fftSizeFor(2, sr);
        limit::Engine l5, l1;
        for (auto* l : { &l5, &l1 }) { l->setStyle(limit::kDynamic); l->setOversampling(1); l->setTruePeak(true); l->setDC(false); }
        l5.setLookahead(5.0f); l1.setLookahead(Engine::kLowLatLookMs); l5.prepare(sr, Engine::kMaxChunk); l1.prepare(sr, Engine::kMaxChunk);
        const int expect = ref.first - calmLat - (l5.latency() - l1.latency());
        CHECK(on.first == expect && on.first < 200, "low latency on: %d samples (%.1f ms; off: %d), RESONANCE's %d and %d of the limiter's lookahead gone",
              on.first, on.first * 1000.0 / sr, ref.first, calmLat, l5.latency() - l1.latency());
        CHECK(onRes.first == expect + calmLat, "low latency with RESONANCE latched in: %d samples (its STFT stays)", onRes.first);
        CHECK(onResLate.first == on.first, "RESONANCE switched on after the path was latched without it: the latency stays %d (set() never moves it)", onResLate.first);
        auto peak = [](const Stereo& o, size_t from) { double m = 0.0; for (size_t i = from; i < o.L.size(); ++i) m = std::max(m, (double)std::max(std::fabs(o.L[i]), std::fabs(o.R[i]))); return m; };
        const double ceil = dbToGain(ls.ceiling);
        const double pkOn = peak(on.second, 0), pkRes = peak(onRes.second, 0), pkRef = peak(ref.second, 0);
        CHECK(pkOn <= ceil * (1.0 + 1e-6) && pkOn <= 1.0, "low latency, +12 dB input: sample peak %.4f (ceiling %.4f, full latency %.4f)", pkOn, ceil, pkRef);
        CHECK(pkRes <= ceil * (1.0 + 1e-6), "low latency with RESONANCE, +12 dB input: sample peak %.4f", pkRes);
        // at the defaults on the test mix the master sounds nearly the same: loudness within 0.4 dB (1 ms of lookahead lets the limiter
        // reduce a little less: +0.28 dB on the test mix, measured; 2 ms would give +0.19), the same true-peak ceiling
        {
            Engine a0, a1; a0.prepare(sr); a1.prepare(sr); a1.setLowLatency(true, false);
            for (Engine* x : { &a0, &a1 }) x->learnBuffer(mix.L.data(), mix.R.data(), (int)mix.L.size());
            const Stereo o0 = run(a0, mix2), o1 = run(a1, mix2);
            const Loud lo = measure(o1, sr, mix.L.size()), lr = measure(o0, sr, mix.L.size());
            CHECK(std::fabs(lo.I - lr.I) < 0.4 && lo.tp < lr.tp + 0.3 && peak(o1, 0) <= 1.0, "low latency at the defaults: %.2f LUFS (full latency %.2f), true peak %.2f dBTP (%.2f)", lo.I, lr.I, lo.tp, lr.tp);
        }
        // prepared again while latched: the mode is kept, and maxLatency (what PluginMaster sizes its bypass delay for) is still the full chain's
        { Engine q; q.prepare(sr); q.setLowLatency(true, false); q.prepare(sr);
          CHECK(q.latency() == on.first && q.maxLatency() == ref.first, "prepare() while latched keeps %d samples; maxLatency %d (the full chain: the bypass fits when it is switched off)", q.latency(), q.maxLatency()); }
        // before LEARN the chain is the delayed input, exactly, at the new latency too
        Engine z; z.prepare(sr); z.setLowLatency(true, false);
        const Stereo oz = run(z, mix);
        CHECK(nullDiff(mix, oz, z.latency()) == 0.0, "low latency, no analysis: the input delayed by %d samples, exactly", z.latency());
    }

    // ---- other rates
    for (double rate : { 44100.0, 96000.0 })
    {
        Engine r; r.prepare(rate); Settings ts; ts.loudMode = kToTarget; r.set(ts);
        r.learnBuffer(mix.L.data(), mix.R.data(), (int)mix.L.size());   // (the mix played at another rate: a different song, fine)
        const Stereo o = run(r, mix2);
        const Loud lo = measure(o, rate, mix.L.size());
        CHECK(r.hasAnalysis() && std::fabs(lo.I - ts.target) < 1.0 && maxAbsCurve(r) < 6.0, "%.1f kHz: output %.2f LUFS, tone within %.2f dB",
              rate / 1000.0, lo.I, maxAbsCurve(r));
    }

    printf(fails ? "MASTER: %d FAILED\n" : "MASTER: all passed\n", fails);
    return fails ? 1 : 0;
}
