/* pump on the FM-1: the effects, after the engine and before the limiter. Copyright (c) 2026 wake. Part of dsp.c.
 * DRIVE, CRUSH, RING, FLANGE and WARBLE (a tape's wow and flutter) at SR; the delay and the reverb at SR / 2, where their sound is dark
 * anyway, in 16-bit lines: 75 KB of memory in all, and a few per cent of the processor. */
#pragma once
#define FXD 12096                        /* the delay's line: 0.55 s a side */
#define FX_LONG ((float)(FXD - 146) * 2.0f / SR)         /* the longest echo; longer ones are halved */
#define FXR 6600                         /* the reverb's: FX_LINE's sum and one each */
#define FXW 512                          /* WARBLE's */
static int16_t fxd[2][FXD] POOL, fxr[FXR] POOL;
static uint8_t fx_lent;                  /* the delay's line is a punch-in's (punch.h): no echoes until it is given back, empty */
volatile float dsp_fx[FX_NP] = FX_DEFAULTS;
static const float FX_BEATS[9] = {0.125f, 1.0f / 6.0f, 0.25f, 1.0f / 3.0f, 0.5f, 0.75f, 2.0f / 3.0f, 1.0f, 1.5f};
static const int FX_LINE[8] = {1801, 1523, 1327, 1031, 379, 277, 142, 107};      /* four lines, four allpasses */
#define FXF 512                          /* the flanger's, 11.6 ms */
static int16_t fxf[2][FXF];
static float fxw[2][FXW], fxh[4];        /* fxh: a half-band filter's odd taps, 1 3 5 7 from the middle */
static struct {
    int wet, still;                      /* still: chunks since the lines last sounded */
    uint32_t wd, wr, ww;
    float ddly, mix, rmix, wow, drv, crush, hold[2], hn, lp[2], hp[2], damp[4], size, ph1, ph2, rhp;
    float ring, rph, rinc, fla, fph, fdl[2], ffb[2];
    uint32_t wf;
    float hi[2][14], ho[2][14];          /* the half-band filters' pasts, down and up */
} fx;

