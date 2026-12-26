/* pump on the FM-1: punch-in effects, over the synth and the drums together for as long as a key is down (FX held, app.c). Copyright (c) 2026 wake.
 * Part of dsp.c. Each comes and goes in some 3 ms, so without a click; several may be down at once. */
#pragma once
volatile uint32_t dsp_punch;             /* a bit each, PU_ */
static struct {
    float mix[PU_LINE], sweep[2], z[2][2][4];       /* sweep: LOW and HIGH, 0..1 over a bar; z: their two filters' states, a side each */
    float gate, at, hold[2], hn, ph;     /* at: beats since the gate's key went down, while nothing plays */
    uint32_t was, live;
    int on, tick, back[2];                     /* back: a sweep that begins anew while it is heard runs back first, in 3 ms */
} pu = {.gate = 1.0f};
/* what both sides do with this chunk; each core takes one */
static struct {
    float *o[2], m[PU_LINE], dm[PU_LINE], k[2][2][4], s, cs, e, hn, g, dg;
    float in[CH], z[2][4], hold;         /* the right side as it was: if the second core gives up on it, it is done again from here */
    uint8_t on[PU_LINE];
} pj;
static inline __attribute__((always_inline)) void punch_filter(float *o, int c, const int f)     /* PU_LOW, PU_HIGH: 24 dB an octave with a little ring at the edge, two of two poles each (a loop for each: no asking which at every sample) */
{
    float *z = pu.z[f][c], z1 = z[0], z2 = z[1], z3 = z[2], z4 = z[3], a = pj.m[f], b;
    const float *p = pj.k[f][0], *q = pj.k[f][1], p1 = p[0], p2 = p[1], p3 = p[2], pk = p[3], q1 = q[0], q2 = q[1], q3 = q[2], qk = q[3], d = pj.dm[f];
    int n;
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
static void punch_half(int c)            /* c: 0 the left, 1 the right */
{
    float *o = pj.o[c], a;
    int i, f;
    if (c) {
        for (i = 0; i < CH; i++) o[i] = pj.in[i];
        for (f = 0; f < 2; f++) for (i = 0; i < 4; i++) pu.z[f][1][i] = pj.z[f][i];
        pu.hold[1] = pj.hold;
    }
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
    if (pj.on[PU_LOW]) punch_filter(o, c, 0);
    if (pj.on[PU_HIGH]) punch_filter(o, c, 1);
    if (pj.g < 1.0f || pj.dg != 0.0f) for (a = pj.g, i = 0; i < CH; i++) { a += pj.dg; o[i] *= a; }
}
/* STUTTER, REVERSE, TAPE STOP and HALF SPEED: what comes in from the key on goes into the delay's line, 0.35 s in stereo or 0.7 in
 * mono, and is played from there. One at a time, the newest. Where the sound jumps (a loop's end, another key, the way back) the
 * step is taken up and let go in some 3 ms, so it doesn't click and a loop keeps its first hit */
static struct {
    int what, n, w, p, t, dir, mono, wipe;       /* what: PU_, 0 none; n: a slice, in samples; w: how much of it is in; p, t: where it plays; wipe: how much of the line is empty again */
    float at, last[2], e[2];
    uint32_t when[PU_N - PU_LINE], count;        /* the order in which the keys went down */
} pl;
#define LINE ((int16_t *)fxd)            /* as one piece */
static inline int16_t line_16(float x) { return (int16_t)(fm_clampf(x, -3.99f, 3.99f) * 8192.0f); }
static void line_in(int at, const float *a, const float *b, int n)
{
    int16_t *l = LINE + at, *r = l + FXD;
    int i;
    if (pl.mono) for (i = 0; i < n; i++) l[i] = line_16(0.5f * (a[i] + b[i]));
    else for (i = 0; i < n; i++) { l[i] = line_16(a[i]); r[i] = line_16(b[i]); }
}
static int line_new(int what)            /* another one from here on, 0 the sound itself; whether the sound jumps there */
{
    static const float LEN[PU_N - PU_LINE] = {1.0f, 0.5f, 0.25f, 0.125f, 0.5f, 1.0f, 1.0f};      /* beats that go in: of TAPE's two, and HALF's */
    int was = pl.what, n;
    float f;
    pl.what = what;
    if (!what) return 1;
    f = LEN[what - PU_LINE] * 60.0f / bpm * SR;
    while (f > (float)(2 * FXD)) f *= 0.5f;
    n = (int)(f + 0.5f);
    if (was >= PU_STUT && was < PU_REV && what < PU_REV) {       /* from one stutter to another: the same sound, a shorter or longer part of it */
        int more = pl.w < pl.n;          /* (its slice is still going in) */
        if (pl.w >= n) { pl.p = (more ? pl.w : pl.p) % n; pl.n = n; return 1; }
        if (more && (pl.mono || n <= FXD)) { pl.n = n; return 0; }
    }
    pl.n = n; pl.mono = n > FXD; pl.w = pl.p = pl.t = 0; pl.dir = 1; pl.at = 0.0f;
    return 1;
}
static void line_run(float *L, float *R, uint32_t now, uint32_t hit, uint32_t live)       /* live: the keys down, which go before what is recorded */
{
    const int16_t *l = LINE, *r;
    int i, k, jump = 0, at = -1, to;     /* jump: another one from this chunk on; at: where in it a slice ends */
    now &= ~((1u << PU_LINE) - 1u); hit &= now;
    for (k = PU_LINE; k < PU_N; k++) if (hit >> k & 1u) pl.when[k - PU_LINE] = ++pl.count;
    if (live & now) now &= live;
    for (to = 0, k = PU_LINE; k < PU_N; k++) if (now >> k & 1u && (!to || pl.when[k - PU_LINE] > pl.when[to - PU_LINE])) to = k;
    if (to && to == pl.what && hit >> to & 1u) pl.what = 0;      /* (the same one anew: what comes in from here on) */
    if (to != pl.what) jump = line_new(to);
    if (to) { fx_lent = 1; pl.wipe = 0; }
    r = pl.mono ? l : l + FXD;
    for (i = 0; to && i < CH; i += k) {  /* as far as the next thing that happens (a slice is never shorter than a chunk: at most one jump in each) */
        float *a = L + i, *b = R + i;
        const float U = 1.0f / 8192.0f;
        int j;
        k = CH - i;
        if (to < PU_REV) {
            if (pl.w < pl.n) {           /* the first time round: as it comes */
                if (k > pl.n - pl.w) k = pl.n - pl.w;
                line_in(pl.w, a, b, k);
                if ((pl.w += k) == pl.n) pl.p = pl.n;
            } else {
                const int16_t *x, *y;
                if (pl.p >= pl.n) { pl.p = 0; at = i; }
                if (k > pl.n - pl.p) k = pl.n - pl.p;
                x = l + pl.p; y = r + pl.p;
                for (j = 0; j < k; j++) { a[j] = (float)x[j] * U; b[j] = (float)y[j] * U; }
                pl.p += k;
            }
        } else if (to == PU_REV) {       /* each eighth backwards during the next, which goes in where that has been read: the other way about each time */
            if (k > pl.n - pl.t) k = pl.n - pl.t;
            if (pl.w < pl.n) { line_in(pl.w, a, b, k); pl.w += k; pl.p = pl.w - 1; }
            else {
                int16_t *x = LINE, *y = x + (pl.mono ? 0 : FXD);
                if (!pl.t) at = i;
                for (j = 0; j < k; j++) {
                    float u = a[j], v = b[j];
                    a[j] = (float)x[pl.p] * U; b[j] = (float)y[pl.p] * U;
                    if (pl.mono) x[pl.p] = line_16(0.5f * (u + v)); else { x[pl.p] = line_16(u); y[pl.p] = line_16(v); }
                    pl.p += pl.dir;
                }
                pl.p -= pl.dir;          /* (the last one in is the first one out) */
            }
            if ((pl.t += k) >= pl.n) { pl.t = 0; pl.dir = pl.p ? -1 : 1; } else if (pl.w >= pl.n) pl.p += pl.dir;
        } else {
            float q = 0.5f, p, g = 1.0f;
            int in, top;
            if (to == PU_HALF && pl.t >= 2 * pl.n) { pl.t = pl.w = 0; pl.at = 0.0f; at = i; }         /* two beats: the first of them, at half the speed */
            if (k > 2 * pl.n - pl.t && pl.t < 2 * pl.n) k = 2 * pl.n - pl.t;
            in = pl.n - pl.w < k ? pl.n - pl.w : k;
            line_in(pl.w, a, b, in);
            top = (pl.w += in) - 2; if (top < 0) top = 0;
            if (to == PU_TAPE) { q = 1.0f - ((float)pl.t + 0.5f * (float)k) / (float)(2 * pl.n); g = pl.t < 2 * pl.n ? fm_minf(1.0f, 6.0f * q) : 0.0f; }
            for (p = pl.at, j = 0; j < k; j++) {
                int c = (int)p, h, d;
                float f;
                if (c > top) c = top;
                f = p - (float)c; p += q; h = l[c]; d = r[c];
                a[j] = ((float)h + (float)(l[c + 1] - h) * f) * U * g; b[j] = ((float)d + (float)(r[c + 1] - d) * f) * U * g;
            }
            if (pl.t < 2 * pl.n) { pl.t += k; pl.at = p; }
        }
    }
    if (jump || at >= 0 || pl.e[0] != 0.0f || pl.e[1] != 0.0f) {
        float e = pl.e[0], f = pl.e[1];
        for (i = 0; i < CH; i++) {
            if (i == at || (jump && !i)) {
                e = (i ? L[i - 1] : pl.last[0]) - L[i]; f = (i ? R[i - 1] : pl.last[1]) - R[i];
                if (!(fm_fabsf(e) + fm_fabsf(f) < 16.0f)) e = f = 0.0f;
            }
            L[i] += e; R[i] += f; e *= 0.9925f; f *= 0.9925f;
        }
        pl.e[0] = fm_fabsf(e) < 1e-6f ? 0.0f : e; pl.e[1] = fm_fabsf(f) < 1e-6f ? 0.0f : f;
    }
    pl.last[0] = L[CH - 1]; pl.last[1] = R[CH - 1];
    if (!to) {                           /* given back, emptied over the next 11 ms */
        for (i = 0; i < 2048 && pl.wipe < 2 * FXD; i++) LINE[pl.wipe++] = 0;
        if (pl.wipe >= 2 * FXD && pl.e[0] == 0.0f && pl.e[1] == 0.0f) fx_lent = 0;
    }
}
static void punch_run(float *L, float *R)        /* a chunk */
{
    static const float K[2] = {1.75f, 0.55f};
    const float inc = 311.13f / SR, e = 2.0f * 3.14159265f * inc * (1.0f - 3.14159265f * 3.14159265f * inc * inc / 6.0f);        /* RING's; e: 2 sin(pi inc) */
    uint32_t now = dsp_punch | pstep.now, live = dsp_punch, hit = (now & ~pu.was) | (live & ~pu.live) | (pstep.anew & now & ~live);        /* (a key on what a step has as it is: pressed, too; and one that is down goes on through what is recorded) */
    float beat = bpm * (1.0f / 60.0f) * ((float)CH / SR), to = 1.0f, t;
    int i, k, any = 0;
    dsp_view.punch = now; pstep.anew = 0;
    if (!now && !pu.on) return;
    pu.was = now; pu.live = live;
    if (now >> PU_LINE) { if (!fx_lent) pl.last[0] = L[0], pl.last[1] = R[0]; }
    if (now >> PU_LINE || fx_lent) { line_run(L, R, now, hit, live); any = 1; }
    for (i = 0; i < PU_LINE; i++) {
        t = now >> i & 1u ? 1.0f : 0.0f;
        pj.m[i] = pu.mix[i];
        pu.mix[i] = t > pj.m[i] ? fm_minf(t, pj.m[i] + 0.25f) : fm_maxf(t, pj.m[i] - 0.25f);
        pj.dm[i] = (pu.mix[i] - pj.m[i]) * (1.0f / CH);
        pj.on[i] = pj.m[i] > 0.0f || pu.mix[i] > 0.0f;
        if (pj.on[i]) any = 1;
    }
    if (pj.on[PU_RING]) {
        pj.s = fm_sin_turns(pu.ph); pj.cs = fm_sin_turns(pu.ph + 0.25f - 0.5f * inc); pj.e = e;
        pu.ph += inc * CH; pu.ph -= fm_floorf(pu.ph);
    }
    if (pj.on[PU_CRUSH]) {
        if (hit >> PU_CRUSH & 1u) pu.hn = 12.0f;
        pj.hn = pu.hn;
        pu.hn = pu.hn >= 11.0f ? (float)((CH - 1) % 12) : (float)(((int)pu.hn + CH) % 12);
    }
    for (i = 0; i < 2; i++) {            /* from 14 kHz down to 180 Hz, and from 30 Hz up to 4 kHz */
        float w, g;
        if (hit >> i & 1u) { pu.back[i] = pj.m[i] > 0.0f; if (!pu.back[i]) { pu.sweep[i] = 0.0f; for (k = 0; k < 4; k++) pu.z[i][0][k] = pu.z[i][1][k] = 0.0f; } }
        if (!pj.on[i]) continue;
        if (pu.back[i]) { pu.sweep[i] = fm_maxf(0.0f, pu.sweep[i] - 0.25f); if (pu.sweep[i] <= 0.0f) pu.back[i] = 0; }
        if (now >> i & 1u && !pu.back[i]) pu.sweep[i] = fm_minf(1.0f, pu.sweep[i] + 0.25f * beat);
        if (pj.m[i] > 0.0f && !pu.back[i] && (pu.tick & 3) != i) continue;     /* (every 3 ms will do for as slow a sweep) */
        w = (i ? 30.0f * fm_exp2f(7.06f * pu.sweep[1]) : 14000.0f * fm_exp2f(-6.28f * pu.sweep[0])) * (FM_PI / SR); g = fm_sinf(w) / fm_cosf(w);
        for (k = 0; k < 2; k++) { float *c = pj.k[i][k]; c[0] = 1.0f / (1.0f + g * (g + K[k])); c[1] = g * c[0]; c[2] = g * c[1]; c[3] = K[k]; }
    }
    pu.tick++;
    /* the gate: open for the first half of each eighth or sixteenth, by the sequencer's beat if it plays */
    if (hit & (1u << PU_GATE8 | 1u << PU_GATE16)) pu.at = 0.0f;
    t = sq.on ? sq.beats : pu.at;
    if (now >> PU_GATE8 & 1u) { float p = t * 2.0f; if (p - fm_floorf(p) >= 0.5f) to = 0.0f; }
    if (now >> PU_GATE16 & 1u) { float p = t * 4.0f; if (p - fm_floorf(p) >= 0.5f) to = 0.0f; }
    pu.at += beat;
    pj.g = pu.gate;
    pu.gate = to > pj.g ? fm_minf(to, pj.g + 0.34f) : fm_maxf(to, pj.g - 0.34f);
    pj.dg = (pu.gate - pj.g) * (1.0f / CH);
    pu.on = any || pu.gate < 1.0f;
    for (i = 0, k = pj.g < 1.0f || pj.dg != 0.0f; i < PU_LINE; i++) k |= pj.on[i];
    if (!k) return;                      /* (only the line's) */
    pj.o[0] = L; pj.o[1] = R;
    for (i = 0; i < CH; i++) pj.in[i] = R[i];
    for (i = 0; i < 2; i++) for (k = 0; k < 4; k++) pj.z[i][k] = pu.z[i][1][k];
    pj.hold = pu.hold[1];
    half[0] = half[1] = 1u;
    both(punch_half);
}
