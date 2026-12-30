/* COIL with random settings, knobs, bends and engine changes: finite, never growing by itself, in tune when HARMONIC turns.
 * gcc -O1 -g -fsanitize=address,undefined -DPLAT_HOST -I$FM1_BASE/include fuzz.c ../../app/zip_frames.c -lm */
#include "../../app/dsp.c"
#include "cores.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
static float u(void) { return (float)rand() / (float)RAND_MAX; }
static float L[256], R[256];
static double run(int blocks, int *bad)
{
    double pk = 0; int b, i;
    for (b = 0; b < blocks; b++) { dsp_render(L, R, 256); for (i = 0; i < COIL_VOICES; i++) if (eng == ENG_COIL && !isfinite(cvv[i].energy + cvv[i].dl[0] + cvv[i].hlp + cc.hp[0][0])) (*bad)++;
        for (i = 0; i < 256; i++) { if (!isfinite(L[i]) || !isfinite(R[i])) (*bad)++; pk = fmax(pk, fmax(fabs(L[i]), fabs(R[i]))); } }
    return pk;
}
static double loops(int blocks, int *bad)
{
    double e = 0; int b, i;
    for (b = 0; b < blocks; b++) { run(1, bad); for (i = 0; i < COIL_VOICES; i++) if (cvv[i].active) e = fmax(e, cvv[i].energy); }
    return e;
}
static void rnd(float *v) { int i; for (i = 0; i < CO_NP; i++) { const pspec_t *s = &CO_SPEC[i]; v[i] = s->scale == 1 ? s->lo * powf(s->hi / s->lo, u()) : s->lo + (s->hi - s->lo) * u(); if (s->isint) v[i] = floorf(v[i] + 0.5f); } v[CO_VOLUME] = 0; }
int main(void)
{
    int it, k, off = 0, bad = 0, grew = 0, worst = 0; float v[MAXP] = {0};
    dsp_init();
    for (it = 0; it < 500; it++) {               /* a held chord may not get louder once the kick is over */
        double a, b;
        rnd(v); v[CO_DECAY] = 15; dsp_panic(); dsp_set(ENG_COIL, v, 1); run(3, &bad);
        for (k = 0; k < 4; k++) dsp_midi(0x90, 24 + (int)(u() * 84), 1 + (int)(u() * 126));
        run(60, &bad);
        for (k = 0; k < COIL_VOICES; k++) if (cvv[k].active) { int c = cvv[k].sect * cvv[k].lanes / cvv[k].dec; if (c > worst) worst = c; }
        a = loops(170, &bad); run(340, &bad); b = loops(170, &bad);         /* in the springs: past the limiter all is under the ceiling */
        if (b > a * 1.3 + 1e-4) { grew++; printf("grew %.4f -> %.4f: model %.0f tension %.0f harmonic %.0f spread %.0f tone %.0f note %d %d %d %d\n", a, b, v[0], v[1], v[5], v[6], v[8], cvv[0].note, cvv[1].note, cvv[2].note, cvv[3].note); }
    }
    printf("held chords: %d of 500 grew; most sections a sample a voice: %d; not finite: %d\n", grew, worst, bad);
    {   double pk = 0;                             /* everything at once */
        for (it = 0; it < 12000; it++) {
            if (u() < 0.02f) { int e = u() < 0.6f ? ENG_COIL : (int)(u() * 7.99f); const preset_t *T[NENG] = {OR_PRESET, MO_PRESET, WO_PRESET, ZI_PRESET, CO_PRESET, AC_PRESET, OL_PRESET, GS_PRESET}; dsp_set(e, T[e][(int)(u() * 11.9f)].v, 1); if (e == ENG_COIL) for (k = 0; k < CO_NP; k++) v[k] = CO_PRESET[0].v[k]; }
            else if (u() < 0.3f && want_eng == ENG_COIL) { float w[MAXP] = {0}; rnd(w); k = (int)(u() * CO_NP * 0.999f); if (k != CO_VOLUME) v[k] = w[k]; dsp_set(ENG_COIL, v, 0); }
            if (u() < 0.2f) dsp_midi(u() < 0.6f ? 0x90 : 0x80, 12 + (int)(u() * 110), (int)(u() * 127));
            if (u() < 0.05f) dsp_midi(0xE0, 0, (int)(u() * 127));
            if (u() < 0.01f) dsp_midi(0xB0, 64, u() < 0.5f ? 0 : 127);
            pk = fmax(pk, run(1, &bad));
        }
        printf("knobs, bends and engine changes: peak %.2f, not finite: %d\n", pk, bad);
    }
    dsp_midi(0xE0, 0, 64); dsp_midi(0xB0, 64, 0);
    {   int t;                                      /* HARMONIC 0 -> 100 % and back under a ringing C4: the pitch stays */
        for (t = 0; t < 2; t++) {
            double cents;
            static float x[65536]; double best = 0, bf = 0, f; int n = 0, b;
            for (k = 0; k < CO_NP; k++) v[k] = CO_PRESET[0].v[k];
            v[CO_DECAY] = 10; v[CO_SPREAD] = 0; v[CO_WOBBLE] = 0; v[CO_HARMONIC] = t ? 100 : 0;
            dsp_panic(); dsp_set(ENG_COIL, v, 1); run(3, &bad); dsp_midi(0x90, 60, 100); run(50, &bad);
            v[CO_HARMONIC] = t ? 0 : 100; dsp_set(ENG_COIL, v, 0); run(40, &bad);
            for (b = 0; b < 256; b++) { dsp_render(L, R, 256); for (k = 0; k < 256; k++) x[n++] = L[k] + R[k]; }
            for (f = 240; f < 285; f += 0.1) { double c = 0, s = 0; for (k = 0; k < n; k += 4) { double w = 0.5 - 0.5 * cos(2 * M_PI * k / n); c += w * x[k] * cos(2 * M_PI * f * k / 44100); s += w * x[k] * sin(2 * M_PI * f * k / 44100); } if (c * c + s * s > best) { best = c * c + s * s; bf = f; } }
            printf("HARMONIC %s under a note: %.1f Hz, %+.0f cents\n", t ? "100 -> 0" : "0 -> 100", bf, cents = best > 1e-3 ? 1200 * log2(bf / 261.6256) : 9999);
            if (!(fabs(cents) < 6)) off++;
        }
    }
    {   /* ZIP: a key let go while its note waits for a taken voice still ends it */
        float w[MAXP] = {0}; int n = 0;
        for (k = 0; k < ZI_NP; k++) w[k] = ZI_PRESET[6].v[k];
        w[ZI_VOICES] = 1; w[ZI_SUSTAIN] = 100; w[ZI_RELEASE] = 50;
        dsp_panic(); dsp_set(ENG_ZIP, w, 1); run(3, &bad); dsp_midi(0x90, 50, 100); run(60, &bad);
        dsp_midi(0x90, 57, 100); dsp_midi(0x80, 57, 0); dsp_midi(0x80, 50, 0); run(400, &bad);
        for (k = 0; k < ZIP_VOICES; k++) n += zv[k].active;
        printf("ZIP, a short note over a held one: %d still sounding\n", n); off += n;
    }
    {   /* MODAL: a bend reaches every note of a chord */
        float w[MAXP] = {0}, f[4]; int n = 0;
        for (k = 0; k < MO_NP; k++) w[k] = MO_PRESET[0].v[k];
        w[MO_VIBRATO] = 0; dsp_panic(); dsp_set(ENG_MODAL, w, 1); run(3, &bad);
        for (k = 0; k < 4; k++) dsp_midi(0x90, 48 + 5 * k, 100);
        run(20, &bad); for (k = 0; k < 4; k++) f[k] = mvs[k].f1;
        dsp_midi(0xE0, 127, 127); run(2, &bad);
        for (k = 0; k < 4; k++) n += fabsf(mvs[k].f1 / f[k] - 1.1225f) < 0.002f;
        printf("MODAL, a bend under a chord: %d of 4 notes follow\n", n); off += n != 4; dsp_midi(0xE0, 0, 64);
    }
    {   /* COIL: WOBBLE moves the springs, and VOICES then a panic leaves none ringing */
        float lo = 9, hi = -9; int n = 0;
        for (k = 0; k < CO_NP; k++) v[k] = CO_PRESET[0].v[k];
        v[CO_WOBBLE] = 100; v[CO_DECAY] = 15; dsp_panic(); dsp_set(ENG_COIL, v, 1); run(3, &bad); dsp_midi(0x90, 48, 100);
        for (it = 0; it < 600; it++) { float q; run(1, &bad); q = cvv[0].wf[0] + (cvv[0].wo[0] - cvv[0].wf[0]) * cvv[0].wt[0]; lo = fminf(lo, q); hi = fmaxf(hi, q); }
        v[CO_VOICES] = 2; dsp_set(ENG_COIL, v, 0); run(2, &bad); dsp_midi(0xB0, 120, 0); run(1, &bad);
        for (k = 0; k < COIL_VOICES; k++) n += cvv[k].active;
        printf("COIL, the wobble's range %.2f; ringing after all sound off: %d\n", hi - lo, n); off += n + (hi - lo < 0.3f);
    }
    {   /* ACID: anything, in every model: finite, bounded, silent after the keys, and overlapping notes slide */
        double pk = 0, tail = 0; int m;
        dsp_panic(); for (k = 0; k < FX_NP; k++) dsp_fx[k] = 0;
        for (it = 0; it < 600; it++) {
            for (k = 0; k < AC_NP; k++) { const pspec_t *s = &AC_SPEC[k]; v[k] = s->scale == 1 ? s->lo * powf(s->hi / s->lo, u()) : s->lo + (s->hi - s->lo) * u(); if (s->isint) v[k] = floorf(v[k] + 0.5f); }
            v[AC_VOLUME] = 0; v[AC_RELEASE] = 1 + 60 * u(); dsp_set(ENG_ACID, v, it % 5 == 0);
            for (m = 0; m < 6; m++) { dsp_midi(u() < 0.7f ? 0x90 : 0x80, 12 + (int)(u() * 110), 1 + (int)(u() * 126)); if (u() < 0.2f) dsp_midi(0xE0, 0, (int)(u() * 127)); pk = fmax(pk, run(12, &bad)); }
            dsp_midi(0xB0, 123, 0); run(60, &bad); tail = fmax(tail, run(2, &bad));
        }
        dsp_midi(0xE0, 0, 64); dsp_set(ENG_ACID, AC_PRESET[0].v, 1); run(3, &bad); dsp_midi(0x90, 36, 80); run(20, &bad); dsp_midi(0x90, 48, 80); run(1, &bad);
        m = ac.pitch > 36.5f && ac.pitch < 47.5f; run(60, &bad); m += fabsf(ac.pitch - 48) < 0.1f; dsp_midi(0x80, 48, 0); run(60, &bad); m += fabsf(ac.pitch - 36) < 0.1f; dsp_midi(0x80, 36, 0); run(40, &bad); m += !ac.vst;
        printf("ACID: peak %.2f, after the keys %.5f, slides %d of 4\n", pk, tail, m); off += m != 4 || tail > 1e-3 || pk > 1.01;
    }
    {   /* a lock's number never moves: it is in what people saved */
        int i, n = 0; static int seen[LOCK_IDS];
        for (k = 0; k < 5; k++) for (i = 0; i < NPS[k]; i++) n += LOCK_ENG(k, i) != k * 56 + i;
        for (i = 0; i < 12; i++) n += LOCK_FX(i) != 280 + i;
        for (i = 0; i < LF_NP; i++) n += LOCK_LFO(i) != 292 + i;
        for (k = 0; k < NENG; k++) for (i = 0; i < NPS[k]; i++) { int j, e = lock_what(LOCK_ENG(k, i), &j); n += e != k || j != i || seen[LOCK_ENG(k, i)]++; }
        for (i = 0; i < FX_NP; i++) { int j; n += lock_what(LOCK_FX(i), &j) != LK_FX || j != i || seen[LOCK_FX(i)]++; }
        for (i = 0; i < LF_NP; i++) { int j; n += lock_what(LOCK_LFO(i), &j) != LK_LFO || j != i || seen[LOCK_LFO(i)]++; }
        printf("numbers of locks that moved or meet: %d\n", n); off += n;
    }
    if (off) printf("FAILED: %d\n", off);
    return bad || grew || off;
}
