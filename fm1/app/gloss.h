/* pump on the FM-1: GLOSS, pump GLOSS's voice (GlossEngine.hpp) in single precision. Copyright (c) 2026 wake. Part of dsp.c.
 * One of seven machines, each with four controls of its own, then a pitch envelope, a filter with an envelope, an ADSR, and
 * over all voices drive, bits, rate and width. The voices run at twice the rate, as in the plugin, their controls are looked
 * at every 16 samples. SUPER's and VOICE's saws have their corners rounded (PolyBLEP) where the plugin reads tables; PLUCK's
 * strings run at the plain rate, down to 30 Hz; DIGI's waves have 128 partials at most and are worked out a few partials a
 * chunk after the engine is chosen, those needed first. Waves and strings lie in ZIP's and COIL's memory.
 * There is one set of voices and settings. The second track (two.h) borrows it while the synth plays an engine that leaves that
 * memory alone: one voice then (gv[0]), its string the last one, nothing to the screen, and no second core. */
#pragma once
enum { GM_RUBBER, GM_CHIP, GM_VOICE, GM_SUPER, GM_DIGI, GM_PLUCK, GM_BUBBLE };
#define GB 16                            /* samples between looks at the controls */
#define GOS (2.0f * SR)
#define GLINE 1476                       /* a string's longest period */
#define GDROPS 6
#define GWAVES 16
#define GWSIZE 2080                      /* a wave's tables: 1024, 512, 256, 128, 64, then 32 */
typedef struct { float g1, g2, g3, k, s1, s2; } gsvf_t;
typedef struct { float ph, f, env, a, inc; int on; gsvf_t bp; } gdrop_t;
typedef struct {
    int active, gate, note, fresh, plucked, nap, w, look;
    float vel, pitch, target, penv, fenv, inc, a_, b_, last, rest;
    adsr_t amp;
    float ph[8], mph, fb1, fb2, tilt, tg;
    uint32_t acc, master, ring, lfsr, noise, b19;
    gsvf_t form[4], fl, fr;
    float lp[2], ap[2][4], api[2][4], exc, exlp, loss, gain, apa, loopd, was;
    gdrop_t d[GDROPS];
    rng_t rng;
} gv_t;
static gv_t gv[GLOSS_VOICES];
static struct {
    env_t e;
    int mach, ft, dt;
    float cut, res, gk, pk, fk, dg, dn, lph, lheld, lp[2], lc[2], lab[2][2], la[2], wph;
    float h[2][22], cr[2][2], q, ratio, dx[2], dy[2], see;
    int w, seen, seeing;
    rng_t rng;
    uint32_t count;
} gs = {.rng = {0x6105u}};
static struct { int done, at, h; uint32_t have; float norm[GWAVES], amp[4]; rng_t r; } gd;       /* DIGI's waves: how many are ready, the one being made and its next partial */
#define gdx zre                          /* it so far, and WIDTH's delay: where ZIP works out its frames */
#define gsw zim
static float gx[2][2][2 * CH];
static const uint16_t GW_AT[8] = {0, 1024, 1536, 1792, 1920, 1984, 2016, 2048}, GW_N[8] = {1024, 512, 256, 128, 64, 32, 32, 32};
static void gd_forget(void) { gd.done = 0; gd.have = 0u; gd.at = -1; }
static int16_t *gd_wave(int w) { return w < 6 ? zcmem.gloss.wave[w] : w < 13 ? (int16_t *)chf + (w - 6) * GWSIZE : (int16_t *)csec + (w - 13) * GWSIZE; }
_Static_assert(sizeof chf >= 7 * 2 * GWSIZE && sizeof csec >= 3 * 2 * GWSIZE, "DIGI's waves fit where COIL's are not");

