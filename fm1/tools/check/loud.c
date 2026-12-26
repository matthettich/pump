/* loud: how loud every preset plays: the loudest 200 ms, K-weighted (BS.1770), in LUFS, at velocity 100, of five single notes and three
 * chords of four around where the FM-1's keys lie (an octave lower for basses), the mean in dB of notes and chords; and the highest
 * peaks. Measured well below the limiter, so it says what a preset asks for.
 * loud fit: the VOLUME each preset needs to play as loud as the rest, whole dB, as tools/loudness.inc has it; loud check: fails if one is over 2 dB out.
 * gcc -O2 -w -DPLAT_HOST -I$FM1_BASE/include loud.c ../../app/zip_frames.c -o loud -lm */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "../../app/dsp.c"
#include "cores.h"
typedef struct { double b[3], a[2], z[2][2]; } bq_t;
static bq_t K1, K2;
static double run(bq_t *q, int c, double x) { double y = q->b[0] * x + q->z[c][0]; q->z[c][0] = q->b[1] * x - q->a[0] * y + q->z[c][1]; q->z[c][1] = q->b[2] * x - q->a[1] * y; return y; }
static void kset(void)
{
    double fs = 44100.0, f = 1681.974450955533, g = 3.999843853973347, q = 0.7071752369554196, k = tan(M_PI * f / fs), vh = pow(10, g / 20), vb = pow(vh, 0.4996667741545416), a0 = 1 + k / q + k * k;
    K1 = (bq_t){{(vh + vb * k / q + k * k) / a0, 2 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0}, {2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0}};
    f = 38.13547087602444; q = 0.5003270373238773; k = tan(M_PI * f / fs); a0 = 1 + k / q + k * k;
    K2 = (bq_t){{1, -2, 1}, {2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0}};
}
static double lufs(int e, const preset_t *p, const int *note, int nn, float *peak)
{
    float L[256], R[256];
    int b, i, B = 345, w = 0, W = 34;
    static double ms[512];
    double best = 0, s = 0;
    dsp_panic();
    for (b = 0; b < 8; b++) dsp_render(L, R, 256);
    dsp_set(e, p->v, 1);
    for (b = 0; b < 4; b++) dsp_render(L, R, 256);
    kset(); *peak = 0;
    for (b = 0; b < B; b++) {
        if (b == 0) for (i = 0; i < nn; i++) dsp_midi(0x90, (uint32_t)note[i], 100);
        dsp_render(L, R, 256);
        ms[b] = 0;
        for (i = 0; i < 256; i++) { double l = run(&K2, 0, run(&K1, 0, L[i])), r = run(&K2, 1, run(&K1, 1, R[i])); ms[b] += l * l + r * r; *peak = fmaxf(*peak, fmaxf(fabsf(L[i]), fabsf(R[i]))); }
        s += ms[b]; if (b >= W) s -= ms[b - W];
        if (b >= W - 1 && s > best) best = s;
    }
    return -0.691 + 10 * log10(best / (W * 256) + 1e-12);
}

#include <string.h>
#define TARGET -14.0                     /* of notes and chords together */
#define PEAK_ONE 2.0                     /* dBFS, before the limiter: what a sharp attack may ask for at most, of a note */
#define PEAK_CHORD 9.0                   /* and of a chord */
static const preset_t *const T[NENG] = {OR_PRESET, MO_PRESET, WO_PRESET, ZI_PRESET, CO_PRESET, AC_PRESET, OL_PRESET, GS_PRESET};
static const int N[NENG] = {OR_NPRESET, MO_NPRESET, WO_NPRESET, ZI_NPRESET, CO_NPRESET, AC_NPRESET, OL_NPRESET, GS_NPRESET}, VOL[NENG] = {OR_VOLUME, MO_VOLUME, WO_VOLUME, ZI_VOLUME, CO_VOLUME, AC_VOLUME, OL_VOLUME, GS_VOLUME};
static const char *const EN[NENG] = {"ORBIT", "MODAL", "WOB", "ZIP", "COIL", "ACID", "OPL", "GLOSS"};
static int cmpd(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }
int main(int c, char **v)
{
    static const int AT[5] = {48, 53, 60, 65, 72}, CHORD[4] = {0, 3, 7, 10};
    int e, p, i, k, fit = c > 1 && !strcmp(v[1], "fit"), check = c > 1 && !strcmp(v[1], "check"), bad = 0;
    dsp_init();
    for (e = 0; e < NENG; e++) {
        double all[64], lo = 0;
        for (p = 0; p < N[e]; p++) {
            static float qv[MAXP]; preset_t q = {T[e][p].name, qv}; memcpy(qv, T[e][p].v, sizeof(float) * (size_t)NPS[e]);
            int low = e == ENG_WOB || e == ENG_ACID || strstr(q.name, "BASS") || strstr(q.name, "SUB") ? 12 : 0, n[4];
            double one = 0, ch = 0, p1 = -99, p4 = -99, m, need, vol = T[e][p].v[VOL[e]];
            float pk;
            qv[VOL[e]] = -30.0f;
            for (k = 0; k < 5; k++) { n[0] = AT[k] - low; one += (lufs(e, &q, n, 1, &pk) + 30.0) / 5; p1 = fmax(p1, 20 * log10(pk + 1e-9) + 30.0); }
            for (k = 0; k < 5; k += 2) { for (i = 0; i < 4; i++) n[i] = AT[k] - low + CHORD[i]; ch += (lufs(e, &q, n, 4, &pk) + 30.0) / 3; p4 = fmax(p4, 20 * log10(pk + 1e-9) + 30.0); }
            m = 0.5 * (one + ch);
            need = fmin(TARGET - m, fmin(PEAK_ONE - p1, PEAK_CHORD - p4));
            all[p] = m + vol;
            if (fit) printf("{\"%s\", \"%s\", %.0f},\n", EN[e], q.name, floor(fmin(12.0, need) + 0.5));
            else printf("%-6s %-22s %+5.1f  %6.1f  note %6.1f peak %5.1f  chord %6.1f peak %5.1f  needs %+5.1f%s\n", EN[e], q.name, vol, m + vol, one + vol, p1 + vol, ch + vol, p4 + vol, need - vol, need < TARGET - m ? " (peak)" : "");
            if (check && fabs(need - vol) > 2.0 && !(vol >= SPECS[e][VOL[e]].hi && need > vol)) {       /* (nor where VOLUME goes no higher) */ bad++; printf("FAIL %s %s\n", EN[e], q.name); }
        }
        qsort(all, N[e], sizeof *all, cmpd);
        if (!fit) printf("== %s: median %.1f, %.1f to %.1f\n", EN[e], all[N[e] / 2], all[0], all[N[e] - 1]);
    }
    return bad != 0;
}
