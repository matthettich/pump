/* pump on the FM-1: the second track, ACID or OPL beside whatever the synth plays, or GLOSS with one note beside the engines
 * that leave GLOSS's memory alone (two_fits: it borrows the synth's GLOSS, gloss.h, and sleeps while that can't be). Copyright (c) 2026 wake. Part of dsp.c.
 * Its patterns go with the synth's and step with their RATE and SWING, as the drums' do, but have a length of their own and go
 * round by themselves. Its notes, locks, sound and level are its own; the clock, the fills and the choice of pattern are shared.
 * OPL's tables lie in memory that the synth's engine doesn't use: two_room, two_move. */
#pragma once
pat_t dsp_pat2[NPAT];                    /* (of what stands before the steps: steps, mutate, transpose and ramp) */
uint32_t dsp_lock2[NPAT][NLOCK];
volatile uint32_t dsp_two_moves[NPAT];   /* as dsp_seq_moves */
volatile int dsp_two_level = 80, dsp_two_mute, dsp_two_fx = 1;
static trk_t tr2;
static acid_t ac2;
static opl_t opl2;
static float set2[MAXP], base2[MAXP], want2[MAXP];       /* the settings as set, as set or locked, and those waiting */
static int want2_eng = -1, want2_fresh;
static volatile uint32_t want2_seq, want2_done;
static struct {
    int en, k, pass, reps, rk, skip, tied, fading, busy, asleep;    /* asleep: it is GLOSS (set2, want2_eng), and the synth plays what GLOSS can't play beside: en is -1 meanwhile. en: the engine, -1 none; k, pass: the step, and how often round; reps, rk: hits left, of which step; tied: what sounds lasts until a step that slides */
    int lpat, lstep;                     /* the locks holding: whose, -1 none */
    float next, gap, unit, loud, g;      /* in beats: the next hit, how far apart, a step; g: the level now */
    struct { uint8_t note; float off; } s[16];           /* what its steps sound, and until which beat */
    int sn, nwas, rn;
    uint8_t was[4];
    uint32_t live[4], edits;             /* the pitches held over MIDI */
    struct { uint8_t note, step, pat, len; uint32_t mv; float at; } r[8];    /* being recorded */
    uint8_t ek[8]; int entry, ep, ec; uint32_t emv;      /* stopped: the keys held of the step being entered, its pattern and place, and dsp_two_moves then */
    rng_t rng;
} tw = {.en = -1, .k = -1, .lstep = -1, .rng = {0x2B1Du}};
_Static_assert(sizeof zshape >= sizeof(optab_t) && sizeof chf >= sizeof(optab_t), "OPL's tables fit where they are kept");

static optab_t *two_room(int e) { return e == ENG_ZIP ? (optab_t *)chf : (optab_t *)zshape; }      /* the springs' memory while ZIP plays, else a part of ZIP's (GLOSS works in the rest) */
static void two_move(int e)              /* the synth is about to play engine e */
{
    optab_t *to = two_room(e);
    if (tr2.tab && to != tr2.tab) { const uint32_t *s = (const uint32_t *)tr2.tab; uint32_t *d = (uint32_t *)to; unsigned i; for (i = 0; i < sizeof(optab_t) / 4u; i++) d[i] = s[i]; }
    tr2.tab = to;
}
static int two_acid(void) { return tw.busy && tw.en == ENG_ACID; }
static int two_gloss(void) { return tw.en == ENG_GLOSS; }
static int two_fits(int e) { return TWO_GLOSS_FITS(e); }          /* GLOSS as the second track beside the synth's e: not where its memory is the synth's (ZIP, COIL, GLOSS), nor MODAL, for the time */
static int two_room_now(void) { return two_fits(eng); }  /* beside what the synth plays now */
static int two_cap(int e)                /* the notes that leave time for it (GROOVEBOX.md) */
{
    if (!tw.busy || tw.en == ENG_GLOSS) return 8;
    return tw.en == ENG_ACID ? e == ENG_COIL ? 2 : e == ENG_ZIP || e == ENG_MODAL || e == ENG_GLOSS ? 4 : 8
                             : e == ENG_COIL ? 3 : e == ENG_ZIP || e == ENG_MODAL ? 4 : 8;
}

