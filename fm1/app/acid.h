/* pump on the FM-1: ACID, pump ACID's voice (AcidEngine.hpp) in single precision. Copyright (c) 2026 wake. Part of dsp.c.
 * One voice at twice the rate: a saw or a square into one of five filters. Overlapping notes slide, and a note as hard as
 * ACC VEL or harder is an accent: it decays faster, is louder, and charges a capacitor that opens the filter further with
 * every accent after it. The oscillators' corners are rounded (PolyBLEP) where the plugin reads tables; its sequencer is left
 * out: this one has its own, and an ACID generator. */
#pragma once
#include "acid_table.h"
enum { AM_ACID, AM_SOLO, AM_POCKET, AM_STATION, AM_SCREAM };
#define ACTL 8                           /* samples between looks at the envelopes, as in the plugin */
#define ASR (2.0f * SR)
static const float AHB[6] = {-0.000251775535f, 0.00205552570f, -0.00904105710f, 0.0288355355f, -0.0803209523f, 0.308721951f};      /* the half-band's odd taps, the outermost first */
typedef struct acid {
    env_t e;
    adsr_t a, f;
    lad_t lad;
    rng_t rng;
    int note, gate, acc, charge, vst, model, at;
    float y[4], hs, s1, s2, sp, b, k, out, a1, a2, a3;                              /* the filters: the diode ladder's, the two-pole ones' */
    float ph, ph2, ph3, phs, inc, inc2, inc3, pw, sqlp;
    float pitch, target, meg, megk, atk, cap, veg, amp, ampacc, cut, lph, lheld;
    float res, glide, up, down, capr, lpitch, mdec, mdeca, drv, dc0, dout, dx, dy, comp, inv;
    float h[22], see;
    int seen, seeing;
} acid_t;
static acid_t ac1;                       /* tr1's */
#define ac (*TK.acid)

