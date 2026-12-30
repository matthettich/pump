/* pump on the FM-1: ORBIT, MODAL, WOB, ZIP, COIL, ACID and OPL, their controls and their pictures. Copyright (c) 2026 wake.
 *
 *   PRESET    every preset of every engine, one list: the engine changes as you pass from one to the next
 *   ALGO      the next engine
 *   SELECT    the page of four settings on K1..K4 (ENV: straight to the envelope page and back)
 *   OCT- OCT+ octave          SAVE  keep this sound for the next power-on          HOME  the preset as it was
 * Part of fm1-base's unity build: gfx.c and announce.c are in scope. dsp.c is a unit of its own. */
#include <stddef.h>
#include "dsp.h"
#include "fastmath.h"

static const char *const ENG_NAME[NENG] = {"ORBIT", "MODAL", "WOB", "ZIP", "COIL", "ACID", "OPL", "GLOSS"};
static const pspec_t *const SPEC[NENG] = {OR_SPEC, MO_SPEC, WO_SPEC, ZI_SPEC, CO_SPEC, AC_SPEC, OL_SPEC, GS_SPEC};
static const preset_t *const PRE[NENG] = {OR_PRESET, MO_PRESET, WO_PRESET, ZI_PRESET, CO_PRESET, AC_PRESET, OL_PRESET, GS_PRESET};
static const int NPRE[NENG] = {OR_NPRESET, MO_NPRESET, WO_NPRESET, ZI_NPRESET, CO_NPRESET, AC_NPRESET, OL_NPRESET, GS_NPRESET};
#define NPAGE 4
static const char *const PAGE_NAME[NENG][NPAGE] = {
    {"MAIN", "SHAPE", "MOTION", "ENVELOPE"}, {"MAIN", "OBJECT", "EXCITER", "OUT"}, {"MAIN", "SPECTRUM", "WOBBLE", "ENVELOPE"},
    {"MAIN", "FRAME", "LOOP", "ENVELOPE"}, {"MAIN", "SPRING", "KICK", "RING"},
    {"MAIN", "ACCENT", "VOICE", "ENVELOPE"},
    {"MAIN", "OP 1", "OP 2", "ENVELOPE"},
    {"MAIN", "PITCH", "DIRT", "ENVELOPE"}};
static const uint8_t PAGE[NENG][NPAGE][4] = {
    {{OR_CHAOS, OR_SYNC, OR_CUTOFF, OR_RESO}, {OR_SYSTEM, OR_AXIS, OR_WIDTH, OR_DRIVE},
     {OR_ENV_CHAOS, OR_ENV_CUT, OR_MOD_DECAY, OR_DRIFT_CHAOS}, {OR_ATTACK, OR_DECAY, OR_SUSTAIN, OR_RELEASE}},
    {{MO_MATERIAL, MO_DECAY, MO_HARDNESS, MO_POSITION}, {MO_MODEL, MO_MODES, MO_STRETCH, MO_BRIGHT},
     {MO_EXCITER, MO_NOISE, MO_PRESSURE, MO_VIBRATO}, {MO_DAMP, MO_SPREAD, MO_VELOCITY, MO_VOLUME}},
    {{WO_CUTOFF, WO_RES, WO_WOB_CUT, WO_WOB_RATE}, {WO_SHAPE, WO_MORPH, WO_DETUNE, WO_DRIVE},
     {WO_WOB_SHAPE, WO_WOB_MORPH, WO_WOB_VOWEL, WO_FORMANT}, {WO_FILTER_ENV, WO_FILTER_DECAY, WO_DECAY, WO_RELEASE}},
    {{ZI_SOURCE, ZI_POSITION, ZI_LOOP, ZI_PITCH_MODE}, {ZI_SPRAY, ZI_SHIMMER, ZI_TILT, ZI_HIGH},
     {ZI_REFRESH, ZI_REFRESH_HOPS, ZI_EDGE, ZI_GRIT}, {ZI_ATTACK, ZI_RELEASE, ZI_CUTOFF, ZI_RESO}},
    {{CO_HARMONIC, CO_TENSION, CO_SPREAD, CO_DECAY}, {CO_MODEL, CO_DRIP, CO_TONE, CO_WOBBLE},
     {CO_EXCITE, CO_VELOCITY, CO_WIDTH, CO_VOLUME}, {CO_DECAY, CO_RELEASE, CO_OCTAVE, CO_VOICES}},
    {{AC_CUTOFF, AC_RES, AC_ENV_MOD, AC_DECAY}, {AC_ACCENT, AC_SLIDE, AC_WAVE, AC_DRIVE},
     {AC_MODEL, AC_SUB, AC_OSC2, AC_DETUNE}, {AC_ATTACK, AC_SUSTAIN, AC_RELEASE, AC_VOLUME}},
    {{OL_OP1_LEVEL, OL_FEEDBACK, OL_OP1_RATIO, OL_OP1_DECAY}, {OL_OP1_WAVE, OL_OP1_ATTACK, OL_OP1_SUSTAIN, OL_OP1_FINE},
     {OL_OP2_WAVE, OL_OP2_RATIO, OL_ALGORITHM, OL_VOLUME}, {OL_OP2_ATTACK, OL_OP2_DECAY, OL_OP2_SUSTAIN, OL_OP2_RELEASE}},
    {{GS_CTL_A, GS_CTL_B, GS_CTL_C, GS_CTL_D}, {GS_MACHINE, GS_PITCH_ENV, GS_PITCH_TIME, GS_CUTOFF},
     {GS_DRIVE, GS_CRUSH_BITS, GS_CRUSH_RATE, GS_WIDTH}, {GS_ATTACK, GS_DECAY, GS_SUSTAIN, GS_RELEASE}}};
/* GLOSS's four controls are other ones in each machine */
static const char *const GLOSS_CTL[7][4] = {{"RATIO", "INDEX", "FEEDBACK", "BOUNCE"}, {"WAVE", "PULSE W", "SYNC", "RING"}, {"VOWEL", "SIZE", "BREATH", "MOVE"}, {"DETUNE", "MIX", "SHAPE", "OCTAVE"},
    {"WAVE", "BITS", "FOLD", "WARP"}, {"DAMP", "BRIGHT", "STRETCH", "BODY"}, {"CHIRP", "TIME", "WET", "FIZZ"}};

/* the other pages, by their button: every setting of the engine in turn (EDIT), the LFO, the arpeggiator ... */
enum { V_SOUND, V_EDIT, V_LFO, V_ARP, V_FX, V_GLO, V_SEQ, V_DRUM };
static const char *const AR_PATTERNS[] = {"UP", "DOWN", "UP+DOWN", "RANDOM", "PLAYED", "CHORD"};
static const char *const AR_RATES[] = {"1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"};
static const char *const OFF_ON[] = {"OFF", "ON"};
static const pspec_t AR_SPEC[AR_NP] = {{"PATTERN", 0.0f, 5.0f, 1.0f, 0, 1, 0, AR_PATTERNS}, {"RATE", 0.0f, 5.0f, 1.0f, 0, 1, 0, AR_RATES},
    {"OCTAVES", 1.0f, 4.0f, 1.0f, 0, 1, 0, 0}, {"GATE", 5.0f, 100.0f, 1.0f, 0, 0, 1, 0}, {"TEMPO", 40.0f, 240.0f, 1.0f, 0, 1, 0, 0},
    {"SWING", 0.0f, 60.0f, 1.0f, 0, 0, 1, 0}, {"HOLD", 0.0f, 1.0f, 1.0f, 0, 1, 0, OFF_ON}, {"ACCENT", 0.0f, 100.0f, 1.0f, 0, 0, 1, 0}, {"ON", 0.0f, 1.0f, 1.0f, 0, 1, 0, OFF_ON}};
