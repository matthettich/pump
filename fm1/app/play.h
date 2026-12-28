/* pump on the FM-1: the LFO and the arpeggiator, between the player and the engines. Copyright (c) 2026 wake.
 * Part of dsp.c (included there once): it uses its voices, settings and engines. All of it runs in the render. */
#pragma once

volatile float dsp_lfo[LF_NP] = {2.0f, 30.0f, 0.0f, 0.0f};
volatile float dsp_arp[AR_NP] = {0.0f, 3.0f, 1.0f, 60.0f, 120.0f, 0.0f, 0.0f, 0.0f, 0.0f};
static const pspec_t *const SPECS[NENG] = {OR_SPEC, MO_SPEC, WO_SPEC, ZI_SPEC, CO_SPEC, AC_SPEC, OL_SPEC, GS_SPEC};
volatile float dsp_tune;

float spec_norm(const pspec_t *s, float v)
{
    float n = (v - s->lo) / (s->hi - s->lo);
    if (s->scale == 1) return fm_log2f(v / s->lo) / fm_log2f(s->hi / s->lo);
    if (s->scale == 2) return fm_powf(n, 1.0f / s->skew);
    return n;
}
float spec_value(const pspec_t *s, float n)
{
    float v;
    n = fm_clampf(n, 0.0f, 1.0f);
    if (s->scale == 1) v = s->lo * fm_exp2f(n * fm_log2f(s->hi / s->lo));
    else v = s->lo + (s->hi - s->lo) * (s->scale == 2 ? fm_powf(n, s->skew) : n);
    return fm_clampf(v, s->lo, s->hi);
}

#include "locks.h"
#include "mod.h"

/* ------------------------------------------------------------------- LFO --- */
static struct { float ph, a, b, w, trem; rng_t rng; } lf = {0.0f, 0.0f, 0.0f, 0.0f, 1.0f, {0x1F0u}};
static void lfo_over(void)               /* settings worked out anew: what moves them over their own again */
{
    float x = 0.5f * (lfop[LF_DEPTH] * 0.01f) * lf.w - mo.lfo;       /* (a step's lock may just have changed its DEPTH) */
    int j;
    for (j = 0; j < mo.n; j++) if (mo.id[j] < NPS[eng]) {
        if (mo.lfo != 0.0f && mo.id[j] == (int)lfop[LF_TO] - 3) { mo.add[j] = fm_fabsf(mo.add[j] + x) < 1e-6f ? 0.0f : mo.add[j] + x; mo.lfo += x; }
        P[mo.id[j]] = mod_value(j);
    }
}
/* the settings under the LFO and the connections, once a block: worked out again from where their knobs stand */
static void lfo_setting(void)
{
    int was[NMOD + 1], n = mo.n, i, j, moved = 0;
    float d = lfop[LF_DEPTH] * 0.01f;
    for (i = 0; i < n; i++) was[i] = mo.id[i];
    mo.n = 0;
    mo.lfo = lfop[LF_TO] >= 3.0f ? 0.5f * d * lf.w : 0.0f;
    if (d != 0.0f) mod_add((int)lfop[LF_TO] - 3, mo.lfo);
    mod_settings();
    for (i = 0; i < n; i++) {            /* let go: back to its knob */
        for (j = 0; j < mo.n && mo.id[j] != was[i]; j++) { }
        if (j == mo.n && was[i] < NPS[eng]) { P[was[i]] = base[was[i]]; moved = 1; }
    }
    for (j = 0; j < mo.n; j++) {
        float v = mod_value(j);
        if (v != P[mo.id[j]]) { P[mo.id[j]] = v; moved = 1; }
    }
    if (moved) apply(0);
}
static void lfo_tick(int c)              /* chunk c of a block */
{
    float d = lfop[LF_DEPTH] * 0.01f, w;
    int to = (int)lfop[LF_TO], on = mod_tick(c);
    lf.ph += lfop[LF_RATE] * ((float)CH / SR);
    if (lf.ph >= 1.0f) { lf.ph -= fm_floorf(lf.ph); lf.a = lf.b; lf.b = rng_bi(&lf.rng); }
    switch ((int)lfop[LF_SHAPE]) {
    case LS_TRI: w = lf.ph < 0.25f ? 4.0f * lf.ph : lf.ph < 0.75f ? 2.0f - 4.0f * lf.ph : 4.0f * lf.ph - 4.0f; break;
    case LS_SAW: w = 1.0f - 2.0f * lf.ph; break;
    case LS_SQUARE: w = lf.ph < 0.5f ? 1.0f : -1.0f; break;
    case LS_RANDOM: w = lf.b; break;
    case LS_DRIFT: w = lf.a + (lf.b - lf.a) * lf.ph * lf.ph * (3.0f - 2.0f * lf.ph); break;
    default: w = fm_sin_turns(lf.ph); break;
    }
    lf.w = w;
    dsp_view.lfo = w;
    lf.trem = to == 2 ? 1.0f - fm_fabsf(d) * (0.5f - 0.5f * (d < 0.0f ? -w : w)) : 1.0f;
    lf.trem *= mod_gain;
    if (to != 1 && !on) vm.lfo = 0.01f * dsp_tune;
    else if (eng == ENG_COIL || eng == ENG_MODAL ? c == 0 : !(c & 1))     /* (those two work out a filter for every partial) */
        vm.lfo = 0.01f * dsp_tune + (to == 1 ? 12.0f * d * fm_fabsf(d) * w : 0.0f) + (on ? mod_semis : 0.0f);                             /* an octave each way at 100 %, a tenth of a semitone at 10 */
}

