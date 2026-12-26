// Each OPL preset through pump PHASE (its PC CARD 2-OP, CHIP on) and through this one: level, peak, and the difference in each
// octave from 31 Hz up (dB); the level is 1 dB lower here by the engine's trim.
// gcc -O2 -w -DPLAT_HOST -I$FM1_BASE/include -c ocmp_fm1.c ../../app/zip_frames.c && g++ -std=c++17 -O2 -w -I../../../common ocmp.cpp ocmp_fm1.o zip_frames.o -lm -lpthread
#include "../../../plugins/phase/PhaseEngine.hpp"
#include <cstdio>
#include <cstring>
#include <vector>
#include <complex>
using namespace pump; using namespace pump::phase;
#include "../opl.inc"
extern "C" { void fm_go(int p, float *out, int n, const int *ev, int nev); int fm_np(void); const char *fm_nm(int); float fm_v(int p, int i); }
static std::vector<double> bands(const std::vector<float> &x)
{
    const int N = 4096; std::vector<double> o(9, 1e-14);
    for (size_t s = 0; s + N <= x.size(); s += N / 2) {
        std::vector<std::complex<double>> a(N);
        for (int i = 0; i < N; i++) a[i] = x[s + i] * (0.5 - 0.5 * cos(2 * M_PI * i / N));
        for (int i = 1, j = 0; i < N; i++) { int b = N >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap(a[i], a[j]); }
        for (int l = 2; l <= N; l <<= 1) { auto w = std::polar(1.0, -2 * M_PI / l); for (int i = 0; i < N; i += l) { std::complex<double> q = 1; for (int k = 0; k < l / 2; k++) { auto u = a[i + k], v = a[i + k + l / 2] * q; a[i + k] = u + v; a[i + k + l / 2] = u - v; q *= w; } } }
        for (int k = 2; k < N / 2; k++) { int b = (int)std::floor(std::log2(k * 44100.0 / N / 31.25)); if (b >= 0 && b < 9) o[(size_t)b] += std::norm(a[k]); }
    }
    return o;
}
int main()
{
    const int n = 256 * 516, ev[] = {0,60,100, 11025,64,70, 13000,-60,0, 22050,-64,0, 24000,48,127, 40000,-48,0, 44100,55,90, 50000,59,90, 52000,-55,0, 66150,-59,0, 70000,72,120, 90000,-72,0}, ne = sizeof ev / 12;
    auto ps = oplParams();
    for (int p = 0; p < fm_np(); p++) {
        std::vector<float> a(n), b(n), r(n), val; fm_go(p, a.data(), n, ev, ne);
        for (auto &x : params()) val.push_back(x.def);
        for (size_t i = 0; i < ps.size(); i++) for (int k = 0; k < kNumParams; k++) if (!strcmp(params()[(size_t)k].symbol, ps[i].symbol)) val[(size_t)k] = fm_v(p, (int)i);
        auto pv = [&](int i) { return (double)val[(size_t)i]; };
        Settings s;
        s.engine = kPc2; s.algo = (int)pv(kAlgo); s.feedback = (int)pv(kFeedback); s.chip = true;
        s.tone = pv(kTone) * 0.01; s.lfoRate = pv(kLfoRate); s.lfoAm = pv(kLfoAm) * 0.01; s.lfoPm = pv(kLfoPm) * 0.01;
        s.wheelVib = pv(kWheelVib) * 0.01; s.voices = (int)pv(kVoices); s.voiceMode = (int)pv(kVoiceMode);
        s.glide = pv(kGlide); s.bend = pv(kBend); s.transpose = (int)pv(kTranspose); s.volumeDb = pv(kVolume);
        s.pitchEnv = pv(kPitchEnv); s.pitchDecay = pv(kPitchDecay) * 0.001;
        for (int k = 0; k < 2; k++) {
            OpSettings &o = s.op[k];
            o.wave = (int)pv(op(k, kOpWave)); o.ratio = (int)pv(op(k, kOpRatio)); o.fine = pv(op(k, kOpFine)); o.detune = pv(op(k, kOpDetune)); o.level = pv(op(k, kOpLevel));
            o.a = pv(op(k, kOpA)) * 0.001; o.d = pv(op(k, kOpD)) * 0.001; o.s = pv(op(k, kOpS)) * 0.01; o.r = pv(op(k, kOpR)) * 0.001;
            o.vel = pv(op(k, kOpVel)) * 0.01; o.am = pv(op(k, kOpAm)) >= 0.5; o.fixed = pv(op(k, kOpFixed)) >= 0.5;
        }
        Engine e; e.setSettings(s); e.prepare(44100, 256);
        for (int o = 0; o < n; o += 256) {
            std::vector<synth::Midi> m;
            for (int k = 0; k < ne; k++) if (ev[3 * k] >= o && ev[3 * k] < o + 256) { int q = ev[3 * k + 1]; m.push_back({0u, (uint8_t)(q < 0 ? 0x80 : 0x90), (uint8_t)abs(q), (uint8_t)ev[3 * k + 2]}); }
            e.process(b.data() + o, r.data() + o, 256, m.data(), (int)m.size());
        }
        auto A = bands(a), B = bands(b); double sa = 0, sb = 0, top = 0; float pk = 0;
        for (int i = 0; i < n; i++) { sa += a[i] * a[i]; sb += b[i] * b[i]; pk = std::max(pk, std::fabs(a[i])); }
        for (double x : B) top = std::max(top, x);
        printf("%-16s %+.1f dB pk %.2f |", fm_nm(p), 10 * log10(sa / sb), pk);
        for (int i = 0; i < 9; i++) if (B[i] > top * 1e-5) printf(" %+5.1f", 10 * log10(A[i] / B[i])); else printf("     .");
        puts("");
    }
}
