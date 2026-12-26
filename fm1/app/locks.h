/* pump on the FM-1: parameter locks, a sequencer step's own settings. Copyright (c) 2026 wake. Part of dsp.c.
 * A lock is a word: the setting (its number + 1, 0: a free place), the step, and where the knob stands. The main loop writes
 * them a word at a time, the render reads. A step's locks hold until the next step that plays or has locks of its own. */
#pragma once
static const char *const LF_SHAPES[] = {"SINE", "TRIANGLE", "SAW", "SQUARE", "RANDOM", "DRIFT"};
const pspec_t LF_SPEC[LF_NP] = {{"RATE", 0.05f, 20.0f, 1.0f, 1, 0, 2, 0}, {"DEPTH", -100.0f, 100.0f, 1.0f, 0, 0, 1, 0},
    {"MOVES", 0.0f, 3.0f + MAXP, 1.0f, 0, 1, 0, 0}, {"SHAPE", 0.0f, 5.0f, 1.0f, 0, 1, 0, LF_SHAPES}};
static const char *const FX_TIMES[] = {"1/32", "1/16T", "1/16", "1/8T", "1/8", "1/8.", "1/4T", "1/4", "1/4."};
const pspec_t FX_SPEC[FX_NP] = {{"TIME", 0.0f, 8.0f, 1.0f, 0, 1, 0, FX_TIMES}, {"FEEDBACK", 0.0f, 100.0f, 1.0f, 0, 0, 1, 0},
    {"TONE", 0.0f, 100.0f, 1.0f, 0, 0, 1, 0}, {"DELAY", 0.0f, 100.0f, 1.0f, 0, 0, 1, 0}, {"SIZE", 0.0f, 100.0f, 1.0f, 0, 0, 1, 0},
    {"DECAY", 0.0f, 100.0f, 1.0f, 0, 0, 1, 0}, {"DAMP", 0.0f, 100.0f, 1.0f, 0, 0, 1, 0}, {"REVERB", 0.0f, 100.0f, 1.0f, 0, 0, 1, 0},
    {"DRIVE", 0.0f, 100.0f, 1.0f, 0, 0, 1, 0}, {"CRUSH", 0.0f, 100.0f, 1.0f, 0, 0, 1, 0}, {"WARBLE", 0.0f, 100.0f, 1.0f, 0, 0, 1, 0}, {"PING", 0.0f, 100.0f, 1.0f, 0, 0, 1, 0},
    {"RING", 0.0f, 100.0f, 1.0f, 0, 0, 1, 0}, {"FREQ", 0.5f, 4000.0f, 1.0f, 1, 0, 2, 0}, {"FLANGE", 0.0f, 100.0f, 1.0f, 0, 0, 1, 0}, {"RATE", 0.02f, 8.0f, 1.0f, 1, 0, 2, 0}};

uint32_t dsp_lock[NPAT][NLOCK] PLAT_SPARE;
volatile uint32_t dsp_lock_edits;
static float base[MAXP];                 /* the settings as set, or locked; P differs in the one the LFO moves */
static float setv[MAXP];                 /* as set */
static float fxp[FX_NP] = FX_DEFAULTS, lfop[LF_NP] = {2.0f, 30.0f, 0.0f, 0.0f};     /* the effects' and the LFO's, playing */
static struct { int step, pat, wet; uint32_t edits; } lk = {-1, 0, 0, 0};       /* wet: a lock of the pattern opens the delay or the reverb */

static const pspec_t PUNCH_SPEC = {"PUNCH-IN", 0.0f, (float)((1 << PU_N) - 1), 0.0f, 0, 1, 0, 0};

