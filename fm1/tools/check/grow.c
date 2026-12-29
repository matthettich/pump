/* GROW (grow.h): a pattern changes a note or two each time round and keeps it, the pattern's own bytes untouched; WAY NOTES
 * keeps to its notes; HOME pulls it all back; KEEP writes it into the pattern; a SHIFT or a DICE forgets it; a panic doesn't.
 * The second track (r72): its own settings, rounds of its own length, KEEP into dsp_pat2, and neither track touches the other's.
 * gcc -O1 -g -fsanitize=address,undefined -DPLAT_HOST -I$FM1_BASE/include grow.c ../../app/zip_frames.c -lm */
#include "../../app/dsp.c"
#include "cores.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
static float L[256], R[256];
static int bad, off;
static uint32_t heard[4], heard2[4];     /* the pitches the sequencer has played, and the second track */
static void run(int n)
{
    int i;
    while (n--) {
        dsp_render(L, R, 256);
        for (i = 0; i < 256; i++) if (!isfinite(L[i]) || !isfinite(R[i])) bad++;
        for (i = 0; i < sq.sn; i++) heard[sq.s[i].note >> 5 & 3] |= 1u << (sq.s[i].note & 31);
        for (i = 0; i < tw.sn; i++) heard2[tw.s[i].note >> 5 & 3] |= 1u << (tw.s[i].note & 31);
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


    /* the second track: its own GROW, round its own length, KEEP into its pattern; neither touches the other's */
    {
        int p2 = 2, most2 = 0, other;
        pat_t b1, b2;
        for (k = 0; k < NPAT; k++) { dsp_grow[k][0] = 0; dsp_grow_do[k] = GD_HOME; } run(2);
        memset(&dsp_pat[p2], 0, sizeof dsp_pat[p2]); dsp_pat[p2].steps = 16; dsp_pat[p2].rate = 3;
        for (i = 0; i < 16; i++) { dsp_pat[p2].s[i].vel = 100; dsp_pat[p2].s[i].play = 10 << 4 | 1; dsp_pat[p2].s[i].n[0] = NOTES[i & 3]; dsp_pat[p2].s[i].len = 2; }
        dsp_pat2[p2] = dsp_pat[p2]; dsp_pat2[p2].steps = 7;
        for (i = 0; i < 7; i++) { dsp_pat2[p2].s[i].n[0] = (uint8_t)(NOTES[i & 3] - 12); dsp_pat2[p2].s[i].n[1] = i == 3 ? 50 : 0; }
        dsp_two(ENG_OPL, OL_PRESET[0].v, 1); dsp_patn = p2; run(8);
        b1 = dsp_pat[p2]; b2 = dsp_pat2[p2];
        dsp_grow2[p2][0] = 100; dsp_grow2[p2][1] = 0; dsp_grow2[p2][2] = GW_NOTES; memset(heard2, 0, sizeof heard2);
        { int was, n0; rounds(1); was = tw.pass; n0 = dsp_grown_on_n(1, p2); for (k = 0; k < 3; k++) { rounds(1); is(dsp_grown_on_n(1, p2) - n0 <= 2 * (tw.pass - was), "at most two a round of its own"); } }      /* (after the first: the pattern is chosen at the end of a round) */
        for (k = 0; k < 30; k++) { rounds(1); if (dsp_grown_on_n(1, p2) > most2) most2 = dsp_grown_on_n(1, p2); }
        printf("second track GROW 100 HOME 0 NOTES: %d at most, %d now\n", most2, dsp_grown_on_n(1, p2));
        is(most2 >= 6, "the second track grows (its rounds: 7 steps, more than two a synth's round)");
        is(dsp_grown_on_n(0, p2) == 0, "the second track's GROW leaves the synth's alone");
        is(!memcmp(&b1, &dsp_pat[p2], sizeof b1) && !memcmp(&b2, &dsp_pat2[p2], sizeof b2), "neither pattern's own bytes change");
        for (fine = 1, i = 0; i < dsp_grown_on_n(1, p2); i++) { int st, w, by; dsp_grown_on(1, p2, i, &st, &w, &by); if (st >= 7 || !dsp_pat2[p2].s[st].n[w] || by < -24 || by > 24 || !by) fine = 0; }
        is(fine, "each of its changes is one of its notes, in its own length");
        for (fine = 1, n = 0, i = 0; i < 128; i++) if (heard2[i >> 5] >> (i & 31) & 1u) { int pc = i % 12; if (pc != 0 && pc != 3 && pc != 7 && pc != 10 && pc != 2) fine = 0; }
        is(fine, "WAY NOTES on the second track plays only its own notes");
        dsp_grow2[p2][2] = GW_OCTAVES; memset(heard2, 0, sizeof heard2);
        for (k = 0; k < 10; k++) rounds(1);
        for (fine = 0, i = 0; i < 128; i++) if (heard2[i >> 5] >> (i & 31) & 1u && i != 36 && i != 39 && i != 43 && i != 46 && i != 50) fine = 1;
        is(fine, "and they are heard where they have grown to (OCTAVES)");
        dsp_grow2[p2][0] = 0; dsp_grow[p2][0] = 100; dsp_grow[p2][1] = 0; other = dsp_grown_on_n(1, p2);
        for (k = 0; k < 10; k++) rounds(1);
        is(dsp_grown_on_n(0, p2) > 0 && dsp_grown_on_n(1, p2) == other, "the synth's GROW leaves the second track's alone");
        dsp_grow[p2][0] = 0;
        {   /* KEEP: into dsp_pat2, the synth's pattern and offsets as they were */
            pat_t want = dsp_pat2[p2]; uint32_t kept = dsp_grow_kept; int n1 = dsp_grown_on_n(0, p2);
            for (i = 0; i < dsp_grown_on_n(1, p2); i++) { int st, w, by; dsp_grown_on(1, p2, i, &st, &w, &by); want.s[st].n[w] = (uint8_t)(want.s[st].n[w] + by); }
            dsp_grow2_do[p2] = GD_KEEP; run(2);
            is(dsp_grow2_do[p2] == 0 && dsp_grow_kept == kept + 1 && dsp_grown_on_n(1, p2) == 0, "the second track's KEEP is done");
            is(!memcmp(&want, &dsp_pat2[p2], sizeof want), "it writes where the second track had grown to");
            is(!memcmp(&b1, &dsp_pat[p2], sizeof b1) && dsp_grown_on_n(0, p2) == n1, "and leaves the synth's");
        }
        dsp_grow2[p2][0] = 100; for (k = 0; k < 40 && dsp_grown_on_n(1, p2) < 2; k++) rounds(1);
        dsp_two_moves[p2]++; dsp_grow2[p2][0] = 0; rounds(1);
        is(dsp_grown_on_n(1, p2) == 0 && dsp_grown_on_n(0, p2) > 0, "its steps moved: its offsets go, the synth's stay");
        dsp_grow2[p2][0] = 100; for (k = 0; k < 40 && dsp_grown_on_n(1, p2) < 2; k++) rounds(1);
        dsp_grow2[p2][0] = 0; dsp_grow2_do[p2] = GD_HOME; dsp_grow_do[p2] = GD_HOME; run(2);
        is(!dsp_grown_on_n(0, p2) && !dsp_grown_on_n(1, p2), "BACK HOME, both");
        /* a pattern each round (a song of two): its round ends with the synth's, and still counts */
        {
            int p3 = 3;
            dsp_pat[p3] = dsp_pat[p2]; dsp_pat2[p3] = dsp_pat2[p2]; dsp_pat2[p2].steps = dsp_pat2[p3].steps = 16;
            for (i = 7; i < 16; i++) { dsp_pat2[p2].s[i] = dsp_pat2[p2].s[i - 7]; dsp_pat2[p3].s[i] = dsp_pat2[p3].s[i - 7]; }
            dsp_grow2[p2][0] = dsp_grow2[p3][0] = 100; dsp_grow2[p2][1] = dsp_grow2[p3][1] = 0; dsp_grow2[p3][2] = GW_OCTAVES;
            dsp_seq_moves[p2]++; dsp_two_moves[p2]++; dsp_two_moves[p3]++;
            for (k = 0; k < 8; k++) { int cur = sq.pat, g = 0; dsp_patn = cur == p2 ? p3 : p2; while (sq.pat == cur && g++ < 2000) run(1); }      /* (the next chosen as each begins: every round another) */
            is(dsp_grown_on_n(1, p2) > 0 && dsp_grown_on_n(1, p3) > 0, "patterns taking turns: the second track's rounds still grow");
            dsp_grow2[p2][0] = dsp_grow2[p3][0] = 0; dsp_grow2_do[p2] = dsp_grow2_do[p3] = GD_HOME; run(2);
        }
        dsp_two(-1, 0, 1); run(4); dsp_patn = 0;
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