enum { GL_TEMPO, GL_CHANNEL, GL_TOUCH, GL_TUNE, GL_NP };         /* (TEMPO: the arpeggiator's, one for all) */
static const char *const GL_CH[] = {"ALL", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16"};
static const pspec_t GL_SPEC[GL_NP] = {{"TEMPO", 40.0f, 240.0f, 1.0f, 0, 1, 0, 0}, {"MIDI CH", 0.0f, 16.0f, 1.0f, 0, 1, 0, GL_CH},
    {"TOUCH", -5.0f, 5.0f, 1.0f, 0, 1, 0, 0}, {"TUNE", -100.0f, 100.0f, 1.0f, 0, 1, 0, 0}};
/* the sequencer's: a step's, then the pattern's (their values are read from its bytes for the page and written back) */
enum { SQ_STEP, SQ_NOTE, SQ_LENGTH, SQ_VEL, SQ_STEP2, SQ_CHANCE, SQ_HITS, SQ_SHIFT, SQ_STEP3, SQ_SLIDE, SQ_WHEN, SQ_RAMP, SQ_PATTERN, SQ_STEPS, SQ_RATE, SQ_SWING, SQ_TEMPO, SQ_TRANSP, SQ_MUTATE, SQ_DICE,
    SQ_POS, SQ_SPAT, SQ_TIMES, SQ_PLAYS, SQ_SOUND, SQ_ACID, SQ_EUCLID, SQ_ROOT, SQ_GROW, SQ_HOME, SQ_WAY, SQ_KEEP, SQ_NP };
static const char *const SQ_WHENS[] = {"ALWAYS", "1 OF 2", "2 OF 2", "1 OF 3", "2 OF 3", "3 OF 3", "1 OF 4", "2 OF 4", "3 OF 4", "4 OF 4", "1 OF 8", "8 OF 8", "FIRST", "NOT 1ST", "FILL", "NO FILL"};
static const char *const SQ_RAMPS[] = {"OFF", "RISE", "FALL"};
static const char *const SQ_PLAY[] = {"PATTERN", "SONG"};
static const char *const SQ_WAYS[] = {"NOTES", "OCTAVES", "BOTH"};
static const pspec_t SQ_SPEC[SQ_NP] = {{"STEP", 1.0f, NSTEP, 1.0f, 0, 1, 0, 0}, {"NOTE", 0.0f, 127.0f, 1.0f, 0, 1, 0, 0}, {"LENGTH", 0.0f, 64.0f, 1.0f, 0, 1, 0, 0},
    {"VELOCITY", 1.0f, 127.0f, 1.0f, 0, 1, 0, 0}, {"STEP", 1.0f, NSTEP, 1.0f, 0, 1, 0, 0}, {"CHANCE", 0.0f, 10.0f, 1.0f, 0, 1, 0, 0}, {"HITS", 1.0f, 8.0f, 1.0f, 0, 1, 0, 0},
    {"SHIFT", -1.0f, 1.0f, 1.0f, 0, 1, 0, 0},
    {"STEP", 1.0f, NSTEP, 1.0f, 0, 1, 0, 0}, {"SLIDE", 0.0f, 1.0f, 1.0f, 0, 1, 0, OFF_ON}, {"WHEN", 0.0f, 15.0f, 1.0f, 0, 1, 0, SQ_WHENS}, {"RAMP", 0.0f, 2.0f, 1.0f, 0, 1, 0, SQ_RAMPS}, {"PATTERN", 1.0f, NPAT, 1.0f, 0, 1, 0, 0}, {"STEPS", 1.0f, NSTEP, 1.0f, 0, 1, 0, 0}, {"RATE", 0.0f, 5.0f, 1.0f, 0, 1, 0, AR_RATES},
    {"SWING", 0.0f, 60.0f, 1.0f, 0, 1, 1, 0}, {"TEMPO", 40.0f, 240.0f, 1.0f, 0, 1, 0, 0}, {"TRANSP", -24.0f, 24.0f, 1.0f, 0, 1, 0, 0}, {"MUTATE", 0.0f, 100.0f, 1.0f, 0, 1, 1, 0}, {"DICE", -1.0f, 1.0f, 1.0f, 0, 1, 0, 0},
    {"POS", 1.0f, NSONG, 1.0f, 0, 1, 0, 0}, {"PATTERN", 0.0f, NPAT, 1.0f, 0, 1, 0, 0}, {"TIMES", 1.0f, 16.0f, 1.0f, 0, 1, 0, 0}, {"PLAY", 0.0f, 1.0f, 1.0f, 0, 1, 0, SQ_PLAY},
    {"SOUND", 0.0f, 1.0f, 1.0f, 0, 1, 0, 0}, {"ACID", -1.0f, 1.0f, 1.0f, 0, 1, 0, 0}, {"EUCLID", 0.0f, NSTEP, 1.0f, 0, 1, 0, 0}, {"ROOT", 24.0f, 60.0f, 1.0f, 0, 1, 0, 0},
    {"GROW", 0.0f, 100.0f, 1.0f, 0, 1, 1, 0}, {"HOME", 0.0f, 100.0f, 1.0f, 0, 1, 1, 0}, {"WAY", 0.0f, 2.0f, 1.0f, 0, 1, 0, SQ_WAYS}, {"KEEP", -1.0f, 1.0f, 1.0f, 0, 1, 0, 0}};
/* the drums' */
enum { DG_TUNE, DG_DECAY, DG_TONE, DG_LEVEL, DG_STEP, DG_HITS, DG_CHANCE, DG_SHIFT, DG_KIT, DG_PUMP, DG_VOLUME, DG_SOUND, DG_DICE, DG_EUCLID, DG_MUTE, DG_LENGTH, DG_PITCH, DG_DRIVE, DG_OWN, DG_HOLD, DG_PUNCH, DG_BFALL,
    DG_SWEEP, DG_FALL, DG_FM, DG_RATIO, DG_MIX, DG_CUT, DG_RES, DG_TYPE, DG_GRIT, DG_CRUSH, DG_BURST, DG_PAN, DG_NP };        /* (from SWEEP on in the order of DK_SWEEP) */
static const pspec_t DG_SPEC[DG_NP] = {{"TUNE", -100.0f, 100.0f, 1.0f, 0, 1, 1, 0}, {"DECAY", -100.0f, 100.0f, 1.0f, 0, 1, 1, 0}, {"TONE", -100.0f, 100.0f, 1.0f, 0, 1, 1, 0}, {"LEVEL", -100.0f, 100.0f, 1.0f, 0, 1, 1, 0},
    {"STEP", 1.0f, NSTEP, 1.0f, 0, 1, 0, 0}, {"HITS", 1.0f, 8.0f, 1.0f, 0, 1, 0, 0}, {"CHANCE", 1.0f, 23.0f, 1.0f, 0, 1, 0, 0}, {"SHIFT", -1.0f, 1.0f, 1.0f, 0, 1, 0, 0},
    {"KIT", 0.0f, NKIT - 1, 1.0f, 0, 1, 0, KIT_NAME}, {"PUMP", 0.0f, 100.0f, 1.0f, 0, 1, 1, 0}, {"VOLUME", 0.0f, 100.0f, 1.0f, 0, 1, 1, 0}, {"SOUND", 0.0f, NKIT - 1, 1.0f, 0, 1, 0, KIT_NAME},
    {"DICE", -1.0f, 1.0f, 1.0f, 0, 1, 0, 0}, {"EUCLID", 0.0f, NSTEP, 1.0f, 0, 1, 0, 0}, {"MUTE", 0.0f, 1.0f, 1.0f, 0, 1, 0, OFF_ON}, {"LENGTH", 1.0f, NSTEP, 1.0f, 0, 1, 0, 0},
    {"PITCH", BASS_LO, BASS_HI, 1.0f, 0, 1, 0, 0}, {"DRIVE", 0.0f, 100.0f, 1.0f, 0, 1, 1, 0}, {"NOTE", BASS_LO, BASS_HI, 1.0f, 0, 1, 0, 0},
    {"HOLD", 0.0f, 64.0f, 1.0f, 0, 1, 0, 0}, {"PUNCH", 0.0f, 100.0f, 1.0f, 0, 1, 1, 0}, {"FALL", 0.0f, 100.0f, 1.0f, 0, 1, 1, 0},
#define DG_K(n) {n, -100.0f, 100.0f, 1.0f, 0, 1, 1, 0}
    DG_K("SWEEP"), DG_K("FALL"), DG_K("FM"), DG_K("RATIO"), DG_K("MIX"), DG_K("CUT"), DG_K("RES"), DG_K("TYPE"), DG_K("DRIVE"), DG_K("CRUSH"), DG_K("BURST"), DG_K("PAN")};
static const char *const LANE_NAME[NLANE] = {"KICK", "SNARE", "HAT", "PERC", "BASS"};
/* the pages, four a page: a drum's, the bass's */
static const int8_t DRUM_PAGE[28] = {DG_TUNE, DG_DECAY, DG_TONE, DG_LEVEL, DG_STEP, DG_HITS, DG_CHANCE, DG_SHIFT, DG_KIT, DG_PUMP, DG_VOLUME, DG_SOUND, DG_DICE, DG_EUCLID, DG_MUTE, DG_LENGTH,
    DG_SWEEP, DG_FALL, DG_FM, DG_RATIO, DG_MIX, DG_CUT, DG_RES, DG_TYPE, DG_GRIT, DG_CRUSH, DG_BURST, DG_PAN};
static const int8_t BASS_PAGE[20] = {DG_PITCH, DG_DECAY, DG_DRIVE, DG_LEVEL, DG_STEP, DG_OWN, DG_HITS, DG_CHANCE, DG_KIT, DG_PUMP, DG_VOLUME, DG_SHIFT, DG_DICE, DG_EUCLID, DG_MUTE, DG_LENGTH, DG_HOLD, DG_PUNCH, DG_BFALL, -1};
static const pspec_t SPEED_SPEC = {"SPEED", 0.0f, 1.0f, 1.0f, 0, 1, 0, OFF_ON};       /* (as wide as the page has room for) */
static const pspec_t CLOCK_SPEC = {"CLK OUT", 0.0f, 1.0f, 1.0f, 0, 1, 0, OFF_ON};
/* the second track's: which of ACID's, OPL's and GLOSS's presets, 0 none */
enum { TW_SOUND, TW_LEVEL, TW_MUTE, TW_FX, TW_CH, TW_NP };
static const pspec_t TW_SPEC[TW_NP] = {{"SOUND", 0.0f, AC_NPRESET + OL_NPRESET + GS_NPRESET, 1.0f, 0, 1, 0, 0}, {"LEVEL", 0.0f, 100.0f, 1.0f, 0, 1, 1, 0}, {"MUTE", 0.0f, 1.0f, 1.0f, 0, 1, 0, OFF_ON},
    {"EFFECTS", 0.0f, 1.0f, 1.0f, 0, 1, 0, OFF_ON}, {"T2 CH", 1.0f, 16.0f, 1.0f, 0, 1, 0, 0}};
/* modulation (mod.h): a connection's four, and the page that makes them */
enum { MD_FROM, MD_DEPTH, MD_TO, MD_TIME, MD_NP };
enum { MK_DICE, MK_AMOUNT, MK_DRUMS, MK_NP };
static const char *const MF_NAME[MF_N] = {"OFF", "KICK", "SNARE", "HAT", "PERC", "BASS", "TRACK 2", "KICK ?", "SNARE ?", "HAT ?", "PERC ?", "BASS ?", "T2 ?", "VELOCITY", "KEY", "DRIFT", "CHAOS", "LFO 2"};
static const pspec_t MD_SPEC[MD_NP] = {{"FROM", 0.0f, MF_N - 1, 1.0f, 0, 1, 0, MF_NAME}, {"DEPTH", -100.0f, 100.0f, 1.0f, 0, 1, 1, 0}, {"MOVES", 0.0f, 2.0f + MAXP, 1.0f, 0, 1, 0, 0}, {"TIME", 0.0f, 100.0f, 1.0f, 0, 1, 0, 0}};
static const pspec_t MK_SPEC[MK_NP] = {{"DICE", -1.0f, 1.0f, 1.0f, 0, 1, 0, 0}, {"AMOUNT", 0.0f, 200.0f, 1.0f, 0, 1, 1, 0}, {"DRUMS", 0.0f, 100.0f, 1.0f, 0, 1, 1, 0}};
static const int NPS[NENG] = {OR_NP, MO_NP, WO_NP, ZI_NP, CO_NP, AC_NP, OL_NP, GS_NP};

#define SET_MAGIC 0x504D5035u            /* "PMP5" */
#define SET_MAGIC4 0x504D5034u           /* "PMP4": without fx2[] */
#define SET_MAGIC3 0x504D5033u           /* "PMP3": without more[] */
#define SET_MAGIC2 0x504D5032u           /* "PMP2": without the effects, GLO and the pattern */
#define SET_MAGIC1 0x504D5031u           /* "PMP1": without the LFO and the arpeggiator */
typedef struct {
    uint32_t magic;
    int8_t octave;
    uint8_t eng, preset, page;
    float v[MAXP];                       /* the sound itself, so a tweaked preset is kept */
    float lfo[LF_NP], arp[AR_NP];
    float fx[12], glo[GL_NP];
    int32_t pat;
    float more[4];                       /* MORE_ */
    float fx2[FX_NP - 12];               /* the effects' from RING on */
} settings_t;
static float speed_on;                   /* the speed test's knob */
enum { MORE_CLOCK, MORE_USER };          /* MORE_USER: the fingerprint of the user preset playing (0: not said) */
#define PAT_MAGIC 0x31544150u            /* "PAT1" */
typedef struct { uint32_t magic; pat_t p[NPAT]; song_t song; } patterns_t;           /* (r11 and before: without the song) */
#define LOCK_MAGIC 0x324B434Cu           /* "LCK2" */
#define LOCK_MAGIC1 0x314B434Cu          /* "LCK1": without sum (r5) */
/* sum: of each pattern saved with them. The two objects are written one after the other: if the power goes in between, the
 * locks of a pattern that isn't the one they were made for are dropped rather than played on the wrong steps */
typedef struct { uint32_t magic; uint32_t w[NPAT][NLOCK]; uint32_t sum[NPAT]; } locks_t;
_Static_assert(sizeof(locks_t) <= PLAT_STORE_MAX, "the locks fit one object");
_Static_assert(sizeof(patterns_t) <= PLAT_STORE_MAX, "the patterns fit one object");
static settings_t set;
static float *set_fx(int i) { return i < 12 ? &set.fx[i] : &set.fx2[i - 12]; }
static uint8_t dirty;
static uint32_t grow_seen;                /* dsp_grow_kept, as last looked at */
static struct { uint8_t view, sub; } pg;      /* the page shown when it isn't one of the sound's four, and which of its own */
static int unused(int e, int i) { return e == ENG_COIL && (i == CO_TANK || i == CO_GRIT); }      /* (nothing here plays them) */
typedef struct { uint8_t eng1, preset, level, mute, fx, ch, spare[2]; } two_set_t;       /* eng1: the engine + 1, 0 none */
#define TWO_DEFAULTS {0, 0, 80, 0, 1, 2, {0, 0}}
static two_set_t two = TWO_DEFAULTS;
static float two_v[MAXP];                /* its settings */
static uint8_t trk;                      /* the sequencer's pages, and EDIT from there, are the second track's (V_SEQ and V_EDIT alone) */
static int cur_eng(void) { return trk && two.eng1 ? two.eng1 - 1 : set.eng; }
static float *cur_v(void) { return trk && two.eng1 ? two_v : set.v; }
static int edit_at(int n)                /* the engine's nth setting that does something, -1 past the last */
{
    int i;
    for (i = 0; i < NPS[cur_eng()]; i++) if (!unused(cur_eng(), i) && n-- == 0) return i;
    return -1;
}
static struct {
    char msg[2][24];
    uint32_t save_t, home_t;             /* SAVE and HOME went down then */
    int home_p;                          /* and HOME on this preset */
    uint8_t sel;                         /* SEL is down: 1, and 2 when K1 was turned meanwhile */
    uint32_t step_t;                     /* and when SEL + K1 did */
    uint32_t rec_t, edits, bars_t;       /* rec_t: REC went down then */
    int32_t step;
    uint8_t pdirty;                      /* the patterns are not saved */
    uint8_t lock, was, wassub;           /* SEQ held: the knobs set the step's locks; and the page to go back to */
    uint8_t dlock;                       /* SEQ held on the drums' page: the knobs set the chosen drum's locks */
    uint32_t seq_t;                      /* SEQ went down then, 0 not or done with */
    uint32_t fx_t, edit_t;               /* FX too, and EDIT */
    uint8_t one;                         /* HOME is down, with SEQ: 1, and 2 when a knob said which lock goes */
    uint32_t one_at;                       /* and the step that was picked then */
    uint8_t torn;                        /* a bit a pattern: what the flash has of it may be of two minds (all, once a SAVE failed) */
    uint8_t punch;                       /* FX held: the white keys are punch-ins */
    int live;                            /* a setting being recorded as it is turned: its lock number + 1, where it is, and since when */
    float live_v;
    uint32_t live_t;
    uint32_t msg_until, keys, btn, view_t, turned[4], cap_t, arp_t;     /* arp_t: ARP went down then, 0 not or done with */
    int8_t down[NKEYS];                  /* the note each held key plays (an octave change must not strand it), -1 none */
    uint8_t down2[NKEYS];                /* those of them that play the second track: the channel it went out on, 0 the synth's */
    uint8_t say;                         /* for a screen reader: 1..4 that knob's setting, 5 the page */
    uint8_t bar, back;                   /* bar: draw the header, knobs and footer; back: the page ENV came from */
    float spin, glow;                    /* ORBIT's turn, and how lit its path is */
    int cap, last_pct;
    uint32_t late0, late;
} ui;
static int lane, dcur;                   /* the drum the page is about, and the step */
static int page_lo(void) { return pg.view == V_DRUM && pg.sub >= 4 ? 4 : 0; }      /* the drums' pages are two rounds: SEL's, and EDIT's */
static int pages(void)
{
    int n = 0;
    if (pg.view != V_EDIT) return pg.view == V_SEQ ? trk ? 7 : 8 : pg.view == V_DRUM ? pg.sub < 4 ? 4 : lane == DR_BASS ? 1 : 3 : pg.view == V_SOUND ? 4 : pg.view == V_FX ? 4 : pg.view == V_LFO ? NMOD + 2 : pg.view == V_ARP || pg.view == V_GLO ? 2 : 1;
    while (edit_at(n) >= 0) n++;
    return (n + 3) / 4;
}
static int knob(int k)                   /* the engine's setting K1..K4 turns now, -1 if it turns none */
{
    int i;
    if (pg.view == V_EDIT) return edit_at(pg.sub * 4 + k);
    if (pg.view != V_SOUND) return -1;
    i = PAGE[set.eng][set.page][k];
    if (set.eng == ENG_ZIP && i == ZI_REFRESH_HOPS && set.v[ZI_REFRESH] >= 1.5f) i = ZI_REFRESH_NOTE;   /* SYNC counts in notes */
    return i;
}
static int root = 36;                    /* the generators' lowest note */
static int song_i(void) { return clamp(dsp_song_at, 0, dsp_song.n < NSONG ? dsp_song.n : NSONG - 1); }     /* the entry the knobs are at; one past the last to add one */
static float sqv[SQ_NP];                 /* the sequencer's page, as its knobs see it */
static pat_t *cur_pat(void) { return &(trk ? dsp_pat2 : dsp_pat)[clamp(dsp_patn, 0, NPAT - 1)]; }
static uint32_t *cur_lock(void) { return (trk ? dsp_lock2 : dsp_lock)[clamp(dsp_patn, 0, NPAT - 1)]; }
static void cur_moved(void) { (trk ? dsp_two_moves : dsp_seq_moves)[clamp(dsp_patn, 0, NPAT - 1)]++; }
static uint8_t *cur_grow(void) { return (trk ? dsp_grow2 : dsp_grow)[clamp(dsp_patn, 0, NPAT - 1)]; }      /* GROW, HOME and WAY */
static int cur_play(void) { return trk ? dsp_view.tstep : dsp_view.step; }       /* the step playing, -1 none */
/* the second track's pages: the first is its sound and level, the others those of the synth's that it has */
static const int8_t TWO_PAGE[7][4] = {{-1, -2, -3, -4}, {SQ_STEP, SQ_NOTE, SQ_LENGTH, SQ_VEL}, {SQ_STEP2, SQ_CHANCE, SQ_HITS, SQ_SHIFT}, {SQ_STEP3, SQ_SLIDE, SQ_WHEN, SQ_RAMP},
    {SQ_PATTERN, SQ_STEPS, SQ_TRANSP, SQ_MUTATE}, {SQ_DICE, SQ_ACID, SQ_EUCLID, SQ_ROOT}, {SQ_GROW, SQ_HOME, SQ_WAY, SQ_KEEP}};
static int sq_at(int k) { return trk ? TWO_PAGE[pg.sub < 7 ? pg.sub : 0][k] : pg.sub * 4 + k; }          /* what K1..K4 turn on the sequencer's pages: SQ_, or -1 - TW_ */
static step_t *cur_step(void) { pat_t *p = cur_pat(); return &p->s[clamp(dsp_cur, 0, p->steps - 1)]; }
static void seq_read(void)
{
    const pat_t *p = cur_pat();
    const step_t *s = cur_step();
    sqv[SQ_STEP] = sqv[SQ_STEP2] = sqv[SQ_STEP3] = (float)(clamp(dsp_cur, 0, p->steps - 1) + 1);
    sqv[SQ_NOTE] = s->n[0]; sqv[SQ_LENGTH] = s->n[0] ? s->len : 0; sqv[SQ_VEL] = s->vel ? s->vel : 100;
    sqv[SQ_SLIDE] = s->slide; sqv[SQ_WHEN] = (float)step_when(s->play); sqv[SQ_RAMP] = p->ramp <= 2 ? p->ramp : 0;
    sqv[SQ_CHANCE] = (float)step_chance(s->play); sqv[SQ_HITS] = (float)step_hits(s->play); sqv[SQ_SHIFT] = sqv[SQ_DICE] = 0.0f;
    sqv[SQ_PATTERN] = (float)(dsp_patn + 1); sqv[SQ_STEPS] = p->steps; sqv[SQ_RATE] = p->rate; sqv[SQ_SWING] = p->swing;
    sqv[SQ_TEMPO] = set.arp[AR_TEMPO]; sqv[SQ_TRANSP] = p->transpose; sqv[SQ_MUTATE] = p->mutate;
    {
        int i = song_i(), k, n = 0;
        sqv[SQ_POS] = (float)(i + 1); sqv[SQ_SPAT] = i < dsp_song.n ? dsp_song.e[i].pat + 1 : 0; sqv[SQ_TIMES] = i < dsp_song.n ? dsp_song.e[i].times : 1; sqv[SQ_PLAYS] = dsp_song.on;
        for (k = 0; k < p->steps; k++) n += p->s[k].n[0] && p->s[k].len;
        sqv[SQ_SOUND] = p->snd_eng != 0; sqv[SQ_ACID] = 0.0f; sqv[SQ_EUCLID] = (float)n; sqv[SQ_ROOT] = (float)root;
        k = clamp(dsp_patn, 0, NPAT - 1); sqv[SQ_GROW] = cur_grow()[0]; sqv[SQ_HOME] = cur_grow()[1]; sqv[SQ_WAY] = cur_grow()[2]; sqv[SQ_KEEP] = 0.0f;
    }
}
static drum_pat_t *cur_drum(void) { return &dsp_drum[clamp(dsp_patn, 0, NPAT - 1)]; }
static int dg_at(int k) { k += pg.sub * 4; return lane == DR_BASS ? k < 20 ? BASS_PAGE[k] : -1 : k < 28 ? DRUM_PAGE[k] : -1; }      /* what K1..K4 is on the drums' page */
static float dgv[DG_NP];
static uint8_t dgo[DG_NP];               /* 1: that is the step's own, a lock */
static int bkey = -1, bstep, bpat, blane, bgone;      /* the step's key that is down, and which step that is; bgone: the tap has emptied it, its locks go when the key does */
static int step_held(void) { return bkey >= 0 && dcur == bstep && dsp_patn == bpat && lane == blane; }
static int dl_which(int i)               /* what a lock calls it, -1 if it can't be locked (HITS, CHANCE and NOTE are a step's own as it is) */
{
    if (i < 0) return -1;
    if (lane == DR_BASS) return i == DG_DECAY || i == DG_LEVEL ? i : i == DG_DRIVE ? DL_BDRIVE : i == DG_HOLD ? DL_HOLD : i == DG_PUNCH ? DL_PUNCH : i == DG_BFALL ? DL_BFALL : -1;
    return i < 4 ? i : i >= DG_SWEEP ? DK_SWEEP + i - DG_SWEEP : i == DG_SOUND ? DL_KIT : -1;
}
static int dl_put(drum_pat_t *p, int ln, int which, int step, int v)
{
    int i = drum_lock_at(p, ln, which, step);
    if (i < 0) for (i = 0; i < NDLOCK && p->lock[i]; i++) { }
    if (i == NDLOCK) { app_say("LOCKS", "FULL"); return 0; }
    p->lock[i] = drum_lock(ln, which, step, v);
    return 1;
}
static int dl_clear(drum_pat_t *p, int ln, int step, int keep)      /* a step's locks (-1: all of the lane's) gone, but for one kind; how many */
{
    int i, n = 0;
    for (i = 0; i < NDLOCK; i++) { uint32_t w = p->lock[i]; if (w && (int)(w >> 19 & 7u) == ln && (step < 0 || (int)(w >> 8 & 63u) == step) && (int)(w >> 14 & 31u) != keep) { p->lock[i] = 0u; n++; } }
    return n;
}
static void key_done(void)               /* the step's key is let go */
{
    drum_pat_t *p = &dsp_drum[bpat];
    if (bkey >= 0 && bgone && !(p->s[blane][bstep] & 3u)) { dl_clear(p, blane, bstep, -1); if (blane == DR_BASS) p->note[bstep] = 0; ui.pdirty = 1; }
    bkey = -1; bgone = 0;
}
static int dl_ok(uint32_t w)             /* a lock from elsewhere: is it one, its value in its range */
{
    int which = (int)(w >> 14 & 31u), v = (int8_t)(w & 255u);
    if (!(w >> 31) || w >> 22 & 511u || (w >> 19 & 7u) >= NLANE) return 0;
    return which < DK_NP ? v >= -100 && v <= 100 : which == DL_KIT ? v >= 0 && v < NKIT : which == DL_WHEN ? v >= 1 && v <= 15 : which == DL_HOLD ? v >= 0 && v <= 64 : which < DL_NP && v >= 0 && v <= 100;
}
static int dl_any(const drum_pat_t *p, int ln, int step) { int i; for (i = 0; i < NDLOCK; i++) if ((p->lock[i] & (31u << 19 | 63u << 8)) == (drum_lock(ln, 0, step, 0) & (31u << 19 | 63u << 8)) && p->lock[i] && (p->lock[i] >> 14 & 31u) != DL_WHEN) return 1; return 0; }
static int dl_when(const drum_pat_t *p, int ln, int step) { int i = drum_lock_at(p, ln, DL_WHEN, step); return i < 0 ? 0 : (int)(p->lock[i] & 15u); }
static int kits_same(void) { return dsp_kit.kit[0] == dsp_kit.kit[1] && dsp_kit.kit[0] == dsp_kit.kit[2] && dsp_kit.kit[0] == dsp_kit.kit[3]; }
static uint8_t kits_byte(void) { uint8_t b = 0; int i; for (i = 0; i < NDRUM; i++) b = drum_kit_set(b, i, dsp_kit.kit[i] & 3); return b; }        /* as r26 and r27 have it: the new ones as one of the first four */
static void drum_read(void)
{
    const drum_pat_t *d = cur_drum();
    int i, n = 0;
    uint32_t s;
    dcur = clamp(dcur, 0, d->len - 1); s = d->s[lane][dcur];
    if (lane < NDRUM) { for (i = 0; i < 4; i++) dgv[i] = dsp_kit.knob[lane][i]; for (i = DG_SWEEP; i < DG_NP; i++) dgv[i] = dsp_kit.knob[lane][DK_SWEEP + i - DG_SWEEP]; }
    else {
        dgv[DG_DECAY] = dsp_bass.decay; dgv[DG_LEVEL] = dsp_bass.level;
        dgv[DG_PITCH] = dsp_bass.pitch; dgv[DG_DRIVE] = dsp_bass.drive; dgv[DG_HOLD] = dsp_bass.hold; dgv[DG_PUNCH] = dsp_bass.punch; dgv[DG_BFALL] = dsp_bass.fall;
        dgv[DG_OWN] = d->note[dcur] ? d->note[dcur] : dsp_bass.pitch;
    }
    for (i = 0; i < d->len; i++) n += (d->s[lane][i] & 3) != 0;
    dgv[DG_STEP] = (float)(dcur + 1); dgv[DG_HITS] = (float)DS_HITS(s); dgv[DG_CHANCE] = (float)(dl_when(d, lane, dcur) ? 8 + dl_when(d, lane, dcur) : (int)DS_CHANCE(s)); dgv[DG_SHIFT] = dgv[DG_DICE] = 0.0f;
    dgv[DG_KIT] = dsp_kit.kit[0]; dgv[DG_SOUND] = dsp_kit.kit[lane < NDRUM ? lane : 0]; dgv[DG_PUMP] = dsp_kit.pump; dgv[DG_VOLUME] = dsp_kit.level; dgv[DG_LENGTH] = d->len; dgv[DG_EUCLID] = (float)n; dgv[DG_MUTE] = (float)(dsp_kit.mute >> lane & 1);
    for (i = 0; i < DG_NP; i++) dgo[i] = 0;
    if (ui.dlock || step_held()) {         /* SEQ or the step's key held: the step's */
        if (lane == DR_BASS && d->note[dcur]) { dgv[DG_PITCH] = d->note[dcur]; dgo[DG_PITCH] = 1; }
        for (i = 0; i < DG_NP; i++) { int w = dl_which(i), at = w < 0 ? -1 : drum_lock_at(d, lane, w, dcur); if (at >= 0) { dgv[i] = (float)(int8_t)(d->lock[at] & 255u); dgo[i] = 1; } }
    } else if (ui.live < 0 && dsp_rec && dsp_play && plat_ms() - ui.live_t < 1500u) { i = -1 - ui.live - lane * 64; if (i >= 0 && i < DG_NP) { dgv[i] = ui.live_v; dgo[i] = 1; } }
}
static float twv[TW_NP];
static void two_read(void)
{
    twv[TW_SOUND] = (float)(two.eng1 == ENG_ACID + 1 ? 1 + two.preset : two.eng1 == ENG_OPL + 1 ? 1 + AC_NPRESET + two.preset : two.eng1 ? 1 + AC_NPRESET + OL_NPRESET + two.preset : 0);
    twv[TW_LEVEL] = two.level; twv[TW_MUTE] = two.mute; twv[TW_FX] = two.fx; twv[TW_CH] = two.ch;
}
static int two_waits(void) { return two.eng1 == ENG_GLOSS + 1 && !TWO_GLOSS_FITS(dsp_view.playing); }     /* GLOSS, silent beside what the synth plays now */
static void two_send(int fresh)          /* to the render */
{
    dsp_two_level = two.level; dsp_two_mute = two.mute; dsp_two_fx = two.fx;
    dsp_two((int)two.eng1 - 1, two_v, fresh);
}
static void two_sound(int e, int p)      /* one of the engine's presets; e -1: none */
{
    int i;
    two.eng1 = (uint8_t)(e + 1); two.preset = (uint8_t)p;
    for (i = 0; i < MAXP; i++) two_v[i] = e >= 0 && i < NPS[e] ? PRE[e][p].v[i] : 0.0f;
    two_send(1);
}
static int mod_amount = 100;
static void mod_read(void)               /* the connection on the page, or MOD MAKE's (where the drums' page has its own: never both) */
{
    const mod_t *m = &dsp_mod[set.eng][clamp(pg.sub - 1, 0, NMOD - 1)];
    dgv[MD_FROM] = m->from; dgv[MD_DEPTH] = m->depth; dgv[MD_TO] = m->to; dgv[MD_TIME] = m->time;
    if (pg.sub > NMOD) { dgv[MK_DICE] = 0.0f; dgv[MK_AMOUNT] = (float)mod_amount; dgv[MK_DRUMS] = dsp_kit.level; }
}
static const pspec_t *knob_of(int k, float **v)     /* what K1..K4 turns: its spec and its value, or none */
{
    int i = knob(k);
    if (pg.view == V_LFO && pg.sub) { mod_read(); *v = &dgv[k]; return pg.sub <= NMOD ? &MD_SPEC[k] : k < MK_NP ? &MK_SPEC[k] : 0; }
    if (pg.view == V_LFO) { *v = &set.lfo[k]; return &LF_SPEC[k]; }
    if (pg.view == V_ARP) { *v = &set.arp[pg.sub * 4 + k]; return &AR_SPEC[pg.sub * 4 + k]; }
    if (pg.view == V_FX) { *v = set_fx(pg.sub * 4 + k); return &FX_SPEC[pg.sub * 4 + k]; }
    if ((pg.view == V_GLO && pg.sub == 1 && k == 1) || (pg.view == V_SEQ && sq_at(k) < 0)) { k = pg.view == V_GLO ? TW_CH : -1 - sq_at(k); two_read(); *v = &twv[k]; return &TW_SPEC[k]; }
    if (pg.view == V_GLO && pg.sub) { *v = k == 3 ? &speed_on : &set.more[k]; return k == MORE_CLOCK ? &CLOCK_SPEC : k == 3 ? &SPEED_SPEC : 0; }
    if (pg.view == V_GLO) { *v = k == GL_TEMPO ? &set.arp[AR_TEMPO] : &set.glo[k]; return &GL_SPEC[k]; }
    if (pg.view == V_SEQ) { seq_read(); *v = &sqv[sq_at(k)]; return &SQ_SPEC[sq_at(k)]; }
    if (pg.view == V_DRUM) { if ((k = dg_at(k)) < 0) return 0; drum_read(); *v = &dgv[k]; return &DG_SPEC[k]; }
    if (i < 0) return 0;
    *v = &cur_v()[i];
    return &SPEC[cur_eng()][i];
}
static int movable_in(int e, int to)     /* what the LFO and the connections may move: pitch, level, and the settings with a smooth range that is heard at once */
{
    const pspec_t *p;
    int i = to - 3;
    if (to < 3) return 1;
    if (i >= NPS[e] || unused(e, i)) return 0;
    p = &SPEC[e][i];
    return !p->isint && p->unit != 3 && p->unit != 4 && p->unit != 5;
}
static int movable(int to) { return movable_in(set.eng, to); }
static void send_play(void)
{
    int i;
    for (i = 0; i < LF_NP; i++) dsp_lfo[i] = set.lfo[i];
    for (i = 0; i < AR_NP; i++) dsp_arp[i] = set.arp[i];
    for (i = 0; i < FX_NP; i++) dsp_fx[i] = *set_fx(i);
    dsp_mod_amount = mod_amount;
    dsp_tune = set.glo[GL_TUNE];
    dsp_clock_out = set.more[MORE_CLOCK] >= 0.5f;
    touch_curve((int)set.glo[GL_TOUCH]);
}
static void more_defaults(void)          /* what version 2 of the settings didn't have */
{
    static const float F[FX_NP] = FX_DEFAULTS;
    int i;
    for (i = 0; i < FX_NP; i++) *set_fx(i) = F[i];
    for (i = 0; i < GL_NP; i++) set.glo[i] = 0.0f;
    for (i = 0; i < 4; i++) set.more[i] = 0.0f;
    set.pat = 0;
}
static void pat_clear(pat_t *p)
{
    int i, k;
    p->steps = 16; p->rate = 3; p->swing = p->mutate = 0; p->transpose = 0; p->snd_eng = p->snd_pre = p->spare = p->ramp = 0;
    for (i = 0; i < NSTEP; i++) {
        for (k = 0; k < 4; k++) p->s[i].n[k] = 0;
        p->s[i].vel = 100; p->s[i].len = 0; p->s[i].slide = 0; p->s[i].play = 10 << 4 | 1;
    }
}
/* user presets (user.h) */
#define UPER 28
#define UNAME 16
typedef struct { uint8_t eng1; char name[UNAME + 1]; uint8_t rsv[2]; uint16_t v[MAXP]; } user_t;       /* eng1: engine + 1, 0 a free place; v as locks keep theirs */
typedef struct { uint32_t magic; user_t u[UPER]; } users_t;
/* the drums, as r20 on have them, the bass (r27) and the rest (r28) in objects of their own, so that each version reads what another saves */
#define DRUM_MAGIC 0x314D5244u           /* "DRM1" */
typedef struct { uint32_t magic; struct { uint8_t kit, pump, level, mute; int8_t knob[NDRUM][4]; } k; struct { uint8_t len, spare[3], s[NDRUM][NSTEP]; } p[NPAT]; } drums_t;
#define BASS_MAGIC 0x31534142u           /* "BAS1" */
typedef struct { uint32_t magic; bass_set_t k; struct { uint8_t s[NSTEP], note[NSTEP]; } p[NPAT]; } bass_t;
#define DRUMX_MAGIC 0x31585244u          /* "DRX1" */
typedef struct { uint32_t magic; uint8_t kit[NDRUM], was, spare[3]; int8_t knob[NDRUM][DK_NP - DK_SWEEP]; uint32_t sum[NPAT], lock[NPAT][NDLOCK]; } drumx_t;     /* was: drums_t's kit then, sum: of each pattern's steps: another version may have changed them since */
_Static_assert(sizeof(drums_t) == 2104 && sizeof(bass_t) == 1036 && sizeof(drumx_t) <= PLAT_STORE_MAX, "the drums fit their objects, and are as r26's and r27's");
/* the second track, in two objects of its own: older versions leave them alone. Its settings as locks keep theirs; its locks as the synth's */
#define TWO_MAGIC 0x314F5754u            /* "TWO1" */
#define TWOLOCK_MAGIC 0x314B4C54u        /* "TLK1" */
typedef struct { uint32_t magic; two_set_t k; uint16_t v[MAXP]; pat_t p[NPAT]; } two_t;
_Static_assert(sizeof(two_t) <= PLAT_STORE_MAX, "the second track fits its object");
/* the connections, in an object of their own: older versions leave it alone */
#define MOD_MAGIC 0x31444F4Du            /* "MOD1" */
typedef struct { uint32_t magic; uint8_t amount, spare[3]; mod_t m[NENG][NMOD]; } mods_t;
#define GROW_MAGIC 0x31574F52u           /* "ROW1" */
typedef struct { uint32_t magic; uint8_t g[NPAT][3], g2[NPAT][3]; } grows_t;        /* GROW, HOME and WAY of each pattern; g2: the second track's (r72: older versions read up to g and keep it) */
static union { settings_t g; patterns_t s; locks_t l; users_t u; drums_t d; bass_t b; drumx_t x; two_t t; mods_t m; grows_t w; } pats PLAT_SPARE;       /* the patterns, and the user presets, on their way to and from the flash */
/* what the flash has of each object (0: not known), so that SAVE writes only those that changed: every write stops the sound for moments */
static uint32_t stored[OBJ_NOBJ];
static uint32_t store_sum(const void *p, int n) { const uint8_t *b = p; uint32_t h = 2166136261u ^ (uint32_t)n; while (n-- > 0) h = (h ^ *b++) * 16777619u; return h ? h : 1u; }
static int store_get(int obj, void *p, int max) { int n = plat_store_load((uint32_t)obj, p, (uint32_t)max); stored[obj] = n > 0 ? store_sum(p, n) : 0u; return n; }
static int store_put(int obj, const void *p, int n)
{
    uint32_t h = store_sum(p, n);
    if (h == stored[obj]) return 0;
    stored[obj] = 0u;
    if (plat_store_save((uint32_t)obj, p, (uint32_t)n) != 0) return -1;
    stored[obj] = h;
    return 0;
}
static mod_t mundo[NMOD];                /* an engine's as they were before DICE or HOME, */
static int mundo_of = -1;                /* and which engine's, -1 none */
static uint8_t mods_kept;                /* the flash has them, or may have */
static void mods_load(int only)          /* all, or (only >= 0) that engine's; what isn't right is left out */
{
    int e, i, ok = store_get(OBJ_MOD, &pats, sizeof(mods_t)) == (int)sizeof(mods_t) && pats.m.magic == MOD_MAGIC;
    mod_amount = ok && pats.m.amount <= 200 ? pats.m.amount : 100;
    if (ok) mods_kept = 1;
    for (e = 0; e < NENG; e++) for (i = 0; i < NMOD && (only < 0 || e == only); i++) {
        static const mod_t NONE = {0, 0, 0, 0};
        mod_t m = pats.m.m[e][i];
        if (!ok || m.from >= MF_N || m.depth < -100 || m.depth > 100 || m.time > 100 || !movable_in(e, m.to)) m = NONE;
        dsp_mod[e][i] = m;
    }
}
static int mods_save(void)
{
    int e, i, any = mods_kept || mod_amount != 100;
    pats.m.magic = MOD_MAGIC; pats.m.amount = (uint8_t)mod_amount; pats.m.spare[0] = pats.m.spare[1] = pats.m.spare[2] = 0;
    for (e = 0; e < NENG; e++) for (i = 0; i < NMOD; i++) { pats.m.m[e][i] = dsp_mod[e][i]; any |= dsp_mod[e][i].from != 0; }
    if (!any) return 0;
    mods_kept = 1;
    return store_put(OBJ_MOD, &pats, sizeof(mods_t));
}
/* GROW's settings, an object of their own: older versions leave it alone */
static uint8_t grows_kept;               /* the flash has them, or may have */
static void grows_load(int only)         /* all, or (only >= 0) that pattern's, both tracks' */
{
    int i, t, n = store_get(OBJ_GROW, &pats, sizeof(grows_t)), ok = n >= (int)offsetof(grows_t, g2) && pats.w.magic == GROW_MAGIC, ok2 = ok && n == (int)sizeof(grows_t);
    if (ok) grows_kept = 1;
    for (t = 0; t < 2; t++) for (i = 0; i < NPAT; i++) if (only < 0 || i == only) {
        uint8_t *g = t ? pats.w.g2[i] : pats.w.g[i], *d = t ? dsp_grow2[i] : dsp_grow[i];       /* (r69 to r71 have no g2: as it comes) */
        int fine = (t ? ok2 : ok) && g[0] <= 100 && g[1] <= 100 && g[2] <= GW_BOTH;
        d[0] = fine ? g[0] : 0; d[1] = fine ? g[1] : 50; d[2] = fine ? g[2] : GW_BOTH;
    }
}
static int grows_save(void)
{
    int i, t, any = grows_kept;
    pats.w.magic = GROW_MAGIC;
    for (t = 0; t < 2; t++) for (i = 0; i < NPAT; i++) {
        uint8_t *g = t ? pats.w.g2[i] : pats.w.g[i], *d = t ? dsp_grow2[i] : dsp_grow[i];
        g[0] = d[0]; g[1] = d[1]; g[2] = d[2]; any |= d[0] != 0 || d[1] != 50 || d[2] != GW_BOTH;
    }
    if (!any) return 0;                  /* (as it comes: nothing to write) */
    grows_kept = 1;
    return store_put(OBJ_GROW, &pats, sizeof(grows_t));
}
static int mods_on(void) { int i, n = 0; for (i = 0; i < NMOD; i++) n += dsp_mod[set.eng][i].from != MF_NONE; return n; }
static void mod_keep(void) { int i; for (i = 0; i < NMOD; i++) mundo[i] = dsp_mod[set.eng][i]; mundo_of = set.eng; }
static pat_t undo, undo2;                /* undo2: the second track's, */
static int undo_of = -1;                 /* the pattern undo holds, -1 none */
static uint32_t undo_lock[NLOCK], undo2_lock[NLOCK];
static int undo2_of = -1;                /* as undo_of */
static uint8_t undo_both;                /* the two were kept together, by a paste or by going back to what was saved: DICE on the synth's pages undoes both */
static drum_pat_t dundo, dclip;
static int dundo_of = -1;
static uint32_t pat_sum(const pat_t *p)
{
    const uint8_t *b = (const uint8_t *)p;
    uint32_t h = 2166136261u, i;
    for (i = 0; i < sizeof *p; i++) h = (h ^ b[i]) * 16777619u;
    return h;
}
static void drum_clear(drum_pat_t *p, int from, int to) { int i, k; for (k = from; k < to; k++) { for (i = 0; i < NSTEP; i++) { p->s[k][i] = 0; if (k == DR_BASS) p->note[i] = 0; } dl_clear(p, k, -1, -1); } }      /* some lanes emptied */
static uint32_t drum_sum(const drum_pat_t *p) { const uint8_t *b = p->s[0]; uint32_t h = 2166136261u ^ p->len, i; for (i = 0; i < NLANE * NSTEP; i++) h = (h ^ b[i]) * 16777619u; return h; }
static void drums_load(int only)         /* all of it, or (only >= 0) the kit and that one pattern, into dundo. All: ui.torn gets a bit for a pattern whose halves are not of one SAVE */
{
    static const bass_set_t B = BASS_DEFAULTS;
    bass_set_t *b = &pats.b.k, Q;
    drum_set_t K = dsp_kit;
    int i, j, k, n = store_get(OBJ_DRUM, &pats, sizeof(drums_t)), ok = n == (int)sizeof(drums_t) && pats.d.magic == DRUM_MAGIC, set_ = ok && pats.d.k.pump <= 100 && pats.d.k.level <= 100;
    uint8_t byte = set_ ? pats.d.k.kit : 0;
    K.pump = set_ ? pats.d.k.pump : 40; K.level = set_ ? pats.d.k.level : 75; K.mute = set_ ? pats.d.k.mute & ((1u << NDRUM) - 1u) : 0;
    for (i = 0; i < NDRUM; i++) {
        K.kit[i] = (uint8_t)drum_kit(byte, i);
        for (k = 0; k < DK_NP; k++) K.knob[i][k] = (int8_t)(set_ && k < 4 ? clamp(pats.d.k.knob[i][k], -100, 100) : 0);
    }
    for (i = 0; i < NPAT; i++) if (only < 0 || i == only) {
        drum_pat_t *d = only < 0 ? &dsp_drum[i] : &dundo;
        for (j = 0; j < NDLOCK; j++) d->lock[j] = 0u;
        drum_clear(d, 0, NLANE);
        d->len = 16;
        if (ok && pats.d.p[i].len >= 1 && pats.d.p[i].len <= NSTEP) {
            d->len = pats.d.p[i].len;
            for (k = 0; k < NDRUM; k++) for (j = 0; j < NSTEP; j++) d->s[k][j] = pats.d.p[i].s[k][j];
        }
    }
    n = store_get(OBJ_BASS, &pats, sizeof(bass_t));
    ok = n == (int)sizeof(bass_t) && pats.b.magic == BASS_MAGIC && b->pitch >= BASS_LO && b->pitch <= BASS_HI && b->drive <= 100 && b->hold <= 64 && b->punch <= 100 && b->fall <= 100;
    Q = ok ? *b : B;
    Q.decay = (int8_t)clamp(Q.decay, -100, 100); Q.level = (int8_t)clamp(Q.level, -100, 100);
    if (Q.mute) K.mute |= 1u << DR_BASS;
    for (i = 0; ok && i < NPAT; i++) for (j = 0; j < NSTEP && (only < 0 || i == only); j++) {
        drum_pat_t *d = only < 0 ? &dsp_drum[i] : &dundo;
        uint8_t q = pats.b.p[i].note[j];
        d->s[DR_BASS][j] = pats.b.p[i].s[j];
        d->note[j] = q >= BASS_LO && q <= BASS_HI ? q : 0;
    }
    n = store_get(OBJ_DRUMX, &pats, sizeof(drumx_t));
    if (n != (int)sizeof(drumx_t) || pats.x.magic != DRUMX_MAGIC) { dsp_kit = K; dsp_bass = Q; return; }
    for (i = 0; i < NDRUM; i++) {
        if (pats.x.was == byte && pats.x.kit[i] < NKIT) K.kit[i] = pats.x.kit[i];
        for (k = DK_SWEEP; k < DK_NP; k++) K.knob[i][k] = (int8_t)clamp(pats.x.knob[i][k - DK_SWEEP], -100, 100);
    }
    dsp_kit = K; dsp_bass = Q;
    for (i = 0; i < NPAT; i++) if (only < 0 || i == only) {
        drum_pat_t *d = only < 0 ? &dsp_drum[i] : &dundo;
        if (pats.x.sum[i] == drum_sum(d)) { for (j = 0; j < NDLOCK; j++) if (dl_ok(pats.x.lock[i][j])) d->lock[j] = pats.x.lock[i][j]; }
        else if (only < 0) ui.torn |= (uint8_t)(1u << i);
    }
}
static int drums_save(void)
{
    static uint32_t sum[NPAT];
    int i, j, k;
    pats.d.magic = DRUM_MAGIC; pats.d.k.kit = kits_byte(); pats.d.k.pump = dsp_kit.pump; pats.d.k.level = dsp_kit.level; pats.d.k.mute = dsp_kit.mute & ((1u << NDRUM) - 1u);
    for (i = 0; i < NDRUM; i++) for (k = 0; k < 4; k++) pats.d.k.knob[i][k] = dsp_kit.knob[i][k];
    for (i = 0; i < NPAT; i++) {
        pats.d.p[i].len = dsp_drum[i].len; pats.d.p[i].spare[0] = pats.d.p[i].spare[1] = pats.d.p[i].spare[2] = 0;
        for (k = 0; k < NDRUM; k++) for (j = 0; j < NSTEP; j++) pats.d.p[i].s[k][j] = dsp_drum[i].s[k][j];
        sum[i] = drum_sum(&dsp_drum[i]);
    }
    if (store_put(OBJ_DRUM, &pats, sizeof(drums_t)) != 0) return -1;
    pats.b.magic = BASS_MAGIC; pats.b.k = dsp_bass; pats.b.k.mute = dsp_kit.mute >> DR_BASS & 1u;
    for (i = 0; i < NPAT; i++) for (j = 0; j < NSTEP; j++) { pats.b.p[i].s[j] = dsp_drum[i].s[DR_BASS][j]; pats.b.p[i].note[j] = dsp_drum[i].note[j]; }
    if (store_put(OBJ_BASS, &pats, sizeof(bass_t)) != 0) return -1;
    pats.x.magic = DRUMX_MAGIC; pats.x.was = kits_byte(); pats.x.spare[0] = pats.x.spare[1] = pats.x.spare[2] = 0;
    for (i = 0; i < NDRUM; i++) { pats.x.kit[i] = dsp_kit.kit[i]; for (k = DK_SWEEP; k < DK_NP; k++) pats.x.knob[i][k - DK_SWEEP] = dsp_kit.knob[i][k]; }
    for (i = 0; i < NPAT; i++) { pats.x.sum[i] = sum[i]; for (j = 0; j < NDLOCK; j++) pats.x.lock[i][j] = dsp_drum[i].lock[j]; }
    return store_put(OBJ_DRUMX, &pats, sizeof(drumx_t));
}
static void pat_fine(pat_t *p, int ok)   /* a saved pattern: what it can't have is taken out */
{
    int k;
    if (!ok || p->steps < 1 || p->steps > NSTEP || p->rate > 5 || p->swing > 60 || p->mutate > 100 || p->transpose < -24 || p->transpose > 24) pat_clear(p);
    if (p->snd_eng > NENG || (p->snd_eng && !(p->snd_pre < NPRE[p->snd_eng - 1] || (p->snd_pre >= 128 && p->snd_pre < 128 + 56)))) p->snd_eng = p->snd_pre = 0;
    if (p->ramp > 2) p->ramp = 0;
    for (k = 0; k < NSTEP; k++) {
        step_t *s = &p->s[k];
        if (s->n[0] > 127 || s->n[1] > 127 || s->n[2] > 127 || s->n[3] > 127 || (step_when(s->play) ? 0 : (s->play >> 4) > 10 || !(s->play & 15) || (s->play & 15) > 8)) { s->n[0] = s->n[1] = s->n[2] = s->n[3] = 0; s->vel = 100; s->len = 0; s->play = 10 << 4 | 1; }
    }
}
static void patterns_load(int only)      /* all of them and the song, or (only >= 0) that one, into undo. All: ui.torn gets a bit for a pattern whose locks were saved for other steps (a SAVE that failed half way) */
{
    int i, k, n, ok;
    n = store_get(OBJ_SEQ, &pats, sizeof(patterns_t));
    ok = (n == (int)sizeof(patterns_t) || n == (int)offsetof(patterns_t, song)) && pats.s.magic == PAT_MAGIC;
    if (only < 0) dsp_song.n = dsp_song.on = 0;
    if (only < 0 && ok && n == (int)sizeof(patterns_t) && pats.s.song.n <= NSONG) {
        dsp_song = pats.s.song;
        dsp_song.on = dsp_song.on != 0;
        for (i = 0; i < dsp_song.n; i++) if (dsp_song.e[i].pat >= NPAT || dsp_song.e[i].times < 1 || dsp_song.e[i].times > 16) { dsp_song.e[i].pat = 0; dsp_song.e[i].times = 1; }
    }
    for (i = 0; i < NPAT; i++) if (only < 0 || i == only) {
        pat_t *p = &pats.s.p[i];
        pat_fine(p, ok);
        *(only < 0 ? &dsp_pat[i] : &undo) = *p;
    }
    n = store_get(OBJ_LOCK, &pats.l, sizeof(locks_t));
    for (i = 0; i < NPAT; i++) if (only < 0 || i == only) {
        ok = pats.l.magic == LOCK_MAGIC1 && n == (int)offsetof(locks_t, sum);
        if (pats.l.magic == LOCK_MAGIC && n == (int)sizeof(locks_t)) {
            ok = pats.l.sum[i] == pat_sum(only < 0 ? &dsp_pat[i] : &undo);
            if (!ok && only < 0) ui.torn |= (uint8_t)(1u << i);
        }
        for (k = 0; k < NLOCK; k++) (only < 0 ? dsp_lock[i] : undo_lock)[k] = ok && lock_spec((int)(pats.l.w[i][k] >> 22) - 1) ? pats.l.w[i][k] : 0u;
    }
}
static float user_value(int e, int i, uint16_t x);
static uint8_t two_kept;                 /* the flash has it, or may have */
static void two_load(int only)           /* as patterns_load: all of it, or (only >= 0) its settings and that one pattern, into undo2 */
{
    int i, k, n = store_get(OBJ_TWO, &pats, sizeof(two_t)), ok = n == (int)sizeof(two_t) && pats.t.magic == TWO_MAGIC;
    static const two_set_t D = TWO_DEFAULTS;
    two_set_t *q = &pats.t.k;
    if (n > 0) two_kept = 1;
    two = D;
    for (i = 0; i < MAXP; i++) two_v[i] = 0.0f;
    if (ok && (q->eng1 == 0 || (q->eng1 == ENG_ACID + 1 && q->preset < AC_NPRESET) || (q->eng1 == ENG_OPL + 1 && q->preset < OL_NPRESET) || (q->eng1 == ENG_GLOSS + 1 && q->preset < GS_NPRESET)) && q->level <= 100 && q->mute <= 1 && q->fx <= 1 && q->ch >= 1 && q->ch <= 16) {
        two = *q;
        for (i = 0; i < MAXP; i++) two_v[i] = two.eng1 && i < NPS[two.eng1 - 1] ? user_value(two.eng1 - 1, i, pats.t.v[i]) : 0.0f;
    }
    for (i = 0; i < NPAT; i++) if (only < 0 || i == only) { pat_fine(&pats.t.p[i], ok); *(only < 0 ? &dsp_pat2[i] : &undo2) = pats.t.p[i]; }
    n = store_get(OBJ_TWOLOCK, &pats.l, sizeof(locks_t));
    for (i = 0; i < NPAT; i++) if (only < 0 || i == only) {
        int fits = n == (int)sizeof(locks_t) && pats.l.magic == TWOLOCK_MAGIC && pats.l.sum[i] == pat_sum(only < 0 ? &dsp_pat2[i] : &undo2);
        if (!fits && only < 0 && ok) ui.torn |= (uint8_t)(1u << i);
        for (k = 0; k < NLOCK; k++) (only < 0 ? dsp_lock2[i] : undo2_lock)[k] = fits && lock_spec((int)(pats.l.w[i][k] >> 22) - 1) ? pats.l.w[i][k] : 0u;
    }
}
static int two_save(void)
{
    static uint32_t sum[NPAT];
    static const two_set_t D = TWO_DEFAULTS;
    int i, k, any = two_kept || store_sum(&two, sizeof two) != store_sum(&D, sizeof D);
    uint32_t none;
    pat_clear(&pats.t.p[0]); none = pat_sum(&pats.t.p[0]);
    for (i = 0; i < NPAT && !any; i++) { any = pat_sum(&dsp_pat2[i]) != none; for (k = 0; k < NLOCK; k++) any |= dsp_lock2[i][k] != 0u; }
    if (!any) return 0;                  /* (as it comes: SAVE has two objects less to write) */
    two_kept = 1;
    pats.t.magic = TWO_MAGIC; pats.t.k = two;
    for (i = 0; i < MAXP; i++) pats.t.v[i] = two.eng1 && i < NPS[two.eng1 - 1] ? (uint16_t)lock_word(LOCK_ENG(two.eng1 - 1, i), 0, two_v[i]) : 0u;
    for (i = 0; i < NPAT; i++) { pats.t.p[i] = dsp_pat2[i]; sum[i] = pat_sum(&pats.t.p[i]); }
    if (store_put(OBJ_TWO, &pats, sizeof(two_t)) != 0) return -1;
    pats.l.magic = TWOLOCK_MAGIC;
    for (i = 0; i < NPAT; i++) { pats.l.sum[i] = sum[i]; for (k = 0; k < NLOCK; k++) pats.l.w[i][k] = dsp_lock2[i][k]; }
    return store_put(OBJ_TWOLOCK, &pats.l, sizeof(locks_t));
}
static int patterns_save(void)
{
    static uint32_t sum[NPAT];
    int i;
    key_done();                          /* (a step being tapped away goes whole) */
    pats.s.magic = PAT_MAGIC;
    for (i = 0; i < NPAT; i++) pats.s.p[i] = dsp_pat[i];
    pats.s.song = dsp_song;
    for (i = 0; i < NPAT; i++) sum[i] = pat_sum(&pats.s.p[i]);
    if (store_put(OBJ_SEQ, &pats, sizeof(patterns_t)) != 0) return -1;
    pats.l.magic = LOCK_MAGIC;
    for (i = 0; i < NPAT; i++) { int k; for (k = 0; k < NLOCK; k++) pats.l.w[i][k] = dsp_lock[i][k]; }
    for (i = 0; i < NPAT; i++) pats.l.sum[i] = sum[i];
    if (store_put(OBJ_LOCK, &pats.l, sizeof(locks_t)) != 0) return -1;
    return drums_save() != 0 ? -1 : two_save();
}
static void play_defaults(void)
{
    static const float L[LF_NP] = {2.0f, 30.0f, 0.0f, 0.0f}, A[AR_NP] = {0.0f, 3.0f, 1.0f, 60.0f, 120.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    int i;
    for (i = 0; i < LF_NP; i++) set.lfo[i] = L[i];
    for (i = 0; i < AR_NP; i++) set.arp[i] = A[i];
}

/* ---------------------------------------------------------------- audio --- */
static volatile uint32_t keys_on[4], keys_on2[4];      /* the pitches the panel's own keys hold, the synth's and the second track's */
static void midi_in(void)
{
    static uint32_t clocks, t0;
    static int was = -1;
    static uint32_t held[4];             /* the notes that came in and have not ended */
    static uint32_t off[4];              /* those to end, as there is room for them */
    static uint8_t from[64];             /* the channel each of those held came in on last, 0 to 15, two pitches a byte: a pitch is one note, whoever plays it */
    static int pedal, down = -1;         /* a pedal to let go of; the channel that has it down, -1 none */
    static uint32_t held2[4], off2[4];   /* the second track's, and */
    static int was2 = -1, pedal2;        /* its channel, 0 none */
    uint32_t pkt;
    int port, ch = (int)set.glo[GL_CHANNEL];
    if (was >= 0 && was != ch) {         /* another channel: the old one's note-offs won't come any more */
        uint32_t k;                      /* (those alone: the panel's keys and the sequencer play on) */
        for (k = 0; k < 4u; k++) { off[k] |= held[k]; held[k] = 0u; }
        pedal = 1;
    }
    if (pedal && dsp_midi(0xB0u, 64u, 0u)) { pedal = 0; down = -1; }
    if (off[0] | off[1] | off[2] | off[3]) {
        uint32_t k;
        for (k = 0; k < 128u; k++) if (off[k >> 5] >> (k & 31u) & 1u && (keys_on[k >> 5] >> (k & 31u) & 1u || dsp_midi(0x80u, k, 0u))) off[k >> 5] &= ~(1u << (k & 31u));
    }
    was = ch;
    ch = two.eng1 ? two.ch : 0;
    if (was2 >= 0 && was2 != ch) { uint32_t k; for (k = 0; k < 4u; k++) { off2[k] |= held2[k]; held2[k] = 0u; } pedal2 = 1; }
    if (ch && was2 != ch && (!was || was == ch)) {       /* it takes that channel over: nor will the synth hear its note-offs. What other channels hold stays */
        uint32_t k;
        for (k = 0; k < 128u; k++) if (held[k >> 5] >> (k & 31u) & 1u && (int)(from[k >> 1] >> 4u * (k & 1u) & 15u) == ch - 1) { held[k >> 5] &= ~(1u << (k & 31u)); off[k >> 5] |= 1u << (k & 31u); }
        if (down == ch - 1) pedal = 1;
    }
    was2 = ch; ch = was;
    if (pedal2 && dsp_midi(0xF4u, 64u, 0u)) pedal2 = 0;
    if (off2[0] | off2[1] | off2[2] | off2[3]) { uint32_t k; for (k = 0; k < 128u; k++) if (off2[k >> 5] >> (k & 31u) & 1u && (keys_on2[k >> 5] >> (k & 31u) & 1u || dsp_midi(0xF2u, k, 0u))) off2[k >> 5] &= ~(1u << (k & 31u)); }
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = (pkt >> 8) & 0xFFu;
        if (st == 0xF8u || (st >= 0xFAu && st <= 0xFCu)) dsp_clock((int)st);
        if (two.eng1 && st < 0xF0u && (int)(st & 15u) + 1 == two.ch) {       /* the second track's channel: that alone */
            uint32_t k = (pkt >> 16) & 0x7Fu, v = (pkt >> 24) & 0x7Fu, bit = 1u << (k & 31u);
            if ((st & 0xE0u) == 0x80u) {
                int on = (st & 0x10u) && v, in = dsp_midi(0xF2u, k, on ? v : 0u);
                if (on) { if (in) { held2[k >> 5] |= bit; off2[k >> 5] &= ~bit; } } else { held2[k >> 5] &= ~bit; if (!in) off2[k >> 5] |= bit; }
            } else if ((st & 0xF0u) == 0xE0u) dsp_midi(0xF3u, k, v);
            else if ((st & 0xF0u) == 0xB0u) dsp_midi(0xF4u, k, v);
            continue;
        }
        if ((st & 0xEFu) == 0x89u && ch != 10) {             /* channel 10: the drums, unless the synth is set to it */
            if (st == 0x99u && pkt >> 24 & 0x7Fu) dsp_midi(0xF1u, (pkt >> 16) & 0x7Fu, (pkt >> 24) & 0x7Fu);
            continue;
        }
        if (st == 0xF8u) {                   /* MIDI clock: the tempo over each 24 (a quarter note) */
            if (clocks++ % 24u == 0u) {
                uint32_t t = plat_ms(), d = t - t0;
                if (clocks > 1u && d >= 200u && d <= 3000u)
                    dsp_bpm(60000.0f / (float)d);
                t0 = t;
            }
        } else if (st == 0xFAu) {
            clocks = 0;
        } else if (st < 0xF0u && (ch == 0 || (int)(st & 15u) + 1 == ch)) {
            uint32_t k = (pkt >> 16) & 0x7Fu, v = (pkt >> 24) & 0x7Fu;
            uint32_t bit = 1u << (k & 31u);
            int in = dsp_midi(st, k, v);
            if ((st & 0xF0u) == 0x90u && v) { if (in) { held[k >> 5] |= bit; off[k >> 5] &= ~bit; from[k >> 1] = (uint8_t)((from[k >> 1] & 0xF0u >> 4u * (k & 1u)) | (st & 15u) << 4u * (k & 1u)); } }      /* (refused: a release still waiting stays so) */
            else if ((st & 0xE0u) == 0x80u) { held[k >> 5] &= ~bit; if (!in) off[k >> 5] |= bit; }        /* (no room for a note-off: later, unless the panel holds it) */
            else if ((st & 0xF0u) == 0xB0u && k == 64u && in) down = v >= 64u ? (int)(st & 15u) : -1;
        }
    }
}
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    static float l[APP_BLOCK], r[APP_BLOCK], g;
    float to = (float)master_q12 * (8388607.0f / 4096.0f);
    uint32_t i, t0 = plat_ticks24();
    midi_in();
    dsp_render(l, r, (int)n);
    for (i = 0; i < n; i++) {
        g += (to - g) * 0.004f;
        lr[2 * i] = (int32_t)(l[i] * g);
        lr[2 * i + 1] = (int32_t)(r[i] * g);
    }
    dsp_took(plat_ticks24() - t0);
}
void app_panic(void) { dsp_panic(); }

