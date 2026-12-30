/* pump on the FM-1: ORBIT, MODAL, WOB, ZIP, COIL, ACID, OPL and GLOSS in single precision. Copyright (c) 2026 wake. */
#pragma once
#include <stdint.h>
#include "presets.h"

enum { ENG_ORBIT, ENG_MODAL, ENG_WOB, ENG_ZIP, ENG_COIL, ENG_ACID, ENG_OPL, ENG_GLOSS, NENG };
#define TWO_GLOSS_FITS(e) ((e) == ENG_ORBIT || (e) == ENG_WOB || (e) == ENG_ACID || (e) == ENG_OPL)       /* GLOSS as the second track plays beside these of the synth's (two.h) */
#define DSP_CHUNK 32                     /* the control tick, as in the plugins */
#define ORBIT_VOICES 6                   /* the plugins have 8; these are what one core carries */
#define MODAL_VOICES 6
#define WOB_PARTIALS 64                  /* the plugin has up to 256 */
#define ZIP_VOICES 6
#define ZIP_LOOP 2048                    /* the longest loop, samples (the plugin's: 4096) */
#define ZIP_WAVE 116                     /* points of its picture */
#define COIL_VOICES 4
#define OPL_VOICES 8
#define GLOSS_VOICES 6
#define TRAIL 512                        /* points of ORBIT's path (a power of two) */

/* the LFO and the arpeggiator: written by the main loop a float at a time, read by the render */
enum { LF_RATE, LF_DEPTH, LF_TO, LF_SHAPE, LF_NP };      /* TO: 0 nothing, 1 pitch, 2 level, 3 + i the engine's setting i */
enum { LS_SINE, LS_TRI, LS_SAW, LS_SQUARE, LS_RANDOM, LS_DRIFT };
enum { AR_PATTERN, AR_RATE, AR_OCT, AR_GATE, AR_TEMPO, AR_SWING, AR_HOLD, AR_ACCENT, AR_ON, AR_NP };
enum { AP_UP, AP_DOWN, AP_UPDOWN, AP_RANDOM, AP_PLAYED, AP_CHORD };
extern volatile float dsp_lfo[LF_NP], dsp_arp[AR_NP];
/* modulation (mod.h): four connections an engine. from: the drums' strikes, the bass's and the second track's notes, falling in TIME; the same, another
 * place each time (RKICK on); the newest note's strength and key; DRIFT, CHAOS and an LFO, TIME long. to: as LF_TO. All are saved, so none may move */
