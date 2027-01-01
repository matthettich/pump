/* the low end (r76): what low_run lets through of the sides' sum and of their difference; the bass under a kick, and back; the ceiling
 * holding still over a low note instead of following its waves.
 * gcc -O2 -w -DPLAT_HOST -I$FM1_BASE/include low.c ../../app/zip_frames.c -lm */
#include "../../app/dsp.c"
#include "cores.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
static int bad;
static void fail(int c, const char *s) { if (c) { bad++; printf("FAILED: %s\n", s); } }
static void through(double f, double *mid, double *side)
{
    double w = 2 * M_PI * f / 44100, em = 0, es = 0, n = 0; float L[CH], R[CH]; int c, i;
    memset(&lo, 0, sizeof lo);
    for (c = 0; c < 3 * 44100 / CH; c++) {
        for (i = 0; i < CH; i++) { double t = c * CH + i; L[i] = (float)(sin(w * t) + 0.5 * cos(w * t)); R[i] = (float)(sin(w * t) - 0.5 * cos(w * t)); }
        low_run(L, R);
        if (c > 44100 / CH) for (i = 0; i < CH; i++) { double m = 0.5 * (L[i] + R[i]), s = 0.5 * (L[i] - R[i]); em += m * m; es += s * s; n++; if (!isfinite(L[i])) bad++; }
    }
    *mid = 10 * log10(em / n * 2 + 1e-30); *side = 10 * log10(es / n * 8 + 1e-30);
}
int main(void)
{
    static const double F[] = {10, 20, 28, 41, 65, 100, 200, 1000, 10000}; double m, s; float L[CH], R[CH]; int k, i, c;
    dsp_init();
    for (k = 0; k < 9; k++) { through(F[k], &m, &s); printf("%6.0f Hz: the sum %6.2f dB, the difference %6.2f dB\n", F[k], m, s);
        if (F[k] == 10) fail(m > -15, "10 Hz is gone"); if (F[k] == 28) fail(fabs(m + 3) > 0.3, "28 Hz: -3 dB"); if (F[k] == 41) fail(m < -1, "E1 stays");
        if (F[k] == 100) fail(fabs(s + 3) > 0.3, "the difference: -3 dB at 100 Hz"); if (F[k] == 65) fail(s > -7, "the lows are in the middle"); if (F[k] >= 200) fail(m < -0.05 || s < -0.3, "all else as it was"); }
    memset(&lo, 0, sizeof lo); for (c = 0; c < 4000; c++) { memset(L, 0, sizeof L); memset(R, 0, sizeof R); if (!c) L[0] = 1; low_run(L, R); }
    fail(lo.m1 != 0 || lo.m2 != 0 || lo.s1 != 0 || lo.s2 != 0, "silence leaves nothing behind");
    {   /* the bass alone, then under a kick: down at once, back within the kick's length, no step in its level */
        double top = 0, low = 9, back = 0, bend = 0, was = 0, e; static const bass_set_t B = BASS_DEFAULTS;
        dsp_kit = (drum_set_t){{0}, 40, 75, 0, {{0}}}; dsp_bass = B; dsp_bass.hold = 64; dsp_bass.drive = 0; dsp_bass.punch = 0; drums_quiet(); bass_hit(45, 1, 0);
        for (c = 0; c < 2400; c++) {
            if (c == 600) { drum_hit(DR_KICK, 1, 0); dv[DR_KICK].on = 0; }       /* (its push, without its sound) */
            memset(L, 0, sizeof L); memset(R, 0, sizeof R); drums_run(L, R); e = bs.k1;
            if (c < 600) top = fmax(top, e); else if (c < 620) low = fmin(low, e); if (c == 2399) back = e;
            if (c > 600) bend = fmax(bend, fabs(e - was)); was = e;
        }
        printf("the bass under a kick: %.2f of its level, back at %.2f after 1.3 s, at most %.3f a chunk\n", low, back, bend);
        fail(top != 1 || low > 0.5 || low < 0.3, "the bass makes way"); fail(back < 0.999, "and comes back"); fail(bend > 0.26, "in a step");
        drums_quiet(); fail(bs.k1 != 1 && (drums_run(L, R), bs.k1 != 1), "quiet: at its level");
    }
    {   /* a 45 Hz note 6 dB over the ceiling: turned down once, and then still */
        double gmin = 9, gmax = 0, pk = 0; float g;
        for (c = 0; c < 3000; c++) { for (i = 0; i < CH; i++) L[i] = R[i] = (float)(1.8 * sin(2 * M_PI * 45 * (c * CH + i) / 44100.0)); limit(L, R);
            if (c > 1500) for (i = 0; i < CH; i++) { pk = fmax(pk, fabs(L[i])); } if (c > 1500) { int j = (c * CH - CH + CH / 2); double x = fabs(1.8 * sin(2 * M_PI * 45 * j / 44100.0)); if (x > 0.5) { g = (float)(fabs(L[CH / 2]) / x); gmin = fmin(gmin, g); gmax = fmax(gmax, g); } } }
        printf("a low note over the ceiling: peak %.3f, its level moves %.2f dB\n", pk, 20 * log10(gmax / gmin));
        fail(pk > 0.892, "over the ceiling"); fail(20 * log10(gmax / gmin) > 0.1, "the ceiling follows the wave");
    }
    printf("failures: %d\n", bad); return bad != 0;
}