/* ------------------------------------------------------------- settings --- */
#include "user.h"
static int settings_put(void)
{
    set.more[MORE_USER] = own(set.preset) ? (float)user_sum[set.preset - USER0] : 0.0f;
    return store_put(OBJ_SETTINGS, &set, sizeof set);
}
static int settings_save(void) { return settings_put() != 0 ? -1 : mods_save(); }
static void user_play(int e, int preset, const char *name, const float *v)     /* a sound that isn't one of the engine's own */
{
    int i;
    if (e != set.eng && set.lfo[LF_TO] >= 3.0f) set.lfo[LF_TO] = 0.0f;
    send_play();
    if (e != set.eng && pg.view == V_EDIT) pg.sub = 0;
    set.eng = (uint8_t)e;
    set.preset = (uint8_t)preset;
    for (i = 0; i < MAXP; i++) set.v[i] = i < NPS[e] ? v[i] : 0.0f;
    for (i = 0; i < UNAME && name[i]; i++) user_now[i] = name[i];
    user_now[i] = 0;
    dirty = 1;
    dsp_set(e, set.v, 1);
}
static float vtmp[MAXP];                 /* a sound on its way to dsp_set or dsp_next_sound, which copy it */
static void load_preset(int e, int p)    /* p: one of the engine's, or USER0 + a place */
{
    int i;
    if (p >= USER0) {
        float *v = vtmp;
        const user_t *u = p < USER0 + NUSER && user_eng[p - USER0] ? &user_obj((p - USER0) / UPER)->u[(p - USER0) % UPER] : 0;
        if (!u || u->eng1 != e + 1) p = 0;
        else {
            for (i = 0; i < NPS[e]; i++) v[i] = user_value(e, i, u->v[i]);
            user_play(e, p, u->name, v);
            return;
        }
    }
    if (e != set.eng && set.lfo[LF_TO] >= 3.0f) set.lfo[LF_TO] = 0.0f;       /* it moved a setting of the other engine's */
    send_play();
    if (e != set.eng && pg.view == V_EDIT) pg.sub = 0;
    set.eng = (uint8_t)e;
    set.preset = (uint8_t)p;
    for (i = 0; i < MAXP; i++)
        set.v[i] = i < NPS[e] ? PRE[e][p].v[i] : 0.0f;
    dsp_set(e, set.v, 1);
}
static int set_fine(settings_t *s)       /* are these settings as this version saves them, all in their ranges */
{
    int i, ok = s->magic == SET_MAGIC && s->eng < NENG
         && (s->preset < NPRE[s->eng] || s->preset == VISITOR || (s->preset >= USER0 && s->preset < USER0 + NUSER)) && s->page < NPAGE && s->octave >= -3 && s->octave <= 3;
    for (i = 0; ok && i < NPS[s->eng]; i++)      /* (written so that a NaN fails) */
        if (!(s->v[i] >= SPEC[s->eng][i].lo && s->v[i] <= SPEC[s->eng][i].hi))
            ok = 0;
    for (i = 0; ok && i < LF_NP; i++) if (!(s->lfo[i] >= LF_SPEC[i].lo && s->lfo[i] <= LF_SPEC[i].hi)) ok = 0;
    for (i = 0; ok && i < AR_NP; i++) if (!(s->arp[i] >= AR_SPEC[i].lo && s->arp[i] <= AR_SPEC[i].hi)) ok = 0;
    for (i = 0; ok && i < FX_NP; i++) { float x = i < 12 ? s->fx[i] : s->fx2[i - 12]; if (!(x >= FX_SPEC[i].lo && x <= FX_SPEC[i].hi)) ok = 0; }
    for (i = 1; ok && i < GL_NP; i++) if (!(s->glo[i] >= GL_SPEC[i].lo && s->glo[i] <= GL_SPEC[i].hi)) ok = 0;
    for (i = 0; ok && i < 4; i++) if (!(s->more[i] >= 0.0f && s->more[i] <= (i == MORE_USER ? 65535.0f : 1.0f))) s->more[i] = 0.0f;
    if (ok && (s->pat < 0 || s->pat >= NPAT)) s->pat = 0;
    return ok;
}
static void set_settle(void)             /* and once they are the ones in use: what they may name that is there no more */
{
    int i;
    if (!movable((int)set.lfo[LF_TO])) set.lfo[LF_TO] = 0.0f;
    if (set.preset == VISITOR) set.preset = 0;
    if (set.preset >= USER0) {
        const user_t *u = &user_obj((set.preset - USER0) / UPER)->u[(set.preset - USER0) % UPER];
        if (u->eng1 != set.eng + 1 || (set.more[MORE_USER] > 0.0f && (int)set.more[MORE_USER] != user_check(u))) set.preset = 0;          /* (deleted since; the sound saved stays) */
        else for (i = 0; i <= UNAME; i++) user_now[i] = u->name[i];
    }
}
void app_init(void)
{
    int ok, i, n;
    dsp_init();
    plat_cpu2_set(1);                    /* (now or never; without it the render does it all) */
    n = store_get(OBJ_SETTINGS, &set, sizeof set);
    if (n == (int)offsetof(settings_t, lfo) && set.magic == SET_MAGIC1) {        /* saved by an older version: the sound carries over */
        play_defaults();
        set.magic = SET_MAGIC2;
        n = (int)offsetof(settings_t, fx);
    }
    if (n == (int)offsetof(settings_t, fx) && set.magic == SET_MAGIC2) {
        more_defaults();
        set.magic = SET_MAGIC3;
        n = (int)offsetof(settings_t, more);
    }
    if (n == (int)offsetof(settings_t, more) && set.magic == SET_MAGIC3) {
        for (i = 0; i < 4; i++) set.more[i] = 0.0f;
        set.magic = SET_MAGIC4;
        n = (int)offsetof(settings_t, fx2);
    }
    if (n == (int)offsetof(settings_t, fx2) && set.magic == SET_MAGIC4) {
        static const float F[FX_NP] = FX_DEFAULTS;
        for (i = 12; i < FX_NP; i++) *set_fx(i) = F[i];
        set.magic = SET_MAGIC;
        n = (int)sizeof set;
    }
    patterns_load(-1);
    drums_load(-1);
    two_load(-1);
    mods_load(-1);
    grows_load(-1);
    two_send(1);
    ui.pdirty = ui.torn != 0;            /* (the next SAVE mends it) */
    user_scan();
    ok = n == (int)sizeof set && set_fine(&set);
    if (ok) set_settle();
    if (ok) {
        dsp_patn = set.pat;
        send_play();
        dsp_set(set.eng, set.v, 1);
        return;
    }
    set.magic = SET_MAGIC;
    set.octave = 0;
    set.page = 0;
    play_defaults();
    more_defaults();
    load_preset(ENG_ORBIT, 0);
}

/* ------------------------------------------------------------------- UI --- */

static void cat(char *d, const char *s) { while (*d) d++; while (*s) *d++ = *s++; *d = 0; }
static void num(char *b, int32_t v);
static void note_text(int n, char *t)
{
    static const char *const NAME[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    cat(t, NAME[n % 12]);
    num(t, n / 12 - 1);
}
static void quarters(int n, char *t) { num(t, n / 4); cat(t, (n & 3) == 1 ? ".25" : (n & 3) == 2 ? ".5" : (n & 3) == 3 ? ".75" : ""); }
static void num(char *b, int32_t v)
{
    char t[12];
    int n = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    while (*b) b++;
    if (v < 0) *b++ = '-';
    do t[n++] = (char)('0' + u % 10u); while ((u /= 10u) && n < 11);
    while (n) *b++ = t[--n];
    *b = 0;
}
static void num1(char *b, float v)       /* one decimal */
{
    int32_t t = (int32_t)(v * 10.0f + (v < 0.0f ? -0.5f : 0.5f)), a = t < 0 ? -t : t;
    if (t < 0) cat(b, "-");
    num(b, a / 10);
    cat(b, ".");
    num(b, a % 10);
}
void app_say(const char *a, const char *b)
{
    int i;
    char t[52];
    for (i = 0; i < 23 && a && a[i]; i++) ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 23 && b && b[i]; i++) ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1200u;
    ui.bar = 1;
    if (ann_on()) {
        t[0] = 0;
        cat(t, ui.msg[0]);
        cat(t, " ");
        cat(t, ui.msg[1]);
        ann_say(t, 0, ANN_NOW);
    }
}

static void value_text(const pspec_t *s, float v, char *b)
{
    b[0] = 0;
    if (s->ch) cat(b, s->ch[(int)(v - s->lo + 0.5f)]);
    else if (s->isint) { num(b, (int32_t)(v + (v < 0.0f ? -0.5f : 0.5f))); if (s->unit == 1) cat(b, "%"); }
    else if (s->unit == 1) { num(b, (int32_t)(v + (v < 0.0f ? -0.5f : 0.5f))); cat(b, "%"); }
    else if (s->unit == 3 && v >= 1000.0f) { num1(b, v * 0.001f); cat(b, "S"); }
    else if (s->unit == 3) { num(b, (int32_t)(v + 0.5f)); cat(b, "MS"); }
    else if (s->unit == 2 && v >= 1000.0f) { num1(b, v * 0.001f); cat(b, "K"); }
    else if (s->unit == 2 && v >= 100.0f) num(b, (int32_t)(v + 0.5f));
    else if (s->unit == 2 && v < 1.0f) { cat(b, v < 0.095f ? "0.0" : "0."); num(b, (int32_t)(v * 100.0f + 0.5f)); }
    else { num1(b, v); if (s->unit == 4) cat(b, "S"); }
}

static void moves_text(int to, char *b)          /* what the LFO or a connection moves */
{
    b[0] = 0;
    cat(b, to == 0 ? "NOTHING" : to == 1 ? "PITCH" : to == 2 ? "LEVEL" : set.eng == ENG_GLOSS && to - 3 >= GS_CTL_A && to - 3 <= GS_CTL_D ? GLOSS_CTL[clamp((int)set.v[GS_MACHINE], 0, 6)][to - 3 - GS_CTL_A] : SPEC[set.eng][to - 3].name);
}
/* ---- parameter locks: a step's own settings (locks.h) */
static int lock_id(int k)                /* the lock number of what K1..K4 turns, -1 if it can't be locked */
{
    int i = knob(k), e = cur_eng();
    if (pg.view == V_FX) return LOCK_FX(pg.sub * 4 + k);
    if (pg.view == V_LFO) return k == LF_TO || pg.sub ? -1 : LOCK_LFO(k);
    if ((pg.view != V_SOUND && pg.view != V_EDIT) || i < 0) return -1;
    if ((e == ENG_ORBIT && (i == OR_VOICES || i == OR_VOICE_MODE)) || (e == ENG_MODAL && (i == MO_VOICES || i == MO_VOICE_MODE)) || (e == ENG_WOB && i == WO_LEGATO)
        || (e == ENG_ZIP && (i == ZI_VOICES || i == ZI_VOICE_MODE)) || (e == ENG_COIL && i == CO_VOICES) || (e == ENG_OPL && (i == OL_VOICES || i == OL_VOICE_MODE)) || (e == ENG_GLOSS && i == GS_MODE)) return -1;       /* (these let go of what sounds) */
    return LOCK_ENG(e, i);
}
static int lock_at(int id, int step)     /* its place, -1 none */
{
    const uint32_t *w = cur_lock();
    int i;
    for (i = 0; i < NLOCK; i++) if (w[i] >> 22 == (uint32_t)(id + 1) && (w[i] >> 16 & 63u) == (uint32_t)step) return i;
    return -1;
}
static int locked_step(int step)
{
    const uint32_t *w = cur_lock();
    int i;
    for (i = 0; i < NLOCK; i++) if (w[i] && (w[i] >> 16 & 63u) == (uint32_t)step) return 1;
    return 0;
}
static int lock_put_in(uint32_t *w, int id, int step, float v)
{
    int i;
    for (i = 0; i < NLOCK && (w[i] >> 22 != (uint32_t)(id + 1) || (w[i] >> 16 & 63u) != (uint32_t)step); i++) { }
    if (i == NLOCK) i = -1;
    if (i < 0) for (i = 0; i < NLOCK && w[i]; i++) { }
    if (i == NLOCK) { app_say("LOCKS", "FULL"); return 0; }
    w[i] = lock_word(id, step, v);
    dsp_lock_edits++;
    ui.pdirty = 1;
    return 1;
}
static int lock_put(int pat, int id, int step, float v) { return lock_put_in(dsp_lock[pat], id, step, v); }      /* the synth's */
static int lock_set(int id, int step, float v) { return lock_put_in(cur_lock(), id, step, v); }
static int lock_drop(int id, int step) { int i = lock_at(id, step); if (i < 0) return 0; cur_lock()[i] = 0u; dsp_lock_edits++; ui.pdirty = 1; return 1; }
static int lock_clear(int step)          /* a step's, or all of the pattern's (-1): how many there were */
{
    uint32_t *w = cur_lock();
    int i, n = 0;
    for (i = 0; i < NLOCK; i++) if (w[i] && (step < 0 || (w[i] >> 16 & 63u) == (uint32_t)step)) { w[i] = 0u; n++; }
    if (n) { dsp_lock_edits++; ui.pdirty = 1; }
    return n;
}
/* as knob_of, but the step's lock where SEQ is held and it has one, or the value being recorded: *own then */
static const pspec_t *knob_see(int k, float **v, int *own)
{
    static float x[4];
    const pspec_t *s = knob_of(k, v);
    int id = lock_id(k), i;
    *own = 0;
    if (s && pg.view == V_DRUM) { *own = dgo[dg_at(k)]; return s; }
    if (!s || id < 0) return s;
    if (ui.lock) {
        if ((i = lock_at(id, clamp(dsp_cur, 0, cur_pat()->steps - 1))) < 0) return s;
        x[k] = lock_value(cur_lock()[i]);
    } else if (ui.live == id + 1 && plat_ms() - ui.live_t < 1500u) x[k] = ui.live_v;
    else return s;
    *v = &x[k]; *own = 1;
    return s;
}
static void lock_begin(void)             /* SEQ is being held: the knobs of the page before it, or the sound's */
{
    if (ui.lock || ui.dlock) return;
    if (pg.view == V_DRUM) { ui.dlock = 1; ui.bar = 1; app_say(LANE_NAME[lane], "PICK A STEP"); return; }      /* the chosen drum's own */
    if (trk && !two.eng1) { ui.seq_t = 0; app_say("TRACK 2", "IS OFF"); return; }
    ui.lock = 1;
    ui.was = pg.view; ui.wassub = pg.sub;
    if (trk) { if (pg.view != V_EDIT) { pg.view = V_EDIT; pg.sub = 0; } }        /* (its sound's knobs) */
    else if (pg.view == V_SEQ || pg.view == V_DRUM || pg.view == V_GLO || pg.view == V_ARP) { pg.view = V_SOUND; pg.sub = 0; }
    ui.bar = 1;
    app_say("LOCK", "PICK A STEP");
}
static int white(int k)                  /* a key's number among the white ones, or -1 - its number among the black */
{
    static const int8_t W[12] = {0, -1, 1, -2, 2, -3, 3, 4, -4, 5, -5, 6};      /* from F */
    int w = W[k % 12];
    return w >= 0 ? w + 7 * (k / 12) : w - 5 * (k / 12);
}
static uint32_t pkeys;                   /* the keys that hold a punch-in: each lasts as long as its key, whatever FX does meanwhile */
static const char *const PUNCH[PU_N] = {"LOW-PASS", "HIGH-PASS", "CRUSH", "GATE 1/8", "GATE 1/16", "RING", "STUTTER 1/4", "STUTTER 1/8", "STUTTER 1/16", "STUTTER 1/32", "REVERSE", "TAPE STOP", "HALF SPEED"};
static uint32_t pkept;                   /* those of them not recorded: HOME has just cleared theirs */
static uint32_t punch_of(int pat, int step, int id)      /* the punch-ins a step of a pattern has, or any of them (-1); or those that begin there */
{
    const uint32_t *w = dsp_lock[pat];
    uint32_t m = 0;
    int i;
    for (i = 0; i < NLOCK; i++) if (w[i] >> 22 == (uint32_t)(id + 1) && (step < 0 || (w[i] >> 16 & 63u) == (uint32_t)step)) m |= w[i] & 65535u;
    return m;
}
static uint32_t punches(int pat, int step) { return punch_of(pat, step, LOCK_PUNCH); }
static uint32_t punched(int step) { return punches(clamp(dsp_patn, 0, NPAT - 1), step); }
static void punch_put(int pat, int step, uint32_t m, int id)     /* recorded: m more on that step */
{
    uint32_t was = punch_of(pat, step, id);
    if (m & ~was) lock_put(pat, id, step, (float)(was | m));
}
static int punch_clear(int step, uint32_t m)     /* these gone from a step, or from all of the pattern's (-1): how many steps had one */
{
    uint32_t *w = dsp_lock[clamp(dsp_patn, 0, NPAT - 1)];
    int i, n = 0;
    for (i = 0; i < NLOCK; i++) if (w[i] >> 22 > LOCK_PUNCH && (step < 0 || (w[i] >> 16 & 63u) == (uint32_t)step) && w[i] & m) {
        n += w[i] >> 22 == LOCK_PUNCH + 1;
        w[i] = w[i] & 65535u & ~m ? w[i] & ~m : 0u;
    }
    if (n) { dsp_lock_edits++; ui.pdirty = 1; }
    return n;
}
/* REC on while it plays: the keys down go on the steps they are held over, from the nearest beginning of a step to the nearest;
 * so at the key's own on the step nearest, and on each after it once its middle has gone by with the key still down. In the
 * pattern that plays, whichever is on the screen */
static int16_t pfrom[PU_N];              /* where each was pressed: pattern << 8 | step */
static void punch_rec(uint32_t m)
{
    static uint32_t was;
    static int at = -1;                  /* as dsp_view.near had it */
    int near = dsp_rec && dsp_play ? dsp_view.near : -1;
    if (at >= 0 && near >= 0 && near != at && at >> 16 == near >> 16) {      /* (begun anew: what was left out isn't played over) */
        int pat = at >> 8 & 255, n = dsp_pat[pat].steps, same = pat == (near >> 8 & 255), to = same ? near & 255 : n, k = at & 255, i;
        for (i = 0; i < n && k != to && was & m; i++) {
            uint32_t *w = dsp_lock[pat], old = 0;        /* (another take's beginnings under it are over) */
            int j;
            punch_put(pat, k, was & m, LOCK_PUNCH);
            for (j = 0; j < PU_N; j++) if ((was & m) >> j & 1u && pfrom[j] >= 0 && pfrom[j] != (pat << 8 | k)) old |= 1u << j;
            for (j = 0; j < NLOCK; j++) if (w[j] >> 22 == LOCK_PUNCH_AT + 1 && (int)(w[j] >> 16 & 63u) == k && w[j] & old) { w[j] = w[j] & 65535u & ~old ? w[j] & ~old : 0u; dsp_lock_edits++; ui.pdirty = 1; }
            if (++k >= n && same) k = 0;
        }
    }
    if (near >= 0 && m & ~was) {         /* (its two locks or none: without the second it would never begin anew) */
        int j, pat = near >> 8 & 255, room = (punch_of(pat, near & 255, LOCK_PUNCH) != 0) + (punch_of(pat, near & 255, LOCK_PUNCH_AT) != 0);
        for (j = 0; j < NLOCK; j++) room += !dsp_lock[pat][j];
        if (room < 2) { app_say("LOCKS", "FULL"); pkept |= m & ~was; m &= was; }
    }
    if (near >= 0 && m & ~was) {
        int j;
        for (j = 0; j < PU_N; j++) if ((m & ~was) >> j & 1u) pfrom[j] = (int16_t)(near & 0xFFFF);
        punch_put(near >> 8 & 255, near & 255, m & ~was, LOCK_PUNCH); punch_put(near >> 8 & 255, near & 255, m & ~was, LOCK_PUNCH_AT);
    }
    at = near; was = near >= 0 ? m : 0u;         /* (held as recording begins: pressed there) */
}
static int blink(void) { return plat_ms() % 320u < 200u; }
static uint32_t lock_pages(uint32_t on)  /* SEQ held: EDIT, FX and LFO flash where the step picked has locks of theirs */
{
    const uint32_t *w = cur_lock();
    int i, st = clamp(dsp_cur, 0, cur_pat()->steps - 1);
    uint32_t m = 0;
    for (i = 0; i < NLOCK; i++) if (w[i] && (int)((w[i] >> 16) & 63u) == st) {
        int j, e = lock_what((int)(w[i] >> 22) - 1, &j);
        m |= e == LK_LFO ? 1u << B_LFO : e == LK_FX || e == LK_PUNCH ? 1u << B_FX : e == cur_eng() ? 1u << B_EDIT : 0u;
    }
    return blink() ? on | m : on & ~m;
}
static uint32_t lock_lights(void)        /* and the keys' lights then: the steps with something in them (with locks: flashing), and the one playing */
{
    const pat_t *p = cur_pat();
    int k, bar = clamp(dsp_cur, 0, p->steps - 1) & ~15;
    uint32_t m = 0;
    for (k = 0; k < NKEYS; k++) {
        int w = white(k), n = bar + w;
        if (w >= 0 ? n < p->steps && (locked_step(n) ? blink() : p->s[n].n[0] && p->s[n].len) != (dsp_play && cur_play() == n) : -1 - w == bar / 16) m |= 1u << k;
    }
    return m;
}
static uint32_t punch_lights(void)       /* FX held: the keys that do something, and flashing those that are */
{
    int k;
    uint32_t m = 0;
    for (k = 0; k < NKEYS; k++) if ((uint32_t)white(k) < PU_N && (!(pkeys >> k & 1u) || blink())) m |= 1u << k;
    return m;
}
static uint32_t dice(uint32_t n)         /* 0 .. n - 1 */
{
    static uint32_t r = 0x2F6E2B1u;
    r ^= plat_ms() & 0xFFu;
    r ^= r << 13; r ^= r >> 17; r ^= r << 5;
    return n ? r % n : 0u;
}
static void keep2(void);
static const pat_t *kept(void) { return trk ? &undo2 : &undo; }
static int kept_of(void) { return trk ? undo2_of : undo_of; }
static void keep(void)                   /* the pattern as it is, for DICE to the left */
{
    int i;
    undo_both = 0;
    if (trk) { keep2(); return; }
    undo = *cur_pat(); undo_of = dsp_patn;
    for (i = 0; i < NLOCK; i++) undo_lock[i] = cur_lock()[i];
}
static void keep2(void) { int i, n = clamp(dsp_patn, 0, NPAT - 1); undo2 = dsp_pat2[n]; for (i = 0; i < NLOCK; i++) undo2_lock[i] = dsp_lock2[n][i]; undo2_of = dsp_patn; }       /* and the second track's */
static void dkeep(void) { if (dundo_of != dsp_patn) { dundo = *cur_drum(); dundo_of = dsp_patn; } }
static void beat(drum_pat_t *p)          /* a new beat: a kick on the one, a backbeat, hats, and something odd; its later bars the same but for a step or two */
{
    int i, k, dense = (int)dice(3), back = (int)dice(5), ev = 3 + (int)dice(4), off = (int)dice(4), four = dice(3) == 0;
    for (k = 0; k < NDRUM; k++) dl_clear(p, k, -1, -1);
    for (i = 0; i < p->len; i++) for (k = 0; k < NDRUM; k++) {
        uint32_t b = (uint32_t)i & 15u, c = 0, s = 0;
        if (i >= 16 && dice(100) >= 10u) { p->s[k][i] = p->s[k][i - 16]; continue; }
        if (k == DR_KICK) c = b == 0u ? 100u : four ? (b & 3u ? 6u : 96u) : b == 8u ? 45u : b == 10u || b == 6u || b == 3u ? 34u : b & 1u ? 8u : b == 4u || b == 12u ? 4u : 16u;
        else if (k == DR_SNARE) c = back == 4 ? (b == 8u ? 100u : 6u) : b == 4u || b == 12u ? 96u : b == 15u || b == 7u || b == 9u ? 16u : 4u;
        else if (k == DR_HAT) c = dense == 2 ? 88u : dense == 1 ? (b & 1u ? 22u : 90u) : (b & 3u) == 2u ? 96u : 20u;
        else c = (uint32_t)((i + off) * ev % 16 < ev) * 70u;
        if (dice(100) < c) {
            s = k == DR_HAT ? (b & 1u ? DS_SOFT : (b & 3u) == 2u && dice(3) == 0u ? DS_ACCENT : DS_HIT) : c > 90u ? (dice(3) ? DS_ACCENT : DS_HIT) : dice(2) ? DS_SOFT : DS_HIT;
            if (k != DR_KICK && dice(k == DR_HAT ? 9 : 14) == 0u) s |= (1u + dice(3)) << 2;
            if (c < 40u && dice(3) == 0u) s |= (2u + dice(3)) << 5;
        }
        p->s[k][i] = (uint8_t)s;
    }
}
static void step_text(int at, char *t) { cat(t, "STEP "); num(t, at + 1); }
static void bassline(drum_pat_t *p)      /* a new one for the bass: around PITCH, mostly out of the kick's way; its later bars the same but for a step or two */
{
    static const uint8_t SCALE[8] = {0, 0, 0, 3, 5, 7, 10, 12};
    int i, busy = 25 + (int)dice(30), root_ = dsp_bass.pitch;
    dl_clear(p, DR_BASS, -1, -1);
    for (i = 0; i < p->len; i++) {
        uint32_t s = 0;
        int kick = (p->s[DR_KICK][i] & 3) != 0;
        if (i >= 16 && dice(100) >= 10u) { p->s[DR_BASS][i] = p->s[DR_BASS][i - 16]; p->note[i] = p->note[i - 16]; continue; }
        if ((int)dice(100) < (kick ? 12 : i & 1 ? busy : busy + 20)) s = dice(4) ? DS_HIT : dice(2) ? DS_ACCENT : DS_SOFT;
        p->s[DR_BASS][i] = (uint8_t)s;
        p->note[i] = s ? (uint8_t)clamp(root_ + SCALE[dice(8)], BASS_LO, BASS_HI) : 0;
    }
}
static int boct;                         /* the keyboard's octave for the bass */
static int bwas;                         /* what the step whose key is down was before it, -1: put back already */
static int bass_keys(void) { return pg.view == V_DRUM && lane == DR_BASS && dsp_rec; }       /* the keys play the bass */
static void lane_play(int vel)           /* the chosen drum, or the bass at the chosen step's note: to hear a change while nothing plays */
{
    if (dsp_play) return;
    if (lane == DR_BASS) dsp_bass_key(cur_drum()->s[DR_BASS][dcur] & 3 ? cur_drum()->note[dcur] : 0, vel); else dsp_drum_key(lane, vel);
}
static void bass_own(int at, int note)   /* a step's own note; an empty one becomes a hit */
{
    drum_pat_t *p = cur_drum();
    char t[12] = "STEP ", x[8] = "";
    p->note[at] = (uint8_t)clamp(note, BASS_LO, BASS_HI);
    if (!(p->s[DR_BASS][at] & 3u)) p->s[DR_BASS][at] = DS_HIT;
    ui.pdirty = 1;
    num(t, at + 1); note_text(p->note[at], x);
    app_say(t, x);
}
static void lane_strike(int vel)         /* as the chosen step plays: with its locks, so to hear one being set */
{
    if (dsp_play) return;
    dsp_drum_step(lane, dsp_patn, dcur, vel);
}
static void turn_drum(int i, int32_t e)
{
    drum_pat_t *p = cur_drum();
    uint8_t *s;
    int8_t *kn;
    const pspec_t *q;
    int n, k, which = dl_which(i), own = ui.dlock || step_held();
    if (i < 0 || i >= DG_NP) return;
    q = &DG_SPEC[i];
    drum_read();
    s = &p->s[lane][dcur];
    n = (int)fm_clampf(dgv[i] + (float)e, q->lo, q->hi);
    if (i == DG_STEP) { dcur = clamp(n - 1, 0, p->len - 1); return; }
    if ((which >= 0 || i == DG_PITCH) && dsp_rec && dsp_play && !own) {     /* recorded as it is turned: into the steps playing */
        ui.live = -1 - i - lane * 64; ui.live_v = (float)n; ui.live_t = plat_ms();
        k = dsp_view.dstep;
        if (k < 0 || k >= p->len || dsp_view.pat != dsp_patn || !(p->s[lane][k] & 3u)) return;
        if (i == DG_PITCH) bass_own(k, n); else if (!dl_put(p, lane, which, k, n)) { ui.live = 0; return; }
        ui.pdirty = 1;
        return;
    }
    if (own && step_held() && bwas >= 0) { *s = bwas & 3 ? (uint8_t)bwas : DS_HIT; bwas = -1; bgone = 0; }    /* (a step's key held: it was to pick the step, not to change it) */
    if (i == DG_OWN || (own && i == DG_PITCH)) { bass_own(dcur, n); lane_strike(100); return; }
    if (own && which >= 0) {
        if (!dl_put(p, lane, which, dcur, n)) return;
        if (!(*s & 3u)) *s = DS_HIT;
        ui.pdirty = 1;
        lane_strike(100);
        return;
    }
    if (own && i != DG_HITS && i != DG_CHANCE) { app_say("NO LOCK", "FOR THIS ONE"); return; }
    ui.pdirty = 1;
    kn = lane == DR_BASS ? i == DG_DECAY ? &dsp_bass.decay : &dsp_bass.level : &dsp_kit.knob[lane][which >= 0 && which < DK_NP ? which : 0];
    if (i < 4 || i >= DG_SWEEP) { *kn = (int8_t)n; lane_play(100); }
    else if (i == DG_PITCH) { dsp_bass.pitch = (uint8_t)n; if (!dsp_play) dsp_bass_key(n, 100); }
    else if (i == DG_DRIVE || i == DG_HOLD || i == DG_PUNCH || i == DG_BFALL) {
        *(i == DG_DRIVE ? &dsp_bass.drive : i == DG_HOLD ? &dsp_bass.hold : i == DG_PUNCH ? &dsp_bass.punch : &dsp_bass.fall) = (uint8_t)n;
        lane_play(100);
    } else if (i == DG_HITS) *s = (uint8_t)((*s & 0xE3u) | (uint32_t)(n - 1) << 2);
    else if (i == DG_CHANCE) {           /* past always: only some times round, or in fills */
        if (n > 8) { if (!dl_put(p, lane, DL_WHEN, dcur, n - 8)) return; } else if ((k = drum_lock_at(p, lane, DL_WHEN, dcur)) >= 0) p->lock[k] = 0u;
        *s = (uint8_t)((*s & 0x1Fu) | (uint32_t)(n > 8 ? 0 : 8 - n) << 5);
    }
    else if (i == DG_SHIFT) {
        for (; e; e += e > 0 ? -1 : 1) for (n = 0; n < (lane == DR_BASS ? 2 : 1); n++) {      /* (the bass's notes too) */
            uint8_t *b = n ? p->note : p->s[lane], t = b[e > 0 ? p->len - 1 : 0];
            if (e > 0) { for (k = p->len - 1; k > 0; k--) b[k] = b[k - 1]; b[0] = t; }
            else { for (k = 0; k < p->len - 1; k++) b[k] = b[k + 1]; b[p->len - 1] = t; }
            if (!n) for (k = 0; k < NDLOCK; k++) { uint32_t w = p->lock[k]; int at = (int)(w >> 8 & 63u); if (w && (int)(w >> 19 & 7u) == lane && at < p->len) p->lock[k] = (w & ~(63u << 8)) | (uint32_t)((at + (e > 0 ? 1 : p->len - 1)) % p->len) << 8; }
        }
    } else if (i == DG_KIT || i == DG_SOUND) {       /* all four drums, or the chosen one */
        if (i == DG_KIT) for (k = 0; k < NDRUM; k++) dsp_kit.kit[k] = (uint8_t)n; else dsp_kit.kit[lane] = (uint8_t)n;
        app_say(i == DG_KIT ? "KIT" : LANE_NAME[lane], KIT_NAME[n]); if (!dsp_play) dsp_drum_key(lane < NDRUM ? lane : DR_KICK, 100); }
    else if (i == DG_PUMP) dsp_kit.pump = (uint8_t)n;
    else if (i == DG_VOLUME) dsp_kit.level = (uint8_t)n;
    else if (i == DG_LENGTH) {           /* longer: an empty step past the first bar is as the one a bar before */
        for (k = p->len > 16 ? p->len : 16; k < n; k++) {
            int j, any = 0;
            for (j = 0; j < NLANE; j++) any |= p->s[j][k];
            if (!any) { for (j = 0; j < NLANE; j++) p->s[j][k] = p->s[j][k - 16]; p->note[k] = p->note[k - 16]; for (j = 0; j < NDLOCK; j++) { uint32_t w = p->lock[j]; if (w && (int)(w >> 8 & 63u) == k - 16) dl_put(p, (int)(w >> 19 & 7u), (int)(w >> 14 & 31u), k, (int)(w & 255u)); } }
        }
        p->len = (uint8_t)n; dcur = clamp(dcur, 0, n - 1);
    } else if (i == DG_MUTE) dsp_kit.mute = (uint8_t)((dsp_kit.mute & ~(1 << lane)) | n << lane);
    else if (i == DG_EUCLID) { dkeep(); for (k = 0; k < p->len; k++) p->s[lane][k] = k * n % p->len < n ? k ? DS_HIT : DS_ACCENT : 0; }
    else if (e > 0) { dkeep(); if (lane == DR_BASS) bassline(p); else beat(p); app_say("DICE", lane == DR_BASS ? "NEW BASS LINE" : "NEW BEAT"); }
    else if (dundo_of == dsp_patn) { *p = dundo; dundo_of = -1; app_say("DICE", "UNDONE"); }
}
static void drum_pick(int k)             /* SEQ held on the drums' page: a white key picks a step, a black one the bar */
{
    int w = white(k), n = w >= 0 ? (dcur & ~15) + w : (-1 - w) * 16 + (dcur & 15);
    char t[12] = "STEP ", x[8] = "";
    if (n >= cur_drum()->len) return;
    dcur = n;
    num(t, n + 1);
    if (lane == DR_BASS && cur_drum()->s[DR_BASS][n] & 3u) note_text(cur_drum()->note[n] ? cur_drum()->note[n] : dsp_bass.pitch, x);
    app_say(t, x);
    ui.bar = 1;
}
static void bass_key(int k, uint32_t vel)        /* a note by hand, recorded: by the render as it plays, else into the step picked, and on to the next */
{
    int note = 29 + k + 12 * boct;
    char x[8] = "";
    if (!dsp_play) dsp_dhand = (uint16_t)(dsp_patn << 6 | dcur);
    dsp_bass_key(note, (int)vel);
    ui.bar = 1;
    if (!dsp_play) {
        bass_own(dcur, note);
        cur_drum()->s[DR_BASS][dcur] = vel > 108u ? DS_ACCENT : vel < 64u ? DS_SOFT : DS_HIT;
        dcur = (dcur + 1) % cur_drum()->len;
    } else { note_text(note, x); app_say("BASS", x); }
}
static int drum_key(int k, uint32_t vel) /* a key on the drums' page: white ones are steps, the first five black ones play a drum or the bass, the next five mute it */
{
    static const uint8_t NOTE[NDRUM] = {36, 38, 42, 45}, AFTER[4] = {DS_HIT, DS_NONE, DS_ACCENT, DS_SOFT};     /* a tap: a hit, an accent, a soft one, none */
    drum_pat_t *p = cur_drum();
    int w = white(k), n;
    ui.bar = 1;
    if (w >= 0) {
        n = (dcur & ~15) + w;
        if (n >= p->len) return 0;
        key_done();
        dcur = bstep = n; bkey = k; bpat = clamp(dsp_patn, 0, NPAT - 1); blane = lane; bwas = p->s[lane][n];
        p->s[lane][n] = p->s[lane][n] & 3u ? (uint8_t)((p->s[lane][n] & ~3u) | AFTER[p->s[lane][n] & 3u]) : DS_HIT;
        if (!(p->s[lane][n] & 3u)) { p->s[lane][n] = 0; bgone = 1; }
        else lane_strike((p->s[lane][n] & 3u) == DS_SOFT ? 57 : (p->s[lane][n] & 3u) == DS_HIT ? 99 : 127);
        ui.pdirty = 1;
        return 1;
    }
    n = -1 - w;
    if (n < NLANE) {
        lane = n; pg.sub = (uint8_t)clamp(pg.sub, 0, page_lo() + pages() - 1);
        if (n == DR_BASS) {
            char x[8] = "";
            note_text(dsp_bass.pitch, x);
            if (!dsp_rec) dsp_bass_key(0, (int)vel);
            app_say("BASS", dsp_rec ? "THE KEYS PLAY IT" : x);
            return 1;
        }
        if (dsp_rec && !dsp_play) dsp_dhand = (uint16_t)(dsp_patn << 6 | dcur);
        dsp_drum_key(n, (int)vel);
        plat_midi_send(0x09u | 0x99u << 8 | (uint32_t)NOTE[n] << 16 | vel << 24, TO_USB);
        plat_midi_send(0x08u | 0x89u << 8 | (uint32_t)NOTE[n] << 16, TO_USB);
        if (dsp_rec && !dsp_play) {      /* stopped: a step at a time */
            p->s[n][dcur] = vel > 108u ? DS_ACCENT : vel < 64u ? DS_SOFT : DS_HIT;
            dcur = (dcur + 1) % p->len; ui.pdirty = 1;
        } else app_say(LANE_NAME[n], KIT_NAME[dsp_kit.kit[n]]);
        return 1;
    }
    if (n < 2 * NLANE) {
        n -= NLANE;
        dsp_kit.mute ^= (uint8_t)(1u << n); ui.pdirty = 1;
        app_say(LANE_NAME[n], dsp_kit.mute >> n & 1u ? "MUTED" : "ON");
    }
    return 1;
}
static uint32_t drum_lights(uint32_t keys)
{
    const drum_pat_t *p = cur_drum();
    int k, at = dsp_play && dsp_view.pat == dsp_patn ? dsp_view.dstep : -1;
    uint32_t m = 0;
    if (bass_keys() && !ui.dlock) {      /* the keys down, and the note playing */
        if (at >= 0 && at < p->len && p->s[DR_BASS][at] & 3u) { k = (p->note[at] ? p->note[at] : dsp_bass.pitch) - 29 - 12 * boct; if (k >= 0 && k < NKEYS) keys ^= 1u << k; }
        return keys;
    }
    for (k = 0; k < NKEYS; k++) {
        int w = white(k), n = (dcur & ~15) + w, b = -1 - w;
        if (ui.dlock && w < 0) { if (b == dcur / 16) m |= 1u << k; continue; }
        if (w >= 0 ? n < p->len && (ui.dlock && (dl_any(p, lane, n) || (lane == DR_BASS && p->note[n])) ? blink() : (p->s[lane][n] & 3u) != 0) != (dsp_play && dsp_view.dstep == n) : b < NLANE ? b == lane : b < 2 * NLANE && !(dsp_kit.mute >> (b - NLANE) & 1u)) m |= 1u << k;
    }
    return m;
}
static void roll(pat_t *p)               /* a new pattern from the notes of the old, or a minor pentatonic */
{
    static const uint8_t PENTA[5] = {48, 51, 53, 55, 58};
    uint8_t pool[16];
    int i, k, n = 0;
    if (kept_of() != dsp_patn) keep();
    for (i = 0; i < p->steps; i++) for (k = 0; k < 4 && n < 16; k++) if (kept()->s[i].n[k]) {
        int j;
        for (j = 0; j < n && pool[j] != kept()->s[i].n[k]; j++) { }
        if (j == n) pool[n++] = kept()->s[i].n[k];
    }
    if (!n) for (n = 0; n < 5; n++) pool[n] = PENTA[n];
    for (i = 0; i < p->steps; i++) {
        step_t *s = &p->s[i], t = {{0, 0, 0, 0}, 100, 0, 0, 10 << 4 | 1};
        if (dice(100) < ((i & 3) ? 45u : 80u)) {
            int note = pool[dice((uint32_t)n)] + (dice(6) == 0 ? 12 : 0);
            t.n[0] = (uint8_t)(note > 127 ? note - 12 : note);
            t.vel = (uint8_t)(((i & 3) ? 60u : 95u) + dice(32));
            t.len = (uint8_t)(1u + dice(dice(4) ? 4u : 10u));
            if (dice(5) == 0) t.play = (uint8_t)((4u + dice(6)) << 4 | 1u);
            if (dice(9) == 0) t.play = (uint8_t)((t.play & 0xF0u) | (2u + dice(3)));
        }
        *s = t;
    }
}
/* a bass line: a motif of a bar over a root, its later bars the same but for a step or two. Short notes and slides (a note held
 * into the next: in MONO or LEGATO it glides), accents, octaves */
