/* the punch-ins: what each does to the sound, that they come and go without a click, and wild ones for sanitizers */
#include "../../app/dsp.c"
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include "cores.h"
#define N 512
static float A[256], B[256], x[256 * N], y[256 * N];
static int bad;
static void ok(int c, const char *s, double v) { printf("%s %s (%.4f)\n", c ? "ok  " : "FAIL", s, v); if (!c) bad++; }
/* a sine or noise through punch_run alone; the mask from block a to block b */
static void through(float hz, uint32_t mask, int a, int b)
{
    int i, n, c; double p = 0; uint32_t r = 1;
    memset(&pu, 0, sizeof pu); pu.gate = 1.0f; memset(&pl, 0, sizeof pl); fx_lent = 0; sq.on = 0; bpm = 120.0f;
    for (n = 0; n < N; n++) {
        dsp_punch = n >= a && n < b ? mask : 0;
        for (i = 0; i < 256; i++) { float v; r = r * 1664525u + 1013904223u; v = hz > 0 ? 0.4f * (float)sin(p) : 0.3f * ((float)(r >> 8) / 8388608.0f - 1.0f); p += 2 * M_PI * hz / SR; x[n * 256 + i] = A[i] = B[i] = v; }
        for (c = 0; c < 256; c += CH) punch_run(A + c, B + c);
        for (i = 0; i < 256; i++) { if (!isfinite(A[i]) || A[i] != B[i]) bad++; y[n * 256 + i] = A[i]; }
    }
}
static double rms(const float *q, int a, int b) { double s = 0; int i; for (i = a * 256; i < b * 256; i++) s += q[i] * q[i]; return sqrt(s / ((b - a) * 256)); }
static double db(int a, int b) { return 20 * log10(rms(y, a, b) / rms(x, a, b) + 1e-9); }
static double step(int a, int b) { double m = 0; int i; for (i = a * 256; i < b * 256; i++) { double d = fabs(y[i] - 2.0 * y[i - 1] + y[i - 2]); if (d > m) m = d; } return m; }
int main(void)
{
    int i, n, k, last = 0;
    float g;
    dsp_init();
    through(100, 1u << PU_LOW, 10, 400); ok(fabs(db(360, 400)) < 1.5, "low-pass, a bar on: 100 Hz passes", db(360, 400));
    through(2000, 1u << PU_LOW, 10, 400); ok(fabs(db(12, 30)) < 1.5, "at first 2 kHz passes", db(12, 30)); ok(db(360, 400) < -60, "and is gone after a bar", db(360, 400));
    through(8000, 1u << PU_HIGH, 10, 400); ok(fabs(db(360, 400)) < 1.5, "high-pass, a bar on: 8 kHz passes", db(360, 400));
    through(200, 1u << PU_HIGH, 10, 400); ok(fabs(db(12, 30)) < 1.5, "at first 200 Hz passes", db(12, 30)); ok(db(360, 400) < -60, "and is gone after a bar", db(360, 400));
    for (k = 0; k < 2; k++) {            /* the gates: 120 to the minute, so an eighth is 250 ms */
        int edges = 0, was = 1, open = 0; double q = 0;
        through(1000, 1u << (k ? PU_GATE16 : PU_GATE8), 10, 442);      /* 432 blocks: 5.0155 beats */
        for (i = 10 * 256; i < 442 * 256; i++) { q += (fabs(y[i]) - q) * 0.01; n = q > (was ? 0.08 : 0.16); if (i > 10 * 256 + 2000) { edges += n && !was; open += n; } was = n; }
        ok(abs(edges - (k ? 20 : 10)) <= 1, k ? "gate 1/16: four a beat" : "gate 1/8: two a beat", edges);
        ok(fabs(open / (432.0 * 256) - 0.5) < 0.05, "open half the time", open / (432.0 * 256));
    }
    through(1000, 1u << PU_CRUSH, 10, 400);
    for (i = 100 * 256, k = 0; i < 200 * 256; i++) if (fabsf(y[i] - y[i - 1]) > 1e-4f) { if (last && i - last < 12) k++; last = i; }
    ok(k == 0, "crush: a new sample every 12 at most", k); ok(fabs(db(100, 200)) < 1.5, "as loud", db(100, 200));
    through(1000, 1u << PU_RING, 10, 400); ok(fabs(db(100, 200)) < 1.5, "ring: as loud", db(100, 200));
    {                                    /* 1000 +- 311, and nothing left at 1000 */
        double re = 0, im = 0, re2 = 0, im2 = 0; for (i = 0; i < 44100; i++) { double v = y[100 * 256 + i], a = 2 * M_PI * i / 44100.0; re += v * cos(1000 * a); im += v * sin(1000 * a); re2 += v * cos(1311 * a); im2 += v * sin(1311 * a); }
        ok(sqrt(re * re + im * im) < 0.02 * sqrt(re2 * re2 + im2 * im2), "nothing at the note itself", sqrt(re * re + im * im) / 22050);
    }
    for (k = 0; k < PU_LINE; k++) {      /* in and out on a low sine, 0.4 high: a cut would be a corner of 0.1 and more, a gate's edge is 0.004 */
        through(80, 1u << k, 100, 300);
        if (k == PU_CRUSH) ok(step(298, 512) < 0.08, "crush out", step(302, 512)); else ok(step(2, 512) < 0.01, "in and out, no click: effect", k + step(2, 512));
        for (i = 304 * 256, g = 0; i < N * 256; i++) g = fmaxf(g, fabsf(y[i] - x[i]));
        ok(g == 0.0f && !pu.on, "gone after it, to the bit", g);
    }
    /* those in the delay's line, on noise from block 10 to 442. After a jump the step dies away: off by at most 1 / 2000 from 30 ms on */
#define AT (10 * 256)
#define FAR(j) ((j) > 1500)
    for (k = 0; k < 4; k++) {
        int len = (int)(22050.0 / (1 << k) + 0.5), was = 0; double w = 0;
        through(0, 1u << (PU_STUT + k), 10, 442);
        for (i = AT; i < 442 * 256; i++) { int j = (i - AT) % len; if (i - AT < len || FAR(j)) { double d = fabs(y[i] - x[AT + j]); if (d > w) w = d; was++; } }
        ok(w < 5e-4 && was > 1000, "stutter: the first slice over and over", w);
        for (w = 0, i = 442 * 256 + 3000; i < N * 256; i++) w = fmax(w, fabs(y[i] - x[i]));
        for (i = 0; i < 2 * FXD; i++) if (LINE[i]) w = 1;
        ok(w == 0 && !fx_lent && !pu.on, "gone after it, and the line empty", w);
    }
    {
        int len = 11025; double w = 0;
        through(0, 1u << PU_REV, 10, 442);
        for (i = AT; i < 442 * 256; i++) { int s = (i - AT) / len, j = (i - AT) % len; double d; if (!s) d = fabs(y[i] - x[i]); else if (FAR(j)) d = fabs(y[i] - x[AT + s * len - 1 - j]); else continue; if (d > w) w = d; }
        ok(w < 5e-4, "reverse: each eighth backwards", w);
    }
    {
        int up = 0, from = AT + 2000, to = AT + 42000;
        through(400, 1u << PU_HALF, 10, 442);
        for (i = from; i < to; i++) up += y[i] >= 0 && y[i - 1] < 0;
        ok(fabs(up * 44100.0 / (to - from) - 200) < 3, "half speed: 400 Hz is 200", up * 44100.0 / (to - from)); ok(fabs(db(60, 150)) < 0.5, "as loud", db(60, 150));
        through(400, 1u << PU_TAPE, 10, 442);
        for (up = 0, i = AT + 1; i < AT + 11025; i++) up += y[i] >= 0 && y[i - 1] < 0;
        ok(up > 80 && up < 92, "tape stop: a quarter of a second in, slower", up); ok(rms(y, 200, 440) < 1e-5, "stopped after two beats", rms(y, 200, 440)); ok(fabs(db(470, 512)) < 0.1, "and back", db(470, 512));
    }
    for (k = PU_LINE; k < PU_N; k++) { through(80, 1u << k, 100, 300); ok(step(2, 512) < 0.01, "in, round and out, no click: effect", k + step(2, 512)); }
    {                                    /* one key after another: a shorter stutter is the start of the longer one, not a new slice */
        double w = 0; int s = 2756, q = 200 * 256;
        through(0, 0, 0, 0); memset(&pl, 0, sizeof pl); sq.on = 0;
        for (n = 0; n < 400; n++) { int c; dsp_punch = n < 10 ? 0 : n < 200 ? 1u << PU_STUT : 1u << PU_STUT | 1u << (PU_STUT + 3); memcpy(A, x + n * 256, sizeof A); memcpy(B, A, sizeof A); for (c = 0; c < 256; c += CH) punch_run(A + c, B + c); memcpy(y + n * 256, A, sizeof A); }
        { int p0 = ((q - AT) % 22050) % s; for (i = q + 2000; i < 400 * 256; i++) { int j = (p0 + i - q) % s; if (FAR(j)) w = fmax(w, fabs(y[i] - x[AT + j])); } }
        ok(w < 5e-4, "1/4, then 1/32 of the same", w);
        dsp_punch = 0; for (n = 0; n < 40; n++) for (i = 0; i < 256; i += CH) punch_run(A + i, B + i);
    }
    {                                    /* added before the shorter slice is all in: still from the first key on */
        double w = 0; int s = 2756;
        for (n = 0; n < 100; n++) { int c; dsp_punch = n < 10 ? 0 : n < 14 ? 1u << PU_STUT : 1u << PU_STUT | 1u << (PU_STUT + 3); memcpy(A, x + n * 256, sizeof A); memcpy(B, A, sizeof A); for (c = 0; c < 256; c += CH) punch_run(A + c, B + c); memcpy(y + n * 256, A, sizeof A); }
        for (i = AT; i < 100 * 256; i++) { int j = (i - AT) % s; if (i - AT < s || FAR(j)) w = fmax(w, fabs(y[i] - x[AT + j])); }
        ok(w < 5e-4, "1/4, and 1/32 a moment later: from the first key on", w);
        dsp_punch = 0; for (n = 0; n < 40; n++) for (i = 0; i < 256; i += CH) punch_run(A + i, B + i);
        /* the newest key counts, and after it the one before */
        dsp_punch = 1u << PU_HALF; punch_run(A, B); dsp_punch |= 1u << PU_STUT; punch_run(A, B); dsp_punch |= 1u << PU_REV; punch_run(A, B); k = pl.what == PU_REV;
        dsp_punch &= ~(1u << PU_REV); punch_run(A, B); k += pl.what == PU_STUT; dsp_punch &= ~(1u << PU_STUT); punch_run(A, B); k += pl.what == PU_HALF;
        ok(k == 3, "the newest key counts, then the one before it", k);
        dsp_punch = 0; for (n = 0; n < 40; n++) for (i = 0; i < 256; i += CH) punch_run(A + i, B + i);
        /* the right side done twice, as when the second core gives up: as once */
        for (i = 0; i < CH; i++) A[i] = B[i] = 0.3f * sinf(0.1f * i);
        dsp_punch = 63u; for (n = 0; n < 50; n++) { for (i = 0; i < CH; i++) A[i] = B[i] = 0.3f * sinf(0.1f * (i + n * CH)); punch_run(A, B); punch_half(1); for (i = 0; i < CH; i++) if (A[i] != B[i]) k = 0; }
        ok(k == 3, "the right side again, from what it was", k);
        dsp_punch = 0; for (n = 0; n < 40; n++) for (i = 0; i < 256; i += CH) punch_run(A + i, B + i);
    }
    {                                    /* a step has HALF; STUTTER by hand, then HALF by hand: the newest */
        dsp_init(); dsp_punch = 0; sq.on = 0; memset(&pl, 0, sizeof pl);
        pstep.now = 1u << PU_HALF; punch_run(A, B); k = pl.what == PU_HALF; dsp_punch = 1u << PU_STUT; punch_run(A, B); k += pl.what == PU_STUT; dsp_punch |= 1u << PU_HALF; punch_run(A, B); k += pl.what == PU_HALF;
        ok(k == 3, "a key on what its step has counts as pressed", k);
        pstep.now = 0; dsp_punch = 0; for (n = 0; n < 40; n++) for (i = 0; i < 256; i += CH) punch_run(A + i, B + i);
    }
    {                                    /* recorded: on its steps and no others, as if by hand there; deleted, gone at once; a step that doesn't play has none */
        int wrong = 0, seen = 0, later = 0, ends = 0; pat_t *p = &dsp_pat[0];
        dsp_init(); dsp_punch = 0; dsp_bpm(120); dsp_patn = 0; dsp_song.on = 0;
        for (p->rate = 0; STEPS_A_BEAT[p->rate] != 4.0f; p->rate++) { }
        for (i = 0; i < 16; i++) p->s[i].play = step_play(10, 0, 1);
        dsp_lock[0][0] = lock_word(LOCK_PUNCH, 2, 1u << PU_CRUSH); dsp_lock[0][5] = lock_word(LOCK_PUNCH, 3, 1u << PU_CRUSH | 1u << PU_HALF); dsp_lock[0][7] = lock_word(LOCK_PUNCH, 9, 1u << PU_RING);
        dsp_lock[0][9] = lock_word(LOCK_FX(FX_DRIVE), 1, 50); dsp_lock_edits++;
        p->s[9].play = step_play(10, 2, 1);      /* 1:2, the first time of two */
        dsp_play = 1;
        for (n = 0; n < 1300; n++) {
            uint32_t want; int k;
            dsp_render(A, B, 256); k = sq.k;
            want = k == 2 ? 1u << PU_CRUSH : k == 3 ? 1u << PU_CRUSH | 1u << PU_HALF : 0;
            if (k == 9 && seq_when(2, sq.pass)) want = 1u << PU_RING;
            if (n < 1000 && dsp_view.punch != want) wrong++;
            if (want) seen |= k == 9 ? 2 : 1;
            if (k == 4 && lk.step != 1) ends++;
            if (n >= 1000 && k == 2 && !later) { dsp_lock[0][0] = dsp_lock[0][5] = 0; dsp_lock_edits++; dsp_render(A, B, 256); later = dsp_view.punch ? -1 : 1; }
        }
        ok(wrong == 0 && seen == 3, "recorded: on their steps alone, and by WHEN", wrong); ok(!ends, "a knob's lock before them goes on", ends); ok(later == 1, "deleted: gone at once", later);
        dsp_play = 0; dsp_render(A, B, 256); dsp_render(A, B, 256); ok(!dsp_view.punch, "stopped: none", dsp_view.punch);
        for (i = 0; i < NLOCK; i++) dsp_lock[0][i] = 0;
        p->s[9].play = step_play(10, 0, 1); dsp_lock_edits++; for (n = 0; n < 60; n++) dsp_render(A, B, 256);
        { uint32_t w = lock_word(LOCK_PUNCH, 5, (float)((1u << PU_N) - 1)); int j; ok(lock_value(w) == (float)((1u << PU_N) - 1) && lock_what((int)(w >> 22) - 1, &j) == LK_PUNCH && (w >> 16 & 63) == 5, "all of them in one word", w & 65535); }
    }
    {                                    /* echoes: none while the line is lent, the old ones not back after, new ones from then on */
        double during = 0, after = 0, later = 0;
        dsp_init(); dsp_fx[FX_MIX] = 100; dsp_fx[FX_FEEDBACK] = 60; dsp_fx[FX_VERB] = 0;
        for (n = 0; n < 900; n++) {
            float m = 0;
            if (n == 20) dsp_midi(0x90, 60, 110);
            if (n == 60) dsp_midi(0xB0, 123, 0);
            if (n == 500) dsp_midi(0x90, 60, 110);
            if (n == 540) dsp_midi(0xB0, 123, 0);
            dsp_punch = n >= 200 && n < 260 ? 1u << (PU_STUT + 3) : 0;
            dsp_render(A, B, 256);
            for (i = 0; i < 256; i++) m = fmaxf(m, fabsf(A[i]) + fabsf(B[i]));
            if (n > 255 && n < 260) during = m;
            if (n > 280 && n < 500) after = fmax(after, m);
            if (n > 680) later = fmax(later, m);
        }
        (void)during; ok(after < 0.003, "the echoes stop", after); ok(later > 0.02, "and come again", later);
        dsp_fx[FX_MIX] = 0;
    }
    {                                    /* all sound off under a held stutter: silence, and then what plays next, not the emptied line */
        double off = 0, on;
        dsp_init(); dsp_fx[FX_VERB] = 0; dsp_punch = 0; dsp_bpm(120);
        for (n = 0; n < 400; n++) {
            if (n == 20) dsp_midi(0x90, 60, 110);
            if (n == 40) dsp_punch = 1u << (PU_STUT + 3);
            if (n == 200) dsp_midi(0xB0, 120, 0);
            dsp_render(A, B, 256);
            for (i = 0; i < 256; i++) { if (n > 208 && n < 218) off = fmax(off, fabs(A[i])); }
        }
        dsp_punch = 0;
        ok(off < 1e-3, "all sound off, a stutter held: silent", off);
        for (dsp_midi(0xB0, 120, 0), n = 0; n < 60; n++) dsp_render(A, B, 256);
        dsp_midi(0x90, 60, 110); for (n = 0; n < 20; n++) dsp_render(A, B, 256);
        dsp_punch = 1u << (PU_STUT + 3); for (n = 0; n < 60; n++) dsp_render(A, B, 256);
        dsp_midi(0xB0, 120, 0); dsp_midi(0x90, 60, 110); for (on = 0, n = 0; n < 60; n++) { dsp_render(A, B, 256); if (n > 30) for (i = 0; i < 256; i++) on = fmax(on, fabs(A[i])); }
        ok(on > 0.01, "and a note after it is heard and stuttered", on);
        dsp_punch = 0; dsp_midi(0xB0, 120, 0); for (n = 0; n < 60; n++) dsp_render(A, B, 256);
    }
    for (k = 0; k < PU_N; k++) {         /* recorded over a whole pattern: heard anew each time round, as if pressed again, without a click */
        double m = 0, d2; int c, j, hits = 0; float p1 = 0, p2 = 0, sw = 0; uint32_t ph = 0;
        dsp_init(); memset(dsp_lock, 0, sizeof dsp_lock); memset(&pstep, 0, sizeof pstep); memset(&pu, 0, sizeof pu); pu.gate = 1.0f; memset(&pl, 0, sizeof pl); fx_lent = 0; dsp_punch = 0; bpm = 120.0f; dsp_patn = 0;
        for (i = 0; i < 16; i++) { dsp_lock[0][i] = lock_word(LOCK_PUNCH, i, (float)(1u << k)); dsp_pat[0].s[i].play = step_play(10, 0, 1); }
        dsp_lock[0][16] = lock_word(LOCK_PUNCH_AT, 0, (float)(1u << k)); dsp_play = 1;
        for (n = 0; n < 1500; n++) for (c = 0; c < 256; c += CH) {
            float L[CH], R[CH];
            seq_tick(); for (i = 0; i < CH; i++) L[i] = R[i] = 0.3f * sinf(0.0114f * (float)(ph++ % 551160u));
            punch_run(L, R);
            if (k < 2) { if (pu.sweep[k] < sw - 0.1f && !pu.back[k]) hits++; if (!pu.back[k]) sw = pu.sweep[k]; } else if (k >= PU_LINE) { if (pl.w < sw) hits++; sw = (float)pl.w; }
            for (i = 0; i < CH; i++) { d2 = fabs(L[i] - 2.0 * p1 + p2); p2 = p1; p1 = L[i]; if (d2 > m) m = d2; }
        }
        if (k != PU_CRUSH) ok(m < 0.012, "anew each time round, no click: effect", k + m);
        if (k < 2 || k >= PU_LINE) ok(hits >= 4, "and does begin anew", hits);
        dsp_play = 0; for (n = 0; n < 60; n++) dsp_render(A, B, 256);
        ok(lock_what(LOCK_PUNCH_AT, &j) == LK_PUNCH && locks_on(0, 0) == 0, "no knob's lock", 0);
        memset(dsp_lock, 0, sizeof dsp_lock); dsp_lock_edits++;
    }
    {                                    /* a key held goes before what is recorded, though that begins anew meanwhile; and after the key it is back */
        dsp_init(); dsp_punch = 0; sq.on = 0; memset(&pl, 0, sizeof pl); memset(&pstep, 0, sizeof pstep);
        pstep.now = 1u << PU_STUT; punch_run(A, B); dsp_punch = 1u << PU_REV; punch_run(A, B); k = pl.what == PU_REV;
        pstep.anew = 1u << PU_STUT; punch_run(A, B); k += pl.what == PU_REV; dsp_punch = 0; punch_run(A, B); k += pl.what == PU_STUT;
        ok(k == 3, "a key held goes before what is recorded", k);
        pstep.now = 0; for (n = 0; n < 40; n++) for (i = 0; i < 256; i += CH) punch_run(A + i, B + i);
    }
    {                                    /* OPL's screen counts every note, tied ones too */
        float v[MAXP]; uint32_t c0;
        for (i = 0; i < MAXP; i++) v[i] = i < OL_NP ? OL_PRESET[0].v[i] : 0.0f; v[OL_VOICE_MODE] = 2.0f;
        dsp_init(); dsp_set(ENG_OPL, v, 1); for (n = 0; n < 60; n++) dsp_render(A, B, 256); c0 = dsp_view.onotes;
        dsp_midi(0x90, 60, 100); for (n = 0; n < 20; n++) dsp_render(A, B, 256); dsp_midi(0x90, 64, 100); for (n = 0; n < 20; n++) dsp_render(A, B, 256);
        ok(dsp_view.onotes - c0 == 2, "OPL's screen: legato notes too", dsp_view.onotes - c0); dsp_midi(0xB0, 123, 0); for (n = 0; n < 60; n++) dsp_render(A, B, 256);
    }
    srand(3);                            /* all at once with engines, sequencer and drums, at wild tempos */
    for (n = 0; n < 6000; n++) {
        if (n % 700 == 0) { static const preset_t *const T[NENG] = {OR_PRESET, MO_PRESET, WO_PRESET, ZI_PRESET, CO_PRESET, AC_PRESET, OL_PRESET, GS_PRESET}; dsp_set(n / 700 % NENG, T[n / 700 % NENG][0].v, 1); dsp_play = n / 700 & 1; }
        if (n % 50 == 0) { dsp_midi(0x90, 40 + rand() % 40, 1 + rand() % 127); dsp_drum_key(rand() % NDRUM, 1 + rand() % 127); dsp_bpm(20 + rand() % 281); }
        if (n % 900 == 0) { dsp_fx[FX_MIX] = (float)(rand() % 2 * 80); dsp_fx[FX_VERB] = (float)(rand() % 2 * 60); }
        if (rand() % (n / 1000 % 2 ? 6 : 60) == 0) dsp_punch = (uint32_t)rand() & ((1u << PU_N) - 1u);
        dsp_render(A, B, 256);
        for (i = 0; i < 256; i++) if (!isfinite(A[i]) || !isfinite(B[i]) || fabsf(A[i]) > 0.9f || fabsf(B[i]) > 0.9f) { bad++; if (bad < 5) printf("FAIL block %d: %f %f\n", n, A[i], B[i]); }
    }
    printf("failures: %d\n", bad);
    return bad != 0;
}