static float gd_amp(int w, int h)        /* a wave's h-th partial */
{
    float x = (float)h, r = w == 10 || w == 11 ? 0.5f * (rng_bi(&gd.r) + 1.0f) : 0.0f;
    switch (w) {
    case 0: return h == 1;
    case 1: return h == 1 ? 1.0f : h == 2 ? 0.5f : h == 4 ? 0.35f : 0.0f;
    case 2: return h & 1 ? 1.0f / x : 0.0f;
    case 3: return 1.0f / x;
    case 4: return h <= 4 || h == 6 || h == 8 ? 0.8f / fm_sqrtf(x) : 0.0f;
    case 5: return fm_expf(-0.5f * (x - 7.0f) * (x - 7.0f) * (1.0f / 4.84f)) + 0.4f / x;
    case 6: return h == 1 ? 1.0f : h == 5 || h == 9 || h == 13 ? 0.6f : 0.0f;
    case 7: return h & 1 ? 1.0f / (x * x) : 0.0f;
    case 8: return fm_fabsf(fm_sin_turns(x * 0.125f - fm_floorf(x * 0.125f))) / x;
    case 9: return fm_fabsf(fm_sin_turns(x * 0.0625f - fm_floorf(x * 0.0625f))) / x;
    case 10: case 11: return h < 40 ? r / fm_sqrtf(x) : 0.0f;
    case 12: { float t = x * (0.9f / FM_TWO_PI); return fm_fabsf(fm_sin_turns(t - fm_floorf(t))) / fm_sqrtf(x); }
    case 13: return h >= 4 && h <= 6 ? 0.8f : h == 1 ? 0.5f : 0.0f;
    case 14: return h <= 40 ? 0.15f : 0.0f;
    default: return h >= 8 && h <= 16 ? 0.5f / (1.0f + fm_fabsf(x - 12.0f)) : h == 1 ? 0.3f : 0.0f;
    }
}
static void gd_make(int n)               /* n more partials. Each power of two finishes a table: the wave so far, thinned out */
{
    int i, w = gd.at;
    if (gd.done == GWAVES) return;
    while (n > 0) {
        float a;
        if (w < 0) {
            int want = clampi((int)(P[GS_CTL_A] * 0.01f * (GWAVES - 1)), 0, GWAVES - 2);
            w = gs.mach == GM_DIGI && !(gd.have >> want & 1u) ? want : gs.mach == GM_DIGI && !(gd.have >> (want + 1) & 1u) ? want + 1 : 0;
            while (gd.have >> w & 1u) w++;
            gd.at = w; gd.h = 1; gd.r.s = 77u + (uint32_t)w * 1013u;
            for (i = 0; i < 1024; i++) gdx[i] = 0.0f;
        }
        a = gd_amp(w, gd.h);
        if (a != 0.0f) {
            float p = w >= 10 && w <= 12 ? (float)gd.h * (1.7f / FM_TWO_PI) : 0.0f, t = (float)gd.h * (1.0f / 1024.0f), c = fm_sin_turns(t + 0.25f), s = fm_sin_turns(t), y, z;
            p -= fm_floorf(p); y = a * fm_sin_turns(p); p += 0.25f; if (p >= 1.0f) p -= 1.0f; z = a * fm_sin_turns(p);
            for (i = 0; i < 1024; i++) { float q = y * c + z * s; gdx[i] += y; z = z * c - y * s; y = q; }
            n--;
        }
        if (!(gd.h & (gd.h - 1))) {      /* 128 partials in the first table, 1 in the last */
            int m = 7; int16_t *o; for (i = gd.h; i > 1; i >>= 1) m--;
            o = gd_wave(w) + GW_AT[m];
            for (i = 0; i < GW_N[m]; i++) o[i] = (int16_t)(gdx[i * (1024 / GW_N[m])] * 4095.0f);
        }
        if (++gd.h > 128) {
            float pk = 1e-3f;
            for (i = 0; i < 1024; i++) pk = fm_maxf(pk, fm_fabsf(gdx[i]));
            gd.norm[w] = 0.9f / (pk * 4095.0f);
            BARRIER();
            gd.have |= 1u << w; gd.done++; gd.at = w = -1;
            return;
        }
    }
}
static inline float gd_read(const int16_t *t, int n, float p)
{
    float x = p * (float)n, a;
    int i = (int)x;
    a = (float)t[i & (n - 1)];
    return a + ((float)t[(i + 1) & (n - 1)] - a) * (x - (float)i);
}

