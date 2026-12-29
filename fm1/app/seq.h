/* pump on the FM-1: the sequencer. Copyright (c) 2026 wake. Part of dsp.c (included there once, after vm_on/vm_off and
 * before play.h); it runs in the render. The patterns are plain bytes that the main loop edits and saves while they play. */
#pragma once

pat_t dsp_pat[NPAT] PLAT_SPARE;
song_t dsp_song;
volatile int dsp_song_at, dsp_clock_out;
volatile int dsp_play, dsp_rec, dsp_cur, dsp_patn, dsp_fill;
volatile uint32_t dsp_seq_edits, dsp_seq_moves[NPAT];
static const float STEPS_A_BEAT[6] = {1.0f, 2.0f, 3.0f, 4.0f, 6.0f, 8.0f};

static struct {
    int on, k, pat, sn, reps, rk;        /* k the step last begun, -1 none; reps, rk: hits left of it, and which step */
    float t, beats, rt, rdt;             /* t in steps since the pattern began; rt, rdt: when its next hit comes and how far apart */
    struct { uint8_t note; float off; } s[16];           /* what sounds, and until when */
    int sp, sr;                          /* the song: which entry, and how often it has been played through */
    int pass;                            /* how often this pattern has gone round without another between */
    uint8_t was[4]; int nwas;            /* the notes last played: SLIDE begins there */
    float loud;                          /* RAMP's part of this hit */
    int again;                           /* MIDI's start found the queue full */
    int fa;                              /* it is waiting in the queue (or for it) */
    int cont;                            /* MIDI's continue: on from where it stopped */
    int skip;                            /* a step just recorded ahead of its time: not again this once */
    struct { uint8_t note, step, pat; uint32_t mv; float at; uint8_t len; } r[16];       /* recording: the keys held; at in beats, mv the pattern's dsp_seq_moves then */
    int rn, entry;                       /* entry: keys held of the step being entered by hand, en[] */
    uint8_t en[8];
    int ep, ec;                          /* and its pattern and step, */
    uint32_t emv;                        /* and dsp_seq_moves then */
    uint32_t ext;                        /* MIDI clocks since its start, 0: none comes */
    int age;
    rng_t rng;
} sq = {.skip = -1, .rng = {0x5E9u}};

static void drums_begin(void);
static void drums_step(int pat, float beat);
static struct { uint32_t now, anew; int goes; } pstep;   /* the punch-ins of the step playing (locks.h); anew: those that begin with it (punch.h takes these); goes: it is one that plays this time (WHEN, CHANCE) */
static void punch_step(int begins);
static void drums_more(float beat);
static void bass_stop(void);
static void two_begin(void);            /* the second track (two.h) */
static void two_round_end(int pat);
static void two_top(void);
static void two_stop(void);
static void two_step(int pat, float beat);
static void two_tick(float beat);
static void locks_step(int pat, int step);
static int locks_on(int pat, int step);
static float seq_start(const pat_t *p, int k) { return (float)k + ((k & 1) ? 0.01f * (float)p->swing : 0.0f); }
static float seq_len(const pat_t *p, int k) { return (k + 1 < p->steps ? seq_start(p, k + 1) : (float)p->steps) - seq_start(p, k); }        /* until the next one: SWING makes them long and short */
/* a voice belongs to a pitch, but the keys, the arpeggiator and the sequencer may each hold the same one: it ends when the
 * last of them lets go. The caller has taken it off its own list */