enum { MF_NONE, MF_KICK, MF_SNARE, MF_HAT, MF_PERC, MF_BASS, MF_TWO, MF_RKICK, MF_RSNARE, MF_RHAT, MF_RPERC, MF_RBASS, MF_RTWO, MF_VEL, MF_KEY, MF_DRIFT, MF_CHAOS, MF_LFO, MF_N };
#define NMOD 4
typedef struct { uint8_t from, to; int8_t depth; uint8_t time; } mod_t;
extern mod_t dsp_mod[NENG][NMOD];
extern volatile int dsp_mod_amount;      /* 0 .. 200 % of their depths */
float dsp_mod_sec(int time);             /* TIME, 0 .. 100, in seconds */
/* the effects */
enum { FX_TIME, FX_FEEDBACK, FX_TONE, FX_MIX, FX_SIZE, FX_DECAY, FX_DAMP, FX_VERB, FX_DRIVE, FX_CRUSH, FX_WARBLE, FX_PING, FX_RING, FX_RFREQ, FX_FLANGE, FX_FRATE, FX_NP };
extern volatile float dsp_fx[FX_NP];
#define FX_DEFAULTS {5.0f, 40.0f, 60.0f, 0.0f, 60.0f, 40.0f, 40.0f, 0.0f, 0.0f, 0.0f, 0.0f, 50.0f, 0.0f, 220.0f, 0.0f, 0.25f}
extern volatile float dsp_tune;                          /* cents */
/* the sequencer: patterns of bytes, edited by the main loop and the recording, played by the render */
#define NPAT 8
#define NSTEP 64
typedef struct { uint8_t n[4], vel : 7, slide : 1, len, play; } step_t;     /* its notes (0 none), slide: they glide from the ones before; len in quarters of a step (0 a rest); play: CHANCE in tenths << 4 | hits, or WHEN << 4 | (hits + 8 & 15) */
static inline int step_hits(int play) { return ((play + 15) & 7) + 1; }
static inline int step_when(int play) { return (play & 15) == 0 || (play & 15) > 8 ? play >> 4 : 0; }          /* 0: by chance */
static inline int step_chance(int play) { return step_when(play) ? 10 : play >> 4; }
static inline uint8_t step_play(int chance, int when, int hits) { return (uint8_t)(when ? when << 4 | (hits + 8 & 15) : chance << 4 | hits); }
enum { WH_ALWAYS, WH_12, WH_22, WH_13, WH_23, WH_33, WH_14, WH_24, WH_34, WH_44, WH_18, WH_88, WH_FIRST, WH_LATER, WH_FILL, WH_NOFILL };        /* a:b, the a-th of every b times round */
typedef struct { uint8_t steps, rate, swing, mutate; int8_t transpose; uint8_t snd_eng : 4, ramp : 4, snd_pre, spare; step_t s[NSTEP]; } pat_t;     /* ramp: a step's several hits, 1 louder and louder, 2 softer and softer; snd_eng: the engine + 1 of the pattern's own sound, 0 none; snd_pre: its preset, spare: a user preset's fingerprint */
/* the drums (drums.h): a byte a step, so an empty one is 0: how hard | (hits - 1) << 2 | (8 - chance in eighths) << 5 */
enum { DR_KICK, DR_SNARE, DR_HAT, DR_PERC, DR_BASS, NLANE, NDRUM = DR_BASS };      /* the bass: a lane as theirs, a voice of its own (bass_set_t), and each step its note */
/* a drum's knobs, -100 .. 100, 0 as the kit has it: what a lock calls them (so none may move), and after them what else a step may have of its own */
enum { DK_TUNE, DK_DECAY, DK_TONE, DK_LEVEL, DK_SWEEP, DK_FALL, DK_FM, DK_RATIO, DK_MIX, DK_CUT, DK_RES, DK_TYPE, DK_DRIVE, DK_CRUSH, DK_BURST, DK_PAN, DK_NP,
       DL_KIT = DK_NP, DL_WHEN, DL_BDRIVE, DL_HOLD, DL_PUNCH, DL_BFALL, DL_NP };