static void fx_init(void)
{
    int k;
    float s = 0.0f;
    for (k = 0; k < 4; k++) {
        float n = (float)(2 * k + 1), c = fm_cosf(FM_PI * n / 16.0f);
        fxh[k] = fm_sinf(0.5f * FM_PI * n) / (FM_PI * n) * c * c;
        s += 2.0f * fxh[k];
    }
    for (k = 0; k < 4; k++) fxh[k] *= 0.5f / s;
}
static void fx_clear(void)
{
    int i;
    for (i = 0; i < FXD; i++) fxd[0][i] = fxd[1][i] = 0;
    for (i = 0; i < FXR; i++) fxr[i] = 0;
    for (i = 0; i < 2; i++) fx.lp[i] = fx.hp[i] = fx.hold[i] = 0.0f;
    for (i = 0; i < 14; i++) fx.hi[0][i] = fx.hi[1][i] = fx.ho[0][i] = fx.ho[1][i] = 0.0f;
    for (i = 0; i < FXW; i++) fxw[0][i] = fxw[1][i] = 0.0f;
    for (i = 0; i < FXF; i++) fxf[0][i] = fxf[1][i] = 0;
    fx.ffb[0] = fx.ffb[1] = 0.0f;
    fx.hn = 0.0f;
    for (i = 0; i < 4; i++) fx.damp[i] = 0.0f;
    fx.rhp = 0.0f;
}
static inline float fx_soft(float x)     /* +-1.9 at most, straight up to about 1 */
{
    float a = fm_fabsf(x);
    if (a <= 1.0f) return x;
    a = 1.9f - 0.81f / (a - 0.1f);
    return x < 0.0f ? -a : a;
}
static inline int fx_flat(void) { return fxp[FX_MIX] <= 0.0f && fxp[FX_VERB] <= 0.0f; }
static int two_cap(int e);
/* fewer voices for the heavy engines while the second track plays, or while the delay or the reverb runs, or may at any step of the pattern; those over it let go */
static void fx_limit(int fresh)          /* fresh: the voices are still another engine's, and about to be cleared */
{
    int i, cap = fx_flat() && !fx.wet && !lk.wet ? 8 : eng == ENG_COIL ? 3 : eng == ENG_MODAL ? 5 : 8, two = two_cap(eng);
    if (two < cap) cap = two; else if (two < 8 && cap == 3) cap = 2;         /* (COIL beside both) */
    if (!fresh && cap < fx_cap && vm.mode == M_POLY)
        for (i = cap; i < vm.n && i < NV[eng]; i++) if (vm.v[i].active && (vm.v[i].held || vm.v[i].sus)) { vm.v[i].held = vm.v[i].sus = 0; voice_cmd(V_RELEASE, i, vm.v[i].note, 0.0f); }
    fx_cap = cap;
}
static HOT void fx_wet(float *L, float *R)   /* a chunk through the delay and the reverb */
{
    float x[2][CH / 2], w[2][CH / 2], tm, fb = fxp[FX_FEEDBACK] * 0.0105f, tone = fxp[FX_TONE] * 0.01f, pp = fxp[FX_PING] * 0.01f, beat, cl, ch, dg;
    float g[4], dc = 1.0f - 0.0075f * fxp[FX_DAMP], t60 = 0.25f * fm_exp2f(0.055f * fxp[FX_DECAY]), size = 0.25f + 0.0075f * fxp[FX_SIZE], in[CH + 14], loud = 0.0f;
    int i, c, k, at[8], len[8];
    for (c = 0; c < 2; c++) {            /* down to SR / 2 */
        const float *s = c ? R : L;
        for (i = 0; i < 14; i++) in[i] = fx.hi[c][i];
        for (i = 0; i < CH; i++) in[14 + i] = s[i];
        for (i = 0; i < CH / 2; i++) {
            const float *q = in + 2 * i + 8;                 /* the middle tap */
            x[c][i] = fx_soft(0.5f * q[0] + fxh[0] * (q[-1] + q[1]) + fxh[1] * (q[-3] + q[3]) + fxh[2] * (q[-5] + q[5]) + fxh[3] * (q[-7] + q[7]));
        }
        for (i = 0; i < 14; i++) fx.hi[c][i] = in[CH + i];
    }
    beat = FX_BEATS[clampi((int)fxp[FX_TIME], 0, 8)] * 60.0f / bpm;
    while (beat > FX_LONG) beat *= 0.5f;
    tm = beat * 0.5f * SR;
    if (fx.ddly < 1.0f) fx.ddly = tm;
    dg = (tm - fx.ddly) * 0.004f;                            /* turned: it slides there like a tape */
    fx.mix += (fxp[FX_MIX] * 0.01f - fx.mix) * 0.3f;
    fx.rmix += (fxp[FX_VERB] * 0.01f - fx.rmix) * 0.3f;
    fx.size += (size - fx.size) * 0.002f;
    cl = 1.0f - fm_expf(-FM_TWO_PI * 500.0f * fm_exp2f(4.4f * tone) / (0.5f * SR)); ch = 0.0336f;      /* 0.5..10 kHz; 120 Hz (80 up to r75) */
    for (k = 0; k < 8; k++) {
        len[k] = (int)((float)FX_LINE[k] * (k < 4 ? fx.size : 1.0f));
        for (at[k] = 0, i = 0; i < k; i++) at[k] += FX_LINE[i] + 1;
        if (k < 4) g[k] = fm_exp2f(-9.96578428f * (float)len[k] / (0.5f * SR) / t60);
    }
    for (i = 0; i < CH / 2; i++) {
        float d[2], a, b, m, o[4], sum, q;
        int32_t di;
        fx.ddly += dg * (2.0f / CH);
        di = (int32_t)fx.ddly; q = fx.ddly - (float)di;
        di = (int32_t)fx.wd - di; if (di < 0) di += FXD;
        for (c = 0; c < 2; c++) {
            float y = (float)fxd[c][di], z = (float)fxd[c][di ? di - 1 : FXD - 1];
            y = fx_lent ? 0.0f : (y + (z - y) * q) * (1.0f / 16384.0f);
            fx.lp[c] += (y - fx.lp[c]) * cl;
            fx.hp[c] += (fx.lp[c] - fx.hp[c]) * ch;
            d[c] = fx.lp[c] - fx.hp[c];
        }
        /* DELAY and REVERB are how much goes in, so what is in there rings on when they are turned down (or a step's lock ends).
         * PING-PONG: into the left alone, and each side's echo back into the other */
        m = 0.5f * (x[0][i] + x[1][i]);
        a = (x[0][i] + (m - x[0][i]) * pp) * fx.mix + fb * (d[0] + (d[1] - d[0]) * pp);
        b = x[1][i] * (1.0f - pp) * fx.mix + fb * (d[1] + (d[0] - d[1]) * pp);
        if (!fx_lent) { fxd[0][fx.wd] = (int16_t)(fx_soft(a) * 16384.0f); fxd[1][fx.wd] = (int16_t)(fx_soft(b) * 16384.0f); }
        if (++fx.wd >= FXD) fx.wd = 0;
        w[0][i] = d[0]; w[1][i] = d[1];
        /* the reverb: four allpasses into four crossed lines. What goes in has its lows taken off (r76: 180 Hz, 6 dB an octave):
         * a room that rings on under the kick and the bass is where the mud comes from */
        m = 0.45f * (m + 0.5f * (d[0] + d[1])) * fx.rmix;
        fx.rhp += (m - fx.rhp) * 0.05f; m -= fx.rhp;
        for (k = 4; k < 8; k++) {
            int16_t *l = fxr + at[k];
            uint32_t p = fx.wr % (uint32_t)len[k];
            float y = (float)l[p] * (1.0f / 16384.0f), v = m - 0.62f * y;
            l[p] = (int16_t)(fm_clampf(v, -1.99f, 1.99f) * 16384.0f);
            m = y + 0.62f * v;
        }
        for (sum = 0.0f, k = 0; k < 4; k++) {
            float y = (float)fxr[at[k] + (int)(fx.wr % (uint32_t)len[k])] * (1.0f / 16384.0f) * g[k];
            fx.damp[k] += (y - fx.damp[k]) * dc;
            sum += o[k] = fx.damp[k];
        }
        for (k = 0; k < 4; k++) fxr[at[k] + (int)(fx.wr % (uint32_t)len[k])] = (int16_t)(fx_soft(m + o[k] - 0.5f * sum) * 16384.0f);
        fx.wr++;
        loud = fm_maxf(loud, fm_maxf(fm_fabsf(d[0]) + fm_fabsf(d[1]), fm_fabsf(sum)));
        w[0][i] += (o[0] - o[2] + 0.6f * o[1]) * 1.5f;
        w[1][i] += (o[1] - o[3] + 0.6f * o[0]) * 1.5f;
    }
    if (loud > 2e-4f || !fx_flat()) fx.still = 0; else fx.still++;
    for (c = 0; c < 2; c++) {            /* and up again */
        float *o = c ? R : L, dry = 1.0f - 0.35f * fx.mix * fx.mix - 0.35f * fx.rmix * fx.rmix;
        for (i = 0; i < 7; i++) in[i] = fx.ho[c][i];
        for (i = 0; i < CH / 2; i++) in[7 + i] = w[c][i];
        for (i = 0; i < CH / 2; i++) {
            const float *q = in + i;
            o[2 * i] = o[2 * i] * dry + 2.0f * (fxh[0] * (q[3] + q[4]) + fxh[1] * (q[2] + q[5]) + fxh[2] * (q[1] + q[6]) + fxh[3] * (q[0] + q[7]));
            o[2 * i + 1] = o[2 * i + 1] * dry + q[4];
        }
        for (i = 0; i < 7; i++) fx.ho[c][i] = in[CH / 2 + i];
    }
}
static void fx_run(float *L, float *R)   /* a chunk */
{
    float t;
    int i, c;
    t = fxp[FX_DRIVE] * 0.01f; fx.drv += (t - fx.drv) * 0.05f;
    if (fx.drv > 1e-3f) {
        float k = 1.0f + 14.0f * fx.drv * fx.drv, in = fm_minf(1.0f, 12.0f * fx.drv), out = 1.0f / fm_powf(k, 0.62f);
        for (i = 0; i < CH; i++) { L[i] += (tanh_q(L[i] * k) * out - L[i]) * in; R[i] += (tanh_q(R[i] * k) * out - R[i]) * in; }
    }
    t = fxp[FX_CRUSH] * 0.01f;
    if (t > 0.0f) {                      /* fewer samples and fewer bits */
        float step = 1.0f + 23.0f * t * t, q = fm_exp2f(14.0f - 10.5f * t), iq = 1.0f / q;
        for (i = 0; i < CH; i++) {
            fx.hn += 1.0f;
            if (fx.hn >= step) { fx.hn -= step; if (fx.hn > step) fx.hn = 0.0f; fx.hold[0] = fm_floorf(L[i] * q + 0.5f) * iq; fx.hold[1] = fm_floorf(R[i] * q + 0.5f) * iq; }
            L[i] = fx.hold[0]; R[i] = fx.hold[1];
        }
    }
    t = fxp[FX_RING] * 0.01f;
    if (t > 0.0f || fx.ring > 1e-3f) {   /* times a sine: under some 20 Hz a tremolo */
        float s, cs, e, m = fx.ring, dm;
        fx.ring += (t - fx.ring) * 0.15f; dm = (fx.ring - m) * (1.0f / CH);
        t = fxp[FX_RFREQ] * (1.0f / SR);
        fx.rinc += fx.rinc > 0.0f ? (t - fx.rinc) * 0.3f : t;
        s = fm_sin_turns(fx.rph); cs = fm_sin_turns(fx.rph + 0.25f - 0.5f * fx.rinc); e = 2.0f * fm_sin_turns(0.5f * fx.rinc);
        for (i = 0; i < CH; i++) {       /* (as WOB's partials: round a circle) */
            float g;
            m += dm; g = 1.0f - m + m * 1.3f * s;
            L[i] *= g; R[i] *= g;
            cs -= e * s; s += e * cs;
        }
        fx.rph += fx.rinc * CH; fx.rph -= fm_floorf(fx.rph);
    } else fx.ring = fx.rinc = 0.0f;
    t = fxp[FX_FLANGE] * 0.01f;
    if (t > 0.0f || fx.fla > 1e-3f) {    /* a second or two of a jet: 0.4 .. 5 ms, the right side a quarter turn behind */
        float a = fx.fla, da, d[2], dd[2];
        fx.fla += (t - fx.fla) * 0.1f; da = (fx.fla - a) * (1.0f / CH);
        fx.fph += fxp[FX_FRATE] * (CH / SR); fx.fph -= fm_floorf(fx.fph);
        for (c = 0; c < 2; c++) {
            float p = fx.fph - 0.25f * (float)c, to;
            p -= fm_floorf(p); p = p < 0.5f ? 2.0f * p : 2.0f - 2.0f * p;
            to = 18.0f + 203.0f * p * p;
            if (fx.fdl[c] < 1.0f) fx.fdl[c] = to;
            d[c] = fx.fdl[c]; dd[c] = (to - fx.fdl[c]) * (1.0f / CH); fx.fdl[c] = to;
        }
        for (i = 0; i < CH; i++) {
            float mix, fb;
            float g;
            a += da; mix = 0.75f * fm_minf(1.0f, 2.0f * a); fb = 0.82f * a; g = 1.0f - 0.35f * a;
            for (c = 0; c < 2; c++) {
                float *o = (c ? R : L) + i, y, z, f;
                uint32_t n;
                d[c] += dd[c]; n = (uint32_t)d[c]; f = d[c] - (float)n;
                fxf[c][fx.wf & (FXF - 1)] = (int16_t)(fx_soft(*o + fb * fx.ffb[c]) * 16384.0f);
                y = (float)fxf[c][(fx.wf - n) & (FXF - 1)]; z = (float)fxf[c][(fx.wf - n - 1u) & (FXF - 1)];
                y = (y + (z - y) * f) * (1.0f / 16384.0f);
                fx.ffb[c] = y;
                *o = (*o * (1.0f - 0.3f * mix) + y * mix) * g;
            }
            fx.wf++;
        }
    } else if (fx.fdl[0] > 0.0f) {       /* off: and empty, or its next time would begin with what played now */
        fx.fla = fx.fdl[0] = fx.fdl[1] = fx.ffb[0] = fx.ffb[1] = 0.0f;
        for (i = 0; i < FXF; i++) fxf[0][i] = fxf[1][i] = 0;
    }
    t = fxp[FX_WARBLE] * 0.01f;
    if (t > 0.0f || fx.wow > 1e-4f) {    /* a short delay that wanders: none at 0, so it comes and goes without a click */
        float was = fx.wow, m0, m1;
        fx.wow += (t * t - fx.wow) * 0.01f;
        m0 = 1.0f + 0.62f * fm_sin_turns(fx.ph1) + 0.10f * fm_sin_turns(fx.ph2);
        fx.ph1 += 0.55f * CH / SR; if (fx.ph1 >= 1.0f) fx.ph1 -= 1.0f;
        fx.ph2 += 6.7f * CH / SR; if (fx.ph2 >= 1.0f) fx.ph2 -= 1.0f;
        m1 = 1.0f + 0.62f * fm_sin_turns(fx.ph1) + 0.10f * fm_sin_turns(fx.ph2);
        m0 *= was * 280.0f; m1 *= fx.wow * 280.0f;
        for (i = 0; i < CH; i++) {
            float d = m0 + (m1 - m0) * (float)(i + 1) * (1.0f / CH), f;
            uint32_t w = fx.ww + (uint32_t)i, di = (uint32_t)d;
            f = d - (float)di;
            fxw[0][w & (FXW - 1)] = L[i]; fxw[1][w & (FXW - 1)] = R[i];
            for (c = 0; c < 2; c++) {
                float a = fxw[c][(w - di) & (FXW - 1)], b = fxw[c][(w - di - 1u) & (FXW - 1)];
                (c ? R : L)[i] = a + (b - a) * f;
            }
        }
        fx.ww += CH;
    }
    if (!fx.wet && !fx_flat()) { fx.wet = 1; fx.still = 0; fx.mix = fx.rmix = 0.0f; fx.ddly = 0.0f; fx.size = 0.25f + 0.0075f * fxp[FX_SIZE]; }
    if (fx.wet) {
        PLAT_FAR(fx_wet)(L, R);
        if (fx.still > SR / CH) {        /* a second of nothing: off until it is wanted, and empty (a smaller SIZE leaves some of it unread) */
            fx.wet = 0;
            if (!fx_lent) for (i = 0; i < FXD; i++) fxd[0][i] = fxd[1][i] = 0;
            for (i = 0; i < FXR; i++) fxr[i] = 0;
        }
    }
    dsp_view.fx = fx.wet || !fx_flat() || fxp[FX_DRIVE] > 0.0f || fxp[FX_CRUSH] > 0.0f || fxp[FX_WARBLE] > 0.0f || fxp[FX_RING] > 0.0f || fxp[FX_FLANGE] > 0.0f;
}
