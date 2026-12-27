/* pump on the FM-1: OPL, two-operator FM the way the PC's sound cards made it. Copyright (c) 2026 wake. Part of dsp.c.
 * Written from scratch, after pump PHASE's PC CARD 2-OP (PhaseEngine.hpp), whose settings these are, by the same names, so
 * its presets go across both ways. As on the chip there is no multiplication in an operator: ten bits of phase look up the
 * log of a wave, envelope and level add to it, and a table of powers of two turns the sum into 13 bits. Here at 44.1 kHz
 * (the chip's 49.7), without the converter's last bits, with the envelopes looked at every 8 samples and straight between
 * (they are straight in dB but for the attack), and with a note's rest fading in 1 ms where another takes its voice. */
#pragma once
#define OTL 8                            /* samples between looks at the envelopes */
#define O_SILENT 96.0f                   /* dB down: nothing left */
#define O_NONE 3584u                     /* the log of no sound at all: 14 octaves down */
#define olog TK.tab->log
#define oexp TK.tab->exp
typedef struct { uint32_t ph, inc; int y1, y2, st, was; float att, va; } op_t;       /* att: the envelope, dB down; va: the velocity's; was: all of it, 1/65536 octave */
typedef struct { int active, note; float vel, pitch, target, penv, rest, last; op_t o[2]; } lv_t;
typedef struct opl { lv_t lv[OPL_VOICES]; struct {
    struct { float ka, dr, rr, sus, tl, am, det; } o[2];
    int wave[2], fs, fm, add;            /* the feedback's shift, and its mask: 0 none */
    float lph, vib, tone, t1, t2, dx, dy, rest, gk, pk;
    float see; int seen, seeing;
} ol; } opl_t;
static opl_t opl1;                       /* tr1's */
#define lv TK.opl->lv
#define ol TK.opl->ol

