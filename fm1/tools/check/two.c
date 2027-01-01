/* The second track (two.h): its steps in time, ties, locks, recording, no note left standing, its tables where the synth's engine
 * leaves them, and wild ones for sanitizers. gcc -O1 -g -w -fsanitize=address,undefined -DPLAT_HOST -I$FM1_BASE/include two.c ../../app/zip_frames.c -lm */
#include "../../app/dsp.c"
#include "cores.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const preset_t *const T[NENG] = {OR_PRESET, MO_PRESET, WO_PRESET, ZI_PRESET, CO_PRESET, AC_PRESET, OL_PRESET, GS_PRESET};
static const int N[NENG] = {OR_NPRESET, MO_NPRESET, WO_NPRESET, ZI_NPRESET, CO_NPRESET, AC_NPRESET, OL_NPRESET, GS_NPRESET};
#undef TK
#define TK tr2                           /* (vm, P: the second track's) */
static float x[512];
static int bad, nan_;
static float block(void) { float m = 0.0f; int i; dsp_render(x, x + 256, 256); for (i = 0; i < 512; i++) { if (!(fabsf(x[i]) < 4.0f)) nan_++; m = fmaxf(m, fabsf(x[i])); } return m; }
static void run(int n) { while (n--) block(); }
#define OK(c, ...) do { if (!(c)) { printf("FAIL "); printf(__VA_ARGS__); puts(""); bad++; } } while (0)
static void clear(void)
{
    int i, k;
    for (i = 0; i < NPAT; i++) {
        memset(&dsp_pat[i], 0, sizeof *dsp_pat); dsp_pat[i].steps = 16; dsp_pat[i].rate = 3; dsp_pat2[i] = dsp_pat[i];
        for (k = 0; k < NSTEP; k++) { dsp_pat[i].s[k].vel = dsp_pat2[i].s[k].vel = 100; dsp_pat[i].s[k].play = dsp_pat2[i].s[k].play = 10 << 4 | 1; }
        memset(dsp_lock[i], 0, sizeof *dsp_lock); memset(dsp_lock2[i], 0, sizeof *dsp_lock2); dsp_drum[i].len = 16;
    }
}
static void put(int k, int n, int len) { dsp_pat2[0].s[k].n[0] = (uint8_t)n; dsp_pat2[0].s[k].len = (uint8_t)len; }
static int up(void) { int i, n = 0; for (i = 0; i < 8; i++) n += vm.v[i].active && vm.v[i].held; return n; }
static void stop(void) { dsp_play = 0; run(2); }
static unsigned rs = 12345u;
static int rnd(int n) { rs = rs * 1664525u + 1013904223u; return (int)((rs >> 12) % (unsigned)n); }
int main(void)
{
    int e, i, k, b;
    dsp_init(); clear(); run(4);
    /* steps in time: 7 steps of its own under 16, at 120 a sixteenth is 21.53 blocks */
    for (e = ENG_ACID; e <= ENG_GLOSS; e++) {
        int last = -1, at = 0, wrong = 0, hits = 0;
        uint32_t n0;
        clear(); dsp_two(e, T[e][0].v, 1); run(4);
        dsp_pat2[0].steps = 7; put(0, 48, 2); put(3, 55, 2); put(5, 60, 2);
        n0 = dsp_view.tnotes; dsp_play = 1;
        for (b = 0; b < 21 * 23; b++) {
            uint32_t n = dsp_view.tnotes;
            block();
            if (dsp_view.tnotes != n) { int s = (int)(((float)b + 1.5f) / 21.5332f); hits++; if ((s % 7 != 0 && s % 7 != 3 && s % 7 != 5)) wrong++; }
        }
        OK(hits >= 8 && !wrong, "engine %d: %d notes, %d out of place", e, hits, wrong);
        OK(tw.pass >= 2, "engine %d: its own length", e);
        stop(); OK(up() == 0, "engine %d: %d notes left standing", e, up());
    }
    /* a slide ties the note before it: never a gap, over the pattern's end too */
    clear(); dsp_two(ENG_ACID, T[ENG_ACID][0].v, 1); run(4);
    put(0, 40, 2); put(4, 47, 2); put(12, 35, 2); dsp_pat2[0].s[0].slide = dsp_pat2[0].s[4].slide = 1;
    dsp_play = 1; run(3);
    { int gap = 0, g4 = 0; for (b = 3; b < 700; b++) { int s = (int)(((float)b + 0.5f) / 21.5332f) % 16; block(); if (s == 2 || s == 14) gap += !ac2.gate; if (s == 9) g4 += ac2.gate; } OK(!gap, "a tie with a gap: %d", gap); OK(!g4, "a note too long: %d", g4); }
    stop(); OK(!ac2.gate, "a tied note left standing");
    /* the same to a step that never comes (CHANCE 0), and to a fill that isn't */
    dsp_pat2[0].s[4].play = step_play(10, WH_FILL, 1);
    dsp_play = 1; run(430); stop(); OK(!ac2.gate && tw.sn == 0, "tied to a fill, left standing");
    /* locks: on their step, until the next that plays */
    clear(); dsp_two(ENG_OPL, T[ENG_OPL][0].v, 1); run(4);
    put(0, 48, 1); put(4, 50, 1); dsp_lock2[0][0] = lock_word(LOCK_ENG(ENG_OPL, OL_FEEDBACK), 4, 7.0f); dsp_lock_edits++;
    dsp_play = 1; run(43); { float was = P[OL_FEEDBACK]; run(54); OK(P[OL_FEEDBACK] == 7.0f && was == set2[OL_FEEDBACK], "a lock: %g then %g", was, P[OL_FEEDBACK]); }
    run(270); OK(P[OL_FEEDBACK] == set2[OL_FEEDBACK], "a lock stays"); stop();
    /* recorded over MIDI while it plays, and by nothing else */
    clear(); dsp_two(ENG_OPL, T[ENG_OPL][0].v, 1); run(4); dsp_rec = 1; dsp_play = 1; run(43);
    dsp_midi(0xF2, 60, 100); run(43); dsp_midi(0xF2, 60, 0); run(5);
    { int n = 0, at = -1; for (k = 0; k < 16; k++) if (dsp_pat2[0].s[k].n[0]) { n++; at = k; } OK(n == 1 && at == 2 && dsp_pat2[0].s[2].len >= 7 && dsp_pat2[0].s[2].len <= 9, "recorded: %d steps, at %d, length %d", n, at, at < 0 ? 0 : dsp_pat2[0].s[at].len);
      for (k = 0, n = 0; k < 16; k++) n += dsp_pat[0].s[k].n[0] != 0; OK(!n, "recorded into the synth's"); }
    dsp_rec = 0; stop();
    /* all sound off while a note is being recorded, on the synth's channel and on its own, all notes off, and a panic: as long as it was held till then, and what comes after changes nothing */
    for (i = 0; i < 4; i++) {
        int len;
        clear(); dsp_rec = 1; dsp_play = 1; run(43); dsp_midi(0xF2, 60, 100); run(86);
        if (i == 3) dsp_panic(); else dsp_midi(i ? 0xF4 : 0xB0, i == 2 ? 123 : 120, 0);
        run(43); len = dsp_pat2[0].s[2].len; dsp_midi(0xF2, 60, 0); run(5); dsp_rec = 0; stop();
        OK(len >= 15 && len <= 17 && dsp_pat2[0].s[2].len == len && !tw.rn && !up(), "all sound off %d: length %d, then %d", i, len, dsp_pat2[0].s[2].len);
        /* a step half entered by hand is done with too */
        clear(); dsp_cur = 0; dsp_rec = 1; run(2); dsp_midi(0xF2, 60, 100); run(2);
        if (i == 3) dsp_panic(); else dsp_midi(i ? 0xF4 : 0xB0, i == 2 ? 123 : 120, 0);
        run(2); OK(!tw.entry, "all sound off %d: a step still being entered", i); dsp_midi(0xF2, 60, 0); run(2);
        dsp_midi(0xF2, 64, 100); run(2); dsp_midi(0xF2, 64, 0); run(2);          /* the next note goes to the next step: the first keeps its own */
        OK(dsp_pat2[0].s[0].n[0] == 60 && dsp_pat2[0].s[1].n[0] == 64 && dsp_cur == 2, "all sound off %d: steps %d %d, at %d", i, dsp_pat2[0].s[0].n[0], dsp_pat2[0].s[1].n[0], dsp_cur);
        dsp_rec = 0; dsp_cur = 0;
        if (i != 1 && i != 2) {          /* the synth's too */
            clear(); dsp_rec = 1; run(2); dsp_key(60, 100); run(2); if (i) dsp_panic(); else dsp_midi(0xB0, 120, 0); run(2); dsp_key(60, 0); run(2); dsp_key(64, 100); run(2); dsp_key(64, 0); run(2);
            OK(dsp_pat[0].s[0].n[0] == 60 && dsp_pat[0].s[1].n[0] == 64 && dsp_cur == 2, "all sound off %d, the synth: steps %d %d, at %d", i, dsp_pat[0].s[0].n[0], dsp_pat[0].s[1].n[0], dsp_cur);
            dsp_rec = 0; dsp_cur = 0;
        }
    }
    /* one pitch by a key and over MIDI is one note of the step being entered: let go of, the next goes to the next step */
    for (i = 0; i < 2; i++) {
        clear(); dsp_cur = 0; dsp_rec = 1; run(2);
        for (k = 0; k < 2; k++) { if (i) dsp_key(60, 100); else dsp_midi(0xF2, 60, 100); run(1); }
        if (i) dsp_key(60, 0); else dsp_midi(0xF2, 60, 0); run(2); OK(dsp_cur == 1, "a pitch twice, track %d: at step %d", 2 - i, dsp_cur);
        dsp_rec = 0; dsp_cur = 0; run(1);
    }
    /* a panic with a step half entered on both tracks, the second one shorter: on to the synth's next step, once */
    clear(); dsp_pat2[0].steps = 4; dsp_cur = 3; dsp_rec = 1; run(2); dsp_key(60, 100); dsp_midi(0xF2, 48, 100); run(2); dsp_panic(); run(2);
    OK(dsp_cur == 4 && !tw.entry && !sq.entry, "a panic, both entering: at step %d", dsp_cur); dsp_rec = 0; dsp_cur = 0; dsp_key(60, 0); dsp_midi(0xF2, 48, 0); run(2);
    clear(); dsp_pat[0].steps = 1; dsp_cur = 0; dsp_rec = 1; run(2); dsp_key(60, 100); dsp_midi(0xF2, 48, 100); run(2); dsp_panic(); run(2);
    OK(dsp_cur == 0, "a panic, both entering, the synth's one step long: at step %d", dsp_cur); dsp_rec = 0; dsp_cur = 0; dsp_key(60, 0); dsp_midi(0xF2, 48, 0); run(2);
    clear(); dsp_cur = 0; dsp_rec = 1; run(2); dsp_key(60, 100); run(2); dsp_cur = 1; run(2); dsp_midi(0xF2, 48, 100); run(2); dsp_cur = 0; dsp_panic(); run(2);
    OK(dsp_cur == 2, "a panic, each entering a step of its own: at step %d", dsp_cur); dsp_rec = 0; dsp_cur = 0; dsp_key(60, 0); dsp_midi(0xF2, 48, 0); run(2);
    clear(); dsp_cur = 0; dsp_rec = 1; run(2); dsp_key(60, 100); dsp_midi(0xF2, 48, 100); run(2); dsp_seq_moves[0]++; dsp_panic(); run(2);
    OK(dsp_cur == 1, "a panic, the synth's step moved meanwhile: at step %d", dsp_cur); dsp_rec = 0; dsp_cur = 0; dsp_key(60, 0); dsp_midi(0xF2, 48, 0); run(2);
    /* COIL's springs beside the second track, with no time to spare: in the order they came, one a block */
    clear(); dsp_set(ENG_COIL, T[ENG_COIL][0].v, 1); dsp_two(ENG_OPL, T[ENG_OPL][2].v, 1); run(8); late_test = 2;
    dsp_midi(0xF2, 48, 100); run(2); OK(tw.busy, "the second track isn't busy");
    {
        int w[4], na, nb;
        dsp_key(60, 100); block(); for (na = i = 0; i < COIL_VOICES; i++) na += cvv[i].active && cvv[i].wait;
        dsp_key(64, 100); block(); for (nb = i = 0; i < COIL_VOICES; i++) { w[i] = cvv[i].active && cvv[i].wait; if (w[i]) nb += cvv[i].pendnote; }
        OK(na == 1 && nb == 64, "a new spring before one that waits: %d waited, then %d", na, nb);
        block(); for (nb = i = 0; i < COIL_VOICES; i++) nb += cvv[i].active && cvv[i].wait;
        OK(!nb, "a spring waits for more than a block");
    }
    dsp_key(60, 0); dsp_key(64, 0); late_test = 0; run(60); dsp_midi(0xB0, 120, 0); run(2); dsp_midi(0xF2, 48, 100); run(2); late_test = 2;
    cvv[0].active = cvv[0].pend = cvv[1].active = cvv[1].pend = 1; cvv[0].wait = 9; cvv[1].wait = 7; cvv[0].pendnote = 64; cvv[1].pendnote = 60;       /* the newer one in the lower voice */
    block(); OK(cvv[0].wait && !cvv[1].wait, "of two that wait the newer spring first"); block(); OK(!cvv[0].wait, "and then not the other");
    late_test = 0; dsp_key(60, 0); dsp_key(64, 0); dsp_midi(0xF2, 48, 0); run(400);
    /* a step ahead of its time isn't played twice */
    clear(); dsp_rec = 1; dsp_play = 1; run(38); { uint32_t n = dsp_view.tnotes; dsp_midi(0xF2, 62, 100); run(20); OK(dsp_view.tnotes == n + 1, "recorded ahead: heard %u times", dsp_view.tnotes - n); dsp_midi(0xF2, 62, 0); run(2); } dsp_rec = 0; stop();
    /* muted: silent at once, and its notes let the synth's voices be */
    clear(); put(0, 48, 60); dsp_play = 1; run(30); dsp_two_mute = 1; run(40); OK(block() < 1e-4f && !tw.busy, "muted, and heard"); dsp_two_mute = 0; stop();
    dsp_midi(0xF2, 50, 100); run(4); dsp_midi(0xB0, 120, 0); run(5); OK(block() < 1e-3f && !up(), "all sound off");     /* (a block more since r76: the low cut rings out, 28 Hz) */
    dsp_midi(0xF2, 50, 100); run(4); dsp_two(-1, 0, 1); run(8); OK(block() < 1e-3f, "none, and heard"); dsp_midi(0xF2, 50, 0); run(1);
    /* OPL's tables: the same sound whatever engine the synth goes to */
    {
        static float one[600][512];
        int pass, worst = 0; float d = 0.0f, m = 0.0f;
        for (pass = 0; pass < 2; pass++) {
            dsp_set(ENG_ORBIT, T[0][0].v, 1); run(8); clear(); dsp_panic(); dsp_two(-1, 0, 1); run(4); dsp_two(ENG_OPL, T[ENG_OPL][3].v, 1); run(6);
            for (k = 0; k < 16; k += 2) put(k, 45 + k, 6);
            ol.lph = 0.0f; dsp_play = 1;
            for (b = 0; b < 600; b++) {
                static const uint8_t Q[8] = {ENG_ZIP, ENG_COIL, ENG_GLOSS, ENG_ZIP, ENG_GLOSS, ENG_MODAL, ENG_ZIP, ENG_ORBIT};
                if (pass && b % 70 == 30) dsp_set(Q[b / 70 % 8], T[Q[b / 70 % 8]][1].v, 1);
                block();
                if (!pass) memcpy(one[b], x, sizeof x); else for (i = 0; i < 512; i++) { float q = fabsf(x[i] - one[b][i]); m = fmaxf(m, fabsf(x[i])); if (q > d) { d = q; worst = b; } }
            }
            stop();
        }
        OK(d < 2e-3f && m > 0.02f, "its sound changes with the synth's engine: %g of %g in block %d", d, m, worst);
        printf("the tables: %g of %g\n", d, m);
    }
    /* GLOSS, borrowed from the synth: one note beside ORBIT, WOB, ACID and OPL, asleep beside the others, and nothing of it on the screen */
    {
        static const float *v; float m = 0.0f, st = 0.0f, own = 0.0f, was;
        uint32_t g0, z0;
        dsp_set(ENG_ORBIT, T[0][0].v, 1); run(8); clear(); dsp_panic(); dsp_two(-1, 0, 1); run(4);
        v = T[ENG_GLOSS][19].v; dsp_two(ENG_GLOSS, v, 1); run(6);
        OK(tw.en == ENG_GLOSS && !tw.asleep && vm.n == 1, "GLOSS beside ORBIT: engine %d, asleep %d, %d voices", tw.en, tw.asleep, vm.n);
        g0 = dsp_view.gnotes; z0 = dsp_view.zgrab;
        dsp_midi(0xF2, 48, 100); dsp_midi(0xF2, 55, 100); for (b = 0; b < 20; b++) m = fmaxf(m, block());
        for (i = 0, k = 0; i < GLOSS_VOICES; i++) k += gv[i].active;
        OK(m > 0.02f && k == 1 && gv[0].active, "GLOSS's one note: peak %g, %d voices", m, k);
        OK(dsp_view.gnotes == g0 && dsp_view.zgrab == z0 && dsp_view.voices == 0 && dsp_view.playing == ENG_ORBIT, "GLOSS as the second track is on the screen");
        { float *q = zcmem.gloss.line[GLOSS_VOICES - 1][0], *o = zcmem.gloss.line[0][0]; float a = 0.0f, c = 0.0f; for (i = 0; i < 1476; i++) { a += fabsf(q[i]); c += fabsf(o[i]); } OK(a > 0.0f, "its string is not the last one"); }
        /* the synth takes ZIP while it sounds: down to silence within a block, no step in the sound, then asleep with its settings kept */
        { static float w[MAXP]; for (i = 0; i < MAXP; i++) w[i] = T[ENG_GLOSS][0].v[i]; w[GS_CTL_B] = 0.0f; w[GS_DRIVE] = 0.0f; w[GS_WIDTH] = 0.0f; w[GS_SUSTAIN] = 100.0f; v = w; }       /* (a low sine: its own steps are small) */
        dsp_midi(0xF2, 48, 0); dsp_midi(0xF2, 55, 0); dsp_two(ENG_GLOSS, v, 1); run(6); dsp_midi(0xF2, 36, 127); run(30); m = block();
        was = x[255];
        for (b = 0; b < 3; b++) { block(); for (i = 0; i < 256; i++) { own = fmaxf(own, fabsf(x[i] - was)); was = x[i]; } }
        dsp_set(ENG_ZIP, T[ENG_ZIP][1].v, 1);
        for (b = 0; b < 4; b++) { block(); for (i = 0; i < 256; i++) { st = fmaxf(st, fabsf(x[i] - was)); was = x[i]; } }
        OK(st < 2.0f * own + 1e-3f && m > 20.0f * own, "cut off as the synth takes ZIP: a step of %g, its own are %g, of a peak of %g", st, own, m);
        OK(tw.en == -1 && tw.asleep && !up() && set2[GS_MACHINE] == v[GS_MACHINE] && want2_eng == ENG_GLOSS, "beside ZIP: engine %d, asleep %d, %d held", tw.en, tw.asleep, up());
        dsp_midi(0xF2, 50, 100); run(4); OK(!up() && block() < 1e-4f, "asleep, and it plays"); dsp_midi(0xF2, 50, 0); dsp_midi(0xF2, 36, 0);
        /* the synth's own GLOSS: this track's settings and notes change nothing in it */
        {
            static float one[80][512]; int pass; float d = 0.0f; m = 0.0f;
            for (pass = 0; pass < 2; pass++) {
                dsp_set(ENG_ZIP, T[ENG_ZIP][1].v, 1); run(4); dsp_midi(0xB0, 120, 0); dsp_set(ENG_GLOSS, T[ENG_GLOSS][13].v, 1); run(6);
                gs.rng.s = 0x6105u; gs.lph = gs.wph = 0.0f; gs.count = 0;
                dsp_midi(0x90, 52, 100); dsp_midi(0x90, 59, 100);
                for (b = 0; b < 80; b++) {
                    if (pass && b == 10) dsp_two(ENG_GLOSS, T[ENG_GLOSS][21].v, 1);
                    if (pass && b == 20) dsp_midi(0xF2, 40, 127);
                    if (pass && b == 30) { static float w[MAXP]; for (i = 0; i < MAXP; i++) w[i] = T[ENG_GLOSS][4].v[i]; dsp_two(ENG_GLOSS, w, 0); }
                    if (pass && b == 40) dsp_midi(0xF4, 120, 0);
                    block();
                    if (!pass) memcpy(one[b], x, sizeof x); else for (i = 0; i < 512; i++) { d = fmaxf(d, fabsf(x[i] - one[b][i])); m = fmaxf(m, fabsf(x[i])); }
                }
                dsp_midi(0x80, 52, 0); dsp_midi(0x80, 59, 0); dsp_midi(0xF2, 40, 0); run(2);
                OK(tw.en == -1 && tw.asleep, "beside the synth's GLOSS: engine %d", tw.en);
            }
            OK(d < 1e-4f && m > 0.02f, "the synth's GLOSS hears the second track's: %g of %g", d, m);      /* (WIDTH's delays go on from where the first pass left them: some 4e-6) */
        }
        /* back beside WOB: awake, with the sound it was given meanwhile, and DIGI's waves stay as the synth goes on to OPL */
        dsp_midi(0xB0, 120, 0); dsp_two(ENG_GLOSS, T[ENG_GLOSS][16].v, 1); run(3); OK(tw.en == -1 && tw.asleep, "a new sound while asleep wakes it");
        dsp_set(ENG_WOB, T[ENG_WOB][0].v, 1); run(4);
        OK(tw.en == ENG_GLOSS && !tw.asleep && P[GS_MACHINE] == T[ENG_GLOSS][16].v[GS_MACHINE], "beside WOB again: engine %d, asleep %d, machine %g", tw.en, tw.asleep, P[GS_MACHINE]);
        run(200); k = gd.done; OK(k == GWAVES, "DIGI's waves: %d made", k);
        dsp_midi(0xF2, 60, 100); run(10); m = block(); dsp_set(ENG_OPL, T[ENG_OPL][3].v, 1); run(10);
        OK(gd.done == GWAVES && tw.en == ENG_GLOSS && block() > 0.3f * m && m > 0.01f, "the synth to OPL: %d waves, peak %g then %g", gd.done, m, block());
        dsp_midi(0xF2, 60, 0);
        /* a lock of its own, and MODE as a fresh sound */
        clear(); put(0, 48, 1); put(4, 50, 1); dsp_lock2[0][0] = lock_word(LOCK_ENG(ENG_GLOSS, GS_CUTOFF), 4, 500.0f); dsp_lock_edits++;
        dsp_play = 1; run(43); { float w0 = P[GS_CUTOFF]; run(54); OK(fabsf(P[GS_CUTOFF] - 500.0f) < 1.0f && w0 == set2[GS_CUTOFF], "GLOSS's lock: %g then %g", w0, P[GS_CUTOFF]); } stop();
        /* asleep while the sequencer runs: it keeps its place, and comes in on its step */
        clear(); dsp_pat2[0].steps = 16; for (k = 0; k < 16; k += 4) put(k, 48 + k, 2);
        dsp_set(ENG_COIL, T[ENG_COIL][0].v, 1); dsp_play = 1; run(200); OK(tw.asleep && tw.k >= 0 && !up(), "asleep beside COIL, playing: step %d", tw.k);
        { int kk = tw.k; uint32_t n0 = dsp_view.tnotes; dsp_set(ENG_ACID, T[ENG_ACID][0].v, 1); run(120); OK(!tw.asleep && dsp_view.tnotes > n0 && tw.k != kk, "awake beside ACID, playing: %u notes", dsp_view.tnotes - n0); }
        stop(); OK(!up(), "GLOSS: %d notes left standing", up());
        /* asleep and awake again before a block has passed (MIDI's start brought a sound, the next block another): set up as a fresh sound all the same, no voice left sounding */
        { static float w[MAXP]; for (i = 0; i < MAXP; i++) w[i] = T[ENG_GLOSS][0].v[i]; w[GS_SUSTAIN] = 100.0f; dsp_two(ENG_GLOSS, w, 1); run(6); }
        dsp_midi(0xF2, 36, 127); run(10); OK(tw.busy && gv[0].active, "a held note before the short sleep");
        tk = &tr2; two_doze_in(); tk = &tr1; run(6);
        OK(tw.en == ENG_GLOSS && !tw.asleep && !gv[0].active && block() < 1e-4f, "a sleep shorter than a block: engine %d, voice %d, peak %g", tw.en, gv[0].active, block());
        dsp_midi(0xF2, 36, 0); run(2);
        /* the speed test's loops work where DIGI's waves are: they are made again */
        dsp_two(ENG_GLOSS, T[ENG_GLOSS][16].v, 1); run(200); OK(gd.done == GWAVES, "the waves before the loops"); sp_kernel(0); OK(!gd.done && !gd.have, "the speed test leaves DIGI's waves standing"); run(200); OK(gd.done == GWAVES, "the waves after the loops");
        dsp_two(-1, 0, 1); dsp_set(ENG_ORBIT, T[0][0].v, 1); run(8);
    }
    /* wild */
    for (b = 0; b < 30000; b++) {
        int q = rnd(400);
        pat_t *p = &dsp_pat2[rnd(NPAT)];
        if (q < 60) { step_t *s = &p->s[rnd(NSTEP)]; for (i = 0; i < 4; i++) s->n[i] = (uint8_t)(rnd(3) ? 0 : 1 + rnd(127)); if (!s->n[0]) s->n[0] = (uint8_t)rnd(128); s->len = (uint8_t)rnd(256); s->slide = rnd(2); s->play = step_play(rnd(11), rnd(16), 1 + rnd(8)); s->vel = 1 + rnd(127); }
        else if (q < 90) { e = rnd(3) ? rnd(2) ? ENG_ACID : ENG_OPL : ENG_GLOSS; k = rnd(NPS[e]); dsp_lock2[rnd(NPAT)][rnd(NLOCK)] = lock_word(LOCK_ENG(e, k), rnd(NSTEP), SPECS[e][k].lo + (SPECS[e][k].hi - SPECS[e][k].lo) * 0.01f * (float)rnd(101)); dsp_lock_edits++; }
        else if (q < 94) { static float v[MAXP]; e = rnd(5) ? rnd(3) ? rnd(2) ? ENG_ACID : ENG_OPL : ENG_GLOSS : -1; if (e >= 0) for (k = 0; k < NPS[e]; k++) v[k] = rnd(3) ? T[e][0].v[k] : SPECS[e][k].isint ? SPECS[e][k].lo + (float)rnd((int)(SPECS[e][k].hi - SPECS[e][k].lo) + 1) : spec_value(&SPECS[e][k], 0.01f * (float)rnd(101)); dsp_two(e, v, rnd(2)); }
        else if (q < 98) { e = rnd(NENG); dsp_set(e, T[e][rnd(N[e])].v, 1); }
        else if (q < 110) p->steps = (uint8_t)(1 + rnd(NSTEP));
        else if (q < 116) { p->transpose = (int8_t)(rnd(49) - 24); p->mutate = (uint8_t)rnd(101); p->ramp = rnd(3); }
        else if (q < 122) dsp_patn = rnd(NPAT);
        else if (q < 126) dsp_play = rnd(4) != 0;
        else if (q < 129) dsp_rec = rnd(2);
        else if (q < 160) dsp_midi(0xF2, (uint32_t)rnd(128), rnd(2) ? 1 + rnd(127) : 0);
        else if (q < 164) dsp_midi(0xF4, rnd(2) ? 64 : rnd(2) ? 1 : 123, rnd(128));
        else if (q < 166) dsp_midi(0xF3, rnd(128), rnd(128));
        else if (q < 170) { dsp_two_mute = rnd(3) == 0; dsp_two_fx = rnd(2); dsp_two_level = rnd(101); }
        else if (q < 176) { i = rnd(NPAT); dsp_pat[i].steps = 1 + rnd(NSTEP); dsp_pat[i].rate = rnd(6); dsp_pat[i].swing = rnd(61); }
        else if (q < 178) dsp_clock(0xFA + rnd(3));
        else if (q < 180) { dsp_two_moves[rnd(NPAT)]++; }
        else if (q < 190) dsp_midi(rnd(2) ? 0x90 : 0x80, (uint32_t)(30 + rnd(60)), 100);
        else if (q == 190) dsp_panic();
        else if (q < 195) dsp_fx[rnd(2) ? FX_MIX : FX_VERB] = (float)rnd(100);
        else if (q < 198) { dsp_arp[AR_TEMPO] = 40.0f + (float)rnd(200); }
        block();
    }
    dsp_play = 0; dsp_midi(0xF4, 64, 0); dsp_midi(0xF4, 123, 0); run(3);
    OK(!up() && !tw.sn, "after wild ones: %d held, %d listed", up(), tw.sn); OK(!nan_, "not finite: %d", nan_);
    printf("second track: %s\n", bad ? "FAIL" : "ok");
    return bad != 0;
}
