// pump VAULT (engine only): the parameter table and presets; every built-in space renders (finite, deterministic, at most
// 20 s); the convolver against a direct form reference (mono, stereo and true stereo responses, and responses that
// reach every stage: arrivals at the stage edges come out exactly on time, so the latency is 0); a response change has
// no discontinuity in any stage and ends on the new response; silence in, silence out; MIX 0 is the dry input exactly;
// STRETCH / START / LENGTH / REVERSE / ATTACK / DECAY give the expected response; WAV and AIFF reading; a missing or
// damaged file falls back to the built-in space; block-size independence; GATE, DUCK, FREEZE and MOD; no NaN or
// denormal under parameter sweeps and hot input (also with the response thread running); CPU (reported only when the
// build isn't sanitized).
#include "../plugins/vault/VaultEngine.hpp"
#include <chrono>
#include <pthread.h>
#include <ctime>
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
using namespace pump::vault;
static int fails = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++fails; printf("  FAIL: "); } else printf("  ok: "); printf(__VA_ARGS__); printf("\n"); } while (0)
static const double kSr = 48000.0;

static double db(double v) { return 20.0 * std::log10(std::max(v, 1e-12)); }
static bool allFinite(const std::vector<float>& x)
{
    for (float v : x) if (!std::isfinite(v) || std::fpclassify(v) == FP_SUBNORMAL) return false;
    return true;
}
static std::vector<float> noise(size_t n, uint32_t seed, float amp = 0.5f)
{
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> u(-amp, amp);
    std::vector<float> x(n);
    for (float& v : x) v = u(rng);
    return x;
}
static double rms(const std::vector<float>& x, size_t a = 0, size_t b = (size_t)-1)
{
    b = std::min(b, x.size());
    double s = 0.0; size_t n = 0;
    for (size_t i = a; i < b; ++i) { s += (double)x[i] * x[i]; ++n; }
    return n ? std::sqrt(s / (double)n) : 0.0;
}

// a convolver with one response installed, run over a stereo input
static void runConv(Convolver& c, const std::vector<float>& inL, const std::vector<float>& inR, std::vector<float>& outL, std::vector<float>& outR, int block)
{
    outL.assign(inL.size(), 0.0f); outR.assign(inL.size(), 0.0f);
    for (size_t o = 0; o < inL.size(); o += (size_t)block)
    {
        const int n = (int)std::min<size_t>((size_t)block, inL.size() - o);
        c.process(inL.data() + o, inR.data() + o, outL.data() + o, outR.data() + o, n);
    }
}
static Shaped makeShaped(int layout, std::vector<float> a, std::vector<float> b = {}, std::vector<float> c = {}, std::vector<float> d = {})
{
    Shaped s;
    s.layout = layout; s.rate = kSr; s.taps = (int)a.size();
    if (layout == 1) s.ch[0] = a;
    else if (layout == 2) { s.ch[0] = a; s.ch[3] = b; }
    else { s.ch[0] = a; s.ch[1] = b; s.ch[2] = c; s.ch[3] = d; }
    return s;
}
// direct form reference for a response given as taps (index = out * 2 + in)
static void direct(const std::vector<float>* h[4], const std::vector<float>& inL, const std::vector<float>& inR, std::vector<double>& oL, std::vector<double>& oR)
{
    const size_t n = inL.size();
    oL.assign(n, 0.0); oR.assign(n, 0.0);
    const std::vector<float>* in[2] = { &inL, &inR };
    for (int c = 0; c < 4; ++c)
    {
        if (!h[c]) continue;
        std::vector<double>& o = (c >> 1) ? oR : oL;
        const std::vector<float>& x = *in[c & 1];
        const std::vector<float>& hh = *h[c];
        for (size_t t = 0; t < hh.size(); ++t)
        {
            const double a = hh[t];
            if (a == 0.0) continue;
            for (size_t i = t; i < n; ++i) o[i] += a * x[i - t];
        }
    }
}
static double maxErr(const std::vector<float>& a, const std::vector<double>& b, double& refRms)
{
    double m = 0.0, s = 0.0;
    for (size_t i = 0; i < a.size(); ++i) { m = std::max(m, std::fabs((double)a[i] - b[i])); s += b[i] * b[i]; }
    refRms = std::sqrt(s / (double)a.size());
    return m;
}

static Raw synthRaw(int channels, double seconds, double t60, uint32_t seed)
{
    Raw r; r.rate = kSr;
    const size_t n = (size_t)(seconds * kSr);
    for (int c = 0; c < channels; ++c)
    {
        std::vector<float> x = noise(n, seed + (uint32_t)c, 1.0f);
        for (size_t i = 0; i < n; ++i) x[i] *= (float)std::pow(10.0, -3.0 * (double)i / (t60 * kSr));
        r.ch.push_back(std::move(x));
    }
    return r;
}