#undef TK
#define TK (*tk)                         /* and tk is &tr2 in all of these */
static void two_set(int fresh)           /* the settings, with the locks of the step holding over them */
{
    float b[MAXP];
    int i, j, moved = fresh;
    for (i = 0; i < MAXP; i++) b[i] = set2[i];
    if (tw.lstep >= 0) for (i = 0; i < NLOCK; i++) {
        uint32_t w = dsp_lock2[tw.lpat][i];
        int id = (int)(w >> 22) - 1;
        if (id >= 0 && (int)(w >> 16 & 63u) == tw.lstep && lock_spec(id) && lock_what(id, &j) == tw.en) b[j] = lock_value(w);
    }
    for (i = 0; i < MAXP; i++) if (fresh || b[i] != base2[i]) { base2[i] = P[i] = b[i]; moved = 1; }
    if (moved) apply(fresh);
}
static void two_lock(int pat, int step) { if (step >= 0 || tw.lstep >= 0) { tw.lpat = pat; tw.lstep = step; two_set(0); } }
static int two_locked(int pat, int step)
{
    int i;
    for (i = 0; i < NLOCK; i++) { uint32_t w = dsp_lock2[pat][i]; if (w && (int)(w >> 16 & 63u) == step) return 1; }
    return 0;
}
static void two_let_go(int note)
{
    int i;
    if (tw.live[note >> 5 & 3] >> (note & 31) & 1u) return;
    for (i = 0; i < tw.sn; i++) if (tw.s[i].note == note) return;
    vm_off(note);
}
static void two_quiet(void) { while (tw.sn > 0) two_let_go(tw.s[--tw.sn].note); tw.reps = tw.tied = 0; }
static void two_kill(void)
{
    int i;
    if (tw.en >= 0) for (i = 0; i < NV[tw.en]; i++) { voice_cmd(V_KILL, i, 0, 0.0f); vm.v[i].active = vm.v[i].held = vm.v[i].sus = 0; }
    vm.sn = 0; tw.sn = tw.reps = tw.tied = 0;
}
static void two_offs(float beat)
{
    int i;
    for (i = 0; i < tw.sn; ) if (tw.s[i].off <= beat + 1e-5f) { int note = tw.s[i].note; tw.s[i] = tw.s[--tw.sn]; two_let_go(note); } else i++;
}
static void two_note(int note, float vel, float off, int from)
{
    int i;
    for (i = 0; i < tw.sn && tw.s[i].note != note; i++) { }
    if (i == 16) return;
    if (i == tw.sn) tw.sn++;
    tw.s[i].note = (uint8_t)note; tw.s[i].off = off;
    vm.from = from; vm.soft = 1.0f - tw.loud;
    dsp_view.tnotes++;
    vm_on(note, vel);
}
static int two_may(const pat_t *p, int k)            /* step k may be played */
{
    const step_t *s = &p->s[k % p->steps];
    int w = step_when(s->play);
    return s->n[0] && s->len && (w >= WH_FILL || (w ? seq_when(w, tw.pass + k / p->steps) : step_chance(s->play) > 0));
}
static int two_tie(const pat_t *p, int k)            /* the next one after k that may be played slides */
{
    int i;
    for (i = 1; i <= p->steps && !two_may(p, k + i); i++) { }
    return i <= p->steps && p->s[(k + i) % p->steps].slide;
}
static void two_untie(float beat) { int i; if (tw.tied) for (i = 0; i < tw.sn; i++) if (tw.s[i].off > 1e8f) tw.s[i].off = beat + 0.1f * tw.unit; tw.tied = 0; }
static void two_hit(const pat_t *p, int k, float beat, float most, int last)
{
    const step_t *s = &p->s[k];
    uint8_t was[4];
    int i, from = k, up = 0, nwas = tw.nwas, pat = clampi((int)(p - dsp_pat2), 0, NPAT - 1);
    float off = beat + fm_minf((float)s->len * 0.25f * tw.unit, most);
    if (dsp_two_mute) return;
    grow_fresh(1, pat);
    if (p->mutate && rng_uni(&tw.rng) * 100.0f < (float)p->mutate) {
        for (i = 0; i < 8; i++) { int j = (int)(rng_uni(&tw.rng) * (float)p->steps); if (j < p->steps && p->s[j].n[0]) { from = j; break; } }
        if (rng_uni(&tw.rng) < 0.35f) up = rng_bi(&tw.rng) > 0.0f ? 12 : -12;
    }
    if (last && two_tie(p, k)) { off = 1e9f; tw.tied = 1; }
    for (i = 0; i < 4; i++) was[i] = tw.was[i];
    for (tw.nwas = 0, i = 0; i < 4; i++) if (p->s[from].n[i]) {
        int g = gr[1][pat].n ? grow_by(1, pat, from, i) : 0, n = clampi(p->s[from].n[i] + g + p->transpose + up, 1, 127), at = tw.nwas;     /* (GROW's) */
        two_note(n, (float)s->vel * (1.0f / 127.0f) * tw.loud, off, s->slide && nwas ? was[at < nwas ? at : nwas - 1] : 0);
        tw.was[tw.nwas++] = (uint8_t)n;
    }
}
static void two_step_in(int pat, float beat)
{
    const pat_t *p = &dsp_pat2[pat];
    const step_t *s;
    int w, goes, fits, mono = vm.mode != M_POLY;
    if (tw.k + 1 >= p->steps) { if (tw.k >= 0) grow_round(1, pat); tw.k = 0; tw.pass++; } else tw.k++;       /* (GROW: once round its own length) */
    s = &p->s[tw.k]; w = step_when(s->play);
    tw.unit = 1.0f / STEPS_A_BEAT[clampi(dsp_pat[pat].rate, 0, 5)];
    tw.reps = 0;
    fits = tw.tied && two_may(p, tw.k);
    if (tw.skip) { tw.skip = 0; two_untie(beat); return; }           /* (just recorded, ahead of its time) */
    goes = w ? seq_when(w, tw.pass) : rng_uni(&tw.rng) * 10.0f < (float)step_chance(s->play);
    if (fits && !(goes || w < WH_FILL) && two_tie(p, tw.k)) fits = 0;        /* (a fill that isn't: on to the next that slides) */
    if (!goes) { if (fits) two_untie(beat); return; }
    if (fits && !mono) two_untie(beat);
    if ((s->n[0] && s->len) || two_locked(pat, tw.k)) two_lock(pat, tw.k);   /* (before its notes; a step may have locks and no notes) */
    if (s->n[0] && s->len) {
        float gap = seq_len(&dsp_pat[pat], sq.k) * tw.unit;
        int was = tw.sn;
        tw.rk = tw.k; tw.reps = step_hits(s->play) - 1; tw.gap = gap / (float)(tw.reps + 1); tw.next = beat + tw.gap;
        tw.loud = seq_ramp(p, 0, tw.reps + 1);
        if (fits) { int i; for (i = 0; i < was; i++) if (tw.s[i].off > 1e8f) tw.s[i].off = beat + 0.1f * tw.unit; tw.tied = 0; }       /* (one voice: the new note first, and the old one lets go after it) */
        two_hit(p, tw.k, beat, tw.reps ? 0.8f * tw.gap : 1e8f, !tw.reps);
    } else if (fits) two_untie(beat);
}
static void two_more(float beat)         /* each chunk: a step's further hits, and what ends */
{
    const pat_t *p = &dsp_pat2[sq.pat];
    if (vm.mode == M_POLY) two_offs(beat);
    if (tw.reps > 0 && beat >= tw.next) {
        int n = step_hits(p->s[tw.rk].play);
        tw.loud = seq_ramp(p, clampi(n - tw.reps, 0, n - 1), n);
        two_hit(p, tw.rk, beat, 0.8f * tw.gap, tw.reps == 1); tw.next += tw.gap; tw.reps--;
    }
    if (vm.mode != M_POLY) two_offs(beat);
}
static void two_rec_end(int i)
{
    pat_t *p = &dsp_pat2[tw.r[i].pat];
    step_t *s = &p->s[tw.r[i].step];
    if (tw.r[i].mv == dsp_two_moves[tw.r[i].pat] && s->len == tw.r[i].len) {
        int k, len = clampi((int)((sq.beats - tw.r[i].at) * STEPS_A_BEAT[clampi(dsp_pat[tw.r[i].pat].rate, 0, 5)] * 4.0f + 0.5f), 1, 4 * NSTEP - 1);
        s->len = (uint8_t)len;
        for (k = 0; k < tw.rn; k++) if (tw.r[k].pat == tw.r[i].pat && tw.r[k].step == tw.r[i].step) tw.r[k].len = (uint8_t)len;
        dsp_seq_edits++;
    }
    tw.r[i] = tw.r[--tw.rn];
}
static void two_rec(int note, float vel)
{
    pat_t *p = &dsp_pat2[sq.pat];
    int k, i, n = clampi(p->steps, 1, NSTEP);
    step_t *s;
    if (!dsp_rec) return;
    if (!sq.on) {                        /* a step at a time, a chord if keys overlap */
        if (tw.entry && tw.emv != dsp_two_moves[tw.ep]) tw.entry = 0;
        if (!tw.entry) { tw.ep = clampi(dsp_patn, 0, NPAT - 1); tw.emv = dsp_two_moves[tw.ep]; tw.ec = clampi(dsp_cur, 0, dsp_pat2[tw.ep].steps - 1); }
        p = &dsp_pat2[tw.ep];
        if (note - p->transpose < 1 || note - p->transpose > 127 || tw.entry == 8) return;
        s = &p->s[tw.ec];
        if (tw.entry++ == 0) { s->n[0] = s->n[1] = s->n[2] = s->n[3] = 0; if (!s->len) s->len = 3; grow_drop(1, tw.ep, tw.ec); }
        for (i = 0; i < tw.entry - 1 && tw.ek[i] != note; i++) { }
        if (i < tw.entry - 1) tw.entry--; else tw.ek[i] = (uint8_t)note;     /* (a pitch is one note, whoever plays it) */
        rec_put(s, note - p->transpose, vel);
        return;
    }
    if (note - p->transpose < 1 || note - p->transpose > 127) return;
    if (tw.k < 0) k = 0; else if (sq.t >= seq_start(&dsp_pat[sq.pat], sq.k + 1) - 0.5f) k = (tw.k + 1) % n; else k = tw.k;
    tw.skip = tw.k < 0 || k != tw.k || (n == 1 && sq.t >= seq_start(&dsp_pat[sq.pat], sq.k + 1) - 0.5f);
    s = &p->s[k];
    if (!s->n[0]) s->len = 2;
    grow_drop(1, sq.pat, k);             /* (GROW's offsets were for the notes that were there) */
    rec_put(s, note - p->transpose, vel);
    for (i = tw.rn - 1; i >= 0; i--) if (tw.r[i].note == note || tw.r[i].mv != dsp_two_moves[tw.r[i].pat]) two_rec_end(i);
    if ((i = tw.rn) < 8) { tw.r[i].note = (uint8_t)note; tw.r[i].step = (uint8_t)k; tw.r[i].pat = (uint8_t)sq.pat; tw.r[i].mv = dsp_two_moves[sq.pat]; tw.r[i].at = sq.beats; tw.r[i].len = s->len; tw.rn++; }
}
static void two_entered(void)            /* the step being entered by hand is done: on to the next, if nothing has changed meanwhile */
{
    if (dsp_rec && dsp_patn == tw.ep && dsp_cur == tw.ec && tw.emv == dsp_two_moves[tw.ep]) dsp_cur = (dsp_cur + 1) % dsp_pat2[tw.ep].steps;
}
static void two_play(int note, float vel)            /* by hand or over MIDI; vel 0: let go */
{
    int i;
    if (tw.en < 0) return;
    if (vel > 0.0f) { tw.live[note >> 5 & 3] |= 1u << (note & 31); if (!dsp_two_mute) { vm_on(note, vel); dsp_view.tnotes++; } two_rec(note, vel); return; }
    tw.live[note >> 5 & 3] &= ~(1u << (note & 31));
    two_let_go(note);
    if (sq.on) { tw.entry = 0; for (i = 0; i < tw.rn; i++) if (tw.r[i].note == note) { two_rec_end(i); break; } return; }
    for (i = 0; i < tw.entry && tw.ek[i] != note; i++) { }
    if (i == tw.entry) return;           /* (held since before) */
    tw.ek[i] = tw.ek[--tw.entry];
    if (!tw.entry) two_entered();
}
static int both_;                        /* the synth has just moved on from a step both were entering */
static void two_ended(void)              /* every note is over, whoever held it: those being recorded are as long as they were held till now */
{
    tw.live[0] = tw.live[1] = tw.live[2] = tw.live[3] = 0u;
    while (tw.rn > 0) two_rec_end(0);
    if (tw.entry && !sq.on && !both_) two_entered();           /* (or the next note would take the place of these) */
    tw.entry = 0;
}
static void two_cc(int c, int v)
{
    int i;
    if (c < 0) vm.bend = ((float)v - 8192.0f) / 8192.0f;
    else if (c == 1) vm.wheel = (float)v / 127.0f;
    else if (c == 64) {
        if (vm.sustain && v < 64) for (i = 0; i < 8; i++) if (vm.v[i].active && vm.v[i].sus) { vm.v[i].sus = 0; voice_cmd(V_RELEASE, i, vm.v[i].note, 0.0f); }
        vm.sustain = v >= 64;
    } else if (c == 120) { two_kill(); two_ended(); }
    else if (c == 123) { two_ended(); two_quiet(); for (i = 0; i < 128; i++) vm_off(i); }
}
static void two_gone(void)               /* another sound, or none, from here on */
{
    two_kill();
    two_ended();
    tw.en = want2_eng;
}
static void two_doze_in(void)            /* GLOSS, and the synth has taken what it can't play beside: nothing of this track's reaches gloss.h from here on (its voices are the synth's now, or lie where the synth works) */
{
    int i;
    for (i = 0; i < 8; i++) vm.v[i].active = vm.v[i].held = vm.v[i].sus = 0;
    vm.sn = 0; tw.sn = tw.reps = tw.tied = 0;
    two_ended();
    tw.en = -1; tw.asleep = 1; tw.lstep = -1; tw.busy = 0;
}
#undef TK
#define TK tr1                           /* tr1's own again */
/* from the rest of the render: each points tk at it, and back */
#define TWO(what) do { tk = &tr2; what; tk = &tr1; } while (0)
static void two_round_end(int pat) { if (tw.en >= 0 && tw.k >= 0 && tw.k + 1 >= dsp_pat2[pat].steps) grow_round(1, pat); }      /* the synth's round is over and another pattern begins: if this track had played its last step, its round is over too (GROW) */
static void two_begin(void) { tw.k = -1; tw.pass = tw.nwas = tw.skip = 0; if (tw.en >= 0) TWO(tw.reps = 0; two_untie(sq.beats)); }      /* a pattern begins */
static void two_top(void) { while (tw.rn > 0) two_rec_end(0); if (tw.en >= 0) TWO(two_quiet()); }           /* before the beats are counted from 0 again */
static void two_stop(void) { two_top(); if (tw.en >= 0) TWO(two_lock(0, -1)); }
static void two_step(int pat, float beat)
{
    if (tw.en >= 0) TWO(two_step_in(pat, beat));
    else if (++tw.k >= dsp_pat2[pat].steps) { tw.k = 0; tw.pass++; }         /* (none now: chosen under way, it is where it would be) */
}
static void two_tick(float beat) { if (tw.en >= 0) TWO(two_more(beat)); }
static void two_midi(uint32_t st, uint32_t d1, uint32_t d2)
{
    if (tw.en < 0) return;
    if (st == 0xF2u) TWO(two_play((int)d1, (float)d2 / 127.0f));
    else if (st == 0xF3u) TWO(two_cc(-1, (int)(d2 << 7 | d1)));
    else TWO(two_cc((int)d1, (int)d2));
}
static void two_panic(void) { TWO(two_kill()); two_ended(); }
static void two_doze(void) { if (tw.en == ENG_GLOSS && !two_room_now()) TWO(two_doze_in()); }       /* wherever the synth takes another engine */
void dsp_two(int e, const float *v, int fresh)       /* main loop; e -1: none */
{
    int i;
    want2_seq++;
    BARRIER();
    for (i = 0; i < MAXP; i++) want2[i] = e >= 0 && i < NPS[e] ? v[i] : 0.0f;
    want2_eng = e;
    want2_fresh |= fresh;
    BARRIER();
    want2_seq++;
}
#undef TK
#define TK tr2                           /* the second's by name */
static int two_leaves(int e)             /* it sounds, and would be cut off when the synth takes engine e: down to silence first */
{
    return tw.en == ENG_GLOSS && !two_fits(e) && vm.v[0].active && !(dsp_two_mute && tw.g < 1e-4f);
}
static void two_block(void)              /* the start of a block: another sound or setting, once the old one is down */
{
    int i, n = 0, was = tw.fading, woke = 0;
    tw.fading = 0;
    two_doze();
    if (tw.asleep && want2_seq == want2_done && two_room_now()) { tw.asleep = 0; tw.en = ENG_GLOSS; woke = 1; }       /* (the synth's GLOSS, ZIP or COIL has been in it: as a fresh sound) */
    if (woke || (want2_seq != want2_done && !(want2_seq & 1u))) {
        int fresh = woke || want2_fresh || want2_eng != tw.en;
        if (fresh && !was && !woke && tw.en >= 0 && tw.busy) tw.fading = 1;       /* (awake again: nothing of its own to fade, and its sound has to be set up now) */
        else {
            if (!woke) {
                want2_done = want2_seq; want2_fresh = 0;
                for (i = 0; i < MAXP; i++) set2[i] = want2[i];
                if (fresh) TWO(two_gone());
                tw.asleep = 0;
                if (tw.en == ENG_GLOSS && !two_room_now()) { tw.en = -1; tw.asleep = 1; }      /* (its settings wait in set2) */
            }
            if (tw.en >= 0) { eng = tw.en; if (fresh) { room = 8; shed = 0; fx_cap = 4; vm.down = 0.0f; tw.lstep = -1; } TWO(two_set(fresh)); }
        }
    } else if (tw.en >= 0 && tw.edits != dsp_lock_edits && tw.lstep >= 0) TWO(two_set(0));
    tw.edits = dsp_lock_edits;
    if (tw.en >= 0 && !(dsp_two_mute && tw.g < 1e-4f)) {
        for (i = 0; i < 8; i++) n |= vm.v[i].active;
        if (!n && sq.on) { const pat_t *p = &dsp_pat2[sq.pat]; for (i = 0; i < p->steps && !n; i++) n = p->s[i].n[0] && p->s[i].len; }
    }
    tw.busy = n;
    dsp_view.tstep = sq.on ? tw.k : -1;
}
static void two_run(float *L, float *R, int left)        /* a chunk, added; left: samples from here to the block's end */
{
    float a[CH], b[CH], to = dsp_two_mute ? 0.0f : (float)(dsp_two_level * dsp_two_level) * 1e-4f, f = 1.0f, df = 0.0f;
    int i;
    if (tw.en < 0 || (tw.en == ENG_GLOSS && !two_room_now())) return;        /* (the synth took another engine within this block: two_doze has seen to it, and this once more) */
    if (dsp_two_mute && tw.g < 1e-4f) { if (vm.v[0].active | vm.v[1].active | vm.v[2].active | vm.v[3].active) TWO(two_kill()); tw.g = 0.0f; return; }
    for (i = 0; i < CH; i++) a[i] = b[i] = 0.0f;
    tk = &tr2;
    vm.lfo = 0.01f * dsp_tune;
    slide_tick(0);
    if (tw.en == ENG_ACID) acid_render(a, b); else if (tw.en == ENG_GLOSS) gloss_render(a, b); else opl_render(a, b);
    tk = &tr1;
    if (tw.en == ENG_ACID) { f = 1.0f - vm.down; df = (vm.down - vm.v0soft) * (1.0f / CH); vm.down = vm.v0soft; if (!ac2.vst) vm.v[0].active = 0; }
    for (i = 0; i < CH; i++) {
        float g;
        f += df;
        vol_now += (vol_to - vol_now) * 0.0011f;
        tw.g += (to - tw.g) * 0.004f;
        g = vol_now * tw.g * f;
        if (tw.fading) g *= (float)(left - 1 - i) * (1.0f / 256.0f);
        L[i] += a[i] * g; R[i] += b[i] * g;
    }
}
#undef TK
#define TK tr1
