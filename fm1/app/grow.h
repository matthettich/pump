/* pump on the FM-1: GROW. Each time round, a pattern changes a note or two and keeps the change; HOME pulls the changes back
 * to the pattern as it was written. The pattern itself is not touched: what has grown is a short list of offsets from its
 * notes, a pattern's own, until KEEP writes them into it. Copyright (c) 2026 wake. Part of dsp.c, included before seq.h.
 * Memory: NGROW changes of two bytes for each pattern of each track, and its GROW, HOME and WAY (saved by the main loop, OBJ_GROW).
 * t is the track: 0 the synth's (dsp_pat), 1 the second (dsp_pat2, two.h). */
#pragma once

#define NGROW 12
uint8_t dsp_grow[NPAT][3], dsp_grow2[NPAT][3];          /* GROW 0..100, HOME 0..100, WAY (GW_): written by the main loop; 2: the second track's */
volatile uint8_t dsp_grow_do[NPAT], dsp_grow2_do[NPAT];  /* the main loop asks: GD_KEEP, GD_HOME; the render does it and sets it back to 0 */
volatile uint32_t dsp_grow_kept;         /* goes up when KEEP has written a pattern, either track's */
typedef struct { uint8_t n, at[NGROW]; int8_t by[NGROW]; uint32_t mv; } grown_t;      /* at: step << 2 | which of its notes; by: semitones */
static grown_t gr[2][NPAT];
static rng_t gr_rng[2] = {{0x6A0Bu}, {0x2C6Du}};       /* (a track's own: the other's rounds don't change its choices) */
#define GR (gr[t][pat])
static const pat_t *grow_pat(int t, int pat) { return t ? &dsp_pat2[pat] : &dsp_pat[pat]; }
static uint32_t grow_mv(int t, int pat) { return t ? dsp_two_moves[pat] : dsp_seq_moves[pat]; }
static const uint8_t *grow_set_of(int t, int pat) { return t ? dsp_grow2[pat] : dsp_grow[pat]; }

