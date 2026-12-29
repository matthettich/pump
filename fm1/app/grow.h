/* pump on the FM-1: GROW. Each time round, a pattern changes a note or two and keeps the change; HOME pulls the changes back
 * to the pattern as it was written. The pattern itself is not touched: what has grown is a short list of offsets from its
 * notes, a pattern's own, until KEEP writes them into it. Copyright (c) 2026 wake. Part of dsp.c, included before seq.h.
 * Memory: NGROW changes of two bytes for each pattern, and its GROW, HOME and WAY (saved by the main loop, OBJ_GROW). */
#pragma once

#define NGROW 12
uint8_t dsp_grow[NPAT][3];               /* GROW 0..100, HOME 0..100, WAY (GW_): written by the main loop */
volatile uint8_t dsp_grow_do[NPAT];      /* the main loop asks: GD_KEEP, GD_HOME; the render does it and sets it back to 0 */
volatile uint32_t dsp_grow_kept;         /* goes up when KEEP has written a pattern */
static struct { uint8_t n, at[NGROW]; int8_t by[NGROW]; uint32_t mv; } gr[NPAT];      /* at: step << 2 | which of its notes; by: semitones */
static rng_t gr_rng = {0x6A0Bu};

int dsp_grown(int pat, int i, int *step, int *which, int *by)          /* the main loop, for the screen: the i-th change, 0 none */
{
    int a;
    if (pat < 0 || pat >= NPAT || i < 0 || i >= gr[pat].n || i >= NGROW || gr[pat].mv != dsp_seq_moves[pat]) return 0;      /* (moved: gone at the next note) */
    a = gr[pat].at[i]; *step = a >> 2; *which = a & 3; *by = gr[pat].by[i];
    return 1;
}
int dsp_grown_n(int pat) { return pat >= 0 && pat < NPAT && gr[pat].mv == dsp_seq_moves[pat] ? gr[pat].n : 0; }
static void grow_fresh(int pat)          /* steps moved or replaced (SHIFT, DICE, emptied): what grew no longer belongs there */
{
    if (gr[pat].mv != dsp_seq_moves[pat]) { gr[pat].mv = dsp_seq_moves[pat]; gr[pat].n = 0; }
}
static int grow_by(int pat, int step, int which)       /* how far that note has moved */
{
    int i, a = step << 2 | which;
    for (i = 0; i < gr[pat].n; i++) if (gr[pat].at[i] == a) return gr[pat].by[i];
    return 0;
}
static void grow_set(int pat, int step, int which, int by)
{
    int i, a = step << 2 | which;
    for (i = 0; i < gr[pat].n && gr[pat].at[i] != a; i++) { }
    if (!by) { if (i < gr[pat].n) { gr[pat].n--; gr[pat].at[i] = gr[pat].at[gr[pat].n]; gr[pat].by[i] = gr[pat].by[gr[pat].n]; } return; }
    if (i == gr[pat].n) {
        if (i == NGROW) i = (int)(rng_uni(&gr_rng) * (float)NGROW) % NGROW;      /* (full: one of the changes makes way, back where it was) */
        else gr[pat].n++;
    }
    gr[pat].at[i] = (uint8_t)a; gr[pat].by[i] = (int8_t)by;
}
static void grow_drop(int pat, int step)        /* a note recorded into the step: what had grown there is gone, the others stay */
{
    int i;
    for (i = gr[pat].n - 1; i >= 0; i--) if (gr[pat].at[i] >> 2 == step) grow_set(pat, step, gr[pat].at[i] & 3, 0);
}
static void grow_one(int pat)            /* a note somewhere becomes another of the pattern's, or goes up or down an octave */
{
    const pat_t *p = &dsp_pat[pat];
    int i, k = -1, w, n, at, by, to, way = dsp_grow[pat][2];
    for (i = 0; i < 8 && k < 0; i++) { int j = (int)(rng_uni(&gr_rng) * (float)p->steps); if (j < p->steps && p->s[j].n[0] && p->s[j].len) k = j; }
    if (k < 0) return;
    for (n = 0; n < 4 && p->s[k].n[n]; n++) { }
    w = (int)(rng_uni(&gr_rng) * (float)n) % n;
    at = p->s[k].n[w]; by = grow_by(pat, k, w);
    if (way == GW_OCTAVES || (way == GW_BOTH && rng_uni(&gr_rng) < 0.3f)) to = by >= 12 ? at + by - 12 : by <= -12 ? at + by + 12 : at + by + (rng_bi(&gr_rng) > 0.0f ? 12 : -12);
    else {                               /* another of its notes, the nearest way there */
        int j, m = -1;
        for (i = 0; i < 8 && m < 0; i++) { j = (int)(rng_uni(&gr_rng) * (float)p->steps); if (j < p->steps && p->s[j].n[0] && p->s[j].n[0] != at + by) m = p->s[j].n[0] + grow_by(pat, j, 0); }
        if (m < 0) return;
        to = m;
        while (to - (at + by) > 7) to -= 12;
        while ((at + by) - to > 7) to += 12;
    }
    by = clampi(to - at, -24, 24);
    if (at + by < 1 || at + by > 127) return;
    grow_set(pat, k, w, by);
}
static void grow_round(int pat)          /* the render: pattern pat has gone round once */
{
    int i, g, h;
    if (pat < 0 || pat >= NPAT) return;
    grow_fresh(pat);
    g = clampi(dsp_grow[pat][0], 0, 100); h = clampi(dsp_grow[pat][1], 0, 100);
    for (i = gr[pat].n - 1; i >= 0; i--)             /* HOME: each change may go back, the more likely the higher it is */
        if (rng_uni(&gr_rng) * 133.0f < (float)h) grow_set(pat, gr[pat].at[i] >> 2, gr[pat].at[i] & 3, 0);
    if (rng_uni(&gr_rng) * 100.0f < (float)g) grow_one(pat);                    /* a note, */
    if (g > 50 && rng_uni(&gr_rng) * 50.0f < (float)(g - 50)) grow_one(pat);     /* and above half way sometimes two */
}
static void grow_asked(void)             /* the render, every chunk: what the main loop has asked for */
{
    int i, k;
    for (i = 0; i < NPAT; i++) if (dsp_grow_do[i]) {
        grow_fresh(i);
        if (dsp_grow_do[i] == GD_KEEP && gr[i].n) {  /* where it has grown to becomes the pattern */
            pat_t *p = &dsp_pat[i];
            for (k = 0; k < gr[i].n; k++) {
                step_t *s = &p->s[gr[i].at[k] >> 2];
                int w = gr[i].at[k] & 3;
                if (s->n[w]) s->n[w] = (uint8_t)clampi(s->n[w] + gr[i].by[k], 1, 127);
            }
            dsp_grow_kept++;
        }
        gr[i].n = 0;
        dsp_grow_do[i] = 0;
    }
}