static void acid(pat_t *p)
{
    static const uint8_t SCALE[3][8] = {{0, 0, 3, 5, 7, 10, 12, 12}, {0, 0, 1, 3, 7, 8, 10, 12}, {0, 0, 2, 3, 5, 7, 10, 12}};     /* minor pentatonic, phrygian, minor: the root twice as likely */
    const uint8_t *sc = SCALE[dice(3)];
    uint32_t busy = 55u + dice(30), slides = 12u + dice(22), acc = 15u + dice(25);
    int i, k;
    if (kept_of() != dsp_patn) keep();
    for (i = 0; i < p->steps; i++) {
        step_t t = {{0, 0, 0, 0}, 84, 0, 0, 10 << 4 | 1};
        if (i >= 16 && dice(100) >= 12u) { p->s[i] = p->s[i - 16]; continue; }
        if (i == 0 || dice(100) < ((i & 3) ? busy : busy + 15u)) {
            k = root + sc[dice(8)] + (dice(7) == 0 ? 12 : 0);
            t.n[0] = (uint8_t)clamp(i == 0 ? root : k, 1, 127);
            t.vel = (uint8_t)(dice(100) < acc ? 124u : 72u + dice(20));
            t.len = (uint8_t)(dice(100) < slides ? 5u : 2u);
        }
        p->s[i] = t;
    }
    for (i = 0; i < p->steps; i++) p->s[i].slide = p->s[(i + p->steps - 1) % p->steps].len == 5 && p->s[i].n[0];           /* (so it glides in any engine) */
}
static void euclid(pat_t *p, int hits)   /* so many of the steps, as even as they go: with the pattern's notes in their order, or the root */
{
    int i, k, n = 0, at = -1;
    if (kept_of() != dsp_patn) keep();
    cur_moved();
    for (i = 0; i < kept()->steps; i++) n += kept()->s[i].n[0] && kept()->s[i].len;
    for (i = 0; i < p->steps; i++) {
        step_t t = {{0, 0, 0, 0}, 100, 0, 0, 10 << 4 | 1};
        if (i * hits % p->steps < hits) {
            if (n) { do { at = (at + 1) % kept()->steps; } while (!kept()->s[at].n[0] || !kept()->s[at].len); t = kept()->s[at]; }
            else { t.n[0] = (uint8_t)root; t.len = 2; for (k = 1; k < 4; k++) t.n[k] = 0; }
        }
        p->s[i] = t;
    }
}
static void swap(void *a, void *b, int n);
static void undo2_back(void)             /* the second track's pattern as keep2 had it, and it as it was */
{
    int n = clamp(dsp_patn, 0, NPAT - 1);
    dsp_two_moves[n]++;
    swap(&dsp_pat2[n], &undo2, sizeof undo2); swap(dsp_lock2[n], undo2_lock, sizeof undo2_lock);
    undo2_of = -1; dsp_lock_edits++; ui.pdirty = 1;
}
static void pat_sound(int n);
static void turn_seq(int i, int32_t e)
{
    pat_t *p = cur_pat();
    step_t *s = cur_step();
    const pspec_t *q = &SQ_SPEC[i];
    float v;
    int k, n;
    seq_read();
    v = fm_clampf(sqv[i] + (float)e, q->lo, q->hi);
    n = (int)v;
    if (i == SQ_STEP || i == SQ_STEP2 || i == SQ_STEP3) { dsp_cur = clamp(n - 1, 0, p->steps - 1); return; }
    if (i == SQ_TEMPO) { set.arp[AR_TEMPO] = v; dirty = 1; send_play(); return; }
    if (i == SQ_PATTERN) {
        dsp_patn = n - 1; set.pat = dsp_patn; dirty = 1; dsp_cur = clamp(dsp_cur, 0, cur_pat()->steps - 1);
        if (!dsp_play) pat_sound(dsp_patn);              /* (playing: as it begins) */
        return;
    }
    if (i == SQ_ROOT) { root = n; return; }
    if (i == SQ_GROW || i == SQ_HOME || i == SQ_WAY) { cur_grow()[i - SQ_GROW] = (uint8_t)n; dirty = 1; return; }
    if (i == SQ_KEEP) {                  /* to the right what has grown becomes the pattern (DICE to the left goes back); to the left all of it goes home */
        int at = clamp(dsp_patn, 0, NPAT - 1);
        if (!dsp_grown_on_n(trk, at)) { app_say("GROW", "NOTHING YET"); return; }
        if (e > 0) { if (kept_of() != dsp_patn) keep(); (trk ? dsp_grow2_do : dsp_grow_do)[at] = GD_KEEP; app_say("GROW", "KEPT"); }
        else { (trk ? dsp_grow2_do : dsp_grow_do)[at] = GD_HOME; app_say("GROW", "BACK HOME"); }
        return;
    }
    if (i == SQ_POS) { dsp_song_at = clamp(song_i() + e, 0, dsp_song.n < NSONG ? dsp_song.n : NSONG - 1); return; }
    ui.pdirty = 1;
    if (i == SQ_NOTE) {
        if (!s->n[0]) {                                  /* an empty step: the nearest note before it */
            for (k = dsp_cur - 1; k >= 0 && !p->s[k].n[0]; k--) { }
            s->n[0] = k >= 0 ? p->s[k].n[0] : 60;
            s->len = 3;
            return;
        }
        for (k = 0; k < 4; k++) if (s->n[k] && ((int)s->n[k] + e < 1 || (int)s->n[k] + e > 127)) return;
        for (k = 0; k < 4; k++) if (s->n[k]) s->n[k] = (uint8_t)((int)s->n[k] + e);
    } else if (i == SQ_LENGTH) { if (s->n[0]) s->len = (uint8_t)n; }
    else if (i == SQ_VEL) s->vel = (uint8_t)n;
    else if (i == SQ_CHANCE) s->play = step_play(n, 0, step_hits(s->play));
    else if (i == SQ_HITS) s->play = step_play(step_chance(s->play), step_when(s->play), n);
    else if (i == SQ_SLIDE) s->slide = n != 0;
    else if (i == SQ_WHEN) s->play = step_play(step_when(s->play) ? 10 : step_chance(s->play), n, step_hits(s->play));
    else if (i == SQ_RAMP) p->ramp = (uint8_t)n;
    else if (i == SQ_SHIFT) {
        cur_moved();
        for (; e; e += e > 0 ? -1 : 1) {
            step_t t = p->s[e > 0 ? p->steps - 1 : 0];
            uint32_t *w = cur_lock();
            for (k = 0; k < NLOCK; k++) if (w[k] && (int)(w[k] >> 16 & 63u) < p->steps)
                w[k] = (w[k] & ~(63u << 16)) | (uint32_t)(((int)(w[k] >> 16 & 63u) + (e > 0 ? 1 : p->steps - 1)) % p->steps) << 16;
            for (k = 0; k < PU_N && !trk; k++) if (pfrom[k] >= 0 && pfrom[k] >> 8 == clamp(dsp_patn, 0, NPAT - 1) && (pfrom[k] & 255) < p->steps)      /* (one being recorded goes along) */
                pfrom[k] = (int16_t)((pfrom[k] & ~255) | ((pfrom[k] & 255) + (e > 0 ? 1 : p->steps - 1)) % p->steps);
            if (e > 0) { for (k = p->steps - 1; k > 0; k--) p->s[k] = p->s[k - 1]; p->s[0] = t; }
            else { for (k = 0; k < p->steps - 1; k++) p->s[k] = p->s[k + 1]; p->s[p->steps - 1] = t; }
        }
        dsp_lock_edits++;                /* (a punch-in's step may be another now) */
    } else if (i == SQ_STEPS) { p->steps = (uint8_t)n; dsp_cur = clamp(dsp_cur, 0, n - 1); }
    else if (i == SQ_RATE) p->rate = (uint8_t)n;
    else if (i == SQ_SWING) p->swing = (uint8_t)n;
    else if (i == SQ_TRANSP) p->transpose = (int8_t)n;
    else if (i == SQ_MUTATE) p->mutate = (uint8_t)n;
    else if (i == SQ_PLAYS) dsp_song.on = (uint8_t)n;
    else if (i == SQ_SPAT) {
        int at = song_i();
        if (at == dsp_song.n) {          /* past the last: one more */
            if (e > 0) { dsp_song.e[at].times = 1; dsp_song.e[at].pat = (uint8_t)clamp(dsp_patn, 0, NPAT - 1); dsp_song.n++; }
        } else if (n > 0) dsp_song.e[at].pat = (uint8_t)(n - 1);
        else {                           /* below 1: out of the song */
            for (k = at; k + 1 < dsp_song.n; k++) dsp_song.e[k] = dsp_song.e[k + 1];
            dsp_song.n--;
            app_say("SONG", "TAKEN OUT");
        }
    } else if (i == SQ_TIMES) { if (song_i() < dsp_song.n) dsp_song.e[song_i()].times = (uint8_t)n; }
    else if (i == SQ_SOUND) {            /* the preset playing becomes the pattern's, or it keeps whatever plays */
        if (e < 0) { p->snd_eng = p->snd_pre = p->spare = 0; app_say("SOUND", "AS IT IS"); }
        else if (set.preset == VISITOR) app_say("SOUND", "SAVE IT FIRST");
        else { p->snd_pre = set.preset; p->spare = (uint8_t)pat_check(set.preset); p->snd_eng = (uint8_t)(set.eng + 1); app_say(ENG_NAME[set.eng], preset_name()); }
    } else if (i == SQ_EUCLID) { euclid(p, clamp(n, 0, p->steps)); }
    else if (i == SQ_DICE || i == SQ_ACID) {
        if (e > 0 || kept_of() == dsp_patn) cur_moved();
        if (e > 0 && i == SQ_ACID) { acid(p); app_say("ACID", "NEW LINE"); }
        else if (e > 0) { roll(p); app_say("DICE", "NEW PATTERN"); }
        else if (trk) { if (undo2_of == dsp_patn) { undo2_back(); undo_both = 0; app_say(i == SQ_ACID ? "ACID" : "DICE", "UNDONE"); } }
        else if (undo_of == dsp_patn) {
            *p = undo; undo_of = -1;
            for (k = 0; k < PU_N; k++) pfrom[k] = -1;     /* (one being recorded: where it began may have moved, so it takes none away) */
            for (k = 0; k < NLOCK; k++) dsp_lock[clamp(dsp_patn, 0, NPAT - 1)][k] = undo_lock[k];
            if (undo_both && undo2_of == dsp_patn) undo2_back();
            undo_both = 0;
            dsp_lock_edits++;
            app_say(i == SQ_ACID ? "ACID" : "DICE", "UNDONE");
        }
    }
}
/* a button down since t (kept as plat_ms() | 1, 0: not): for ms or longer? t can be a millisecond ahead, so signed */
static int held_for(uint32_t t, int32_t ms) { return (int32_t)(plat_ms() - t) >= ms; }
static float turned(const pspec_t *s, float v, int32_t e)
{
    if (s->isint && s->scale == 1) {                 /* a long range of whole numbers: by a thirtieth, a sample at the least */
        int32_t n = (int32_t)v, d = n / 32 + 1;
        return fm_clampf((float)(n + e * d), s->lo, (float)ZIP_LOOP);
    }
    if (s->isint) return fm_clampf(v + (float)e, s->lo, s->hi);
    return spec_value(s, spec_norm(s, v) + 0.01f * (float)e);
}
static void turn_two(int i, int32_t e)
{
    int n;
    two_read();
    n = (int)fm_clampf(twv[i] + (float)e, TW_SPEC[i].lo, TW_SPEC[i].hi);
    ui.pdirty = 1;
    if (i == TW_SOUND) {
        if (n == (int)twv[i]) return;
        if (!n) two_sound(-1, 0); else if (n <= AC_NPRESET) two_sound(ENG_ACID, n - 1); else if (n <= AC_NPRESET + OL_NPRESET) two_sound(ENG_OPL, n - 1 - AC_NPRESET); else two_sound(ENG_GLOSS, n - 1 - AC_NPRESET - OL_NPRESET);
        if (trk && pg.view == V_EDIT) { pg.sub = 0; if (!two.eng1) pg.view = V_SEQ; }
        app_say(two.eng1 ? ENG_NAME[two.eng1 - 1] : "TRACK 2", two.eng1 ? PRE[two.eng1 - 1][two.preset].name : "OFF");
        return;
    }
    if (i == TW_LEVEL) two.level = (uint8_t)n; else if (i == TW_MUTE) two.mute = (uint8_t)n; else if (i == TW_FX) two.fx = (uint8_t)n; else two.ch = (uint8_t)n;
    two_send(0);
}
static int moves_on(int to, int32_t e)   /* from one thing that can be moved to the next */
{
    int t;
    for (; e > 0; e--) { for (t = to + 1; t < 3 + NPS[set.eng] && !movable(t); t++) { } if (t < 3 + NPS[set.eng]) to = t; }
    for (; e < 0; e++) { for (t = to - 1; t > 0 && !movable(t); t--) { } if (t >= 0) to = t; }
    return to;
}
static int mod_first(void) { int p, k; for (p = 0; p < 3; p++) for (k = 0; k < 4; k++) if (movable(3 + PAGE[set.eng][p][k])) return 3 + PAGE[set.eng][p][k]; return 1; }      /* the first of the sound's settings that can be moved */
static int mod_target(void)              /* one of the settings on the sound's own pages, but for its envelope */
{
    int i, n;
    for (n = 0; n < 40; n++) { i = PAGE[set.eng][dice(3)][dice(4)]; if (movable(3 + i)) return 3 + i; }
    return 1;
}
static void mod_dice(void)               /* three connections: a drum that plays here, one that picks another place each time, and something of the notes' or its own */
{
    int i, j, n = 0, from, on[NLANE + 1];
    mod_t m;
    for (i = 0; i < NLANE; i++) for (j = 0; j < cur_drum()->len; j++) if (cur_drum()->s[i][j] & 3u && !(dsp_kit.mute >> i & 1u)) { on[n++] = i; break; }
    if (two.eng1 && !two.mute) for (j = 0; j < dsp_pat2[dsp_patn].steps; j++) if (dsp_pat2[dsp_patn].s[j].n[0]) { on[n++] = NLANE; break; }
    mod_keep();
    for (i = 0; i < NMOD; i++) {
        from = n && i < 2 ? (i ? MF_RKICK : MF_KICK) + on[dice((uint32_t)n)] : MF_VEL + (int)dice(5);
        m.from = (uint8_t)(i < 3 ? from : MF_NONE);
        for (j = 0; j < 20; j++) { int k; m.to = (uint8_t)mod_target(); for (k = 0; k < i && dsp_mod[set.eng][k].to != m.to; k++) { } if (k == i) break; }
        m.depth = (int8_t)((dice(2) ? 1 : -1) * (int)(25u + dice(50)));
        m.time = (uint8_t)(m.from >= MF_DRIFT ? 60u + dice(35) : m.from >= MF_RKICK ? dice(45) : 25u + dice(45));
        if (i == 3) { m.to = 0; m.depth = 0; m.time = 0; }
        dsp_mod[set.eng][i] = m;
    }
}
static void turn_mod(int k, int32_t e)
{
    mod_t *m = &dsp_mod[set.eng][clamp(pg.sub - 1, 0, NMOD - 1)], t = *m;
    if (pg.sub > NMOD) {
        if (k == MK_AMOUNT) { mod_amount = clamp(mod_amount + e, 0, 200); dirty = 1; send_play(); }
        else if (k == MK_DRUMS) { dsp_kit.level = (uint8_t)clamp(dsp_kit.level + e, 0, 100); ui.pdirty = 1; }
        else if (k == MK_DICE && e > 0) { mod_dice(); dirty = 1; app_say("DICE", "NEW CABLES"); }
        else if (k == MK_DICE && mundo_of == set.eng) { int i; for (i = 0; i < NMOD; i++) dsp_mod[set.eng][i] = mundo[i]; mundo_of = -1; dirty = 1; app_say("DICE", "UNDONE"); }
        return;
    }
    if (k == MD_FROM) {
        t.from = (uint8_t)clamp(t.from + e, 0, MF_N - 1);
        if (!t.to && !t.depth) { t.to = (uint8_t)mod_first(); t.depth = 50; t.time = 45; }        /* (a new one is heard at once) */
    } else if (k == MD_DEPTH) t.depth = (int8_t)clamp(t.depth + e, -100, 100);
    else if (k == MD_TO) t.to = (uint8_t)moves_on(t.to, e);
    else t.time = (uint8_t)clamp(t.time + e, 0, 100);
    *m = t;
    dirty = 1;
}
static void turn_k(int k, int32_t e)
{
    float *v;
    const pspec_t *s = knob_of(k, &v);
    int i = knob(k), again = 0;
    if (!s) return;
    ui.turned[k] = plat_ms();
    ui.bar = 1;
    ui.say = (uint8_t)(k + 1);
    if (s >= TW_SPEC && s < TW_SPEC + TW_NP) { turn_two((int)(s - TW_SPEC), e); return; }
    if (pg.view == V_SEQ) { turn_seq(sq_at(k), e); return; }
    if (pg.view == V_DRUM) { turn_drum(dg_at(k), e); return; }
    {   /* a step's own: SEQ held, for the step picked; REC while it plays, for the one playing */
        int id = lock_id(k), own, st = ui.lock ? clamp(dsp_cur, 0, cur_pat()->steps - 1) : cur_play();
        if (ui.lock && id < 0) { app_say("NO LOCK", "FOR THIS ONE"); return; }
        if (id >= 0 && (ui.lock || (dsp_rec && dsp_play && st >= 0 && dsp_view.pat == dsp_patn))) {
            float *at, x;
            knob_see(k, &at, &own);
            x = turned(s, *at, e);
            if (id == LOCK_ENG(ENG_ZIP, ZI_SOURCE)) x = fm_maxf(x, 1.0f);
            if (!lock_set(id, st, x)) return;
            if (id == LOCK_ENG(ENG_WOB, WO_WOB_RATE)) lock_set(LOCK_ENG(ENG_WOB, WO_WOB_SYNC), st, 0.0f);
            if (!ui.lock) { ui.live = id + 1; ui.live_v = x; ui.live_t = plat_ms(); }
            return;
        }
    }
    if (trk && pg.view == V_EDIT) {      /* the second track's sound */
        int g = two.eng1 - 1;
        if (g < 0) { app_say("TRACK 2", "IS OFF"); return; }
        *v = turned(s, *v, e);
        ui.pdirty = 1;
        dsp_two(g, two_v, (g == ENG_OPL && (i == OL_VOICES || i == OL_VOICE_MODE)) || (g == ENG_GLOSS && i == GS_MODE));
        return;
    }
    if (pg.view == V_LFO && pg.sub) { turn_mod(k, e); return; }
    dirty = 1;
    if (pg.view == V_LFO && k == LF_TO) {
        *v = (float)moves_on((int)*v, e);
        send_play();
        return;
    }
    *v = turned(s, *v, e);
    if (i < 0) { send_play(); return; }
    if (set.eng == ENG_ZIP && i == ZI_SOURCE && set.v[i] < 1.0f)     /* (no files here) */
        set.v[i] = 1.0f;
    if (set.eng == ENG_WOB && i == WO_WOB_RATE)      /* turning the rate frees the wobble from the tempo */
        set.v[WO_WOB_SYNC] = 0.0f;
    if (set.eng == ENG_ORBIT) again = i == OR_VOICES || i == OR_VOICE_MODE;      /* these set the voices up anew */
    else if (set.eng == ENG_MODAL) again = i == MO_VOICES;
    else if (set.eng == ENG_ZIP) again = i == ZI_VOICES || i == ZI_VOICE_MODE;
    else if (set.eng == ENG_OPL) again = i == OL_VOICES || i == OL_VOICE_MODE;
    else if (set.eng == ENG_GLOSS) again = i == GS_MODE;
    dsp_set(set.eng, set.v, again);
}
static void show(int view)               /* a page's button: there, or back from it */
{
    if (view != V_SEQ && view != V_EDIT) trk = 0;
    if (trk && view == V_EDIT) { pg.view = (uint8_t)(pg.view == V_EDIT ? V_SEQ : V_EDIT); pg.sub = pg.view == V_SEQ; ui.bar = 1; ui.say = 5; return; }         /* (from its page to its sound, and back) */
    pg.view = (uint8_t)(pg.view == view ? V_SOUND : view);
    if (pg.view != view) trk = 0;
    pg.sub = 0;
    ui.bar = 1;
    ui.say = 5;
}
static void step_page(int d, int wrap)
{
    int n = pages(), lo = page_lo(), p = (pg.view == V_SOUND ? set.page : pg.sub - lo) + d;
    p = lo + (wrap ? (p + n) % n : (int)clamp(p, 0, n - 1));
    if (pg.view == V_SOUND) set.page = (uint8_t)p; else pg.sub = (uint8_t)p;
    ui.bar = 1;
    ui.say = 5;
}
static void step_preset(int32_t d)
{
    if (trk) { turn_two(TW_SOUND, d); ui.bar = 1; return; }
    int e = set.eng, p = set.preset == VISITOR ? 0 : set.preset, u;                  /* an engine's own, then its user presets, then the next engine */
    for (; d > 0; d--)
        if (p < USER0 && p + 1 < NPRE[e]) p++;
        else if ((u = user_next(e, p < USER0 ? -1 : p - USER0, 1)) >= 0) p = USER0 + u;
        else { e = (e + 1) % NENG; p = 0; }
    for (; d < 0; d++)
        if (p < USER0 && p > 0) p--;
        else {
            if (p == 0) { e = (e + NENG - 1) % NENG; p = USER0 + NUSER; }
            u = user_next(e, p - USER0, -1);
            p = u >= 0 ? USER0 + u : NPRE[e] - 1;
        }
    load_preset(e, p);
    dirty = 1;
    app_say(ENG_NAME[e], preset_name());
}
static void step_engine(int32_t d)
{
    if (trk) { static const uint8_t E[3] = {ENG_ACID, ENG_OPL, ENG_GLOSS}; int at = two.eng1 == ENG_OPL + 1 ? 1 : two.eng1 == ENG_GLOSS + 1 ? 2 : two.eng1 || d < 0 ? 0 : 2, e = E[(at + (d > 0 ? 1 : 2)) % 3]; two_sound(e, 0); ui.pdirty = 1; ui.bar = 1; if (pg.view == V_EDIT) pg.sub = 0; app_say("TRACK 2", ENG_NAME[e]); return; }
    int e = (set.eng + (d > 0 ? 1 : NENG - 1)) % NENG;
    load_preset(e, 0);
    dirty = 1;
    app_say("ENGINE", ENG_NAME[e]);
}
/* ---- a pattern's own sound */
static int sound_of(int n, float *v)     /* the settings pattern n brings, 1; 0: none, or it is the one playing */
{
    const pat_t *p = &dsp_pat[clamp(n, 0, NPAT - 1)];
    int e = p->snd_eng - 1, i;
    if (e < 0 || (e == set.eng && p->snd_pre == set.preset)) return 0;
    if (p->snd_pre < USER0) { for (i = 0; i < MAXP; i++) v[i] = i >= NPS[e] ? 0.0f : p->snd_pre < NPRE[e] ? PRE[e][p->snd_pre].v[i] : PRE[e][0].v[i]; return 1; }
    i = p->snd_pre - USER0;
    if (i >= NUSER || user_eng[i] != e + 1 || p->spare != pat_check(p->snd_pre)) return 0;       /* (deleted since, or another's place now) */
    {
        const user_t *u = &user_obj(i / UPER)->u[i % UPER];
        for (i = 0; i < MAXP; i++) v[i] = i < NPS[e] ? user_value(e, i, u->v[i]) : 0.0f;
    }
    return 1;
}
static void pat_sound(int n)             /* now (nothing plays) */
{
    float *v = vtmp;
    const pat_t *p = &dsp_pat[clamp(n, 0, NPAT - 1)];
    if (sound_of(n, v)) { load_preset(p->snd_eng - 1, p->snd_pre); dirty = 1; ui.bar = 1; }
}
static struct { float v[MAXP]; int eng, pre; uint32_t key, sum; } ready[2] = {{.key = ~0u}, {.key = ~0u}};        /* the sounds the render has waiting */
static uint32_t took;
static void sounds_back(int place)       /* a preset is gone or another: nothing waits with what it was */
{
    int i;
    for (i = 0; i < 2; i++) if (ready[i].pre == USER0 + place) { dsp_next_sound(i, -1, 0, 0); ready[i].key = ~0u; }
}
static void prepare(int at, int n)
{
    const pat_t *p = &dsp_pat[n];
    uint32_t k = (uint32_t)n | (uint32_t)p->snd_eng << 4 | (uint32_t)p->snd_pre << 8 | (uint32_t)set.eng << 16 | (uint32_t)set.preset << 20;
    uint32_t sum = (uint32_t)p->spare << 16 | (p->snd_pre >= USER0 && p->snd_pre - USER0 < NUSER ? user_sum[p->snd_pre - USER0] : 0u);      /* (its place may be emptied, or another's) */
    if (k == ready[at].key && sum == ready[at].sum) return;
    dsp_next_sound(at, -1, 0, 0);        /* taken back first: what ready says must be what plays */
    if (took != dsp_view.sounds) return; /* (it has just begun: next frame) */
    ready[at].key = k; ready[at].sum = sum;
    if (sound_of(n, ready[at].v)) { ready[at].eng = p->snd_eng - 1; ready[at].pre = p->snd_pre; dsp_next_sound(at, n, ready[at].eng, ready[at].v); }
}
static void follow(void)                 /* each frame: the song's pattern on the page, and the next pattern's sound ready */
{
    static int playing = -1;
    int n, now_pat = dsp_play ? dsp_view.pat : -1;       /* (read before sounds: a pattern that is new here has its sound counted there) */
    __asm__ volatile("" ::: "memory");
    if (took != dsp_view.sounds) {       /* a pattern began with its sound: here too, unless another was chosen since */
        int b;
        took = dsp_view.sounds;
        __asm__ volatile("" ::: "memory");
        b = dsp_brought();
        if (b) {
            int e = ready[b - 1].eng, pre = ready[b - 1].pre;
            if (pre >= USER0 && pre - USER0 < NUSER && user_eng[pre - USER0] != e + 1) pre = 0;     /* (deleted this very moment: the sound stays) */
            if (pre >= USER0 && pre - USER0 < NUSER) { const user_t *u = &user_obj((pre - USER0) / UPER)->u[(pre - USER0) % UPER]; for (n = 0; n <= UNAME; n++) user_now[n] = u->name[n]; }
            if (e != set.eng && pg.view == V_EDIT) pg.sub = 0;
            if (e != set.eng && set.lfo[LF_TO] >= 3.0f) { set.lfo[LF_TO] = 0.0f; send_play(); }
            set.eng = (uint8_t)e; set.preset = (uint8_t)pre;
            for (n = 0; n < MAXP; n++) set.v[n] = ready[b - 1].v[n];
        }
        ui.bar = 1;
        ready[0].key = ready[1].key = ~0u;
    }
    if (dsp_view.song >= 0 && dsp_play && dsp_view.pat != dsp_patn && !ui.lock) { dsp_patn = dsp_view.pat; set.pat = dsp_patn; dsp_cur = clamp(dsp_cur, 0, cur_pat()->steps - 1); ui.bar = 1; }
    if (now_pat != playing) {            /* one that began without it (MIDI's continue, or a preset chosen at that moment) */
        playing = now_pat;
        if (playing >= 0 && dsp_view.step >= 0) pat_sound(playing);
    }
    prepare(0, dsp_next_pat());
    prepare(1, dsp_first_pat());
}
#if FM1B_EMU || defined __wasm__
#define clock_send(b) plat_midi_send(0x0Fu | (b) << 8, TO_USB)       /* (the browser has no other way) */
#else
#define clock_send(b) (void)plat_midi_rt(0x0Fu | (b) << 8)
#endif
void app_tick_fast(void)
{
    int out = dsp_tick();
    if (out & 1) clock_send(0xFCu);
    if (out & 2) clock_send(0xFAu);
    if (out & 4) clock_send(0xF8u);
}

