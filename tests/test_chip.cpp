// pump CHIP: every chip (three Nuked libraries loaded from their shared libraries, eleven ymfm chips built in) makes sound at its
// own pitch; a note-off releases; at the chip's channel limit the oldest note is stolen; the DAC models differ; every factory
// preset loads and renders; the parameters save and restore (by symbol, as the host's state does) to the same sound; random
// settings and MIDI stay finite; third_party/ is byte for byte what PINS.md says. Prints the CPU per chip and the level.
//
// The Nuked libraries are found through PUMP_CHIP_NUKED_DIR (`make tests` builds them to build/tests/nuked and sets it); when a
// library cannot be loaded its chip is reported as SKIPPED (the plugin plays it silent and says so in its window).
#include "../plugins/chip/ChipDsp.hpp"
#include "../plugins/chip/ChipParams.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <new>
#include <random>
#include <string>
#include <unistd.h>

using namespace pump;
using namespace pump::chip;
static int fails = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++fails; printf("  FAIL: "); } else printf("  ok: "); printf(__VA_ARGS__); printf("\n"); } while (0)

constexpr double SR = 48000.0;

// counts every heap allocation, so a test can show that Backend::reset() (it runs on the audio thread) makes none
static long g_allocs = 0;
void* operator new(size_t n) { ++g_allocs; if (void* p = std::malloc(n ? n : 1)) return p; throw std::bad_alloc(); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, size_t) noexcept { std::free(p); }


// the smallest Base the DSP needs: parameter values by index
struct FakeBase {
    std::vector<float> v;
    FakeBase(const ParamSpec*, uint32_t n, const std::vector<Preset>*) : v(n) { for (uint32_t i = 0; i < n; ++i) v[i] = params()[i].def; }
    float pv(uint32_t i) const { return v[i]; }
    double getSampleRate() const { return SR; }
    uint32_t getBufferSize() const { return 256; }
};
using Dsp = ChipDsp<FakeBase>;
static std::unique_ptr<Dsp> make() { std::unique_ptr<Dsp> d(new Dsp(params().data(), (uint32_t)kNumParams, &presets())); d->prepareDsp(); return d; }

static int indexOf(const char* sym)
{
    for (size_t i = 0; i < params().size(); ++i) if (!std::strcmp(params()[i].symbol, sym)) return (int)i;
    return -1;
}
static void loadPreset(Dsp& d, const Preset& p)
{
    for (size_t i = 0; i < params().size(); ++i) d.v[i] = params()[i].def;
    for (const auto& pv : p.values) { const int i = indexOf(pv.symbol); if (i >= 0) d.v[(size_t)i] = pv.value; }
}

struct Ev { int at; uint8_t st, d1, d2; };
static std::vector<float> render(Dsp& d, int n, std::vector<Ev> ev = {})
{
    std::vector<float> out((size_t)n), L(256), R(256);
    for (int off = 0; off < n; off += 256)
    {
        const int m = std::min(256, n - off);
        std::vector<synth::Midi> here;
        for (const auto& e : ev) if (e.at >= off && e.at < off + m) { synth::Midi x{}; x.offset = (uint32_t)(e.at - off); x.status = e.st; x.d1 = e.d1; x.d2 = e.d2; here.push_back(x); }
        d.renderChunk(L.data(), R.data(), m, here.data(), (int)here.size());
        for (int i = 0; i < m; ++i) out[(size_t)(off + i)] = L[(size_t)i];
    }
    return out;
}
static double rms(const std::vector<float>& x, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += (double)x[i] * x[i]; return std::sqrt(s / std::max<size_t>(1, b - a)); }
static bool finite(const std::vector<float>& x) { for (float f : x) if (!std::isfinite(f) || std::fabs(f) > 4.0f) return false; return true; }
static double diff(const std::vector<float>& a, const std::vector<float>& b) { double m = 0; for (size_t i = 0; i < std::min(a.size(), b.size()); ++i) m = std::max(m, (double)std::fabs(a[i] - b[i])); return m; }
// pitch from the autocorrelation peak nearest the expected period
static double pitchHz(const std::vector<float>& x, size_t at, size_t n, double f0)
{
    const int lo = (int)(SR / f0 * 0.8), hi = (int)(SR / f0 * 1.25);
    double best = -1e30; int bi = lo;
    for (int lag = lo; lag <= hi; ++lag)
    {
        double s = 0; for (size_t i = at; i + (size_t)lag < at + n; ++i) s += (double)x[i] * x[i + (size_t)lag];
        if (s > best) { best = s; bi = lag; }
    }
    return SR / bi;
}
static bool nukedChip(int c) { return c <= kNkOpm; }

