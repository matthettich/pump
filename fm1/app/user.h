/* pump on the FM-1: presets of one's own, and their way to and from a computer. Copyright (c) 2026 wake. Part of app.c.
 *
 * NUSER places in the flash, NUOBJ store objects of UPER each; a preset is an engine, a name and the engine's settings (not
 * the LFO, the arpeggiator or the effects: those are this firmware's own, and pump's plugins and Thunder Plus don't have them).
 * After an engine's own presets the PRESET knob goes through its user presets. set.preset is USER0 + the place then.
 *
 * SysEx over USB, F0 7D 50 4D cmd ... F7. A SOUND is: engine, 16 letters (padded with spaces), how many settings, and each as
 * the 32 bits of its float in five bytes, the lowest seven bits first, in the order of the engine's enum in presets.h.
 * A CHECK is a preset's fingerprint, 16 bits in three bytes, lowest first: it says that it is still the one listed.
 *   01 any             who are you      -> 41 protocol release engines places engine place+1 (0: not one's own) any
 *   02 place [CHECK]   read             -> 42 place SOUND, or 4F 02 why. Place 7F: what is playing now
 *   03 place SOUND     write            -> 43 place why. An empty place; 7E: the first of them; 7F: play it, kept nowhere
 *   04 place CHECK     delete           -> 44 place why
 *   05 from            list             -> 45 from next (0: the end) { place engine 16 letters CHECK } ...
 *   06 what            drums, read      -> 46 what DATA. what: a pattern's steps 0..7, its locks 8..15, the drums' sounds 16 (r29)
 *   07 what DATA       and written      -> 47 what why. (Steps first: they take the locks there away, and locks that come without them, or after the steps have changed, are refused: 5)
 * DATA: bytes, seven at a time: their highest bits in one (the first's lowest), then the lowest seven bits of each. Steps:
 * length, RATE, SWING, 64 a lane from the kick to the bass, the bass's notes. Locks: 96 words (dsp.h), lowest byte first.
 * Sounds: a kit a drum, PUMP, VOLUME, mutes, 16 knobs a drum (DK_), the bass's (bass_set_t), and to read only, TEMPO
 * why: 0 done, 1 no room, 2 not understood, 3 the flash didn't take it, 4 nothing there, 5 another is there */
#pragma once
#define RELEASE 34
#define NUOBJ 2
#define NUSER (UPER * NUOBJ)
#define USER0 128
#define VISITOR 255                      /* set.preset: a sound from the computer, in no place */
#define USER_MAGIC 0x31525355u           /* "USR1" */
_Static_assert(sizeof(users_t) <= PLAT_STORE_MAX, "an object of user presets fits");
enum { WHY_DONE, WHY_FULL, WHY_BAD, WHY_FLASH, WHY_NONE, WHY_OTHER };

static uint16_t user_sum[NUSER];         /* a fingerprint of each, never 0: a place may get another preset, and what meant the old one should know */
static uint16_t user_check(const user_t *u)
{
    const uint8_t *b = (const uint8_t *)u;
    uint32_t h = 2166136261u, i;
    for (i = 0; i < sizeof *u; i++) h = (h ^ b[i]) * 16777619u;
    h ^= h >> 16;
    return (uint16_t)(h & 65535u ? h & 65535u : 1u);
}
static uint8_t user_eng[NUSER];          /* eng1 of every place, so that turning PRESET needn't read the flash */
static char user_now[UNAME + 1];         /* the name of the one playing */

static users_t *user_obj(int o)          /* an object's presets, in pats: good until something else uses it */
{
    int i;
    char *c = (char *)&pats.u;
    if (plat_store_load(OBJ_USER + o, &pats.u, sizeof(users_t)) != (int)sizeof(users_t) || pats.u.magic != USER_MAGIC)
        for (i = 0; i < (int)sizeof(users_t); i++) c[i] = 0;
    pats.u.magic = USER_MAGIC;
    for (i = 0; i < UPER; i++) {
        user_t *u = &pats.u.u[i];
        if (u->eng1 > NENG) u->eng1 = 0;
        u->name[UNAME] = 0;
    }
    return &pats.u;
}
static void user_scan(void)
{
    int o, i;
    for (o = 0; o < NUOBJ; o++) { users_t *x = user_obj(o); for (i = 0; i < UPER; i++) { user_eng[o * UPER + i] = x->u[i].eng1; user_sum[o * UPER + i] = user_check(&x->u[i]); } }
}
static void sounds_back(int place);
static int user_put(int n, const user_t *u)     /* a place's new preset (0: none): why */
{
    users_t *x;
    static const user_t NONE;
    if (n < 0 || n >= NUSER) return WHY_BAD;
    x = user_obj(n / UPER);
    x->u[n % UPER] = u ? *u : NONE;
    if (plat_store_save(OBJ_USER + n / UPER, x, sizeof *x) != 0) return WHY_FLASH;
    user_eng[n] = u ? u->eng1 : 0;
    user_sum[n] = u ? user_check(u) : 0;
    sounds_back(n);
    return WHY_DONE;
}
static int user_free(void) { int i; for (i = 0; i < NUSER && user_eng[i]; i++) { } return i < NUSER ? i : -1; }
static int user_next(int e, int n, int d)       /* the engine's next preset of its own from place n on, or back; -1 none */
{
    for (n += d; n >= 0 && n < NUSER; n += d) if (user_eng[n] == e + 1) return n;
    return -1;
}
static float user_value(int e, int i, uint16_t x) { return lock_value((uint32_t)(LOCK_ENG(e, i) + 1) << 22 | x); }
static void user_from(user_t *u, int e, const char *name, const float *v)
{
    int i;
    for (i = 0; i < (int)sizeof *u; i++) ((char *)u)[i] = 0;
    u->eng1 = (uint8_t)(e + 1);
    for (i = 0; i < UNAME && name[i]; i++) u->name[i] = name[i];
    while (i > 0 && u->name[i - 1] == ' ') u->name[--i] = 0;
    for (i = 0; i < NPS[e]; i++) u->v[i] = (uint16_t)(lock_word(LOCK_ENG(e, i), 0, v[i]) & 65535u);
}
static int own(int preset) { return preset >= USER0 && preset < USER0 + NUSER && user_eng[preset - USER0]; }
static int pat_check(int preset) { return own(preset) ? user_sum[preset - USER0] & 255 : 0; }       /* what a pattern remembers of it */
static const char *preset_name(void) { return set.preset >= USER0 ? user_now : PRE[set.eng][set.preset].name; }

static void user_play(int e, int preset, const char *name, const float *v);
