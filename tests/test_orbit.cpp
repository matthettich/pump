// pump ORBIT: the stored calibration matches a fresh one; every system is alive (moving, not stuck on a fixed point)
// at every CHAOS step; a periodic orbit plays at the note's pitch (Rossler, Lorenz, Duffing); Rossler doubles its
// period as CHAOS rises (a strong subharmonic appears); SYNC 100 makes every period the same and free chaos doesn't;
// WIDTH makes the channels differ; the voice frees itself after the release; random settings stay finite. CPU.
#include "../plugins/orbit/OrbitEngine.hpp"
#include <chrono>
#include <cstdio>
#include <random>
#include <vector>

using namespace pump;
using namespace pump::orbit;
static int fails = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++fails; printf("  FAIL: "); } else printf("  ok: "); printf(__VA_ARGS__); printf("\n"); } while (0)
static const double kSr = 48000.0;

static void play(Engine& e, int note, int n, std::vector<float>& L, std::vector<float>& R, int offAt = -1)
{
    L.assign((size_t)n + 256, 0.0f); R.assign((size_t)n + 256, 0.0f);
    synth::Midi on { 0, 0x90, (uint8_t)note, 127 }, off { 0, 0x80, (uint8_t)note, 0 };
    for (int o = 0; o < n; o += 256)
    {
        const synth::Midi* ev = o == 0 ? &on : (offAt >= 0 && o == (offAt / 256) * 256 ? &off : nullptr);
        e.process(L.data() + o, R.data() + o, 256, ev, ev ? 1 : 0);
    }
    L.resize((size_t)n); R.resize((size_t)n);
}
static double harm(const std::vector<float>& x, size_t a, size_t n, double f)
{
    double re = 0, im = 0;
    for (size_t i = a; i < a + n; ++i) { const double w = 0.5 - 0.5 * std::cos(kTwoPi * (i - a) / n); re += x[i] * w * std::cos(kTwoPi * f * i / kSr); im += x[i] * w * std::sin(kTwoPi * f * i / kSr); }
    return 2.0 * std::sqrt(re * re + im * im) / (0.5 * n);
}
static double peakHz(const std::vector<float>& x, size_t a, size_t n, double lo, double hi)
{
    double best = 0, bf = lo;
    for (double f = lo; f <= hi; f += 0.25) { const double h = harm(x, a, n, f); if (h > best) { best = h; bf = f; } }
    return bf;
}
// how alike one period is to the next (correlation, averaged over many periods)
static double periodLikeness(const std::vector<float>& x, size_t a, double f, int periods)
{
    const double P = kSr / f;
    double acc = 0.0;
    for (int k = 0; k < periods; ++k)
    {
        double sab = 0, saa = 0, sbb = 0;
        const size_t s0 = a + (size_t)(k * P), s1 = a + (size_t)((k + 1) * P), m = (size_t)P;
        for (size_t i = 0; i < m; ++i) { const double u = x[s0 + i], w = x[s1 + i]; sab += u * w; saa += u * u; sbb += w * w; }
        acc += sab / std::sqrt(std::max(1e-20, saa * sbb));
    }
    return acc / periods;
}
static Settings plain(int sys, double chaos, double sync)
{
    Settings s; s.system = sys; s.chaos = chaos; s.sync = sync; s.width = 0.0; s.drive = 0.0; s.cutoff = 18000.0; s.reso = 0.0; s.keytrack = 0.0;
    s.attack = 0.001; s.sustain = 1.0; s.release = 0.05; s.velocity = 0.0;
    return s;
}
static Engine* fresh(const Settings& s) { auto* e = new Engine(); e->prepare(kSr, 256); e->setSettings(s); return e; }