enum { DS_NONE, DS_SOFT, DS_HIT, DS_ACCENT };
#define DS_HITS(s) (((s) >> 2 & 7u) + 1u)
#define DS_CHANCE(s) (8u - ((s) >> 5 & 7u))
#define NKIT 16
extern const char *const KIT_NAME[NKIT];
#define NDLOCK 96                        /* the drums' locks, a pattern: 1 << 31 | lane << 19 | which << 14 | step << 8 | value */
typedef struct { uint8_t len, spare[3], s[NLANE][NSTEP], note[NSTEP]; uint32_t lock[NDLOCK]; } drum_pat_t;      /* note: the bass's in each step, 0: PITCH's */
static inline uint32_t drum_lock(int lane, int which, int step, int v) { return 1u << 31 | (uint32_t)lane << 19 | (uint32_t)which << 14 | (uint32_t)step << 8 | (uint32_t)(v & 255); }
static inline int drum_lock_at(const drum_pat_t *p, int lane, int which, int step)      /* its place, -1 none */
{
    int i;
    for (i = 0; i < NDLOCK; i++) if (p->lock[i] >> 8 == drum_lock(lane, which, step, 0) >> 8) return i;
    return -1;
}
typedef struct { uint8_t kit[NDRUM], pump, level, mute; int8_t knob[NDRUM][DK_NP]; } drum_set_t;
#define BASS_LO 17                       /* F0 .. G4: the keyboard's 27 keys, an octave down and up */
#define BASS_HI 67
typedef struct { uint8_t pitch, drive, hold, punch, fall, mute; int8_t decay, level; } bass_set_t;       /* pitch: the note of steps without one; hold: quarters of a step at full level; mute: only as saved */
#define BASS_DEFAULTS {36, 45, 2, 45, 30, 0, 0, 0}
/* as r26 saves them. The kick's in the low two bits, then for each other lane how its own differs from that (XOR), so 0 .. 3 is one kit for all, as it was saved before r26 */
static inline int drum_kit(uint8_t kit, int n) { return (kit ^ (n ? kit >> 2 * n : 0)) & 3; }
static inline uint8_t drum_kit_set(uint8_t kit, int n, int to)
{
    int i, k[NDRUM], b;
    for (i = 0; i < NDRUM; i++) k[i] = i == n ? to : drum_kit(kit, i);
    for (b = k[0], i = 1; i < NDRUM; i++) b |= (k[i] ^ k[0]) << 2 * i;
    return (uint8_t)b;
}
extern drum_pat_t dsp_drum[NPAT];
extern drum_set_t dsp_kit;
extern bass_set_t dsp_bass;
extern volatile uint16_t dsp_dhand;      /* set before the next two while stopped: the step it is written into, as dat (0xFFFF none) */
void dsp_drum_key(int lane, int vel);    /* main loop */
void dsp_bass_key(int note, int vel);    /* note 0: PITCH's */
void dsp_drum_step(int lane, int pat, int step, int vel);       /* as that step has it, locks and all */
#define NSONG 31
typedef struct { uint8_t n, on; struct { uint8_t pat, times; } e[NSONG]; } song_t;        /* on: PLAY goes through it */
extern pat_t dsp_pat[NPAT];
extern song_t dsp_song;
extern volatile int dsp_song_at;                         /* where PLAY begins in it */
int dsp_next_pat(void);                                  /* the pattern that comes after the one playing; stopped: the one PLAY begins with */
int dsp_first_pat(void);                                 /* the one MIDI's start begins with */
void dsp_next_sound(int at, int pat, int e, const float *v);     /* the sound of the next (at 0) or the first (1), ready before it is due (main loop); pat -1: none */
int dsp_brought(void);                                   /* what plays: 1 or 2, such a sound (at + 1); 0, dsp_set's, or one is on its way */
extern volatile int dsp_clock_out;
int dsp_tick(void);                                      /* 10 kHz, MIDI clock out: what to send now, 1 stop, 2 start, 4 a clock, in this order */
enum { PU_LOW, PU_HIGH, PU_CRUSH, PU_GATE8, PU_GATE16, PU_RING, PU_LINE, PU_STUT = PU_LINE, PU_REV = PU_STUT + 4, PU_TAPE, PU_HALF, PU_N };    /* the punch-ins (punch.h); from PU_LINE on they work in the delay's line */
extern volatile uint32_t dsp_punch;      /* those whose keys are down, a bit each */
extern volatile int dsp_fill;            /* a fill is held: WHEN's FILL */
extern volatile int dsp_play, dsp_rec, dsp_cur, dsp_patn;       /* dsp_play 1 the button's, 2 MIDI's; dsp_cur the step to enter next */
extern volatile uint32_t dsp_seq_moves[NPAT];            /* goes up when steps are moved or replaced (SHIFT, DICE, emptied) */
extern volatile uint32_t dsp_seq_edits;                  /* goes up with every note recorded */
/* GROW (grow.h): a pattern changes a note or two each time round and keeps it; HOME pulls it back. Main loop: dsp_grow, dsp_grow_do */
enum { GW_NOTES, GW_OCTAVES, GW_BOTH };  /* WAY: another of the pattern's notes, an octave, either */
enum { GD_NONE, GD_KEEP, GD_HOME };      /* KEEP: what has grown is written into the pattern; HOME: it is all back at once */
extern uint8_t dsp_grow[NPAT][3], dsp_grow2[NPAT][3];   /* GROW, HOME, WAY of each pattern; 2: the second track's */
extern volatile uint8_t dsp_grow_do[NPAT], dsp_grow2_do[NPAT];
extern volatile uint32_t dsp_grow_kept;  /* goes up when KEEP has written a pattern, either track's */
int dsp_grown_n(int pat);                /* how many of its notes have moved (the synth's track) */
int dsp_grown(int pat, int i, int *step, int *which, int *by);
int dsp_grown_on_n(int t, int pat);      /* the same for track t: 0 the synth's, 1 the second */
int dsp_grown_on(int t, int pat, int i, int *step, int *which, int *by);
void dsp_clock(int st);                                  /* render context: MIDI's F8, FA, FB, FC */
/* parameter locks (locks.h) */
#define NLOCK 116                        /* a pattern */
/* a setting's number, as it stands in what is saved, so none may move: the first five engines' settings, MAXP each; the first
 * twelve of the effects'; the LFO's four; ACID's; the later effects'; OPL's; GLOSS's; and on from LOCK_IDS what comes after */
