// Each GLOSS preset through the plugin and through this one: level, peak, and the difference in each octave from 31 Hz up (dB), left and right together.
// "gcmp wav" writes /tmp/out/gloss-N-fm1.raw and -plugin.raw (f32 mono).
// gcc -O2 -w -DPLAT_HOST -I$FM1_BASE/include -c gcmp_fm1.c ../../app/zip_frames.c && g++ -std=c++17 -O2 -w -I../../../common gcmp.cpp gcmp_fm1.o zip_frames.o -lm -lpthread
#include "../../../plugins/gloss/GlossEngine.hpp"
#include <cstdio>
#include <cstring>
#include <vector>
#include <complex>
using namespace pump; using namespace pump::gloss;
extern "C" { extern float fm_r[]; void fm_go(int p, float *out, int n, const int *ev, int nev); int fm_np(void); const char *fm_nm(int); float fm_v(int p, int i); }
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
int main(int c, char **)
{
    const int n = 256 * 516, ev[] = {0,60,100, 11025,64,70, 13000,-60,0, 22050,-64,0, 24000,48,127, 40000,-48,0, 44100,55,90, 50000,59,90, 52000,-55,0, 66150,-59,0, 70000,72,120, 90000,-72,0}, ne = sizeof ev / 12;
    for (int p = 0; p < fm_np(); p++) {
        std::vector<float> a(n), b(n), r(n); fm_go(p, a.data(), n, ev, ne);
        auto pv = [&](int i) { return (double)fm_v(p, i); };
        Settings s;
        s.machine = (int)pv(kMachine); s.a = pv(kA) * .01; s.b = pv(kB) * .01; s.c = pv(kC) * .01; s.d = pv(kD) * .01; s.tune = pv(kTune); s.pitchEnv = pv(kPitchEnv); s.pitchTime = pv(kPitchTime) * .001; s.glide = pv(kGlide); s.mode = (int)pv(kMode);
        s.filterType = (int)pv(kFilterType); s.cutoff = pv(kCutoff); s.res = pv(kRes) * .01; s.filterEnv = pv(kFilterEnv) * .01; s.filterDecay = pv(kFilterDecay) * .001; s.keyTrack = pv(kKeyTrack) * .01;
        s.attack = pv(kAttack) * .001; s.decay = pv(kDecay) * .001; s.sustain = pv(kSustain) * .01; s.release = pv(kRelease) * .001; s.velAmp = pv(kVelAmp) * .01; s.drive = pv(kDrive) * .01; s.driveType = (int)pv(kDriveType);
        s.crushBits = pv(kCrushBits); s.crushRate = pv(kCrushRate); s.width = pv(kWidth) * .01; s.lfoShape = (int)pv(kLfoShape); s.lfoRate = pv(kLfoRate); s.lfoDepth = pv(kLfoDepth) * .01; s.lfoDest = (int)pv(kLfoDest); s.bendRange = pv(kBendRange); s.volumeDb = pv(kVolume);
        Engine e; e.setSettings(s); e.prepare(44100, 256);
        for (int o = 0; o < n; o += 256) {
            std::vector<synth::Midi> m;
            for (int k = 0; k < ne; k++) if (ev[3 * k] >= o && ev[3 * k] < o + 256) { int q = ev[3 * k + 1]; m.push_back({0u, (uint8_t)(q < 0 ? 0x80 : 0x90), (uint8_t)abs(q), (uint8_t)ev[3 * k + 2]}); }
            e.process(b.data() + o, r.data() + o, 256, m.data(), (int)m.size());
        }
        if (c > 1) for (int w = 0; w < 2; w++) { char f[80]; snprintf(f, 80, "/tmp/out/gloss-%02d-%s.raw", p, w ? "plugin" : "fm1"); FILE *o = fopen(f, "wb"); if (!o) { perror(f); return 1; } fwrite(w ? b.data() : a.data(), 4, n, o); fclose(o); }
        auto A = bands(a), B = bands(b), A2 = bands(std::vector<float>(fm_r, fm_r + n)), B2 = bands(r); double sa = 0, sb = 0, top = 0; float pk = 0, pb = 0;
        for (int i = 0; i < 9; i++) { A[i] += A2[i]; B[i] += B2[i]; }
        for (int i = 0; i < n; i++) { sa += a[i] * a[i] + fm_r[i] * fm_r[i]; sb += b[i] * b[i] + r[i] * r[i]; pk = std::max(pk, std::fabs(a[i])); pb = std::max(pb, std::fabs(b[i])); }
        for (double x : B) top = std::max(top, x);
        printf("%-16s %+5.1f dB pk %.2f (%.2f) |", fm_nm(p), 10 * log10(sa / sb), pk, pb);
        for (int i = 0; i < 9; i++) if (B[i] > top * 1e-4) printf(" %+5.1f", 10 * log10(A[i] / B[i])); else printf("     .");
        puts("");
    }
}
