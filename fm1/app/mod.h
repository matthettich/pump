/* pump on the FM-1: modulation. Four connections an engine, besides the LFO: a drum, the bass, the second track, how the notes are
 * played or something that moves by itself, each onto the pitch, the level or a setting. Copyright (c) 2026 wake. Part of dsp.c.
 * What a drum strikes jumps up and falls in TIME; a "?" is another place at every strike, reached in TIME. The main loop writes
 * dsp_mod, the render reads it; it checks what it reads, so a connection half written does no harm. */
#pragma once

mod_t dsp_mod[NENG][NMOD];
volatile int dsp_mod_amount = 100;
static struct { float v, a, b, c; uint16_t at, seen; uint8_t from, of; } md[NMOD];      /* v: where it is, 0..1 or -1..1 (mod_both); at: when that was; seen: the strikes so far */
static uint32_t mod_now = 1;             /* chunks */
static rng_t mod_rng = {0x3D0Du};
static struct { float add[NMOD + 1], lfo; uint8_t n, id[NMOD + 1]; } mo;       /* the settings moved now, and how far along their knobs; lfo: its part of that */

float dsp_mod_sec(int time) { return 0.01f * fm_exp2f(0.0996578f * (float)clampi(time, 0, 100)); }       /* 10 ms .. 10 s */
static int mod_both(int from) { return !(from <= MF_TWO || from == MF_VEL); }      /* it goes both ways */
static int mod_lane(int from) { return from >= MF_KICK && from <= MF_TWO ? from - MF_KICK : from >= MF_RKICK && from <= MF_RTWO ? from - MF_RKICK : -1; }
static uint16_t mod_count(int from)          /* the strikes so far of what a connection follows */
{
    int ln = mod_lane(from);
    return (uint16_t)(ln < 0 ? 0u : ln < NLANE ? dsp_view.dhit[ln] : dsp_view.tnotes);
}
static void mod_reset(int i, int from)       /* as when it was made: at rest, and what was struck until now counted */
{
    md[i].from = (uint8_t)from; md[i].of = (uint8_t)eng; md[i].seen = mod_count(from); md[i].at = (uint16_t)(mod_now - 1u);
    md[i].v = md[i].a = 0.0f; md[i].b = from == MF_CHAOS ? 1.0f : 0.0f; md[i].c = from == MF_CHAOS ? 20.0f : 0.0f;
}
static void mod_panic(void)                  /* CC 120: what a drum threw is back, and a strike after it, in the same block, still counts */
{
    int i;
    for (i = 0; i < NMOD; i++) if (md[i].from != MF_NONE) mod_reset(i, md[i].from);
}
static float mod_w(int i, const mod_t *m)            /* brought up to this chunk */
{
    float dt, k;
    int ln = mod_lane(m->from), el;
    uint16_t n = mod_count(m->from);
    if (md[i].from != m->from || md[i].of != eng) mod_reset(i, m->from);
    el = (int)(uint16_t)(mod_now - md[i].at);
    if (!el) return md[i].v;
    md[i].at = (uint16_t)mod_now;
    if (el > 64) el = 64;
    dt = (float)el * ((float)CH / SR) / dsp_mod_sec(m->time);
    k = fm_exp2f(-4.33f * dt);   /* a twentieth of the way left after TIME */
    if (m->from >= MF_KICK && m->from <= MF_TWO) {
        if (n != md[i].seen) md[i].v = hit_vel[ln];
        else if ((md[i].v *= k) < 0.004f) md[i].v = 0.0f;       /* (there: the setting rests, and the engine isn't set up again for nothing) */
    } else if (ln >= 0 || m->from == MF_VEL || m->from == MF_KEY) {
        if (ln >= 0) { if (n != md[i].seen) md[i].b = rng_bi(&mod_rng); }
        else md[i].b = m->from == MF_VEL ? mod_vel : fm_clampf(((float)mod_note - 60.0f) * (1.0f / 24.0f), -1.0f, 1.0f);
        md[i].v = md[i].b + (md[i].v - md[i].b) * k;
        if (fm_fabsf(md[i].v - md[i].b) < 0.002f) md[i].v = md[i].b;
    } else if (m->from == MF_CHAOS) {    /* Lorenz: round one side, then over to the other, never twice the same; TIME: a turn, 0.2 s at the least */
        float x = md[i].a, y = md[i].b, z = md[i].c, h = fm_minf(0.75f * dt, 0.02f);
        md[i].a = fm_clampf(x + h * 10.0f * (y - x), -40.0f, 40.0f); md[i].b = fm_clampf(y + h * (x * (28.0f - z) - y), -60.0f, 60.0f); md[i].c = fm_clampf(z + h * (x * y - 2.667f * z), 0.0f, 80.0f);
        md[i].v = fm_clampf(md[i].a * 0.055f, -1.0f, 1.0f);
    } else {
        md[i].c += dt;
        if (md[i].c >= 1.0f) { md[i].c -= fm_floorf(md[i].c); md[i].a = md[i].b; md[i].b = rng_bi(&mod_rng); }
        md[i].v = m->from == MF_LFO ? fm_sin_turns(md[i].c) : md[i].a + (md[i].b - md[i].a) * md[i].c * md[i].c * (3.0f - 2.0f * md[i].c);
    }
    md[i].seen = n;
    return md[i].v;
}
static float mod_depth(const mod_t *m) { return m->from > MF_NONE && m->from < MF_N ? fm_clampf(0.0001f * (float)m->depth * (float)dsp_mod_amount, -1.0f, 1.0f) : 0.0f; }
static void mod_add(int id, float x)
{
    int j;
    if (id < 0 || id >= NPS[eng]) return;
    for (j = 0; j < mo.n && mo.id[j] != id; j++) { }
    if (j == mo.n) { mo.id[mo.n++] = (uint8_t)id; mo.add[j] = 0.0f; }
    mo.add[j] += x;
}
static float mod_value(int j) { const pspec_t *s = &SPECS[eng][mo.id[j]]; return mo.add[j] == 0.0f ? base[mo.id[j]] : spec_value(s, spec_norm(s, base[mo.id[j]]) + mo.add[j]); }
static void mod_settings(void)           /* once a block: which settings are moved, and how far */
{
    int i;
    for (i = 0; i < NMOD; i++) {
        const mod_t m = dsp_mod[eng][i];
        float d = mod_depth(&m), v;
        if (d == 0.0f) { dsp_view.mod[i] = 0; md[i].from = MF_NONE; continue; }
        v = mod_w(i, &m);
        dsp_view.mod[i] = (int8_t)(100.0f * v);
        if (m.to >= 3) mod_add(m.to - 3, mod_both(m.from) ? 0.5f * d * v : d * v);
    }
}
static float mod_semis, mod_gain = 1.0f;
static int mod_tick(int c)               /* the pitch and the level, every second chunk; 1: something is on the pitch */
{
    int i, on = 0;
    float s = 0.0f, g = 1.0f;
    mod_now++;
    for (i = 0; i < NMOD; i++) {
        const mod_t m = dsp_mod[eng][i];
        float d, v;
        if (m.to < 1 || m.to > 2 || !m.from || (d = mod_depth(&m)) == 0.0f) continue;
        on |= m.to == 1;
        if (c & 1) continue;
        v = mod_w(i, &m);
        if (m.to == 1) s += 12.0f * d * fm_fabsf(d) * v;
        else { if (mod_both(m.from)) v = 0.5f + 0.5f * v; g *= d < 0.0f ? 1.0f + d * v : 1.0f - d * (1.0f - v); }     /* left of zero it ducks, right of it it opens */
    }
    if (!(c & 1)) { mod_semis = s; mod_gain = g; }
    return on;
}