#define LOCK_FX(i) ((i) < 12 ? 280 + (i) : 340 + (i))
#define LOCK_LFO(i) (292 + (i))
#define LOCK_ENG(e, i) (((e) < 5 ? (e) * MAXP : (e) == ENG_ACID ? 296 : (e) == ENG_OPL ? 368 : 424) + (i))
#define LOCK_PUNCH (424 + MAXP)           /* a step's punch-ins, a bit each (PU_): one lock a step for all of them, and for that step alone */
#define LOCK_PUNCH_AT (LOCK_PUNCH + 1)    /* and those of them that were pressed there: they begin anew each time round, though the step before has them too */
#define LOCK_IDS (LOCK_PUNCH_AT + 1)
_Static_assert(LOCK_PUNCH == 480, "a lock's number is saved");
enum { LK_FX = -2, LK_LFO = -3, LK_PUNCH = -4, LK_NONE = -1 };
static inline int lock_what(int id, int *i)      /* whose it is: an engine, LK_FX, LK_LFO; and *i which of theirs */
{
    *i = 0;
    if (id < 0 || id >= LOCK_IDS) return LK_NONE;
    if (id < 280) { *i = id % MAXP; return id / MAXP; }
    if (id < 292) { *i = id - 280; return LK_FX; }
    if (id < 296) { *i = id - 292; return LK_LFO; }
    if (id < 296 + MAXP) { *i = id - 296; return ENG_ACID; }
    if (id >= LOCK_PUNCH) { *i = id - LOCK_PUNCH; return LK_PUNCH; }
    if (id >= 424) { *i = id - 424; return ENG_GLOSS; }
    if (id >= 368) { *i = id - 368; return ENG_OPL; }
    *i = id - 340; return id < 340 + FX_NP ? LK_FX : LK_NONE;
}
extern const pspec_t LF_SPEC[LF_NP], FX_SPEC[FX_NP];
extern uint32_t dsp_lock[NPAT][NLOCK];
/* the second track (two.h): ACID or OPL, its own notes and locks in every pattern */
extern pat_t dsp_pat2[NPAT];
extern uint32_t dsp_lock2[NPAT][NLOCK];
extern volatile uint32_t dsp_two_moves[NPAT];
extern volatile int dsp_two_level, dsp_two_mute, dsp_two_fx;     /* 0 .. 100; fx: through the effects */
void dsp_two(int e, const float *v, int fresh);         /* main loop: its engine (-1 none) and settings */
void dsp_two_key(int note, int vel);     /* as dsp_key */
extern volatile uint32_t dsp_lock_edits; /* goes up with every change to them */
const pspec_t *lock_spec(int id);        /* 0: there is no such setting, or it can't be locked */
uint32_t lock_word(int id, int step, float v);
float lock_value(uint32_t w);
float spec_norm(const pspec_t *s, float v);              /* a setting's value <-> 0..1 along its knob */
float spec_value(const pspec_t *s, float n);
void dsp_init(void);
/* main loop: play these settings from the next block on (another engine or preset: after a short fade) */
void dsp_set(int e, const float *v, int fresh);
void dsp_key(int note, int vel);         /* main loop: vel 0 = off */
int dsp_midi(uint32_t st, uint32_t d1, uint32_t d2);    /* render context; 0: no room, it didn't get in */
void dsp_render(float *l, float *r, int n);             /* render context; n a multiple of DSP_CHUNK */
void dsp_bpm(float b);                   /* WOB's clock */
typedef struct {
    volatile int on, kern, rest;              /* measuring; which small loop + 1, instead of the sound */
    volatile uint32_t sum, n, most, us;  /* the blocks since on, in 1/24 us; the loop's best, us */
} dsp_speed_t;
extern dsp_speed_t dsp_speed;
void dsp_took(uint32_t ticks);           /* the render, after each block: how long it took */
#ifdef PLAT_HOST
int dsp_held(int what);
#endif
void dsp_voice_cap(int cap);             /* new notes keep to this many voices */
void dsp_panic(void);

