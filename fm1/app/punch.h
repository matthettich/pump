/* pump on the FM-1: punch-in effects, over the synth and the drums together for as long as a key is down (FX held, app.c). Copyright (c) 2026 wake.
 * Part of dsp.c. Each comes and goes in some 3 ms, so without a click; several may be down at once. */
#pragma once
volatile uint32_t dsp_punch;             /* a bit each, PU_ */
static struct {
    float mix[PU_N], sweep[2], z[2][2][4];       /* sweep: LOW and HIGH, 0..1 over a bar; z: their two filters' states, a side each */
    float gate, at, hold[2], hn, ph;     /* at: beats since the gate's key went down, while nothing plays */
    uint32_t was;
    int on;
} pu = {.gate = 1.0f};
/* what both sides do with this chunk; each core takes one */
static struct {
    float *o[2], m[PU_N], dm[PU_N], k[2][2][4], s, cs, e, hn, g, dg;
    uint8_t on[PU_N];
} pj;
static void punch_half(int c)            /* c: 0 the left, 1 the right */
{
    float *o = pj.o[c], a, b;
    int i, n, f;
    if (pj.on[PU_RING]) {                /* times a sine */
        float s = pj.s, cs = pj.cs;
        const float e = pj.e, d = pj.dm[PU_RING];
        for (a = pj.m[PU_RING], i = 0; i < CH; i++) { a += d; o[i] *= 1.0f - a + a * 1.35f * s; cs -= e * s; s += e * cs; }
    }
    if (pj.on[PU_CRUSH]) {               /* a twelfth of the samples, six bits */
        float h = pu.hold[c], hn = pj.hn;
        const float d = pj.dm[PU_CRUSH];
        for (a = pj.m[PU_CRUSH], i = 0; i < CH; i++) {
            hn += 1.0f;
            if (hn >= 12.0f) { hn = 0.0f; h = fm_floorf(o[i] * 32.0f + 0.5f) * (1.0f / 32.0f); }
            a += d; o[i] += (h - o[i]) * a;
        }
        pu.hold[c] = h;
    }
    for (f = 0; f < 2; f++) {            /* PU_LOW, PU_HIGH: 24 dB an octave with a little ring at the edge, two of two poles each */
        float *z = pu.z[f][c], z1 = z[0], z2 = z[1], z3 = z[2], z4 = z[3];
        const float *p = pj.k[f][0], *q = pj.k[f][1], p1 = p[0], p2 = p[1], p3 = p[2], pk = p[3], q1 = q[0], q2 = q[1], q3 = q[2], qk = q[3], d = pj.dm[f];
        if (!pj.on[f]) continue;
        a = pj.m[f];
        for (n = 0; n < CH; n++) {
            float x = o[n], v, v1, v2;
            v = x - z2; v1 = p1 * z1 + p2 * v; v2 = z2 + p2 * z1 + p3 * v;
            z1 = 2.0f * v1 - z1; z2 = 2.0f * v2 - z2;
            b = f ? x - pk * v1 - v2 : v2;
            v = b - z4; v1 = q1 * z3 + q2 * v; v2 = z4 + q2 * z3 + q3 * v;
            z3 = 2.0f * v1 - z3; z4 = 2.0f * v2 - z4;
            b = f ? b - qk * v1 - v2 : v2;
            a += d; o[n] = x + (b - x) * a;
        }
        z[0] = fm_flush(z1); z[1] = fm_flush(z2); z[2] = fm_flush(z3); z[3] = fm_flush(z4);
    }
    if (pj.g < 1.0f || pj.dg != 0.0f) for (a = pj.g, i = 0; i < CH; i++) { a += pj.dg; o[i] *= a; }
}
static void punch_run(float *L, float *R)        /* a chunk */
{
    static const float K[2] = {1.75f, 0.55f};
    const float inc = 311.13f / SR;      /* RING's */
    uint32_t now = dsp_punch, hit = now & ~pu.was;
    float beat = bpm * (1.0f / 60.0f) * ((float)CH / SR), to = 1.0f, t;
    int i, k, any = 0;
    if (!now && !pu.on) return;
    pu.was = now;
    for (i = 0; i < PU_N; i++) {
        t = now >> i & 1u ? 1.0f : 0.0f;
        pj.m[i] = pu.mix[i];
        pu.mix[i] = t > pj.m[i] ? fm_minf(t, pj.m[i] + 0.25f) : fm_maxf(t, pj.m[i] - 0.25f);
        pj.dm[i] = (pu.mix[i] - pj.m[i]) * (1.0f / CH);
        pj.on[i] = pj.m[i] > 0.0f || pu.mix[i] > 0.0f;
        if (pj.on[i]) any = 1;
    }
    if (pj.on[PU_RING]) {
        pj.s = fm_sin_turns(pu.ph); pj.cs = fm_sin_turns(pu.ph + 0.25f - 0.5f * inc); pj.e = 2.0f * fm_sin_turns(0.5f * inc);
        pu.ph += inc * CH; pu.ph -= fm_floorf(pu.ph);
    }
    if (pj.on[PU_CRUSH]) {
        if (hit >> PU_CRUSH & 1u) pu.hn = 12.0f;
        pj.hn = pu.hn;
        pu.hn = pu.hn >= 11.0f ? (float)((CH - 1) % 12) : (float)(((int)pu.hn + CH) % 12);
    }
    for (i = 0; i < 2; i++) {            /* from 14 kHz down to 180 Hz, and from 30 Hz up to 4 kHz */
        float w, g;
        if (hit >> i & 1u) { pu.sweep[i] = 0.0f; if (pj.m[i] <= 0.0f) for (k = 0; k < 4; k++) pu.z[i][0][k] = pu.z[i][1][k] = 0.0f; }
        if (!pj.on[i]) continue;
        w = (i ? 30.0f * fm_exp2f(7.06f * pu.sweep[1]) : 14000.0f * fm_exp2f(-6.28f * pu.sweep[0])) * (FM_PI / SR); g = fm_sinf(w) / fm_cosf(w);
        for (k = 0; k < 2; k++) { float *c = pj.k[i][k]; c[0] = 1.0f / (1.0f + g * (g + K[k])); c[1] = g * c[0]; c[2] = g * c[1]; c[3] = K[k]; }
        if (now >> i & 1u) pu.sweep[i] = fm_minf(1.0f, pu.sweep[i] + 0.25f * beat);
    }
    /* the gate: open for the first half of each eighth or sixteenth, by the sequencer's beat if it plays */
    if (hit & (1u << PU_GATE8 | 1u << PU_GATE16)) pu.at = 0.0f;
    t = sq.on ? sq.beats : pu.at;
    if (now >> PU_GATE8 & 1u) { float p = t * 2.0f; if (p - fm_floorf(p) >= 0.5f) to = 0.0f; }
    if (now >> PU_GATE16 & 1u) { float p = t * 4.0f; if (p - fm_floorf(p) >= 0.5f) to = 0.0f; }
    pu.at += beat;
    pj.g = pu.gate;
    pu.gate = to > pj.g ? fm_minf(to, pj.g + 0.34f) : fm_maxf(to, pj.g - 0.34f);
    pj.dg = (pu.gate - pj.g) * (1.0f / CH);
    if (pu.gate < 1.0f) any = 1;
    pj.o[0] = L; pj.o[1] = R;
    half[0] = half[1] = 1u;
    both(punch_half);
    pu.on = any;
}