static inline float blep(float t, float dt, float rdt)
{
    if (t < dt) { t *= rdt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) * rdt; return t * t + t + t + 1.0f; }
    return 0.0f;
}
static inline float ac_saw(float p, float dt, float rdt) { return 1.0f - 2.0f * p + blep(p, dt, rdt); }     /* falling, as the original's */
static inline float ac_pulse(float p, float w, float dt, float rdt)
{
    float q = p - w;
    if (q < 0.0f) q += 1.0f;
    return (p < w ? 1.0f : -1.0f) + blep(p, dt, rdt) - blep(q, dt, rdt);
}
static float ac_coef(float s) { return fm_expf(-6.90775528f / fm_maxf(1.0f, s * SR * (1.0f / ACTL))); }      /* -60 dB in s */
static void acid_quiet(void)
{
    int i;
    for (i = 0; i < 4; i++) ac.y[i] = ac.lad.s[i] = 0.0f;
    for (i = 0; i < 22; i++) ac.h[i] = 0.0f;
    ac.hs = ac.s1 = ac.s2 = ac.sp = ac.sqlp = ac.ph = ac.ph2 = ac.ph3 = ac.phs = ac.dx = ac.dy = 0.0f;
    ac.gate = ac.vst = ac.charge = 0; ac.veg = ac.meg = ac.cap = ac.amp = 0.0f;
    ac.a.st = ac.f.st = A_IDLE; ac.a.v = ac.f.v = 0.0f;
}
static void acid_apply(int fresh)
{
    float r = P[AC_RES] * 0.01f, a = P[AC_ACCENT] * 0.01f, d = P[AC_DRIVE] * 0.01f, n = SR * (1.0f / ACTL);
    ac.model = clampi((int)P[AC_MODEL], 0, 4);
    env_set(&ac.e, P[AC_ATTACK] * 0.001f, P[AC_DECAY] * 0.001f, P[AC_SUSTAIN] * 0.01f, P[AC_RELEASE] * 0.001f);
    ac.res = ac.model == AM_ACID ? 0.985f * (1.0f - fm_expf(-3.0f * r)) * 1.05239573f     /* a log pot: most of the squelch in the upper half */
           : ac.model == AM_POCKET ? 2.0f - 1.9f * r
           : ac.model == AM_SCREAM ? 2.0f * (1.0f - r) * fm_sqrtf(1.0f - r) - 0.15f * r     /* below 0 near the top: it oscillates, the diodes hold it */
           : 5.2f * r * (ac.model == AM_SOLO ? 0.98f : 0.95f);
    ac.glide = 1.0f - fm_expf(-3.0f / fm_maxf(1.0f, P[AC_SLIDE] * 0.001f * n));
    ac.mdec = ac_coef(P[AC_DECAY] * 0.001f); ac.mdeca = ac_coef(fm_minf(P[AC_DECAY] * 0.001f, 0.2f));
    ac.up = 1.0f - fm_expf(-1.0f / ((0.006f + 0.03f * (1.0f - a)) * n)); ac.down = 1.0f - fm_expf(-1.0f / (0.32f * n));
    ac.lpitch = P[AC_LFO_PITCH] * P[AC_LFO_PITCH] * 0.0012f;
    ac.drv = 1.0f + 24.0f * d * d; if (seen()) dsp_view.ares = r;
    ac.dc0 = 0.148885034f; ac.dout = 1.2f / fm_sqrtf(ac.drv);
    vol_to = fm_db2lin(P[AC_VOLUME] - 2.5f);
    if (fresh) {
        acid_quiet();
        ac.pitch = ac.target = 36.0f;
        vm_setup(1, M_LEGATO);
    }
}
static void acid_cmd(int kind, int vi, int note, float vel)
{
    (void)vi;
    if (kind == V_RELEASE) { ac.gate = ac.charge = 0; env_gate(&ac.a, 0); env_gate(&ac.f, 0); if (ac.vst) ac.vst = 3; return; }
    if (kind == V_KILL) { acid_quiet(); return; }
    ac.note = note; ac.target = (float)note;
    if (vel >= 0.0f) ac.acc = vel * 127.0f + 0.5f >= P[AC_ACCENT_VEL];
    if (seen()) { dsp_view.aacc = ac.acc ? P[AC_ACCENT] * 0.01f : 0.0f; dsp_view.anotes++; }
    if (kind != V_GLIDE || !ac.gate) {
        ac.pitch = (float)note;
        ac.meg = 1.0f; ac.atk = 0.0f; ac.megk = ac.acc ? ac.mdeca : ac.mdec;
        env_gate(&ac.a, 1); env_gate(&ac.f, 1);
        ac.vst = 1; ac.charge = ac.acc;
    }
    ac.gate = 1;
}
static void acid_control(void)
{
    float lfo, semis, oct, f, w;
    int sh = (int)P[AC_LFO_SHAPE], i;
    ac.pitch += (ac.target - ac.pitch) * ac.glide;
    ac.lph += P[AC_LFO_RATE] * (ACTL / SR);
    if (ac.lph >= 1.0f) { ac.lph -= fm_floorf(ac.lph); ac.lheld = rng_bi(&ac.rng); }
    lfo = sh == 1 ? (ac.lph < 0.5f ? 1.0f : -1.0f) : sh == 2 ? 1.0f - 2.0f * ac.lph : sh == 3 ? ac.lheld : 1.0f - 4.0f * fm_fabsf(ac.lph - 0.5f);
    semis = ac.pitch + P[AC_TUNE] + vm.bend * P[AC_BEND_RANGE] + vm.lfo + vm.sl[0] + lfo * (ac.lpitch + vm.wheel * 0.5f);
    ac.inc = fm_minf(0.4f, hz(clampf(semis, -24.0f, 135.0f)) * (1.0f / ASR));
    f = fm_exp2f(P[AC_DETUNE] * (1.0f / 1200.0f));
    ac.inc2 = ac.inc * f; ac.inc3 = ac.inc / f;
    ac.pw = clampf(P[AC_PW] * 0.01f * (1.0f - P[AC_LFO_PW] * 0.009f * (0.5f + 0.5f * lfo)), 0.04f, 0.5f);
    oct = fm_log2f(P[AC_CUTOFF]) + P[AC_KEY_TRACK] * 0.01f * (ac.pitch - 48.0f) * (1.0f / 12.0f) + P[AC_LFO_CUTOFF] * 0.02f * lfo;
    if (ac.model == AM_ACID) {
        float env, src;
        ac.atk = fm_minf(1.0f, ac.atk + ACTL / (0.002f * SR));
        env = ac.meg * ac.atk; ac.meg *= ac.megk;
        src = ac.acc && ac.charge ? env : 0.0f;          /* the accents' capacitor: in quickly, out slowly */
        ac.cap += (src - ac.cap) * (src > ac.cap ? ac.up : ac.down);
        oct += P[AC_ENV_MOD] * 0.01f * (4.2f * env - 0.9f) + P[AC_ACCENT] * 0.026f * ac.cap;
        if (ac.vst == 1) { ac.veg += ACTL / (0.003f * SR); if (ac.veg >= 1.0f) { ac.veg = 1.0f; ac.vst = 2; } }
        else if (ac.vst == 2) ac.veg *= 0.999930230f;    /* 2.6 s */
        else if (ac.vst == 3) { ac.veg *= 0.970216f; if (ac.veg < 1e-5f) { ac.veg = 0.0f; ac.vst = 0; } }     /* 6 ms */
        ac.amp = ac.veg * (1.0f + (ac.acc ? P[AC_ACCENT] * 0.009f * (0.4f + 0.6f * ac.cap) : 0.0f));
    } else {
        ac.vst = ac.a.st == A_IDLE ? 0 : ac.gate ? 1 : 3;                /* (let go stays let go if MODEL turns to ACID) */
        oct += P[AC_ENV_MOD] * 0.06f * ac.f.v * (ac.acc ? 1.0f + 0.008f * P[AC_ACCENT] : 1.0f);
        ac.ampacc = ac.acc ? 1.0f + 0.007f * P[AC_ACCENT] : 1.0f;
    }
    ac.cut = clampf(fm_exp2f(oct), 20.0f, 0.45f * ASR);
    if (ac.model == AM_ACID) {           /* the stages load each other: where such a ladder resonates, and what makes it oscillate there, come from a table */
        w = (fm_log2f(clampf(ac.cut, 10.0f, 0.18f * ASR) * (FM_TWO_PI / ASR)) - ACID_LO) * (float)(ACID_N - 1) / (ACID_HI - ACID_LO);
        i = clampi((int)w, 0, ACID_N - 2); w = clampf(w - (float)i, 0.0f, 1.0f);
        ac.b = fm_exp2f(ACID_DIODE[i][0] + w * (ACID_DIODE[i + 1][0] - ACID_DIODE[i][0]));
        ac.k = ac.res * (ACID_DIODE[i][1] + w * (ACID_DIODE[i + 1][1] - ACID_DIODE[i][1]));
        ac.out = (1.0f + 0.09f * ac.k) * 1.6f;
    } else if (ac.model == AM_SOLO || ac.model == AM_STATION) {
        float g = fm_tanf(FM_PI * fm_minf(ac.cut, 0.45f * ASR) * (1.0f / ASR)), G4;
        ac.lad.G = g / (1.0f + g); ac.lad.k = ac.res;
        G4 = ac.lad.G * ac.lad.G; G4 *= G4;
        ac.comp = 1.0f + 0.5f * ac.res; ac.inv = 1.0f / (1.0f + ac.res * G4);
    } else {
        float g = fm_tanf(FM_PI * ac.cut * (1.0f / ASR));
        ac.a1 = 1.0f / (1.0f + g * (g + ac.res)); ac.a2 = g * ac.a1; ac.a3 = g * ac.a2;
        ac.k = FM_PI * (18.0f + ac.cut * 0.004f) * (1.0f / ASR);         /* SCREAM's high-pass */
    }
}
static inline float acid_two(float x, float lim, float rlim)      /* a two-pole low-pass, its first state held by lim */
{
    float v3 = x - ac.s2, v1 = ac.a1 * ac.s1 + ac.a2 * v3, v2 = ac.s2 + ac.a2 * ac.s1 + ac.a3 * v3;
    ac.s1 = lim * tanh_q((2.0f * v1 - ac.s1) * rlim);
    ac.s2 = 2.0f * v2 - ac.s2;
    return v2;
}
static void acid_render(float *L, float *R)
{
    float x[2 * CH + 22], wv = P[AC_WAVE] * 0.01f, sub = P[AC_SUB] * 0.009f, nse = P[AC_NOISE] * 0.008f, o2 = P[AC_OSC2] * 0.01f, hg = 0.00390324f;     /* 110 Hz */
    int i, j, slope = P[AC_SLOPE] >= 0.5f, m = ac.model, see = seen();
    if (see) dsp_view.voices = ac.vst != 0;
    if (!ac.vst) { if (see) dsp_view.cut = P[AC_CUTOFF]; return; }
    for (i = 0; i < 22; i++) x[i] = ac.h[i];
    for (i = 0; i < 2 * CH; i++) {
        float s, y, rdt, saw;
        if (i % (2 * ACTL) == 0) acid_control();
        if (!(i & 1)) { env_next(&ac.a, &ac.e); env_next(&ac.f, &ac.e); }
        rdt = 1.0f / ac.inc;
        saw = ac_saw(ac.ph, ac.inc, rdt);
        s = saw;
        if (m == AM_ACID) {              /* a square as a transistor makes it of the saw: a little under half, its top leaning, its edges softened */
            if (wv > 0.0f) { ac.sqlp += (0.85f * ac_pulse(ac.ph, 0.46f, ac.inc, rdt) + 0.15f * saw - ac.sqlp) * 0.55f; s = saw + (ac.sqlp - saw) * wv; }
        } else {
            if (wv > 0.0f) s = saw + (ac_pulse(ac.ph, m == AM_SOLO ? ac.pw : 0.25f + 0.5f * ac.pw, ac.inc, rdt) - saw) * wv;
            if (o2 > 0.0f && (m == AM_POCKET || m == AM_STATION)) {
                float a = ac_saw(ac.ph2, ac.inc2, rdt), b;
                if (wv > 0.0f) a += (ac_pulse(ac.ph2, 0.5f, ac.inc2, rdt) - a) * wv;
                if (m == AM_POCKET) {
                    b = ac_saw(ac.ph3, ac.inc3, rdt);
                    if (wv > 0.0f) b += (ac_pulse(ac.ph3, 0.5f, ac.inc3, rdt) - b) * wv;
                    s += o2 * 0.8f * (a + b);
                } else s += o2 * 0.9f * a;
            }
            if (sub > 0.0f) s += sub * ac_pulse(ac.phs, 0.5f, 0.5f * ac.inc, 2.0f * rdt);
            if (nse > 0.0f) s += nse * rng_bi(&ac.rng);
        }
        ac.ph += ac.inc; if (ac.ph >= 1.0f) { ac.ph -= 1.0f; if (see && !ac.seeing) { ac.seeing = 1; ac.see = 0.0f; ac.seen = 0; } }
        ac.phs += 0.5f * ac.inc; if (ac.phs >= 1.0f) ac.phs -= 1.0f;
        ac.ph2 += ac.inc2; if (ac.ph2 >= 1.0f) ac.ph2 -= 1.0f;
        ac.ph3 += ac.inc3; if (ac.ph3 >= 1.0f) ac.ph3 -= 1.0f;
        s += 1e-4f * rng_bi(&ac.rng);    /* a whisper, as real circuits have: it starts a filter that sings */
        if (m == AM_ACID) {
            float t = tanh_q(ac.y[3] * 1.6f) * 0.625f, v = (t - ac.hs) * hg, lp = v + ac.hs, b = ac.b;
            ac.hs = lp + v;
            y = tanh_q(0.55f * s - ac.k * (t - lp));
            ac.y[0] += 2.0f * b * (y - ac.y[0] + ac.y[1]);
            ac.y[1] += b * (ac.y[0] - 2.0f * ac.y[1] + ac.y[2]);
            ac.y[2] += b * (ac.y[1] - 2.0f * ac.y[2] + ac.y[3]);
            ac.y[3] += b * (ac.y[2] - 2.0f * ac.y[3]);
            y = ac.y[3] * ac.out * ac.amp;
        } else {
            if (m == AM_SOLO || m == AM_STATION) {
                float in = m == AM_SOLO ? tanh_q(0.3f * s) : tanh_q(0.48f * tanh_q(1.8f * s));
                float was = ac.lad.s[1];
                y = lad_run(&ac.lad, in * ac.comp, ac.inv);
                if (slope) y = 0.5f * (ac.lad.s[1] + was);           /* two poles: what the second stage gave */
                y *= m == AM_SOLO ? 2.5f : 1.42857143f;
            } else if (m == AM_POCKET) y = acid_two(tanh_q(0.6f * s), 1.25f, 0.8f) * 0.87f;
            else { float v = (s - ac.sp) * ac.k / (1.0f + ac.k), lp = v + ac.sp; ac.sp = lp + v; y = acid_two(tanh_q(0.7f * (s - lp)), 1.2f, 0.833333333f) * 0.85f; }
            y *= ac.a.v * ac.ampacc;
        }
        if (ac.drv > 1.0001f) y = (tanh_q(ac.drv * y + 0.15f) - ac.dc0) * ac.dout;
        x[22 + i] = y;
    }
    for (i = 0; i < CH; i++) {           /* down to SR, and no DC */
        const float *q = x + 2 * i;
        float y = 0.5f * q[11], d;
        for (j = 0; j < 6; j++) y += AHB[j] * (q[2 * j] + q[22 - 2 * j]);
        d = y - ac.dx + 0.998291f * ac.dy; ac.dx = y; ac.dy = d;
        L[i] += d; R[i] += d;
        if (ac.seeing) {                 /* two cycles for the screen */
            while (ac.seen < ZIP_WAVE && ac.see >= (float)ac.seen) dsp_view.zw[ac.seen++] = d;
            ac.see += ac.inc * (float)ZIP_WAVE;
            if (ac.seen >= ZIP_WAVE) { ac.seeing = 0; dsp_view.zgrab++; }
        }
    }
    for (i = 0; i < 22; i++) ac.h[i] = x[2 * CH + i];
    if (!(fm_fabsf(ac.y[3]) + fm_fabsf(ac.s1) + fm_fabsf(ac.s2) + fm_fabsf(ac.lad.s[3]) + fm_fabsf(ac.dy) < 1e4f)) acid_quiet();
    if (!ac.vst || (m != AM_ACID && ac.a.st == A_IDLE)) { ac.vst = 0; if (!ac.gate) vm.v[0].active = 0; }
    if (see) dsp_view.cut = ac.cut, dsp_view.wob = m == AM_ACID ? ac.cap : ac.acc ? 0.8f * ac.f.v : 0.0f, dsp_view.f0 = ac.inc * ASR;
}
