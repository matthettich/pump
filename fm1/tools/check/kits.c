/* the kits to listen to: each alone for two bars, then two more under a synth line, the kick pushing it down.
 * gcc -O2 -DPLAT_HOST -I$FM1_BASE/include kits.c ../../app/zip_frames.c -lm; writes DIR/kit-NAME.wav */
#include "../../app/dsp.c"
#include "cores.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
/* a step a letter: . nothing, o soft, x a hit, X an accent, 2 3 4 so many in the step */
static const char *const BEAT[4][NDRUM] = {
    {"X.....x...X.....X..x..x...X..o..", "....X.......X.......X.......X..o", "x.x.x.X.x.x.x.X.x.x.x.X.x.xox.X.", "..............x........x..x...o."},
    {"X...X...X...X...X...X...X...X.o.", "....X.......X.......X..o....X...", "o.X.o.X.o.X.o.X.o.X.o.X.o2X.o.X.", "...x..x....x..x....x..x...x.x..x"},
    {"X..o..x...X..o..X.....x..oX...2.", "....X..o....X.o.....X..3....X.o2", "x2x.xx3xx.x2x.xXx.x4x.x2xx3.x2xX", "...x......2..x.....x..x....3..x."},
    {"X.....X..X......X..2..X...X..3..", "....X....o..X..o....X.......X.32", "xx.x4.xx.x2xx.x.xx.x8.xx.x2x4.x.", "..x....x...2..x.....x..3..x....4"}};
static const int BPM[4] = {112, 128, 142, 134}, ENG_[4] = {ENG_WOB, ENG_COIL, ENG_ORBIT, ENG_ZIP};
static const char *const TUNE[4] = {"a.....a..c......a.....a..d..e...", "a..a..c..a..e..c..a..a..g..e..c.", "a.......d.....c.a......g..e.....", "a...............c.......d......."};
int main(int c, char **v)
{
    static const preset_t *const T[NENG] = {OR_PRESET, MO_PRESET, WO_PRESET, ZI_PRESET, CO_PRESET, AC_PRESET, OL_PRESET, GS_PRESET};
    int k, n, i;
    for (k = 0; k < NKIT; k++) {
        char f[200]; FILE *o; double step = 44100.0 * 60 / BPM[k & 3] / 4, peak = 0, sum[2] = {0, 0}; long at = 0, len = (long)(step * 64) + 44100; int st = -1, sub[NDRUM] = {0}, last = -1; double next[NDRUM] = {0}, gap[NDRUM] = {0}; float L[CH], R[CH];
        unsigned h[11];
        snprintf(f, sizeof f, "%s/kit-%d-%s.wav", c > 1 ? v[1] : ".", k + 1, KIT_NAME[k]); o = fopen(f, "wb");
        if (!o) { perror(f); return 1; }
        dsp_init(); dsp_set(ENG_[k & 3], T[ENG_[k & 3]][0].v, 1); memset(dv, 0, sizeof dv); memset(dsp_kit.kit, k, sizeof dsp_kit.kit); dsp_kit.level = 62; dsp_kit.pump = 60; duck_to = duck_now = 0;
        { float a[256], b[256]; dsp_render(a, b, 256); dsp_render(a, b, 256); }
        h[0] = 0x46464952; h[1] = 36 + (unsigned)len / CH * CH * 4; h[2] = 0x45564157; h[3] = 0x20746d66; h[4] = 16; h[5] = 1 | 2 << 16; h[6] = 44100; h[7] = 176400; h[8] = 4 | 16 << 16; h[9] = 0x61746164; h[10] = (unsigned)len / CH * CH * 4; fwrite(h, 4, 11, o);
        for (at = 0; at + CH <= len; at += CH) {
            int s = (int)(at / step); double sw = (s & 1) ? 0.12 * step : 0;
            if (s != st && at >= s * step + sw && s < 64) {
                st = s;
                for (n = 0; n < NDRUM; n++) { char q = BEAT[k & 3][n][s & 31]; if (q == '.') continue; drum_hit(n, q == 'o' ? 0.45f : q == 'X' ? 1.0f : 0.78f, q == 'X'); if (q >= '2' && q <= '8') { sub[n] = q - '1'; gap[n] = step / (q - '0'); next[n] = at + gap[n]; } }
                if (s >= 32) { char q = TUNE[k & 3][s & 31]; if (q != '.') { static const int N[8] = {33, 0, 36, 38, 40, 0, 43}; int no = N[q - 'a'] + (ENG_[k & 3] == ENG_WOB ? 12 : ENG_[k & 3] == ENG_COIL ? 12 : ENG_[k & 3] == ENG_ORBIT ? 12 : 24); if (last >= 0) note_out(last); note_in(no, 0.8f); last = no; } }
                if (s == 63 && last >= 0) note_out(last);
            }
            for (n = 0; n < NDRUM; n++) if (sub[n] && at >= next[n]) { drum_hit(n, 0.7f - 0.06f * sub[n], 0); sub[n]--; next[n] += gap[n]; }
            { static float a[256], b[256]; static int have; if (at % 256 == 0) { dsp_render(a, b, 256); have = 0; } memcpy(L, a + have, sizeof L); memcpy(R, b + have, sizeof R); have += CH; if (have > 256 - CH) have = 256 - CH; }
            for (i = 0; i < CH; i++) { short q[2]; double a = L[i], b = R[i]; peak = fmax(peak, fmax(fabs(a), fabs(b))); sum[s >= 32] += a * a; a = tanh(a * 0.95); b = tanh(b * 0.95); q[0] = (short)(a * 32000); q[1] = (short)(b * 32000); fwrite(q, 2, 2, o); }
        }
        fclose(o); printf("%s: peak %.2f, drums %.1f dB, with the synth %.1f dB\n", KIT_NAME[k], peak, 10 * log10(sum[0] / (step * 32)), 10 * log10(sum[1] / (step * 32)));
        for (n = 0; n < NDRUM; n++) {      /* each lane alone: level and how long, and where its sound sits */
            double e = 0, p = 0, zc = 0; int lastq = 0; long t = 0; float pr = 0; memset(dv, 0, sizeof dv); drum_hit(n, 1, 0);
            for (at = 0; at < 44100; at += CH) { memset(L, 0, sizeof L); memset(R, 0, sizeof R); drums_run(L, R); for (i = 0; i < CH; i++) { float x = L[i] + R[i]; if (!isfinite(x)) { printf("not finite\n"); return 1; } p = fmax(p, fabs(x)); e += x * x; if (fabs(x) > 0.01) t = at + i; if (at < 4410 && (x > 0) != (pr > 0)) zc++; pr = x; (void)lastq; } }
            printf("   lane %d: peak %.2f, %.0f ms, about %.0f Hz\n", n, p, t / 44.1, zc / 0.2);
        }
    }
    return 0;
}
