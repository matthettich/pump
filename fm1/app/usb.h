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
/* ---- the drums: their bytes, on their way in pats */
#define DX_STEPS (3 + (NLANE + 1) * NSTEP)
#define DX_LOCKS (4 * NDLOCK)
#define DX_KIT (NDRUM + 3 + NDRUM * DK_NP + 8)
static int dx_size(int what) { return what < NPAT ? DX_STEPS : what < 2 * NPAT ? DX_LOCKS : what == 2 * NPAT ? DX_KIT : -1; }
static uint8_t *dx_bass(int i) { uint8_t *const B[6] = {&dsp_bass.pitch, &dsp_bass.drive, &dsp_bass.hold, &dsp_bass.punch, &dsp_bass.fall, 0}; return B[i]; }
static void dx_read(int what)
{
    uint8_t *b = (uint8_t *)&pats;
    int i, k, n = dx_size(what);
    if (what < NPAT) {
        const drum_pat_t *p = &dsp_drum[what];
        *b++ = p->len; *b++ = dsp_pat[what].rate; *b++ = dsp_pat[what].swing;
        for (k = 0; k < NLANE; k++) for (i = 0; i < NSTEP; i++) *b++ = p->s[k][i];
        for (i = 0; i < NSTEP; i++) *b++ = p->note[i];
    } else if (what < 2 * NPAT) for (i = 0; i < NDLOCK; i++) { uint32_t w = dsp_drum[what - NPAT].lock[i]; for (k = 0; k < 4; k++) *b++ = (uint8_t)(w >> (8 * k)); }
    else {
        for (k = 0; k < NDRUM; k++) *b++ = dsp_kit.kit[k];
        *b++ = dsp_kit.pump; *b++ = dsp_kit.level; *b++ = dsp_kit.mute;
        for (k = 0; k < NDRUM; k++) for (i = 0; i < DK_NP; i++) *b++ = (uint8_t)dsp_kit.knob[k][i];
        for (i = 0; i < 5; i++) *b++ = *dx_bass(i);
        *b++ = (uint8_t)dsp_bass.decay; *b++ = (uint8_t)dsp_bass.level; *b++ = (uint8_t)set.arp[AR_TEMPO];
    }
    for (b = (uint8_t *)&pats, i = 0; i < n; i += 7) {
        int m = n - i < 7 ? n - i : 7, hi = 0;
        for (k = 0; k < m; k++) hi |= b[i + k] >> 7 << k;
        sx_byte(hi);
        for (k = 0; k < m; k++) sx_byte(b[i + k]);
    }
}
static int dx_pat = -1;                  /* the beat whose steps came last, */
static uint32_t dx_sum;                  /* and they: its locks are for these alone */
static int dx_write(int what, const uint8_t *q, uint32_t n)
{
    static const uint8_t LO[5] = {BASS_LO, 0, 0, 0, 0}, HI[5] = {BASS_HI, 100, 64, 100, 100};
    uint8_t *b = (uint8_t *)&pats;
    int i, k, m = dx_size(what);
    if (m < 0 || n != (uint32_t)(m + (m + 6) / 7)) return WHY_BAD;
    for (i = 0; i < m; i++) b[i] = (uint8_t)(q[i / 7 * 8 + 1 + i % 7] | (q[i / 7 * 8] >> i % 7 & 1) << 7);
    if (what < NPAT) {
        drum_pat_t *p = &dsp_drum[what];
        pat_t *y = &dsp_pat[what];
        int notes = 0;
        if (b[0] < 1 || b[0] > NSTEP || b[1] > 5 || b[2] > 60) return WHY_BAD;
        if (what == dsp_patn) dkeep();
        drum_clear(p, 0, NLANE);
        for (i = 0; i < y->steps; i++) notes += y->s[i].n[0] != 0;
        if (!notes) { y->rate = b[1]; y->swing = b[2]; }         /* (the notes' too: not where there are some) */
        p->len = b[0];
        for (k = 0; k < NLANE; k++) for (i = 0; i < NSTEP; i++) p->s[k][i] = b[3 + k * NSTEP + i];
        for (i = 0; i < NSTEP; i++) { int v = b[3 + NLANE * NSTEP + i]; p->note[i] = (uint8_t)(v >= BASS_LO && v <= BASS_HI ? v : 0); }
        dcur = 0; if (bpat == what) { bkey = -1; bgone = 0; }      /* (a key held on the old one's step; on another beat's, it finishes as it would) */
        dx_pat = what; dx_sum = drum_sum(p);
    } else if (what < 2 * NPAT && (what - NPAT != dx_pat || drum_sum(&dsp_drum[dx_pat]) != dx_sum)) return WHY_OTHER;
    else if (what < 2 * NPAT) for (i = 0; i < NDLOCK; i++) {
        uint32_t w = (uint32_t)b[4 * i] | (uint32_t)b[4 * i + 1] << 8 | (uint32_t)b[4 * i + 2] << 16 | (uint32_t)b[4 * i + 3] << 24;
        dsp_drum[what - NPAT].lock[i] = dl_ok(w) ? w : 0u;
    } else {
        for (k = 0; k < NDRUM; k++) dsp_kit.kit[k] = (uint8_t)clamp(b[k], 0, NKIT - 1);
        b += NDRUM; dsp_kit.pump = (uint8_t)clamp(b[0], 0, 100); dsp_kit.level = (uint8_t)clamp(b[1], 0, 100); dsp_kit.mute = b[2] & 31u; b += 3;
        for (k = 0; k < NDRUM; k++) for (i = 0; i < DK_NP; i++) dsp_kit.knob[k][i] = (int8_t)clamp((int8_t)*b++, -100, 100);
        for (i = 0; i < 5; i++) *dx_bass(i) = (uint8_t)clamp(*b++, LO[i], HI[i]);
        dsp_bass.decay = (int8_t)clamp((int8_t)b[0], -100, 100); dsp_bass.level = (int8_t)clamp((int8_t)b[1], -100, 100);
    }
    ui.pdirty = 1; ui.bar = 1;
    if (ui.one && ui.dlock && what < 2 * NPAT && what % NPAT == (int)(ui.one_at >> 16 & 15u)) ui.one = 2;       /* (HOME went down on that beat, for the old one's locks, whichever the song is at now: letting it go leaves these) */
    if (what < NPAT || what == 2 * NPAT) { char t[12] = "BEAT "; num(t, what + 1); app_say("FROM USB", what < NPAT ? t : "DRUM SOUNDS"); }
    return WHY_DONE;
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
    if (cmd == 6 && n == 5u && dx_size(at) > 0) { sx_begin(0x46); sx_byte(at); dx_read(at); sx_end(); return 1; }
    if (cmd == 7 && n > 5u) { why = dx_write(at, p + 5, n - 5u); sx_begin(0x47); sx_byte(at); sx_byte(why); sx_end(); return 1; }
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