static uint32_t live[4];                 /* the pitches held by hand or by MIDI */
static int arp_has(int note);
static void let_go(int note)
{
    int i;
    if (live[note >> 5 & 3] >> (note & 31) & 1u || arp_has(note)) return;
    for (i = 0; i < sq.sn; i++) if (sq.s[i].note == note) return;
    vm_off(note);
}
static void rec_end(int i)               /* a recorded note is over: how long it was held. Not if its step has been moved or replaced */
{
    pat_t *p = &dsp_pat[sq.r[i].pat];
    if (sq.r[i].mv == dsp_seq_moves[sq.r[i].pat] && p->s[sq.r[i].step].len == sq.r[i].len) {     /* (nor if its LENGTH was turned meanwhile) */
        int k, len = clampi((int)((sq.beats - sq.r[i].at) * STEPS_A_BEAT[clampi(p->rate, 0, 5)] * 4.0f + 0.5f), 1, 4 * NSTEP - 1);
        p->s[sq.r[i].step].len = (uint8_t)len;
        for (k = 0; k < sq.rn; k++) if (sq.r[k].pat == sq.r[i].pat && sq.r[k].step == sq.r[i].step) sq.r[k].len = (uint8_t)len;      /* (the rest of its chord) */
        dsp_seq_edits++;
    }
    sq.r[i] = sq.r[--sq.rn];
}
static void seq_quiet(void)
{
    while (sq.sn > 0) let_go(sq.s[--sq.sn].note);
}
static void seq_note(int note, float vel, float off, int from)      /* from: it glides from there, 0 not */
{
    int i;
    if (note < 0 || note > 127) return;
    for (i = 0; i < sq.sn && sq.s[i].note != note; i++) { }
    if (i == 16) return;
    if (i == sq.sn) sq.sn++;
    sq.s[i].note = (uint8_t)note; sq.s[i].off = off;
    vm.from = from; vm.soft = 1.0f - sq.loud;
    vm_on(note, vel);
}
static void seq_offs(void)
{
    int i;
    for (i = 0; i < sq.sn; )
        if (sq.s[i].off <= sq.t + 1e-4f) { int note = sq.s[i].note; sq.s[i] = sq.s[--sq.sn]; let_go(note); }
        else i++;
}
static int seq_when(int w, int pass)     /* WHEN, the pass-th time round */
{
    static const uint8_t W[12][2] = {{0, 1}, {0, 2}, {1, 2}, {0, 3}, {1, 3}, {2, 3}, {0, 4}, {1, 4}, {2, 4}, {3, 4}, {0, 8}, {7, 8}};
    if (w < 12) return pass % W[w][1] == W[w][0];
    return w == WH_FIRST ? pass == 0 : w == WH_LATER ? pass > 0 : w == WH_FILL ? dsp_fill != 0 : dsp_fill == 0;
}
static int seq_may(const pat_t *p, int k)            /* step k, of the next time round from p->steps on, has notes that may be played then */
{
    const step_t *s = &p->s[k % p->steps];
    int w = step_when(s->play);
    return s->n[0] && s->len && (w >= WH_FILL || (w ? seq_when(w, sq.pass + k / p->steps) : step_chance(s->play) > 0));       /* (a fill may begin or end until then) */
}
static float seq_tie(const pat_t *p, int k)          /* the next step after k that may be played slides: when it begins, else -1 */
{
    int i;
    for (i = 1; i <= p->steps && !seq_may(p, k + i); i++) { }
    if (i > p->steps || !p->s[(k + i) % p->steps].slide) return -1.0f;
    return k + i < p->steps ? seq_start(p, k + i) : (float)p->steps + seq_start(p, k + i - p->steps);
}
static void seq_retie(const pat_t *p, int k)         /* step k, in or out of a fill, wasn't played after all: what was tied to it goes on to the next */
{
    float at = seq_start(p, k) + 0.1f, to = seq_tie(p, k);
    int i;
    if (to >= 0.0f) for (i = 0; i < sq.sn; i++) if (fm_fabsf(sq.s[i].off - at) < 0.01f) sq.s[i].off = to + 0.1f;
}
static void seq_hit(const pat_t *p, int k, float at, float most, int last)          /* last: of the step's hits */
{
    const step_t *s = &p->s[k];
    float len = fm_minf((float)s->len * 0.25f, most);
    int pat = clampi((int)(p - dsp_pat), 0, NPAT - 1), i, mut = rng_uni(&sq.rng) * 100.0f < (float)p->mutate, from = k, up = 0;
    grow_fresh(0, pat);
    if (mut) {                           /* MUTATE: this once another step's notes, or its own an octave away */
        for (i = 0; i < 8; i++) { int j = (int)(rng_uni(&sq.rng) * (float)p->steps); if (j < p->steps && p->s[j].n[0]) { from = j; break; } }
        if (rng_uni(&sq.rng) < 0.35f) up = rng_bi(&sq.rng) > 0.0f ? 12 : -12;
    }
    if (last) {                          /* the next note slides: this one lasts until then */
        float to = seq_tie(p, k);
        if (to >= 0.0f) len = to - at + 0.1f;
    }
    {
        uint8_t was[4]; int nwas = sq.nwas;
        for (i = 0; i < 4; i++) was[i] = sq.was[i];
        sq.nwas = 0;
        for (i = 0; i < 4; i++)
            if (p->s[from].n[i]) {
                int g = gr[0][pat].n ? grow_by(0, pat, from, i) : 0, n = clampi(p->s[from].n[i] + g + p->transpose + up, 1, 127);     /* (GROW's) */
                seq_note(n, (float)s->vel * (1.0f / 127.0f) * sq.loud, at + len, s->slide && nwas ? was[sq.nwas < nwas ? sq.nwas : nwas - 1] : 0);
                sq.was[sq.nwas++] = (uint8_t)n;
            }
    }
}
static float seq_ramp(const pat_t *p, int h, int n)      /* RAMP: how loud the h-th of n hits is */
{
    return n < 2 || !p->ramp ? 1.0f : 0.3f + 0.7f * (float)(p->ramp == 1 ? h : n - 1 - h) / (float)(n - 1);
}
static int seq_goes(const step_t *s)     /* CHANCE, or WHEN */
{
    int w = step_when(s->play);
    if (!w) return rng_uni(&sq.rng) * 10.0f < (float)step_chance(s->play);
    return seq_when(w, sq.pass);
}
static int song_on(void) { return dsp_song.on && dsp_song.n >= 1 && dsp_song.n <= NSONG; }
static int song_pat(int i) { return clampi(dsp_song.e[i].pat, 0, NPAT - 1); }
int dsp_first_pat(void) { return song_on() ? song_pat(0) : clampi(dsp_patn, 0, NPAT - 1); }
int dsp_next_pat(void)
{
    int i = sq.sp;
    if (!song_on()) return clampi(dsp_patn, 0, NPAT - 1);
    if (!sq.on) return song_pat(clampi(dsp_song_at, 0, dsp_song.n - 1));
    if (i >= dsp_song.n) i = dsp_song.n - 1;
    if (sq.sr + 1 >= dsp_song.e[i].times) i = i + 1 < dsp_song.n ? i + 1 : 0;
    return song_pat(i);
}
static uint32_t seq_begun;
static void seq_begin(int at)            /* from the top: the pattern chosen, or the song from an entry on */
{
    two_top();
    sq.k = -1; sq.t = sq.beats = 0.0f; sq.sp = sq.sr = 0; sq.pass = sq.nwas = 0;
    drums_begin(); two_begin(); seq_begun++;
    if (song_on()) sq.sp = clampi(at, 0, dsp_song.n - 1);
    sq.pat = song_on() ? song_pat(sq.sp) : clampi(dsp_patn, 0, NPAT - 1);
}
static void seq_onward(void)             /* a pattern played through: the next */
{
    if (!song_on()) { sq.sp = sq.sr = 0; sq.pat = clampi(dsp_patn, 0, NPAT - 1); return; }
    if (sq.sp >= dsp_song.n) sq.sp = dsp_song.n - 1;
    if (++sq.sr >= dsp_song.e[sq.sp].times) { sq.sr = 0; if (++sq.sp >= dsp_song.n) sq.sp = 0; }
    sq.pat = song_pat(sq.sp);
}
static struct { volatile uint32_t starts, stops, sync, frac, inc; } ck;         /* MIDI clock out: phases in 1 / 2^24 of a clock */
static void seq_tick(void)               /* a chunk */
{
    pat_t *p;
    float inc;
    if (dsp_play && !sq.on) {
        if (!sq.cont) seq_begin(dsp_song_at);
        ck.starts++;
        sq.on = 1; sq.cont = 0; sq.reps = 0; sq.skip = -1; sq.rn = 0;
    } else if (!dsp_play && sq.on) {
        while (sq.rn > 0) rec_end(0);    /* (keys still down: recorded as far as here) */
        seq_quiet(); sq.on = 0; sq.ext = 0;
        ck.stops++;
        bass_stop(); two_stop();
        locks_step(0, -1);
        pstep.now = pstep.anew = 0; pstep.goes = 0;
    }
    dsp_view.step = sq.on ? sq.k : -1;
    dsp_view.pat = sq.pat;
    dsp_view.song = sq.on && song_on() ? sq.sp : -1;
    if (!sq.on) return;
    p = &dsp_pat[sq.pat];
    if (p->steps < 1 || p->steps > NSTEP) p->steps = 16;
    if (sq.k + 1 >= p->steps && sq.t >= (float)p->steps) {           /* round again, or on to the pattern chosen meanwhile */
        int i, n = p->steps, was = sq.pat;
        sq.t -= (float)n; sq.rt -= (float)n; sq.k = -1;
        for (i = 0; i < sq.sn; i++) sq.s[i].off -= (float)n;
        seq_onward();
        grow_round(0, was);                 /* (GROW: once a round, before the next begins) */
        sq.pass = sq.pat == was ? sq.pass + 1 : 0;
        if (sq.pat != was) { p = &dsp_pat[sq.pat]; if (p->steps < 1 || p->steps > NSTEP) p->steps = 16; sq.skip = -1; drums_begin(); two_round_end(was); two_begin(); }
    }
    drums_more(sq.beats); two_tick(sq.beats);
    if (vm.mode == M_POLY) seq_offs();   /* (one voice: the next note first, so LEGATO slides into it) */
    if (sq.k + 1 < p->steps && sq.t >= seq_start(p, sq.k + 1)) {
        const step_t *s = &p->s[++sq.k];
        sq.reps = 0;
        drums_step(sq.pat, sq.beats); two_step(sq.pat, sq.beats);
        pstep.goes = sq.skip == sq.k || seq_goes(s);
        punch_step(1);
        if (sq.skip == sq.k) sq.skip = -1;
        else if (pstep.goes && ((s->n[0] && s->len) || locks_on(sq.pat, sq.k))) {
            locks_step(sq.pat, sq.k);    /* (before its notes; a step may have locks and no notes) */
            if (s->n[0] && s->len) {
            sq.reps = step_hits(s->play) - 1; sq.loud = seq_ramp(p, 0, sq.reps + 1);
            sq.rdt = seq_len(p, sq.k) / (float)(sq.reps + 1); sq.rk = sq.k; sq.rt = seq_start(p, sq.k) + sq.rdt;
            seq_hit(p, sq.k, seq_start(p, sq.k), sq.reps ? 0.8f * sq.rdt : 64.0f, !sq.reps);
            }
        } else if (step_when(s->play) >= WH_FILL && s->slide) seq_retie(p, sq.k);
    }
    if (sq.reps > 0 && sq.t >= sq.rt) { int n = step_hits(p->s[sq.rk].play); sq.loud = seq_ramp(p, clampi(n - sq.reps, 0, n - 1), n); seq_hit(p, sq.rk, sq.rt, 0.8f * sq.rdt, sq.reps == 1); sq.rt += sq.rdt; sq.reps--; }
    if (vm.mode != M_POLY) seq_offs();
    inc = bpm * (1.0f / 60.0f) * ((float)CH / SR);
    if (sq.ext) {                        /* in step with the MIDI clock, not only as fast */
        inc += fm_clampf((float)(sq.ext - 1u) / 24.0f - sq.beats, -0.5f, 0.5f) * 0.01f;
        if (++sq.age > (int)(0.5f * SR / CH)) sq.ext = 0;
    }
    inc = fm_maxf(inc, 0.0f);
    sq.beats += inc;
    sq.t += inc * STEPS_A_BEAT[clampi(p->rate, 0, 5)];
}
static __attribute__((noinline)) void seq_near(void)     /* once a block: a millisecond or two don't matter to it, and each chunk's time does */
{
    const pat_t *p = &dsp_pat[sq.pat];
    int k = sq.k;
    if (!sq.on || k < 0) { dsp_view.near = -1; return; }
    if (sq.t - seq_start(p, k) > 0.5f * seq_len(p, k)) k = k + 1 < p->steps ? k + 1 : dsp_next_pat() == sq.pat ? 0 : k;
    dsp_view.near = k | sq.pat << 8 | (int)(seq_begun & 127u) << 16;
}
static void seq_start_over(void)         /* MIDI's start, in its place among the notes: those before it belong to the take before, those after to the new */
{
    while (sq.rn > 0) rec_end(0);
    seq_quiet();
    seq_begin(0);
    ck.starts++;
    sq.on = 1; sq.cont = 0; sq.reps = 0; sq.skip = -1;
}
void dsp_clock(int st)                   /* in the render: MIDI's clock, start, continue and stop */
{
    if (st == 0xFA) { sq.ext = 0; sq.age = 0; dsp_play = 2; sq.fa = 1; if (!dsp_midi(0xFAu, 0u, 0u)) sq.again = 1; }     /* (no room: once those waiting are through) */
    else if (st == 0xFB) { if (!sq.on) { sq.cont = 1; sq.ext = (uint32_t)(sq.beats * 24.0f + 0.5f); sq.age = 0; } dsp_play = 2; }
    else if (st == 0xFC) dsp_play = 0;
    else if (dsp_play == 2) { sq.ext++; sq.age = 0; }
}