int dsp_grown_on(int t, int pat, int i, int *step, int *which, int *by)          /* the main loop, for the screen: the i-th change, 0 none */
{
    int a;
    if (t < 0 || t > 1 || pat < 0 || pat >= NPAT || i < 0 || i >= GR.n || i >= NGROW || GR.mv != grow_mv(t, pat)) return 0;      /* (moved: gone at the next note) */
    a = GR.at[i]; *step = a >> 2; *which = a & 3; *by = GR.by[i];
    return 1;
}
int dsp_grown_on_n(int t, int pat) { return t >= 0 && t <= 1 && pat >= 0 && pat < NPAT && GR.mv == grow_mv(t, pat) ? GR.n : 0; }
int dsp_grown(int pat, int i, int *step, int *which, int *by) { return dsp_grown_on(0, pat, i, step, which, by); }
int dsp_grown_n(int pat) { return dsp_grown_on_n(0, pat); }
static void grow_fresh(int t, int pat)   /* steps moved or replaced (SHIFT, DICE, emptied): what grew no longer belongs there */
{
    uint32_t m = grow_mv(t, pat);
    if (GR.mv != m) { GR.mv = m; GR.n = 0; }
}
static int grow_by(int t, int pat, int step, int which)       /* how far that note has moved */
{
    int i, a = step << 2 | which;
    for (i = 0; i < GR.n; i++) if (GR.at[i] == a) return GR.by[i];
    return 0;
}
static void grow_set(int t, int pat, int step, int which, int by)
{
    int i, a = step << 2 | which;
    for (i = 0; i < GR.n && GR.at[i] != a; i++) { }
    if (!by) { if (i < GR.n) { GR.n--; GR.at[i] = GR.at[GR.n]; GR.by[i] = GR.by[GR.n]; } return; }
    if (i == GR.n) {
        if (i == NGROW) i = (int)(rng_uni(&gr_rng[t]) * (float)NGROW) % NGROW;      /* (full: one of the changes makes way, back where it was) */
        else GR.n++;
    }
    GR.at[i] = (uint8_t)a; GR.by[i] = (int8_t)by;
}
static void grow_drop(int t, int pat, int step)        /* a note recorded into the step: what had grown there is gone, the others stay */
{
    int i;
    for (i = GR.n - 1; i >= 0; i--) if (GR.at[i] >> 2 == step) grow_set(t, pat, step, GR.at[i] & 3, 0);
}
static void grow_one(int t, int pat)            /* a note somewhere becomes another of the pattern's, or goes up or down an octave */
{
    const pat_t *p = grow_pat(t, pat);
    int i, k = -1, w, n, at, by, to, way = grow_set_of(t, pat)[2];
    for (i = 0; i < 8 && k < 0; i++) { int j = (int)(rng_uni(&gr_rng[t]) * (float)p->steps); if (j < p->steps && p->s[j].n[0] && p->s[j].len) k = j; }
    if (k < 0) return;
    for (n = 0; n < 4 && p->s[k].n[n]; n++) { }
    w = (int)(rng_uni(&gr_rng[t]) * (float)n) % n;
    at = p->s[k].n[w]; by = grow_by(t, pat, k, w);
    if (way == GW_OCTAVES || (way == GW_BOTH && rng_uni(&gr_rng[t]) < 0.3f)) to = by >= 12 ? at + by - 12 : by <= -12 ? at + by + 12 : at + by + (rng_bi(&gr_rng[t]) > 0.0f ? 12 : -12);
    else {                               /* another of its notes, the nearest way there */
        int j, m = -1;
        for (i = 0; i < 8 && m < 0; i++) { j = (int)(rng_uni(&gr_rng[t]) * (float)p->steps); if (j < p->steps && p->s[j].n[0] && p->s[j].n[0] != at + by) m = p->s[j].n[0] + grow_by(t, pat, j, 0); }
        if (m < 0) return;
        to = m;
        while (to - (at + by) > 7) to -= 12;
        while ((at + by) - to > 7) to += 12;
    }
    by = clampi(to - at, -24, 24);
    if (at + by < 1 || at + by > 127) return;
    grow_set(t, pat, k, w, by);
}
static void grow_round(int t, int pat)   /* the render: track t's pattern pat has gone round once */
{
    int i, g, h;
    if (pat < 0 || pat >= NPAT) return;
    grow_fresh(t, pat);
    g = clampi(grow_set_of(t, pat)[0], 0, 100); h = clampi(grow_set_of(t, pat)[1], 0, 100);
    for (i = GR.n - 1; i >= 0; i--)             /* HOME: each change may go back, the more likely the higher it is */
        if (rng_uni(&gr_rng[t]) * 133.0f < (float)h) grow_set(t, pat, GR.at[i] >> 2, GR.at[i] & 3, 0);
    if (rng_uni(&gr_rng[t]) * 100.0f < (float)g) grow_one(t, pat);                    /* a note, */
    if (g > 50 && rng_uni(&gr_rng[t]) * 50.0f < (float)(g - 50)) grow_one(t, pat);     /* and above half way sometimes two */
}
static void grow_asked(void)             /* the render, once a block: what the main loop has asked for */
{
    int t, pat, k;
    for (t = 0; t < 2; t++) for (pat = 0; pat < NPAT; pat++) {
        volatile uint8_t *d = t ? &dsp_grow2_do[pat] : &dsp_grow_do[pat];
        if (!*d) continue;
        grow_fresh(t, pat);
        if (*d == GD_KEEP && GR.n) {     /* where it has grown to becomes the pattern */
            pat_t *p = t ? &dsp_pat2[pat] : &dsp_pat[pat];
            for (k = 0; k < GR.n; k++) {
                step_t *s = &p->s[GR.at[k] >> 2];
                int w = GR.at[k] & 3;
                if (s->n[w]) s->n[w] = (uint8_t)clampi(s->n[w] + GR.by[k], 1, 127);
            }
            dsp_grow_kept++;
        }
        GR.n = 0;
        *d = 0;
    }
}
