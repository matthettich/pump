/* GROW (grow.h): a pattern changes a note or two each time round and keeps it, the pattern's own bytes untouched; WAY NOTES
 * keeps to its notes; HOME pulls it all back; KEEP writes it into the pattern; a SHIFT or a DICE forgets it; a panic doesn't.
 * gcc -O1 -g -fsanitize=address,undefined -DPLAT_HOST -I$FM1_BASE/include grow.c ../../app/zip_frames.c -lm */
#include "../../app/dsp.c"
#include "cores.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
static float L[256], R[256];
static int bad, off;
static uint32_t heard[4];                /* the pitches the sequencer has played */
static void run(int n)
{
    int i;
    while (n--) {
        dsp_render(L, R, 256);
        for (i = 0; i < 256; i++) if (!isfinite(L[i]) || !isfinite(R[i])) bad++;
        for (i = 0; i < sq.sn; i++) heard[sq.s[i].note >> 5 & 3] |= 1u << (sq.s[i].note & 31);
    }
}
static void is(int ok, const char *what) { if (!ok) { printf("FAIL: %s\n", what); off++; } }
static const uint8_t NOTES[4] = {48, 51, 55, 58};
static int rounds(int n) { int was = sq.pass, k = 0; while (sq.pass < was + n && k++ < n * 400) run(1); return sq.pass - was; }
int main(void)
{
    int i, k, n, most = 0, fine;
    pat_t before;
    dsp_init();
    memset(dsp_pat, 0, sizeof dsp_pat);
    for (k = 0; k < NPAT; k++) { dsp_pat[k].steps = 16; dsp_pat[k].rate = 3; for (i = 0; i < NSTEP; i++) { dsp_pat[k].s[i].vel = 100; dsp_pat[k].s[i].play = 10 << 4 | 1; } }
    for (i = 0; i < 16; i++) { dsp_pat[0].s[i].n[0] = NOTES[i & 3]; dsp_pat[0].s[i].len = 2; }
    dsp_pat[0].s[5].n[1] = 62;           /* a chord's second note may move too */
    before = dsp_pat[0];
    bpm = 240.0f; dsp_patn = 0; dsp_play = 1; run(4);

    /* GROW off: nothing moves, however long it plays */
    dsp_grow[0][0] = 0; dsp_grow[0][1] = 0; dsp_grow[0][2] = GW_NOTES;
    rounds(10); is(dsp_grown_n(0) == 0, "GROW at 0 moves nothing");

    /* GROW at most, HOME at none: it moves and keeps moving, within the pattern's own notes, the pattern untouched */
    dsp_grow[0][0] = 100; memset(heard, 0, sizeof heard);
    for (k = 0; k < 40; k++) { rounds(1); n = dsp_grown_n(0); if (n > most) most = n; is(n <= NGROW, "no more than NGROW changes"); }
    printf("GROW 100 HOME 0 NOTES: %d changes at most, %d now\n", most, dsp_grown_n(0));
    is(most >= 6, "it grows");
    is(!memcmp(&before, &dsp_pat[0], sizeof before), "the pattern's own bytes stay as they were");
    for (fine = 1, i = 0; i < 128; i++) if (heard[i >> 5] >> (i & 31) & 1u) { int pc = i % 12; if (pc != 0 && pc != 3 && pc != 7 && pc != 10 && pc != 2) fine = 0; }
    is(fine, "WAY NOTES plays only the pattern's own notes, in any octave");
    for (fine = 1, i = 0; i < dsp_grown_n(0); i++) { int st, w, by; dsp_grown(0, i, &st, &w, &by); if (by < -24 || by > 24 || by == 0 || st >= 16 || !dsp_pat[0].s[st].n[w]) fine = 0; }
    is(fine, "each change is a note that is there, moved no more than two octaves");

    /* a panic leaves it as it is */
    n = dsp_grown_n(0); dsp_panic(); run(2); is(dsp_grown_n(0) == n, "a panic leaves what has grown");

    /* HOME at most and GROW off: back where it was, a little at a time */
    dsp_grow[0][0] = 0; dsp_grow[0][1] = 100; n = dsp_grown_n(0);
    rounds(1); is(dsp_grown_n(0) < n || n == 0, "HOME pulls some back each round");
    rounds(30); is(dsp_grown_n(0) == 0, "and in the end all of it");

    /* GROW and HOME both: it wanders, but stays near */
    dsp_grow[0][0] = 100; dsp_grow[0][1] = 60; dsp_grow[0][2] = GW_BOTH; most = 0;
    for (k = 0; k < 60; k++) { rounds(1); if (dsp_grown_n(0) > most) most = dsp_grown_n(0); }
    printf("GROW 100 HOME 60 BOTH: %d at most\n", most); is(most < NGROW, "HOME keeps it near home");

    /* KEEP: what has grown becomes the pattern, and growing begins from there */
    dsp_grow[0][0] = 100; dsp_grow[0][1] = 0;
    while (dsp_grown_n(0) < 3) rounds(1);
    {
        pat_t want = dsp_pat[0]; uint32_t kept = dsp_grow_kept;
        dsp_grow[0][0] = 0;              /* (so that nothing grows between the look and KEEP) */
        for (i = 0; i < dsp_grown_n(0); i++) { int st, w, by; dsp_grown(0, i, &st, &w, &by); want.s[st].n[w] = (uint8_t)(want.s[st].n[w] + by); }
        dsp_grow_do[0] = GD_KEEP; run(2);
        is(dsp_grow_do[0] == 0 && dsp_grow_kept == kept + 1, "KEEP is done, and says so");
        is(dsp_grown_n(0) == 0, "after KEEP nothing is left over");
        is(!memcmp(&want, &dsp_pat[0], sizeof want), "KEEP writes where it had grown to");
    }

    /* HOME at once, and a SHIFT forgets it */
    dsp_grow[0][0] = 100; while (dsp_grown_n(0) < 2) rounds(1);
    dsp_grow[0][0] = 0; before = dsp_pat[0]; dsp_grow_do[0] = GD_HOME; run(2);
    is(dsp_grown_n(0) == 0 && !memcmp(&before, &dsp_pat[0], sizeof before), "BACK HOME: all of it, the pattern as it is");
    dsp_grow[0][0] = 100; while (dsp_grown_n(0) < 2) rounds(1);
    dsp_seq_moves[0]++; run(1); dsp_grow[0][0] = 0; run(1);
    is(dsp_grown_n(0) == 0, "steps moved (SHIFT, DICE): what grew is gone");

    /* a note entered by hand into a step that has grown: its offsets go, the others' stay */
    dsp_grow[0][0] = 100; dsp_grow[0][1] = 0; while (dsp_grown_n(0) < 4) rounds(1);
    dsp_grow[0][0] = 0; dsp_play = 0; run(4);
    {
        int st, w, by, at, other = 0;
        dsp_grown(0, 0, &at, &w, &by);
        for (i = 0; i < dsp_grown_n(0); i++) { dsp_grown(0, i, &st, &w, &by); other += st != at; }
        dsp_rec = 1; dsp_cur = at; dsp_midi(0x90, 70, 100); run(2); dsp_midi(0x80, 70, 0); run(2); dsp_rec = 0;
        for (fine = 1, n = 0, i = 0; i < dsp_grown_n(0); i++) { dsp_grown(0, i, &st, &w, &by); if (st == at) fine = 0; n++; }
        is(fine && n == other, "a note recorded into a grown step plays as recorded; the other steps keep theirs");
    }
    dsp_patn = 0; dsp_play = 1; run(4);
    /* held at the top, not left out: 100 + 24 + 12 plays 127 */
    {
        int top = 0;
        dsp_grow_do[0] = GD_HOME; run(2);
        before = dsp_pat[0];
        for (i = 0; i < 16; i++) { dsp_pat[0].s[i].n[0] = 100; dsp_pat[0].s[i].n[1] = 0; }
        dsp_pat[0].transpose = 24; dsp_grow[0][0] = 100; dsp_grow[0][2] = GW_OCTAVES; memset(heard, 0, sizeof heard);
        while (dsp_grown_n(0) < 1) rounds(1);
        for (k = 0; k < 4; k++) { int has = 0; for (i = 0; i < dsp_grown_n(0); i++) { int st, w, by; dsp_grown(0, i, &st, &w, &by); has |= by > 0; } if (has) break; rounds(1); }
        rounds(2); top = heard[3] >> 31 & 1u;
        is(top, "a note grown past the top is held at 127, not left out");
        dsp_grow[0][0] = 0; dsp_grow_do[0] = GD_HOME; dsp_pat[0] = before; dsp_pat[0].transpose = 0; dsp_grow[0][2] = GW_NOTES; run(2);
    }

    /* the others: a pattern grows only its own; an empty one grows nothing */
    is(dsp_grown_n(1) == 0, "another pattern is left alone");
    dsp_grow[1][0] = 100; dsp_patn = 1; rounds(10); is(dsp_grown_n(1) == 0, "an empty pattern grows nothing");

    /* wild: every setting, chords, short patterns, changing as they play (a note pushed past the ends is held at them, seq_hit) */
    for (k = 0; k < 200; k++) {
        int p = k % 3;
        dsp_pat[p].steps = (uint8_t)(1 + (k * 7) % 64);
        for (i = 0; i < NSTEP; i++) { int j; for (j = 0; j < 4; j++) dsp_pat[p].s[i].n[j] = (i * 13 + j * 5 + k) % 5 && (!j || dsp_pat[p].s[i].n[j - 1]) ? (uint8_t)(1 + (i * 37 + j * 11 + k * 3) % 127) : 0; dsp_pat[p].s[i].len = (uint8_t)(1 + i % 7); }
        dsp_grow[p][0] = (uint8_t)((k * 17) % 101); dsp_grow[p][1] = (uint8_t)((k * 29) % 101); dsp_grow[p][2] = (uint8_t)(k % 3);
        dsp_patn = p; rounds(1);
        for (n = 0; n < NPAT; n++) is(dsp_grown_n(n) <= NGROW, "no more than NGROW changes");
    }
    printf("not finite: %d; failures: %d\n", bad, off);
    return bad || off;
}