/* ---- a pattern's own sound: put here by the main loop before the pattern is due, taken as it begins */
static struct { volatile uint32_t seq; int pat, en; float v[MAXP]; } nx[2] = {{.pat = -1}, {.pat = -1}};        /* the next pattern's; the one MIDI's start begins with */
void dsp_next_sound(int at, int pat, int e, const float *v)
{
    int i;
    nx[at].seq++;
    BARRIER();
    nx[at].pat = pat;
    if (pat >= 0) { nx[at].en = e; for (i = 0; i < MAXP; i++) nx[at].v[i] = v[i]; }
    BARRIER();
    nx[at].seq++;
}
static int start_sound(void) { return nx[1].pat >= 0 && !(nx[1].seq & 1u) && nx[1].pat == dsp_first_pat(); }
/* a block from now: 0 nothing, 1 the pattern with a sound of its own begins in the block after it, 2 in this one */
static int seq_sound_due(int n)
{
    const pat_t *p;
    float left, inc;
    if (nx[0].pat < 0 || (nx[0].seq & 1u) || !dsp_play || sq.cont || sq.fa) return 0;      /* (MIDI's start brings its own) */
    if (nx[0].pat != dsp_next_pat()) return 0;
    if (!sq.on) return 2;
    if (nx[0].pat == sq.pat) return 0;
    p = &dsp_pat[sq.pat];
    inc = bpm * (1.0f / 60.0f) * ((float)n / SR) * STEPS_A_BEAT[clampi(p->rate, 0, 5)];
    left = (float)p->steps - sq.t;
    return left < inc ? 2 : left < 2.0f * inc ? 1 : 0;
}

