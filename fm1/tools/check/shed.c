/* a note taken away for want of time, in every engine: it is gone in some 5 ms, without a click, and the others play on */
#include "../../app/dsp.c"
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "cores.h"
static float A[256], B[256], x[256 * 400];
static double top(int a, int b) { double m = 0; int i; for (i = a; i < b; i++) { double d = fabs((double)x[i] - 4.0 * x[i - 1] + 6.0 * x[i - 2] - 4.0 * x[i - 3] + x[i - 4]); if (d > m) m = d; } return m; }
int main(void)
{
    static const struct { int e, p; } S[] = {{ENG_ORBIT, 7}, {ENG_ORBIT, 0}, {ENG_MODAL, 12}, {ENG_MODAL, 0}, {ENG_ZIP, 6}, {ENG_COIL, 7}, {ENG_COIL, 16}, {ENG_OPL, 0}, {ENG_OPL, 16}, {ENG_GLOSS, 0}, {ENG_GLOSS, 14}, {ENG_GLOSS, 19}};
    static const preset_t *const T[NENG] = {OR_PRESET, MO_PRESET, WO_PRESET, ZI_PRESET, CO_PRESET, AC_PRESET, OL_PRESET, GS_PRESET};
    int s, i, k, n, bad = 0;
    for (s = 0; s < (int)(sizeof S / sizeof *S); s++) for (k = 0; k < 2; k++) {
        int v0, v1, at; double was, now;
        dsp_init(); dsp_set(S[s].e, T[S[s].e][S[s].p].v, 1); dsp_render(A, B, 256); dsp_render(A, B, 256);
        for (i = 0; i < 4; i++) dsp_midi(0x90, 48 + 5 * i, 100);
        for (n = 0; n < 400; n++) {
            if (n == 200) { v0 = dsp_view.voices; if (k) shed = 1; }
            if (n == 203) v1 = dsp_view.voices;
            dsp_render(A, B, 256); memcpy(x + n * 256, A, sizeof A);
            for (i = 0; i < 256; i++) if (!isfinite(A[i])) bad++;
        }
        was = top(120 * 256, 199 * 256); now = top(200 * 256, 212 * 256);
        printf("engine %d preset %d%s: voices %d -> %d, sharpest corner %.5f before, %.5f after\n", S[s].e, S[s].p, k ? ", one taken" : "", v0, v1, was, now);
        if (v1 != v0 - k || now > 2.0 * was + 0.002) { puts("  WRONG"); bad++; }
    }
    printf("failures: %d\n", bad);
    return bad != 0;
}
