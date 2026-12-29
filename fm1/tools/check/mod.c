/* modulation (mod.h): every source onto every setting that can be moved, pitch and level, in all engines: finite, the settings come back,
 * a kick is there in the next block and gone after TIME, a kick in a panic's block still counts, a silent drum still moves things, two on one setting add up.
 * gcc -O1 -g -fsanitize=address,undefined -DPLAT_HOST -I$FM1_BASE/include mod.c ../../app/zip_frames.c -lm */
#include "../../app/dsp.c"
#include "cores.h"
#include <stdio.h>
#include <math.h>
static float L[256], R[256];
static int bad, off;
static double run(int n)
{
    double p = 0; int i;
    while (n--) { dsp_render(L, R, 256); for (i = 0; i < 256; i++) { double a = fmax(fabs(L[i]), fabs(R[i])); if (!isfinite(L[i]) || !isfinite(R[i])) bad++; p = fmax(p, a); } }
    return p;
}
static void is(int ok, const char *what, int e) { if (!ok) { printf("FAIL engine %d: %s\n", e, what); off++; } }
static void put(int e, int i, int from, int to, int depth, int time) { mod_t m = {(uint8_t)from, (uint8_t)to, (int8_t)depth, (uint8_t)time}; dsp_mod[e][i] = m; }
int main(void)
{
    static const preset_t *const T[NENG] = {OR_PRESET, MO_PRESET, WO_PRESET, ZI_PRESET, CO_PRESET, AC_PRESET, OL_PRESET, GS_PRESET};
    int e, i, k, f, n = 0;
    dsp_init();
    for (e = 0; e < NENG; e++) {
        int first = -1; float was, top, lo;
        for (i = -2; i < NPS[e]; i++) {
            if (i >= 0) { const pspec_t *q = &SPECS[e][i]; if (q->isint || q->unit >= 3) continue; if (first < 0) first = i; }
            for (f = 1; f < MF_N; f++) {
                dsp_panic(); dsp_set(e, T[e][0].v, 1); run(2);
                for (k = 0; k < NMOD; k++) put(e, k, 1 + (f - 1 + k) % (MF_N - 1), k == 1 ? 3 + i : k == 2 ? 1 : k == 3 ? 2 : 3 + i, k & 1 ? -100 : 100, (f * 13 + k * 40) % 101);
                dsp_midi(0x90, 48, 100); dsp_midi(0x90, 60, 110);
                for (k = 0; k < 6; k++) { int d; for (d = 0; d < NDRUM; d++) dsp_drum_key(d, 127 - 20 * k); dsp_bass_key(0, 100); run(3); }
                for (k = 0; k < NMOD; k++) put(e, k, 0, 0, 0, 0);
                run(2);
                for (k = 0; k < NPS[e]; k++) if (P[k] != T[e][0].v[k]) { printf("FAIL engine %d: %s does not come back\n", e, SPECS[e][k].name); off++; }
                n++;
            }
        }
        dsp_panic(); dsp_set(e, T[e][0].v, 1); run(2);
        i = first; was = spec_norm(&SPECS[e][i], base[i]);
        dsp_kit.level = 0;               /* silent */
        k = was > 0.5f ? -1 : 1;
        put(e, 0, MF_KICK, 3 + i, 40 * k, 40); run(2);
        is(fabsf(spec_norm(&SPECS[e][i], P[i]) - was) < 1e-3f, "at rest before the kick", e);
        dsp_drum_key(DR_KICK, 127); run(2); top = spec_norm(&SPECS[e][i], P[i]) - was;
        is(fabsf(top) > 0.33f && fabsf(top) < 0.41f, "the kick moves it", e);
        run(30); lo = spec_norm(&SPECS[e][i], P[i]) - was;     /* 0.17 s: TIME is 0.16 */
        is(fabsf(lo) < 0.06f, "and lets it go in TIME", e);
        run(60); is(P[i] == base[i], "all the way", e);
        put(e, 1, MF_KICK, 3 + i, -40 * k, 40); run(2);
        dsp_drum_key(DR_KICK, 127); run(2); is(fabsf(spec_norm(&SPECS[e][i], P[i]) - was) < 1e-3f, "two that pull apart cancel out", e);
        dsp_mod_amount = 0; put(e, 1, 0, 0, 0, 0); run(80); dsp_drum_key(DR_KICK, 127); run(2); is(P[i] == base[i], "AMOUNT at none", e); dsp_mod_amount = 100;
        /* a lock takes the LFO's DEPTH away and moves another setting: the first is at its knob at once, a connection on it stays */
        put(e, 0, 0, 0, 0, 0); dsp_lfo[LF_SHAPE] = LS_SQUARE; dsp_lfo[LF_RATE] = 0.05f; dsp_lfo[LF_DEPTH] = 60.0f * k; dsp_lfo[LF_TO] = 3 + i; lf.ph = 0.0f; run(3);
        is(fabsf(spec_norm(&SPECS[e][i], P[i]) - was) > 0.25f, "the LFO moves it", e);
        lfop[LF_DEPTH] = 0.0f; lfo_over(); is(P[i] == base[i], "its DEPTH locked at none", e);
        dsp_lfo[LF_TO] = 0; dsp_lfo[LF_DEPTH] = 30; run(2); is(P[i] == base[i], "and off", e);
        put(e, 0, MF_KICK, 1, 100, 60); run(80); dsp_drum_key(DR_KICK, 127); run(2); is(vm.lfo > 10.0f && vm.lfo <= 12.0f, "an octave on the pitch", e);
        run(400); is(vm.lfo == 0.0f, "and back", e);
        put(e, 0, MF_KICK, 2, -100, 40); run(2); dsp_midi(0x90, 60, 110); run(10); dsp_drum_key(DR_KICK, 127); run(1); is(lf.trem < 0.3f, "the kick ducks the level", e); run(90); is(lf.trem == 1.0f, "which comes back", e);
        put(e, 0, MF_RKICK, 3 + i, 80, 0); for (f = 0; f < 12 && P[i] == base[i]; f++) { dsp_drum_key(DR_KICK, 127); run(4); } is(P[i] != base[i], "another place at a kick", e);
        dsp_panic(); run(2); is(P[i] == base[i], "a panic takes it back", e);
        /* a kick after a panic, in the same block, still moves it (both wait for the render: the panic is first) */
        put(e, 0, MF_KICK, 3 + i, 40 * k, 40); run(80);
        dsp_midi(0xB0u, 120u, 0u); dsp_midi(0xF1u, 36u, 127u); run(2);
        is(fabsf(spec_norm(&SPECS[e][i], P[i]) - was) > 0.3f, "a kick in the panic's block", e);
        run(100);
        put(e, 0, 0, 0, 0, 0); dsp_kit.level = 75;
    }
    printf("%d cases; not finite: %d; failures: %d\n", n, bad, off);
    return bad || off;
}