int main()
{
    printf("== calibration\n");
    {
        const CalTable got = freshCalTable();
        const CalTable& stored = calTable();
        double worst = 0.0;
        for (int s = 0; s < kNumSystems; ++s) for (int i = 0; i < kCalPoints; ++i)
        {
            const Cal& a = got[(size_t)s][(size_t)i]; const Cal& b = stored[(size_t)s][(size_t)i];
            worst = std::max(worst, std::fabs(a.turn - b.turn) / b.turn);
            for (int k = 0; k < 3; ++k) worst = std::max(worst, std::fabs(a.sd[k] - b.sd[k]) / std::max(1e-9, b.sd[k]));
        }
        CHECK(worst < 1e-3, "OrbitCal.inc matches a fresh calibration (worst difference %.2g)", worst);
        bool alive = true; double least = 1e9;
        for (int s = 0; s < kNumSystems; ++s) for (int i = 0; i < kCalPoints; ++i)
        {
            const Cal& c = stored[(size_t)s][(size_t)i];
            const double spread = std::max(c.sd[0], std::max(c.sd[1], s == kDuffing ? 0.0 : c.sd[2]));
            const double scale = std::fabs(c.mean[0]) + std::fabs(c.mean[1]) + std::fabs(c.mean[2]) + 1.0;
            least = std::min(least, spread / scale);
            alive = alive && spread / scale > 0.02 && std::isfinite(c.turn) && c.turn > 0.0;
        }
        CHECK(alive, "every system moves at every CHAOS step (the least spread is %.3f of its size)", least);
    }
    printf("== pitch\n");
    for (int sys : { kRossler, kLorenz, kDuffing, kScroll })
    {
        Settings s = plain(sys, 0.0, 1.0);
        Engine* e = fresh(s);
        std::vector<float> L, R;
        play(*e, 57, (int)(1.2 * kSr), L, R);
        const double f = synth::midiToHz(57);
        const double p = peakHz(L, (size_t)(0.3 * kSr), 32768, f * 0.9, f * 1.1);
        const double h1 = harm(L, (size_t)(0.3 * kSr), 32768, f), sub = harm(L, (size_t)(0.3 * kSr), 32768, f * 0.5);
        CHECK(std::fabs(p - f) < 1.0 && sub < 0.3 * h1, "%s at CHAOS 0, SYNC 100: plays %.2f Hz (%.2f), the sub-octave at %.2f of it", kSystemNames[sys], p, f, sub / h1);
        delete e;
    }
    printf("== period doubling and sync\n");
    {
        const double f = synth::midiToHz(57);
        double ratio[2];
        const double chaos[2] = { 0.0, (3.6 - 2.5) / 6.5 };   // c 2.5 (period 1) and 3.6 (period 2)
        for (int k = 0; k < 2; ++k)
        {
            Engine* e = fresh(plain(kRossler, chaos[k], 0.0));
            std::vector<float> L, R;
            play(*e, 57, (int)(1.5 * kSr), L, R);
            // period 2: a component at half the turn rate
            const double base = peakHz(L, (size_t)(0.4 * kSr), 32768, f * 0.85, f * 1.15);
            ratio[k] = harm(L, (size_t)(0.4 * kSr), 32768, base * 0.5) / harm(L, (size_t)(0.4 * kSr), 32768, base);
            delete e;
        }
        CHECK(ratio[0] < 0.05 && ratio[1] > 0.1, "Rossler: the sub-octave of the turn is %.3f of it at c 2.5, %.2f at c 3.6 (period doubled)", ratio[0], ratio[1]);
        double like[2];
        for (int k = 0; k < 2; ++k)
        {
            Engine* e = fresh(plain(kLorenz, 1.0, k ? 1.0 : 0.0));
            std::vector<float> L, R;
            play(*e, 57, (int)(1.5 * kSr), L, R);
            like[k] = periodLikeness(L, (size_t)(0.5 * kSr), f, 100);
            delete e;
        }
        CHECK(like[1] > 0.97 && like[0] < 0.8, "Lorenz in chaos: one period is like the next %.2f with SYNC 0, %.3f with SYNC 100", like[0], like[1]);
        Settings s = plain(kRossler, 0.5, 0.5); s.width = 1.0;
        Engine* e = fresh(s);
        std::vector<float> L, R;
        play(*e, 57, (int)(0.8 * kSr), L, R);
        double sab = 0, saa = 0, sbb = 0;
        for (size_t i = (size_t)(0.3 * kSr); i < L.size(); ++i) { sab += L[i] * R[i]; saa += L[i] * L[i]; sbb += R[i] * R[i]; }
        CHECK(std::fabs(sab / std::sqrt(saa * sbb)) < 0.7, "WIDTH 100: the channels hear different directions (correlation %.2f)", sab / std::sqrt(saa * sbb));
        delete e;
    }
    printf("== release\n");
    {
        Engine* e = fresh(plain(kRossler, 0.3, 0.5));
        std::vector<float> L, R;
        play(*e, 57, (int)(0.5 * kSr), L, R, (int)(0.2 * kSr));
        std::vector<float> l(256), r(256);
        for (int i = 0; i < 100; ++i) e->process(l.data(), r.data(), 256, nullptr, 0);
        CHECK(e->voicesNow() == 0, "the voice frees itself after the release (%d on)", e->voicesNow());
        delete e;
    }
    printf("== note-on clicks (cutoff fully open)\n");
    {
        // the largest sample-to-sample jump (either channel) in [a, b) of a stereo render
        auto maxJump = [](const std::vector<float>& L, const std::vector<float>& R, size_t a, size_t b) {
            double m = 0.0;
            for (size_t i = std::max<size_t>(a, 1); i < b && i < L.size(); ++i) m = std::max(m, std::max(std::fabs((double)L[i] - L[i - 1]), std::fabs((double)R[i] - R[i - 1])));
            return m;
        };
        auto render = [&](Engine& e, const std::vector<std::pair<int, synth::Midi>>& evs, int total, std::vector<float>& L, std::vector<float>& R) {
            L.assign((size_t)total, 0.0f); R.assign((size_t)total, 0.0f);
            size_t k = 0;
            for (int o = 0; o < total; o += 64)
            {
                std::vector<synth::Midi> ev;
                while (k < evs.size() && evs[k].first < o + 64) { synth::Midi m = evs[k].second; m.offset = (uint32_t)(evs[k].first - o); ev.push_back(m); ++k; }
                e.process(L.data() + o, R.data() + o, 64, ev.data(), (int)ev.size());
            }
        };
        const int ms3 = (int)(0.003 * kSr);
        double worstFresh = 0.0, worstRetrig = 0.0, worstSteal = 0.0, worstLegato = 0.0, worstDc = 0.0;
        const char* whereF = ""; const char* whereR = ""; const char* whereS = ""; const char* whereL = "";
        for (int sys = 0; sys < kNumSystems; ++sys) for (double chaos : { 0.0, 0.5, 1.0 }) for (double atk : { 0.0005, 0.004 })
        {
            Settings s; s.system = sys; s.chaos = chaos; s.cutoff = 18000.0; s.reso = 0.0; s.keytrack = 0.0; s.attack = atk; s.sustain = 1.0; s.release = 0.2; s.drive = 0.0;
            const synth::Midi on60 { 0, 0x90, 60, 110 }, on64 { 0, 0x90, 64, 110 }, off60 { 0, 0x80, 60, 0 };
            std::vector<float> L, R;
            const int t1 = (int)(0.3 * kSr);
            // a fresh voice, and a fresh voice after a note that has gone: the start never jumps more than the sustained sound does
            {
                Engine e; e.prepare(kSr, 64); e.setSettings(s);
                render(e, { { t1, on60 }, { t1 + (int)(0.4 * kSr), off60 }, { t1 + (int)(1.2 * kSr), on60 } }, t1 + (int)(1.6 * kSr), L, R);
                const double steady = maxJump(L, R, t1 + (int)(0.2 * kSr), t1 + (int)(0.4 * kSr));
                for (int at : { t1, t1 + (int)(1.2 * kSr) })
                {
                    const double r = maxJump(L, R, (size_t)at, (size_t)at + ms3) / std::max(1e-9, steady);
                    if (r > worstFresh) { worstFresh = r; whereF = kSystemNames[sys]; }
                }
            }
            // the same key struck again while it sounds (poly retrigger) and a voice stolen at full polyphony
            {
                Engine e; e.prepare(kSr, 64); Settings sp = s; sp.voices = 1; e.setSettings(sp);
                render(e, { { t1, on60 }, { t1 + (int)(0.3 * kSr), on60 } }, t1 + (int)(0.6 * kSr), L, R);
                const double steady = maxJump(L, R, t1 + (int)(0.15 * kSr), t1 + (int)(0.3 * kSr));
                const double r = maxJump(L, R, (size_t)(t1 + (int)(0.3 * kSr)), (size_t)(t1 + (int)(0.3 * kSr)) + ms3) / std::max(1e-9, steady);
                if (r > worstRetrig) { worstRetrig = r; whereR = kSystemNames[sys]; }
                // DC: the sustained sound has no offset (a mean far from zero would be a step at every note-on)
                double mean = 0, rms = 0; const size_t a0 = (size_t)(t1 + (int)(0.1 * kSr)), n0 = (size_t)(0.2 * kSr);
                for (size_t i = a0; i < a0 + n0; ++i) { mean += L[i]; rms += (double)L[i] * L[i]; }
                worstDc = std::max(worstDc, std::fabs(mean / n0) / std::max(1e-9, std::sqrt(rms / n0)));
            }
            {
                Engine e; e.prepare(kSr, 64); Settings sp = s; sp.voices = 2; e.setSettings(sp);
                const synth::Midi on67 { 0, 0x90, 67, 110 };
                render(e, { { t1, on60 }, { t1 + 2000, on64 }, { t1 + (int)(0.3 * kSr), on67 } }, t1 + (int)(0.6 * kSr), L, R);
                const double steady = maxJump(L, R, t1 + (int)(0.15 * kSr), t1 + (int)(0.3 * kSr));
                const double r = maxJump(L, R, (size_t)(t1 + (int)(0.3 * kSr)), (size_t)(t1 + (int)(0.3 * kSr)) + ms3) / std::max(1e-9, steady);
                if (r > worstSteal) { worstSteal = r; whereS = kSystemNames[sys]; }
            }
            // mono: a new note while the old one is held (no gap)
            {
                Engine e; e.prepare(kSr, 64); Settings sp = s; sp.voiceMode = 1; e.setSettings(sp);
                render(e, { { t1, on60 }, { t1 + (int)(0.3 * kSr), on64 } }, t1 + (int)(0.6 * kSr), L, R);
                const double steady = maxJump(L, R, t1 + (int)(0.15 * kSr), t1 + (int)(0.3 * kSr));
                const double r = maxJump(L, R, (size_t)(t1 + (int)(0.3 * kSr)), (size_t)(t1 + (int)(0.3 * kSr)) + ms3) / std::max(1e-9, steady);
                if (r > worstLegato) { worstLegato = r; whereL = kSystemNames[sys]; }
            }
        }
        CHECK(worstFresh < 1.5, "a fresh voice starts no harder than the sustained sound (worst %.2f x, %s)", worstFresh, whereF);
        CHECK(worstRetrig < 1.3, "a retriggered sounding voice does not jump (worst %.2f x, %s)", worstRetrig, whereR);
        CHECK(worstSteal < 1.3, "a stolen voice does not jump (worst %.2f x, %s)", worstSteal, whereS);
        CHECK(worstLegato < 1.3, "a mono retrigger does not jump (worst %.2f x, %s)", worstLegato, whereL);
        CHECK(worstDc < 0.35, "no DC offset in the sustained sound (worst mean %.2f of its rms)", worstDc);
    }
    printf("== random settings\n");
    {
        std::mt19937 rng(11);
        std::uniform_real_distribution<double> u(0.0, 1.0);
        bool finite = true; double worst = 0.0;
        for (int t = 0; t < 150; ++t)
        {
            Settings s;
            s.system = (int)(u(rng) * kNumSystems) % kNumSystems; s.chaos = u(rng); s.sync = u(rng); s.axis = u(rng); s.width = u(rng); s.drive = u(rng);
            s.cutoff = 30.0 * std::pow(600.0, u(rng)); s.reso = u(rng); s.keytrack = u(rng); s.envCut = u(rng) * 2 - 1; s.envChaos = u(rng) * 2 - 1;
            s.driftRate = 0.02 + u(rng) * 10; s.driftPitch = u(rng); s.driftCut = u(rng); s.driftChaos = u(rng);
            s.voiceMode = (int)(u(rng) * 3) % 3; s.glide = u(rng) * 300; s.octave = (int)(u(rng) * 7) - 3; s.fine = u(rng) * 200 - 100;
            Engine* e = fresh(s);
            std::vector<float> L(256), R(256);
            for (int b = 0; b < 150; ++b)
            {
                synth::Midi ev[2] = { { 0, 0x90, (uint8_t)(20 + (b * 11) % 100), 110 }, { 80, 0x80, (uint8_t)(20 + ((b + 4) * 11) % 100), 0 } };
                e->process(L.data(), R.data(), 256, ev, (b % 7) == 0 ? 2 : 0);
                for (int i = 0; i < 256; ++i) { finite = finite && std::isfinite(L[i]) && std::isfinite(R[i]); worst = std::max(worst, (double)std::fabs(L[i])); }
            }
            delete e;
        }
        CHECK(finite && worst < 10.0, "150 random patches stay finite (loudest %.2f before the limiter)", worst);
    }
    printf("== CPU\n");
    {
        Settings s; s.system = kLorenz; s.chaos = 0.8;
        Engine* e = fresh(s);
        std::vector<float> L(256), R(256);
        for (int n = 0; n < 8; ++n) { synth::Midi on { 0, 0x90, (uint8_t)(60 + n * 4), 100 }; e->process(L.data(), R.data(), 256, &on, 1); }
        const int blocks = (int)(4.0 * kSr / 256);
        const auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < blocks; ++b) e->process(L.data(), R.data(), 256, nullptr, 0);
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        CHECK(secs / 4.0 < 0.2, "8 voices: %.1f%% of one core", 100.0 * secs / 4.0);
        delete e;
    }
    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails ? 1 : 0;
}