static void opl_wave(int k)              /* an operator's wave as logs, 1/256 octave, its sign on top */
{
    int i, w = ol.wave[k] = clampi((int)P[k ? OL_OP2_WAVE : OL_OP1_WAVE], 0, 7);
    for (i = 0; i < 1024; i++) {
        int j = w == 4 || w == 5 ? i << 1 & 1023 : i, q = j & 256 ? 255 - (j & 255) : j & 255, neg = (w == 0 || w == 4 || w == 6 || w == 7) && j & 512;
        uint32_t a;
        if (((w == 1 || w == 4 || w == 5) && i & 512) || (w == 3 && i & 256)) a = O_NONE;
        else if (w == 6) a = 0u;
        else if (w == 7) a = (uint32_t)(i & 512 ? 1023 - i : i) << 3;
        else a = TK.tab->sine[q];
        olog[k][i] = (uint16_t)(a | (neg ? 0x8000u : 0u));
    }
}
static void opl_apply(int fresh)
{
    static const uint8_t F[2] = {OL_OP1_WAVE, OL_OP2_WAVE};
    int i, k, fb = (int)P[OL_FEEDBACK];
    if (fresh) {
        for (i = 0; i < 256; i++) {
            TK.tab->sine[i] = (uint16_t)(-256.0f * fm_log2f(fm_sinf(((float)i + 0.5f) * (FM_PI / 512.0f))) + 0.5f);
            oexp[i] = (uint16_t)(((uint32_t)((fm_exp2f((float)(255 - i) * (1.0f / 256.0f)) - 1.0f) * 1024.0f + 0.5f) | 1024u) << 1);
        }
        for (i = 0; i < OPL_VOICES; i++) { char *c = (char *)&lv[i]; for (k = 0; k < (int)sizeof lv[i]; k++) c[k] = 0; }
        ol.t1 = ol.t2 = ol.dx = ol.dy = ol.rest = 0.0f; ol.seeing = 0;
        vm_setup(fm_minf(P[OL_VOICES], (float)OPL_VOICES), (int)P[OL_VOICE_MODE]);
    }
    for (k = 0; k < 2; k++) {            /* (the two operators' settings stand one after the other in the same order) */
        const float *q = P + F[k];
        float s = clampf(q[OL_OP1_SUSTAIN - OL_OP1_WAVE] * 0.01f, 0.0f, 1.0f), lev = q[OL_OP1_LEVEL - OL_OP1_WAVE];
        if (fresh || (int)q[0] != ol.wave[k]) opl_wave(k);
        ol.o[k].ka = fm_exp2f(-4.64385619f * OTL / fm_maxf(1.0f, q[OL_OP1_ATTACK - OL_OP1_WAVE] * 0.001f * SR));
        ol.o[k].dr = O_SILENT * OTL / fm_maxf(1.0f, q[OL_OP1_DECAY - OL_OP1_WAVE] * 0.001f * SR);
        ol.o[k].rr = O_SILENT * OTL / fm_maxf(1.0f, q[OL_OP1_RELEASE - OL_OP1_WAVE] * 0.001f * SR);
        ol.o[k].sus = s <= 0.0f ? O_SILENT + 1.0f : O_SILENT * 0.5f * (1.0f - s) * (1.0f - s);
        ol.o[k].tl = lev <= 0.0f ? 2.0f * O_SILENT : (99.0f - lev) * 0.75f;
        ol.o[k].det = fm_exp2f(q[OL_OP1_DETUNE - OL_OP1_WAVE] * (1.5f / 1200.0f));
    }
    if (seen()) for (k = 0; k < 2; k++) {            /* the screen's: as they play, a step's locks and all */
        const float *q = P + F[k];
        dsp_view.oset.wave[k] = (uint8_t)ol.wave[k]; dsp_view.oset.ratio[k] = (uint8_t)clampi((int)q[OL_OP1_RATIO - OL_OP1_WAVE], 0, 15); dsp_view.oset.fixed[k] = q[OL_OP1_FIXED - OL_OP1_WAVE] >= 0.5f;
    }
    if (seen()) { dsp_view.oset.add = P[OL_ALGORITHM] >= 0.5f; dsp_view.oset.fb = (uint8_t)clampi(fb, 0, 7); }
    ol.fm = fb > 0 ? -1 : 0; ol.fs = 9 - clampi(fb, 0, 7);
    ol.add = P[OL_ALGORITHM] >= 0.5f;
    ol.tone = P[OL_TONE] >= 99.5f ? 1.0f : 1.0f - fm_expf(-(FM_TWO_PI * 800.0f / SR) * fm_exp2f(0.0464385619f * P[OL_TONE]));
    ol.gk = P[OL_GLIDE] > 0.0f ? 1.0f - fm_expf(-(float)CH / SR * 3000.0f / P[OL_GLIDE]) : 1.0f;
    ol.pk = fm_expf(-(float)CH / SR * 1000.0f / fm_maxf(1.0f, P[OL_PITCH_DECAY]));
    vol_to = fm_db2lin(P[OL_VOLUME] - 1.0f);
}
static void opl_cmd(int kind, int vi, int note, float vel)
{
    lv_t *v = &lv[vi & 7];
    int was = v->active, k;
    if (kind == V_GLIDE) { v->target = (float)note; v->note = note; if (seen()) dsp_view.onotes++; return; }
    if (kind == V_RELEASE) { for (k = 0; k < 2; k++) if (v->o[k].st) v->o[k].st = A_REL; return; }
    if (kind == V_KILL) { if (was) ol.rest += v->last; v->active = 0; v->last = v->rest = 0.0f; return; }
    v->active = 1; v->note = note; v->target = (float)note;
    newest = vi;
    if (seen()) dsp_view.onotes++;
    if (vel >= 0.0f) v->vel = vel;
    if (!(P[OL_GLIDE] > 0.0f && was)) v->pitch = (float)note;
    v->penv = 1.0f;
    v->rest = was ? v->last : 0.0f;      /* the phases start again, as the chip's: what it was at then fades */
    for (k = 0; k < 2; k++) {
        op_t *o = &v->o[k];
        if (!was) { o->att = O_SILENT; o->was = 4095 << 8; }
        o->va = P[k ? OL_OP2_VELOCITY : OL_OP1_VELOCITY] * 0.3f * (1.0f - v->vel);
        o->st = A_ATT; o->ph = 0u; o->y1 = o->y2 = 0;
    }
}
static void opl_env(op_t *o, int k)
{
    if (o->st == A_ATT) { o->att = (o->att + 4.0f) * ol.o[k].ka - 4.0f; if (o->att <= 0.0f) { o->att = 0.0f; o->st = A_DEC; } }
    else if (o->st == A_DEC) { o->att += ol.o[k].dr; if (o->att >= ol.o[k].sus) { o->att = fm_minf(ol.o[k].sus, O_SILENT); o->st = ol.o[k].sus > O_SILENT ? A_IDLE : A_SUS; } }
    else if (o->st == A_SUS) { o->att += (ol.o[k].sus - o->att) * 0.1f; if (o->att >= O_SILENT) { o->att = O_SILENT; o->st = A_IDLE; } }     /* (the knob, a lock or the LFO may move it: there in some 4 ms) */
    else if (o->st == A_REL) { o->att += ol.o[k].rr; if (o->att >= O_SILENT) { o->att = O_SILENT; o->st = A_IDLE; } }
}
static uint32_t opl_inc(const float *q, float f, int k)
{
    static const uint8_t MUL[16] = {1, 2, 4, 6, 8, 10, 12, 14, 16, 18, 20, 20, 24, 24, 30, 30};        /* halves */
    static const float TEN[4] = {1.0f, 10.0f, 100.0f, 1000.0f};
    int r = clampi((int)q[OL_OP1_RATIO - OL_OP1_WAVE], 0, 15);
    float fine = q[OL_OP1_FINE - OL_OP1_WAVE] * 0.01f;
    f = q[OL_OP1_FIXED - OL_OP1_WAVE] >= 0.5f ? TEN[r & 3] * fm_exp2f(3.32192809f * fine) : f * 0.5f * (float)MUL[r] * (1.0f + fine);
    return (uint32_t)(fm_minf(f * ol.o[k].det * (1.0f / SR), 0.49f) * 4294967296.0f);
}
static void opl_half(int hh)
{
    float *L = hl[hh];
    int vi, i, k, c, y[2][OTL];
    for (vi = 0; vi < OPL_VOICES; vi++) {
        lv_t *v = &lv[vi];
        float g = 0.35f / 4096.0f * (ol.add ? 0.70710678f : 1.0f), dg = 0.0f, rest = v->rest, last = 0.0f, f;
        uint32_t base;
        if (!(half[hh] >> vi & 1u)) continue;
        v->pitch += (v->target - v->pitch) * ol.gk;
        f = hz(clampf(v->pitch + P[OL_TRANSPOSE] + vm.bend * P[OL_BEND] + vm.lfo + vm.sl[vi] + ol.vib + P[OL_PITCH_ENV] * v->penv, -24.0f, 150.0f));
        v->penv *= ol.pk;
        v->o[0].inc = opl_inc(P + OL_OP1_WAVE, f, 0); v->o[1].inc = opl_inc(P + OL_OP2_WAVE, f, 1);
        base = (uint32_t)(ZIP_WAVE * f * (0.5f / SR) * 65536.0f);        /* the screen's: two cycles across it */
        if (drop[vi]) { float d = g * (1.0f / DROP); g = d * (float)drop[vi]; dg = -d * (1.0f / CH); if (--drop[vi] == 0) v->active = 0; }
        for (c = 0; c < CH; c += OTL) {
            for (k = 0; k < 2; k++) {
                op_t *o = &v->o[k];
                const uint16_t *w = olog[k];
                uint32_t ph = o->ph, inc = o->inc;
                int a = o->was, to, da, y1 = o->y1, y2 = o->y2, fm = k ? 0 : ol.fm, fs = ol.fs, *out = y[k], *in = k && !ol.add ? y[0] : 0;
                opl_env(o, k);
                to = (int)(fm_minf((o->att + ol.o[k].tl + o->va + ol.o[k].am) * (256.0f / 6.02059991f), 4095.0f) * 256.0f);
                da = (to - a) / OTL;
                if ((a & to) >> 8 == 4095) for (i = 0; i < OTL; i++) out[i] = 0, y1 = y2 = 0, ph += inc;
                else for (i = 0; i < OTL; i++) {
                    uint32_t t = w[((ph >> 22) + (uint32_t)((in ? in[i] : 0) + ((y1 + y2) >> fs & fm))) & 1023u], e = (t & 0x7FFFu) + (uint32_t)(a >> 8);
                    int s = -(int)(t >> 15), z = (int)((uint32_t)oexp[e & 255u] >> (e >> 8));
                    y2 = y1; y1 = out[i] = (z ^ s) - s;
                    ph += inc; a += da;
                }
                o->ph = ph; o->was = to; o->y1 = y1; o->y2 = y2;
            }
            for (i = 0; i < OTL; i++) {
                last = (float)(ol.add ? y[0][i] + y[1][i] : y[1][i]) * g + rest;
                g += dg; rest *= 0.93f;
                L[c + i] += last;
            }
            if (vi == newest) for (i = 0; i < OTL && ol.seeing; i++) {
                while (ol.seen < ZIP_WAVE && ol.see >= (float)ol.seen) dsp_view.zw[ol.seen++] = (float)(ol.add ? (y[0][i] + y[1][i]) >> 1 : y[1][i]) * (1.0f / 4096.0f);
                ol.see += (float)base * (1.0f / 65536.0f);
                if (ol.seen >= ZIP_WAVE) { ol.seeing = 0; dsp_view.zgrab++; }
            }
        }
        if (vi == newest && seen()) {
            for (k = 0; k < 2; k++) dsp_view.clev[k] = 1.0f - (float)v->o[k].was * (1.0f / (4095.0f * 256.0f));
            if (!ol.seeing && v->o[1].ph >> 27 == 0u) { ol.seeing = 1; ol.seen = 0; ol.see = 0.0f; }
        }
        v->rest = fm_fabsf(rest) < 1e-6f ? 0.0f : rest; v->last = last;
        if (!v->o[1].st && !(ol.add && v->o[0].st)) v->active = 0;
        if (!v->active) { v->last = v->rest = 0.0f; vm.v[vi].active = 0; }
    }
}
static void opl_render(float *L, float *R)
{
    int i, act = 0;
    uint32_t m = 0u;
    float tri, x;
    ol.lph += P[OL_LFO_RATE] * ((float)CH / SR); ol.lph -= fm_floorf(ol.lph);
    tri = ol.lph < 0.5f ? 4.0f * ol.lph - 1.0f : 3.0f - 4.0f * ol.lph;
    ol.o[0].am = P[OL_OP1_AM] >= 0.5f ? P[OL_LFO_AM] * 0.06f * (1.0f - tri) : 0.0f;
    ol.o[1].am = P[OL_OP2_AM] >= 0.5f ? P[OL_LFO_AM] * 0.06f * (1.0f - tri) : 0.0f;
    ol.vib = (P[OL_LFO_PM] * 0.01f + vm.wheel * P[OL_WHEEL_VIB] * 0.005f) * tri;
    for (i = 0; i < OPL_VOICES; i++) if (lv[i].active) { m |= 1u << i; act++; }
    if (act) { halves(m); both(opl_half); }
    else { for (i = 0; i < CH; i++) hl[0][i] = hl[1][i] = 0.0f; if (seen()) dsp_view.clev[0] = dsp_view.clev[1] = 0.0f; ol.seeing = 0; }
    if (seen()) dsp_view.voices = act;
    for (i = 0; i < CH; i++) {           /* the board's low-pass, and no DC: half the waves have some */
        x = hl[0][i] + hl[1][i] + ol.rest; ol.rest *= 0.93f;
        ol.t1 += ol.tone * (x - ol.t1); ol.t2 += ol.tone * (ol.t1 - ol.t2);
        x = ol.t2 - ol.dx + 0.9995f * ol.dy; ol.dx = ol.t2; ol.dy = x;
        L[i] += x; R[i] += x;
    }
    ol.rest = fm_fabsf(ol.rest) < 1e-6f ? 0.0f : ol.rest; ol.t1 = fm_flush(ol.t1); ol.t2 = fm_flush(ol.t2); ol.dy = fm_flush(ol.dy);
}