static std::string sha256Of(const std::string& path)
{
    for (const char* tool : { "sha256sum ", "shasum -a 256 " })
    {
        FILE* p = popen((std::string(tool) + "\"" + path + "\" 2>/dev/null").c_str(), "r");
        if (!p) continue;
        char buf[256] = {}; const bool got = fgets(buf, sizeof buf, p) != nullptr; pclose(p);
        if (got && std::strlen(buf) > 64 && buf[64] == ' ') return std::string(buf, 64);
    }
    return "";
}

int main()
{
    // the Nuked libraries: where `make tests` built them, unless the caller says otherwise
    {   // absolute: a relative override is ignored by the loader
        char cwd[4096] = {};
        if (getcwd(cwd, sizeof cwd)) setenv("PUMP_CHIP_NUKED_DIR", (std::string(cwd) + "/build/tests/nuked").c_str(), 0);
    }

    printf("== Nuked loader rules\n");
    {
        using namespace pump::chip;
        bool sk = false;
        CHECK(nukedOverrideDir("build/tests/nuked", &sk).empty() && sk, "relative override ignored (and reported)");
        CHECK(nukedOverrideDir("", &sk).empty() && !sk && nukedOverrideDir(nullptr, &sk).empty() && !sk, "unset / empty override: nothing, not reported");
        CHECK(nukedOverrideDir("/opt/nk", &sk) == "/opt/nk" && !sk, "absolute override accepted");
        const auto c = nukedCandidates("/opt/nk", "/p/Plugin.vst3/Contents/x86_64-linux", "lib.so");
        CHECK(c.size() >= 2 && c[0] == "/opt/nk/lib.so" && c[1] == "/p/Plugin.vst3/Contents/x86_64-linux/lib.so", "override first, then the module's folder");
        bool parent = false, rel = false;
        for (const std::string& t : c) { if (t.find("..") != std::string::npos || t.find("Frameworks") != std::string::npos) parent = true; if (t[0] != '/') rel = true; }
       #ifdef __APPLE__
        parent = false;
       #endif
        CHECK(!parent && !rel, "no parent-folder or Frameworks candidates off macOS, all absolute");
        const auto c2 = nukedCandidates("", "relative/dir", "lib.so");
        CHECK(c2.empty(), "a relative module folder gives no candidate");
        CHECK(nukedExpectedAbi("opn2") == 2 && nukedExpectedAbi("opl3") == 1 && nukedExpectedAbi("opm") == 1, "expected interface: OPN2 2, OPL3 / OPM 1");
        NukedLib old;
        char cwd[4096] = {};
        if (getcwd(cwd, sizeof cwd))
        {
            const std::string dir = std::string(cwd) + "/build/tests/nuked_old";
           #ifdef __APPLE__
            const char* ext = ".dylib";
           #else
            const char* ext = ".so";
           #endif
            detail::loadNukedFrom(old, "opn2", { dir + "/libpump_nuked_opn2" + ext });
            CHECK(!old.loaded && old.error.find("interface version 1") != std::string::npos, "an interface-1 OPN2 library is rejected (%s)", old.error.c_str());
        }
    }

    printf("== chips: sound, pitch, release, CPU\n");
    for (int c = 0; c < kNumChips; ++c)
    {
        printf(" %s\n", chipInfo(c).name);
        auto d = make(); d->v[kChip] = (float)c; d->syncSettings();
        if (!d->engine.chipOk()) { printf("  SKIPPED: library not loaded (%s)\n", nukedChip(c) ? "Nuked" : "?"); if (!nukedChip(c)) ++fails; continue; }
        const int n = (int)(SR * 2.0), off = (int)(SR * 1.0);
        const auto t0 = std::chrono::steady_clock::now();
        auto y = render(*d, n, { { 0, 0x90, 60, 100 }, { off, 0x80, 60, 0 } });
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 2.0;
        const double held = rms(y, (size_t)(SR * 0.2), (size_t)(SR * 0.9));
        CHECK(finite(y) && held > 1e-3, "plays: RMS %.1f dBFS while held", 20 * std::log10(std::max(held, 1e-9)));
        CHECK(held < 0.35, "level sane (below -9 dBFS RMS for one voice)");
        const double tail = rms(y, (size_t)(SR * 1.8), (size_t)(SR * 2.0));
        CHECK(tail < 0.2 * held || tail < 1e-4, "note-off releases (%.1f dB down 0.8 s after)", 20 * std::log10(std::max(tail, 1e-9) / held));
        if (c != kYmOpll && c != kYmOpz)   // OPLL's ROM patch 0 and OPZ's guessed waves are not the template; the others are
        {
            const double f = pitchHz(y, (size_t)(SR * 0.3), 8192, 261.6256);
            const double cents = 1200.0 * std::log2(f / 261.6256);
            CHECK(std::fabs(cents) < 40.0, "pitch %.1f Hz (%+.0f cents from C4)", f, cents);
        }
        printf("  cpu %.1f ms per second of audio (one voice)\n", ms);
    }

    printf("== stealing at the channel limit\n");
    for (int c = 0; c < kNumChips; ++c)
    {
        auto d = make(); d->v[kChip] = (float)c; d->syncSettings();
        if (!d->engine.chipOk()) continue;
        const int ch = d->engine.channels();
        std::vector<Ev> ev;
        for (int k = 0; k < ch + 2; ++k) ev.push_back({ 256 * (k + 1), 0x90, (uint8_t)(48 + k * 2), 100 });
        auto y = render(*d, 256 * (ch + 6), ev);
        CHECK(d->engine.channels() == chipInfo(c).channels || d->engine.channels() <= chipInfo(c).channels, "%s: %d channels", chipInfo(c).tag, ch);
        CHECK(d->engine.voicesNow() == ch && d->engine.stolenCount() >= 2, "%s: %d of %d channels held, %d stolen", chipInfo(c).tag, d->engine.voicesNow(), ch, d->engine.stolenCount());
        CHECK(!d->engine.noteLit(48) && !d->engine.noteLit(50) && d->engine.noteLit(48 + 2 * (ch + 1)), "%s: the oldest notes went first", chipInfo(c).tag);
        CHECK(finite(y), "%s: finite", chipInfo(c).tag);
    }
    {   // the VOICES knob limits the channels used
        auto d = make(); d->v[kChip] = (float)kYmOpl3; d->v[kVoices] = 4; d->syncSettings();
        std::vector<Ev> ev; for (int k = 0; k < 6; ++k) ev.push_back({ 256 * (k + 1), 0x90, (uint8_t)(48 + k), 100 });
        render(*d, 256 * 10, ev);
        CHECK(d->engine.channels() == 4 && d->engine.voicesNow() == 4 && d->engine.stolenCount() == 2, "VOICES 4: %d channels, %d held, %d stolen", d->engine.channels(), d->engine.voicesNow(), d->engine.stolenCount());
    }

    printf("== DAC models differ\n");
    for (int c = 0; c < kNumChips; ++c)
    {
        std::vector<std::vector<float>> r;
        const int nd = c == kNkOpn2 ? 3 : (c == kYmOpll || c == kYmOpn2 || c == kYmYm3438) ? 1 : 2;   // those three have a built-in DAC only (the window greys the switch)
        if (nd == 1) { printf(" %s: one built-in DAC (no switch)\n", chipInfo(c).tag); continue; }
        for (int m = 0; m < nd; ++m)
        {
            auto d = make(); d->v[kChip] = (float)c; d->v[kDac] = (float)m; d->syncSettings();
            if (!d->engine.chipOk()) break;
            r.push_back(render(*d, (int)(SR * 0.3), { { 0, 0x90, 55, 100 }, { 0, 0x90, 62, 100 } }));
        }
        if ((int)r.size() < nd) { printf(" %s: SKIPPED\n", chipInfo(c).tag); continue; }
        bool all = true; double mn = 1e9;
        for (int a = 0; a < nd; ++a) for (int b = a + 1; b < nd; ++b) { const double x = diff(r[(size_t)a], r[(size_t)b]); mn = std::min(mn, x); if (x < 1e-4) all = false; }
        CHECK(all, "%s: %d DAC modes, smallest difference %.5f", chipInfo(c).tag, nd, mn);
    }

    printf("== presets\n");
    {
        std::map<std::string, int> perFamily;
        const auto& ps = presets();
        for (size_t i = 0; i < ps.size(); ++i)
        {
            auto d = make(); loadPreset(*d, ps[i]); d->syncSettings();
            const int c = d->engine.activeChip();
            if (!d->engine.chipOk()) { printf(" %s: SKIPPED (Nuked library)\n", ps[i].name); continue; }
            auto y = render(*d, (int)(SR * 0.6), { { 0, 0x90, 48, 110 }, { 0, 0x90, 55, 100 }, { 0, 0x90, 60, 100 } });
            const double r = rms(y, (size_t)0, (size_t)(SR * 0.4));
            if (!(finite(y) && r > 5e-4)) CHECK(false, "preset %zu \"%s\" (%s): RMS %.1f dB", i, ps[i].name, chipInfo(c).tag, 20 * std::log10(std::max(r, 1e-9)));
            if (ps[i].values.size()) ++perFamily[chipInfo(c).fam == kFamOpl ? "OPL" : chipInfo(c).fam == kFamOpll ? "OPLL" : chipInfo(c).fam == kFamOpn ? "OPN" : "OPM"];
        }
        CHECK(ps.size() > 30, "%zu presets, all finite and audible unless listed above", ps.size());
        for (const auto& kv : perFamily) CHECK(kv.second >= 6, "family %s: %d presets (6..8+ wanted)", kv.first.c_str(), kv.second);
    }

    printf("== state: save by symbol, restore, the same sound\n");
    {
        std::mt19937 rng(7);
        auto a = make(); auto b = make();
        for (size_t i = 0; i < params().size(); ++i)
        {
            const auto& p = params()[i];
            const float x = p.min + (p.max - p.min) * (float)(rng() % 1000) / 999.0f;
            a->v[i] = p.clamp(x);
        }
        a->v[kChip] = (float)kYmOpn;   // a chip that never needs a library
        std::vector<std::pair<std::string, float>> saved;   // what a host's state holds
        for (size_t i = 0; i < params().size(); ++i) saved.push_back({ params()[i].symbol, a->v[i] });
        b->v[kChip] = 0;
        for (const auto& kv : saved) b->v[(size_t)indexOf(kv.first.c_str())] = kv.second;
        a->syncSettings(); b->syncSettings();
        auto ya = render(*a, 9600, { { 0, 0x90, 50, 100 }, { 0, 0x90, 57, 100 } });
        auto yb = render(*b, 9600, { { 0, 0x90, 50, 100 }, { 0, 0x90, 57, 100 } });
        CHECK(a->v == b->v, "all %zu values restored", params().size());
        CHECK(diff(ya, yb) == 0.0, "the restored instance sounds the same (bit for bit)");
    }

    printf("== random settings and MIDI stay finite\n");
    {
        std::mt19937 rng(11);
        int bad = 0;
        for (int round = 0; round < 40; ++round)
        {
            auto d = make();
            for (size_t i = 0; i < params().size(); ++i) { const auto& p = params()[i]; d->v[i] = p.clamp(p.min + (p.max - p.min) * (float)(rng() % 1000) / 999.0f); }
            d->v[kChip] = (float)(rng() % kNumChips);
            if (nukedChip((int)d->v[kChip])) d->v[kChip] = (float)kYmOpl3 + (float)(rng() % 3);
            d->syncSettings();
            std::vector<Ev> ev;
            for (int k = 0; k < 24; ++k) ev.push_back({ (int)(rng() % 9000), (uint8_t)(rng() % 3 == 0 ? 0x80 : 0x90), (uint8_t)(24 + rng() % 80), (uint8_t)(1 + rng() % 127) });
            std::sort(ev.begin(), ev.end(), [](const Ev& a, const Ev& b) { return a.at < b.at; });
            ev.push_back({ 5000, 0xE0, 0, 100 }); ev.push_back({ 6000, 0xB0, 64, 127 });
            std::sort(ev.begin(), ev.end(), [](const Ev& a, const Ev& b) { return a.at < b.at; });
            if (!finite(render(*d, 12000, ev))) ++bad;
        }
        CHECK(bad == 0, "40 random patches with random notes, bend and sustain: %d not finite", bad);
    }

    printf("== level: a three-note chord per chip at VOLUME 0 dB\n");
    for (int c = 0; c < kNumChips; ++c)
    {
        auto d = make(); d->v[kChip] = (float)c; d->syncSettings();
        if (!d->engine.chipOk()) continue;
        auto y = render(*d, (int)(SR * 0.8), { { 0, 0x90, 48, 100 }, { 0, 0x90, 55, 100 }, { 0, 0x90, 64, 100 } });
        const double r = 20 * std::log10(std::max(rms(y, (size_t)(SR * 0.1), (size_t)(SR * 0.7)), 1e-9));
        CHECK(r > -26.0 && r < -14.0, "%s: chord %.1f dBFS RMS", chipInfo(c).tag, r);
    }

    printf("== ymfm power-on reset (no allocation) == a fresh chip\n");
    for (int id = kYmOpl; id <= kYmOpz; ++id)
    {
        auto a = makeYmfmBackend(id), b = makeYmfmBackend(id);   // a is dirtied then reset; b stays fresh
        std::mt19937 rng(1000 + id);
        auto pound = [&](Backend& x, int writes, std::vector<float>* out, uint32_t seed) {   // the same random register traffic and frames
            std::mt19937 r(seed);
            for (int i = 0; i < writes; ++i)
            {
                // mostly the key / frequency / level / LFO / noise ranges, anywhere in both ports
                x.write(r() % 0x200, r() & 0xff);
                if (i % 7 == 0) for (int k = 0; k < 20; ++k) { float l, rr; x.frame(&l, &rr); if (out) { out->push_back(l); out->push_back(rr); } }
            }
        };
        pound(*a, 3000, nullptr, rng());   // leaves LFO phase, noise LFSR, timers, prescale, operator map and envelopes dirty
        const long before = g_allocs;
        a->reset();
        CHECK(g_allocs == before, "%s: reset() allocates nothing", chipInfo(id).tag);
        std::vector<float> ya, yb;
        pound(*a, 2500, &ya, 7777u + id); pound(*b, 2500, &yb, 7777u + id);
        bool same = ya.size() == yb.size() && std::memcmp(ya.data(), yb.data(), ya.size() * sizeof(float)) == 0;
        double e = 0; for (float v : yb) e += (double)v * v;
        CHECK(same && e > 0, "%s: output after reset() identical to a fresh chip (%zu samples)", chipInfo(id).tag, yb.size());
    }

    printf("== third_party/ matches PINS.md\n");
    {
        FILE* f = fopen("third_party/PINS.md", "r");
        if (!f) { CHECK(false, "third_party/PINS.md readable (run from the repo root)"); }
        else
        {
            // a checksum tool is there if it can hash an empty file; only then does an unreadable pinned file count as a failure
            const bool haveTool = !sha256Of("/dev/null").empty();
            char line[512]; int n = 0, bad = 0, total = 0;
            while (fgets(line, sizeof line, f))
            {
                if (std::strlen(line) < 68 || line[64] != ' ' || line[65] != ' ') continue;
                std::string sum(line, 64), path = std::string("third_party/") + std::string(line + 66);
                while (!path.empty() && (path.back() == '\n' || path.back() == '\r')) path.pop_back();
                ++total;
                if (!haveTool) continue;
                const std::string got = sha256Of(path);
                if (got.empty()) { ++bad; printf("  cannot hash: %s\n", path.c_str()); continue; }
                ++n; if (got != sum) { ++bad; printf("  differs: %s\n", path.c_str()); }
            }
            fclose(f);
            if (!haveTool) printf("  SKIPPED: no sha256sum / shasum on this machine\n");
            else CHECK(total >= 25 && n == total && bad == 0, "%d of %d pinned files checked, %d changed or unreadable", n, total, bad);
        }
    }

    printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
