/* GLOSS works in ZIP's and COIL's memory, and MODAL's voices lie in it since r74: what each plays after another is what it plays
 * after ORBIT, which uses none of it, and nothing of the other's is heard in it. Last, ZIP, another engine and the same ZIP preset again.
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
    cr2[0].s = 0xC011u; cr2[1].s = 0x5C011u; zc.rng.s = 0x9E3779B9u; cc.rng.s = 0xC011A5u; gs.rng.s = 0x6105u; gs.lph = gs.wph = 0.0f; gs.count = 0; vm.count = 0; m_vib = 0.0f;
    dsp_midi(0x90, 48, 100); dsp_midi(0x90, 60, 100);
    for (i = 0; i < 200; i++) { dsp_render(A, B, 256); memcpy(o + i * 256, A, sizeof A); }
}
int main(void)
{
    static const struct { int e, p, f, fp; } S[] = {{ENG_COIL, 7, ENG_GLOSS, 16}, {ENG_COIL, 16, ENG_GLOSS, 19}, {ENG_ZIP, 6, ENG_GLOSS, 16}, {ENG_ZIP, 1, ENG_GLOSS, 20}, {ENG_OPL, 3, ENG_GLOSS, 19}, {ENG_GLOSS, 16, ENG_COIL, 7}, {ENG_GLOSS, 19, ENG_ZIP, 6}, {ENG_GLOSS, 18, ENG_ZIP, 1},
        {ENG_ZIP, 6, ENG_MODAL, 1}, {ENG_COIL, 7, ENG_MODAL, 12}, {ENG_OPL, 3, ENG_MODAL, 1}, {ENG_GLOSS, 16, ENG_MODAL, 12},
        {ENG_MODAL, 1, ENG_ZIP, 6}, {ENG_MODAL, 12, ENG_COIL, 7}, {ENG_MODAL, 0, ENG_GLOSS, 16}, {ENG_MODAL, 5, ENG_OPL, 3}};
    int s, i, bad = 0;
    for (s = 0; s < (int)(sizeof S / sizeof S[0]); s++) {
        double d = 0, m = 0, e0 = 0, e1 = 0;
        one(ENG_ORBIT, 1, S[s].e, S[s].p, x[0]);
        one(S[s].f, S[s].fp, S[s].e, S[s].p, x[1]);
        for (i = 0; i < 256 * 200; i++) { d = fmax(d, fabs(x[0][i] - x[1][i])); m = fmax(m, fabs(x[0][i])); e0 += x[0][i] * x[0][i]; e1 += x[1][i] * x[1][i]; }
        printf("engine %d preset %d after %d: peak %.2f, differs by %.5f at most, level by %.2f dB\n", S[s].e, S[s].p, S[s].f, m, d, 10 * log10(e1 / e0)); if (!(m > 0.01) || d > (S[s].e == ENG_GLOSS ? 0.05 : 1e-6)) { puts("  WRONG"); bad++; }
    }
    for (s = 0; s < 2; s++) {            /* the same ZIP preset again after ORBIT (its loops untouched) and after MODAL (its voices were in them) */
        int i2, k;
        dsp_init(); dsp_set(ENG_ZIP, ZI_PRESET[6].v, 1); dsp_midi(0x90, 48, 100); dsp_midi(0x90, 60, 100); for (i2 = 0; i2 < 200; i2++) dsp_render(A, B, 256);
        dsp_midi(0xB0, 120, 0); dsp_set(s ? ENG_MODAL : ENG_ORBIT, (s ? MO_PRESET : OR_PRESET)[1].v, 1);
        for (i2 = 0; i2 < 300; i2++) { if (i2 == 100) { dsp_midi(0x90, 50, 100); dsp_midi(0x90, 57, 100); dsp_midi(0x90, 62, 100); } dsp_render(A, B, 256); }
        dsp_midi(0xB0, 120, 0); dsp_set(ENG_ZIP, ZI_PRESET[6].v, 1); for (i2 = 0; i2 < 60; i2++) dsp_render(A, B, 256);
        zc.rng.s = 0x9E3779B9u; vm.count = 0; dsp_midi(0x90, 48, 100); dsp_midi(0x90, 60, 100);
        for (i2 = 0; i2 < 200; i2++) { dsp_render(A, B, 256); for (k = 0; k < 256; k++) x[s][i2 * 256 + k] = A[k]; }
    }
    { double d = 0, m = 0; for (i = 0; i < 256 * 200; i++) { d = fmax(d, fabs(x[0][i] - x[1][i])); m = fmax(m, fabs(x[0][i])); }
      printf("ZIP, MODAL, the same ZIP again: peak %.2f, differs by %.5f at most from ZIP, ORBIT, ZIP\n", m, d); if (!(m > 0.01) || d > 1e-6) { puts("  WRONG"); bad++; } }
    printf("failures: %d\n", bad); return bad != 0;
}