/* ---- MIDI clock out. The render says where the beat is at each block; a 10 kHz tick runs on from there and sends on time */
static void clock_block(void)            /* the start of a block */
{
    ck.inc = (uint32_t)(bpm * (24.0f / 60.0f / 10000.0f) * 16777216.0f);
    if (sq.on) { float c = sq.beats * 24.0f; ck.frac = (uint32_t)((c - fm_floorf(c)) * 16777215.0f); ck.sync++; }
}
int dsp_tick(void)
{
    static uint32_t starts, stops, sync, ph;
    int go = 0, out = 0;
    if (!dsp_clock_out || sq.ext) { starts = ck.starts; stops = ck.stops; return 0; }     /* (following another's clock: it has its own) */
    if (stops != ck.stops) { stops = ck.stops; out |= 1; }
    if (starts != ck.starts) { starts = ck.starts; sync = ck.sync; out |= 2; ph = 0; go = 1; }
    else {
        ph += ck.inc;
        if (sync != ck.sync) {           /* (a block's start: drawn towards the render's beat, without a jump) */
            int32_t off = (int32_t)((ck.frac - ph) << 8) >> 8;
            sync = ck.sync;
            if (off > 0 || ph > (uint32_t)-(off / 16)) ph += (uint32_t)(off / 16);
        }
        if (ph >= 16777216u) { ph -= 16777216u; go = 1; }
    }
    return out | (go ? 4 : 0);
}

