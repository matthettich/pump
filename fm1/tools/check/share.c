/* GLOSS works in ZIP's and COIL's memory: what these play after it is what they play without it, and nothing of theirs is heard in it.
 * gcc -O2 -DPLAT_HOST -I$FM1_BASE/include share.c ../../app/zip_frames.c -lm */
#include "../../app/dsp.c"
#include "cores.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
static float A[256], B[256], x[2][256 * 200];
static const preset_t *const T[NENG] = {OR_PRESET, MO_PRESET, WO_PRESET, ZI_PRESET, CO_PRESET, AC_PRESET, OL_PRESET, GS_PRESET};
static void one(int first, int fp, int e, int p, float *o)
{
    int i;
    dsp_init(); dsp_set(first, T[first][fp].v, 1); for (i = 0; i < 300; i++) { if (i == 200) { dsp_midi(0x90, 50, 100); dsp_midi(0x90, 57, 100); } dsp_render(A, B, 256); }
    dsp_midi(0xB0, 120, 0); memset(cvv, 0, sizeof cvv); dsp_set(e, T[e][p].v, 1);        /* (a COIL spring wanders on from where it last was: not here) */ for (i = 0; i < 60; i++) dsp_render(A, B, 256);
    cr2[0].s = 0xC011u; cr2[1].s = 0x5C011u; zc.rng.s = 0x9E3779B9u; cc.rng.s = 0xC011A5u; gs.rng.s = 0x6105u; gs.lph = gs.wph = 0.0f; gs.count = 0; vm.count = 0;
    dsp_midi(0x90, 48, 100); dsp_midi(0x90, 60, 100);
    for (i = 0; i < 200; i++) { dsp_render(A, B, 256); memcpy(o + i * 256, A, sizeof A); }
}
int main(void)
{
    static const struct { int e, p, f, fp; } S[] = {{ENG_COIL, 7, ENG_GLOSS, 16}, {ENG_COIL, 16, ENG_GLOSS, 19}, {ENG_ZIP, 6, ENG_GLOSS, 16}, {ENG_ZIP, 1, ENG_GLOSS, 20}, {ENG_OPL, 3, ENG_GLOSS, 19}, {ENG_GLOSS, 16, ENG_COIL, 7}, {ENG_GLOSS, 19, ENG_ZIP, 6}, {ENG_GLOSS, 18, ENG_ZIP, 1}};
    int s, i, bad = 0;
    for (s = 0; s < 8; s++) {
        double d = 0, m = 0, e0 = 0, e1 = 0;
        one(ENG_MODAL, 1, S[s].e, S[s].p, x[0]);
        one(S[s].f, S[s].fp, S[s].e, S[s].p, x[1]);
        for (i = 0; i < 256 * 200; i++) { d = fmax(d, fabs(x[0][i] - x[1][i])); m = fmax(m, fabs(x[0][i])); e0 += x[0][i] * x[0][i]; e1 += x[1][i] * x[1][i]; }
        printf("engine %d preset %d after %d: peak %.2f, differs by %.5f at most, level by %.2f dB\n", S[s].e, S[s].p, S[s].f, m, d, 10 * log10(e1 / e0)); if (!(m > 0.01) || d > (S[s].e == ENG_GLOSS ? 0.05 : 1e-6)) { puts("  WRONG"); bad++; }
    }
    printf("failures: %d\n", bad); return bad != 0;
}