/* ---- a pattern copied */
static pat_t clip2;
static uint32_t clip2_lock[NLOCK];
static pat_t clip PLAT_SPARE;
static uint32_t clip_lock[NLOCK] PLAT_SPARE;
static uint8_t clip_full;
static void copy_pattern(void)
{
    int i;
    clip = dsp_pat[clamp(dsp_patn, 0, NPAT - 1)]; clip_full = 1; dclip = *cur_drum(); clip2 = dsp_pat2[clamp(dsp_patn, 0, NPAT - 1)];
    for (i = 0; i < NLOCK; i++) clip2_lock[i] = dsp_lock2[clamp(dsp_patn, 0, NPAT - 1)][i];
    for (i = 0; i < NLOCK; i++) clip_lock[i] = dsp_lock[clamp(dsp_patn, 0, NPAT - 1)][i];
    app_say("PATTERN", "COPIED");
}
static void paste_pattern(void)
{
    int i, n = clamp(dsp_patn, 0, NPAT - 1);
    if (!clip_full) { app_say("NOTHING", "COPIED YET"); return; }
    { uint8_t t = trk; trk = 0; keep(); trk = t; }       /* (all of it, whichever page this is) */
    dsp_seq_moves[n]++;
    dkeep(); keep2(); undo_both = 1;
    dsp_two_moves[n]++;
    dsp_pat[n] = clip; dsp_drum[n] = dclip; dsp_pat2[n] = clip2;
    for (i = 0; i < NLOCK; i++) dsp_lock2[n][i] = clip2_lock[i];
    for (i = 0; i < NLOCK; i++) dsp_lock[n][i] = clip_lock[i];
    dsp_lock_edits++;
    dsp_cur = clamp(dsp_cur, 0, cur_pat()->steps - 1);
    ui.pdirty = 1; ui.bar = 1;
    app_say("PATTERN", "PASTED");
}
static void swap(void *a, void *b, int n)          /* a word at a time where both lie so: the render reads locks meanwhile, and must see each whole */
{
    uint8_t *x = a, *y = b, t;
    if (!(((uintptr_t)a | (uintptr_t)b | (uintptr_t)n) & 3u)) {
        volatile uint32_t *p = a, *q = b;
        for (; n > 0; n -= 4) { uint32_t w = *p; *p++ = *q; *q++ = w; }
    }
    for (; n > 0; n--) { t = *x; *x++ = *y; *y++ = t; }
}
static void snap_back(void)              /* EDIT held: the pattern on the page, the drums' kit and the sound as they were saved. TEMPO, GLO, the octave and the song stay */
{
    float *v = vtmp;
    int i, n = clamp(dsp_patn, 0, NPAT - 1), e = set.eng, rec = dsp_rec;
    float tempo = set.arp[AR_TEMPO];
    const settings_t *g = &pats.g;
    if (ui.torn >> n & 1) { app_say("NOT BACK", "SAVE FAILED"); return; }
    if (plat_store_load(OBJ_SETTINGS, &pats.g, sizeof(settings_t)) != (int)sizeof(settings_t) || !set_fine(&pats.g)) { app_say("NOTHING", "SAVED YET"); return; }
    undo_of = dundo_of = undo2_of = -1;  /* (only here: when it doesn't go back, DICE keeps what it had) */
    patterns_load(n); drums_load(n); two_load(n);        /* (into the undo buffers, and below the two change places: DICE to the left goes back) */
    if (plat_store_load(OBJ_SETTINGS, &pats.g, sizeof(settings_t)) != (int)sizeof(settings_t) || !set_fine(&pats.g)) return;        /* (again: they share the room) */
    set.eng = g->eng; set.preset = g->preset; set.more[MORE_USER] = g->more[MORE_USER];
    for (i = 0; i < MAXP; i++) set.v[i] = g->v[i];
    for (i = 0; i < LF_NP; i++) set.lfo[i] = g->lfo[i];
    for (i = 0; i < AR_NP; i++) set.arp[i] = g->arp[i];
    for (i = 0; i < 12; i++) set.fx[i] = g->fx[i];
    for (i = 12; i < FX_NP; i++) set.fx2[i - 12] = g->fx2[i - 12];
    set.arp[AR_TEMPO] = tempo;
    set_settle();
    mod_keep(); mods_load(set.eng);      /* (the other engines' stay; MOD MAKE's DICE to the left goes back) */
    grows_load(n);                       /* (this pattern's GROW, HOME and WAY; the others' stay) */
    send_play();
    key_done();
    dsp_rec = 0;                         /* (the render writes no note into it meanwhile) */
    dsp_seq_moves[n]++;
    undo2_back(); undo2_of = dsp_patn; undo_both = 1; two_send(1);
    swap(&dsp_pat[n], &undo, sizeof undo); swap(dsp_lock[n], undo_lock, sizeof undo_lock); swap(&dsp_drum[n], &dundo, sizeof dundo);
    dsp_rec = rec;
    dsp_lock_edits++;
    pkept = dsp_punch;                   /* (punch-ins held now were begun over the other: not recorded into this one) */
    undo_of = dundo_of = dsp_patn;
    dsp_cur = clamp(dsp_cur, 0, cur_pat()->steps - 1);
    if (sound_of(n, v)) load_preset(dsp_pat[n].snd_eng - 1, dsp_pat[n].snd_pre);      /* (the pattern's own sound, as when it begins) */
    else { send_play(); dsp_set(set.eng, set.v, 1); }
    if (e != set.eng && pg.view == V_EDIT) pg.sub = 0;
    dirty = 1; ui.bar = 1;
    app_say("BACK", "AS SAVED");
}
static uint32_t lock_place(void) { return (uint32_t)(trk ? dsp_two_moves : dsp_seq_moves)[clamp(dsp_patn, 0, NPAT - 1)] << 20 | (uint32_t)dsp_patn << 16 | (uint32_t) (ui.dlock ? (lane + 1) << 8 | dcur : dsp_cur); }       /* the step SEQ held is at */
static void edit_page(void)              /* EDIT tapped */
{
    if (pg.view == V_DRUM) { pg.sub = pg.sub < 4 ? 4 : 0; ui.bar = 1; ui.say = 5; }        /* all there is to the drum's sound, and back */
    else if (trk && !two.eng1) app_say("TRACK 2", "IS OFF");
    else show(V_EDIT);
}
static void unlock_all(void)             /* SEQ held, HOME tapped: the step without its locks */
{
    int n;
    if (ui.dlock) {
        n = dl_clear(cur_drum(), lane, dcur, DL_WHEN);
        if (lane == DR_BASS && cur_drum()->note[dcur]) { cur_drum()->note[dcur] = 0; n++; }
        if (n) ui.pdirty = 1;
    } else n = lock_clear(clamp(dsp_cur, 0, cur_pat()->steps - 1));
    app_say(n ? "LOCKS CLEARED" : "NO LOCKS", ""); ui.bar = 1;
}
static void unlock_one(int k)            /* SEQ and HOME held, K1..K4 turned: without that one */
{
    float *v;
    const pspec_t *s = knob_of(k, &v);
    int i, id, n = 0;
    if (!s) return;
    if (ui.dlock) {
        drum_pat_t *p = cur_drum();
        i = dg_at(k); id = dl_which(i);
        if (i == DG_PITCH && p->note[dcur]) { p->note[dcur] = 0; n = 1; }
        if (id >= 0 && (i = drum_lock_at(p, lane, id, dcur)) >= 0) { p->lock[i] = 0u; n = 1; }
        if (n) ui.pdirty = 1;
    } else if ((id = lock_id(k)) >= 0) {
        int st = clamp(dsp_cur, 0, cur_pat()->steps - 1);
        n = lock_drop(id, st);
        if (id == LOCK_ENG(ENG_WOB, WO_WOB_RATE)) n |= lock_drop(LOCK_ENG(ENG_WOB, WO_WOB_SYNC), st);      /* (it came with it) */
    }
    app_say(s->name, n ? "LOCK CLEARED" : "NO LOCK"); ui.bar = 1;
}
static void user_store(void)             /* SAVE held: the sound as it is, a new preset of the engine's */
{
    static user_t u;
    char t[UNAME + 4] = "";
    int n = 0, i, at = user_free(), why;
    for (i = 0; i < NUSER; i++) n += user_eng[i] == set.eng + 1;
    if (at < 0) { app_say("NO ROOM", "56 PRESETS"); return; }
    cat(t, ENG_NAME[set.eng]);
    cat(t, " ");
    num(t, n + 1);
    user_from(&u, set.eng, t, set.v);
    if ((why = user_put(at, &u)) == WHY_DONE) {
        set.preset = (uint8_t)(USER0 + at);
        for (i = 0; i <= UNAME; i++) user_now[i] = u.name[i];
        dirty = settings_save() != 0;
        ui.bar = 1;
    }
    app_say(why == WHY_DONE ? "NEW PRESET" : "SAVE FAILED", why == WHY_DONE ? user_now : "");
}
#include "usb.h"
static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k, hit;
    int32_t e;
    touch_poll();
    keys = touch_keys();
    hit = btn & ~ui.btn;
    if (ui.one && (btn & (1u << B_HOME | 1u << B_SEQ)) != (1u << B_HOME | 1u << B_SEQ)) { if (ui.one == 1 && ui.one_at == lock_place()) unlock_all(); ui.one = 0; }       /* (another step picked meanwhile, or another pattern pasted: neither) */
    if (hit >> B_SEQ & 1u) ui.seq_t = plat_ms() | 1u;
    if (ui.seq_t && btn >> B_SEQ & 1u) {             /* SEQ held: a step's locks. The white keys are the bar's 16 steps, the first black ones the bars */
        if (held_for(ui.seq_t, 250) || (hit & ~(1u << B_SEQ)) || (keys & ~ui.keys)) lock_begin();
    } else if (ui.seq_t) {
        ui.seq_t = 0;
        if (ui.dlock) { ui.dlock = 0; ui.msg_until = 0; ui.bar = 1; }
        else if (ui.lock) {
            ui.lock = 0;
            if (ui.was == V_SEQ || ui.was == V_DRUM || ui.was == V_GLO || ui.was == V_ARP) { pg.view = ui.was; pg.sub = ui.wassub; }
            ui.msg_until = 0;
            ui.bar = 1;
        } else if (trk) { trk = 0; pg.view = V_SOUND; show(V_DRUM); }        /* the notes, the second track, the drums, and back to the sound */
        else if (pg.view == V_SEQ) { trk = 1; pg.sub = two.eng1 != 0; ui.bar = 1; ui.say = 5; }
        else show(pg.view == V_DRUM ? V_DRUM : V_SEQ);
    }
    if (trk && ui.lock && hit & (1u << B_FX | 1u << B_LFO | 1u << B_EDIT | 1u << B_GLO | 1u << B_ARP | 1u << B_ENV)) {       /* (nothing there of its own) */
        if (hit & (1u << B_FX | 1u << B_LFO)) app_say("TRACK 2", "ITS SOUND ONLY");
        hit &= ~(1u << B_FX | 1u << B_LFO | 1u << B_EDIT | 1u << B_GLO | 1u << B_ARP | 1u << B_ENV);
    }
    if (hit >> B_FX & 1u && ui.lock) show(V_FX);     /* (the step's own effects) */
    else if (hit >> B_FX & 1u && !ui.dlock) ui.fx_t = plat_ms() | 1u;
    if (ui.fx_t && hit >> B_SEQ & 1u) { if (!ui.punch) show(V_FX); ui.fx_t = ui.punch = 0; ui.bar = 1; }     /* (SEQ after it: locks) */
    else if (ui.fx_t && btn >> B_FX & 1u) {          /* FX held: the white keys are punch-ins */
        if (!ui.punch && (held_for(ui.fx_t, 350) || (keys & ~ui.keys))) { ui.punch = 1; ui.bar = 1; app_say("PUNCH IN", "HOLD A KEY"); }
    } else if (ui.fx_t) { if (!ui.punch) show(V_FX); ui.fx_t = ui.punch = 0; ui.bar = 1; }                    /* a tap: its page, or back */
    if (bkey >= 0 && (!(keys >> bkey & 1u) || pg.view != V_DRUM)) key_done();
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        if (pkeys & ~keys & bit) { pkeys &= ~bit; ui.bar = 1; }
        else if (ui.punch && (keys & bit) && !(ui.keys & bit)) {
            int w = white((int)k);
            if ((uint32_t)w < PU_N) { pkeys |= bit; app_say("PUNCH IN", PUNCH[w]); ui.bar = 1; }
        } else if (ui.lock && (keys & bit) && !(ui.keys & bit)) {
            int w = white((int)k), at = clamp(dsp_cur, 0, cur_pat()->steps - 1);
            at = w >= 0 ? (at & ~15) + w : (-1 - w) * 16 + (at & 15);
            if (at < cur_pat()->steps) {
                char t[8] = "";
                dsp_cur = at;
                num(t, at + 1);
                app_say("LOCK STEP", t);
                ui.bar = 1;
            }
        } else if (pg.view == V_DRUM && (keys & bit) && !(ui.keys & bit)) {
            uint32_t v = touch_vel(k);
            if (ui.dlock) drum_pick((int)k);
            else if (bass_keys()) bass_key((int)k, v < 1u ? 1u : v);
            else drum_key((int)k, v < 1u ? 1u : v);
        } else if ((keys & bit) && !(ui.keys & bit)) {
            int32_t note = 53 + (int32_t)k + 12 * set.octave;
            uint32_t v = touch_vel(k);
            if (v < 1u) v = 1u;
            ui.down[k] = (int8_t)note;
            if (trk && two.eng1) {       /* on its pages the keys are the second track's */
                ui.down2[k] = two.ch;
                keys_on2[note >> 5 & 3] |= 1u << (note & 31);
                dsp_two_key(note, (int)v);
                plat_midi_send(0x09u | (0x8Fu + two.ch) << 8 | (uint32_t)note << 16 | v << 24, TO_USB);
                continue;
            }
            keys_on[note >> 5 & 3] |= 1u << (note & 31);
            dsp_key(note, (int)v);
            plat_midi_send(0x09u | 0x90u << 8 | (uint32_t)note << 16 | v << 24, TO_USB);
        } else if (!(keys & bit) && (ui.keys & bit) && ui.down[k] >= 0 && ui.down2[k]) {
            dsp_two_key(ui.down[k], 0);
            plat_midi_send(0x08u | (0x7Fu + ui.down2[k]) << 8 | (uint32_t)ui.down[k] << 16, TO_USB);
            keys_on2[ui.down[k] >> 5 & 3] &= ~(1u << (ui.down[k] & 31));
            ui.down[k] = -1; ui.down2[k] = 0;
        } else if (!(keys & bit) && (ui.keys & bit) && ui.down[k] >= 0) {
            dsp_key(ui.down[k], 0);
            plat_midi_send(0x08u | 0x80u << 8 | (uint32_t)ui.down[k] << 16, TO_USB);
            keys_on[ui.down[k] >> 5 & 3] &= ~(1u << (ui.down[k] & 31));
            ui.down[k] = -1;
        }
    }
    {
        uint32_t m = 0;
        for (k = 0; k < NKEYS; k++) if (pkeys >> k & 1u) m |= 1u << white((int)k);
        dsp_punch = m;
        pkept &= m;
        if (hit >> B_HOME & 1u && ui.fx_t) {         /* FX held: the punch-ins recorded in the pattern gone, or only those whose keys are down (DICE to the left brings them back) */
            int one = -1;
            for (k = 0; k < PU_N; k++) if (m >> k & 1u) one = one == -1 ? (int)k : -2;
            ui.punch = 1; ui.bar = 1;
            if (punched(-1) & (m ? m : ~0u)) { keep(); punch_clear(-1, m ? m : ~0u); app_say(one >= 0 ? PUNCH[one] : "PUNCH-INS", "CLEARED"); }
            else app_say(one >= 0 ? PUNCH[one] : "PUNCH-INS", "NONE THERE");
            pkept = m;
            hit &= ~(1u << B_HOME);
        }
        punch_rec(m & ~pkept);
    }
    if ((ui.lock || ui.dlock) && (hit >> B_OCTDN & 1u || hit >> B_OCTUP & 1u)) { if (hit >> B_OCTDN & 1u) copy_pattern(); else paste_pattern(); }     /* SEQ held */
    else if (bass_keys() && (hit >> B_OCTDN & 1u || hit >> B_OCTUP & 1u)) {
        char t[6] = "";
        boct = clamp(boct + (hit >> B_OCTUP & 1u ? 1 : -1), -1, 1);
        num(t, boct);
        app_say("BASS OCTAVE", t);
    } else if (pg.view == V_DRUM && (hit >> B_OCTDN & 1u || hit >> B_OCTUP & 1u)) {          /* on the drums' page: the bar before or after */
        int n = dcur + (hit >> B_OCTUP & 1u ? 16 : -16);
        char t[8] = "";
        if (n >= 0 && (n & ~15) < cur_drum()->len) dcur = clamp(n, 0, cur_drum()->len - 1);
        num(t, dcur / 16 + 1);
        app_say("BAR", t);
    } else if (hit >> B_OCTDN & 1u || hit >> B_OCTUP & 1u) {
        char t[6] = "";
        set.octave = (int8_t)clamp(set.octave + (hit >> B_OCTUP & 1u ? 1 : -1), -3, 3);
        dirty = 1;
        num(t, set.octave);
        app_say("OCTAVE", t);
    }
    if (ui.dlock) hit &= ~(1u << B_ENV | 1u << B_LFO | 1u << B_FX | 1u << B_GLO | 1u << B_ARP);      /* (they have nothing for the drums) */
    if (hit >> B_ENV & 1u) {
        trk = 0;
        if (pg.view == V_SOUND && set.page == 3) set.page = ui.back;
        else { if (set.page != 3) ui.back = set.page; set.page = 3; }
        pg.view = V_SOUND;
        ui.bar = 1;
        ui.say = 5;
    }
    if (hit >> B_SEL & 1u) ui.sel = 1;
    if (ui.sel && !(btn >> B_SEL & 1u)) { if (ui.sel == 1) step_page(1, 1); ui.sel = 0; }      /* (let go: it may have been held for K1) */
    if (hit >> B_EDIT & 1u) { if (ui.seq_t) edit_page(); else ui.edit_t = plat_ms() | 1u; }
    if (ui.edit_t && !(btn >> B_EDIT & 1u)) { ui.edit_t = 0; edit_page(); }
    else if (ui.edit_t && ui.seq_t) ui.edit_t = 0;
    else if (ui.edit_t && held_for(ui.edit_t, 700)) { ui.edit_t = 0; snap_back(); }
    if (hit >> B_LFO & 1u) show(V_LFO);
    if (hit >> B_GLO & 1u) show(V_GLO);
    if (!(ui.lock || ui.dlock) || !(btn >> B_PLAY & 1u)) dsp_fill = 0;
    if (hit >> B_PLAY & 1u && (ui.lock || ui.dlock) && dsp_play) { dsp_fill = 1; app_say("FILL", ""); }            /* SEQ held: a fill, as long as PLAY is */
    else if (hit >> B_PLAY & 1u) {
        dsp_play = dsp_play ? 0 : 1;
        app_say(dsp_play ? "PLAY" : "STOP", "");
    }
    if (hit >> B_REC & 1u) ui.rec_t = plat_ms() | 1u;
    if (ui.rec_t && !(btn >> B_REC & 1u)) {          /* a tap: record, or not. Stopped, the keys fill the pattern a step at a time */
        ui.rec_t = 0;
        dsp_rec = !dsp_rec;
        if (dsp_rec && !dsp_play && pg.view != V_SEQ && pg.view != V_DRUM) show(V_SEQ);
        app_say("RECORD", OFF_ON[dsp_rec]);
    } else if (ui.rec_t && held_for(ui.rec_t, 1000)) {     /* held: the pattern emptied */
        ui.rec_t = 0;
        if (pg.view == V_DRUM) { int b = lane == DR_BASS; dkeep(); drum_clear(cur_drum(), b ? DR_BASS : 0, b ? NLANE : NDRUM); dcur = 0; ui.pdirty = 1; app_say(b ? "BASS" : "DRUMS", "CLEARED"); }
        else {
        keep();
        cur_moved();
        lock_clear(-1);
        {
            pat_t *p = cur_pat(), was = *p;
            pat_clear(p);
            p->snd_eng = was.snd_eng; p->snd_pre = was.snd_pre; p->spare = was.spare;
            p->steps = was.steps; p->rate = was.rate; p->swing = was.swing;
        }
        dsp_cur = 0;
        ui.pdirty = 1;
        app_say(trk ? "TRACK 2" : "PATTERN", "CLEARED");
        }
    }
    if (hit >> B_ARP & 1u) ui.arp_t = plat_ms() | 1u;
    if (ui.arp_t && !(btn >> B_ARP & 1u)) {          /* a tap: on or off */
        ui.arp_t = 0;
        set.arp[AR_ON] = set.arp[AR_ON] >= 0.5f ? 0.0f : 1.0f;
        dirty = 1;
        send_play();
        app_say("ARP", OFF_ON[(int)set.arp[AR_ON]]);
    } else if (ui.arp_t && held_for(ui.arp_t, 350)) {      /* held: its page, or back */
        ui.arp_t = 0;
        show(V_ARP);
    }
    if (hit >> B_HOME & 1u && ui.dlock && btn >> B_FX & 1u) app_say("PUNCH-INS", "ON SOUND PAGE");        /* (not the drum's locks instead) */
    else if (hit >> B_HOME & 1u && ui.lock && btn >> B_FX & 1u) {      /* (FX held too: only its punch-ins) */
        app_say("PUNCH-INS", punch_clear(clamp(dsp_cur, 0, cur_pat()->steps - 1), ~0u) ? "CLEARED" : "NONE THERE");
        ui.bar = 1;
    } else if (hit >> B_HOME & 1u && (ui.lock || ui.dlock)) { ui.one = 1; ui.one_at = lock_place(); }         /* the step's locks go when it is let go, unless a knob says which */
    else if (hit >> B_HOME & 1u && pg.view != V_SOUND) {  /* from another page: back to the sound's own first */
        trk = 0;
        pg.view = V_SOUND;
        ui.bar = 1;
        ui.say = 5;
    } else if (hit >> B_HOME & 1u) {
        set.lfo[LF_TO] = 0.0f;
        if (mods_on()) { int i; mod_keep(); for (i = 0; i < NMOD; i++) dsp_mod[set.eng][i].from = MF_NONE; }      /* (MOD MAKE's DICE to the left brings them back) */
        load_preset(set.eng, set.preset);
        dirty = 1;                       /* what is saved may be another */
        app_say("PRESET", "RELOADED");
    }
    if (hit >> B_SAVE & 1u) ui.save_t = plat_ms() | 1u;
    if (!(btn >> B_SAVE & 1u)) ui.save_t = 0;
    else if (ui.save_t && held_for(ui.save_t, 800)) { ui.save_t = 0; user_store(); }
    if (hit >> B_HOME & 1u && !ui.lock && pg.view == V_SOUND && set.preset >= USER0 && set.preset != VISITOR) { ui.home_t = plat_ms() | 1u; ui.home_p = set.preset; }
    if (!(btn >> B_HOME & 1u) || set.preset != ui.home_p) ui.home_t = 0;      /* (the song has gone on to another: not that one) */
    else if (ui.home_t && held_for(ui.home_t, 2000)) {       /* HOME held on a preset of one's own: gone (the sound stays) */
        int ok = set.preset >= USER0 && user_put(set.preset - USER0, 0) == WHY_DONE;
        ui.home_t = 0;
        if (ok) { set.preset = 0; dirty = 1; ui.bar = 1; }
        app_say(ok ? "DELETED" : "NOT DELETED", user_now);
    }
    if (hit >> B_SAVE & 1u) {
        int put = settings_put() == 0, ok = put, mok;
        if (grow_seen != dsp_grow_kept) { grow_seen = dsp_grow_kept; ui.pdirty = 1; if (pg.view == V_SEQ) ui.bar = 1; }     /* (KEEP has written a pattern) */
        if (ui.edits != dsp_seq_edits) { ui.edits = dsp_seq_edits; ui.pdirty = 1; if (undo_of == dsp_patn) undo_of = -1; if (undo2_of == dsp_patn) undo2_of = -1; }     /* (recorded since the last look) */
        if (ok && ui.pdirty) { ok = patterns_save() == 0; if (ok) ui.pdirty = 0; }
        mok = mods_save() == 0;          /* (after the patterns: they don't wait for it) */
        mok = grows_save() == 0 && mok;
        if (put && mok) dirty = 0;
        ok = ok && mok;
        ui.torn = ok ? 0 : 255;
        app_say(ok ? "SAVED" : "SAVE FAILED", "");
    }
    if ((e = plat_enc(EN_PRESET)) != 0) step_preset(e);
    if ((e = plat_enc(EN_ALGO)) != 0) step_engine(e);
    if ((e = plat_enc(EN_SELECT)) != 0) step_page((int)e, 0);
    for (k = 0; k < 4u; k++)
        if ((e = plat_enc(EN_K1 + (int)k)) != 0 && k == 0u && ui.sel) {          /* SEL held: K1 is the step, on any page */
            char t[12] = "";
            ui.sel = 2;
            if (pg.view == V_DRUM) { turn_drum(DG_STEP, e); num(t, dcur + 1); cat(t, " OF "); num(t, cur_drum()->len); app_say("STEP", t); ui.bar = 1; continue; }
            dsp_cur = clamp(clamp(dsp_cur, 0, cur_pat()->steps - 1) + e, 0, cur_pat()->steps - 1);
            ui.step_t = plat_ms() | 1u;      /* (the picture stays with it a while) */
            num(t, dsp_cur + 1); cat(t, " OF "); num(t, cur_pat()->steps);
            app_say("STEP", t);
            ui.bar = 1;
        } else if (e != 0 && ui.one) { ui.one = 2; unlock_one((int)k); }
        else if (e != 0) { if (ui.seq_t) lock_begin(); turn_k((int)k, e); }
    ui.keys = keys;
    ui.btn = btn;
    plat_glow(1);
    if (grow_seen != dsp_grow_kept) { grow_seen = dsp_grow_kept; ui.pdirty = 1; if (pg.view == V_SEQ) ui.bar = 1; }     /* (KEEP has written a pattern) */
    { static int was; int n = dsp_grown_on_n(trk, clamp(dsp_patn, 0, NPAT - 1)); if (n != was) { was = n; if (pg.view == V_SEQ) ui.bar = 1; } }      /* (KEEP's count) */
    if (ui.edits != dsp_seq_edits) { ui.edits = dsp_seq_edits; ui.pdirty = 1; if (undo_of == dsp_patn) undo_of = -1; if (undo2_of == dsp_patn) undo2_of = -1; if (dundo_of == dsp_patn) dundo_of = -1; if (pg.view == V_SEQ || pg.view == V_DRUM) ui.bar = 1; }
    k = btn | (dirty || ui.pdirty ? 1u << B_SAVE : 0u) | (pg.view == V_FX || dsp_view.fx || dsp_view.punch ? 1u << B_FX : 0u) | (pg.view == V_GLO ? 1u << B_GLO : 0u)
              | (pg.view == V_SEQ || (pg.view == V_DRUM && blink()) ? 1u << B_SEQ : 0u) | (dsp_play && (dsp_view.step & 3) <= 1 ? 1u << B_PLAY : 0u) | (dsp_rec ? 1u << B_REC : 0u) | (pg.view == V_SOUND && set.page == 3 ? 1u << B_ENV : 0u)
              | (pg.view == V_EDIT || (pg.view == V_DRUM && pg.sub >= 4) ? 1u << B_EDIT : 0u) | (set.arp[AR_ON] >= 0.5f || pg.view == V_ARP ? 1u << B_ARP : 0u)
              | (pg.view == V_LFO || (set.lfo[LF_TO] >= 0.5f && set.lfo[LF_DEPTH] != 0.0f && dsp_view.lfo > 0.0f) || dsp_view.mod[0] > 30 || dsp_view.mod[1] > 30 || dsp_view.mod[2] > 30 || dsp_view.mod[3] > 30 ? 1u << B_LFO : 0u);
    plat_leds(ui.lock ? lock_pages(k) : k, ui.punch || pkeys ? punch_lights() : ui.lock ? lock_lights() : pg.view == V_DRUM ? drum_lights(keys) : keys);     /* (LFO blinks with it) */
}
void app_input_only(void) { input(); }

/* ---- drawing: colours add on the black, so the paths glow where they cross */
static const uint8_t HUE[NENG + 1 + COIL_VOICES + 6][3] = {{0xBE, 0x8C, 0xFF}, {0xFF, 0xC1, 0x5E}, {0xA3, 0x6B, 0xFF}, {0xF2, 0xFF, 0x3D}, {0x4D, 0xE8, 0xD0}, {0x7C, 0xFF, 0x5A}, {0xFF, 0x9A, 0x1E}, {0xFF, 0x6E, 0xC7},
    {0xFF, 0x3D, 0xA8}, {0x4D, 0xE8, 0xD0}, {0xFF, 0x8A, 0x4A}, {0x9B, 0x8C, 0xFF}, {0xE8, 0xF0, 0x5A},
    {0x2C, 0xD2, 0xC0}, {0xFF, 0x5C, 0xA6}, {0xA8, 0x7A, 0xFF}, {0xE2, 0xAC, 0x2E}, {0x5A, 0xB0, 0xFF}, {0x3C, 0xE8, 0x64}};
enum { H_LOOP = NENG, H_SPRING, H_SEQ = H_SPRING + COIL_VOICES, H_GREEN = H_SEQ + 5 };         /* past the engines' own: ZIP's loop, COIL's four springs, the sequencer's teal, pink, purple and mustard, the bass's blue, and OPL's other operator: green beside its amber, as the screens of its time were */
static uint16_t shade(int e, float a, float white)
{
    float r = (float)HUE[e][0], g = (float)HUE[e][1], b = (float)HUE[e][2];
    a = fm_clampf(a, 0.0f, 1.0f);
    r = (r + (255.0f - r) * white) * a; g = (g + (255.0f - g) * white) * a; b = (b + (255.0f - b) * white) * a;
    return RGB((uint32_t)r, (uint32_t)g, (uint32_t)b);
}
static void add_px(int32_t x, int32_t y, uint32_t c)
{
    uint32_t p, r, g, b;
    if ((uint32_t)x >= cv_w || (uint32_t)y >= cv_h) return;
    p = swap16(cv_px[(uint32_t)y * cv_w + (uint32_t)x]);
    r = (p >> 11) + (c >> 11); g = ((p >> 5) & 63u) + ((c >> 5) & 63u); b = (p & 31u) + (c & 31u);
    if (r > 31u) r = 31u;
    if (g > 63u) g = 63u;
    if (b > 31u) b = 31u;
    cv_px[(uint32_t)y * cv_w + (uint32_t)x] = swap16(r << 11 | g << 5 | b);
}
static void add_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t c, int fat)
{
    int32_t dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y1 - y0 : y0 - y1, sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, er = dx - dy, e2;
    int n;
    for (n = 0; n < 400; n++) {
        if (x0 == x1 && y0 == y1) break;     /* the end belongs to the next piece */
        add_px(x0, y0, c);
        if (fat) { if (dx > dy) add_px(x0, y0 + 1, c); else add_px(x0 + 1, y0, c); }
        e2 = 2 * er;
        if (e2 > -dy) { er -= dy; x0 += sx; }
        if (e2 < dx) { er += dx; y0 += sy; }
    }
}
static void dot(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    int32_t x, y;
    for (y = -r; y <= r; y++) for (x = -r; x <= r; x++) if (x * x + y * y <= r * r + r / 2) cv_pset(cx + x, cy + y, c);
}

