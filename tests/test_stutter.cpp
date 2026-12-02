// pump STUTTER: nothing playing = the input exactly; a held repeat plays its first slice again, sample for sample;
// a held reverse plays the past backwards; gate silences the closed part of each step; half speed halves the pitch;
// a tape stop runs down to silence; auto moves start exactly on the interval grid of the song position, at about
// the chance asked for; renders repeat; random settings, held moves and block sizes stay finite and bounded.
// patterns start their moves on their steps (with a step's own grid and transposition) and survive being saved as text.
// 44.1, 48 and 96 kHz. Also prints CPU per second of audio.
#include "TestMix.hpp"
#include "../plugins/stutter/StutterEngine.hpp"
#include <chrono>
#include <cstdio>
#include <random>

using namespace pump;
using namespace pump::stutter;
static int fails = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++fails; printf("  FAIL: "); } else printf("  ok: "); printf(__VA_ARGS__); printf("\n"); } while (0)

static std::vector<float> loadMix(const char* path)
{
    std::vector<float> v;
    if (FILE* f = std::fopen(path, "rb")) { std::fseek(f, 0, SEEK_END); v.resize((size_t)std::ftell(f) / 4); std::fseek(f, 0, SEEK_SET); if (std::fread(v.data(), 4, v.size(), f) != v.size()) v.clear(); std::fclose(f); }
    return v;
}
static Settings manual() { Settings s; s.trigger = kManual; s.chance = 0; return s; }
// runs with a move held from sample `from` to `to` (blocks split there), transport stopped (free clock)
static void runHeld(Engine& e, std::vector<float>& L, std::vector<float>& R, int move, int from, int to, int block = 256)
{
    const int n = (int)L.size();
    int i = 0;
    while (i < n)
    {
        int end = std::min(n, i + block);
        if (i < from && end > from) end = from;
        if (i < to && end > to) end = to;
        e.setHeld(i >= from && i < to ? move : -1);
        e.process(L.data() + i, R.data() + i, end - i);
        i = end;
    }
}


