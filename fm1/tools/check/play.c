/* the LFO on every setting it can move, on pitch and level, and the arpeggiator, in all engines: finite, the pitch moves,
 * the settings come back, no note left behind.
 * gcc -O1 -g -fsanitize=address,undefined -DPLAT_HOST -I$FM1_BASE/include play.c ../../app/zip_frames.c -lm */
#include "../../app/dsp.c"
static int rt_n[3], rt_at; static long rt_t, rt_sum; static double rt_worst;
int plat_midi_rt(uint32_t p) { int b = (int)(p >> 8 & 255); rt_n[b == 0xFA ? 0 : b == 0xF8 ? 1 : 2]++; rt_at = b; return 1; }
#include <stdio.h>
#include <math.h>
static float L[256], R[256];
static int bad;
static double run(int n)
{
    double p = 0; int i;
    while (n--) { dsp_render(L, R, 256); for (i = 0; i < 256; i++) { double a = fmax(fabs(L[i]), fabs(R[i])); if (!isfinite(a)) bad++; p = fmax(p, a); } }
    return p;
}
static float pitch_of(int e) { return e == ENG_ORBIT ? ov[newest].f : e == ENG_MODAL ? mv[newest].f1 : e == ENG_WOB ? w.inc : e == ENG_ZIP ? zv[newest].rate : cvv[newest].dl[0]; }
int main(void)
{
    static const preset_t *const T[NENG] = {OR_PRESET, MO_PRESET, WO_PRESET, ZI_PRESET, CO_PRESET};
    int e, i, k, s, off = 0;
    dsp_init();
    for (e = 0; e < NENG; e++) {
        int silent = 0; float lo = 1e9f, hi = 0;
        for (i = 0; i < NPS[e]; i++) {
            const pspec_t *q = &SPECS[e][i];
            if (q->isint || q->unit >= 3) continue;
            for (s = 0; s < 6; s++) {
                dsp_panic(); dsp_lfo[LF_TO] = 0; dsp_set(e, T[e][0].v, 1); run(2);
                dsp_lfo[LF_RATE] = s & 1 ? 20.0f : 3.0f; dsp_lfo[LF_DEPTH] = s & 2 ? -100.0f : 100.0f; dsp_lfo[LF_SHAPE] = (float)s; dsp_lfo[LF_TO] = (float)(3 + i);
                dsp_midi(0x90, 48, 100); dsp_midi(0x90, 60, 110);
                if (run(90) < 1e-4) silent++;
                dsp_lfo[LF_TO] = 0; run(2);
                for (k = 0; k < NPS[e]; k++) if (P[k] != T[e][0].v[k]) { printf("engine %d: %s does not come back\n", e, SPECS[e][k].name); off++; }
            }
        }
        dsp_panic(); dsp_set(e, T[e][0].v, 1); run(2); dsp_lfo[LF_RATE] = 2; dsp_lfo[LF_DEPTH] = 100; dsp_lfo[LF_SHAPE] = 0; dsp_lfo[LF_TO] = 1;
        dsp_midi(0x90, 60, 100); run(20);
        for (k = 0; k < 170; k++) { float f; run(1); f = pitch_of(e); lo = fminf(lo, f); hi = fmaxf(hi, f); }
        dsp_lfo[LF_TO] = 0;
        printf("engine %d: LFO on pitch, %.1f semitones from end to end; silent cases %d\n", e, 12 * log2(hi / lo), silent);
        if (12 * log2(hi / lo) < 6) off++;
        for (s = 0; s < 6; s++) for (k = 5; k <= 100; k += 95) {
            int n = 0; uint32_t was = dsp_view.arps;
            dsp_panic(); dsp_set(e, T[e][0].v, 1); run(2);
            dsp_arp[AR_ON] = 1; dsp_arp[AR_PATTERN] = (float)s; dsp_arp[AR_RATE] = 5; dsp_arp[AR_OCT] = 4; dsp_arp[AR_GATE] = (float)k; dsp_arp[AR_SWING] = 60; dsp_arp[AR_TEMPO] = 240;
            for (i = 0; i < 5; i++) dsp_midi(0x90, 100 - 9 * i, 100);
            run(170);
            if (dsp_view.arps - was < 28 || dsp_view.arps - was > 36) { printf("engine %d pattern %d: %u steps in a second\n", e, s, dsp_view.arps - was); off++; }
            for (i = 0; i < 5; i++) dsp_midi(0x80, 100 - 9 * i, 0);
            run(4); for (i = 0; i < 8; i++) n += vm.v[i].active && vm.v[i].held;
            dsp_arp[AR_ON] = 0; run(2);
            if (n) { printf("engine %d pattern %d gate %d: %d notes left held\n", e, s, k, n); off++; }
        }
    }
    printf("not finite: %d; failures: %d\n", bad, off);
    return bad || off;
}
