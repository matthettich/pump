/* pump on the FM-1: presets over USB, SysEx (user.h has the protocol). Copyright (c) 2026 wake. Part of app.c. */
#pragma once
/* ---- the computer */
static uint8_t sx[16 + UPER * (5 + UNAME)];     /* an answer, made here */
static uint32_t sxn;
static void sx_begin(int cmd) { sx[0] = 0xF0; sx[1] = 0x7D; sx[2] = 0x50; sx[3] = 0x4D; sx[4] = (uint8_t)cmd; sxn = 5; }
static void sx_byte(int b) { if (sxn < sizeof sx - 1u) sx[sxn++] = (uint8_t)(b & 127); }
static void sx_name(const char *s) { int i, n = 0; while (n < UNAME && s[n]) n++; for (i = 0; i < UNAME; i++) sx_byte(i < n ? s[i] : ' '); }
static void sx_end(void) { sx[sxn++] = 0xF7; plat_sysex_send(sx, sxn); }
static void sx_sound(int e, const char *name, const float *v)
{
    int i, k;
    sx_byte(e); sx_name(name); sx_byte(NPS[e]);
    for (i = 0; i < NPS[e]; i++) { union { float f; uint32_t u; } x; x.f = v[i]; for (k = 0; k < 5; k++) sx_byte((int)(x.u >> (7 * k) & 127u)); }
}
static int sx_read(const uint8_t *p, uint32_t n, int *eng, char *name, float *v)        /* a SOUND, every setting put in its range: 0 not one */
{
    int e, i, k, np;
    if (n < 2u + UNAME) return 0;
    e = p[0]; np = p[1 + UNAME];
    if (e >= NENG || np != NPS[e] || n != 2u + UNAME + 5u * (uint32_t)np) return 0;
    for (i = 0; i < UNAME; i++) {
        int c = p[1 + i];
        name[i] = (char)(c >= 'a' && c <= 'z' ? c - 32 : c < 32 || c > 126 ? ' ' : c);
    }
    name[UNAME] = 0;
    for (i = 0; i < np; i++) {
        const pspec_t *s = &SPEC[e][i];
        union { float f; uint32_t u; } x;
        x.u = 0;
        for (k = 0; k < 5; k++) x.u |= (uint32_t)(p[2 + UNAME + 5 * i + k] & 127) << (7 * k);
        if (!(x.f >= s->lo)) x.f = x.f < s->lo ? s->lo : PRE[e][0].v[i];                 /* (no number at all: the first preset's) */
        if (x.f > s->hi) x.f = s->hi;
        if (e == ENG_ZIP && i == ZI_SOURCE && x.f < 1.0f) x.f = 1.0f;                       /* (its own sound, 0, is the plugin's) */
        v[i] = s->isint ? (float)(int32_t)(x.f + (x.f < 0.0f ? -0.5f : 0.5f)) : x.f;
    }
    return 1;
}
int app_sysex(const uint8_t *p, uint32_t n)
{
    static float v[MAXP];
    static char name[UNAME + 1];
    static user_t u;
    int cmd, at, e, i, why, check = -1;
    if (n < 4u || p[0] != 0x7Du || p[1] != 0x50u || p[2] != 0x4Du) return 0;
    cmd = p[3]; at = n > 4u ? p[4] : 0;
    if (n == 8u) check = p[5] | p[6] << 7 | (p[7] & 3) << 14;
    if (cmd < 1 || cmd > 5 || n < 5u || (cmd == 2 && n != 5u && n != 8u) || (cmd == 5 && n != 5u) || (cmd == 4 && n != 8u)) {      /* (a frame cut short must not act on place 0) */
        sx_begin(0x4F); sx_byte(cmd); sx_byte(WHY_BAD); sx_end();
        return 1;
    }
    if (cmd == 1) {
        sx_begin(0x41);
        sx_byte(2); sx_byte(RELEASE); sx_byte(NENG); sx_byte(NUSER); sx_byte(set.eng); sx_byte(own(set.preset) ? set.preset - USER0 + 1 : 0); sx_byte(at);
        sx_end();
    } else if (cmd == 2) {
        if (at == 127) { sx_begin(0x42); sx_byte(at); sx_sound(set.eng, preset_name(), set.v); sx_end(); }
        else if (at < NUSER && user_eng[at] && check >= 0 && user_sum[at] != check) { sx_begin(0x4F); sx_byte(cmd); sx_byte(WHY_OTHER); sx_end(); }
        else if (at < NUSER && user_eng[at]) {
            u = user_obj(at / UPER)->u[at % UPER];
            e = u.eng1 - 1;
            if (e < 0) return 1;
            for (i = 0; i < NPS[e]; i++) v[i] = user_value(e, i, u.v[i]);
            sx_begin(0x42); sx_byte(at); sx_sound(e, u.name, v); sx_end();
        } else { sx_begin(0x4F); sx_byte(cmd); sx_byte(WHY_NONE); sx_end(); }
    } else if (cmd == 3) {
        why = n > 5u && sx_read(p + 5, n - 5u, &e, name, v) ? WHY_DONE : WHY_BAD;
        if (why == WHY_DONE) e = p[5];
        if (why == WHY_DONE && at == 126 && (at = user_free()) < 0) { why = WHY_FULL; at = 126; }
        if (why == WHY_DONE && at < NUSER && user_eng[at]) why = WHY_OTHER;       /* (nobody's preset is written over from outside: delete it first) */
        if (why == WHY_DONE && at == 127) {
            user_play(e, VISITOR, name, v);
            app_say("FROM USB", name);
        } else if (why == WHY_DONE) {
            user_from(&u, e, name, v);
            why = user_put(at, &u);
            app_say(why == WHY_DONE ? "STORED" : "NOT STORED", name);
        }
        sx_begin(0x43); sx_byte(at); sx_byte(why); sx_end();
    } else if (cmd == 4) {
        why = at >= NUSER ? WHY_BAD : !user_eng[at] ? WHY_NONE : user_sum[at] != check ? WHY_OTHER : user_put(at, 0);
        if (why == WHY_DONE && set.preset == USER0 + at) { set.preset = 0; dirty = 1; ui.bar = 1; }      /* (the sound stays) */
        sx_begin(0x44); sx_byte(at); sx_byte(why); sx_end();
    } else if (cmd == 5) {
        int o = at / UPER;
        sx_begin(0x45); sx_byte(at); sx_byte(o + 1 < NUOBJ ? (o + 1) * UPER : 0);
        if (o < NUOBJ) { const users_t *x = user_obj(o); for (i = at % UPER; i < UPER; i++) if (x->u[i].eng1) { sx_byte(o * UPER + i); sx_byte(x->u[i].eng1 - 1); sx_name(x->u[i].name); sx_byte(user_sum[o * UPER + i]); sx_byte(user_sum[o * UPER + i] >> 7); sx_byte(user_sum[o * UPER + i] >> 14); } }
        sx_end();
    }
    return 1;
}