// ---------------------------------------------------------------------------------------------------------------
// Click study: objective discontinuity measurement at the start of a move, inside it (every repeat seam) and at its
// end. A click = energy above 8 kHz (4th-order high-pass) well beyond what the dry signal itself has, plus a sample
// step well beyond the dry signal's own slope. Signals are the worst cases: sustained sines, a pad, synthetic
// drums, and the shared test mix.
struct Sig { std::vector<float> L, R; };
static Sig makeSig(int kind, double sr, int n)
{
    Sig s; s.L.assign((size_t)n, 0.0f); s.R = s.L;
    std::mt19937 rg(7); std::uniform_real_distribution<double> u(-1.0, 1.0);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr; double l = 0, r = 0;
        if (kind == 0) l = r = 0.5 * std::sin(kTwoPi * 1000.0 * t);
        else if (kind == 1) l = r = 0.6 * std::sin(kTwoPi * 110.0 * t + 0.3);
        else
        {
            // pad: detuned sines with a slow swell (+ drums for kind 3)
            const double fr[] = { 110.0, 164.9, 220.4, 277.3, 330.1, 441.0 };
            for (int k = 0; k < 6; ++k) { l += 0.1 * std::sin(kTwoPi * fr[k] * t + k); r += 0.1 * std::sin(kTwoPi * fr[k] * 1.003 * t + 2 * k); }
            if (kind == 3)
            {
                const double beat = std::fmod(t, 0.5), eighth = std::fmod(t, 0.25);
                const double kick = std::exp(-beat * 12.0) * std::sin(kTwoPi * (50.0 * beat + 10.0 * (1.0 - std::exp(-beat * 30.0)) / 30.0 * 30.0) );
                const double hat = std::exp(-eighth * 60.0) * u(rg);
                l += 0.6 * kick + 0.15 * hat; r += 0.6 * kick + 0.15 * hat;
            }
        }
        const double fi = std::min(1.0, t / 0.08), fg = 0.5 - 0.5 * std::cos(kPi * fi);   // fade in (a smooth start: a move may read back to before it)
        s.L[(size_t)i] = (float)(l * fg); s.R[(size_t)i] = (float)(r * fg);
    }
    return s;
}
// the >8 kHz band of x over [from, to) (zero elsewhere); the filters run in from 400 samples earlier
static std::vector<double> hp8k(const std::vector<float>& x, double sr, int from = 0, int to = 1 << 30)
{
    fx::Svf a, b; a.set(std::min(8000.0, 0.45 * sr), 0.7071, sr); b.set(std::min(8000.0, 0.45 * sr), 0.7071, sr);
    std::vector<double> y(x.size(), 0.0);
    to = std::min(to, (int)x.size());
    for (int i = std::max(0, from - 400); i < to; ++i) { const double v = b.highpass(a.highpass((double)x[(size_t)i])); if (i >= from) y[(size_t)i] = v; }
    return y;
}
struct Worst { double hf = 0, step = 0; };   // peak of the >8 kHz band, and the largest sample step
static Worst windowWorst(const std::vector<double>& h, const std::vector<float>& x, int a, int b)
{
    Worst w; a = std::max(a, 1); b = std::min(b, (int)x.size());
    for (int i = a; i < b; ++i) { w.hf = std::max(w.hf, std::fabs(h[(size_t)i])); w.step = std::max(w.step, (double)std::fabs(x[(size_t)i] - x[(size_t)i - 1])); }
    return w;
}
struct Stat { double hf[3] = { 0, 0, 0 }, step[3] = { 0, 0, 0 }, abs[3] = { 0, 0, 0 }; char where[3][96] = { "", "", "" }, wstep[3][96] = { "", "", "" }; };   // start, body, end
// one held run; windows: start [from-1, +6 ms), body, end [to-1, +fade+8 ms)
static void heldRun(Engine& e, const Sig& in, int move, int from, int to, int block, double sr, Stat& st, const std::vector<double>& hIn, const Worst& dry, const char* tag, std::vector<float>* outL = nullptr)
{
    Sig o = in;
    runHeld(e, o.L, o.R, move, from, to, block);
    const std::vector<double> h = hp8k(o.L, sr, from - 8, to + (int)(0.011 * sr) + 8);
    const int w6 = (int)(0.006 * sr), wE = (int)(0.011 * sr);
    const int a[3] = { from - 1, from + w6, to - 1 }, b[3] = { from + w6, to - 1, to + wE };
    for (int k = 0; k < 3; ++k)
    {
        const Worst w = windowWorst(h, o.L, a[k], b[k]);
        const double hr = w.hf / std::max(dry.hf, 1e-3), sr_ = w.step / std::max(dry.step, 1e-3);
        if (hr > st.hf[k]) { st.hf[k] = hr; std::snprintf(st.where[k], sizeof st.where[k], "%s", tag); }
        if (sr_ > st.step[k]) { st.step[k] = sr_; std::snprintf(st.wstep[k], sizeof st.wstep[k], "%s", tag); } st.abs[k] = std::max(st.abs[k], w.hf);
    }
    (void)hIn;
    if (outL) *outL = o.L;
}
static double db(double x) { return 20.0 * std::log10(std::max(x, 1e-9)); }