/* what the screen reads: written by the render, a torn read only misplaces a pixel */
typedef struct {
    volatile int playing, voices;       /* playing: the engine */
    volatile float level, lfo;           /* lfo: where it is, -1..1 */
    volatile uint32_t sounds;            /* goes up when a pattern has brought its sound */
    volatile int song;                   /* where in the song, -1 not in it */
    volatile int step, pat, fx;               /* the sequencer's step, -1 stopped; an effect is on */
    volatile int near;                   /* the step whose beginning is nearest, with its pattern << 8 and how often PLAY has begun << 16 (in one word, so of one moment); -1 stopped */
    volatile uint32_t punch;             /* the punch-ins sounding: keys and steps */
    volatile int dstep;                  /* the drums' step */
    volatile uint32_t dhit[NLANE];       /* and each one's strikes so far, */
    volatile uint16_t dat[NLANE];        /* and where its last was: the pattern << 6 | the step, 0xFFFF nowhere */
    volatile uint32_t arps;              /* the arpeggiator's steps so far */
    float trail[TRAIL][3];               /* ORBIT: the newest voice's path, centred and scaled */
    volatile uint32_t trail_w;
    volatile float chaos;
    volatile float mlev[48], mrat[48];   /* MODAL: the newest voice's modes */
    volatile int nm;
    volatile float plev[WOB_PARTIALS + 1];   /* WOB: each partial's level, 1-based */
    volatile float wob, cut, f0;
    volatile float zw[ZIP_WAVE];         /* ZIP: the newest voice's loop, its peak at 1 */
    volatile int zlen;
    volatile uint32_t zgrab;             /* loops grabbed so far */
    volatile float clev[COIL_VOICES];    /* COIL: each voice's level; OPL: its two operators' */
    volatile uint32_t chit[COIL_VOICES]; /* and its kicks so far, */
    volatile uint8_t cnote[COIL_VOICES]; /* and its note */
    volatile uint32_t anotes, mnotes;    /* ACID's and MODAL's notes so far */
    volatile float ares, aacc;           /* ACID: RESO as it plays, 0..1, and how much of an accent the last note is */
    volatile uint8_t object;             /* MODAL: its MODEL as it plays */
    volatile uint32_t onotes;            /* OPL: its notes so far, and its operators' settings as they play */
    volatile struct { uint8_t wave[2], ratio[2], fixed[2], add, fb; } oset;
    volatile int tstep;                  /* the second track's step, -1 stopped, */
    volatile uint32_t tnotes;            /* and its notes so far */
    volatile uint32_t gnotes;            /* GLOSS's */
    volatile int8_t mod[NMOD];           /* where the connections are, %: 0..100, or -100..100 */
} dsp_view_t;
extern dsp_view_t dsp_view;