static void gsvf_set(gsvf_t *f, float fc, float k)
{
    float g = fm_tanf(FM_PI * clampf(fc, 5.0f, 0.45f * GOS) * (1.0f / GOS));
    f->k = k; f->g1 = 1.0f / (1.0f + g * (g + k)); f->g2 = g * f->g1; f->g3 = g * f->g2;
}
static inline float gsvf_bp(gsvf_t *f, float x)          /* 0 dB in its middle */
{
    float v3 = x - f->s2, v1 = f->g1 * f->s1 + f->g2 * v3, v2 = f->s2 + f->g2 * f->s1 + f->g3 * v3;
    f->s1 = 2.0f * v1 - f->s1; f->s2 = 2.0f * v2 - f->s2;
    return v1 * f->k;
}
static void gsvf_run(gsvf_t *f, int type, float *x, int n)
{
    float s1 = f->s1, s2 = f->s2, g1 = f->g1, g2 = f->g2, g3 = f->g3, k = f->k, cb = type == 1 ? k : type == 2 ? -k : 0.0f, cl = type == 0 ? 1.0f : type == 2 ? -1.0f : 0.0f, cx = type == 2 ? 1.0f : 0.0f;
    int i;
    for (i = 0; i < n; i++) {
        float v3 = x[i] - s2, v1 = g1 * s1 + g2 * v3, v2 = s2 + g2 * s1 + g3 * v3;
        s1 = 2.0f * v1 - s1; s2 = 2.0f * v2 - s2;
        x[i] = cx * x[i] + cb * v1 + cl * v2;
    }
    f->s1 = fm_flush(s1); f->s2 = fm_flush(s2);
}
static float g_atan(float z)
{
    float a = fm_fabsf(z), x = a > 1.0f ? 1.0f / a : a, q = x * x, y = x * (0.9998660f + q * (-0.3302995f + q * (0.1801410f + q * (-0.0851330f + q * 0.0208351f))));
    if (a > 1.0f) y = 0.5f * FM_PI - y;
    return z < 0.0f ? -y : y;
}
static float *gline(int vi, int s) { return zcmem.gloss.line[seen() ? vi : GLOSS_VOICES - 1][s]; }        /* (the second track's: the last, clear of OPL's tables and MODAL's voices at the memory's start) */
static void g_pluck(gv_t *v, int vi)     /* the string struck: DAMP, BRIGHT, STRETCH and BODY as they are now */
{
    float damp = P[GS_CTL_A] * 0.01f, c = P[GS_CTL_C] * 0.01f, f = hz(clampf((float)v->note + P[GS_TUNE], -24.0f, 150.0f)), d;
    int s, k;
    v->loss = 0.05f + 0.6f * damp; v->loss *= v->loss;                       /* (a pole at half the rate, where the plugin has it at the whole) */
    v->gain = fm_expf(-6.90775528f / (8.0f * fm_expf(-3.97656155f * damp) * f));
    v->nap = c > 0.02f ? 1 + (int)(c * 3.0f) : 0;
    d = 0.15f + 0.6f * c; d = 0.5f * (1.0f + d) / (1.0f - d);                /* an allpass's delay down low, in these samples */
    v->apa = (1.0f - d) / (1.0f + d);
    for (s = 0; s < 2; s++) { float *b = gline(vi, s); for (k = 0; k < GLINE; k++) b[k] = 0.0f; v->lp[s] = 0.0f; for (k = 0; k < 4; k++) v->ap[s][k] = v->api[s][k] = 0.0f; }
    v->w = 0; v->exc = 1.0f; v->exlp = 0.0f; v->look = 0; v->was = 0.0f; v->plucked = 1;
}
static float g_loopd(const gv_t *v, float f)             /* what the filters in the loop hold it back at f, samples */
{
    float w = fm_minf(f * (1.0f / SR), 0.45f), s = fm_sin_turns(w), c = fm_sin_turns(w + 0.25f), th = g_atan(v->loss * s / (1.0f - v->loss * c));
    if (v->nap) th += (float)v->nap * (w * FM_TWO_PI - 2.0f * g_atan(v->apa * s / (1.0f + v->apa * c)));
    return th / (w * FM_TWO_PI);
}
static void g_string(gv_t *v, float *b, int s, float f, const float *ex, float *y)
{
    float d = clampf(SR / fm_maxf(f, 10.0f) - v->loopd, 2.0f, (float)GLINE - 4.0f), fr, lp = v->lp[s], loss = v->loss, g = v->gain, a = v->apa, c0, c1, c2, c3;
    int di = (int)d, i, k, w = v->w, r = w - di + 1;
    fr = d - (float)di;
    c0 = fr * (-0.5f + fr * (1.0f - 0.5f * fr)); c1 = 1.0f + fr * fr * (1.5f * fr - 2.5f); c2 = fr * (0.5f + fr * (2.0f - 1.5f * fr)); c3 = fr * fr * (0.5f * fr - 0.5f);
    if (r < 0) r += GLINE;               /* the newest of the four */
    for (i = 0; i < GB; i++) {
        int r1 = r ? r - 1 : GLINE - 1, r2 = r1 ? r1 - 1 : GLINE - 1, r3 = r2 ? r2 - 1 : GLINE - 1;
        float x = c0 * (di > 1 ? b[r] : 0.0f) + c1 * b[r1] + c2 * b[r2] + c3 * b[r3];
        lp = x + (lp - x) * loss; x = lp;
        for (k = 0; k < v->nap; k++) { float o = a * (x - v->ap[s][k]) + v->api[s][k]; v->api[s][k] = x; v->ap[s][k] = o; x = o; }
        x = clampf(x * g + ex[i], -4.0f, 4.0f);
        b[w] = x; y[i] = x;
        if (++w == GLINE) w = 0;
        if (++r == GLINE) r = 0;
    }
    v->lp[s] = fm_flush(lp);
}
static void g_drop(gv_t *v, float semis, float level)
{
    int i;
    for (i = 0; i < GDROPS; i++) if (!v->d[i].on) { gdrop_t *d = &v->d[i]; d->on = 1; d->ph = 0.0f; d->env = 1.0f; d->a = level; d->f = hz((float)v->note + semis); d->bp.s1 = d->bp.s2 = 0.0f; return; }
}
static void gloss_quiet(void)
{
    int i, k;
    for (i = 0; i < GLOSS_VOICES; i++) { char *c = (char *)&gv[i]; for (k = 0; k < (int)sizeof gv[i]; k++) c[k] = 0; gv[i].lfsr = 0x7FFFF8u; }
    for (i = 0; i < 2; i++) { for (k = 0; k < 22; k++) gs.h[i][k] = 0.0f; gs.dx[i] = gs.dy[i] = 0.0f; gs.cr[i][0] = 1.0f; gs.cr[i][1] = 0.0f; }
    for (i = 0; i < 640; i++) gsw[i] = 0.0f;
    gs.seeing = 0;
}
static void gloss_apply(int fresh)
{
    float d = P[GS_DRIVE] * 0.01f, r = P[GS_RES] * 0.01f;
    int m = clampi((int)P[GS_MACHINE], 0, 6), i;
    if (fresh) { gloss_quiet(); vm_setup(seen() ? GLOSS_VOICES : 1, (int)P[GS_MODE]); }
    if (m != gs.mach) for (i = 0; i < GLOSS_VOICES; i++) gv[i].plucked = 0;  /* (no string is strung yet) */
    gs.mach = m; gs.ft = (int)P[GS_FILTER_TYPE]; gs.dt = (int)P[GS_DRIVE_TYPE];
    env_set(&gs.e, P[GS_ATTACK] * 0.001f, P[GS_DECAY] * 0.001f, P[GS_SUSTAIN] * 0.01f, P[GS_RELEASE] * 0.001f);
    gs.cut = fm_log2f(P[GS_CUTOFF]); gs.res = 1.0f / (0.5f + 19.5f * r * r);
    gs.pk = fm_expf(-(float)GB / SR / fm_maxf(0.0005f, P[GS_PITCH_TIME] * (0.001f / 3.0f)));
    gs.fk = fm_expf(-(float)GB / SR / fm_maxf(0.0005f, P[GS_FILTER_DECAY] * (0.001f / 3.0f)));
    gs.gk = P[GS_GLIDE] > 0.0f ? 1.0f - fm_expf(-(float)GB / SR * 3000.0f / P[GS_GLIDE]) : 1.0f;
    gs.dg = d > 0.001f ? 1.0f + 30.0f * d * d : 0.0f; gs.dn = d > 0.001f ? 1.4f / fm_sqrtf(gs.dg) : 1.0f;
    gs.ratio = P[GS_CRUSH_RATE] >= 43999.0f ? 1.0f : P[GS_CRUSH_RATE] * (1.0f / SR);
    gs.q = P[GS_CRUSH_BITS] >= 15.5f ? 0.0f : fm_exp2f((float)((int)(P[GS_CRUSH_BITS] + 0.5f) - 1));
    vol_to = fm_db2lin(P[GS_VOLUME] - 4.0f);
}
static void gloss_cmd(int kind, int vi, int note, float vel)
{
    gv_t *v = &gv[vi % GLOSS_VOICES];
    int on = v->active, k;
    if (kind == V_GLIDE) { v->target = (float)note; v->note = note; if (vel >= 0.0f) v->vel = vel; return; }
    if (kind == V_RELEASE) { v->gate = 0; env_gate(&v->amp, 0); return; }
    if (kind == V_KILL) { v->active = v->gate = 0; v->amp.st = A_IDLE; v->amp.v = v->last = v->rest = 0.0f; return; }
    v->note = note; v->target = (float)note;
    if (!(P[GS_GLIDE] > 0.0f && on && vm.mode != M_POLY)) v->pitch = (float)note;
    if (vel < 0.0f && on) return;        /* back to a key still held: no new attack */
    if (vel >= 0.0f) v->vel = vel;
    newest = vi; if (seen()) dsp_view.gnotes++;
    v->active = v->gate = 1; v->penv = v->fenv = 1.0f;
    env_gate(&v->amp, 1);
    v->rng.s = 0x6105u + 977u * ++gs.count;
    if (on && (gs.mach == GM_RUBBER || gs.mach == GM_PLUCK || gs.mach == GM_BUBBLE)) v->rest += v->last;     /* (these begin again: what it was at then fades) */
    if (!on) {
        v->fl.s1 = v->fl.s2 = v->fr.s1 = v->fr.s2 = v->mph = v->fb1 = v->fb2 = v->tilt = 0.0f;
        for (k = 0; k < 8; k++) v->ph[k] = rng_uni(&v->rng);
        for (k = 0; k < 4; k++) v->form[k].s1 = v->form[k].s2 = 0.0f;
    }
    if (gs.mach == GM_RUBBER) v->ph[0] = v->mph = 0.0f;
    if (gs.mach == GM_PLUCK) g_pluck(v, vi);
    if (gs.mach == GM_BUBBLE) { for (k = 0; k < GDROPS; k++) v->d[k].on = 0; g_drop(v, 0.0f, 1.0f); }
}
static const float GF[5][4] = {{800.0f, 1150.0f, 2900.0f, 3900.0f}, {400.0f, 2000.0f, 2600.0f, 3300.0f}, {270.0f, 2290.0f, 3010.0f, 3500.0f}, {450.0f, 800.0f, 2830.0f, 3800.0f}, {325.0f, 700.0f, 2530.0f, 3500.0f}};      /* a e i o u */
static inline float g_saws(float *restrict o, float q, float dt, float rd, float g)        /* a falling saw into 2 * GB samples, in straight runs from corner to corner; its phase after them */
{
    int i = 0, j, m;
    float gd = 2.0f * g * dt;
    while (i < 2 * GB) {
        float y = g * (1.0f - 2.0f * q), e;
        m = (int)((1.0f - q) * rd) + 1;
        if (m > 2 * GB - i) m = 2 * GB - i;
        if (q < dt) { e = q * rd; o[i] += g * (e + e - e * e - 1.0f); }
        for (j = 0; j < m; j++) { o[i + j] += y; y -= gd; }
        e = q + (float)(m - 1) * dt;
        if (e > 1.0f - dt) { float t = (e - 1.0f) * rd; o[i + m - 1] += g * (t * t + t + t + 1.0f); }
        q = e + dt; if (q >= 1.0f) q -= 1.0f;
        i += m;
    }
    return q;
}
static void gloss_machine(gv_t *v, int vi, float *x, float *xr)      /* GB samples, twice as many */
{
    float inc = v->inc, a = v->a_, b = v->b_, c = P[GS_CTL_C] * 0.01f, d = P[GS_CTL_D] * 0.01f, p = v->ph[0];
    int i, k;
    if (gs.mach == GM_RUBBER) {
        float r = 0.5f * fm_exp2f(4.0f * a), rr = 0.5f * (float)(int)(2.0f * r + 0.5f), ix, fb = c * (0.7f / FM_TWO_PI), q = v->mph, m1 = v->fb1, m2 = v->fb2, ri;
        if (fm_fabsf(r - rr) < 0.08f * rr) r = rr;
        ix = b * b * (10.0f / FM_TWO_PI) * (1.0f + 3.0f * d * v->penv); ri = r * inc;
        for (i = 0; i < 2 * GB; i++) {
            float t = q + fb * (m1 + m2), m;
            t -= fm_floorf(t); m = fm_sin_turns(t); m2 = m1; m1 = m;
            t = p + ix * m; t -= fm_floorf(t); x[i] = 0.27f * fm_sin_turns(t);
            q += ri; q -= fm_floorf(q); p += inc; if (p >= 1.0f) p -= 1.0f;
        }
        v->mph = q; v->fb1 = m1; v->fb2 = m2; v->ph[0] = p;
    } else if (gs.mach == GM_CHIP) {
        uint32_t step = (uint32_t)(inc * 16777216.0f), slave = (uint32_t)(inc * (1.0f + 7.0f * c) * 16777216.0f), rs = (uint32_t)(inc * 1.5f * 16777216.0f), pw = (uint32_t)((0.03f + 0.94f * b) * 4095.0f), acc = v->acc, ma = v->master, ring = v->ring, l = v->lfsr, no = v->noise, b19 = v->b19;
        int w = clampi((int)(a * 7.999f), 0, 7), sync = c > 0.001f;
        for (i = 0; i < 2 * GB; i++) {
            uint32_t was = ma, s, t, u, o;
            ma = (ma + step) & 0xFFFFFFu;
            acc = sync && ma < was ? 0u : (acc + slave) & 0xFFFFFFu;
            if (acc >> 19 & 1u && !b19) {
                l = (l << 1 | ((l >> 22 ^ l >> 17) & 1u)) & 0x7FFFFFu;
                no = (l >> 22 & 1u) << 11 | (l >> 20 & 1u) << 10 | (l >> 16 & 1u) << 9 | (l >> 13 & 1u) << 8 | (l >> 11 & 1u) << 7 | (l >> 7 & 1u) << 6 | (l >> 4 & 1u) << 5 | (l >> 2 & 1u) << 4;
            }
            b19 = acc >> 19 & 1u;
            s = acc >> 12; t = (s & 0x800u ? ~s & 0x7FFu : s & 0x7FFu) << 1; u = s >= pw ? 0xFFFu : 0u;
            o = w == 0 ? t : w == 1 ? s : w == 2 ? u : w == 3 ? no : w == 4 ? t & s : w == 5 ? t & u : w == 6 ? s & u : t & s & u;
            x[i] = 0.45f * ((float)(int)o * (1.0f / 2048.0f) - 1.0f);
            if (d > 0.001f) { ring = (ring + rs) & 0xFFFFFFu; x[i] *= 1.0f - d + d * (1.0f - 4.0f * fm_fabsf((float)(int)ring * (1.0f / 16777216.0f) - 0.5f)); }
        }
        v->acc = acc; v->master = ma; v->ring = ring; v->lfsr = l; v->noise = no; v->b19 = b19;
    } else if (gs.mach == GM_VOICE) {
        static const float BW[4] = {80.0f, 90.0f, 120.0f, 130.0f}, GG[4] = {0.7f, 0.35f, 0.196f, 0.112f};
        float at = clampf(4.0f * a + 3.0f * d * (v->penv - 0.5f) * (P[GS_PITCH_ENV] >= 0.0f ? 1.0f : -1.0f), 0.0f, 4.0f), size = fm_exp2f((b - 0.35f) * 1.6f), t, G, rd = 1.0f / inc, tl = v->tilt, dry = 2.0f * (1.0f - 0.8f * c), wet = 0.6f * c;
        k = clampi((int)at, 0, 3); t = at - (float)k;
        for (i = 0; i < 4; i++) { float f = (GF[k][i] + (GF[k + 1][i] - GF[k][i]) * t) * size; gsvf_set(&v->form[i], clampf(f, 60.0f, 0.42f * GOS), 1.0f / clampf(f / (BW[i] * size), 1.0f, 40.0f)); }
        G = fm_tanf(FM_PI * clampf(inc * GOS * 3.0f, 100.0f, 8000.0f) * (1.0f / GOS)); G /= 1.0f + G;
        for (i = 0; i < 2 * GB; i++) {
            float q = (ac_saw(p, inc, rd) - tl) * G, y = q + tl;
            tl = y + q;
            x[i] = y * dry + (wet > 0.0f ? wet * rng_bi(&v->rng) : 0.0f);
            p += inc; if (p >= 1.0f) p -= 1.0f;
        }
        v->tilt = fm_flush(tl); v->ph[0] = p;
        {
            float y[2 * GB];
            for (i = 0; i < 2 * GB; i++) { y[i] = x[i]; x[i] = 0.0f; }
            for (k = 0; k < 4; k++) { gsvf_t f = v->form[k]; for (i = 0; i < 2 * GB; i++) x[i] += GG[k] * gsvf_bp(&f, y[i]); v->form[k].s1 = fm_flush(f.s1); v->form[k].s2 = fm_flush(f.s2); }
        }
    } else if (gs.mach == GM_SUPER) {
        static const float OFF[7] = {0.0f, -0.11f, 0.12f, -0.37f, 0.33f, -0.66f, 0.71f};
        float det = a * fm_sqrtf(a) * 0.06f;
        float bus[3][2 * GB];            /* the middle, those to the left, those to the right */
        for (k = 0; k < 3; k++) for (i = 0; i < 2 * GB; i++) bus[k][i] = 0.0f;
        for (k = 0; k < 8; k++) {
            float dt = fm_minf(k < 7 ? inc * (1.0f + det * OFF[k]) : 2.0f * inc, 0.45f), rd = 1.0f / dt, q = v->ph[k], g = 0.16f * (k == 7 ? 0.6f * d : k ? 0.25f + 0.55f * b : 1.0f - 0.6f * b), *o = bus[k == 7 || !k ? 0 : k & 1 ? 1 : 2];
            if (k == 7 && d <= 0.001f) break;
            if (c > 0.0f && k < 7) g_saws(o, q < 0.5f ? q + 0.5f : q - 0.5f, dt, rd, -c * g);       /* (a square is a saw less another half a turn on) */
            v->ph[k] = g_saws(o, q, dt, rd, g);
        }
        for (i = 0; i < 2 * GB; i++) { x[i] = bus[0][i] + bus[1][i] + 0.35f * bus[2][i]; xr[i] = bus[0][i] + bus[2][i] + 0.35f * bus[1][i]; }
    } else if (gs.mach == GM_DIGI) {
        float at = a * (float)(GWAVES - 1), t, bits = 2.0f + 14.0f * b, q = bits < 15.9f ? fm_exp2f(bits - 1.0f) : 0.0f, rq = q > 0.0f ? 1.0f / q : 0.0f, knee = 0.5f - 0.45f * d, k1 = 0.5f / knee, k2 = 0.5f / (1.0f - knee), top = 0.5f / (inc * (1.0f + 3.0f * d)), f = 1.0f + 6.0f * c, ga, gb;
        int w = clampi((int)at, 0, GWAVES - 2), m = 0, n;
        const int16_t *ta, *tb;
        while (m < 7 && (float)(128 >> m) > top) m++;
        t = at - (float)w; n = GW_N[m]; ta = gd_wave(w) + GW_AT[m]; tb = gd_wave(w + 1) + GW_AT[m];
        ga = gd.have >> w & 1u ? gd.norm[w] * (1.0f - t) : 0.0f; gb = gd.have >> (w + 1) & 1u ? gd.norm[w + 1] * t : 0.0f;
        for (i = 0; i < 2 * GB; i++) {
            float e = p < knee ? p * k1 : 0.5f + (p - knee) * k2, y = ga * gd_read(ta, n, e) + gb * gd_read(tb, n, e);
            if (q > 0.0f) y = (float)(int)(y * q + (y < 0.0f ? -0.5f : 0.5f)) * rq;
            if (c > 0.001f) { y = y * f * 0.25f + 0.25f; y -= fm_floorf(y); y = 4.0f * fm_fabsf(y - 0.5f) - 1.0f; }
            x[i] = 0.25f * y;
            p += inc; if (p >= 1.0f) p -= 1.0f;
        }
        v->ph[0] = p;
    } else if (gs.mach == GM_PLUCK) {
        float ex[GB], y[GB], z[GB], f = inc * GOS, was = v->was;
        if (!v->plucked) { for (i = 0; i < 2 * GB; i++) x[i] = 0.0f; return; }
        for (i = 0; i < GB; i++) ex[i] = 0.0f;
        if (v->exc > 0.0f) {             /* a period of noise, as bright as BRIGHT */
            float g = 1.0f - fm_expf(-(FM_TWO_PI * 300.0f / SR) * fm_exp2f(5.5f * b)), h = 0.75f * (0.6f + 0.6f * b);
            for (i = 0; i < GB && v->exc > 0.0f; i++) { v->exlp += (rng_bi(&v->rng) - v->exlp) * g; ex[i] = v->exlp * h; v->exc -= 2.0f * inc; }
        }
        if (!(v->look++ & 1)) v->loopd = g_loopd(v, f);
        g_string(v, gline(vi, 0), 0, f, ex, y);
        if (d > 0.001f) { float g = 1.0f - 0.4f * d, h = 0.7f * d; g_string(v, gline(vi, 1), 1, f * fm_exp2f((3.0f + 12.0f * d) * (1.0f / 1200.0f)), ex, z); for (i = 0; i < GB; i++) y[i] = y[i] * g + z[i] * h; }
        v->w = (v->w + GB) % GLINE;
        for (i = 0; i < GB; i++) { float o = 5.4f * y[i]; x[2 * i] = 0.5f * (was + o); x[2 * i + 1] = o; was = o; }
        v->was = was;
    } else {
        float nz[2 * GB], tau = 0.005f + 0.2f * b * b, chirp = 3.0f * a, pm = inc / hz((float)v->note), ek = fm_expf(-1.0f / (tau * GOS));
        for (i = 0; i < 2 * GB; i++) x[i] = 0.0f;
        if (v->gate && d > 0.001f && rng_uni(&v->rng) < d * d * 40.0f * (float)GB / SR) { float s = 7.0f * rng_bi(&v->rng); g_drop(v, s, 0.3f + 0.5f * rng_uni(&v->rng)); }
        if (c > 0.001f) for (i = 0; i < 2 * GB; i++) nz[i] = 1.5f * c * rng_bi(&v->rng);
        for (k = 0; k < GDROPS; k++) {
            gdrop_t *o = &v->d[k];
            float e, q, dt;
            if (!o->on) continue;
            e = o->env; q = o->ph; dt = fm_minf(o->f * fm_exp2f(chirp * (1.0f - e)) * pm, 0.45f);
            if (c > 0.001f) gsvf_set(&o->bp, clampf(dt * GOS, 40.0f, 0.4f * GOS), 0.125f);
            e *= 0.72f * o->a;
            if (c > 0.001f) {
                gsvf_t bp = o->bp;
                for (i = 0; i < 2 * GB; i++) { q += dt; if (q >= 1.0f) q -= 1.0f; x[i] += e * (fm_sin_turns(q) + gsvf_bp(&bp, nz[i])); e *= ek; }
                o->bp.s1 = bp.s1; o->bp.s2 = bp.s2;
            } else for (i = 0; i < 2 * GB; i++) { q += dt; if (q >= 1.0f) q -= 1.0f; x[i] += e * fm_sin_turns(q); e *= ek; }
            e /= 0.72f * o->a;
            o->env = e; o->ph = q;
            if (e < 1e-4f) o->on = 0;
        }
    }
}
static void gloss_half(int hh)
{
    int vi, b, i, k;
    for (k = 0; k < 2; k++) for (i = 0; i < 2 * CH; i++) gx[hh][k][i] = 0.0f;
    for (vi = 0; vi < GLOSS_VOICES; vi++) {
        gv_t *v = &gv[vi];
        float g = 1.0f, dg = 0.0f;
        if (!(half[hh] >> vi & 1u)) continue;
        if (drop[vi]) { g = (float)drop[vi] * (1.0f / DROP); dg = -(1.0f / DROP) / (float)CH; if (--drop[vi] == 0) v->active = 0; }
        for (b = 0; b < CH / GB; b++) {
            float x[2 * GB], xr[2 * GB], *L = gx[hh][0] + 2 * GB * b, *R = gx[hh][1] + 2 * GB * b, loud = (1.0f - P[GS_VEL_AMP] * 0.01f * (1.0f - v->vel)) * gs.la[b], rest = v->rest, last = v->last, fc;
            int st = gs.mach == GM_SUPER;
            v->pitch += (v->target - v->pitch) * gs.gk;
            v->inc = fm_minf(hz(clampf(v->pitch + P[GS_TUNE] + vm.bend * P[GS_BEND_RANGE] + P[GS_PITCH_ENV] * v->penv + gs.lp[b] + vm.lfo + vm.sl[vi], -24.0f, 150.0f)) * (1.0f / GOS), 0.45f);
            v->a_ = clampf(P[GS_CTL_A] * 0.01f + gs.lab[b][0], 0.0f, 1.0f); v->b_ = clampf(P[GS_CTL_B] * 0.01f + gs.lab[b][1], 0.0f, 1.0f);
            gloss_machine(v, vi, x, xr);
            if (gs.ft < 3) {
                fc = fm_exp2f(clampf(gs.cut + P[GS_FILTER_ENV] * 0.07f * v->fenv + P[GS_KEY_TRACK] * 0.01f * (v->pitch - 60.0f) * (1.0f / 12.0f) + gs.lc[b], 4.32f, 15.27f));
                gsvf_set(&v->fl, fc, gs.res);
                gsvf_run(&v->fl, gs.ft, x, 2 * GB);
                if (st) { v->fr.g1 = v->fl.g1; v->fr.g2 = v->fl.g2; v->fr.g3 = v->fl.g3; v->fr.k = v->fl.k; gsvf_run(&v->fr, gs.ft, xr, 2 * GB); }
            }
            v->penv *= gs.pk; v->fenv *= gs.fk;
            for (i = 0; i < GB; i++) {
                float e = env_next(&v->amp, &gs.e) * loud * g;
                g += dg;
                last = x[2 * i + 1] * e + rest;
                L[2 * i] += x[2 * i] * e + rest; L[2 * i + 1] += last;
                if (st) { R[2 * i] += xr[2 * i] * e; R[2 * i + 1] += xr[2 * i + 1] * e; } else { R[2 * i] += x[2 * i] * e + rest; R[2 * i + 1] += last; }
                rest *= 0.95f;
            }
            v->rest = fm_fabsf(rest) < 1e-6f ? 0.0f : rest; v->last = last;
        }
        if (v->amp.st == A_IDLE) v->active = 0;
        if (!v->active) { v->last = v->rest = 0.0f; v->amp.st = A_IDLE; v->amp.v = 0.0f; vm.v[vi].active = 0; }
    }
}
static void gloss_render(float *L, float *R)
{
    static int tail;                     /* chunks since the last voice */
    int i, j, b, c, act = 0, sh = (int)P[GS_LFO_SHAPE], to = (int)P[GS_LFO_DEST];
    uint32_t m = 0u;
    float *o[2] = {L, R}, wd = 0.45f * 0.01f * P[GS_WIDTH], ld = P[GS_LFO_DEPTH] * 0.01f, out[2][CH], d1, d2;
    for (b = 0; b < CH / GB; b++) {
        float l, p;
        gs.lph += P[GS_LFO_RATE] * ((float)GB / SR);
        if (gs.lph >= 1.0f) { gs.lph -= fm_floorf(gs.lph); gs.lheld = rng_bi(&gs.rng); }
        p = gs.lph;
        l = ld * (sh == 1 ? 1.0f - 4.0f * fm_fabsf(p - 0.5f) : sh == 2 ? p < 0.5f ? 1.0f : -1.0f : sh == 3 ? 2.0f * p - 1.0f : sh == 4 ? gs.lheld : fm_sin_turns(p));
        gs.lp[b] = to == 0 ? 12.0f * l : 0.0f; gs.lc[b] = to == 1 ? 4.0f * l : 0.0f;
        gs.lab[b][0] = to == 2 ? 0.5f * l : 0.0f; gs.lab[b][1] = to == 3 ? 0.5f * l : 0.0f;
        gs.la[b] = to == 4 ? 1.0f - 0.5f * ld + 0.5f * l : 1.0f;
    }
    for (i = 0; i < GLOSS_VOICES; i++) if (gv[i].active) { m |= 1u << i; act++; }
    gd_make(act ? 1 : 4);
    if (seen()) { dsp_view.voices = act; dsp_view.clev[0] = gv[newest % GLOSS_VOICES].active ? gv[newest % GLOSS_VOICES].penv : 0.0f; dsp_view.clev[1] = gv[newest % GLOSS_VOICES].amp.v; }
    tail = act ? 0 : tail + 1;
    if (tail > 40) { gs.seeing = 0; return; }
    if (seen()) { halves(m); both(gloss_half); }
    else { half[0] = m & 1u; half[1] = 0u; gloss_half(0); }     /* (the second track's one voice, here: the synth's halves are back) */
    if (!m) for (c = 0; c < 2; c++) for (i = 0; i < 2 * CH; i++) gx[0][c][i] = 0.0f;
    for (c = 0; c < 2; c++) {            /* over all: drive, at the higher rate, down to SR, bits and rate */
        float x[2 * CH + 22], *q = x + 22, *a = gx[0][c], *z = gx[1][c], k = gs.dg, n = gs.dn, ph = gs.cr[c][0], held = gs.cr[c][1];
        for (i = 0; i < 22; i++) x[i] = gs.h[c][i];
        if (half[1]) for (i = 0; i < 2 * CH; i++) q[i] = a[i] + z[i]; else for (i = 0; i < 2 * CH; i++) q[i] = a[i];
        if (k > 0.0f) {
            if (gs.dt == 0) for (i = 0; i < 2 * CH; i++) q[i] = n * tanh_q(k * q[i]);
            else if (gs.dt == 1) for (i = 0; i < 2 * CH; i++) q[i] = n * clampf(k * q[i], -1.0f, 1.0f);
            else for (i = 0; i < 2 * CH; i++) { float t = k * q[i] * (1.2f / FM_TWO_PI); q[i] = n * fm_sin_turns(t - fm_floorf(t)); }
        }
        for (i = 0; i < CH; i++) {
            const float *t = x + 2 * i;
            float y = 0.5f * t[11];
            for (j = 0; j < 6; j++) y += AHB[j] * (t[2 * j] + t[22 - 2 * j]);
            ph += gs.ratio;
            if (ph >= 1.0f) { ph -= 1.0f; held = gs.q > 0.0f ? (float)(int)(y * gs.q + (y < 0.0f ? -0.5f : 0.5f)) / gs.q : y; }
            out[c][i] = held;
        }
        for (i = 0; i < 22; i++) gs.h[c][i] = x[2 * CH + i];
        gs.cr[c][0] = ph; gs.cr[c][1] = held;
    }
    gs.wph += 0.13f * (float)CH / SR; if (gs.wph >= 1.0f) gs.wph -= 1.0f;    /* WIDTH: the middle, late by two moving times, to the sides */
    d1 = (0.007f + 0.0015f * fm_sin_turns(gs.wph)) * SR;
    { float t = 1.3f * gs.wph + 0.25f; d2 = (0.011f + 0.0015f * fm_sin_turns(t - fm_floorf(t))) * SR; }
    {
        static float w1, w2;             /* (straight from where they were a chunk ago) */
        float s1, s2;
        if (w1 == 0.0f || fm_fabsf(w2 - d2) > 20.0f) { w1 = d1; w2 = d2; }
        s1 = (d1 - w1) * (1.0f / CH); s2 = (d2 - w2) * (1.0f / CH);
        for (i = 0; i < CH; i++) {
            float mid = 0.5f * (out[0][i] + out[1][i]), s = 0.0f;
            gsw[gs.w] = mid;
            if (wd > 0.0f) {
                int a = (int)w1, z = (int)w2;
                float fa = w1 - (float)a, fz = w2 - (float)z;
                s = wd * (gsw[(gs.w - a + 640) % 640] * (1.0f - fa) + gsw[(gs.w - a + 639) % 640] * fa - gsw[(gs.w - z + 640) % 640] * (1.0f - fz) - gsw[(gs.w - z + 639) % 640] * fz);
            }
            w1 += s1; w2 += s2;
            if (++gs.w == 640) gs.w = 0;
            out[0][i] += s; out[1][i] -= s;
            if (gs.seeing) {
                while (gs.seen < ZIP_WAVE && gs.see >= (float)gs.seen) dsp_view.zw[gs.seen++] = mid;
                gs.see += gv[newest % GLOSS_VOICES].inc * (float)ZIP_WAVE;
                if (gs.seen >= ZIP_WAVE) { gs.seeing = 0; dsp_view.zgrab++; }
            }
        }
    }
    if (!seen()) gs.seeing = 0;
    else if (!gs.seeing && act && gs.mach != GM_CHIP ? gv[newest % GLOSS_VOICES].ph[0] < 0.2f || gs.mach >= GM_PLUCK : act && !gs.seeing) { gs.seeing = 1; gs.seen = 0; gs.see = 0.0f; }
    for (c = 0; c < 2; c++) for (i = 0; i < CH; i++) { float y = out[c][i] - gs.dx[c] + 0.998576f * gs.dy[c]; gs.dx[c] = out[c][i]; gs.dy[c] = y; o[c][i] += y; }
    if (!(fm_fabsf(gs.dy[0]) + fm_fabsf(gs.dy[1]) < 1e4f)) { gloss_quiet(); for (i = 0; i < GLOSS_VOICES; i++) vm.v[i].active = 0; for (i = 0; i < CH; i++) L[i] = R[i] = 0.0f; }
}