static double clickStudy(bool print)
{
    double worstStart = 0, worstBody = 0, worstEnd = 0;
    Stat all[kNumMoves];
    const double rates[] = { 44100.0, 48000.0, 96000.0 };
    const double tempos[] = { 70.0, 120.0, 174.0 };
    const int grids[] = { kNote32, kNote16, kNote8 };
    const int blocks[] = { 1, 37, 4096 };
    for (double sr : rates)
    {
        const int n = (int)(sr * 2.5);
        for (int kind = 0; kind < 4; ++kind)
        {
            Sig in = makeSig(kind, sr, n);
            const std::vector<double> hIn = hp8k(in.L, sr);
            Worst dry = windowWorst(hIn, in.L, (int)(0.2 * sr), n);   // the loudest natural step / HF of the dry signal
            for (int move = 0; move < kNumMoves; ++move)
                for (double bpm : tempos)
                    for (int grid : grids)
                        for (int block : blocks)
                            for (int off = 0; off < 2; ++off)
                            {
                                if (sr != 48000.0 && (grid != kNote16 || off || block == 37)) continue;   // trim the matrix
                                if (kind == 2 && (grid == kNote32 || block == 1)) continue;
                                Settings s = manual(); s.grid = grid; s.tape = 100;
                                Engine e; e.setSettings(s); e.prepare(sr, 512);
                                Transport t; t.bpm = bpm; t.playing = false; t.valid = false; e.setTransport(t);
                                const double slice = noteQuarters(grid) / (bpm / 60.0 / sr);
                                const int from = (int)(0.8 * sr) + (off ? 37 : 0) - (off ? 0 : (int)(0.8 * sr) % block);   // 0: block boundary, 1: mid block
                                const int to = from + (int)std::min(std::max(6 * slice, 0.25 * sr), 0.7 * sr);
                                char tag[96]; std::snprintf(tag, sizeof tag, "k%d %.0fHz %.0fbpm g%d blk%d off%d", kind, sr, bpm, grid, block, off);
                                heldRun(e, in, move, from, std::min(to, n - (int)(0.05 * sr)), block, sr, all[move], hIn, dry, tag);
                            }
        }
    }
    if (print) printf("  click study, held moves (MIDI / pads), worst over signals, rates, tempos, grids, blocks, offsets;\n  peak >8 kHz energy above the dry signal's own (dB; floor -60 dBFS) | largest sample step vs the dry signal's own (x)\n");
    for (int m = 0; m < kNumMoves; ++m)
    {
        if (print) printf("    %-10s start %+6.1f dB %6.1fx | body %+6.1f dB %6.1fx | end %+6.1f dB %6.1fx   [worst start: %s | body step: %s]\n", kMoveNames[m],
                          db(all[m].hf[0]), all[m].step[0], db(all[m].hf[1]), all[m].step[1], db(all[m].hf[2]), all[m].step[2], all[m].where[0], all[m].wstep[1]);
        worstStart = std::max(worstStart, all[m].hf[0]); worstBody = std::max(worstBody, all[m].hf[1]); worstEnd = std::max(worstEnd, all[m].hf[2]);
    }
    return std::max(worstStart, std::max(worstBody, worstEnd));
}

// auto (chance) and pattern triggers with the transport starting mid-bar, every move on its own, blocks of 1..4096:
// the output must not depend on the block size, and no click may stand out of the dry signal's own energy
static char worstTag[96];
static void autoStudy(double sr, bool pattern, double& worstDb, double& blockDiff)
{
    worstDb = -200.0; blockDiff = 0.0;
    const int n = (int)(sr * 3.0);
    for (int kind : { 1, 3 })
    {
        const Sig in = makeSig(kind, sr, n);
        const std::vector<double> hIn = hp8k(in.L, sr);
        const Worst dry = windowWorst(hIn, in.L, (int)(0.2 * sr), n);
        for (int move = 0; move < kNumMoves; ++move)
            for (double bpm : { 90.0, 140.0 })
            {
                std::vector<float> ref;
                for (int block : { 1, 64, 333, 4096 })
                {
                    Settings s; s.trigger = kAuto; s.interval = kNote8; s.length = kNote8; s.grid = kNote16; s.chance = 100;
                    for (bool& u : s.use) u = false;
                    s.use[move] = true;
                    s.patternOn = pattern; s.patternSel = 1;
                    Engine e; e.setSettings(s); e.prepare(sr, 512);
                    Sig o = in;
                    const double qps = bpm / 60.0 / sr;
                    for (int i = 0; i < n; i += block)
                    {
                        Transport t; t.bpm = bpm; t.ppq = 0.37 + i * qps; t.playing = true; t.valid = true;   // starts mid-quarter
                        e.setTransport(t);
                        e.process(o.L.data() + i, o.R.data() + i, std::min(block, n - i));
                    }
                    if (block == 1) ref = o.L;
                    else for (int i = 0; i < n; ++i) blockDiff = std::max(blockDiff, (double)std::fabs(o.L[(size_t)i] - ref[(size_t)i]));
                    if (block == 1 || block == 4096)
                    {
                        const Worst w = windowWorst(hp8k(o.L, sr), o.L, (int)(0.2 * sr), n);
                        const double d = db(w.hf / std::max(dry.hf, 1e-3));
                        if (d > worstDb) { worstDb = d; std::snprintf(worstTag, sizeof worstTag, "%s kind %d bpm %.0f block %d", kMoveNames[move], kind, bpm, block); }
                    }
                }
            }
    }
}

