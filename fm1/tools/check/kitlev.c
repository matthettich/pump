/* every drum of every kit struck alone: how loud (its loudest 100 ms, weighted by ear), its peak, how long it lasts and how bright it
 * is, beside the middle of its lane in all the kits. gcc -O2 -w -DPLAT_HOST -I$FM1_BASE/include kitlev.c ../../app/zip_frames.c -lm */
#include "../../app/dsp.c"
#include "cores.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
static int cmp(const void *a, const void *b) { double d = *(double *)a - *(double *)b; return d < 0 ? -1 : d > 0; }
static double lev[NKIT][NDRUM], pk[NKIT][NDRUM], len[NKIT][NDRUM], hz_[NKIT][NDRUM];
int main(void)
{
    int k, n, t, i, bad = 0;
    float L[CH], R[CH];
    dsp_init();
    for (k = 0; k < NKIT; k++) for (n = 0; n < NDRUM; n++) {
        double all = 0, p = 0, d = 0, e = 0, ln = 0, h1 = 0, best = 0, xo = 0; int blocks = 2 * SR / CH;
        for (t = 0; t < 24; t++) {       /* (they differ a little from hit to hit) */
            static double w[4096]; double x1 = 0, a1 = 0; int c;
            memset(dv, 0, sizeof dv); dsp_kit.kit[n] = (uint8_t)k; dsp_kit.level = 75; memset(dsp_kit.knob, 0, sizeof dsp_kit.knob);
            dl_have = 0; drum_hit(n, 0.78f, 0);
            for (c = 0; c < blocks; c++) {
                double s = 0;
                memset(L, 0, sizeof L); memset(R, 0, sizeof R); drums_run(L, R);
                for (i = 0; i < CH; i++) { double x = 0.5 * (L[i] + R[i]), y; if (fabs(x) > p) p = fabs(x); d += (x - xo) * (x - xo); e += x * x; xo = x;
                    a1 += 0.045 * (x - a1); y = x - 0.86 * a1; x1 = y; s += y * y; if (fabs(x) > 1e-3) { if ((c * CH + i) / SR > h1) h1 = (c * CH + i) / SR; } }        /* (lows count for less) */
                w[c] = s;
            }
            for (c = 0, best = 0; c < blocks - 138; c++) { double s = 0; for (i = 0; i < 138; i++) s += w[c + i]; if (s > best) best = s; if (c > 20) break; }
            all += best; ln += h1; h1 = 0;
        }
        lev[k][n] = 10 * log10(all / 24 / 4416 + 1e-12); pk[k][n] = p; len[k][n] = ln / 24; hz_[k][n] = SR / 6.2832 * sqrt(d / (e + 1e-20));
    }
    for (n = 0; n < NDRUM; n++) {
        double s[8], mid; for (k = 0; k < 8; k++) s[k] = lev[k][n]; qsort(s, 8, sizeof *s, cmp); mid = 0.5 * (s[3] + s[4]);
        printf("-- lane %d: the first eight %.1f to %.1f dB, middle %.1f\n", n, s[0], s[7], mid);
        for (k = 0; k < NKIT; k++) { int out = lev[k][n] < s[0] - 1 || lev[k][n] > s[7] + 1; printf("%-9s %6.1f dB (%+5.1f)  peak %.2f  %.2f s  %5.0f Hz%s\n", KIT_NAME[k], lev[k][n], lev[k][n] - mid, pk[k][n], len[k][n], hz_[k][n], out ? "  FAIL: out of the others' range" : ""); bad += out; }
    }
    return bad != 0;
}