/* the pictures: drawing has time, the flash has little room */
#ifdef __clang__
#define SMALL __attribute__((noinline, minsize))
#else
#define SMALL __attribute__((noinline))
#endif
#define VW 240
#define VH 144
#define VY 28
#define SHOW 440u                        /* points of the path on the screen */
static struct { float cx, cs, ct, st; int sys; } cam;
static void project(const float *p, int32_t *x, int32_t *y)
{
    float a = fm_clampf(p[0], -3.0f, 3.0f), b = fm_clampf(p[1], -3.0f, 3.0f), c = fm_clampf(p[2], -3.0f, 3.0f), t;
    if (cam.sys == 2) { t = b; b = c; c = t; }           /* the double scroll stands up like Lorenz: its wings left and right */
    *x = VW / 2 + (int32_t)(33.0f * (a * cam.cx - b * cam.cs));
    *y = 74 - (int32_t)(33.0f * (c * cam.ct - (a * cam.cs + b * cam.cx) * cam.st));
}
static SMALL void view_orbit(float dt)
{
    uint32_t end = dsp_view.trail_w, i, n = end < SHOW ? end : SHOW, ax;
    int32_t x0, y0, x1, y1;
    float g;
    ui.spin += dt * (0.25f + 0.5f * dsp_view.chaos);
    if (ui.spin > FM_TWO_PI) ui.spin -= FM_TWO_PI;
    cam.cx = fm_cosf(ui.spin); cam.cs = fm_sinf(ui.spin); cam.ct = 0.9287f; cam.st = 0.3709f;
    cam.sys = (int)set.v[OR_SYSTEM];
    ui.glow += ((dsp_view.voices ? 1.0f : 0.22f) - ui.glow) * fm_minf(1.0f, dt * (dsp_view.voices ? 12.0f : 1.6f));
    for (ax = 0; ax < 3u; ax++) {
        float p[3] = {0.0f, 0.0f, 0.0f};
        project(p, &x0, &y0);
        p[ax] = 1.6f;
        project(p, &x1, &y1);
        cv_line(x0, y0, x1, y1, C_LINE);
    }
    if (n < 3u) {
        cv_text((VW - text_w(&FONT_XS, "PLAY A NOTE")) / 2, 118, &FONT_XS, "PLAY A NOTE", C_GRAY);
        return;
    }
    project(dsp_view.trail[(end - n) & (TRAIL - 1u)], &x0, &y0);
    for (i = 1; i < n; i++) {
        project(dsp_view.trail[(end - n + i) & (TRAIL - 1u)], &x1, &y1);
        g = (float)i / (float)n;
        if ((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0) < 10000)   /* (Duffing's phase wraps: no line across) */
            add_line(x0, y0, x1, y1, shade(0, ui.glow * (0.10f + 0.80f * g * g), g > 0.8f ? (g - 0.8f) * 3.0f : 0.0f), g > 0.75f);
        x0 = x1; y0 = y1;
    }
    if (dsp_view.voices) dot(x0, y0, 3, C_WHITE);
}
/* MODAL: the object itself, turning slowly: a net of lines, bent by its first modes as they ring (slower than they sound), and every
 * mode under it. Along u and across v each shape is a product, so a frame is 6 modes times two short tables */
#define NU 16
#define NV 8
static SMALL void view_modal(float dt)
{
    enum { M_BAR, M_MARIMBA, M_STRING, M_MEMBRANE, M_PLATE, M_BELL, M_TUBE, M_GLASS };
    static const int8_t Y[3][NV] = {{88, 84, 66, 38, 6, -28, -60, -84}, {95, 68, 41, 14, -14, -41, -68, -95}, {92, 66, 38, 10, -8, -46, -80, -88}},      /* what is turned on a lathe: height, */
        R[3][NV] = {{8, 34, 46, 50, 54, 62, 78, 104}, {44, 44, 44, 44, 44, 44, 44, 44}, {56, 66, 64, 38, 7, 6, 9, 54}}, W[3][NV] = {{0, 4, 12, 24, 40, 60, 80, 100}, {0}, {100, 72, 40, 10, 0, 0, 0, 0}};     /* radius, and how far it gives */
    static const uint8_t SQ[6][2] = {{1, 1}, {2, 1}, {1, 2}, {2, 2}, {3, 1}, {1, 3}}, RD[6][2] = {{0, 1}, {1, 2}, {2, 2}, {0, 3}, {3, 2}, {1, 4}};        /* a plate's modes; a skin's: round it, and quarter waves out from the middle */
    static float ph[6], yaw, hit;
    static uint32_t keys;
    static int16_t px[NV][NU + 1], py[NV][NU + 1];
    static uint8_t lit[NV][NU + 1];
    float U[6][NU + 1], V[6][NV], amp[6], ca, sa, cp, sp;
    int m, i, j, o = dsp_view.object & 7, lathe = o >= M_BELL ? o - M_BELL : -1, round = o == M_MEMBRANE || lathe >= 0, nv = o == M_BAR || o == M_MARIMBA ? 3 : o == M_STRING ? 5 : NV;
    if (keys != dsp_view.mnotes) { keys = dsp_view.mnotes; hit = 1.0f; } else hit = fm_maxf(0.0f, hit - 3.5f * dt);
    yaw += dt * (0.035f + 0.10f * hit); yaw -= fm_floorf(yaw);
    for (m = 0; m < 6; m++) {
        ph[m] += dt * (1.1f + 0.6f * (float)m); ph[m] -= fm_floorf(ph[m]);
        amp[m] = fm_minf(1.0f, fm_sqrtf(dsp_view.mlev[m]) * 1.7f) * fm_sin_turns(ph[m]) * (m ? 0.6f : 1.0f);
        for (i = 0; i <= NU; i++) {
            float u = (float)i * (1.0f / NU);
            U[m][i] = o == M_STRING ? fm_sin_turns(0.5f * u * (float)(m + 1) + 1.0f - fm_floorf(0.5f * u * (float)(m + 1) + 1.0f)) : o == M_PLATE ? fm_sin_turns(0.5f * u * (float)SQ[m][0] - fm_floorf(0.5f * u * (float)SQ[m][0]))
                    : o == M_TUBE ? 1.0f : 0.0f;
            if (o < M_STRING || o == M_MEMBRANE || o == M_BELL || o == M_GLASS) {        /* cosines: a free bar's, and round about */
                float t = 0.25f + (o < M_STRING ? 0.5f * u * (float)(m + 2) : u * (float)(o == M_MEMBRANE ? RD[m][0] : m + 2));
                U[m][i] = fm_sin_turns(t - fm_floorf(t));
            }
        }
        for (j = 0; j < nv; j++) {
            float v = (float)j / (float)(nv - 1), t = o == M_PLATE ? 0.5f * v * (float)SQ[m][1] : o == M_MEMBRANE ? 0.25f * v * (float)RD[m][1] + (RD[m][0] ? 0.0f : 0.25f) : o == M_TUBE ? 0.25f + 0.5f * v * (float)(m + 1) : 0.25f;
            V[m][j] = fm_sin_turns(t - fm_floorf(t)) * (o == M_STRING ? 1.0f - 0.45f * (float)(j > 2 ? j - 2 : 2 - j) : lathe >= 0 && o != M_TUBE ? 0.01f * (float)W[lathe][j] : 1.0f);
        }
    }
    {                                    /* long things only sway, so that they stay long */
        float t = round || o == M_PLATE ? yaw : 0.055f * fm_sin_turns(yaw) + 1.0f, p = lathe >= 0 ? 0.055f : 0.095f;
        t -= fm_floorf(t); sa = fm_sin_turns(t); t += 0.25f; ca = fm_sin_turns(t - fm_floorf(t)); sp = fm_sin_turns(p); cp = fm_sin_turns(p + 0.25f);
    }
    for (j = 0; j < nv; j++) for (i = 0; i <= NU; i++) {
        float u = (float)i * (1.0f / NU), v = (float)j / (float)(nv - 1), d = 0.0f, x, y, z, q, f;
        for (m = 0; m < 6; m++) d += amp[m] * U[m][i] * V[m][j];
        d = fm_clampf(d, -1.4f, 1.4f);
        if (round) {
            float r = lathe >= 0 ? 0.01f * (float)R[lathe][j] + 0.30f * d * (o == M_TUBE ? 0.6f : 1.0f) : 1.18f * v, t = u + 0.25f;
            x = r * fm_sin_turns(t - fm_floorf(t)); z = r * fm_sin_turns(u - fm_floorf(u)); y = lathe >= 0 ? 0.01f * (float)Y[lathe][j] : 0.5f * d;
        } else {
            x = (u - 0.5f) * (o == M_PLATE ? 1.9f : 3.4f); z = (v - 0.5f) * (o == M_PLATE ? 1.9f : o == M_STRING ? 1.5f : o == M_MARIMBA ? 0.55f + 1.2f * (u - 0.5f) * (u - 0.5f) : 0.6f); y = (o == M_STRING ? 0.6f : 0.4f) * d;
        }
        q = x * sa + z * ca; x = x * ca - z * sa;
        f = 52.0f * 4.0f / (4.0f + q);   /* (nearer is larger) */
        px[j][i] = (int16_t)(120.5f + f * x); py[j][i] = (int16_t)((lathe >= 0 ? 57.5f : 60.5f) - f * (y * cp + q * sp));
        lit[j][i] = (uint8_t)(fm_clampf(0.44f - 0.13f * q + 0.8f * fm_fabsf(d), 0.12f, 1.0f) * 255.0f);
    }
    for (j = 0; j < nv; j++) for (i = 0; i <= NU; i++) {
        float a = (float)lit[j][i] * (1.0f / 255.0f), w = fm_maxf(0.0f, a - 0.55f) + 0.5f * hit * a;
        uint16_t c = shade(1, a, w);
        if (i < NU) add_line(px[j][i], py[j][i], px[j][i + 1], py[j][i + 1], c, o == M_STRING || j == nv - 1 || !j);
        if (j + 1 < nv && o != M_STRING && (!(i & 1) || o < M_STRING)) add_line(px[j][i], py[j][i], px[j + 1][i], py[j + 1][i], shade(1, 0.7f * a, w), 0);
    }
    if (o == M_STRING) for (i = 0; i <= NU; i += NU) add_line(px[0][i], py[0][i], px[nv - 1][i], py[nv - 1][i], shade(1, 0.6f, 0.0f), 1);        /* (its bridges) */
    cv_rect(12, 140, 216, 1, C_LINE);
    for (m = 0; m < 48; m++) {
        float lv = dsp_view.mlev[m], r = dsp_view.mrat[m], h;
        int32_t x, hh;
        if (r <= 0.0f) continue;
        x = 30 + (int32_t)(fm_clampf(fm_log2f(r), -1.0f, 7.0f) * 26.0f);
        h = lv > 1e-5f ? 1.0f + fm_log2f(lv) * (1.0f / 14.0f) : 0.0f;      /* 84 dB tall */
        hh = (int32_t)(fm_clampf(h, 0.0f, 1.0f) * 22.0f);
        cv_rect(x, 140 - hh, 2, hh, shade(1, 0.35f + 0.65f * h, 0.0f));
        if (hh > 1) cv_rect(x, 139 - hh, 2, 2, C_WHITE);
    }
}
static SMALL void view_wob(float dt)
{
    /* the partials, mirrored about the middle, and the wobble riding across them at the cutoff */
    int k, n = (int)fm_minf(set.v[WO_PARTIALS], (float)WOB_PARTIALS), w = n <= 24 ? 8 : n <= 48 ? 4 : 3, x0 = (VW - n * w) / 2;
    (void)dt;
    cv_rect(8, 72, 224, 1, C_LINE);
    for (k = 1; k <= n; k++) {
        float lv = dsp_view.plev[k], h = lv > 1e-4f ? 1.0f + fm_log2f(lv) * (1.0f / 10.0f) : 0.0f;     /* 60 dB */
        int32_t hh = (int32_t)(fm_clampf(h, 0.0f, 1.15f) * 54.0f), x = x0 + (k - 1) * w;
        if (hh < 1) continue;
        cv_rect(x, 72 - hh, w - 1, hh, shade(2, 0.35f + 0.65f * h, 0.45f * h * dsp_view.wob));
        cv_rect(x, 73, w - 1, hh * 2 / 3, shade(2, 0.12f + 0.20f * h, 0.0f));
    }
    if (dsp_view.voices && dsp_view.f0 > 1.0f) {
        int32_t x = clamp(x0 + (int32_t)(dsp_view.cut / dsp_view.f0 * (float)w), 6, VW - 7);
        for (k = 12; k < 132; k += 4) cv_rect(x, k, 1, 2, C_GRAY);
        dot(x, 124 - (int32_t)(dsp_view.wob * 104.0f), 4, C_WHITE);
    }
}
static SMALL void view_zip(float dt)
{
    /* the newest loop, twice over: the seam in the middle is the zipper. A new one leaves the last behind it, fading */
    static float old[ZIP_WAVE], cur[ZIP_WAVE], ghost, flash, run;
    static uint32_t seen;
    int i, k;
    int32_t px = 0, py = 0, gy = 0, x0 = VW / 2 - ZIP_WAVE;
    uint32_t n = dsp_view.zgrab;
    float lit = dsp_view.voices ? 1.0f : 0.25f;
    if (n != seen) {
        seen = n;
        for (i = 0; i < ZIP_WAVE; i++) { old[i] = cur[i]; cur[i] = dsp_view.zw[i]; }
        ghost = 0.5f; flash = 1.0f;
    }
    if (!n) {
        cv_text((VW - text_w(&FONT_XS, "PLAY A NOTE")) / 2, 66, &FONT_XS, "PLAY A NOTE", C_GRAY);
        return;
    }
    ghost -= dt * 0.9f; flash -= dt * 5.0f;
    if (dsp_view.voices) { run += dt * 0.55f; run -= fm_floorf(run); }
    for (k = 0; k <= 2; k++) cv_rect(x0 + k * ZIP_WAVE - (k == 2), 8, 1, 116, k == 1 ? shade(3, lit, 0.0f) : shade(3, 0.35f * lit, 0.0f));
    cv_rect(x0, 66, 2 * ZIP_WAVE, 1, C_LINE);
    for (k = 0; k < 2 && ghost > 0.02f; k++)
        for (i = 0; i < ZIP_WAVE; i++) {
            int32_t x = x0 + k * ZIP_WAVE + i, y = 66 - (int32_t)(old[i] * 52.0f);
            if (i) add_line(x - 1, gy, x, y, shade(H_LOOP, ghost, 0.0f), 0);
            gy = y;
        }
    for (k = 0; k < 2; k++)
        for (i = 0; i < ZIP_WAVE; i++) {
            float at = ((float)(k * ZIP_WAVE + i)) / (float)(2 * ZIP_WAVE), d = run - at, w;
            int32_t x = x0 + k * ZIP_WAVE + i, y = 66 - (int32_t)(fm_clampf(cur[i], -1.1f, 1.1f) * 52.0f);
            if (d < 0.0f) d += 1.0f;
            w = d < 0.16f && dsp_view.voices ? 1.0f - d * 6.25f : 0.0f;           /* a light runs along it */
            if (i || k) add_line(px, py, x, y, shade(H_LOOP, lit * (0.62f + 0.38f * w), 0.85f * w), 0);
            px = x; py = y;
        }
    if (flash > 0.0f) cv_rect(x0, 130, 2 * ZIP_WAVE, 3, shade(3, flash, 0.2f));
    else cv_rect(x0, 131, 2 * ZIP_WAVE, 1, C_LINE);
}
/* ACID: a vat of it. The surface is the wave, two cycles as they come out, and stands as high as the filter is open, so each note
 * surges; RESO makes it bubble, a key splashes, and the accents' charge heats it up */
#define NBUB 14
#define NDROP 12
static SMALL void view_acid(float dt)
{
    static float cur[78], cut, cap, tip, tipv;
    static struct { float x, y, r; } bub[NBUB];          /* r 0: none */
    static struct { float x, y, vx, vy; } drop_[NDROP];  /* vy 1000: none */
    static uint32_t keys;
    static int was = 1;
    int i, k, on = dsp_view.voices != 0;
    float to = fm_clampf(fm_log2f(fm_maxf(40.0f, dsp_view.cut) * 0.025f) * 0.125f, 0.0f, 1.0f), top = 0.35f, res = dsp_view.ares, base;
    int16_t s[78];
    dt = fm_minf(dt, 0.06f);
    if (was) { was = 0; for (i = 0; i < NDROP; i++) drop_[i].vy = 1000.0f; }
    for (i = 0; i < ZIP_WAVE; i++) top = fm_maxf(top, fm_fabsf(dsp_view.zw[i]));
    for (i = 0; i < 78; i++) cur[i] += ((on ? dsp_view.zw[i * (ZIP_WAVE - 1) / 77] * 17.0f / top : 0.0f) - cur[i]) * fm_minf(1.0f, (on ? 25.0f : 5.0f) * dt);
    cut += (to - cut) * fm_minf(1.0f, 16.0f * dt);
    cap += ((on ? fm_minf(1.0f, dsp_view.wob) : 0.0f) - cap) * fm_minf(1.0f, 12.0f * dt);
    base = 112.0f - 64.0f * cut;
    if (keys != dsp_view.anotes) {       /* a key: it rocks, and throws some up */
        float acc = dsp_view.aacc;
        int n = 3 + (int)(6.0f * acc);
        keys = dsp_view.anotes;
        tipv += (keys & 1u ? 1.0f : -1.0f) * (50.0f + 50.0f * acc);
        for (i = 0; i < NDROP && n; i++) if (drop_[i].vy > 900.0f) {
            drop_[i].x = 60.0f + (float)dice(120u); drop_[i].y = base - 8.0f; drop_[i].vx = (float)dice(90u) - 45.0f; drop_[i].vy = -70.0f - (float)dice(60u) - 55.0f * acc; n--;
        }
    }
    tipv += (-90.0f * tip - 3.0f * tipv) * dt; tip = fm_clampf(tip + tipv * dt, -14.0f, 14.0f);
    for (i = 0; i < 78; i++) {           /* the liquid, a strip at a time: bright at the top, darker as it goes down */
        float y = fm_clampf(base - cur[i] + tip * ((float)i - 38.5f) * (1.0f / 38.5f), 14.0f, 132.0f);
        int32_t x = 3 + i * 3, h;
        s[i] = (int16_t)y; h = 138 - s[i];
        for (k = 0; k < 4; k++) cv_rect(x, s[i] + h * k / 4, 3, h * (k + 1) / 4 - h * k / 4, shade(ENG_ACID, (on ? 0.50f : 0.34f) - 0.095f * (float)k + 0.18f * cap, 0.0f));
    }
    for (i = 0; i < NBUB; i++) {
        int32_t at = clamp((int)((bub[i].x - 3.0f) * (1.0f / 3.0f)), 0, 77);
        if (bub[i].r <= 0.0f) {
            if (on && (float)dice(1000u) < 1000.0f * dt * (0.3f + 1.6f * res)) { bub[i].x = 10.0f + (float)dice(220u); bub[i].y = 136.0f; bub[i].r = 1.0f + (float)dice(20u) * 0.1f + 2.0f * res; }
            continue;
        }
        bub[i].y -= dt * (22.0f + 9.0f * bub[i].r); bub[i].x += dt * 14.0f * fm_sin_turns(bub[i].y * 0.03f - fm_floorf(bub[i].y * 0.03f)); bub[i].r += 0.5f * dt;
        if (bub[i].y - bub[i].r < (float)s[at]) {        /* it bursts */
            cv_rect((int32_t)bub[i].x - 4, s[at] - 4, 2, 2, shade(ENG_ACID, 1.0f, 0.6f)); cv_rect((int32_t)bub[i].x + 3, s[at] - 4, 2, 2, shade(ENG_ACID, 1.0f, 0.6f)); cv_rect((int32_t)bub[i].x, s[at] - 7, 2, 2, shade(ENG_ACID, 1.0f, 0.6f));
            bub[i].r = 0.0f; continue;
        }
        dot((int32_t)bub[i].x, (int32_t)bub[i].y, (int32_t)(bub[i].r + 0.5f), shade(ENG_ACID, 0.9f, 0.15f));
        if (bub[i].r >= 1.5f) dot((int32_t)bub[i].x, (int32_t)bub[i].y, (int32_t)(bub[i].r - 0.5f), shade(ENG_ACID, 0.36f, 0.0f));
        if (bub[i].r >= 2.5f) cv_rect((int32_t)bub[i].x - 1, (int32_t)bub[i].y - 2, 1, 1, C_WHITE);
    }
    for (i = 0; i < 78; i++) {           /* and the wave on it */
        int32_t p = i ? s[i - 1] : s[0], lo = p < s[i] ? p : s[i], hi = p > s[i] ? p : s[i];
        cv_rect(3 + i * 3, lo - 1, 3, hi - lo + 3, shade(ENG_ACID, on ? 1.0f : 0.6f, on ? 0.15f + 0.7f * cap : 0.0f));
    }
    for (i = 0; i < NDROP; i++) if (drop_[i].vy < 900.0f) {
        drop_[i].vy += 260.0f * dt; drop_[i].x += drop_[i].vx * dt; drop_[i].y += drop_[i].vy * dt;
        if (drop_[i].x < 5.0f || drop_[i].x > 234.0f || (drop_[i].vy > 0.0f && drop_[i].y > (float)s[clamp((int)((drop_[i].x - 3.0f) * (1.0f / 3.0f)), 0, 77)])) { drop_[i].vy = 1000.0f; continue; }
        dot((int32_t)drop_[i].x, (int32_t)drop_[i].y, 1 + (i & 1), shade(ENG_ACID, 1.0f, 0.2f + 0.5f * cap));
    }
    cv_rect(0, 10, 2, 130, C_GRAY); cv_rect(238, 10, 2, 130, C_GRAY); cv_rect(0, 138, 240, 2, C_GRAY);      /* the vat, with its marks */
    for (i = 0; i < 5; i++) cv_rect(2, 24 + i * 22, i & 1 ? 4 : 7, 1, C_GRAY);
    if (!on && !keys) cv_text((VW - text_w(&FONT_XS, "PLAY A NOTE")) / 2, 30, &FONT_XS, "PLAY A NOTE", C_GRAY);
}
/* OPL: the algorithm, at work. Each operator is a box with its wave in it, as tall as the operator is loud and running as fast as
 * its RATIO; what it sends on runs along the wires, a burst with every key. 1 goes into 2 (and round into itself by FB), or beside it */
static float opl_shape(int w, float p)   /* a wave of the chip's, at p turns */
{
    float s;
    p -= fm_floorf(p);
    s = fm_sin_turns(p);
    if (w == 1) return p < 0.5f ? s : 0.0f;
    if (w == 2) return fm_fabsf(s);
    if (w == 3) return p - 0.5f * fm_floorf(2.0f * p) < 0.25f ? fm_fabsf(s) : 0.0f;
    if (w == 4 || w == 5) { if (p >= 0.5f) return 0.0f; s = fm_sin_turns(2.0f * p); return w == 5 ? fm_fabsf(s) : s; }
    if (w == 6) return p < 0.5f ? 1.0f : -1.0f;
    if (w == 7) return p < 0.5f ? fm_exp2f(-16.0f * p) : -fm_exp2f(-16.0f * (1.0f - p));
    return s;
}
static struct { float run, hit; } wires;         /* run: how far the pieces on the wires have got, 0..1 of the way from one to the next; hit: a key just now */
static void wire(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int at, float lev, int hue)     /* straight across or down; at: pixels along it so far */
{
    int32_t dx = x1 > x0 ? 1 : x1 < x0 ? -1 : 0, dy = y1 > y0 ? 1 : y1 < y0 ? -1 : 0, n = (x1 - x0) * dx + (y1 - y0) * dy, i, d = (int32_t)(wires.run * 12.0f);
    cv_rect(x0 < x1 ? x0 : x1, y0 < y1 ? y0 : y1, dx ? n + 1 : 2, dy ? n + 1 : 2, C_DIM);
    for (i = 0; i < n && lev > 0.03f; i++) if ((at + i - d + 1200) % 12 == 0) {
        int32_t r = wires.hit > 0.35f ? 3 : 2;
        cv_rect(x0 + dx * i - r + 1, y0 + dy * i - r + 1, 2 * r, 2 * r, shade(hue, 0.4f + 0.6f * lev, 0.8f * wires.hit));
    }
}
static void opl_box(int32_t x, int32_t y, int k, float lev, float ph, int hue)
{
    const char *ratio = dsp_view.oset.fixed[k] ? "FIXED" : OL_CH16[dsp_view.oset.ratio[k] & 15];
    char t[2] = {(char)('1' + k), 0};
    int32_t g = (int32_t)(3.0f * wires.hit * lev + 0.5f), i, py = 0;
    uint16_t edge = shade(hue, 0.35f + 0.65f * lev, 0.7f * wires.hit * lev);
    cv_rect(x - g, y - g, 58 + 2 * g, 58 + 2 * g, edge);         /* (it swells with a key) */
    cv_rect(x + 2 - g, y + 2 - g, 54 + 2 * g, 54 + 2 * g, shade(hue, 0.10f + 0.12f * lev, 0.0f));
    cv_text(x + 5, y + 2, &FONT_XS, t, C_WHITE);
    cv_text(x + 54 - text_w(&FONT_XS, ratio), y + 2, &FONT_XS, ratio, C_GRAY);
    cv_rect(x + 4, y + 36, 50, 1, C_DIM);
    for (i = 0; i < 25; i++) {
        int32_t v = y + 36 - (int32_t)((3.0f + 13.0f * lev) * opl_shape(dsp_view.oset.wave[k], (float)i * (1.0f / 16.0f) + ph) + 16.5f) + 16, lo = i && py < v ? py : v, hi = i && py > v ? py : v;
        cv_rect(x + 4 + i * 2, lo, 2, hi - lo + 2, shade(hue, 0.5f + 0.5f * lev, 0.4f * lev));
        py = v;
    }
}
static SMALL void view_opl(float dt)
{
    static float cur[ZIP_WAVE], lev[2], ph[2], way = -1.0f;
    static uint32_t seen, keys;
    int i, k, on = dsp_view.voices != 0, add = dsp_view.oset.add, fb = dsp_view.oset.fb, hue;
    float top = 0.1f, both;
    int32_t py = 0, ax, ay, bx, by, x0;
    if (dsp_view.zgrab != seen) { seen = dsp_view.zgrab; for (i = 0; i < ZIP_WAVE; i++) cur[i] = dsp_view.zw[i]; }
    else if (!on) for (i = 0; i < ZIP_WAVE; i++) cur[i] *= fm_maxf(0.0f, 1.0f - 6.0f * dt);
    for (i = 0; i < ZIP_WAVE; i++) top = fm_maxf(top, fm_fabsf(cur[i]));
    if (keys != dsp_view.onotes) { keys = dsp_view.onotes; wires.hit = 1.0f; } else wires.hit = fm_maxf(0.0f, wires.hit - 4.0f * dt);
    way = way < 0.0f ? (float)add : way + ((float)add - way) * fm_minf(1.0f, 9.0f * dt);         /* from one algorithm to the other the boxes slide */
    if (fm_fabsf(way - (float)add) < 0.02f) way = (float)add;
    for (k = 0; k < 2; k++) {
        lev[k] += ((on ? dsp_view.clev[k] : 0.0f) - lev[k]) * fm_minf(1.0f, 20.0f * dt);
        if (lev[k] < 0.01f) lev[k] = 0.0f;
        ph[k] += dt * lev[k] * (0.5f + 0.25f * (float)dsp_view.oset.ratio[k]); ph[k] -= fm_floorf(ph[k]);
    }
    both = fm_maxf(lev[0], lev[1]);
    if (on) { wires.run += dt * (3.0f + 5.0f * wires.hit); wires.run -= fm_floorf(wires.run); }
    hue = add ? ENG_OPL : H_GREEN;
    ax = 16; ay = 48 - (int32_t)(42.0f * way + 0.5f);
    bx = 98 - (int32_t)(82.0f * way + 0.5f); by = 48 + (int32_t)(32.0f * way + 0.5f);
    x0 = add ? 116 : 178;                /* where the sound comes out */
    if (way == (float)add) {
        if (add) {
            wire(76, 35, 96, 35, 0, lev[0], hue); wire(96, 35, 96, 72, 20, lev[0], hue);
            wire(76, 109, 96, 109, 0, lev[1], ENG_OPL); wire(96, 109, 96, 72, 20, lev[1], ENG_OPL);
            wire(96, 72, x0 - 2, 72, 57, both, ENG_OPL);
        } else { wire(76, 77, 96, 77, 0, lev[0], hue); wire(158, 77, x0 - 2, 77, 82, lev[1], ENG_OPL); }
    }
    if (fb > 0) {                        /* round from its right side into its left */
        float f = lev[0] * (0.3f + 0.1f * (float)fb);
        int32_t y = add ? ay + 12 : ay - 14, r = add ? 0 : 6;
        if (!add) { wire(ax + 58 + r, ay + 29, ax + 58 + r, y, 6, f, hue); wire(ax + 58 + r, y, ax - 9, y, 49, f, hue); wire(ax - 9, y, ax - 9, ay + 29, 122, f, hue); wire(ax - 9, ay + 29, ax - 1, ay + 29, 165, f, hue); }
        else { wire(ax - 1, ay + 46, ax - 9, ay + 46, 0, f, hue); wire(ax - 9, ay + 46, ax - 9, y, 8, f, hue); wire(ax - 9, y, ax - 1, y, 42, f, hue); }
    }
    opl_box(ax, ay, 0, lev[0], ph[0], hue);
    opl_box(bx, by, 1, lev[1], ph[1], ENG_OPL);
    top = (add ? 11.0f : 10.0f) / fm_maxf(0.3f, top);
    k = (236 - x0) / 3;                  /* what comes out, in fat pixels as a card of its time would have drawn it */
    for (i = 0; i < k; i++) {
        float a = cur[i * (ZIP_WAVE - 1) / (k - 1)] * top;
        int32_t y = (int32_t)(a + (a < 0.0f ? -0.5f : 0.5f)), lo = i && py < y ? py + 1 : y, hi = i && py > y ? py - 1 : y, j, mid = add ? 72 : 77;
        if (lo > hi) lo = hi = y;
        cv_rect(x0 + i * 3, mid, 2, 1, C_LINE);
        for (j = lo; j <= hi; j++) cv_rect(x0 + i * 3, mid - 1 - j * 3, 2, 2, shade(ENG_OPL, on ? j == y ? 1.0f : 0.6f : 0.45f, j == y && on ? 0.45f : 0.0f));
        py = y;
    }
    for (i = 0; i < OPL_VOICES; i++) cv_rect(181 + i * 7, 4, 5, 5, i < dsp_view.voices ? shade(ENG_OPL, 1.0f, 0.3f + 0.6f * wires.hit) : C_LINE);       /* the notes sounding */
    if (!on && !seen) cv_text(236 - text_w(&FONT_XS, "PLAY A NOTE"), 128, &FONT_XS, "PLAY A NOTE", C_GRAY);
}
/* GLOSS: a lipstick of wire, leaning, its cap beside it. It spins: a turn of the wrist with each beat or kick, slowly between. The
 * rings of the stick are the wave that sounds, bent round it: BITS puts it in steps, CRU RATE in corners. CUTOFF winds it out, P.ENV
 * twists it, WIDTH draws it apart in two colours, DRIVE makes it glow, a note makes it glint and sends off a squiggle, which is the
 * wave too, as it goes on sounding; its shade is the MACHINE's */