int main()
{
    {
        const double w = clickStudy(true);
        printf("  worst %.1f dB over dry\n", db(w));
        CHECK(db(w) < 20.0, "held moves (MIDI / pads): no click above +20 dB over the dry signal at a start, a seam or an end (worst %+.1f dB)", db(w));
        for (bool pat : { false, true })
            for (double sr : { 44100.0, 48000.0 })
            {
                double wdb, bd;
                autoStudy(sr, pat, wdb, bd);
                printf("  %s triggers, %.0f Hz, transport from mid-quarter, blocks 1/64/333/4096: worst %+.1f dB over dry (%s), block-size difference %.2g\n", pat ? "pattern" : "chance", sr, wdb, worstTag, bd);
                CHECK(wdb < 20.0 && bd < 1e-4, "%s triggers: no click above +20 dB over dry, and blocks of any size render the same", pat ? "pattern" : "chance");
            }
    }

    const std::vector<float> mix = loadMix(pump_test_mix());
    if (mix.empty()) { printf("no test mix\n"); return 1; }
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        printf("== %.0f Hz\n", sr);
        const int n = (int)(sr * 3.0);
        std::vector<float> L0((size_t)n), R0((size_t)n);
        for (int i = 0; i < n; ++i) { L0[(size_t)i] = mix[(size_t)(2 * i)]; R0[(size_t)i] = mix[(size_t)(2 * i + 1)]; }
        const int fade = (int)(0.003 * sr), edge = (int)(0.001 * sr) + 2, xf = (int)(0.002 * sr) + 3;   // xf: the crossfade at a repeat's end
        // ---- nothing playing: exactly the input
        {
            Engine e; e.setSettings(manual()); e.prepare(sr, 512);
            std::vector<float> L = L0, R = R0;
            runHeld(e, L, R, -1, 0, 0, 333);
            double err = 0; for (int i = 0; i < n; ++i) err = std::max(err, (double)std::fabs(L[(size_t)i] - L0[(size_t)i]) + std::fabs(R[(size_t)i] - R0[(size_t)i]));
            CHECK(err == 0.0, "no move: output = input exactly (max error %.2g)", err);
        }
        const double qps = 120.0 / 60.0 / sr;
        const int slice = (int)std::lround(noteQuarters(kNote8) / qps);
        const int t0 = (int)(sr * 1.0);
        // ---- held repeat: every repeat is the first slice again
        {
            Settings s = manual(); s.grid = kNote8;
            Engine e; e.setSettings(s); e.prepare(sr, 512);
            std::vector<float> L = L0, R = R0;
            runHeld(e, L, R, kRepeat, t0, t0 + 4 * slice);
            double err = 0;
            for (int k = 1; k < 4; ++k)
                for (int j = 0; j < slice - xf; ++j)
                    err = std::max(err, (double)std::fabs(L[(size_t)(t0 + k * slice + j)] - L0[(size_t)(t0 + j)]));
            double err0 = 0; for (int j = fade; j < slice - xf; ++j) err0 = std::max(err0, (double)std::fabs(L[(size_t)(t0 + j)] - L0[(size_t)(t0 + j)]));
            CHECK(err < 1e-6 && err0 < 1e-6, "held repeat (1/8): repeats 2-4 = slice 1 (max error %.2g), slice 1 = live (%.2g)", err, err0);
            // after release (and its fade) the live signal is back
            double errAfter = 0; for (int i = t0 + 4 * slice + fade + 64; i < n; ++i) errAfter = std::max(errAfter, (double)std::fabs(L[(size_t)i] - L0[(size_t)i]));
            CHECK(errAfter < 1e-6, "after release: live again (max error %.2g)", errAfter);
        }
        // ---- held reverse: the past, backwards
        {
            Engine e; e.setSettings(manual()); e.prepare(sr, 512);
            std::vector<float> L = L0, R = R0;
            runHeld(e, L, R, kReverse, t0, t0 + slice);
            double err = 0; for (int j = fade; j < slice; ++j) err = std::max(err, (double)std::fabs(L[(size_t)(t0 + j)] - L0[(size_t)(t0 - 1 - j)]));
            CHECK(err < 1e-6, "held reverse: plays what came before backwards (max error %.2g)", err);
        }
        // ---- gate: silent in the closed part of every step
        {
            Settings s = manual(); s.grid = kNote16; s.gate = 50;
            Engine e; e.setSettings(s); e.prepare(sr, 512);
            std::vector<float> L = L0, R = R0;
            const double step = noteQuarters(kNote16) / qps;   // (fractional at 44.1 kHz)
            runHeld(e, L, R, kGateMove, t0, t0 + (int)(8 * step));
            double closed = 0;
            for (int k = 0; k < 8; ++k)
                for (int i = t0 + (int)std::ceil(k * step + 0.5 * step) + edge; i < t0 + (int)std::floor((k + 1) * step) - 1; ++i)
                    closed = std::max(closed, (double)std::fabs(L[(size_t)i]));
            CHECK(closed < 1e-6, "gate 50%%: the closed half of each 1/16 is silent (peak %.2g)", closed);
        }
        if (sr != 48000.0) continue;
        // ---- half speed: a sine an octave down
        {
            Engine e; e.setSettings(manual()); e.prepare(sr, 512);
            std::vector<float> L((size_t)n), R((size_t)n);
            for (int i = 0; i < n; ++i) L[(size_t)i] = R[(size_t)i] = (float)(0.5 * std::sin(kTwoPi * 880.0 * i / sr));
            runHeld(e, L, R, kHalf, t0, n);
            int cross = 0; for (int i = t0 + 4800; i < t0 + 4800 + 24000; ++i) if (L[(size_t)(i - 1)] < 0 && L[(size_t)i] >= 0) ++cross;
            CHECK(std::abs(cross - 220) <= 2, "half speed: 880 Hz plays at %d Hz", cross * 2);
        }
        // ---- tape stop: runs down to silence by the end of its time
        {
            Settings s = manual(); s.tape = 50;
            Engine e; e.setSettings(s); e.prepare(sr, 512);
            std::vector<float> L = L0, R = R0;
            runHeld(e, L, R, kTapeStop, t0, n);   // held: 2 s of tape time x 50 % = 1 s to stop
            double late = 0; for (int i = t0 + (int)sr + 10; i < t0 + (int)(1.5 * sr); ++i) late = std::max(late, (double)std::fabs(L[(size_t)i]));
            CHECK(late < 1e-6, "tape stop (50%% of 2 s): silent once stopped (peak %.2g)", late);
        }
        // ---- auto: moves start on the song's quarter-note grid
        {
            Settings s; s.trigger = kAuto; s.interval = kNote4; s.length = kNote16; s.chance = 100;
            for (bool& u : s.use) u = false;
            s.use[kRepeat] = true;
            Engine e; e.setSettings(s); e.prepare(sr, 512);
            const int q = (int)(sr * 0.5);   // a quarter at 120 BPM
            int starts = 0, offGrid = 0, last = -1;
            float x[1], y[1];
            for (int i = 0; i < 4 * q; ++i)
            {
                Transport t; t.bpm = 120; t.ppq = (i + 0.25 * q) / (double)q; t.playing = true; t.valid = true;   // the song starts mid-quarter
                e.setTransport(t);
                x[0] = y[0] = 0.1f;
                e.process(x, y, 1);
                const int m = e.moveNow();
                if (m >= 0 && last < 0) { ++starts; if ((i + q / 4) % q != 0) ++offGrid; }
                last = m;
            }
            CHECK(starts >= 3 && offGrid == 0, "auto, chance 100%% every 1/4: %d moves, all on the quarter grid (%d off)", starts, offGrid);
            s.chance = 50; s.interval = kNote16;
            Engine e2; e2.setSettings(s); e2.prepare(sr, 512);
            std::vector<float> L((size_t)(sr * 20), 0.1f), R = L;
            int moves = 0, prev = -1;
            for (size_t off = 0; off < L.size(); off += 64)
            {
                e2.process(L.data() + off, R.data() + off, 64);
                const int m = e2.moveNow();
                if (m >= 0 && prev < 0) ++moves;
                prev = m;
            }
            // 20 s at 120 BPM = 160 sixteenths; a move lasts one 1/16, so a new one can start at the next boundary
            // only after the last one has faded: about every other boundary at most
            CHECK(moves > 25 && moves < 110, "auto, chance 50%% every 1/16 over 20 s: %d moves", moves);
        }
        // ---- determinism and stress
        {
            Settings s; s.chance = 80; s.interval = kNote8; s.variation = 100; for (bool& u : s.use) u = true;
            std::vector<float> a = L0, ar = R0, b = L0, br = R0;
            { Engine e; e.setSettings(s); e.prepare(sr, 512); runHeld(e, a, ar, -1, 0, 0, 256); }
            { Engine e; e.setSettings(s); e.prepare(sr, 512); runHeld(e, b, br, -1, 0, 0, 256); }
            double diff = 0; for (int i = 0; i < n; ++i) diff = std::max(diff, (double)std::fabs(a[(size_t)i] - b[(size_t)i]));
            CHECK(diff == 0.0, "auto with full variation renders identically twice (max diff %.2g)", diff);

            std::mt19937 rng(29);
            std::uniform_real_distribution<double> u(0.0, 1.0);
            Engine e; e.setSettings(s); e.prepare(sr, 4096);
            bool finite = true; double peak = 0;
            std::vector<float> L(4096), R(4096);
            size_t pos = 0;
            for (int it = 0; it < 4000; ++it)
            {
                if (it % 7 == 0)
                {
                    s.trigger = u(rng) < 0.8 ? kAuto : kManual; s.interval = (int)(u(rng) * kNumNotes); s.length = (int)(u(rng) * kNumNotes);
                    s.grid = (int)(u(rng) * kNumNotes); s.chance = u(rng) * 100; s.gate = 5 + u(rng) * 95; s.pitch = u(rng) * 24 - 12;
                    s.decay = u(rng) * 100; s.filter = u(rng) * 200 - 100; s.variation = u(rng) * 100; s.tape = 10 + u(rng) * 90; s.mix = u(rng) * 100;
                    for (bool& x : s.use) x = u(rng) < 0.5;
                    e.setSettings(s);
                }
                Transport t; t.bpm = 40 + u(rng) * 200; t.ppq = pos / sr * 2.0; t.playing = u(rng) < 0.7; t.valid = u(rng) < 0.9;
                e.setTransport(t);
                e.setHeld(u(rng) < 0.2 ? (int)(u(rng) * kNumMoves) : -1);
                const int bs = 1 + (int)(u(rng) * 1200);
                for (int i = 0; i < bs; ++i)
                {
                    L[(size_t)i] = mix[(pos * 2) % mix.size()]; R[(size_t)i] = mix[(pos * 2 + 1) % mix.size()]; ++pos;
                    if (it == 2000 && i == 0) L[0] = 1000.0f;
                }
                e.process(L.data(), R.data(), bs);
                for (int i = 0; i < bs; ++i)
                {
                    if (!std::isfinite(L[(size_t)i]) || !std::isfinite(R[(size_t)i])) finite = false;
                    if (it > 3000) peak = std::max(peak, (double)std::max(std::fabs(L[(size_t)i]), std::fabs(R[(size_t)i])));
                }
            }
            CHECK(finite && peak < 4.0, "random settings, held moves, tempos and block sizes: finite, peak %.2f", peak);
        }
        // ---- patterns: moves start on their steps, for their lengths; a transposed step; the text round trip
        {
            Pattern p; p.length = 8;
            p.s[2].move = kRepeat; p.s[2].len = 2; p.s[2].grid = kNote16 + 1;
            p.s[6].move = kReverse; p.s[6].len = 1;
            Settings st = manual(); st.patternOn = true; st.patternSel = kUserPattern; st.patStep = kNote16;
            Engine e; e.setSettings(st); e.prepare(sr, 512); e.setUserPattern(p);
            const double stepS = noteQuarters(kNote16) / qps;
            std::vector<float> L = L0, R = R0;
            bool right = true; int seenRep = 0, seenRev = 0;
            for (int i = 0; i + 64 <= n; i += 64)
            {
                Transport t; t.bpm = 120; t.ppq = i * qps; t.playing = true; t.valid = true;
                e.setTransport(t);
                e.process(L.data() + i, R.data() + i, 64);
                const double stp = std::fmod((i + 64) / stepS, 8.0);
                const int m = e.moveNow();
                // well inside a step (away from the fades): what should be playing
                const double frac = stp - std::floor(stp);
                if (frac < 0.15 || frac > 0.85) continue;
                const int k = (int)stp;
                const int want = (k == 2 || k == 3) ? kRepeat : (k == 6 ? kReverse : -1);
                if (m != want) right = false;
                seenRep += m == kRepeat; seenRev += m == kReverse;
            }
            CHECK(right && seenRep > 0 && seenRev > 0, "a pattern: the repeat plays on steps 3-4, the reverse on step 7, nothing elsewhere");
            // a transposed repeat: an octave up from the second repeat
            std::vector<float> S((size_t)n), T((size_t)n);
            for (int i = 0; i < n; ++i) S[(size_t)i] = T[(size_t)i] = (float)(0.5 * std::sin(kTwoPi * 220.0 * i / sr));
            Pattern q; q.length = 16; q.s[0].move = kRepeat; q.s[0].len = 8; q.s[0].grid = kNote16 + 1; q.s[0].transpose = 12;
            Engine e2; e2.setSettings(st); e2.prepare(sr, 512); e2.setUserPattern(q);
            for (int i = 0; i + 64 <= n; i += 64) { Transport t; t.bpm = 120; t.ppq = i * qps; t.playing = true; t.valid = true; e2.setTransport(t); e2.process(S.data() + i, T.data() + i, 64); }
            // the third repeat (well inside): its zero crossings
            const int a0 = (int)(2.2 * stepS), a1 = (int)(2.8 * stepS);
            int zc = 0; for (int i = a0 + 1; i < a1; ++i) zc += (S[(size_t)i - 1] <= 0.0f && S[(size_t)i] > 0.0f);
            const double f = zc / ((a1 - a0) / sr);
            CHECK(std::fabs(f - 440.0) < 40.0, "a step transposed +12: its later repeats play at about %.0f Hz (a 220 Hz input)", f);
            Pattern r = factoryPattern(8); r.length = 13; r.s[12].move = kGlitch; r.s[12].len = 3; r.s[12].grid = 4; r.s[12].transpose = -5;
            const Pattern back = patternFromText(patternToText(r).c_str());
            bool same = back.length == r.length;
            for (int i = 0; i < kMaxSteps; ++i) same = same && back.s[i].move == r.s[i].move && back.s[i].len == r.s[i].len && back.s[i].grid == r.s[i].grid && back.s[i].transpose == r.s[i].transpose;
            CHECK(same, "a pattern survives being saved as text");
        }
        // ---- CPU (glitch with full variation, the busiest)
        {
            Settings s; s.chance = 100; s.interval = kNote8; s.length = kNote8; s.variation = 100; for (bool& x : s.use) x = false; s.use[kGlitch] = true;
            Engine e; e.setSettings(s); e.prepare(sr, 512);
            std::vector<float> L = L0, R = R0;
            const auto t0c = std::chrono::steady_clock::now();
            runHeld(e, L, R, -1, 0, 0, 512);
            const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0c).count();
            printf("  cpu: glitching all the time: %.1f %% of one core\n", 100.0 * secs / 3.0);
        }
    }
    if (fails) { printf("%d failure(s)\n", fails); return 1; }
    printf("all passed\n");
    return 0;
}