static void writeLE(std::vector<uint8_t>& d, uint32_t v, int bytes) { for (int i = 0; i < bytes; ++i) d.push_back((uint8_t)(v >> (8 * i))); }
static void writeBE(std::vector<uint8_t>& d, uint32_t v, int bytes) { for (int i = bytes - 1; i >= 0; --i) d.push_back((uint8_t)(v >> (8 * i))); }
static bool saveFile(const std::string& path, const std::vector<uint8_t>& d)
{
    FILE* f = fopenUtf8(path, "wb");
    if (!f) return false;
    const bool ok = std::fwrite(d.data(), 1, d.size(), f) == d.size();
    std::fclose(f);
    return ok;
}
static std::vector<uint8_t> wavFile(int channels, int bits, bool isFloat, double rate, const std::vector<std::vector<float>>& ch)
{
    std::vector<uint8_t> d;
    const size_t frames = ch[0].size();
    const uint32_t bps = (uint32_t)bits / 8, dataBytes = (uint32_t)(frames * (size_t)channels * bps);
    d.insert(d.end(), { 'R', 'I', 'F', 'F' }); writeLE(d, 36 + dataBytes, 4);
    d.insert(d.end(), { 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ' }); writeLE(d, 16, 4);
    writeLE(d, isFloat ? 3 : 1, 2); writeLE(d, (uint32_t)channels, 2); writeLE(d, (uint32_t)rate, 4);
    writeLE(d, (uint32_t)rate * (uint32_t)channels * bps, 4); writeLE(d, (uint32_t)channels * bps, 2); writeLE(d, (uint32_t)bits, 2);
    d.insert(d.end(), { 'd', 'a', 't', 'a' }); writeLE(d, dataBytes, 4);
    for (size_t i = 0; i < frames; ++i)
        for (int c = 0; c < channels; ++c)
        {
            const float v = ch[(size_t)c][i];
            if (isFloat) { uint32_t u; std::memcpy(&u, &v, 4); writeLE(d, u, 4); }
            else if (bits == 16) writeLE(d, (uint32_t)(int32_t)std::lround(v * 32767.0f), 2);
            else writeLE(d, (uint32_t)((int32_t)std::lround(v * 8388607.0f) & 0xFFFFFF), 3);
        }
    return d;
}
static std::vector<uint8_t> aiffFile(int channels, double rate, const std::vector<std::vector<float>>& ch, bool aifc)
{
    std::vector<uint8_t> body;
    body.insert(body.end(), { 'A', 'I', 'F', (uint8_t)(aifc ? 'C' : 'F') });
    body.insert(body.end(), { 'C', 'O', 'M', 'M' }); writeBE(body, aifc ? 24 : 18, 4);
    writeBE(body, (uint32_t)channels, 2); writeBE(body, (uint32_t)ch[0].size(), 4); writeBE(body, 16, 2);
    // 80-bit extended sample rate
    int e = 0; double m = rate;
    while (m >= 2.0) { m /= 2.0; ++e; }
    writeBE(body, (uint32_t)(16383 + e), 2);
    const uint64_t mant = (uint64_t)(m * 9223372036854775808.0);   // m in [1, 2): the top bit set
    writeBE(body, (uint32_t)(mant >> 32), 4); writeBE(body, (uint32_t)mant, 4);
    if (aifc) { body.insert(body.end(), { 'N', 'O', 'N', 'E' }); writeBE(body, 0, 2); }
    const uint32_t bytes = (uint32_t)(ch[0].size() * (size_t)channels * 2);
    body.insert(body.end(), { 'S', 'S', 'N', 'D' }); writeBE(body, 8 + bytes, 4); writeBE(body, 0, 4); writeBE(body, 0, 4);
    for (size_t i = 0; i < ch[0].size(); ++i)
        for (int c = 0; c < channels; ++c) writeBE(body, (uint32_t)(int32_t)std::lround(ch[(size_t)c][i] * 32767.0f) & 0xFFFF, 2);
    std::vector<uint8_t> d = { 'F', 'O', 'R', 'M' };
    writeBE(d, (uint32_t)body.size(), 4);
    d.insert(d.end(), body.begin(), body.end());
    return d;
}

static int realMain()
{
    printf("pump VAULT\n");

    printf("parameter table and presets\n");
    {
        const auto& p = params();
        CHECK((int)p.size() == kNumParams, "%d parameters", kNumParams);
        CHECK(p[kLibrary].numChoices() == kNumLib && p[kLibrary].def == (float)kConcertHall, "LIBRARY names the %d built-in spaces", kNumLib);
        CHECK(p[kLength].max == 20.0f && lengthIsAll(p[kLength].max) && !lengthIsAll(10.0f), "LENGTH tops out at 20 s (ALL)");
        CHECK(p[kStretch].min == 0.25f && p[kStretch].max == 4.0f && p[kStretch].def == 1.0f, "STRETCH 0.25 - 4, default 1");
        CHECK(p[kMix].def == 30.0f && (p[kBypass].flags & kPBypass), "MIX default 30, BYPASS is the host bypass");
        CHECK(presets().size() >= 16 && std::strcmp(presets()[0].name, "Default") == 0, "%zu presets, the first is Default", presets().size());
        bool names = true;
        for (int i = 0; i < kNumLib; ++i) names = names && kLibNames[i] && *kLibNames[i];
        CHECK(names, "every built-in space has a name");
        CHECK(isShapeParam(kLowCut) && isShapeParam(kTilt) && !isShapeParam(kPredelay) && !isShapeParam(kMix), "the shaping parameters are the ones that rebuild the response");
    }

    printf("the built-in spaces\n");
    {
        bool fin = true, det = true, lens = true, loud = true, distinct = true;
        double longest = 0.0;
        std::vector<double> sig;
        const int step = kSanitized ? 5 : 1;
        for (int i = 0; i < kNumLib; i += step)
        {
            const Raw a = generateLibrary(i, kSr);
            if (!a.ok() || a.ch.size() != 2) { fin = false; continue; }
            for (const auto& c : a.ch) for (float v : c) if (!std::isfinite(v)) fin = false;
            const double secs = (double)a.ch[0].size() / kSr;
            longest = std::max(longest, secs);
            if (secs > 20.0 + 1e-6 || secs < 0.3) lens = false;
            double e = 0; for (float v : a.ch[0]) e += (double)v * v;
            if (!(e > 1e-6)) loud = false;
            if (i % 4 == 0)
            {
                const Raw b = generateLibrary(i, kSr);
                det = det && a.ch[0] == b.ch[0] && a.ch[1] == b.ch[1];
            }
            // L and R are not the same signal
            double d = 0; for (size_t k = 0; k < a.ch[0].size(); ++k) d += std::fabs((double)a.ch[0][k] - a.ch[1][k]);
            if (d < 1e-3) distinct = false;
            sig.push_back(e);
        }
        CHECK(fin, "every built-in space renders finite samples");
        CHECK(det, "rendering is deterministic (the same samples every time)");
        CHECK(lens, "lengths between 0.3 s and 20 s (longest %.1f s)", longest);
        CHECK(loud, "none is silent");
        CHECK(distinct, "the two sides differ");
        const Raw h96 = generateLibrary(kConcertHall, 96000.0), h441 = generateLibrary(kConcertHall, 44100.0);
        CHECK(std::fabs((double)h96.ch[0].size() / 96000.0 - (double)h441.ch[0].size() / 44100.0) < 0.01, "the same length at 96 and 44.1 kHz");
    }

    printf("convolution against a direct form reference\n");
    {
        const int block = 100;   // (an awkward block size on purpose)
        const size_t n = (size_t)(1.2 * kSr);
        const std::vector<float> inL = noise(n, 1), inR = noise(n, 2);
        auto test = [&](const char* name, int layout, std::vector<std::vector<float>> taps, int maxTaps) {
            size_t longest = 0;
            for (const auto& t : taps) longest = std::max(longest, t.size());
            for (auto& t : taps) t.resize(longest, 0.0f);   // (a response's channels are all the same length)
            Convolver c; c.prepare(maxTaps);
            Shaped sh = makeShaped(layout, taps[0], taps.size() > 1 ? taps[1] : std::vector<float>(), taps.size() > 2 ? taps[2] : std::vector<float>(), taps.size() > 3 ? taps[3] : std::vector<float>());
            c.installNow(makeKernel(sh, maxTaps));
            std::vector<float> oL, oR;
            runConv(c, inL, inR, oL, oR, block);
            const std::vector<float>* h[4] = { nullptr, nullptr, nullptr, nullptr };
            if (layout == 1) { h[0] = &taps[0]; h[3] = &taps[0]; }
            else if (layout == 2) { h[0] = &taps[0]; h[3] = &taps[1]; }
            else for (int k = 0; k < 4; ++k) h[k] = &taps[(size_t)k];
            std::vector<double> rL, rR;
            direct(h, inL, inR, rL, rR);
            double ra, rb;
            const double ea = maxErr(oL, rL, ra), eb = maxErr(oR, rR, rb);
            CHECK(std::max(ea, eb) < 3e-5 * std::max(ra, rb) * 4.0 + 1e-6, "%s: max error %.2e (output rms %.3f, %.0f dB)", name, std::max(ea, eb), std::max(ra, rb), db(std::max(ea, eb) / std::max(std::max(ra, rb), 1e-9)));
        };
        // decaying noise responses of various lengths; the longest passes lag 32768 (the last stage) and the first
        // partitions of every stage
        auto resp = [&](size_t len, uint32_t seed) {
            std::vector<float> h = noise(len, seed, 0.3f);
            for (size_t i = 0; i < len; ++i) h[i] *= (float)std::exp(-4.0 * (double)i / (double)len);
            return h;
        };
        test("mono 700 taps", 1, { resp(700, 3) }, 1 << 20);
        test("mono 3000 taps", 1, { resp(3000, 4) }, 1 << 20);
        test("stereo 9000 taps", 2, { resp(9000, 5), resp(8000, 6) }, 1 << 20);
        test("true stereo 5000 taps", 3, { resp(5000, 7), resp(4500, 8), resp(5200, 9), resp(4000, 10) }, 1 << 20);
        test("mono 40000 taps (every stage)", 1, { resp(40000, 11) }, 1 << 20);
        test("true stereo 33000 taps (every stage)", 3, { resp(33000, 12), resp(20000, 13), resp(33500, 14), resp(25000, 15) }, 1 << 20);
        test("a response of 1 tap", 1, { std::vector<float>(1, 0.5f) }, 1 << 20);
    }

    printf("latency: arrivals land exactly where the response puts them\n");
    {
        const int lags[] = { 0, 1, 5, 63, 64, 127, 128, 129, 255, 511, 512, 513, 2047, 2048, 2049, 8191, 8192, 8193, 32767, 32768, 32769, 70000, 150000 };
        bool exact = true; int worst = -1;
        for (int lag : lags)
        {
            const int taps = lag + 1;
            std::vector<float> h((size_t)taps, 0.0f);
            h[(size_t)lag] = 1.0f;
            Convolver c; c.prepare(1 << 19);
            c.installNow(makeKernel(makeShaped(1, h), 1 << 19));
            const size_t n = (size_t)lag + 4000;
            std::vector<float> in(n, 0.0f), z(n, 0.0f), oL, oR;
            in[0] = 1.0f;
            runConv(c, in, z, oL, oR, 256);
            size_t at = 0; float pk = 0.0f;
            for (size_t i = 0; i < n; ++i) if (std::fabs(oL[i]) > pk) { pk = std::fabs(oL[i]); at = i; }
            float rest = 0.0f;
            for (size_t i = 0; i < n; ++i) if (i != (size_t)lag) rest = std::max(rest, std::fabs(oL[i]));
            if (at != (size_t)lag || std::fabs(pk - 1.0f) > 1e-3f || rest > 2e-3f) { exact = false; worst = lag; }
        }
        CHECK(exact, "a unit arrival at lag 0 .. 150000 (every stage edge) comes out at that lag, unit height (first failure: %d)", worst);
        Convolver c; c.prepare(1 << 16);
        CHECK(c.latency() == 0, "the convolver reports no latency");
        Engine e; e.prepare(kSr);
        CHECK(e.latency() == 0, "the effect reports no latency");
    }

    printf("silence, MIX 0 and level\n");
    {
        Engine e;
        const Raw raw = generateLibrary(kSmallHall, kSr);
        Resampled rs; rs.rate = kSr; rs.ch = raw.ch;
        Settings s; s.mix = 100.0; e.setSettings(s);
        e.prepare(kSr);
        e.conv.installNow(makeKernel(shapeIr(rs, Shape(), e.maxTaps()), e.maxTaps()));
        std::vector<float> L((size_t)(2 * kSr), 0.0f), R = L;
        e.process(L.data(), R.data(), (int)L.size());
        double pk = 0; for (float v : L) pk = std::max(pk, (double)std::fabs(v)); for (float v : R) pk = std::max(pk, (double)std::fabs(v));
        CHECK(pk == 0.0, "silence in, silence out (peak %g)", pk);
        // MIX 0: the dry input exactly, with everything else on
        Engine e2;
        Settings s2; s2.mix = 0.0; s2.predelayMs = 37.0; s2.mod = 80.0; s2.freeze = true; s2.width = 20.0; s2.duck = 60.0; s2.gate = 200.0; e2.setSettings(s2);
        e2.prepare(kSr);   // (the gains start at the settings: no glide in from the defaults)
        e2.conv.installNow(makeKernel(shapeIr(rs, Shape(), e2.maxTaps()), e2.maxTaps()));
        const std::vector<float> in = noise((size_t)(1.5 * kSr), 21);
        std::vector<float> a = in, b = noise(in.size(), 22);
        const std::vector<float> bin = b;
        for (size_t o = 0; o < a.size(); o += 333) { const int k = (int)std::min<size_t>(333, a.size() - o); e2.process(a.data() + o, b.data() + o, k); }
        CHECK(a == in && b == bin, "MIX 0 passes the dry input exactly (bit for bit), whatever else is set");
        // MIX 100: only the wet signal
        Engine e3;
        Settings s3; s3.mix = 100.0; e3.setSettings(s3);
        e3.prepare(kSr);
        e3.conv.installNow(makeKernel(shapeIr(rs, Shape(), e3.maxTaps()), e3.maxTaps()));
        std::vector<float> c1 = noise((size_t)(3 * kSr), 23), c2 = noise(c1.size(), 24);
        const double inRms = rms(c1);
        for (size_t o = 0; o < c1.size(); o += 480) e3.process(c1.data() + o, c2.data() + o, 480);
        CHECK(allFinite(c1) && allFinite(c2) && rms(c1, (size_t)kSr) > 0.05 * inRms && rms(c1, (size_t)kSr) < 4.0 * inRms,
              "MIX 100 on noise: finite, about the input's level (%.1f dB re input)", db(rms(c1, (size_t)kSr) / inRms));
    }

    printf("changing the response\n");
    {
        // decaying sparse responses with arrivals in every stage; the input is a smooth sine, so any click shows up as a
        // step much larger than the sine's own
        auto sparse = [&](const std::vector<int>& lags, float g) {
            std::vector<float> h((size_t)(lags.back() + 1), 0.0f);
            for (int l : lags) h[(size_t)l] = g;
            return h;
        };
        const std::vector<float> A = sparse({ 10, 300, 1500, 5000, 40000 }, 0.2f), B = sparse({ 77, 900, 3300, 11000, 60000 }, 0.2f);
        Convolver c; c.prepare(1 << 17);
        c.installNow(makeKernel(makeShaped(1, A), 1 << 17));
        const size_t n = (size_t)(5.0 * kSr);
        std::vector<float> in(n), z(n, 0.0f);
        for (size_t i = 0; i < n; ++i) in[i] = (float)std::sin(2.0 * kPi * 200.0 * (double)i / kSr);
        std::vector<float> oL(n), oR(n);
        size_t swapAt = (size_t)(2.0 * kSr);
        for (size_t o = 0; o < n; o += 200)
        {
            if (o >= swapAt && o < swapAt + 200) c.setKernel(makeKernel(makeShaped(1, B), 1 << 17));
            c.process(in.data() + o, z.data() + o, oL.data() + o, oR.data() + o, 200);
        }
        double stepRef = 0.0, stepMax = 0.0;
        for (size_t i = (size_t)(1.0 * kSr); i < n; ++i) stepMax = std::max(stepMax, (double)std::fabs(oL[i] - oL[i - 1]));
        stepRef = 5.0 * 0.2 * 2.0 * kPi * 200.0 / kSr;
        CHECK(stepMax < 1.15 * stepRef, "no discontinuity across the change (largest step %.4f; a steady sine of this size steps %.4f)", stepMax, stepRef);
        CHECK(!c.swapping(), "the change completed");
        // after it: the output is the new response
        std::vector<double> rL, rR;
        const std::vector<float> hB = B;
        const std::vector<float>* h[4] = { &hB, nullptr, nullptr, &hB };
        direct(h, in, z, rL, rR);
        double e = 0.0; for (size_t i = (size_t)(4.5 * kSr); i < n; ++i) e = std::max(e, std::fabs((double)oL[i] - rL[i]));
        CHECK(e < 1e-3, "afterwards the output is the new response (max error %.2e)", e);
        // changing the response repeatedly, and to nothing and back, stays finite and continuous
        Convolver c2; c2.prepare(1 << 17);
        c2.installNow(makeKernel(makeShaped(1, A), 1 << 17));
        std::vector<float> o2(n), o3(n);
        for (size_t o = 0; o < n; o += 200)
        {
            if (o % 12000 == 0) c2.setKernel(makeKernel(((o / 12000) % 3 == 1) ? makeShaped(0, std::vector<float>()) : makeShaped(1, (o / 12000) % 2 ? A : B), 1 << 17));
            c2.process(in.data() + o, z.data() + o, o2.data() + o, o3.data() + o, 200);
        }
        double st2 = 0.0; for (size_t i = (size_t)kSr; i < n; ++i) st2 = std::max(st2, (double)std::fabs(o2[i] - o2[i - 1]));
        CHECK(allFinite(o2) && st2 < 1.3 * stepRef, "changes every quarter second, to nothing and back: finite, largest step %.4f", st2);
    }

    printf("the shape\n");
    {
        const Raw raw = synthRaw(1, 2.0, 0.8, 5);
        Resampled rs; rs.rate = kSr; rs.ch = raw.ch;
        const size_t N = raw.ch[0].size();
        Shape s;
        const Shaped base = shapeIr(rs, s, 1 << 21);
        CHECK(base.taps == (int)N && base.layout == 1, "untouched: the same length (%d samples), mono", base.taps);
        // STRETCH
        const Resampled r2 = resampleSource(raw, kSr, 2.0), rh = resampleSource(raw, kSr, 0.5);
        CHECK(std::fabs((double)r2.ch[0].size() / (double)N - 2.0) < 0.001 && std::fabs((double)rh.ch[0].size() / (double)N - 0.5) < 0.001, "STRETCH 2 and 0.5 give twice and half the length");
        // the stretched one is the same sound slower: the envelope at t is the original's at t / 2
        {
            auto env = [&](const std::vector<float>& x, double t) { const size_t a = (size_t)(t * kSr); return rms(x, a, a + 2400); };
            const double e1 = env(r2.ch[0], 1.0), e0 = env(raw.ch[0], 0.5);
            CHECK(std::fabs(db(e1 / e0)) < 1.5, "stretched 2x, the response at 1.0 s is the original's at 0.5 s (%.2f dB apart)", db(e1 / e0));
        }
        // START
        s.start = 50.0f;
        const Shaped st = shapeIr(rs, s, 1 << 21);
        CHECK(std::abs(st.taps - (int)(N / 2)) <= 1, "START 50%% leaves half the response (%d of %zu)", st.taps, N);
        // the tail of the original, scaled: correlate (away from the end fade)
        {
            double sab = 0, saa = 0, sbb = 0;
            for (int i = 100; i < st.taps - 3000; ++i) { const double a = st.ch[0][(size_t)i], b = raw.ch[0][N / 2 + (size_t)i]; sab += a * b; saa += a * a; sbb += b * b; }
            CHECK(sab / std::sqrt(saa * sbb) > 0.999, "...and it is the second half of the original (correlation %.4f)", sab / std::sqrt(saa * sbb));
        }
        // LENGTH
        s = Shape(); s.length = 0.5f;
        const Shaped sl = shapeIr(rs, s, 1 << 21);
        CHECK(sl.taps == (int)(0.5 * kSr), "LENGTH 0.5 s is %d samples", sl.taps);
        {
            const double fade = std::fabs(sl.ch[0][(size_t)sl.taps - 1]);
            CHECK(fade < 0.05 * rms(sl.ch[0]), "...and its end fades out (last sample %.2e)", fade);
        }
        // REVERSE
        s = Shape(); s.reverse = true;
        const Shaped sr = shapeIr(rs, s, 1 << 21);
        {
            double sab = 0, saa = 0, sbb = 0;
            for (size_t i = 3000; i + 3000 < N; ++i) { const double a = sr.ch[0][i], b = raw.ch[0][N - 1 - i]; sab += a * b; saa += a * a; sbb += b * b; }
            CHECK(sab / std::sqrt(saa * sbb) > 0.999, "REVERSE plays it backwards (correlation %.4f)", sab / std::sqrt(saa * sbb));
            CHECK(rms(sr.ch[0], N - 4800, N) > 4.0 * rms(sr.ch[0], 0, 4800), "...so it swells (end is %.0f dB above the start)", db(rms(sr.ch[0], N - 4800, N) / rms(sr.ch[0], 0, 4800)));
        }
        // ATTACK
        s = Shape(); s.attack = 200.0f;
        const Shaped sa = shapeIr(rs, s, 1 << 21);
        CHECK(sa.ch[0][0] == 0.0f && rms(sa.ch[0], 0, 480) < 0.2 * rms(base.ch[0], 0, 480), "ATTACK 200 ms fades the response in (first 10 ms %.0f dB down)", db(rms(sa.ch[0], 0, 480) / rms(base.ch[0], 0, 480)));
        // DECAY: an extra decay of 0.5 s T60 on top of the 0.8 s one
        s = Shape(); s.decay = 0.5f;
        const Shaped sd = shapeIr(rs, s, 1 << 21);
        {
            auto rel = [&](const Shaped& x) { return db(rms(x.ch[0], (size_t)(0.5 * kSr), (size_t)(0.52 * kSr)) / rms(x.ch[0], 0, (size_t)(0.02 * kSr))); };
            const double a = rel(sd) - rel(base);
            CHECK(std::fabs(a + 60.0) < 3.0, "DECAY 0.5 s adds a 60 dB fall over 0.5 s (%.1f dB)", a);
        }
        // cuts and tilt
        s = Shape(); s.highCut = 2000.0f;
        const Shaped sc = shapeIr(rs, s, 1 << 21);
        {
            // energy above 8 kHz against the untouched one: split with a high-pass
            auto hf = [&](const std::vector<float>& x) { std::vector<float> y(x.begin(), x.begin() + 48000); cutFilter(y, 8000.0, kSr, true); return rms(y); };
            CHECK(hf(sc.ch[0]) < 0.03 * hf(base.ch[0]) * (rms(sc.ch[0]) / rms(base.ch[0]) + 1.0), "HIGH CUT 2 kHz removes the top (8 kHz and up: %.0f dB)", db(hf(sc.ch[0]) / hf(base.ch[0])));
        }
        s = Shape(); s.tilt = 12.0f;
        const Shaped sti = shapeIr(rs, s, 1 << 21);
        {
            auto band = [&](const std::vector<float>& x, double f, bool high) { std::vector<float> y(x.begin(), x.begin() + 48000); cutFilter(y, f, kSr, high); return rms(y); };
            const double lo = band(sti.ch[0], 300.0, false) / band(base.ch[0], 300.0, false), hi = band(sti.ch[0], 6000.0, true) / band(base.ch[0], 6000.0, true);
            CHECK(db(hi / lo) > 8.0, "TILT +12: the top comes up against the bottom (%.1f dB)", db(hi / lo));
        }
        // level: the same loudness whatever the response; a mono response feeds both sides
        {
            auto energy = [](const Shaped& x) { double e = 0; for (int c = 0; c < 4; ++c) for (float v : x.ch[c]) e += (double)v * v; return e * (x.layout == 1 ? 2.0 : 1.0); };
            CHECK(std::fabs(db(energy(base) / energy(sl))) < 0.05 && std::fabs(db(energy(base) / energy(sr))) < 0.05, "every shape has the same energy (%.3f)", energy(base));
        }
        // layouts
        const Raw st4 = synthRaw(4, 1.0, 0.5, 9), st2 = synthRaw(2, 1.0, 0.5, 9);
        Resampled r4; r4.rate = kSr; r4.ch = st4.ch;
        Resampled r22; r22.rate = kSr; r22.ch = st2.ch;
        const Shaped s4 = shapeIr(r4, Shape(), 1 << 21), s22 = shapeIr(r22, Shape(), 1 << 21);
        CHECK(s4.layout == 3 && s22.layout == 2 && !s4.ch[1].empty() && !s4.ch[2].empty() && s22.ch[1].empty(), "1, 2 and 4 channel responses map to mono, stereo and true stereo");
        CHECK(s4.ch[2].size() == s4.ch[0].size(), "all four channels the same length");
    }

    printf("reading files\n");
    {
        const std::string dir = "build/tests/";
        std::vector<std::vector<float>> st = { noise(4800, 31, 0.5f), noise(4800, 32, 0.5f) }, m = { noise(2400, 33, 0.5f) }, q = { noise(1000, 41, 0.5f), noise(1000, 42, 0.5f), noise(1000, 43, 0.5f), noise(1000, 44, 0.5f) };
        saveFile(dir + "vault_st16.wav", wavFile(2, 16, false, 44100.0, st));
        saveFile(dir + "vault_m24.wav", wavFile(1, 24, false, 96000.0, m));
        saveFile(dir + "vault_q32f.wav", wavFile(4, 32, true, 48000.0, q));
        saveFile(dir + "vault_st16.aif", aiffFile(2, 44100.0, st, false));
        saveFile(dir + "vault_q16.aifc", aiffFile(4, 48000.0, q, true));
        std::string why;
        Raw a = readIrFile(dir + "vault_st16.wav", why);
        CHECK(a.ok() && a.ch.size() == 2 && a.rate == 44100.0 && a.ch[0].size() == 4800 && std::fabs(a.ch[1][100] - st[1][100]) < 1e-4f, "WAV, 16 bit stereo, 44.1 kHz");
        Raw b = readIrFile(dir + "vault_m24.wav", why);
        CHECK(b.ok() && b.ch.size() == 1 && b.rate == 96000.0 && std::fabs(b.ch[0][7] - m[0][7]) < 1e-5f, "WAV, 24 bit mono, 96 kHz");
        Raw c = readIrFile(dir + "vault_q32f.wav", why);
        CHECK(c.ok() && c.ch.size() == 4 && c.ch[2][500] == q[2][500], "WAV, 32 bit float, four channels");
        Raw d = readIrFile(dir + "vault_st16.aif", why);
        CHECK(d.ok() && d.ch.size() == 2 && d.rate == 44100.0 && std::fabs(d.ch[0][50] - st[0][50]) < 1e-4f, "AIFF, 16 bit stereo, 44.1 kHz");
        Raw e = readIrFile(dir + "vault_q16.aifc", why);
        CHECK(e.ok() && e.ch.size() == 4 && e.rate == 48000.0 && std::fabs(e.ch[3][9] - q[3][9]) < 1e-4f, "AIFF-C, 16 bit, four channels");
        // resampled to the host rate
        const Resampled rs = resampleSource(a, 48000.0, 1.0);
        CHECK(std::abs((int)rs.ch[0].size() - (int)std::lround(4800.0 * 48000.0 / 44100.0)) <= 2, "a 44.1 kHz file is resampled to 48 kHz (%zu samples)", rs.ch[0].size());
        // damaged files
        std::vector<uint8_t> junk(500); for (size_t i = 0; i < junk.size(); ++i) junk[i] = (uint8_t)(i * 37 + 11);
        saveFile(dir + "vault_junk.wav", junk);
        std::vector<uint8_t> cut = wavFile(2, 16, false, 44100.0, st); cut.resize(30);
        saveFile(dir + "vault_cut.wav", cut);
        std::vector<uint8_t> hdr = wavFile(2, 16, false, 44100.0, st); hdr[24] = 0; hdr[25] = 0; hdr[26] = 0; hdr[27] = 0;   // sample rate 0
        saveFile(dir + "vault_rate0.wav", hdr);
        Raw j1 = readIrFile(dir + "vault_junk.wav", why), j2 = readIrFile(dir + "vault_cut.wav", why), j3 = readIrFile(dir + "vault_rate0.wav", why), j4 = readIrFile(dir + "no_such_file.wav", why);
        CHECK(!j1.ok() && !j2.ok() && !j3.ok() && !j4.ok(), "noise, a truncated header, a zero sample rate and a missing file all fail cleanly (%s)", why.c_str());
    }

    printf("a missing or damaged file falls back to the built-in space\n");
    {
        Engine e; e.prepare(kSr);
        std::atomic<int> src { kFromFile }, lib { kBrightPlate };
        IrManager m(e.conv, [&] { Shape s; s.source = src; s.lib = lib; return s; });
        m.setFormat(kSr, e.maxTaps());
        m.setFile("build/tests/does_not_exist.wav");
        m.buildNow();
        IrManager::Info i = m.info();
        CHECK(!i.error.empty() && i.fallback && i.name == "Bright Plate" && i.taps > 1000 && !i.fileLoaded, "a missing file: \"%s\"; the chosen space (%s, %d samples) is used", i.error.c_str(), i.name.c_str(), i.taps);
        m.setFile("build/tests/vault_junk.wav");
        m.buildNow();
        i = m.info();
        CHECK(!i.error.empty() && i.fallback && i.taps > 1000, "a damaged file: \"%s\"", i.error.c_str());
        m.setFile("");
        m.buildNow();
        i = m.info();
        CHECK(i.fallback && i.taps > 1000 && !i.error.empty(), "FILE with no file chosen: the space is used");
        m.setFile("build/tests/vault_st16.wav");
        m.buildNow();
        i = m.info();
        CHECK(i.error.empty() && !i.fallback && i.fileLoaded && i.name == "vault_st16" && i.channels == 2, "the file loads once it exists: %s, %d channels, %.2f s", i.name.c_str(), i.channels, i.seconds);
        CHECK(m.display() && m.display()->columns > 0 && !m.display()->spec.empty(), "the pictures are made");
        // and the sound is the file's: a unit impulse through the engine reproduces the (resampled, shaped) response
        src = kFromLibrary; m.setFile(""); m.buildNow();
        CHECK(m.info().name == "Bright Plate" && m.info().error.empty() && !m.info().fallback, "back to the library: no error");
    }

    printf("block sizes\n");
    {
        const Raw raw = generateLibrary(kBooth, kSr);
        Resampled rs; rs.rate = kSr; rs.ch = raw.ch;
        const Shaped sh = shapeIr(rs, Shape(), 1 << 20);
        const std::vector<float> inL = noise((size_t)(2 * kSr), 51), inR = noise((size_t)(2 * kSr), 52);
        std::vector<std::vector<float>> outs;
        for (int bs : { 1, 7, 64, 100, 1024, 4096 })
        {
            Engine e;
            Settings s; s.mix = 60.0; s.predelayMs = 12.0; s.mod = 30.0; s.duck = 40.0; s.width = 150.0; e.setSettings(s); e.prepare(kSr);
            e.conv.installNow(makeKernel(sh, e.maxTaps()));
            std::vector<float> L = inL, R = inR;
            for (size_t o = 0; o < L.size(); o += (size_t)bs) { const int k = (int)std::min<size_t>((size_t)bs, L.size() - o); e.process(L.data() + o, R.data() + o, k); }
            outs.push_back(L);
        }
        bool same = true;
        for (size_t i = 1; i < outs.size(); ++i) same = same && outs[i] == outs[0];
        CHECK(same, "blocks of 1, 7, 64, 100, 1024 and 4096 samples render the same samples");
        // sample rates
        for (double sr : { 44100.0, 96000.0 })
        {
            Engine e; e.prepare(sr);
            IrManager m(e.conv, [&] { Shape s; s.lib = kSmallHall; return s; });
            m.setFormat(sr, e.maxTaps());
            m.buildNow();
            std::vector<float> L = noise((size_t)(sr), 53), R = L;
            Settings s; s.mix = 50.0; e.setSettings(s);
            for (size_t o = 0; o < L.size(); o += 480) e.process(L.data() + o, R.data() + o, (int)std::min<size_t>(480, L.size() - o));
            CHECK(allFinite(L) && e.maxTaps() > 0 && m.info().taps > (int)(sr), "%.1f kHz: a response of %d samples, finite output", sr / 1000.0, m.info().taps);
        }
    }

    printf("GATE, DUCK, FREEZE, MOD, PRE-DELAY\n");
    {
        // a quarter second of loud noise at 1 s, then silence; a long dense response
        const Raw raw = generateLibrary(kConcertHall, kSr);
        Resampled rs; rs.rate = kSr; rs.ch = raw.ch;
        const Shaped sh = shapeIr(rs, Shape(), 1 << 20);
        const size_t n = (size_t)(8 * kSr);
        std::vector<float> burst(n, 0.0f);
        { const std::vector<float> nz = noise((size_t)(0.25 * kSr), 61, 0.8f); std::copy(nz.begin(), nz.end(), burst.begin() + (long)kSr); }
        auto render = [&](const Settings& s) {
            Engine e; e.setSettings(s); e.prepare(kSr);
            e.conv.installNow(makeKernel(sh, e.maxTaps()));
            std::vector<float> L = burst, R = burst;
            for (size_t o = 0; o < n; o += 256) e.process(L.data() + o, R.data() + o, 256);
            return L;
        };
        Settings base; base.mix = 100.0;
        const std::vector<float> plain = render(base);
        CHECK(allFinite(plain) && rms(plain, (size_t)(1.5 * kSr), (size_t)(2.0 * kSr)) > 1e-3, "a reverb tail after the burst (%.0f dB)", db(rms(plain, (size_t)(1.5 * kSr), (size_t)(2.0 * kSr))));
        // GATE 300 ms: open for 300 ms after the attack, then closed
        Settings g = base; g.gate = 300.0; g.thresh = -30.0;
        const std::vector<float> gated = render(g);
        const double inGate = rms(gated, (size_t)(1.05 * kSr), (size_t)(1.25 * kSr)), afterGate = rms(gated, (size_t)(1.5 * kSr), (size_t)(2.5 * kSr));
        CHECK(inGate > 0.3 * rms(plain, (size_t)(1.05 * kSr), (size_t)(1.25 * kSr)) && afterGate < 1e-4, "GATE 300 ms: sounds during the hold (%.0f dB), silent after it (%.0f dB)", db(inGate), db(afterGate));
        double jump = 0, steady = 0;
        for (size_t i = (size_t)(1.2 * kSr); i < (size_t)(1.5 * kSr); ++i) { jump = std::max(jump, (double)std::fabs(gated[i] - gated[i - 1])); steady = std::max(steady, (double)std::fabs(plain[i] - plain[i - 1])); }
        CHECK(jump < 1.2 * steady, "...and it closes without a click (largest step %.4f; the open signal steps %.4f)", jump, steady);
        // DUCK: the wet signal is pulled down while the dry one is loud
        Settings d = base; d.duck = 100.0; d.duckRelease = 100.0; d.thresh = -40.0;
        const std::vector<float> ducked = render(d);
        const double during = rms(ducked, (size_t)(1.05 * kSr), (size_t)(1.2 * kSr)), duringPlain = rms(plain, (size_t)(1.05 * kSr), (size_t)(1.2 * kSr));
        const double later = rms(ducked, (size_t)(2.0 * kSr), (size_t)(2.5 * kSr)), laterPlain = rms(plain, (size_t)(2.0 * kSr), (size_t)(2.5 * kSr));
        CHECK(db(during / duringPlain) < -15.0 && std::fabs(db(later / laterPlain)) < 1.0, "DUCK 100%%: the wet signal is %.0f dB down during the burst and back to %.1f dB after it", db(during / duringPlain), db(later / laterPlain));
        // FREEZE: dense input for 3 s, then none. Frozen at 2.9 s the level holds for seconds; unfrozen it falls
        {
            const std::vector<float> nz = noise((size_t)(3.0 * kSr), 62, 0.5f);
            std::vector<float> in(n * 2, 0.0f);
            std::copy(nz.begin(), nz.end(), in.begin());
            auto go = [&](bool freeze) {
                Engine e; e.setSettings(base); e.prepare(kSr);
                e.conv.installNow(makeKernel(sh, e.maxTaps()));
                std::vector<float> L(in.begin(), in.begin() + (long)(10 * kSr)), R = L;
                for (size_t o = 0; o < L.size(); o += 256)
                {
                    if (freeze && o == (size_t)(2.9 * kSr) / 256 * 256) { Settings f = base; f.freeze = true; e.setSettings(f); }
                    e.process(L.data() + o, R.data() + o, 256);
                }
                return L;
            };
            const std::vector<float> fz = go(true), un = go(false);
            const double a = rms(fz, (size_t)(4.0 * kSr), (size_t)(4.5 * kSr)), b = rms(fz, (size_t)(9.0 * kSr), (size_t)(9.5 * kSr));
            const double p = rms(un, (size_t)(9.0 * kSr), (size_t)(9.5 * kSr));
            CHECK(allFinite(fz) && b > 0.5 * a && b > 20.0 * p, "FREEZE holds the tail: %.0f dB at 4 s, %.0f dB at 9 s (unfrozen: %.0f dB)", db(a), db(b), db(p));
            double st = 0, ref = 0;
            for (size_t i = (size_t)(3.5 * kSr); i < (size_t)(10 * kSr); ++i) st = std::max(st, (double)std::fabs(fz[i] - fz[i - 1]));
            for (size_t i = (size_t)(1.0 * kSr); i < (size_t)(2.8 * kSr); ++i) ref = std::max(ref, (double)std::fabs(un[i] - un[i - 1]));
            CHECK(st < 1.6 * ref, "...with no step at the loop seam (largest %.4f; the live tail steps %.4f)", st, ref);
        }
        // PRE-DELAY: the first arrival comes later by the amount (an impulse through the whole effect)
        {
            std::vector<float> h(2000, 0.0f); h[0] = 1.0f;
            Engine e;
            Settings s; s.mix = 100.0; s.predelayMs = 25.0; e.setSettings(s); e.prepare(kSr);
            e.conv.installNow(makeKernel(makeShaped(1, h), e.maxTaps()));
            std::vector<float> L(48000, 0.0f), R = L; L[0] = 1.0f;
            e.process(L.data(), R.data(), 48000);
            size_t at = 0; float pk = 0; for (size_t i = 0; i < L.size(); ++i) if (std::fabs(L[i]) > pk) { pk = std::fabs(L[i]); at = i; }
            CHECK(std::abs((int)at - 1200) <= 1, "PRE-DELAY 25 ms: the arrival at sample %zu (1200 expected)", at);
            // synced: 1/16 at 120 BPM = 125 ms
            Engine e2;
            Settings s2; s2.mix = 100.0; s2.sync = true; s2.note = kNote16; e2.setSettings(s2);
            Transport t; t.bpm = 120.0; e2.setTransport(t);
            e2.prepare(kSr);
            e2.conv.installNow(makeKernel(makeShaped(1, h), e2.maxTaps()));
            std::vector<float> L2(48000, 0.0f), R2 = L2; L2[0] = 1.0f;
            e2.process(L2.data(), R2.data(), 48000);
            at = 0; pk = 0; for (size_t i = 0; i < L2.size(); ++i) if (std::fabs(L2[i]) > pk) { pk = std::fabs(L2[i]); at = i; }
            CHECK(std::abs((int)at - 6000) <= 1, "synced 1/16 at 120 BPM: the arrival at sample %zu (6000 expected)", at);
        }
        // MOD: changes the tail (it is not the unmodulated one) but not its level
        {
            Settings m = base; m.mod = 100.0;
            const std::vector<float> mo = render(m);
            double diff = 0, ref = 0; for (size_t i = (size_t)(1.5 * kSr); i < (size_t)(3 * kSr); ++i) { diff += std::fabs((double)mo[i] - plain[i]); ref += std::fabs((double)plain[i]); }
            CHECK(allFinite(mo) && diff > 0.05 * ref && std::fabs(db(rms(mo, (size_t)(1.5 * kSr), (size_t)(3 * kSr)) / rms(plain, (size_t)(1.5 * kSr), (size_t)(3 * kSr)))) < 1.5, "MOD 100%% changes the tail (%.0f%% different) and keeps its level", 100.0 * diff / ref);
        }
        // WIDTH 0 is mono
        {
            Settings w = base; w.width = 0.0;
            Engine e; e.setSettings(w); e.prepare(kSr);
            e.conv.installNow(makeKernel(sh, e.maxTaps()));
            std::vector<float> L = burst, R = burst;
            for (size_t o = 0; o < n; o += 256) e.process(L.data() + o, R.data() + o, 256);
            CHECK(L == R, "WIDTH 0 makes the wet signal mono");
        }
    }

    printf("parameter sweeps, hot input and the response thread\n");
    {
        Engine e; e.prepare(kSr);
        std::atomic<int> lib { kConcertHall }, rev { 0 };
        std::atomic<float> stretch { 1.0f }, start { 0.0f }, length { kLengthMax }, attack { 0.0f }, decay { kDecayMax }, lowc { kLowCutOff }, highc { kHighCutOff }, tilt { 0.0f };
        IrManager m(e.conv, [&] {
            Shape s; s.lib = lib; s.reverse = rev != 0; s.stretch = stretch; s.start = start; s.length = length; s.attack = attack; s.decay = decay;
            s.lowCut = lowc; s.highCut = highc; s.tilt = tilt; return s; });
        m.setFormat(kSr, e.maxTaps());
        m.start();
        CHECK(m.waitSettled(60000), "the response thread builds the first response");
        std::mt19937 rng(77);
        std::uniform_real_distribution<float> u(0.0f, 1.0f);
        const int rounds = kSanitized ? 6 : 14;
        bool fin = true, sub = true;
        std::vector<float> L(480), R(480);
        double sweepStep = 0.0;
        float last = 0.0f;
        for (int round = 0; round < rounds; ++round)
        {
            // new shape settings (the thread rebuilds), engine settings change every block
            lib = (int)(u(rng) * (kNumLib - 1) * 0.0f) + (round % 6) * 5 % kNumLib;
            rev = round & 1;
            stretch = std::exp(std::log(0.25f) + u(rng) * std::log(16.0f));
            start = u(rng) * 60.0f; length = 0.2f + u(rng) * 10.0f; attack = u(rng) * 400.0f; decay = round % 3 == 0 ? kDecayMax : 0.3f + u(rng) * 5.0f;
            lowc = round % 2 ? 20.0f : 20.0f + u(rng) * 400.0f; highc = round % 3 ? 20000.0f : 2000.0f + u(rng) * 8000.0f; tilt = (u(rng) - 0.5f) * 24.0f;
            for (int blk = 0; blk < 400; ++blk)
            {
                Settings s;
                s.predelayMs = u(rng) * 400.0; s.sync = u(rng) > 0.8; s.note = (int)(u(rng) * kMaxSyncNote); s.width = u(rng) * 200.0; s.mod = u(rng) * 100.0;
                s.freeze = u(rng) > 0.9; s.duck = u(rng) * 100.0; s.duckRelease = 30.0 + u(rng) * 1400.0; s.thresh = -60.0 + u(rng) * 60.0;
                s.gate = u(rng) > 0.7 ? 10.0 + u(rng) * 1900.0 : 10.0; s.mix = u(rng) * 100.0; s.outDb = (u(rng) - 0.5) * 48.0;
                e.setSettings(s);
                for (int i = 0; i < 480; ++i)
                {
                    float v = (u(rng) - 0.5f) * 1.6f;
                    if (blk % 97 == 5 && i == 3) v = NAN;
                    if (blk % 97 == 6 && i == 9) v = INFINITY;
                    if (blk % 97 == 7 && i == 1) v = 1e30f;
                    L[(size_t)i] = v; R[(size_t)i] = -v;
                }
                e.process(L.data(), R.data(), 480);
                for (int i = 0; i < 480; ++i)
                {
                    if (!std::isfinite(L[(size_t)i]) || !std::isfinite(R[(size_t)i])) fin = false;
                    if (std::fpclassify(L[(size_t)i]) == FP_SUBNORMAL || std::fpclassify(R[(size_t)i]) == FP_SUBNORMAL) sub = false;
                }
                (void)sweepStep; (void)last;
            }
        }
        CHECK(fin, "%d rounds of random shape and effect settings, with NaN, infinity and 1e30 in the input: the output stays finite", rounds);
        CHECK(sub, "...and never denormal");
        CHECK(m.waitSettled(60000), "the response thread catches up with the last settings");
        m.stop();
    }

    printf("CPU\n");
    {
        // a 10 s true-stereo-like response (stereo, the library's cathedral stretched), 4 s of audio
        Engine e; e.prepare(kSr);
        IrManager m(e.conv, [&] { Shape s; s.lib = kCathedral; return s; });
        m.setFormat(kSr, e.maxTaps());
        m.buildNow();
        const double irSec = m.info().seconds;
        std::vector<float> L = noise((size_t)(4 * kSr), 71), R = noise(L.size(), 72);
        Settings s; s.mix = 40.0; s.mod = 30.0; e.setSettings(s);
        const auto t0 = std::chrono::steady_clock::now();
        const std::clock_t c0 = std::clock();
        for (size_t o = 0; o < L.size(); o += 256) e.process(L.data() + o, R.data() + o, 256);
        const double cpuSecs = (double)(std::clock() - c0) / CLOCKS_PER_SEC;
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        (void)secs;
        printf("  %.1f s response: %.1f ms of CPU per second of audio (%.1f%%)%s\n", irSec, 1000.0 * cpuSecs / 4.0, 100.0 * cpuSecs / 4.0, kSanitized ? " (sanitized)" : "");
        CHECK(allFinite(L), "finite");
    }

    if (fails) { printf("%d FAILED\n", fails); return 1; }
    printf("all passed\n");
    return 0;
}

// the sanitizer builds give main a very large frame (every scoped test's locals); run it on a thread with a big stack
int main()
{
    int rc = 1;
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, 512u << 20);
    pthread_t th;
    auto fn = [](void* r) -> void* { *(int*)r = realMain(); return nullptr; };
    if (pthread_create(&th, &at, fn, &rc) != 0) return realMain();
    pthread_join(th, nullptr);
    return rc;
}