#define LIP_N 40
static struct { uint32_t kick, seed, notes; int step; float spin, v, hit, out, twist; float x, y, c, s; float age[4]; uint8_t way[4]; } lip = {.age = {9.0f, 9.0f, 9.0f, 9.0f}};     /* (x, y: where the thing being drawn stands; c, s: how it leans) */
static float cos_turns(float u) { u += 0.25f; return fm_sin_turns(u - fm_floorf(u)); }
static void lip_at(float x, float y, float lean) { lip.x = x; lip.y = y; lip.c = cos_turns(lean); lip.s = fm_sin_turns(lean < 0.0f ? lean + 1.0f : lean); }
static void lip_pt(float r, float u, float h, int32_t *x, int32_t *y)       /* a point of it: r from its axis, u round it, h up it; seen from a little above */
{
    float a, b;
    u -= fm_floorf(u);
    a = r * cos_turns(u); b = 0.34f * r * fm_sin_turns(u) - h;
    *x = (int32_t)(lip.x + a * lip.c - b * lip.s + 0.5f); *y = (int32_t)(lip.y + a * lip.s + b * lip.c + 0.5f);
}
static void lip_ring(float r, float h, float cut, float turn, float wav, int n, int hue, float a, float white, int fat)       /* n 4: a square's; cut: how much lower its one side is */
{
    float bits = fm_exp2f(fm_minf(set.v[GS_CRUSH_BITS], 7.0f) - 1.0f);
    int32_t px = 0, py = 0, x, y;
    int i;
    for (i = 0; i <= n; i++) {
        float t = (float)(i % n) / (float)n, w = 0.0f, mid = (float)i / (float)n - 0.5f / (float)n + turn;
        int far_;
        if (wav != 0.0f) { w = dsp_view.zw[(int)(t * (float)(ZIP_WAVE - 1))] * wav * fm_minf(1.0f, 10.0f * fm_minf(t, 1.0f - t)); w = fm_floorf(w * bits + 0.5f) / bits; }     /* (its ends drawn together, so that the ring closes) */
        lip_pt(r * (1.0f + 0.55f * w), t + turn, h - cut * (0.5f - 0.5f * cos_turns(t)), &x, &y);
        far_ = fm_sin_turns(mid - fm_floorf(mid)) < 0.0f && !cut;
        if (i) add_line(px, py, x, y, shade(hue, a * (far_ ? 0.28f : 1.0f), far_ ? 0.0f : white), fat && !far_);
        px = x; py = y;
    }
}
static void lip_ribs(float r, float h0, float h1, float cut, float turn, int n, int hue, float a, float white, int fat)       /* the wires up its sides */
{
    int i;
    for (i = 0; i < n; i++) {
        float t = (float)i / (float)n, u = t + turn;
        int32_t x0, y0, x1, y1;
        int far_ = fm_sin_turns(u - fm_floorf(u)) < 0.0f;
        lip_pt(r, u, h0, &x0, &y0); lip_pt(r, u, h1 - cut * (0.5f - 0.5f * cos_turns(t)), &x1, &y1);
        add_line(x0, y0, x1, y1, shade(hue, a * (far_ ? 0.28f : 1.0f), far_ ? 0.0f : white), fat && !far_);
    }
}
static void lip_box(float r, float h0, float h1, float turn, int hue, float a, float white)       /* a square tube */
{
    lip_ring(r, h0, 0.0f, turn, 0.0f, 4, hue, a, white, 1); lip_ring(r, h1, 0.0f, turn, 0.0f, 4, hue, a, white, 1); lip_ribs(r, h0, h1, 0.0f, turn, 4, hue, a, white, 1);
}
static void lip_squiggles(float dt, int hue, float top, float now, int go)       /* what comes off it: the wave, wriggling away to all sides, and thinning out */
{
    static const float WAY[6] = {0.950f, 0.53f, 0.000f, 0.975f, 0.475f, 0.035f};          /* right, left, by turns */
    int i, k, old = 0;
    for (k = 1; k < 4; k++) if (lip.age[k] > lip.age[old]) old = k;
    if (go) { lip.age[old] = 0.0f; lip.way[old] = (uint8_t)((lip.way[(old + 3) & 3] + 1) % 6); }
    for (k = 0; k < 4; k++) {
        float t = lip.age[k], c = cos_turns(WAY[lip.way[k]]), s = fm_sin_turns(WAY[lip.way[k]]), from, len, fade;
        int32_t px = 0, py = 0;
        if (t > 1.5f) continue;
        lip.age[k] = t + dt;
        from = 24.0f + 34.0f * t; len = 14.0f + 70.0f * fm_minf(1.0f, 2.6f * t); fade = (1.0f - t * t * 0.44f) * fm_minf(1.0f, 0.35f + 1.2f * now + 0.4f * (1.0f - t)) * fm_minf(1.0f, 0.25f + 5.0f * t);
        for (i = 0; i <= 36; i++) {
            float u = (float)i * (1.0f / 36.0f), d = from + len * u, bend = 7.0f * fm_sin_turns(0.5f * u + 0.5f - 0.5f * fm_floorf(0.5f * u + 0.5f)), w;
            int32_t x, y;
            w = dsp_view.zw[i * (ZIP_WAVE - 1) / 36] / top * (11.0f + 5.0f * t) * fm_sin_turns(0.5f * u * 0.998f) + bend;         /* (its ends lie still) */
            x = (int32_t)(114.0f + d * c - w * s + 0.5f); y = (int32_t)(54.0f + d * s * 1.0f + w * c + 0.5f);
            if (i && y > 12 && py > 12) add_line(px, py, x, y, shade(k & 1 ? H_SEQ + (k & 2 ? 0 : 4) : hue, fade, 0.3f * fade), t > 0.15f && t < 0.9f);
            px = x; py = y;
        }
    }
}
static SMALL void view_gloss(float dt)
{
    static const char *const M[7] = {"RUBBER", "CHIP", "VOICE", "SUPER", "DIGI", "PLUCK", "BUBBLE"};
    static const uint8_t HU[7] = {7, 4, 0, 8, 17, 14, 10};
    int m = clamp((int)set.v[GS_MACHINE], 0, 6), step = dsp_play ? dsp_view.step : -1, i, k, n, on = dsp_view.voices != 0;
    float now = on ? fm_clampf(dsp_view.clev[1], 0.0f, 1.0f) : 0.0f, top = 0.05f, wide = set.v[GS_WIDTH] * 0.01f, a, wh, side;
    dt = fm_minf(dt, 0.06f);
    if (dsp_view.dhit[DR_KICK] != lip.kick) { lip.kick = dsp_view.dhit[DR_KICK]; lip.v = 1.5f; }
    else if (step != lip.step && step >= 0 && (step & 3) == 0) lip.v = 1.1f;
    lip.step = step;
    i = lip.notes != dsp_view.gnotes; lip.notes = dsp_view.gnotes;
    k = i || (on && now > 0.3f && lip.age[0] > 0.4f && lip.age[1] > 0.4f && lip.age[2] > 0.4f && lip.age[3] > 0.4f);        /* (a long note sends more) */
    if (i) { lip.hit = 0.0f; lip.seed = lip.seed * 1664525u + 1013904223u; if (step < 0) lip.v = 1.1f; }        /* a note */
    lip.hit += dt;
    lip.v += ((on || step >= 0 ? 0.16f : 0.05f) - lip.v) * fm_minf(1.0f, 7.0f * dt);
    lip.spin += lip.v * dt; lip.spin -= fm_floorf(lip.spin);
    lip.out += (fm_clampf(fm_log2f(fm_maxf(40.0f, set.v[GS_CUTOFF]) * 0.025f) * 0.115f, 0.0f, 1.0f) - lip.out) * fm_minf(1.0f, 8.0f * dt);
    lip.twist += ((on ? dsp_view.clev[0] : 0.0f) * fm_clampf(set.v[GS_PITCH_ENV] * (1.0f / 24.0f), -1.0f, 1.0f) * 0.5f - lip.twist) * fm_minf(1.0f, 25.0f * dt);
    for (i = 0; i < ZIP_WAVE; i++) top = fm_maxf(top, fm_fabsf(dsp_view.zw[i]));
    lip_squiggles(dt, HU[m], top, now, k);
    n = clamp((int)(set.v[GS_CRUSH_RATE] * (float)LIP_N / 24000.0f), 5, LIP_N);
    a = 0.55f + 0.45f * fm_minf(1.0f, 1.4f * now); wh = (0.15f + 0.006f * set.v[GS_DRIVE]) * now;
    lip_at(174.0f, 118.0f, -0.17f);      /* the cap */
    lip_box(23.0f, 0.0f, 44.0f, 0.09f - 0.25f * lip.spin, 0, 0.55f, 0.0f);
    for (k = on ? 2 : 0; k >= 0; k--) {  /* the stick; left and right of it what WIDTH draws apart */
        float len = 26.0f + 14.0f * lip.out, r = 19.0f, b = k ? 0.45f * wide * now : a;
        int hue = k == 1 ? H_SEQ : k == 2 ? 17 : HU[m];
        if (b < 0.03f) continue;
        lip_at(104.0f + (k == 1 ? -14.0f : k == 2 ? 14.0f : 0.0f) * wide * now, 69.0f, 0.055f);
        if (!k) for (i = 0; i < 4; i++) lip_ring(r, 2.0f + (len - 16.0f) * (float)i / 3.0f, 0.0f, lip.spin + lip.twist * (float)i / 3.0f, on ? now / top : 0.0f, n, hue, b, wh, 0);
        lip_ring(r, len + 8.0f, 24.0f, lip.spin, 0.0f, 28, hue, b, k ? 0.0f : 0.25f + wh, !k);          /* the cut face */
        lip_ribs(r, 0.0f, len + 8.0f, 24.0f, lip.spin, k ? 4 : 8, hue, b * 0.4f, 0.0f, 0);
        for (i = 0; i < 2; i++) {        /* its outline: where it turns away */
            int32_t x0, y0, x1, y1;
            side = 0.5f * (float)i;
            lip_pt(r, side, 0.0f, &x0, &y0); lip_pt(r, side, len + 8.0f - 24.0f * (0.5f - 0.5f * cos_turns(side - lip.spin)), &x1, &y1);
            add_line(x0, y0, x1, y1, shade(hue, b, k ? 0.0f : 0.15f + wh), !k);
        }
    }
    lip_box(29.0f, -11.0f, 0.0f, lip.spin, 1, 0.9f, 0.1f);                   /* the collar, */
    lip_box(35.0f, -52.0f, -11.0f, lip.spin, 0, 0.9f, 0.12f);                /* the case, */
    lip_ring(35.0f, -20.0f, 0.0f, lip.spin, 0.0f, 4, HU[m], 0.9f, 0.1f, 0);  /* and its band */
    if (lip.hit < 0.5f) {                /* it glints */
        uint32_t q = lip.seed;
        for (i = 0; i < 4; i++) {
            float t = 1.0f - 2.0f * lip.hit; int32_t x, y, z = 1 + (int32_t)(5.0f * t); uint16_t c = shade(i & 1 ? HU[m] : 1, t, 0.7f);
            q = q * 1664525u + 1013904223u;
            lip_pt(35.0f, (float)(q >> 24 & 3u) * 0.25f + lip.spin, -52.0f + (float)(q >> 26) * 0.65f, &x, &y);
            cv_rect(x - z, y, 2 * z + 1, 1, c); cv_rect(x, y - z, 1, 2 * z + 1, c);
        }
    }
    cv_text(4, 1, &FONT_XS, M[m], C_GRAY);
    if (!on && !dsp_view.zgrab) cv_text(236 - text_w(&FONT_XS, "PLAY A NOTE"), 1, &FONT_XS, "PLAY A NOTE", C_GRAY);
}
static SMALL void view_coil(float dt)
{
    /* the tank: a spring a voice, each its colour. A kick runs up and down it (its fast ripples ahead of the slow ones, as in the
     * loop) and dies with the sound; HARMONIC draws the wire out straight: a string.
     * A low note's is wide, a high one's narrow */
    static float t[COIL_VOICES], amp[COIL_VOICES], lit[COIL_VOICES], wide[COIL_VOICES];
    static uint32_t seen[COIL_VOICES];
    float h = set.v[CO_HARMONIC] * 0.01f, turns = 17.0f + 0.05f * set.v[CO_TENSION], fat = 11.0f * (1.0f - 0.86f * h), big;
    int v, i, m, any = 0, n = (int)fm_minf(set.v[CO_VOICES], (float)COIL_VOICES);
    for (v = 0; v < COIL_VOICES; v++) any |= dsp_view.chit[v] != 0u;
    for (v = 0; v < n; v++) {
        int32_t px = 0, py = 0, cy = 72 + (2 * v - n + 1) * 17;
        float a[5], lv = dsp_view.clev[v], up;
        if (seen[v] != dsp_view.chit[v]) { seen[v] = dsp_view.chit[v]; t[v] = 0.0f; amp[v] = 1.0f; lit[v] = 1.0f; }
        t[v] += dt;
        big = seen[v] ? fm_clampf(1.35f - 0.016f * (float)(dsp_view.cnote[v] - 36), 0.55f, 1.35f) : 1.0f;
        wide[v] = wide[v] == 0.0f ? big : wide[v] + (big - wide[v]) * fm_minf(1.0f, 14.0f * dt);
        up = fm_minf(1.0f, fm_sqrtf(lv) * 2.6f);
        amp[v] += (up - amp[v]) * fm_minf(1.0f, dt * 5.0f);
        lit[v] += (0.20f + 0.80f * up - lit[v]) * fm_minf(1.0f, dt * 6.0f);
        for (m = 0; m < 5; m++) {
            float k = (float)(m + 1), w = 0.9f * k * (1.0f + (1.0f - h) * 0.07f * k * k);      /* the overtones run sharp */
            a[m] = amp[v] * fm_sin_turns(w * t[v]) / (0.6f + 0.4f * k) * (m & 1 ? -1.0f : 1.0f);
        }
        cv_rect(3, cy - 6, 2, 13, C_GRAY); cv_rect(235, cy - 6, 2, 13, C_GRAY);
        for (i = 0; i <= 160; i++) {
            float u = (float)i * (1.0f / 160.0f), d = 0.0f, e = 0.0f, th = turns * u, s = fm_sin_turns(th), c = fm_sin_turns(th + 0.25f), end = fm_minf(1.0f, 12.0f * fm_minf(u, 1.0f - u));
            int32_t x, y;
            if (amp[v] > 0.01f)
                for (m = 0; m < 5; m++) { float q = fm_sin_turns(0.5f * u * (float)(m + 1)); d += a[m] * q; e += a[m] * q * (m & 1 ? 1.0f : 0.6f); }
            x = 5 + (int32_t)(230.0f * u + end * (4.5f * (1.0f - h) * c + 6.0f * e) + 0.5f);
            y = cy - (int32_t)(end * fat * wide[v] * s * (1.0f - 0.25f * fm_fabsf(d)) + 6.0f * d);
            if (i) add_line(px, py, x, y, shade(H_SPRING + v, lit[v] * (c > 0.0f ? 0.95f : 0.45f), 0.55f * fm_minf(1.0f, fm_fabsf(d)) * amp[v]), 0);    /* the far side of each turn is dimmer */
            px = x; py = y;
        }
    }
    if (!any) cv_text((VW - text_w(&FONT_XS, "PLAY A NOTE")) / 2, 2, &FONT_XS, "PLAY A NOTE", C_GRAY);
}
static void add_box(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t c)          /* light laid over what is there */
{
    int32_t i, j;
    for (j = y; j < y + h; j++) for (i = x; i < x + w; i++) add_px(i, j, c);
}
static struct { int at; uint32_t t, len; float lit[16]; } beam = {-1, 0, 120, {0}};       /* the step playing, since when, how long the last one was; how lit each step still is */
static float beam_at(int here, uint32_t now)        /* the beam is on this step (-1 none): how far through it */
{
    if (beam.at != here) {
        if (beam.at >= 0 && here >= 0 && now - beam.t < 1500u) beam.len = now - beam.t > 20u ? now - beam.t : 20u;
        beam.at = here; beam.t = now;
        if (here >= 0) beam.lit[here & 15] = 1.0f;
    }
    return here >= 0 ? fm_minf((float)(now - beam.t) / (float)beam.len, 1.0f) : 0.0f;
}
static void corners(int32_t x, int32_t y, int32_t h, int32_t l)       /* round the step the knobs are at */
{
    int32_t z = y + h - 1;
    cv_rect(x, y, 13, 1, C_WHITE); cv_rect(x, z, 13, 1, C_WHITE);
    cv_rect(x, y, 1, l, C_WHITE); cv_rect(x + 12, y, 1, l, C_WHITE); cv_rect(x, z - l + 1, 1, l, C_WHITE); cv_rect(x + 12, z - l + 1, 1, l, C_WHITE);
}
#define C_REC RGB(255, 60, 60)
static int32_t rec_mark(int32_t x, int32_t y, const char *t)            /* recording: a red dot and the word */
{
    dot(x + 3, y + 8, 3, C_REC);
    return cv_text(x + 10, y, &FONT_XS, t, C_REC);
}
static void tag(int32_t x, int32_t y, int32_t w)                        /* a white tag, for black text */
{
    cv_rect(x + 1, y, w - 2, 1, C_WHITE); cv_rect(x, y + 1, w, 11, C_WHITE); cv_rect(x + 1, y + 12, w - 2, 1, C_WHITE);
}
enum { HEAD_SOUND, HEAD_SEQ, HEAD_DRUMS, HEAD_SONG };
static int head(void)                    /* what the header names: the synth's sound, or the page's own title */
{
    if (pg.view == V_DRUM) return HEAD_DRUMS;
    if (pg.view == V_SEQ && pg.sub == 5 && !ui.lock && !trk) return HEAD_SONG;
    return ui.lock || pg.view == V_SEQ ? HEAD_SEQ : HEAD_SOUND;
}
#define ROLL_Y 18
#define ROLL_H 104
#define NGROW_SHOWN 12                  /* grow.h's NGROW */
static SMALL void view_seq(uint32_t now)
{
    /* Sixteen steps of the pattern as a lit floor, a colour a beat. A beam runs over it, and what it strikes flares up and dies
     * away. Notes stand by height, last as long as they are drawn, are as thick and bright as they are loud, and slide where
     * they slide. Behind them, dim, is what the other track plays there */
    const pat_t *p = cur_pat(), *q = &(trk ? dsp_pat : dsp_pat2)[clamp(dsp_patn, 0, NPAT - 1)];
    int step = cur_play(), playing = step >= 0 && dsp_play, at = clamp(dsp_cur, 0, p->steps - 1), here = playing ? clamp(step, 0, p->steps - 1) : -1;
    int moved = ui.lock || (ui.turned[0] && now - ui.turned[0] < 2500u && !(trk && pg.view == V_SEQ && !pg.sub)) || (ui.step_t && (int32_t)(now - ui.step_t) < 2500);
    int bar = (playing && !moved ? here : at) / 16, i, k, lo = 127, hi = 0, bars = (p->steps + 15) / 16, ghost = trk || two.eng1;
    float run;
    uint32_t w;
    char t[24] = "";
    run = beam_at(here, now);
    k = 8;
    if (head() == HEAD_SOUND) {          /* (the second track's sound: the header names that, so the pattern is named here) */
        cat(t, "T2 PATTERN "); num(t, dsp_patn + 1);
        k = cv_text(k, 1, &FONT_XS, t, C_GRAY) + 8;
        t[0] = 0;
    }
    if (ui.lock) { tag(k, 2, text_w(&FONT_XS, "LOCKS") + 8); k = cv_text(k + 4, 1, &FONT_XS, "LOCKS", C_BLACK) + 10; }
    if (dsp_rec) rec_mark(k, 1, playing ? "REC" : "STEP REC");
    else if (trk && two_waits()) cv_text(k, 1, &FONT_XS, k > 8 ? "WAITS" : "WAITS FOR ORBIT WOB ACID OPL", C_GRAY);       /* (GLOSS plays beside those alone) */
    else if (trk && two.mute) cv_text(k, 1, &FONT_XS, "MUTED", C_GRAY);
    if ((i = dsp_grown_on_n(trk, clamp(dsp_patn, 0, NPAT - 1))) != 0) { cat(t, "GROWN "); num(t, i); cv_text(232 - text_w(&FONT_XS, t), 1, &FONT_XS, t, C_GRAY); }
    for (i = 0; i < p->steps; i++) for (k = 0; k < 4; k++) if (p->s[i].n[k]) { lo = clamp(p->s[i].n[k], 0, lo); hi = hi > p->s[i].n[k] ? hi : p->s[i].n[k]; }
    if (lo > hi) lo = hi = 60;
    while (hi - lo < 12) { if (hi < 127) hi++; if (lo > 0) lo--; }
#define NOTE_Y(n) (ROLL_Y + 88 - (int32_t)((n) - lo) * 80 / (hi - lo))
    for (i = 0; i < 16; i++) {           /* the floor: brighter towards its foot, the first of each beat most */
        int32_t x = 8 + i * 14;
        int n = bar * 16 + i, hue = H_SEQ + (i >> 2);
        float f = (i & 3) == 0 ? 1.0f : 0.5f, lit = beam.lit[i];
        beam.lit[i] = lit < 0.02f ? 0.0f : lit * 0.86f;
        if (n >= p->steps) break;
        for (k = 0; k < 8; k++) cv_rect(x, ROLL_Y + k * 13, 13, 13, shade(hue, f * (0.03f + 0.0042f * (float)(k * k)) + lit * (0.05f + 0.035f * (float)k), 0.0f));
        cv_rect(x, ROLL_Y + ROLL_H, 13, 1, shade(hue, 0.35f + 0.3f * f + 0.5f * lit, 0.4f * lit));
        if (locked_step(n)) { cv_rect(x + 5, ROLL_Y + ROLL_H - 5, 3, 1, C_WHITE); cv_rect(x + 6, ROLL_Y + ROLL_H - 6, 1, 3, C_WHITE); }         /* it has locks */
        if (!trk && (w = punched(n)) != 0u) {        /* and punch-ins: a band under it, a piece each, with a gap where one begins */
            int m = 0, z = 0, g = punch_of(clamp(dsp_patn, 0, NPAT - 1), n, LOCK_PUNCH_AT) ? 2 : 0;
            for (k = 0; k < PU_N; k++) m += w >> k & 1u;
            for (k = 0; k < PU_N; k++) if (w >> k & 1u) { int32_t a = g + z * (14 - g) / m, e = g + ++z * (14 - g) / m; cv_rect(x + a, 124, e - a, 4, shade(H_SEQ + k % 4, 1.0f, 0.1f)); }
        }
    }
    for (k = (lo + 11) / 12 * 12; k <= hi; k += 12) for (i = 8; i < 231; i += 7) add_px(i, NOTE_Y(k) + 2, C_DIM);         /* a dotted line at each C */
    if (ghost) for (i = 0; i < 16; i++) {
        int n = bar * 16 + i;
        const step_t *s = &q->s[n % clamp(q->steps, 1, NSTEP)];
        if (n >= p->steps) break;
        for (k = 0; k < 4 && s->n[k] && s->len; k++) if (s->n[k] >= lo - 4 && s->n[k] <= hi + 4) add_box(9 + i * 14, NOTE_Y(s->n[k]) + 1, 11, 2, RGB(44, 44, 56));
    }
    for (i = 0; i < NGROW_SHOWN; i++) {     /* GROW: where a note has moved to, a bright dash with a thread back to it */
        int st, w, by, n;
        if (!dsp_grown_on(trk, clamp(dsp_patn, 0, NPAT - 1), i, &st, &w, &by)) break;
        if (st / 16 != bar || st >= p->steps || !(n = p->s[st].n[w])) continue;
        n = clamp(n + by, lo, hi);
        add_box(9 + (st & 15) * 14, NOTE_Y(n) + 1, 11, 2, RGB(120, 255, 170));
        {   /* (both ends as drawn: the moved one may be held inside the range) */
            int32_t y0 = NOTE_Y(clamp(p->s[st].n[w], lo, hi)) + 3, y1 = NOTE_Y(n) + 3;
            if (y0 != y1) add_box(14 + (st & 15) * 14, y0 < y1 ? y0 : y1, 1, y0 < y1 ? y1 - y0 : y0 - y1, RGB(40, 110, 70));
        }
    }
    if (here >= 0 && here / 16 == bar) {             /* the beam, and the light it drags behind it */
        int32_t x = 8 + (here & 15) * 14 + (int32_t)(run * 14.0f);
        for (i = 0; i < 14; i++) if (x - i >= 8) add_box(x - i, ROLL_Y, 1, ROLL_H, shade(H_SEQ + ((here & 15) >> 2), 0.42f * (1.0f - (float)i / 14.0f) * (1.0f - (float)i / 14.0f), i ? 0.0f : 0.6f));
    }
    for (i = 0; i < 16; i++) {
        int32_t x = 8 + i * 14;
        int n = bar * 16 + i, h;
        const step_t *s = &p->s[n];
        int hits = step_hits(s->play);
        float lit = n == here ? 1.0f - 0.7f * run : beam.lit[i] * 0.4f;
        if (n >= p->steps) break;
        if (step_when(s->play)) { cv_rect(x + 3, ROLL_Y + 2, 2, 2, C_WHITE); cv_rect(x + 8, ROLL_Y + 2, 2, 2, C_WHITE); }        /* (only some times round) */
        for (k = 0; k < 4 && s->n[k]; k++) {
            int32_t y = NOTE_Y(s->n[k]), L = s->len ? 2 + (int32_t)(s->len < 4 ? s->len * 10 / 4 : (s->len * 14 + 2) / 4 - 2) : 4, T = s->vel < 60 ? 3 : s->vel < 105 ? 5 : 7;
            int hue = cur_eng();             /* a note is its engine's colour: its pitch is its height, and the four hues are the beats' alone */
            float a = s->len ? (0.45f + 0.55f * (float)s->vel / 127.0f) * (0.4f + 0.06f * (float)step_chance(s->play)) : 0.18f, white_ = 0.0f;
            y += (5 - T) / 2;
            if (x + 1 + L > 232) L = 231 - x;
            if (lit > 0.05f && s->len) for (h = 3; h > 0; h--) add_box(x + 1 - 2 * h, y - 2 * h, (hits > 1 ? 11 : L) + 4 * h, T + 4 * h, shade(hue, lit * 0.13f, 0.0f));      /* struck: it glows */
            white_ += (0.9f - white_) * (lit > 0.3f ? lit : 0.0f);
            if (hits > 1) for (h = 0; h < hits; h++) cv_rect(x + 1 + h * 11 / hits, y, hits < 5 ? 2 : 1, T, shade(hue, a, white_));
            else {
                int32_t head = L < 5 ? L : 5;
                cv_rect(x + 1, y, head, T, shade(hue, a, white_));
                for (h = head; h < L; h += 6) cv_rect(x + 1 + h, y + (T > 3), L - h < 6 ? L - h : 6, T > 3 ? T - 2 : T, shade(hue, a * (0.9f - 0.4f * (float)h / (float)L), white_ * 0.6f));         /* its tail thins out */
            }
            if (s->slide) {              /* from the note before */
                int j, m = n;
                for (j = 0; j < 4 && --m >= bar * 16; j++) if (p->s[m].n[0]) break;
                if (j < 4 && m >= bar * 16 && p->s[m].n[k < 3 && p->s[m].n[k] ? k : 0]) add_line(8 + (m & 15) * 14 + 10, NOTE_Y(p->s[m].n[k < 3 && p->s[m].n[k] ? k : 0]) + 2, x + 1, y + T / 2, C_GRAY, 1);
                else add_line(x - 5, y + T / 2 + 4, x + 1, y + T / 2, C_GRAY, 1);
            }
        }
    }
    if (at / 16 == bar) corners(8 + (at & 15) * 14, ROLL_Y, ROLL_H, 10);
    for (i = 0; i < bars && bars > 1; i++) cv_rect(120 - bars * 8 + i * 16, 132, 13, i == bar ? 5 : 3, i == bar ? shade(H_SEQ + (i & 3), 1.0f, 0.1f) : i == here / 16 && here >= 0 ? C_GRAY : C_DIM);
#undef NOTE_Y
}
static SMALL void view_drums(uint32_t now)
{
    /* The drums' bar as the sequencer's: a lit floor a drum, the chosen one's brightest, and the beam across them all. A hit is a
     * light standing on it, as high as it is hard, cut in as many as it strikes, dim by its chance; it flares when it is heard */
    static uint32_t was[NLANE];
    static float lit[NLANE];
    static uint32_t seen;                /* when this was last drawn */
    const drum_pat_t *p = cur_drum();
    int n, i, h, bar = dcur / 16, bars = (p->len + 15) / 16, here = dsp_play && dsp_view.pat == dsp_patn ? dsp_view.dstep : -1, roll_ = lane == DR_BASS, lo = BASS_HI, hi = BASS_LO;
    float run = beam_at(here, now);
    for (i = 0; i < p->len; i++) if (p->s[DR_BASS][i] & 3u) { int q = p->note[i] ? p->note[i] : dsp_bass.pitch; lo = q < lo ? q : lo; hi = q > hi ? q : hi; }
    if (lo > hi) lo = hi = dsp_bass.pitch;
    while (hi - lo < 12) { hi++; lo--; }
    for (i = 0; i < 16; i++) beam.lit[i] = beam.lit[i] < 0.02f ? 0.0f : beam.lit[i] * 0.86f;
    if (now - seen > 300u) for (n = 0; n < NLANE; n++) { was[n] = dsp_view.dhit[n]; lit[n] = 0.0f; }        /* (what was heard while another page was open is over) */
    seen = now;
    for (n = 0; n < NLANE; n++) {
        int32_t y = roll_ ? 6 + n * 13 : 6 + n * 25, H = !roll_ ? 23 : n == DR_BASS ? 71 : 11;      /* (the bass chosen: the drums small, its notes large) */
        int off = dsp_kit.mute >> n & 1, hue = H_SEQ + n;
        float own = off ? 0.35f : n == lane ? 1.0f : 0.6f;
        uint16_t fl[2][5];
        if (was[n] != dsp_view.dhit[n]) { was[n] = dsp_view.dhit[n]; lit[n] = 1.0f; } else lit[n] *= 0.86f;
        {   /* its letter, lit as it is heard; the chosen drum's black on white */
            char c[2] = {"KSHPB"[n], 0};
            int32_t bh = H < 17 ? H : 17;
            if (n == lane) cv_rect(0, y + (H - bh) / 2, 8, bh, C_WHITE);
            cv_text((8 - text_w(&FONT_XS, c)) / 2, y + H / 2 - 8, &FONT_XS, c, n == lane ? C_BLACK : off ? C_GRAY : shade(hue, 0.7f + 0.3f * lit[n], 0.0f));
        }
        for (i = 0; i < 16; i++) {       /* its floor: brighter towards the foot, the first of each beat most. (Two colours a band but where the beam has just been: this draws beside the sound) */
            int32_t x = 8 + i * 14;
            int b = (i & 3) != 0;
            float f = (b ? 0.4f : 1.0f) * own, l = beam.lit[i] * own;
            if (bar * 16 + i >= p->len) break;
            for (h = 0; h < 5; h++) {
                int32_t top = h < 4 ? h * H / 4 : H - 1;
                uint16_t c;
                if (i < 2 || l > 0.0f) c = h < 4 ? shade(hue, f * (0.13f + 0.022f * (float)(h * h)) + l * (0.05f + 0.06f * (float)h), 0.0f) : shade(hue, 0.15f + 0.45f * f + 0.4f * l, 0.4f * l);
                else c = fl[b][h];
                if (i < 2) fl[i][h] = l > 0.0f ? h < 4 ? shade(hue, f * (0.13f + 0.022f * (float)(h * h)), 0.0f) : shade(hue, 0.15f + 0.45f * f, 0.0f) : c;
                cv_rect(x, y + top, 13, h < 3 ? (h + 1) * H / 4 - top : h < 4 ? H - 1 - top : 1, c);
            }
        }
        if (here >= 0 && here / 16 == bar) {         /* the beam, and the light it drags behind it */
            int32_t x = 8 + (here & 15) * 14 + (int32_t)(run * 14.0f);
            for (i = 0; i < 14; i++) if (x - i >= 8) add_box(x - i, y, 1, H, shade(hue, (n == lane ? 0.5f : 0.38f) * (1.0f - (float)i / 14.0f) * (1.0f - (float)i / 14.0f), i ? 0.0f : 0.6f));
        }
        for (i = 0; i < 16; i++) {
            int k = bar * 16 + i, hard, hits;
            int32_t x = 8 + i * 14;
            uint32_t s;
            if (k >= p->len) break;
            s = p->s[n][k]; hard = (int)(s & 3u); hits = (int)DS_HITS(s);
            if (hard) {
                int32_t w = (12 - hits) / hits, hh = (H - 2) * hard / 3, top = y + H - 1 - hh, cap;
                float a = (0.35f + 0.65f * (float)DS_CHANCE(s) / 8.0f) * (n == lane ? 1.0f : 0.8f), l = dsp_view.dat[n] == (dsp_patn << 6 | k) ? lit[n] : 0.0f;
                if (n == DR_BASS) { int q = p->note[k] ? p->note[k] : dsp_bass.pitch; hh = 1 + hard * (roll_ ? 2 : 1); top = y + H - 5 - hh - (q - lo) * (H - 9 - hh) / (hi - lo); }      /* a note: as high as its pitch, thick as it is hard */
                if (l > 0.05f) {                 /* heard: it glows, on its own floor and a little past. (Around it: it is drawn over the rest) */
                    uint16_t c = shade(hue, l * 0.13f, 0.0f);
                    for (h = 3; h > 0; h--) {
                        int32_t u = top - 2 * h, z = top + hh + 2 * h, X = x + 1 - 2 * h, m = hits > 1 ? 0 : hh;
                        if (u < y - 1) u = y - 1;
                        if (z > y + H + 1) z = y + H + 1;
                        if (!m) { add_box(X, u, 11 + 4 * h, z - u, c); continue; }
                        add_box(X, u, 11 + 4 * h, top - u, c); add_box(X, top + m, 11 + 4 * h, z - top - m, c);
                        add_box(X, top, 2 * h, m, c); add_box(x + 12, top, 2 * h, m, c);
                    }
                }
                cap = n == DR_BASS || hh < 5 ? hh : 3;
                for (h = 0; h < hh; h += h ? 4 : cap) {          /* bright on top, fading down to the floor */
                    uint16_t c = off ? h ? RGB(36, 36, 42) : RGB(60, 60, 66) : h ? shade(hue, a * (0.75f - 0.4f * (float)h / (float)hh + 0.3f * l), 0.5f * l) : shade(hue, a, 0.25f + 0.65f * l);
                    int32_t t_ = h ? hh - h < 4 ? hh - h : 4 : cap, j;
                    for (j = 0; j < hits; j++) cv_rect(x + 1 + j * 12 / hits, top + h, w > 1 ? w : 1, t_, c);
                }
                if (n == lane && ((n == DR_BASS && p->note[k]) || dl_any(p, n, k))) { cv_rect(x + 5, y + H - 4, 3, 1, C_WHITE); cv_rect(x + 6, y + H - 5, 1, 3, C_WHITE); }         /* something of its own */
                if (dl_when(p, n, k)) { cv_rect(x + 3, y + 1, 2, 2, C_WHITE); cv_rect(x + 8, y + 1, 2, 2, C_WHITE); }
            }
            if (n == lane && k == dcur) corners(x, y, H, H > 40 ? 10 : 6);
        }
    }
    for (i = 0; i < bars && bars > 1; i++) cv_rect(120 - bars * 8 + i * 16, 135, 13, i == bar ? 5 : 3, i == bar ? shade(H_SEQ + (i & 3), 1.0f, 0.1f) : here >= 0 && i == here / 16 ? C_GRAY : C_DIM);
}
static void view_song(void)              /* the song's entries, eight a row: the pattern, and how often under it; the one the knobs are at framed, the one playing lit */
{
    int i, at = song_i(), n = dsp_song.n < NSONG ? dsp_song.n + 1 : NSONG;
    for (i = 0; i < n; i++) {
        int32_t x = 8 + (i & 7) * 28, y = 20 + (i >> 3) * 30;
        char t[8] = "", m[8] = "x";
        int on = i < dsp_song.n, here = dsp_view.song == i && dsp_play;
        cv_rect(x, y, 26, 28, on ? shade(H_SEQ + (dsp_song.e[i].pat & 3), here ? 0.6f : 0.26f, 0.0f) : RGB(20, 20, 24));        /* a pattern has its colour */
        if (on) { num(t, dsp_song.e[i].pat + 1); num(m, dsp_song.e[i].times); } else cat(t, "+");
        cv_text(x + 3, y + 1, &FONT_XS, t, on ? C_WHITE : C_GRAY);
        if (on && dsp_song.e[i].times > 1) cv_text(x + 24 - text_w(&FONT_XS, m), y + 13, &FONT_XS, m, C_GRAY);
        if (i == at) { cv_rect(x, y, 26, 1, C_WHITE); cv_rect(x, y + 27, 26, 1, C_WHITE); cv_rect(x, y, 1, 28, C_WHITE); cv_rect(x + 25, y, 1, 28, C_WHITE); }
    }
}
/* the speed test: each heavy sound struck four times, then the small loops; the table stays until a button is pressed */
#define SPN 8
static const struct { const char *name; uint8_t eng, pre, notes; } SP[SPN] = {
    {"SHIMMER 4", ENG_COIL, 7, 4}, {"SHIMMER 3", ENG_COIL, 7, 3}, {"BELL 4", ENG_COIL, 16, 4}, {"BOWED 6", ENG_MODAL, 12, 6},
    {"ORBIT 6", ENG_ORBIT, 0, 6}, {"PAD 6", ENG_ZIP, 6, 6}, {"STUTTER 6", ENG_ZIP, 8, 6}, {"REESE", ENG_WOB, 24, 1}};