const pspec_t *lock_spec(int id)
{
    int i, e = lock_what(id, &i);
    if (e == LK_LFO) return i == LF_TO ? 0 : &LF_SPEC[i];
    if (e == LK_FX) return &FX_SPEC[i];
    if (e == LK_PUNCH) return &PUNCH_SPEC;
    return e >= 0 && i < NPS[e] ? &SPECS[e][i] : 0;
}
uint32_t lock_word(int id, int step, float v)
{
    const pspec_t *s = lock_spec(id);
    float x = !s ? 0.0f : s->isint ? v - s->lo : 65535.0f * spec_norm(s, v);
    return (uint32_t)(id + 1) << 22 | (uint32_t)step << 16 | (uint32_t)clampi((int)(x + 0.5f), 0, 65535);
}
float lock_value(uint32_t w)
{
    const pspec_t *s = lock_spec((int)(w >> 22) - 1);
    float x = (float)(w & 65535u);
    if (!s) return 0.0f;
    return s->isint ? fm_clampf(s->lo + x, s->lo, s->hi) : spec_value(s, x * (1.0f / 65535.0f));
}
static int locks_on(int pat, int step)
{
    int i, n = 0;
    for (i = 0; i < NLOCK; i++) { uint32_t w = dsp_lock[pat][i]; n += w >> 22 && w >> 22 <= LOCK_PUNCH && (int)(w >> 16 & 63u) == step; }       /* (punch-ins alone don't end the locks before them) */
    return n;
}
static __attribute__((noinline)) void punch_step(int begins)       /* what the step playing has of them; begins: it does now, and so do those pressed there */
{
    uint32_t m = 0, at = 0;
    int i;
    if (sq.on && sq.k >= 0 && pstep.goes) for (i = 0; i < NLOCK; i++) {
        uint32_t w = dsp_lock[sq.pat][i];
        if (w >> 22 <= LOCK_PUNCH || (int)(w >> 16 & 63u) != sq.k) continue;
        if (w >> 22 == LOCK_PUNCH + 1) m |= w & ((1u << PU_N) - 1u); else at |= w;
    }
    pstep.now = m;
    if (begins) pstep.anew |= at & m;
}
static void lfo_over(void);
static void fx_limit(int fresh);
/* the settings with the locks of the step holding over them; always: work them out even if none moved */
static void locks_run(int always)
{
    float b[MAXP];
    int i, j, e, moved = always;
    for (i = 0; i < MAXP; i++) b[i] = setv[i];
    for (i = 0; i < FX_NP; i++) fxp[i] = dsp_fx[i];
    for (i = 0; i < LF_NP; i++) lfop[i] = dsp_lfo[i];
    if (lk.edits != dsp_lock_edits) punch_step(0);       /* (recorded or deleted under way) */
    lk.edits = dsp_lock_edits;
    if (lk.step >= 0)
        for (i = 0; i < NLOCK; i++) {
            uint32_t w = dsp_lock[lk.pat][i];
            int id = (int)(w >> 22) - 1;
            if (id < 0 || (int)(w >> 16 & 63u) != lk.step || !lock_spec(id)) continue;
            e = lock_what(id, &j);
            if (e == LK_LFO) lfop[j] = lock_value(w);
            else if (e == LK_FX) fxp[j] = lock_value(w);
            else if (e == eng) b[j] = lock_value(w);
        }
    if (always) for (i = 0; i < MAXP; i++) base[i] = P[i] = b[i];
    for (i = 0; i < NPS[eng]; i++) if (b[i] != base[i]) { base[i] = P[i] = b[i]; moved = 1; }
    lk.wet = 0;
    if (sq.on)
        for (i = 0; i < NLOCK; i++) {
            uint32_t w = dsp_lock[sq.pat][i];
            int id = (int)(w >> 22) - 1;
            if ((id == LOCK_FX(FX_MIX) || id == LOCK_FX(FX_VERB)) && (w & 65535u) && (w >> 16 & 63u) < dsp_pat[sq.pat].steps) lk.wet = 1;
        }
    fx_limit(always > 1);
    if (!moved) return;
    lfo_over();
    apply(always > 1);
}
static void locks_step(int pat, int step)
{
    lk.pat = pat; lk.step = step;
    locks_run(0);
}