/* ---- recording: every note as it goes to the voices, from the keys or the arpeggiator */
static void rec_put(step_t *s, int note, float vel)
{
    int i;
    for (i = 0; i < 4 && s->n[i] && s->n[i] != note; i++) { }
    if (i == 4) i = 3;
    s->n[i] = (uint8_t)note;
    s->vel = (uint8_t)clampi((int)(vel * 127.0f + 0.5f), 1, 127);
    if (!s->play) s->play = step_play(10, 0, 1);
    dsp_seq_edits++;
}
static void rec_on(int note, float vel)
{
    pat_t *p;
    if (!dsp_rec || note < 1) return;
    if (!sq.on && sq.entry && sq.emv != dsp_seq_moves[sq.ep]) sq.entry = 0;  /* (its step was moved, replaced or emptied: a new one) */
    if (!sq.on && sq.entry == 0) { sq.ep = clampi(dsp_patn, 0, NPAT - 1); sq.emv = dsp_seq_moves[sq.ep]; sq.ec = clampi(dsp_cur, 0, dsp_pat[sq.ep].steps - 1); }
    p = &dsp_pat[sq.on ? sq.pat : sq.ep];
    if (note - p->transpose < 1 || note - p->transpose > 127) return;        /* (a step can't hold it) */
    if (!sq.on) {                        /* stopped: a step at a time, a chord if keys overlap */
        step_t *s;
        int i;
        if (sq.entry == 8) return;
        s = &p->s[sq.ec];                /* (where its first key went, whatever is chosen meanwhile) */
        if (sq.entry++ == 0) { s->n[0] = s->n[1] = s->n[2] = s->n[3] = 0; if (!s->len) s->len = 3; grow_drop(0, sq.ep, sq.ec); }
        for (i = 0; i < sq.entry - 1 && sq.en[i] != note; i++) { }
        if (i < sq.entry - 1) sq.entry--; else sq.en[i] = (uint8_t)note;     /* (a pitch is one note, a key's and MIDI's together: the first let go of ends it, as it does its sound) */
        rec_put(s, note - p->transpose, vel);
        return;
    }
    {
        int k = (int)(sq.t + 0.5f), i;
        step_t *s;
        if (sq.t >= seq_start(p, sq.k + 1) - 0.5f && sq.k + 1 <= p->steps) k = sq.k + 1; else k = sq.k < 0 ? 0 : sq.k;
        if (k > sq.k) sq.skip = k % p->steps;
        k %= p->steps;
        s = &p->s[k];
        if (!s->n[0]) s->len = 2;
        grow_drop(0, sq.pat, k);            /* (GROW's offsets were for the notes that were there) */
        rec_put(s, note - p->transpose, vel);
        /* the same pitch again without a release between (the arpeggiator at a full GATE) ends the one before; those whose step has
         * been moved are done with */
        for (i = sq.rn - 1; i >= 0; i--) if (sq.r[i].note == note || sq.r[i].mv != dsp_seq_moves[sq.r[i].pat]) rec_end(i);
        i = sq.rn;
        if (i < 16) { sq.r[i].note = (uint8_t)note; sq.r[i].step = (uint8_t)k; sq.r[i].pat = (uint8_t)sq.pat; sq.r[i].mv = dsp_seq_moves[sq.pat]; sq.r[i].at = sq.beats; sq.r[i].len = s->len; sq.rn++; }
    }
}
static int seq_entered(void)            /* the step being entered by hand is done: on to the next, if nothing has changed meanwhile */
{
    if (dsp_rec && dsp_patn == sq.ep && dsp_cur == sq.ec && sq.emv == dsp_seq_moves[sq.ep]) { dsp_cur = (dsp_cur + 1) % dsp_pat[clampi(dsp_patn, 0, NPAT - 1)].steps; return 1; }
    return 0;
}
static void rec_off(int note)
{
    int i;
    if (!sq.on) {
        for (i = 0; i < sq.entry && sq.en[i] != note; i++) { }
        if (i == sq.entry) return;       /* (held since before) */
        sq.en[i] = sq.en[--sq.entry];
        if (sq.entry == 0) seq_entered();
        return;
    }
    sq.entry = 0;
    for (i = 0; i < sq.rn; i++) if (sq.r[i].note == note) { rec_end(i); return; }
}