/* ----------------------------------------------------------- arpeggiator ---
 * The notes held come here first. Off: straight on to the voices. On: a step at a time, at the tempo (MIDI clock's, if any) */
static struct {
    struct { uint8_t note, down; float vel; } h[16];     /* in the order played */
    int n, on, hold, step, sn;
    uint8_t s[16];                       /* what sounds now */
    float ph;
    rng_t rng;
} ar = {.rng = {0xA49u}};
static int arp_has(int note)
{
    int i;
    for (i = 0; i < ar.sn; i++) if (ar.s[i] == note) return 1;
    return 0;
}
static void arp_quiet(void)
{
    while (ar.sn > 0) { int note = ar.s[--ar.sn]; let_go(note); rec_off(note); }
}
static void live_on(int note, float vel)
{
    live[note >> 5 & 3] |= 1u << (note & 31);
    vm_on(note, vel); rec_on(note, vel);
}
static void live_off(int note)
{
    live[note >> 5 & 3] &= ~(1u << (note & 31));
    let_go(note); rec_off(note);
}
static void arp_drop(int all)            /* the notes no longer held down (HOLD keeps them) */
{
    int i, k = 0;
    for (i = 0; i < ar.n; i++) if (!all && ar.h[i].down) ar.h[k++] = ar.h[i];
    ar.n = k;
}
static void note_in(int note, float vel)
{
    int i, down = 0;
    for (i = 0; i < ar.n; i++) down += ar.h[i].down;
    if (!down) arp_drop(1);              /* the first of a new chord takes the place of one on HOLD */
    for (i = 0; i < ar.n && ar.h[i].note != note; i++) { }
    if (i < 16) {
        if (i == ar.n && ar.n++ == 0 && ar.on) { ar.step = 0; ar.ph = 2.0f; }      /* from rest: now */
        ar.h[i].note = (uint8_t)note; ar.h[i].down = 1; ar.h[i].vel = vel;
    }
    if (!ar.on) live_on(note, vel);
}
static void note_out(int note)
{
    int i;
    for (i = 0; i < ar.n; i++) if (ar.h[i].note == note) ar.h[i].down = 0;
    if (!(ar.on && ar.hold)) arp_drop(0);
    if (!ar.on) live_off(note);
}
static void arp_switch(void)             /* once a block: on, off and HOLD */
{
    int i, on = dsp_arp[AR_ON] >= 0.5f, hold = dsp_arp[AR_HOLD] >= 0.5f;
    if (on && !ar.on) {
        for (i = 0; i < 128; i++) if (live[i >> 5] >> (i & 31) & 1u) live_off(i);
        ar.step = 0; ar.ph = 2.0f; ar.sn = 0;
    }
    if (!on && ar.on) {                  /* the keys still down play on by themselves */
        arp_quiet(); arp_drop(0);
        for (i = 0; i < ar.n; i++) live_on(ar.h[i].note, ar.h[i].vel);
    }
    if (!hold && ar.hold) arp_drop(0);
    ar.on = on; ar.hold = hold;
}
static void arp_step(void)
{
    uint8_t o[16], old[16];
    int i, j, k, n = ar.n, oct = clampi((int)dsp_arp[AR_OCT], 1, 4), tot = n * oct, pat = (int)dsp_arp[AR_PATTERN], was = 0, chord = pat == AP_CHORD;
    float acc = (ar.step & 3) ? 1.0f - 0.0065f * dsp_arp[AR_ACCENT] : 1.0f;
    for (i = 0; i < n; i++) o[i] = (uint8_t)i;
    if (pat != AP_PLAYED)                /* by pitch */
        for (i = 1; i < n; i++)
            for (j = i; j > 0 && ar.h[o[j]].note < ar.h[o[j - 1]].note; j--) { k = o[j]; o[j] = o[j - 1]; o[j - 1] = (uint8_t)k; }
    if (dsp_arp[AR_GATE] < 99.5f) arp_quiet();
    else for (was = ar.sn, i = 0; i < was; i++) old[i] = ar.s[i];
    ar.sn = 0;
    k = ar.step % tot;
    if (pat == AP_DOWN) k = tot - 1 - k;
    else if (pat == AP_UPDOWN && tot > 1) { k = ar.step % (2 * tot - 2); if (k >= tot) k = 2 * tot - 2 - k; }
    else if (pat == AP_RANDOM) k = clampi((int)(rng_uni(&ar.rng) * (float)tot), 0, tot - 1);
    for (i = chord ? 0 : k % n; i < (chord ? n : k % n + 1); i++) {
        int note = ar.h[o[i]].note + 12 * (chord ? ar.step % oct : k / n);
        if (note > 127) continue;
        vm_on(note, ar.h[o[i]].vel * acc);
        rec_on(note, ar.h[o[i]].vel * acc);
        ar.s[ar.sn++] = (uint8_t)note;
    }
    for (i = 0; i < was; i++) {          /* a full GATE: the last one ends as the next begins, so LEGATO slides */
        for (j = 0; j < ar.sn && ar.s[j] != old[i]; j++) { }
        if (j == ar.sn) { let_go(old[i]); rec_off(old[i]); }
    }
    ar.step++;
    dsp_view.arps++;
}
static void arp_tick(void)               /* a chunk */
{
    float sw = 0.01f * dsp_arp[AR_SWING], len = (ar.step & 1) ? 1.0f + sw : 1.0f - sw;     /* of the step under way (step has moved on) */
    if (!ar.on) return;
    if (!ar.n) { arp_quiet(); return; }
    ar.ph += bpm * (1.0f / 60.0f) * STEPS_A_BEAT[clampi((int)dsp_arp[AR_RATE], 0, 5)] * ((float)CH / SR) / len;
    if (ar.ph >= 1.0f) { ar.ph = ar.ph >= 2.0f ? 0.0f : ar.ph - 1.0f; arp_step(); }
    else if (ar.sn && dsp_arp[AR_GATE] < 99.5f && ar.ph >= 0.01f * dsp_arp[AR_GATE]) arp_quiet();
}
