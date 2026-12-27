/* the sequencer and the effects: steps on time, no note left behind, in step with a MIDI clock, recording; the effects
 * nothing at 0, finite and bounded at their limits, and silent again after.
 * gcc -O1 -g -fsanitize=address,undefined -DPLAT_HOST -I$FM1_BASE/include seq.c ../../app/zip_frames.c -lm */
#include "../../app/dsp.c"
#include "cores.h"
static int rt_n[3];
static void tick(void) { int o = dsp_tick(); rt_n[2] += o & 1; rt_n[0] += o >> 1 & 1; rt_n[1] += o >> 2 & 1; }
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
static float L[256], R[256];
static int bad, off;
static double run(int n)
{
    double p = 0; int i;
    while (n--) { dsp_render(L, R, 256); for (i = 0; i < 256; i++) { double a = fmax(fabs(L[i]), fabs(R[i])); if (!isfinite(a) || !isfinite(fx.lp[0] + fx.damp[0] + fxw[0][i])) bad++; p = fmax(p, a); } }
    return p;
}
static void fail(int c, const char *s) { if (c) { off++; printf("FAILED: %s\n", s); } }
static int held(void) { int i, n = 0; for (i = 0; i < 8; i++) n += vm.v[i].active && vm.v[i].held; return n; }
static void clear(void) { int p, i; memset(dsp_lock, 0, sizeof dsp_lock); dsp_lock_edits++; memset(dsp_pat, 0, sizeof dsp_pat); for (p = 0; p < NPAT; p++) { dsp_pat[p].steps = 16; dsp_pat[p].rate = 3; for (i = 0; i < NSTEP; i++) { dsp_pat[p].s[i].vel = 100; dsp_pat[p].s[i].play = 10 << 4 | 1; } } }
static float u(void) { return (float)rand() / (float)RAND_MAX; }
int main(void)
{
    static const preset_t *const T[NENG] = {OR_PRESET, MO_PRESET, WO_PRESET, ZI_PRESET, CO_PRESET, AC_PRESET, OL_PRESET, GS_PRESET};
    int e, i, k;
    dsp_init(); clear();
    {   /* 16ths at 120: a step every 5512.5 samples, over 64 rounds */
        int last = -1, n = 0; double worst = 0, at0 = 0;
        for (i = 0; i < 16; i++) { dsp_pat[0].s[i].n[0] = 60; dsp_pat[0].s[i].len = 2; }
        dsp_play = 1;
        for (k = 0; k < 22000; k++) { run(1); if (dsp_view.step != last) { last = dsp_view.step; if (!n) at0 = k * 256.0; worst = fmax(worst, fabs(k * 256.0 - at0 - n * 5512.5)); n++; } }
        printf("%d steps, the furthest from its time %.1f ms (a block is 5.8)\n", n, worst / 44.1); fail(worst > 600 || n < 1000, "steps on time");
        dsp_play = 0; run(3); fail(held() || sq.sn, "stop ends the notes");
    }
    for (e = 0; e < NENG; e++) {        /* wild patterns in every engine */
        dsp_set(e, T[e][0].v, 1); run(3);
        for (k = 0; k < 40; k++) {
            pat_t *p = &dsp_pat[rand() % 2];
            p->steps = (uint8_t)(1 + rand() % 64); p->rate = (uint8_t)(rand() % 6); p->swing = (uint8_t)(rand() % 61); p->mutate = (uint8_t)(rand() % 101); p->transpose = (int8_t)(rand() % 49 - 24);
            for (i = 0; i < NSTEP; i++) { int j; for (j = 0; j < 4; j++) p->s[i].n[j] = u() < 0.4f && (!j || p->s[i].n[j - 1]) ? (uint8_t)(1 + rand() % 127) : 0; p->s[i].len = (uint8_t)(rand() % (rand() % 4 ? 8 : 256)); p->s[i].play = (uint8_t)((rand() % 11) << 4 | (1 + rand() % 8)); }
            for (i = 0; i < NLOCK; i++) {        /* any setting the page lets one lock */
                int r = rand() % 3, q = rand() % (r ? NPS[e] : FX_NP + LF_NP), id = r ? LOCK_ENG(e, q) : q < FX_NP ? LOCK_FX(q) : LOCK_LFO(q - FX_NP); const pspec_t *sp = lock_spec(id);
                if (!sp || (r && ((e == 0 && (q == OR_VOICES || q == OR_VOICE_MODE)) || (e == 1 && (q == MO_VOICES || q == MO_VOICE_MODE)) || (e == 2 && q == WO_LEGATO) || (e == 3 && (q == ZI_VOICES || q == ZI_VOICE_MODE || q == ZI_SOURCE)) || (e == 4 && q == CO_VOICES)))) dsp_lock[rand() % 2][i] = 0;
                else dsp_lock[rand() % 2][i] = lock_word(id, rand() % 64, spec_value(sp, u()));
            }
            dsp_lock_edits++;
            dsp_patn = rand() % 2; dsp_play = 1; dsp_rec = u() < 0.3f; dsp_arp[AR_ON] = u() < 0.3f;
            for (i = 0; i < 12; i++) { int nn = 40 + rand() % 40; dsp_midi(0x90, nn, 90); run(1 + rand() % 6); dsp_midi(0x80, nn, 0); if (u() < 0.2f) dsp_patn ^= 1; }
            dsp_play = 0; dsp_rec = 0; dsp_arp[AR_ON] = 0; run(4);
            if (held() || sq.sn || ar.sn || sq.rn) { printf("engine %d: held %d, %d %d %d\n", e, held(), sq.sn, ar.sn, sq.rn); off++; }
        }
    }
    {   /* a MIDI clock at 133.7 BPM while the tempo here says 120 */
        double t = 0, due = 0, worst = 0; int n = 0; float bt;
        clear(); dsp_arp[AR_TEMPO] = 120; run(2); dsp_clock(0xFA);
        for (k = 0; k < 6000; k++) {
            while (due <= t) { dsp_clock(0xF8); if (n++ % 24 == 0 && n > 24) dsp_bpm(133.7f); due += 44100.0 * 60 / 133.7 / 24; }
            run(1); t += 256; bt = (float)(t / 44100 * 133.7 / 60);
            if (k > 600) worst = fmax(worst, fabs(sq.beats - bt));
        }
        printf("MIDI clock: never more than %.0f ms from it\n", worst * 60000 / 133.7); fail(worst * 60000 / 133.7 > 20, "MIDI clock");
        dsp_clock(0xFC); run(2); fail(dsp_play || sq.on, "MIDI stop"); dsp_bpm(120);
    }
    {   /* locks: every setting there and back, the step's own while it plays, as set before and after; a throw into the delay */
        int id, n = 0; double wide = 0; float v0;
        for (id = 0; id < LOCK_IDS; id++) {
            const pspec_t *sp = lock_spec(id);
            if (!sp) continue;
            for (i = 0; i <= 50; i++) {
                float v = spec_value(sp, i / 50.0f), b; uint32_t w;
                if (sp->isint) v = floorf(v + 0.5f);
                w = lock_word(id, i, v); b = lock_value(w);
                wide = fmax(wide, fabs(spec_norm(sp, b) - spec_norm(sp, v))); n++;
                if ((int)(w >> 22) - 1 != id || (int)(w >> 16 & 63) != i || (sp->isint && b != v)) { printf("lock %d at %g comes back as %g\n", id, v, b); off++; }
            }
        }
        printf("locks: %d values, the furthest off by %.5f %% of its knob\n", n, 100 * wide); fail(wide > 1e-3, "lock values");
        for (e = 0; e < NENG; e++) {
            static const int WHAT[NENG] = {OR_CUTOFF, MO_MATERIAL, WO_CUTOFF, ZI_CUTOFF, CO_HARMONIC, AC_CUTOFF, OL_OP1_LEVEL};
            int q = WHAT[e], ok = 1;
            clear(); dsp_patn = 0; dsp_set(e, T[e][0].v, 1); run(3); v0 = P[q];
            dsp_pat[0].s[0].n[0] = dsp_pat[0].s[4].n[0] = dsp_pat[0].s[8].n[0] = 60; dsp_pat[0].s[0].len = dsp_pat[0].s[4].len = dsp_pat[0].s[8].len = 8;
            dsp_lock[0][5] = lock_word(LOCK_ENG(e, q), 4, spec_value(&SPECS[e][q], 0.9f)); dsp_lock_edits++;
            dsp_play = 1; run(2);
            for (k = 0; k < 500; k++) { int st; float want_; run(1); st = sq.k; want_ = st >= 4 && st < 8 ? lock_value(dsp_lock[0][5]) : v0; if (fabsf(P[q] - want_) > 1e-6f) ok = 0; }
            fail(!ok, "a step's lock holds until the next that plays");
            while (sq.k != 5) run(1);
            dsp_play = 0; run(2); fail(P[q] != v0, "stop brings the setting back");
        }
        clear(); dsp_set(3, T[3][0].v, 1); run(3); for (i = 0; i < FX_NP; i++) dsp_fx[i] = 0; dsp_fx[FX_TIME] = 5; dsp_fx[FX_FEEDBACK] = 70; dsp_fx[FX_TONE] = 80; dsp_bpm(120);
        dsp_pat[0].s[0].n[0] = dsp_pat[0].s[2].n[0] = 60; dsp_pat[0].s[0].len = dsp_pat[0].s[2].len = 2; dsp_pat[0].steps = 64;
        dsp_lock[0][0] = lock_word(LOCK_FX(FX_MIX), 0, 100); dsp_lock_edits++;
        dsp_play = 1; run(50); fail(!fx.wet, "the throw opens the delay"); while (sq.k < 20) run(1);
        { double a = run(40); int m = 0; while (fx.wet && m < 9000) { run(1); m++; } printf("a delay throw: echoes at %.3f two bars on, off %.1f s later\n", a, m * 256 / 44100.0); fail(a < 1e-3 || fx.wet, "the throw rings on, then ends"); }
        dsp_play = 0; run(3);
    }
    {   /* MIDI's stop and continue */
        clear(); dsp_clock(0xFA); run(1); while (sq.k < 6) run(1); dsp_clock(0xFC); run(5); dsp_clock(0xFB); run(1); fail(sq.k != 6, "continue goes on"); dsp_clock(0xFC); run(2); dsp_clock(0xFA); run(1); fail(sq.k > 0, "start starts over"); dsp_clock(0xFC); run(2);
    }
    {   /* recorded while it plays: a note on step 4, held for two steps */
        clear(); dsp_patn = 0; dsp_set(0, T[0][0].v, 1); run(3); dsp_play = 1; dsp_rec = 1; run(2);
        while (sq.t < 4.1f) run(1);
        dsp_midi(0x90, 65, 127); while (sq.t < 6.1f) run(1);
        dsp_midi(0x80, 65, 0); run(2); dsp_rec = 0; dsp_play = 0; run(2);
        printf("recorded: step 4 note %d length %.2f velocity %d\n", dsp_pat[0].s[4].n[0], dsp_pat[0].s[4].len * 0.25, dsp_pat[0].s[4].vel);
        fail(dsp_pat[0].s[4].n[0] != 65 || abs(dsp_pat[0].s[4].len - 8) > 1, "recording");
    }
    {   /* who holds a note: the keys, the arpeggiator, the sequencer */
        int d;
        clear(); dsp_patn = 0; dsp_arp[AR_ON] = 0; dsp_set(0, T[0][0].v, 1); run(3);
        dsp_pat[0].s[0].n[0] = 60; dsp_pat[0].s[0].len = 2; dsp_play = 1; run(2); dsp_midi(0x90, 60, 100); while (sq.k < 3) run(1);
        fail(held() != 1, "a key held on through the sequencer's end of the same note"); dsp_play = 0; run(3); fail(held() != 1, "and through stop");
        dsp_midi(0x80, 60, 0); run(2); fail(held(), "until it is let go");
        dsp_play = 1; run(2); dsp_midi(0x90, 60, 100); run(1); dsp_midi(0x80, 60, 0); run(1); fail(held() != 1 || sq.k > 1, "the sequencer's holds on after the key"); while (sq.k < 3) run(1); fail(held(), "and then ends"); dsp_play = 0; run(3);
        dsp_midi(0x90, 50, 100); dsp_midi(0x90, 57, 100); run(2); dsp_arp[AR_ON] = 1; run(40); dsp_arp[AR_ON] = 0; run(3); fail(held() != 2, "keys play on when ARP goes off");
        dsp_midi(0x80, 50, 0); dsp_midi(0x80, 57, 0); run(2); fail(held(), "and end");
        for (i = 0; i < 20; i++) dsp_midi(0x90, 40 + i, 90);
        run(2); dsp_arp[AR_ON] = 1; run(1); for (i = 0; i < 20; i++) dsp_midi(0x80, 40 + i, 0); run(3); fail(held() || ar.sn, "twenty keys, then ARP"); dsp_arp[AR_ON] = 0; run(2);
        /* by hand: a key held since before doesn't move the step on; a pitch the step can't hold changes nothing */
        clear(); dsp_cur = 0; dsp_midi(0x90, 40, 90); run(1); dsp_rec = 1; dsp_midi(0x90, 64, 90); run(1); dsp_midi(0x80, 40, 0); run(1); fail(dsp_cur, "a stranger's release");
        dsp_midi(0x80, 64, 0); run(1); fail(dsp_cur != 1 || dsp_pat[0].s[0].n[0] != 64, "the step entered");
        dsp_pat[0].transpose = -24; dsp_pat[0].s[1].n[0] = 50; d = dsp_cur; dsp_midi(0x90, 110, 90); run(1); dsp_midi(0x80, 110, 0); run(1); fail(dsp_cur != d || dsp_pat[0].s[1].n[0] != 50, "a pitch out of range"); dsp_rec = 0;
        /* held over the change to another pattern */
        clear(); dsp_play = 1; dsp_rec = 1; run(2); while (sq.t < 14.1f) run(1); dsp_midi(0x90, 65, 100); run(1); dsp_patn = 1; while (sq.pat != 1 || sq.t < 2.1f) run(1); dsp_midi(0x80, 65, 0); run(2);
        printf("held over the pattern's end: length %.2f\n", dsp_pat[0].s[14].len * 0.25); fail(abs(dsp_pat[0].s[14].len - 16) > 1, "a length over the pattern's end"); dsp_play = dsp_rec = 0; dsp_patn = 0; run(3);
        /* COIL: VOICES turned as a chord waits its turn */
        { float v[MAXP]; for (i = 0; i < MAXP; i++) v[i] = i < CO_NP ? T[4][0].v[i] : 0; dsp_set(4, v, 1); run(3); for (i = 0; i < 4; i++) dsp_midi(0x90, 40 + 5 * i, 100); run(1); v[CO_VOICES] = 3; dsp_set(4, v, 0); run(4); for (i = 0, d = 0; i < COIL_VOICES; i++) d += cvv[i].active && cvv[i].held; fail(d, "VOICES lets a waiting note go"); }
        /* held over to a pattern at another rate: still in the steps of its own; moved meanwhile: left alone */
        for (d = 0; d < 2; d++) {
            clear(); dsp_set(0, T[0][0].v, 1); run(3); dsp_pat[1].rate = 1; dsp_play = 1; dsp_rec = 1; run(2); while (sq.t < 14.1f) run(1); dsp_midi(0x90, 65, 100); run(1); dsp_patn = 1; while (sq.pat != 1 || sq.t < 1.05f) run(1);
            dsp_seq_moves[3]++; if (d) { dsp_seq_moves[0]++; dsp_pat[0].s[14].len = 7; }
            dsp_midi(0x80, 65, 0); run(2);
            fail(d ? dsp_pat[0].s[14].len != 7 : abs(dsp_pat[0].s[14].len - 16) > 1, d ? "a step moved keeps its length" : "a length over a change of rate"); dsp_play = dsp_rec = 0; dsp_patn = 0; run(3);
        }
        /* stop with a key down: as long as it was held till then */
        for (d = 0; d < 2; d++) {
            clear(); dsp_cur = 0; dsp_rec = 1; if (d) dsp_clock(0xFA); else dsp_play = 1; run(2); while (sq.t < 4.1f) run(1); dsp_midi(0x90, 65, 100); run(1); while (sq.t < 7.1f) run(1);
            if (d) dsp_clock(0xFC); else dsp_play = 0;
            run(2); dsp_midi(0x80, 65, 0); run(1); if (abs(dsp_pat[0].s[4].len - 12) > 1) printf("length %d\n", dsp_pat[0].s[4].len); fail(abs(dsp_pat[0].s[4].len - 12) > 1 || dsp_cur, "stop ends a recorded note"); dsp_rec = 0;
        }
        /* by hand: another pattern chosen with the chord still down */
        clear(); dsp_cur = 2; dsp_rec = 1; dsp_midi(0x90, 60, 90); run(1); dsp_patn = 1; dsp_midi(0x90, 64, 90); run(1); dsp_midi(0x80, 60, 0); dsp_midi(0x80, 64, 0); run(1);
        fail(dsp_cur != 2 || dsp_pat[1].s[2].n[0] || dsp_pat[0].s[2].n[0] != 60 || dsp_pat[0].s[2].n[1] != 64, "a chord stays in its pattern"); dsp_rec = 0; dsp_patn = 0; dsp_cur = 0; run(2);
        /* the arpeggiator at a full gate, one key: the same pitch step after step; twelve keys; all notes off with one down */
        dsp_midi(0xB0, 123, 0); run(2);
        clear(); dsp_set(0, T[0][0].v, 1); dsp_arp[AR_GATE] = 100; dsp_arp[AR_ON] = 1; run(2); dsp_play = 1; dsp_rec = 1; run(2); dsp_midi(0x90, 60, 100); while (sq.k < 9) run(1); dsp_midi(0x80, 60, 0); run(2); dsp_play = dsp_rec = 0; dsp_arp[AR_ON] = 0; run(3);
        for (i = 2, d = 0; i < 8; i++) d += dsp_pat[0].s[i].n[0] != 60 || abs(dsp_pat[0].s[i].len - 4) > 1;
        if (d) for (i = 0; i < 10; i++) printf("step %d note %d length %d\n", i, dsp_pat[0].s[i].n[0], dsp_pat[0].s[i].len);
        fail(d, "the arpeggiator's repeated pitch");
        clear(); dsp_pat[0].steps = 64; dsp_play = 1; dsp_rec = 1; run(2); for (i = 0; i < 12; i++) { while (sq.t < i + 0.1f) run(1); dsp_midi(0x90, 50 + i, 100); run(1); } while (sq.t < 20.1f) run(1); for (i = 0; i < 12; i++) dsp_midi(0x80, 50 + i, 0); run(2);
        for (i = 0, d = 0; i < 12; i++) d += abs(dsp_pat[0].s[i].len - 4 * (20 - i)) > 1;
        fail(d, "twelve keys held");
        while (sq.t < 24.1f) run(1); dsp_midi(0x90, 65, 100); while (sq.t < 27.1f) run(1); dsp_midi(0xB0, 123, 0); run(2); fail(abs(dsp_pat[0].s[24].len - 12) > 1, "all notes off ends a recorded note"); dsp_play = dsp_rec = 0; run(3);
        /* by hand: the pattern emptied with a key down */
        clear(); dsp_cur = 0; dsp_rec = 1; dsp_midi(0x90, 60, 90); run(1); dsp_pat[0].s[0].n[0] = 0; dsp_seq_moves[0]++; dsp_cur = 3; dsp_midi(0x90, 64, 90); run(1); dsp_midi(0x80, 60, 0); run(1);
        fail(dsp_cur != 3 || dsp_pat[0].s[0].n[0] || dsp_pat[0].s[3].n[0] != 64, "a new step after the pattern was emptied"); dsp_midi(0x80, 64, 0); run(1); fail(dsp_cur != 4, "which moves on"); dsp_rec = 0; dsp_cur = 0; run(2);
        /* a MIDI start among the notes: the step at the cursor is left alone, a note right after it is the new take's first */
        for (d = 0; d < 2; d++) {
            clear(); dsp_cur = 5; dsp_pat[0].s[5].n[0] = 70; dsp_pat[0].s[5].len = 1; dsp_rec = 1; run(1);
            if (d) { dsp_clock(0xFA); run(1); while (sq.t < 9.1f) run(1); dsp_midi(0x90, 62, 100); }
            dsp_clock(0xFA); dsp_midi(0x90, 60, 100); run(1); fail(!sq.on || sq.k > 0 || sq.t > 0.5f, "start starts over at once"); while (sq.t < 2.1f) run(1); dsp_midi(0x80, 60, 0); dsp_midi(0x80, 62, 0); run(2);
            fail(dsp_pat[0].s[5].n[0] != 70 || dsp_pat[0].s[0].n[0] != 60 || abs(dsp_pat[0].s[0].len - 8) > 1 || (d && dsp_pat[0].s[9].n[0] != 62), "a start among the notes"); dsp_clock(0xFC); dsp_rec = 0; run(3); fail(sq.on, "and stop");
        }
        /* recorded ahead of the first step, as the pattern changes: the new one's first step still plays */
        clear(); dsp_cur = 0; dsp_pat[1].s[0].n[0] = 48; dsp_pat[1].s[0].len = 2; dsp_play = 1; dsp_rec = 1; run(2); while (sq.t < 15.7f) run(1); dsp_patn = 1; dsp_midi(0x90, 72, 100); run(1); dsp_midi(0x80, 72, 0); while (sq.pat != 1) run(1); run(1);
        fail(sq.sn != 1, "the first step of the next pattern"); dsp_play = dsp_rec = 0; dsp_patn = 0; run(3);
        /* LENGTH turned with the recorded key still down stands; the rest of a chord is as long as it was held */
        clear(); dsp_set(0, T[0][0].v, 1); dsp_pat[0].steps = 32; dsp_play = 1; dsp_rec = 1; run(2); while (sq.t < 4.1f) run(1); dsp_midi(0x90, 65, 100); while (sq.t < 6.1f) run(1); dsp_pat[0].s[4].len = 0; dsp_midi(0x80, 65, 0); run(2); fail(dsp_pat[0].s[4].len, "a LENGTH turned meanwhile");
        while (sq.t < 8.1f) run(1); dsp_midi(0x90, 60, 100); dsp_midi(0x90, 64, 100); while (sq.t < 10.1f) run(1); dsp_midi(0x80, 60, 0); while (sq.t < 12.1f) run(1); dsp_midi(0x80, 64, 0); run(2); fail(abs(dsp_pat[0].s[8].len - 16) > 1, "a chord let go in turn"); dsp_play = dsp_rec = 0; run(3);
        /* a start with no room in the queue: after the notes before it */
        clear(); dsp_cur = 5; dsp_rec = 1; dsp_midi(0x90, 60, 100); for (i = 0; i < 200; i++) dsp_midi(0xB0, 1, i & 127); dsp_clock(0xFA); run(1); fail(!sq.on || sq.k > 0 || dsp_pat[0].s[5].n[0] != 60, "a start with the queue full"); dsp_clock(0xFC); dsp_midi(0x80, 60, 0); dsp_rec = 0; dsp_cur = 0; run(3);
        /* start and stop with the queue full, then continue: from the top */
        clear(); dsp_play = 1; run(2); while (sq.k < 6) run(1); for (i = 0; i < 200; i++) dsp_midi(0xB0, 1, i & 127); dsp_clock(0xFA); dsp_clock(0xFC); run(2); dsp_clock(0xFB); run(1); fail(sq.k > 0, "continue after a start that had to wait"); dsp_clock(0xFC); run(3);
        /* the song: 1 twice, 3, 2; round again; from an entry on; a pattern's own sound comes with its first note, on time */
        {
            static const uint8_t W[8] = {0, 0, 2, 1, 0, 0, 2, 1}; int seen[8], m = 0, lastp = -1, lastk = 99; double at0 = 0, worst = 0; long blk = 0;
            clear(); dsp_song.n = 3; dsp_song.on = 1; dsp_song.e[0].pat = 0; dsp_song.e[0].times = 2; dsp_song.e[1].pat = 2; dsp_song.e[1].times = 1; dsp_song.e[2].pat = 1; dsp_song.e[2].times = 1; dsp_song_at = 0;
            for (i = 0; i < 3; i++) { dsp_pat[i].s[0].n[0] = 60; dsp_pat[i].s[0].len = 8; }
            dsp_set(0, T[0][0].v, 1); run(3); dsp_next_sound(0, -1, 0, 0); dsp_play = 1;
            while (m < 8) {
                int np; double q; run(1); blk++;
                if (dsp_view.step == 0 && lastk != 0) { seen[m] = dsp_view.pat; if (!m) at0 = blk; worst = fmax(worst, fabs((blk - at0) * 256.0 - m * 16 * 5512.5)); if (m && dsp_view.pat != lastp && dsp_view.playing != (dsp_view.pat == 2 ? 4 : dsp_view.pat == 1 ? 2 : 0)) { printf("pattern %d with engine %d\n", dsp_view.pat, dsp_view.playing); off++; } if (!held()) { printf("no first note in pattern %d\n", dsp_view.pat); off++; } lastp = dsp_view.pat; m++; }
                lastk = dsp_view.step; np = dsp_next_pat();
                if (np != dsp_view.pat && nx[0].pat != np) dsp_next_sound(0, np, np == 2 ? 4 : np == 1 ? 2 : 0, T[np == 2 ? 4 : np == 1 ? 2 : 0][0].v);
                (void)q;
            }
            fail(memcmp(seen, (int[8]){W[0], W[1], W[2], W[3], W[4], W[5], W[6], W[7]}, sizeof seen) != 0, "the song's order"); printf("song: the furthest from its time %.1f ms, over changes of engine\n", worst / 44.1); fail(worst > 600, "the song keeps time");
            dsp_play = 0; run(3); dsp_song_at = 2; dsp_play = 1; run(3); fail(dsp_view.pat != 1, "from the third entry"); dsp_play = 0; run(3); dsp_song.on = 0; dsp_next_sound(0, -1, 0, 0);
        }
        /* sounds: MIDI's start brings the first entry's, not that of the one chosen; a knob turned as a pattern begins doesn't keep its sound away */
        {
            static const char *const HOW[5] = {"stopped", "queue full", "while playing", "with a preset on its way", "without one ready"};
            for (d = 0; d < 5; d++) {
                clear(); dsp_song.n = 3; dsp_song.on = 1; for (i = 0; i < 3; i++) { dsp_song.e[i].pat = (uint8_t)i; dsp_song.e[i].times = 1; dsp_pat[i].s[0].n[0] = 60; dsp_pat[i].s[0].len = 8; }
                dsp_song_at = 2; dsp_set(1, T[1][0].v, 1); run(4); dsp_next_sound(0, 2, 4, T[4][0].v); if (d < 4) dsp_next_sound(1, 0, 2, T[2][0].v);
                if (d == 1) for (i = 0; i < 200; i++) dsp_midi(0xB0, 1, i & 127);
                if (d == 2) { dsp_play = 1; run(3); fail(dsp_view.playing != 4 || dsp_brought() != 1, "PLAY from the third entry with its sound"); while (sq.t < 5) run(1); }
                if (d == 3) dsp_set(3, T[3][0].v, 1);
                dsp_clock(0xFA); for (i = 0; i < 4 && !(sq.on && !sq.fa && sq.k == 0 && sq.pat == 0); i++) run(1);
                if (i > 2 || eng != (d < 4 ? 2 : 1) || !held() || dsp_brought() != (d < 4 ? 2 : 0)) { printf("MIDI's start %s: %d blocks, engine %d\n", HOW[d], i, eng); off++; }
                dsp_clock(0xFC); run(3);
            }
            for (d = 0; d < 6; d++) {
                clear(); dsp_song.on = 1; dsp_song.n = 2; dsp_song.e[0].pat = 0; dsp_song.e[1].pat = 1; dsp_song.e[0].times = dsp_song.e[1].times = 1; dsp_song_at = 0; for (i = 0; i < 2; i++) { dsp_pat[i].s[0].n[0] = 60; dsp_pat[i].s[0].len = 60; }
                dsp_next_sound(0, -1, 0, 0); dsp_next_sound(1, -1, 0, 0); dsp_set(0, T[0][0].v, 1); run(4); dsp_play = 1; run(3); dsp_next_sound(0, 1, 2, T[2][0].v); while (seq_sound_due(256) != (d & 1 ? 1 : 2)) run(1);
                dsp_set(d / 2 == 2 ? 3 : 0, T[d / 2 == 2 ? 3 : 0][0].v, d / 2 == 2); if (d / 2 == 1) run(1);
                for (i = 0; i < 6 && !(sq.pat == 1 && sq.k == 0); i++) run(1);
                if (sq.pat != 1 || eng != 2 || !held() || dsp_brought() != 1) { printf("set as a pattern begins, %d: pattern %d engine %d\n", d, sq.pat, eng); off++; }
                run(1); dsp_set(0, T[0][0].v, 1); fail(dsp_brought() != 0, "a preset on its way"); run(3); fail(dsp_brought() != 0 || eng != 0, "a preset after it"); dsp_play = 0; run(3);
            }
            dsp_song.on = 0; dsp_song_at = 0; dsp_next_sound(0, -1, 0, 0); dsp_next_sound(1, -1, 0, 0);
        }
        /* clock out: 24 a beat, start before the first, evenly, stop */
        {
            double left = 0, tt_ = 0, last = -1, worst = 0; int n0;
            clear(); dsp_set(0, T[0][0].v, 1); dsp_bpm(127); dsp_arp[AR_TEMPO] = 127; run(2); tick(); dsp_clock_out = 1; memset(rt_n, 0, sizeof rt_n); dsp_play = 1;
            for (k = 0; k < 6000; k++) { run(1); left += 256 / 44100.0 * 10000; while (left >= 1) { left -= 1; tt_ += 1; n0 = rt_n[1]; tick(); if (rt_n[1] != n0) { if (last >= 0 && rt_n[1] > 50) worst = fmax(worst, fabs(tt_ - last - 10000 * 60 / 127.0 / 24)); last = tt_; } } }
            { double want_ = 6000 * 256 / 44100.0 * 127 / 60 * 24; printf("clock out: %d clocks for %.1f, a gap at most %.2f ms off, %d start\n", rt_n[1], want_, worst / 10, rt_n[0]); fail(fabs(rt_n[1] - want_) > 2 || worst > 5 || rt_n[0] != 1, "clock out"); }
            dsp_play = 0; run(2); tick(); fail(rt_n[2] != 1, "and stop"); dsp_clock_out = 0; dsp_arp[AR_TEMPO] = 120; run(3);
        }
        /* from every engine to every other, notes held and the delay on or off */
        for (i = 0; i < 400; i++) {
            dsp_fx[FX_MIX] = rand() % 2 * 50; dsp_set(i % 5, T[i % 5][0].v, 1); run(rand() % 3); for (d = 0; d < 8; d++) dsp_midi(0x90, 36 + 5 * d, 100); run(1 + rand() % 3);
            dsp_fx[FX_MIX] = rand() % 2 * 50; { int e = rand() % 5; dsp_set(e, T[e][0].v, 1); e = 4 - rand() % 2; dsp_set(e, T[e][0].v, 0); } run(1 + rand() % 3); if (i % 5 == 0) for (d = 0; d < 8; d++) dsp_midi(0x80, 36 + 5 * d, 0);
        }
        { static const int E[4] = {0, 1, 3, 2}; for (i = 0; i < 4; i++) { dsp_fx[FX_MIX] = 0; dsp_midi(0xB0, 120, 0); dsp_set(E[i], T[E[i]][0].v, 1); run(400); for (d = 0; d < 8; d++) dsp_midi(0x90, 36 + 5 * d, 100); run(3); dsp_fx[FX_MIX] = 50; dsp_set(4, T[4][0].v, 1); run(6); } }
        dsp_fx[FX_MIX] = 0; dsp_midi(0xB0, 120, 0); run(3);
        /* a delay locked on a step the pattern doesn't reach costs no voices */
        clear(); dsp_set(4, T[4][0].v, 1); run(400); for (i = 0; i < 4; i++) dsp_pat[0].s[0].n[i] = (uint8_t)(40 + 5 * i); dsp_pat[0].s[0].len = 8; dsp_lock[0][0] = lock_word(LOCK_FX(FX_MIX), 20, 50); dsp_lock_edits++; dsp_play = 1; run(8); fail(held() != 4, "a lock past the end"); dsp_play = 0; run(3);
        /* the limit with the delay, also when only a later step opens it */
        clear(); dsp_set(4, T[4][0].v, 1); run(3); for (i = 0; i < 4; i++) dsp_pat[0].s[0].n[i] = (uint8_t)(40 + 5 * i); dsp_pat[0].s[0].len = 8; dsp_lock[0][0] = lock_word(LOCK_FX(FX_MIX), 8, 50); dsp_lock_edits++; dsp_play = 1; run(8); fail(held() > 3, "three notes in a pattern with the delay"); dsp_play = 0; run(3);
        clear(); dsp_fx[FX_MIX] = 0; dsp_midi(0xB0, 120, 0); run(400); for (i = 0; i < 4; i++) dsp_midi(0x90, 40 + 5 * i, 100); run(4); d = held(); dsp_fx[FX_MIX] = 50; run(2); fail(d != 4 || held() != 3, "and when it is turned up"); dsp_fx[FX_MIX] = 0; dsp_midi(0xB0, 120, 0); run(3);
    }
    {   /* the effects */
        float a[CH], b[CH]; double q; int j; for (i = 0; i < FX_NP; i++) dsp_fx[i] = 0; run(3000);
        for (i = 0; i < CH; i++) a[i] = b[i] = u();
        fx_run(a, a); fail(memcmp(a, b, sizeof a) != 0, "nothing at 0");
        dsp_panic(); dsp_set(4, T[4][0].v, 1); run(3);
        for (k = 0; k < 600; k++) {
            for (i = 0; i < FX_NP; i++) if (u() < 0.3f) dsp_fx[i] = i == FX_TIME ? (float)(rand() % 9) : u() < 0.4f ? 100.0f : u() < 0.3f ? 0.0f : 100.0f * u();
            if (u() < 0.2f) dsp_bpm(20 + 280 * u());
            dsp_midi(0x90, 30 + rand() % 60, 127); q = run(10); if (q > 0.8911) { printf("over the ceiling %.3f\n", q); off++; }
        }
        for (i = 0; i < FX_NP; i++) dsp_fx[i] = 100; dsp_fx[FX_TIME] = 5; dsp_fx[FX_CRUSH] = 0; run(2000); q = run(100); printf("feedback at 100 %%: settles at %.2f\n", q);
        dsp_midi(0xB0, 120, 0); dsp_fx[FX_FEEDBACK] = 60; dsp_fx[FX_DECAY] = 60; run(5000); q = run(100); printf("and 29 s after the last note: %.6f\n", q); fail(q > 1e-3, "the tails end");
        for (j = 0; j < FX_NP; j++) dsp_fx[j] = 0;
        run(3000); fail(fx.wet, "off once the tails are gone");
        dsp_fx[FX_MIX] = 100; dsp_fx[FX_VERB] = 100; q = run(400); printf("on again without a note: %.6f\n", q); fail(q > 1e-3, "no old echo");
    }
    {   /* the drums: on time, a length of their own, hits, mutes, recording, and nothing left behind */
        float at[64]; int m, j; uint32_t h0; double q;
        for (i = 0; i < FX_NP; i++) dsp_fx[i] = 0;
        dsp_midi(0xB0, 120, 0); clear(); dsp_play = 0; run(4); dsp_bpm(120); memset(dsp_drum, 0, sizeof dsp_drum); for (i = 0; i < NPAT; i++) dsp_drum[i].len = 16;
        dsp_kit = (drum_set_t){{0}, 40, 75, 0, {{0}}}; dsp_pat[0].steps = 16; dsp_pat[0].rate = 3; dsp_pat[0].swing = 0; dsp_patn = 0; dsp_song.on = 0;
        dsp_drum[0].len = 12; dsp_drum[0].s[DR_KICK][0] = DS_HIT; dsp_drum[0].s[DR_HAT][0] = DS_HIT | 3 << 2;         /* every 12 steps under a pattern of 16; four hats in the step */
        h0 = dsp_view.dhit[0]; j = (int)dsp_view.dhit[DR_HAT]; m = 0; dsp_play = 1;
        for (k = 0; k < 3100 && m < 12; k++) { uint32_t was = dsp_view.dhit[0]; run(1); if (dsp_view.dhit[0] != was) at[m++] = (float)k * 256; }
        for (i = 1, q = 0; i < m; i++) q = fmax(q, fabs(at[i] - at[0] - i * 12 * 5512.5)); run(20);
        printf("drums, 12 steps under 16: %d rounds, furthest off %.1f ms\n", m, q / 44.1); fail(m != 12 || q > 300, "the drums go round by themselves");
        fail((int)dsp_view.dhit[DR_HAT] - j != 48, "four hits in a step");
        dsp_kit.mute = 5; j = (int)(dsp_view.dhit[0] + dsp_view.dhit[2]); run(600); fail((int)(dsp_view.dhit[0] + dsp_view.dhit[2]) != j, "muted"); dsp_kit.mute = 0;
        dsp_drum_key(DR_SNARE, 127); run(3); for (i = 0, j = 0; i < 12; i++) j += dsp_drum[0].s[1][i] != 0; fail(j, "not recorded unless REC is on");
        dsp_rec = 1; dsp_drum_key(DR_SNARE, 127); j = (int)dsp_view.dhit[1]; run(40); dsp_rec = 0; for (i = 0, m = 0; i < 12; i++) m += (dsp_drum[0].s[1][i] & 3) == DS_ACCENT; fail(m != 1 || (int)dsp_view.dhit[1] - j != 1, "recorded once, struck once");
        dsp_play = 0; run(900); q = run(50); fail(q > 1e-4, "silent after"); (void)h0;
        {   /* a kit for each drum: setting one leaves the others, and one kit for all is saved as it always was */
            int was[NDRUM], c; uint8_t b = 0;
            for (k = 0; k < NKIT; k++) for (i = 0; i < NDRUM; i++) fail(k < 4 && drum_kit((uint8_t)k, i) != k, "one kit for all");
            for (k = 0; k < 1000; k++) { for (i = 0; i < NDRUM; i++) was[i] = drum_kit(b, i); m = rand() % NDRUM; c = rand() % 4; b = drum_kit_set(b, m, c); for (i = 0; i < NDRUM; i++) if (drum_kit(b, i) != (i == m ? c : was[i])) { fail(1, "a kit for one drum"); break; } }
            for (i = 0; i < NDRUM; i++) b = drum_kit_set(b, i, 3); fail(b != 3, "all the same again");
        }
        for (k = 0; k < 900; k++) {          /* anything, in every engine */
            if (k % 60 == 0) dsp_set(k / 60 % NENG, T[k / 60 % NENG][k % 11].v, 1);
            if (k % 30 == 0) { dsp_play = rand() % 4 != 0; dsp_patn = rand() % NPAT; for (i = 0; i < NLANE; i++) for (j = 0; j < NSTEP; j++) dsp_drum[dsp_patn].s[i][j] = (uint8_t)(rand() % 2 ? rand() : 0); dsp_drum[dsp_patn].len = (uint8_t)(1 + rand() % 64); }
            for (i = 0; i < NDRUM; i++) dsp_kit.kit[i] = (uint8_t)(rand() % NKIT); dsp_kit.pump = (uint8_t)(rand() % 101); dsp_kit.level = 100; for (i = 0; i < NDRUM; i++) for (j = 0; j < DK_NP; j++) dsp_kit.knob[i][j] = (int8_t)(rand() % 201 - 100);
            if (rand() % 3) dsp_drum_key(rand() % NLANE, 1 + rand() % 127); else dsp_bass_key(rand() % 128, 1 + rand() % 127); dsp_bass.hold = (uint8_t)(rand() % 65); dsp_bass.drive = (uint8_t)(rand() % 101); dsp_drum[dsp_patn].note[rand() % NSTEP] = (uint8_t)rand(); dsp_drum[dsp_patn].lock[rand() % NDLOCK] = rand() % 3 ? drum_lock(rand() % NLANE, rand() % DL_NP, rand() % NSTEP, rand()) : (uint32_t)rand() * 2u; dsp_midi(0x90, 30 + rand() % 60, 100); q = run(1 + rand() % 8); if (q > 0.8911) { printf("drums over the ceiling %.3f\n", q); off++; }
        }
        {   /* several hits in a step: all of them where SWING makes it short; none after a mute or an all sound off; and pressure on a key is no drum */
            int c, w;
            for (c = 0; c < 4; c++) {
                dsp_play = 0; dsp_midi(0xB0, 120, 0); run(4); memset(dsp_drum, 0, sizeof dsp_drum); for (i = 0; i < NPAT; i++) dsp_drum[i].len = 16;
                dsp_kit = (drum_set_t){{0}, 0, 75, 0, {{0}}}; dsp_pat[0].steps = 16; dsp_pat[0].rate = 3; dsp_pat[0].swing = 60; dsp_patn = 0; dsp_song.on = 0; dsp_bpm(60);
                dsp_drum[0].s[DR_HAT][1] = DS_HIT | 3 << 2; w = (int)dsp_view.dhit[DR_HAT]; dsp_play = 1;
                for (i = 0; i < 200 && (int)dsp_view.dhit[DR_HAT] == w; i++) run(1);
                if (c == 1) dsp_kit.mute = 1 << DR_HAT;
                if (c == 2) dsp_midi(0xB0, 120, 0);
                if (c == 3) { m = (int)dsp_view.dhit[DR_KICK]; dsp_midi(0xA0, 36, 100); }
                run(40); w = (int)dsp_view.dhit[DR_HAT] - w;
                fail(w != (c == 1 || c == 2 ? 1 : 4), c == 1 ? "a mute stops the step's other hits" : c == 2 ? "all sound off stops them" : "four hits in a short step");
                if (c == 3) fail((int)dsp_view.dhit[DR_KICK] != m, "key pressure is no drum");
            }
            dsp_pat[0].swing = 0;
        }
        dsp_play = 0; dsp_midi(0xB0, 120, 0); run(4); q = run(4); fail(q > 1e-4, "all sound off takes the drums too");
        {   /* a step's locks: its hits alone, all of them, and none by hand; WHEN by the times round and in a fill */
            float was, own; int w, got[4] = {0}; clear(); memset(dsp_drum, 0, sizeof dsp_drum); for (i = 0; i < NPAT; i++) dsp_drum[i].len = 16;
            dsp_kit = (drum_set_t){{0}, 40, 75, 0, {{0}}}; dsp_patn = 0; dsp_pat[0].steps = 16; dsp_pat[0].rate = 3; dsp_song.on = 0; dsp_bpm(120);
            dsp_drum[0].s[DR_PERC][0] = DS_HIT; dsp_drum[0].s[DR_PERC][4] = DS_HIT | 1 << 2; dsp_drum[0].s[DR_PERC][8] = DS_HIT;
            dsp_drum[0].lock[7] = drum_lock(DR_PERC, DK_TUNE, 4, 100); dsp_drum[0].lock[50] = drum_lock(DR_SNARE, DK_TUNE, 0, 50); dsp_play = 1;
            while (sq.k < 0) run(1); run(1); was = dv[DR_PERC].inc; while (sq.k < 4) run(1); run(1); own = dv[DR_PERC].inc; fail(fabs(own / was - 2) > 1e-3, "a step's lock"); run(12); fail(fabs(dv[DR_PERC].inc / was - 2) > 1e-3, "and on its second hit");
            dsp_drum_key(DR_PERC, 100); run(1); fail(fabs(dv[DR_PERC].inc / was - 1) > 1e-3, "not by hand"); while (sq.k < 8) run(1); run(1); fail(fabs(dv[DR_PERC].inc / was - 1) > 1e-3, "nor on the next");
            dsp_play = 0; run(4); dsp_drum_step(DR_PERC, 0, 4, 100); run(1); fail(fabs(dv[DR_PERC].inc / was - 2) > 1e-3, "heard while it is set");
            memset(dsp_drum, 0, sizeof dsp_drum); for (i = 0; i < NPAT; i++) dsp_drum[i].len = 4; dsp_drum[0].s[DR_HAT][1] = DS_HIT; dsp_drum[0].s[DR_SNARE][2] = DS_HIT;
            dsp_drum[0].lock[0] = drum_lock(DR_HAT, DL_WHEN, 1, WH_23); dsp_drum[0].lock[1] = drum_lock(DR_SNARE, DL_WHEN, 2, WH_FILL); dsp_play = 1; run(1); w = (int)dsp_view.dhit[DR_HAT]; j = (int)dsp_view.dhit[DR_SNARE];
            for (i = 0; i < 4; i++) { while (ds.pass == i) { dsp_fill = i == 2; run(1); } got[i] = (int)dsp_view.dhit[DR_HAT] - w; w += got[i]; if (i == 1) fail((int)dsp_view.dhit[DR_SNARE] != j, "FILL waits for one"); }
            fail(got[0] || got[1] != 1 || got[2] || got[3], "WHEN on a drum: 2 OF 3"); fail((int)dsp_view.dhit[DR_SNARE] != j + 1, "and a fill"); dsp_fill = 0; dsp_play = 0; run(4);
        }
        {   /* the bass: a step's own note, PITCH's elsewhere; a key recorded with its note; it lets go when muted and when the pattern stops */
            static const bass_set_t B = BASS_DEFAULTS; double f; clear(); memset(dsp_drum, 0, sizeof dsp_drum); for (i = 0; i < NPAT; i++) dsp_drum[i].len = 16;
            dsp_kit = (drum_set_t){{0}, 40, 75, 0, {{0}}}; dsp_bass = B; dsp_bass.hold = 64; dsp_patn = 0; dsp_pat[0].steps = 16; dsp_pat[0].rate = 3; dsp_song.on = 0; dsp_bpm(120);
            dsp_drum[0].s[DR_BASS][0] = DS_HIT; dsp_drum[0].s[DR_BASS][4] = DS_HIT; dsp_drum[0].note[4] = 43; dsp_play = 1; run(20);
            f = bs.inc * SR; fail(fabs(f - 440 * pow(2, (36 - 69) / 12.0)) > 0.01, "a step without a note is PITCH's"); while (sq.k < 5) run(1); f = bs.inc * SR; fail(fabs(f - 440 * pow(2, (43 - 69) / 12.0)) > 0.01, "a step's own note");
            dsp_rec = 1; dsp_bass_key(50, 100); run(2); dsp_rec = 0; for (i = 0, j = 0; i < 16; i++) j += dsp_drum[0].note[i] == 50 && dsp_drum[0].s[DR_BASS][i] == DS_HIT; fail(j != 1, "a key is recorded with its note");
            run(20); fail(bs.hold < 100, "it holds"); dsp_kit.mute = 1 << DR_BASS; run(30); fail(bs.on, "muted, it lets go"); dsp_kit.mute = 0; dsp_bass_key(0, 100); run(20); fail(!bs.on, "and plays again"); dsp_play = 0; run(30); fail(bs.on, "stopped, it lets go");
            dsp_bass_key(0, 100); run(20); dsp_kit.mute = 1 << DR_BASS; run(30); fail(bs.on, "muted while nothing plays, it lets go"); dsp_kit.mute = 0; run(1);
            dsp_bass_key(127, 100); run(1); fail(bs.inc * SR > 400, "a note out of its range"); dsp_midi(0xB0, 120, 0); run(4);
        }
        /* several in a step: all of them in a swung one too, none after a mute or after all sound off; the synth's as well */
        for (m = 0; m < 4; m++) {
            int drums = m != 1;
            memset(dsp_drum, 0, sizeof dsp_drum); for (i = 0; i < NPAT; i++) dsp_drum[i].len = 16;
            clear(); dsp_kit = (drum_set_t){{0}, 0, 75, 0, {{0}}}; dsp_patn = 0; dsp_pat[0].steps = 16; dsp_pat[0].rate = 3; dsp_pat[0].swing = 60; dsp_bpm(60); dsp_set(1, T[1][0].v, 1); run(6);
            if (drums) for (i = 1; i < 16; i += 2) dsp_drum[0].s[DR_HAT][i] = DS_HIT | 3 << 2;
            else { dsp_pat[0].s[1].n[0] = 60; dsp_pat[0].s[1].len = 2; dsp_pat[0].s[1].play = 10 << 4 | 4; }
            j = (int)dsp_view.dhit[DR_HAT]; dsp_play = 1;
            if (m == 0) { run(16 * 43 + 20); fail((int)dsp_view.dhit[DR_HAT] - j != 32, "a swung step's hits"); }
            else if (m == 1) { int hits = 0, least = 9; for (k = 0; k < 3 * 43; k++) { run(1); if (sq.on && sq.k == 1 && sq.reps < least) { least = sq.reps; hits++; } } fail(hits != 4 || least != 0, "and the synth's"); }
            else { while ((int)dsp_view.dhit[DR_HAT] == j) run(1); if (m == 2) dsp_kit.mute = 4; else dsp_midi(0xB0, 120, 0); run(20); fail((int)dsp_view.dhit[DR_HAT] - j != 1, m == 2 ? "muted within a step" : "all sound off within a step"); }
            dsp_play = 0; dsp_kit.mute = 0; run(8);
        }
        {   /* OPL: a held note follows its sustain */
            float v[MAXP]; double lo, hi; for (i = 0; i < MAXP; i++) v[i] = i < OL_NP ? T[6][0].v[i] : 0;
            v[OL_OP2_DECAY] = 50; v[OL_OP2_SUSTAIN] = 40; dsp_set(6, v, 1); run(4); dsp_midi(0x90, 60, 100); run(100); lo = run(20); fail(lo < 1e-3 || !dsp_view.voices, "OPL holds its note");
            v[OL_OP2_SUSTAIN] = 100; dsp_set(6, v, 0); run(20); hi = run(20); fail(hi < 4 * lo, "OPL's sustain up under a held note");
            v[OL_OP2_SUSTAIN] = 0; dsp_set(6, v, 0); run(60); fail(run(20) > 1e-3 || dsp_view.voices, "and down to nothing"); dsp_midi(0x80, 60, 0); run(4);
        }
        {   /* SLIDE: from the note before to its own, in every engine; a voice of its own in the poly ones, tied where there is one voice */
            int e;
            for (e = 0; e < NENG; e++) {
                float most = 0, last = 9; int starts = 0;
                dsp_play = 0; dsp_midi(0xB0, 120, 0); clear(); dsp_set(e, T[e][0].v, 1); run(6); dsp_bpm(60); dsp_patn = 0; dsp_pat[0].steps = 4; dsp_pat[0].rate = 3;
                dsp_pat[0].s[0].n[0] = 48; dsp_pat[0].s[0].len = 2; dsp_pat[0].s[1].n[0] = 60; dsp_pat[0].s[1].len = 8; dsp_pat[0].s[1].slide = 1;
                dsp_play = 1; run(1); while (sq.k < 1) { run(1); if (sq.k < 1 && sq.t > 0.7f) starts |= !(vm.v[0].held); }
                for (i = 0; i < 60; i++) { for (j = 0, last = 0; j < 8; j++) { last = fmaxf(last, fabsf(vm.sl[j])); } most = fmaxf(most, last); run(1); }
                fail(starts, "the note before a slide lasts until it"); fail(last != 0, "a slide arrives");
                fail(vm.mode == M_POLY || !own_glide() ? most < 8 : most != 0, "a slide starts at the note before");
            }
            dsp_play = 0; run(8);
        }
        {   /* SLIDE: tied at one pitch too, after a step's last hit, and past a step that never plays; a key held under it comes back in tune. RAMP on WOB and ACID */
            float v[MAXP]; int w; double a, b; for (i = 0; i < MAXP; i++) v[i] = i < OL_NP ? T[6][0].v[i] : 0; v[OL_VOICE_MODE] = 1; v[OL_OP2_ATTACK] = 100;       /* (long enough to be seen) */
            for (w = 0; w < 5; w++) {
                int cut = 0; uint32_t ph; dsp_play = 0; dsp_midi(0xB0, 120, 0); clear(); dsp_set(6, v, 1); run(6); dsp_bpm(60); dsp_patn = 0; dsp_pat[0].steps = 4; dsp_pat[0].rate = 3;
                dsp_pat[0].s[0].n[0] = 60; dsp_pat[0].s[0].len = 2; if (w == 1) dsp_pat[0].s[0].play = step_play(10, 0, 2);
                i = w == 2 || w == 4 ? 2 : 1; if (w == 2 || w == 4) { dsp_pat[0].s[1].n[0] = 72; dsp_pat[0].s[1].len = 2; dsp_pat[0].s[1].slide = 1; dsp_pat[0].s[1].play = w == 4 ? step_play(10, WH_FILL, 1) : step_play(0, 0, 1); }
                dsp_pat[0].s[i].n[0] = 60; dsp_pat[0].s[i].len = 4; dsp_pat[0].s[i].slide = 1; if (w == 3) dsp_pat[0].s[i].play = step_play(10, WH_FILL, 1); dsp_fill = 0; dsp_play = 1; run(1);       /* w 3: a fill begun after the note before */
                while (sq.k < i) { run(1); if (sq.t > 0.1f && w == 3) dsp_fill = 1; if (sq.t > (w == 1 ? 0.6f : 0.1f) && !vm.v[0].held) cut = 1; } ph = (uint32_t)lv[0].o[1].st; run(2);
                dsp_fill = 0;
                fail(cut || ph == A_ATT || lv[0].o[1].st == A_ATT, w == 0 ? "a slide at one pitch ties" : w == 1 ? "a slide after several hits ties" : w == 3 ? "a slide in a fill that began a moment ago ties" : w == 4 ? "a slide past a fill's step ties, when none is played" : "a slide past a silent step ties");
            }
            dsp_play = 0; dsp_midi(0xB0, 120, 0); run(6); dsp_midi(0x90, 60, 100); run(4); vm.from = 72; vm_on(84, 0.8f); run(1); vm_off(84); fail(vm.sl[0] != 0, "a held key comes back in tune"); dsp_midi(0x80, 60, 0); run(4);
            dsp_set(ENG_ACID, T[5][0].v, 1); run(6); dsp_midi(0xB0, 120, 0); run(3); vm.soft = 0.6f; vm_on(40, 0.8f); run(3); a = vm.down; vm_on(52, 0.8f); run(3); b = vm.down; vm_off(52); run(3);
            fail(fabs(a - 0.6) > 0.01 || b != 0 || fabs(vm.down - 0.6) > 0.01, "a soft note come back is as soft"); vm_off(40); dsp_midi(0xB0, 120, 0); run(3);
            for (w = 0; w < 2; w++) {
                int e = w ? ENG_ACID : ENG_WOB; dsp_play = 0; dsp_midi(0xB0, 120, 0); clear(); dsp_set(e, T[e][0].v, 1); run(6); dsp_bpm(60); dsp_pat[0].steps = 4; dsp_pat[0].rate = 0; dsp_pat[0].ramp = 1;
                dsp_pat[0].s[0].n[0] = 36; dsp_pat[0].s[0].len = 4; dsp_pat[0].s[0].play = step_play(10, 0, 2); dsp_play = 1; run(3); a = vm.down; while (sq.reps) run(1); run(3); b = vm.down; dsp_play = 0; run(4);
                fail(a < 0.6 || b > 0.05, "RAMP on an engine that doesn't play by velocity");
            }
        }
        {   /* WHEN, by the times round; FILL; RAMP */
            static const char *const HOW = "xxxxxxxx" "x.x.x.x." ".x.x.x.x" "x..x..x." ".x..x..x" "..x..x.." "x...x..." ".x...x.." "..x...x." "...x...x" "x......." ".......x" "x......." ".xxxxxxx" "........" "xxxxxxxx";
            int w, h; dsp_midi(0xB0, 120, 0); dsp_set(0, T[0][0].v, 1); run(6);
            for (h = 1; h <= 8; h++) for (w = 0; w < 16; w++) for (i = 0; i <= 10; i++) { int q = step_play(i, w, h); fail(step_hits(q) != h || step_when(q) != w || step_chance(q) != (w ? 10 : i), "a step's CHANCE, WHEN and HITS"); }
            for (w = 0; w < 16; w++) {
                char got[9] = ""; clear(); dsp_bpm(240); dsp_patn = 0; dsp_pat[0].steps = 4; dsp_pat[0].rate = 3; dsp_pat[0].s[1].n[0] = 60; dsp_pat[0].s[1].len = 1; dsp_pat[0].s[1].play = step_play(10, w, 1);
                dsp_play = 1; run(1);
                for (i = 0; i < 8; i++) { int on = 0; while (sq.k != 1) run(1); on = sq.sn > 0; got[i] = on ? 'x' : '.'; while (sq.k == 1) run(1); }
                dsp_play = 0; run(4); if (strncmp(got, HOW + 8 * w, 8)) { printf("WHEN %d: %s\n", w, got); fail(1, "WHEN"); }
            }
            dsp_fill = 1; clear(); dsp_pat[0].steps = 4; dsp_pat[0].s[1].n[0] = 60; dsp_pat[0].s[1].len = 1; dsp_pat[0].s[1].play = step_play(10, WH_FILL, 1); dsp_play = 1; run(1); while (sq.k != 1) run(1); fail(sq.sn != 1, "a fill"); dsp_fill = 0; dsp_play = 0; run(4);
            for (w = 1; w < 3; w++) { float v[4]; int n = 0; clear(); dsp_bpm(60); dsp_pat[0].ramp = (uint8_t)w; dsp_pat[0].s[0].n[0] = 60; dsp_pat[0].s[0].len = 4; dsp_pat[0].s[0].play = step_play(10, 0, 4); dsp_play = 1;
                for (i = 0; i < 40 && n < 4; i++) { uint32_t was = vm.count; run(1); if (vm.count != was) v[n++] = ov[newest].vel; } dsp_play = 0; run(4);
                fail(n != 4 || (w == 1 ? v[0] > 0.4f || v[3] < 0.7f || v[1] <= v[0] || v[2] <= v[1] : v[0] < 0.7f || v[3] > 0.4f), "RAMP"); }
        }
        /* channel 10 plays them, aftertouch doesn't */
        j = (int)dsp_view.dhit[0]; dsp_midi(0xA0, 36, 100); run(2); fail((int)dsp_view.dhit[0] != j, "aftertouch is no drum"); dsp_midi(0xF1, 36, 100); run(2); fail((int)dsp_view.dhit[0] != j + 1, "channel 10's kick");
        /* ACID: MODEL turned to ACID after the key is up doesn't strike it again; the flanger keeps nothing once off */
        dsp_midi(0xB0, 120, 0); run(4);
        { float v[MAXP]; for (i = 0; i < MAXP; i++) v[i] = i < AC_NP ? T[5][0].v[i] : 0; v[AC_MODEL] = 1; v[AC_SUSTAIN] = 100; v[AC_RELEASE] = 800; dsp_set(5, v, 1); run(4); dsp_midi(0x90, 40, 100); run(40); dsp_midi(0x80, 40, 0); run(6); v[AC_MODEL] = 0; dsp_set(5, v, 0); run(40); fail(ac.vst != 0, "ACID rings on after MODEL"); q = run(20); fail(q > 1e-3, "or sounds again"); }
        dsp_fx[FX_FLANGE] = 100; dsp_midi(0x90, 40, 100); run(60); dsp_fx[FX_FLANGE] = 0; run(60); for (i = 0, m = 0; i < FXF; i++) m += fxf[0][i] != 0 || fxf[1][i] != 0; fail(m || fx.ffb[0] != 0.0f, "the flanger emptied"); dsp_midi(0x80, 40, 0); run(100);
    }
    printf("not finite: %d; failures: %d\n", bad, off);
    return bad || off;
}
