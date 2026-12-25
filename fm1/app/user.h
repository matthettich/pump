/* pump on the FM-1: presets of one's own, and their way to and from a computer. Copyright (c) 2026 wake. Part of app.c.
 *
 * NUSER places in the flash, NUOBJ store objects of UPER each; a preset is an engine, a name and the engine's settings (not
 * the LFO, the arpeggiator or the effects: those are this firmware's own, and pump's plugins and Thunder Plus don't have them).
 * After an engine's own presets the PRESET knob goes through its user presets. set.preset is USER0 + the place then.
 *
 * SysEx over USB, F0 7D 50 4D cmd ... F7. A SOUND is: engine, 16 letters (padded with spaces), how many settings, and each as
 * the 32 bits of its float in five bytes, the lowest seven bits first, in the order of the engine's enum in presets.h.
 *   01                 who are you      -> 41 protocol release engines places engine place+1 (0: not one's own)
 *   02 place           read             -> 42 place SOUND, or 4F 02 why. Place 7F: what is playing now
 *   03 place SOUND     write            -> 43 place why. Place 7E: the first free one; 7F: play it, kept nowhere
 *   04 place           delete           -> 44 place why
 *   05 from            list             -> 45 from next (0: the end) { place engine 16 letters } ...
 * why: 0 done, 1 no room, 2 not understood, 3 the flash didn't take it, 4 nothing there */
#pragma once
#define RELEASE 12
#define NUOBJ 2
#define NUSER (UPER * NUOBJ)
#define USER0 128
#define VISITOR 255                      /* set.preset: a sound from the computer, in no place */
#define USER_MAGIC 0x31525355u           /* "USR1" */
_Static_assert(sizeof(users_t) <= PLAT_STORE_MAX, "an object of user presets fits");
enum { WHY_DONE, WHY_FULL, WHY_BAD, WHY_FLASH, WHY_NONE };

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
    for (o = 0; o < NUOBJ; o++) { users_t *x = user_obj(o); for (i = 0; i < UPER; i++) user_eng[o * UPER + i] = x->u[i].eng1; }
}
static int user_put(int n, const user_t *u)     /* a place's new preset (0: none): why */
{
    users_t *x;
    static const user_t NONE;
    if (n < 0 || n >= NUSER) return WHY_BAD;
    x = user_obj(n / UPER);
    x->u[n % UPER] = u ? *u : NONE;
    if (plat_store_save(OBJ_USER + n / UPER, x, sizeof *x) != 0) return WHY_FLASH;
    user_eng[n] = u ? u->eng1 : 0;
    return WHY_DONE;
}
static int user_free(void) { int i; for (i = 0; i < NUSER && user_eng[i]; i++) { } return i < NUSER ? i : -1; }
static int user_next(int e, int n, int d)       /* the engine's next preset of its own from place n on, or back; -1 none */
{
    for (n += d; n >= 0 && n < NUSER; n += d) if (user_eng[n] == e + 1) return n;
    return -1;
}
static float user_value(int e, int i, uint16_t x) { return lock_value((uint32_t)(e * MAXP + i + 1) << 22 | x); }
static void user_from(user_t *u, int e, const char *name, const float *v)
{
    int i;
    for (i = 0; i < (int)sizeof *u; i++) ((char *)u)[i] = 0;
    u->eng1 = (uint8_t)(e + 1);
    for (i = 0; i < UNAME && name[i]; i++) u->name[i] = name[i];
    while (i > 0 && u->name[i - 1] == ' ') u->name[--i] = 0;
    for (i = 0; i < NPS[e]; i++) u->v[i] = (uint16_t)(lock_word(e * MAXP + i, 0, v[i]) & 65535u);
}
static const char *preset_name(void) { return set.preset >= USER0 ? user_now : PRE[set.eng][set.preset].name; }

static void user_play(int e, int preset, const char *name, const float *v);