static struct { int at; uint32_t t, late; uint8_t hit; uint16_t avg[SPN], most[SPN], lates[SPN], us[5]; } sp;      /* at: 0 off, 1 .. SPN, then the loops, then the table */
static void speed_notes(int c, int n, int on)
{
    static const uint8_t N[6] = {48, 52, 55, 60, 64, 67};
    int i;
    for (i = 0; i < n; i++) dsp_key(N[i] + (c & 1) * 2, on ? 100 : 0);
}
static void speed_end(void)
{
    dsp_speed.on = 0; dsp_speed.kern = 0; speed_on = 0.0f;
    dsp_set(set.eng, set.v, 1);
    send_play();
}
static void speed_test(uint32_t now)
{
    int c = sp.at - 1;
    uint32_t dt = now - sp.t;
    if (!sp.at) {
        if (speed_on < 0.5f) return;
        dsp_play = 0; dsp_rec = 0; sp.at = 1; sp.t = now; sp.hit = 0;
        return;
    }
    if (c < SPN) {
        if (!sp.hit) {
            dsp_fx[FX_MIX] = dsp_fx[FX_VERB] = 0.0f; dsp_fx[FX_DRIVE] = dsp_fx[FX_CRUSH] = dsp_fx[FX_WARBLE] = dsp_fx[FX_RING] = dsp_fx[FX_FLANGE] = 0.0f;
            dsp_arp[AR_ON] = 0.0f; dsp_lfo[LF_DEPTH] = 0.0f; dsp_mod_amount = 0;
            dsp_voice_cap(8);
            dsp_set(SP[c].eng, PRE[SP[c].eng][SP[c].pre].v, 1);
            sp.hit = 1;
        } else if (dt >= 250u + 500u * (uint32_t)(sp.hit - 1)) {
            if (sp.hit == 1) { dsp_speed.on = 0; dsp_speed.sum = dsp_speed.n = dsp_speed.most = 0; sp.late = plat_xruns(); dsp_speed.on = 1; }
            else speed_notes(sp.hit, SP[c].notes, 0);
            if (sp.hit < 5) speed_notes(sp.hit + 1, SP[c].notes, 1);
            else {
                uint32_t n = dsp_speed.n ? dsp_speed.n : 1u, b = 256u * 240000u / 441u;
                sp.avg[c] = (uint16_t)(dsp_speed.sum / n * 100u / b); sp.most[c] = (uint16_t)(dsp_speed.most * 100u / b); sp.lates[c] = (uint16_t)(plat_xruns() - sp.late);
                sp.at++; sp.t = now; sp.hit = 0;
                return;
            }
            sp.hit++;
        }
    } else if (c < SPN + 5) {
        if (!sp.hit) { dsp_speed.us = 65535u; dsp_speed.kern = c - SPN + 1; sp.hit = 1; }
        else if (dt >= 120u) { sp.us[c - SPN] = (uint16_t)dsp_speed.us; sp.at++; sp.t = now; sp.hit = 0; if (sp.at > SPN + 5) speed_end(); }
    }
}
static void view_speed(void)
{
    char t[48];
    int i;
    for (i = 0; i < SPN && i < sp.at - 1; i++) {
        cv_text(4, 2 + i * 15, &FONT_XS, SP[i].name, C_GRAY);
        t[0] = 0; num(t, sp.avg[i]); cv_text(104, 2 + i * 15, &FONT_XS, t, C_WHITE);
        t[0] = 0; num(t, sp.most[i]); cv_text(140, 2 + i * 15, &FONT_XS, t, C_WHITE);
        if (sp.lates[i]) { t[0] = 0; cat(t, "LATE "); num(t, sp.lates[i]); cv_text(176, 2 + i * 15, &FONT_XS, t, C_WHITE); }
    }
    if (sp.at <= SPN) cv_text(4, 2 + i * 15, &FONT_XS, "TESTING...", C_GRAY);
    if (sp.at > SPN + 5) { t[0] = 0; for (i = 0; i < 5; i++) { num(t, sp.us[i]); cat(t, "  "); }
        if (plat_cpu2_on()) { cat(t, "2 CORES"); } else { cat(t, "1 CORE "); num(t, plat_cpu2_gave_up()); }     /* (why it is off: plat.h) */
        cv_text(4, 2 + SPN * 15, &FONT_XS, t, C_WHITE); }
}
static void view_punch(void)             /* the punch-ins, by the names of their keys */
{
    int i;
    char t[2] = " ";
    uint32_t rec = punched(-1);          /* (a red dot: the pattern has it on some step) */
    for (i = 0; i < PU_N; i++) {
        int32_t x = 8 + i / 7 * 118, y = 6 + i % 7 * 19;
        int on = dsp_view.punch >> i & 1u;
        t[0] = "FGABCDE"[i % 7];
        cv_text(x, y, &FONT_XS, t, C_GRAY);
        cv_text(x + 16, y, &FONT_XS, PUNCH[i], on ? C_WHITE : shade(H_SEQ + i % 4, 1.0f, 0.1f));
        if (rec >> i & 1u) cv_rect(x + 10, y + 6, 4, 4, RGB(255, 60, 60));
        if (on) cv_rect(x + 16, y + 16, text_w(&FONT_XS, PUNCH[i]), 2, C_WHITE);
    }
}
static void fit(const felucca_font_t *f, char *t);
static SMALL void view_mod(uint32_t now)  /* the connections: what plays plucks its cable, what moves by itself bends it, and at its end the setting's knob goes along */
{
    char t[24];
    int i, j, on = pg.sub <= NMOD ? pg.sub - 1 : -1;
    for (i = 0; i < NMOD; i++) {
        const mod_t m = dsp_mod[set.eng][i];
        int32_t y = 17 + i * 36, x, py = y, px = 78;
        int both = !(m.from <= MF_TWO || m.from == MF_VEL), ln = m.from >= MF_RKICK && m.from <= MF_RTWO ? m.from - MF_RKICK : m.from - MF_KICK;
        int hue = ln >= 0 && ln < NLANE ? H_SEQ + ln : ln == NLANE ? two.eng1 ? two.eng1 - 1 : ENG_ACID : H_SPRING + (m.from & 3);
        float v = 0.01f * (float)dsp_view.mod[i], a = fm_fabsf(v), lit = i == on || on < 0 ? 1.0f : 0.55f, d = fm_clampf(0.0001f * (float)m.depth * (float)mod_amount, -1.0f, 1.0f), k, s;
        uint16_t c;
        if (i == on) cv_rect(0, y - 9, 2, 19, C_WHITE);
        if (!m.from) {
            cv_text(8, y - 7, &FONT_XS, i == on ? "TURN FROM" : "-", C_DIM);
            continue;
        }
        c = shade(hue, lit * (0.55f + 0.45f * a), 0.1f + 0.5f * a);
        t[0] = 0; cat(t, MF_NAME[m.from]); fit(&FONT_XS, t);
        cv_text(8, y - 7, &FONT_XS, t, shade(hue, lit, 0.1f));
        dot(72, y, 3 + (int32_t)(2.5f * a), c);
        for (j = 1; j <= 16; j++) {      /* the cable */
            float u = (float)j * (1.0f / 16.0f), h = 28.0f * u * (1.0f - u);
            if (both) h -= 30.0f * v * u * (1.0f - u);
            else h += 9.0f * a * fm_sin_turns(1.5f * u) * fm_sin_turns((float)(now % 1000u) * 0.009f);
            x = 78 + j * 4;
            add_line(px, py, x, y + (int32_t)h, c, a > 0.2f);
            px = x; py = y + (int32_t)h;
        }
        /* where the knob stands, and where it is */
        k = m.to < 1 ? 0.0f : m.to < 3 ? m.to == 1 ? 0.5f : 1.0f : spec_norm(&SPEC[set.eng][m.to - 3], set.v[m.to - 3]);
        s = m.to == 1 ? 0.5f * d * fm_fabsf(d) * v : m.to == 2 ? -(d < 0.0f ? -d : d) * (d < 0.0f ? both ? 0.5f + 0.5f * v : v : both ? 0.5f - 0.5f * v : 1.0f - v) : (both ? 0.5f : 1.0f) * d * v;
        for (j = 0; j < 12; j++) { float q = 0.625f + 0.75f * (float)j / 11.0f - 0.25f; add_px(156 + (int32_t)(10.5f * fm_cosf(FM_TWO_PI * q)), y + (int32_t)(10.5f * fm_sinf(FM_TWO_PI * q)), shade(hue, 0.6f * lit, 0.0f)); }
        for (j = 0; j < 2; j++) {
            float q = 0.375f + 0.75f * fm_clampf(j ? k + s : k, 0.0f, 1.0f), cx = fm_cosf(FM_TWO_PI * q), cy = fm_sinf(FM_TWO_PI * q);
            add_line(156, y, 156 + (int32_t)(8.5f * cx), y + (int32_t)(8.5f * cy), j ? shade(hue, lit, 0.6f) : C_DIM, j);
        }
        moves_text(m.to, t);
        while (text_w(&FONT_XS, t) > 66) { j = 0; while (t[j]) j++; t[j - 1] = 0; }
        cv_text(172, y - 7, &FONT_XS, t, i == on ? C_WHITE : C_GRAY);
    }
}
static void draw_view(uint32_t now)
{
    float dt = fm_minf(0.2f, (float)(now - ui.view_t) * 0.001f);
    ui.view_t = now;
    cv_begin(VW, VH, C_BLACK);
    if (sp.at) view_speed();
    else if (ui.punch || pkeys) view_punch();
    else if (pg.view == V_SEQ && pg.sub == 5 && !ui.lock && !trk) view_song();
    else if (pg.view == V_DRUM) view_drums(now);
    else if (pg.view == V_LFO && pg.sub && !ui.lock) view_mod(now);
    else if (pg.view == V_SEQ || ui.lock || trk) view_seq(now);
    else if (dsp_view.playing == set.eng) {
        if (set.eng == ENG_ORBIT) view_orbit(dt);
        else if (set.eng == ENG_MODAL) view_modal(dt);
        else if (set.eng == ENG_WOB) view_wob(dt);
        else if (set.eng == ENG_ZIP) view_zip(dt);
        else if (set.eng == ENG_ACID) view_acid(dt);
        else if (set.eng == ENG_OPL) view_opl(dt);
        else if (set.eng == ENG_GLOSS) view_gloss(dt);
        else view_coil(dt);
    }
    cv_blit(0, VY);
}
static const char *const MOD_NAME[NMOD] = {"MOD 1", "MOD 2", "MOD 3", "MOD 4"};
static const char *page_name(void)
{
    return pg.view == V_FX ? pg.sub == 0 ? "FX DELAY" : pg.sub == 1 ? "FX REVERB" : pg.sub == 2 ? "FX DIRT" : "FX MOTION" : pg.view == V_GLO ? "GLOBAL"
        : pg.view == V_SEQ && trk ? pg.sub == 0 ? "TRACK 2" : pg.sub == 1 ? "T2 STEP" : pg.sub == 2 ? "T2 PLAY" : pg.sub == 3 ? "T2 WHEN" : pg.sub == 4 ? "T2 PATT" : pg.sub == 5 ? "T2 MAKE" : "T2 GROW"
        : pg.view == V_SEQ ? pg.sub == 0 ? "SEQ STEP" : pg.sub == 1 ? "SEQ PLAY" : pg.sub == 2 ? "SEQ WHEN" : pg.sub == 3 ? "SEQ PATT" : pg.sub == 4 ? "SEQ MORE" : pg.sub == 5 ? "SONG" : pg.sub == 6 ? "SEQ MAKE" : "SEQ GROW"
        : pg.view == V_DRUM ? pg.sub == 0 ? LANE_NAME[lane] : pg.sub == 1 ? lane == DR_BASS ? "BASS STEP" : "DR STEP" : pg.sub == 2 ? "DR KIT" : pg.sub == 3 ? "DR MAKE" : lane == DR_BASS ? "BASS TONE" : pg.sub == 4 ? "DR PITCH" : pg.sub == 5 ? "DR TONE" : "DR DIRT"
        : pg.view == V_EDIT ? trk ? "T2 EDIT" : "EDIT" : pg.view == V_LFO ? pg.sub > NMOD ? "MOD MAKE" : pg.sub ? MOD_NAME[pg.sub - 1] : "LFO" : pg.view == V_ARP ? set.arp[AR_ON] >= 0.5f ? "ARP ON" : "ARP OFF" : PAGE_NAME[set.eng][set.page];
}
static void seq_text(int i, float v, char *t)
{
    int n = (int)v, k, more = 0;
    const step_t *s = cur_step();
    if (i == SQ_NOTE) {
        if (!s->n[0]) { cat(t, "--"); return; }
        note_text(n, t);
        for (k = 1; k < 4; k++) more += s->n[k] != 0;
        if (more) { cat(t, "+"); num(t, more); }
    } else if (i == SQ_LENGTH) {
        if (!n) cat(t, "REST");
        else quarters(n, t);
    } else if (i == SQ_CHANCE) { num(t, n * 10); cat(t, "%"); }
    else if (i == SQ_SHIFT) cat(t, "< >");
    else if (i == SQ_DICE || i == SQ_ACID) cat(t, "< UNDO");
    else if (i == SQ_KEEP) { k = dsp_grown_on_n(trk, clamp(dsp_patn, 0, NPAT - 1)); if (k) { num(t, k); cat(t, " MOVED"); } else cat(t, "< >"); }
    else if (i == SQ_SPAT) { if (n) num(t, n); else cat(t, "--"); }
    else if (i == SQ_SOUND) cat(t, n ? ENG_NAME[cur_pat()->snd_eng - 1] : "KEEP");
    else if (i == SQ_ROOT) note_text(n, t);
    else value_text(&SQ_SPEC[i], v, t);
}
static const char *knob_name(int k, const pspec_t *s)
{
    int i = knob(k);
    return cur_eng() == ENG_GLOSS && i >= GS_CTL_A && i <= GS_CTL_D ? GLOSS_CTL[clamp((int)cur_v()[GS_MACHINE], 0, 6)][i - GS_CTL_A] : s->name;
}
static void knob_text(int k, char *t)    /* what K1..K4 stands at */
{
    float *v;
    int own;
    const pspec_t *s = knob_see(k, &v, &own);
    t[0] = 0;
    if (!s) return;
    if (pg.view == V_LFO && pg.sub && pg.sub <= NMOD && k == MD_TIME) { float x = dsp_mod_sec((int)*v); if (x < 0.9995f) { num(t, (int32_t)(1000.0f * x + 0.5f)); cat(t, "MS"); } else { num1(t, x); cat(t, "S"); } }
    else if (s == &MK_SPEC[MK_DICE]) cat(t, "< UNDO");
    else if (pg.view == V_LFO && k == LF_TO && pg.sub <= NMOD) moves_text((int)*v, t);
    else if (s == &TW_SPEC[TW_SOUND]) cat(t, two.eng1 ? PRE[two.eng1 - 1][two.preset].name : "OFF");
    else if (s > TW_SPEC && s < TW_SPEC + TW_NP) value_text(s, *v, t);
    else if (pg.view == V_SEQ) seq_text(sq_at(k), *v, t);
    else if (pg.view == V_DRUM && (dg_at(k) == DG_PITCH || dg_at(k) == DG_OWN)) note_text((int)*v, t);
    else if (pg.view == V_DRUM && dg_at(k) == DG_HOLD) quarters((int)*v, t);
    else if (pg.view == V_DRUM && dg_at(k) == DG_SHIFT) cat(t, "< >");
    else if (pg.view == V_DRUM && dg_at(k) == DG_DICE) cat(t, "< UNDO");
    else if (pg.view == V_DRUM && dg_at(k) == DG_KIT && !kits_same()) cat(t, "MIXED");
    else if (pg.view == V_DRUM && dg_at(k) == DG_CHANCE && *v > 8.5f) cat(t, SQ_WHENS[(int)*v - 8]);
    else if (pg.view == V_DRUM && dg_at(k) == DG_CHANCE) { num(t, ((int)*v * 25 + 1) / 2); cat(t, "%"); }
    else if (cur_eng() == ENG_WOB && knob(k) == WO_WOB_RATE && set.v[WO_WOB_SYNC] >= 0.5f && !own) cat(t, WO_SPEC[WO_WOB_DIV].ch[(int)set.v[WO_WOB_DIV]]);
    else value_text(s, *v, t);
}
static void tell(uint32_t now)           /* a screen reader: the knob being turned, or the page and its four */
{
    char t[140] = "", x[24];
    float *v;
    const pspec_t *s;
    int k, one = ui.say < 5;
    if (!one) cat(t, page_name());
    for (k = one ? ui.say - 1 : 0; k < (one ? (int)ui.say : 4); k++) {
        if (!(s = knob_of(k, &v))) continue;
        knob_text(k, x);
        cat(t, " ");
        cat(t, knob_name(k, s));
        cat(t, " ");
        cat(t, x);
        if (!one) cat(t, ",");
    }
    ui.say = 0;
    ann_later(t, 0, 250u, now);
}
static void fit(const felucca_font_t *f, char *t)      /* a long name keeps to its column, and ends in a dot where it was cut */
{
    int l = 0, w = f == &FONT_B ? 58 : 56;      /* (a value may come to the next column: PATTERN does) */
    if (text_w(f, t) <= w) return;
    while (t[l]) l++;
    do { t[l - 1] = '.'; t[l] = 0; l--; } while (l > 1 && text_w(f, t) > w);
}
static void draw_head(void)              /* the page's title and, at the right, what it is of: the engine and preset, the pattern's engine, the chosen drum */
{
    int h = head(), x;
    char t[32] = "", u[24] = "";
    uint16_t hue = shade(cur_eng(), 1.0f, 0.15f);
    cv_begin(240, 28, C_BLACK);
    if (h == HEAD_SOUND) {
        const char *name = !trk ? preset_name() : two.eng1 ? PRE[two.eng1 - 1][two.preset].name : "TRACK 2";
        x = cv_text(8, 6, &FONT_B, trk && !two.eng1 ? "OFF" : ENG_NAME[cur_eng()], hue);
        if (trk && two.eng1) cv_text(x + 6, 8, &FONT_XS, "T2", C_GRAY);
        cv_text(232 - text_w(&FONT_XS, name), 8, &FONT_XS, name, C_WHITE);
    } else if (h == HEAD_SEQ) {
        const char *name = trk && !two.eng1 ? "OFF" : ENG_NAME[cur_eng()];
        cat(t, trk ? "T2 PATTERN " : "PATTERN "); num(t, dsp_patn + 1);
        cv_text(8, 6, &FONT_B, t, C_WHITE);
        cv_text(232 - text_w(&FONT_XS, name), 8, &FONT_XS, name, trk && !two.eng1 ? C_GRAY : hue);
    } else if (h == HEAD_SONG) {
        cv_text(8, 6, &FONT_B, "SONG", C_WHITE);
        if (!dsp_song.on) cv_text(232 - text_w(&FONT_XS, "PLAYS PATTERN"), 8, &FONT_XS, "PLAYS PATTERN", C_GRAY);
    } else {                             /* DRUMS: the lane, then its kit (the bass: its note), or LOCKS or STEP REC */
        int step = dsp_rec && !dsp_play, w;
        const drum_pat_t *p = cur_drum();
        hue = shade(H_SEQ + lane, 1.0f, 0.1f);
        cat(t, "DRUMS "); num(t, dsp_patn + 1);
        cv_text(8, 6, &FONT_B, t, C_WHITE);
        if (ui.dlock) cat(u, "LOCKS");
        else if (step) cat(u, bass_keys() ? "STEP REC, KEYS PLAY" : "STEP REC");
        else if (lane == DR_BASS) {
            note_text(p->note[dcur] && p->s[DR_BASS][dcur] & 3u ? p->note[dcur] : dsp_bass.pitch, u);
            if (bass_keys()) cat(u, ", KEYS PLAY");
        } else cat(u, KIT_NAME[dsp_kit.kit[lane]]);
        w = text_w(&FONT_XS, u) + (ui.dlock ? 8 : step ? 10 : 0);
        x = 232 - w;
        cv_text(x - 10 - text_w(&FONT_XS, LANE_NAME[lane]), 8, &FONT_XS, LANE_NAME[lane], hue);
        if (ui.dlock) { tag(x, 9, w); cv_text(x + 4, 8, &FONT_XS, u, C_BLACK); }
        else if (step) rec_mark(x, 8, u);
        else { cv_rect(x - 6, 15, 2, 2, hue); cv_text(x, 8, &FONT_XS, u, hue); }
    }
    cv_blit(0, 0);
}
static void draw_bars(uint32_t now)
{
    int k;
    char t[24];
    uint16_t hue = pg.view == V_DRUM ? shade(H_SEQ + lane, 1.0f, 0.1f) : shade(cur_eng(), 1.0f, 0.15f);      /* the chosen drum's, or the engine's */
    draw_head();
    cv_begin(240, 68, C_BLACK);
    for (k = 0; k < 4; k++) {
        int i = knob(k), hot = ui.turned[k] && now - ui.turned[k] < 700u;
        float *v, n;
        int own;
        const pspec_t *s = knob_see(k, &v, &own);
        int32_t cx = 4 + k * 59, w;
        if (!s) continue;
        n = spec_norm(s, *v);
        if (pg.view == V_LFO && k == LF_TO && pg.sub <= NMOD) n = 0.0f;
        knob_text(k, t);
        fit(&FONT_B, t);
        cv_text(cx, 14, &FONT_B, t, C_WHITE);
        t[0] = 0;
        cat(t, pg.view == V_SOUND && set.eng == ENG_WOB && i == WO_WOB_CUT ? "WOBBLE" : knob_name(k, s));
        fit(&FONT_XS, t);
        if (own) tag(cx - 2, 1, text_w(&FONT_XS, t) + 4);        /* locked: its name on a tag */
        cv_text(cx, 1, &FONT_XS, t, own ? C_BLACK : hot ? C_WHITE : C_GRAY);
        cv_rect(cx, 35, 55, 4, C_LINE);
        if (s->lo < 0.0f && !s->ch) {                    /* a setting with a middle fills from it */
            int32_t z = (int32_t)(spec_norm(s, 0.0f) * 55.0f), at = (int32_t)(n * 55.0f);
            w = at - z;
            cv_rect(cx + (w < 0 ? at : z), 35, w < 0 ? -w : w > 0 ? w : 1, 4, hue);
        } else {
            cv_rect(cx, 35, (int32_t)(n * 55.0f + 0.5f), 4, hue);
        }
    }
    cv_rect(0, 45, 240, 1, C_LINE);
    if (now < ui.msg_until) {
        int x = cv_text(8, 49, &FONT_XS, ui.msg[0], C_GRAY);
        cv_text(x + 7, 49, &FONT_XS, ui.msg[1], C_WHITE);
    } else {
        /* the page and where it is among its pages; PLAY or REC; the load when it is high, else the octave when it is moved;
         * the pattern, or the blocks that were late */
        int np = pages(), at = pg.view == V_SOUND ? set.page : pg.sub - page_lo(), end = 84 + (np > 1 ? np * 6 : 0), tx = end + 4 > 136 ? end + 4 : 136, rx, mx;
        const char *word = dsp_rec ? "REC" : "PLAY";
        cv_text(8, 49, &FONT_XS, page_name(), C_GRAY);
        for (k = 0; k < np; k++) cv_rect(84 + k * 6, 55, 4, 4, k == at ? hue : C_DIM);
        t[0] = 0;
        if (ui.late) { cat(t, "LATE "); num(t, (int32_t)ui.late); }     /* blocks not ready in time since power-on: each one a click */
        else { cat(t, "P"); num(t, dsp_patn + 1); }
        rx = 232 - text_w(&FONT_XS, t);
        cv_text(rx, 49, &FONT_XS, t, !ui.late ? C_WHITE : ui.last_pct > 85 ? hue : C_GRAY);
        t[0] = 0;
        if (ui.last_pct > 85) { cat(t, "CPU "); num(t, ui.last_pct); }
        else if (set.octave) { cat(t, "OCT "); num(t, set.octave); }
        mx = (rx - 5 < 208 ? rx - 5 : 208) - text_w(&FONT_XS, t);
        if (dsp_play) {
            int word_fits = !t[0] || tx + 10 + text_w(&FONT_XS, word) + 4 <= mx;       /* (short of room, the sign says it alone) */
            if (dsp_rec) dot(tx + 3, 55, 3, C_REC);
            else for (k = 0; k < 7; k++) cv_rect(tx + k, 51 + k * 5 / 7, 1, 9 - 2 * (k * 5 / 7), C_WHITE);
            if (word_fits) cv_text(tx + 10, 49, &FONT_XS, word, dsp_rec ? C_REC : C_WHITE);
            end = tx + (word_fits ? 10 + text_w(&FONT_XS, word) : 7);
        }
        if (t[0] && mx >= end + 3) cv_text(mx, 49, &FONT_XS, t, ui.last_pct > 85 ? hue : C_GRAY);
    }
    cv_blit(0, 172);
}
void app_ui_init(void)
{
    int k;
    touch_on(1);
    plat_usb_audio_full(1);              /* the computer records at full level, wherever MASTER is */
    for (k = 0; k < NKEYS; k++) ui.down[k] = -1;
    lcd_fill(0, 0, 240, 240, C_BLACK);
    ui.cap = 8;
    ui.bar = 1;
}
void app_frame(void)
{
    static uint32_t hot;                 /* what the header and the strip last showed of what can move by itself */
    uint32_t now, k, h = 0;
    input();
    now = plat_ms();
    if (now - ui.cap_t >= 250u) {            /* four times a second: the load, and fewer voices for new notes when it is high */
        int pct = (int)plat_cpu_pct();
        ui.cap_t = now;
        if (speed_on >= 0.5f) ui.cap = 8;
        else if (pct > 88 && ui.cap > 1) dsp_voice_cap(--ui.cap);
        else if (pct < 55 && ui.cap < 8) dsp_voice_cap(++ui.cap);
        if (pct != ui.last_pct) { ui.last_pct = pct; ui.bar = 1; }
        if (now > 2000u) {                   /* (the start's own don't count) */
            uint32_t x = plat_xruns();
            if (!ui.late0) ui.late0 = x + 1u;
            if (x + 1u - ui.late0 != ui.late) { ui.late = x + 1u - ui.late0; ui.bar = 1; }
        }
    }
    for (k = 0; k < 4u; k++) if (ui.turned[k] && now - ui.turned[k] < 700u) h |= 1u << k;
    h |= (uint32_t)(dsp_play != 0) << 4 | (uint32_t)(dsp_rec != 0) << 5 | (uint32_t)(dsp_patn & 63) << 26;
    if (pg.view == V_DRUM) {
        const drum_pat_t *p = cur_drum();
        int note = p->note[dcur] && p->s[DR_BASS][dcur] & 3u ? p->note[dcur] : dsp_bass.pitch;
        h |= (uint32_t)bass_keys() << 6 | (uint32_t)lane << 8 | (uint32_t)(dcur & 255) << 11 | (uint32_t)(note & 127) << 19;
    }
    if (h != hot) { hot = h; ui.bar = 1; }
    if (ui.live && now - ui.live_t >= 1500u) { ui.live = 0; ui.bar = 1; }
    if (ui.msg_until && now >= ui.msg_until) { ui.msg_until = 0; ui.bar = 1; }
    speed_test(now);
    if (sp.at > SPN + 5 && plat_buttons()) { sp.at = 0; ui.bar = 1; }
    follow();
    if (pg.view == V_SEQ && ui.step != dsp_cur) { ui.step = dsp_cur; ui.bar = 1; }
    if (ui.bar) { ui.bar = 0; draw_bars(now); }
    if (now - ui.view_t >= 33u) draw_view(now);
    if (ann_on() && ann_where()) { app_say(ENG_NAME[set.eng], preset_name()); ui.say = 5; }
    if (ui.say) tell(now);
    ann_tick(now);
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "eng")) *got = set.eng;
    else if (!strcmp(what, "playing_eng")) *got = dsp_view.playing;
    else if (!strcmp(what, "preset")) *got = set.preset;
    else if (!strcmp(what, "users")) { int i, n = 0; for (i = 0; i < NUSER; i++) n += user_eng[i] != 0; *got = n; }
    else if (!strcmp(what, "page")) *got = set.page;
    else if (!strcmp(what, "octave")) *got = set.octave;
    else if (!strcmp(what, "voices")) *got = dsp_view.voices;
    else if (!strcmp(what, "dirty")) *got = dirty;
    else if (!strcmp(what, "play")) *got = dsp_play;
    else if (!strcmp(what, "rec")) *got = dsp_rec;
    else if (!strcmp(what, "song")) *got = dsp_song.n;
    else if (!strcmp(what, "songat")) *got = dsp_view.song;
    else if (!strcmp(what, "playpat")) *got = dsp_view.pat;
    else if (!strcmp(what, "dspeng")) *got = dsp_view.playing;
    else if (!strcmp(what, "lock")) *got = ui.lock;
    else if (!strcmp(what, "locks")) { int i, n = 0; for (i = 0; i < NLOCK; i++) n += dsp_lock[dsp_patn][i] != 0u; *got = n; }
    else if (!strcmp(what, "see1")) { float *v; int own; *got = knob_see(0, &v, &own) ? (int)(*v + 0.5f) : -1; }
    else if (!strcmp(what, "cur")) *got = dsp_cur;
    else if (!strcmp(what, "lane")) *got = lane;
    else if (!strcmp(what, "dcur")) *got = dcur;
    else if (!strcmp(what, "dstep")) *got = dsp_view.dstep;
    else if (!strcmp(what, "dhits")) *got = (int)(dsp_view.dhit[0] + dsp_view.dhit[1] + dsp_view.dhit[2] + dsp_view.dhit[3]);
    else if (!strcmp(what, "dat")) *got = dsp_view.dat[lane] == 0xFFFFu ? -1 : dsp_view.dat[lane];
    else if (!strcmp(what, "bhits")) *got = (int)dsp_view.dhit[DR_BASS];
    else if (!strcmp(what, "bnote")) *got = cur_drum()->note[dcur];
    else if (!strcmp(what, "bpitch")) *got = dsp_bass.pitch;
    else if (!strcmp(what, "bass")) { int j, n = 0; for (j = 0; j < cur_drum()->len; j++) n += (cur_drum()->s[DR_BASS][j] & 3) != 0; *got = n; }
    else if (!strcmp(what, "mute")) *got = dsp_kit.mute;
    else if (!strcmp(what, "kit")) *got = kits_byte();
    else if (!strcmp(what, "sound")) *got = dsp_kit.kit[lane < NDRUM ? lane : 0];
    else if (!strcmp(what, "dlocks")) { int i, n = 0; for (i = 0; i < NDLOCK; i++) n += cur_drum()->lock[i] != 0u; *got = n; }
    else if (!strcmp(what, "dhitsat")) *got = (int)DS_HITS(cur_drum()->s[lane][dcur]);
    else if (!strcmp(what, "dlock")) *got = ui.dlock;
    else if (!strcmp(what, "dwhen")) *got = dl_when(cur_drum(), lane, dcur);
    else if (!strcmp(what, "drums")) { int i, j, n = 0; for (i = 0; i < NDRUM; i++) for (j = 0; j < cur_drum()->len; j++) n += (cur_drum()->s[i][j] & 3) != 0; *got = n; }
    else if (!strcmp(what, "pat")) *got = dsp_patn;
    else if (!strcmp(what, "pdirty")) *got = ui.pdirty;
    else if (!strcmp(what, "note")) *got = cur_step()->n[0];
    else if (!strcmp(what, "punched")) { int i, n = 0; for (i = 0; i < NLOCK; i++) n += dsp_lock[dsp_patn][i] >> 22 == LOCK_PUNCH + 1; *got = n; }
    else if (!strcmp(what, "begins")) *got = (int)punch_of(dsp_patn, -1, LOCK_PUNCH_AT);
    else if (!strcmp(what, "punches")) *got = (int)punched(-1);
    else if (!strcmp(what, "sounding")) *got = (int)dsp_view.punch;
    else if (!strcmp(what, "punch")) *got = (int)dsp_punch;
    else if (!strcmp(what, "fill")) *got = dsp_fill;
    else if (!strcmp(what, "slide")) *got = cur_step()->slide;
    else if (!strcmp(what, "when")) *got = step_when(cur_step()->play);
    else if (!strcmp(what, "ramp")) *got = cur_pat()->ramp;
    else if (!strcmp(what, "len")) *got = cur_step()->len;
    else if (!strcmp(what, "filled")) { int i, n = 0; for (i = 0; i < dsp_pat[dsp_patn].steps; i++) n += dsp_pat[dsp_patn].s[i].n[0] != 0; *got = n; }
    else if (!strcmp(what, "two")) *got = two.eng1;
    else if (!strcmp(what, "trk")) *got = trk;
    else if (!strcmp(what, "twolocks")) { int i, n = 0; for (i = 0; i < NLOCK; i++) n += dsp_lock2[dsp_patn][i] != 0u; *got = n; }
    else if (!strcmp(what, "twopreset")) *got = two.preset;
    else if (!strcmp(what, "twolevel")) *got = two.level;
    else if (!strcmp(what, "twowaits")) *got = two_waits();
    else if (!strcmp(what, "twoch")) *got = two.ch;
    else if (!strcmp(what, "held")) *got = dsp_held(0);
    else if (!strcmp(what, "twoheld")) *got = dsp_held(1);
    else if (!strcmp(what, "sus")) *got = dsp_held(2);
    else if (!strcmp(what, "tnotes")) *got = (int)dsp_view.tnotes;
    else if (!strcmp(what, "twofilled")) { int i, n = 0; const pat_t *p = &dsp_pat2[dsp_patn]; for (i = 0; i < p->steps; i++) n += p->s[i].n[0] != 0; *got = n; }
    else if (!strcmp(what, "view")) *got = pg.view;
    else if (!strcmp(what, "sub")) *got = pg.sub;
    else if (!strcmp(what, "pages")) *got = pages();
    else if (!strcmp(what, "arp")) *got = (int)set.arp[AR_ON];
    else if (!strcmp(what, "arps")) *got = (int)dsp_view.arps;
    else if (!strcmp(what, "mods")) *got = mods_on();
    else if (!strcmp(what, "grows")) *got = dsp_grown_on_n(trk, clamp(dsp_patn, 0, NPAT - 1)) != 0;
    else if (!strcmp(what, "grow")) *got = cur_grow()[0];
    else if (!strcmp(what, "home")) *got = cur_grow()[1];
    else if (!strcmp(what, "way")) *got = cur_grow()[2];
    else if (!strcmp(what, "mod_from")) *got = dsp_mod[set.eng][clamp(pg.sub - 1, 0, NMOD - 1)].from;
    else if (!strcmp(what, "mod_to")) *got = dsp_mod[set.eng][clamp(pg.sub - 1, 0, NMOD - 1)].to;
    else if (!strcmp(what, "mod_at")) *got = dsp_view.mod[clamp(pg.sub - 1, 0, NMOD - 1)];
    else if (!strcmp(what, "lfo_to")) *got = (int)set.lfo[LF_TO];
    else if (!strcmp(what, "k1")) { float *v; *got = knob_of(0, &v) ? (int)(*v + 0.5f) : -1; }
    else return 0;
    return 1;
}
#endif
