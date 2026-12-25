/* pump on the FM-1: ORBIT, MODAL, WOB, ZIP and COIL, their controls and their pictures. Copyright (c) 2026 wake.
 *
 *   PRESET    every preset of every engine, one list: the engine changes as you pass from one to the next
 *   ALGO      the next engine
 *   SELECT    the page of four settings on K1..K4 (ENV: straight to the envelope page and back)
 *   OCT- OCT+ octave          SAVE  keep this sound for the next power-on          HOME  the preset as it was
 * Part of fm1-base's unity build: gfx.c and announce.c are in scope. dsp.c is a unit of its own. */
#include "dsp.h"
#include "fastmath.h"

static const char *const ENG_NAME[NENG] = {"ORBIT", "MODAL", "WOB", "ZIP", "COIL"};
static const pspec_t *const SPEC[NENG] = {OR_SPEC, MO_SPEC, WO_SPEC, ZI_SPEC, CO_SPEC};
static const preset_t *const PRE[NENG] = {OR_PRESET, MO_PRESET, WO_PRESET, ZI_PRESET, CO_PRESET};
static const int NPRE[NENG] = {OR_NPRESET, MO_NPRESET, WO_NPRESET, ZI_NPRESET, CO_NPRESET};
#define NPAGE 4
static const char *const PAGE_NAME[NENG][NPAGE] = {
    {"MAIN", "SHAPE", "MOTION", "ENVELOPE"}, {"MAIN", "OBJECT", "EXCITER", "OUT"}, {"MAIN", "SPECTRUM", "WOBBLE", "ENVELOPE"},
    {"MAIN", "FRAME", "LOOP", "ENVELOPE"}, {"MAIN", "SPRING", "KICK", "RING"}};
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
     {CO_EXCITE, CO_VELOCITY, CO_WIDTH, CO_VOLUME}, {CO_DECAY, CO_RELEASE, CO_OCTAVE, CO_VOICES}}};

#define SET_MAGIC 0x504D5031u            /* "PMP1" */
typedef struct {
    uint32_t magic;
    int8_t octave;
    uint8_t eng, preset, page;
    float v[MAXP];                       /* the sound itself, so a tweaked preset is kept */
} settings_t;
static settings_t set;
static uint8_t dirty;
static int knob(int k)                   /* the setting K1..K4 turns now */
{
    int i = PAGE[set.eng][set.page][k];
    if (set.eng == ENG_ZIP && i == ZI_REFRESH_HOPS && set.v[ZI_REFRESH] >= 1.5f) i = ZI_REFRESH_NOTE;   /* SYNC counts in notes */
    return i;
}

/* ---------------------------------------------------------------- audio --- */
static void midi_in(void)
{
    static uint32_t clocks, t0;
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = (pkt >> 8) & 0xFFu;
        if (st == 0xF8u) {                   /* MIDI clock: the tempo over each 24 (a quarter note) */
            if (clocks++ % 24u == 0u) {
                uint32_t t = plat_ms(), d = t - t0;
                if (clocks > 1u && d >= 200u && d <= 3000u)
                    dsp_bpm(60000.0f / (float)d);
                t0 = t;
            }
        } else if (st == 0xFAu) {
            clocks = 0;
        } else if (st < 0xF0u) {
            dsp_midi(st, (pkt >> 16) & 0x7Fu, (pkt >> 24) & 0x7Fu);
        }
    }
}
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    static float l[APP_BLOCK], r[APP_BLOCK], g;
    float to = (float)master_q12 * (8388607.0f / 4096.0f);
    uint32_t i;
    midi_in();
    dsp_render(l, r, (int)n);
    for (i = 0; i < n; i++) {
        g += (to - g) * 0.004f;
        lr[2 * i] = (int32_t)(l[i] * g);
        lr[2 * i + 1] = (int32_t)(r[i] * g);
    }
}
void app_panic(void) { dsp_panic(); }

/* ------------------------------------------------------------- settings --- */
static void load_preset(int e, int p)
{
    int i;
    set.eng = (uint8_t)e;
    set.preset = (uint8_t)p;
    for (i = 0; i < MAXP; i++)
        set.v[i] = PRE[e][p].v[i];
    dsp_set(e, set.v, 1);
}
void app_init(void)
{
    static const int NP[NENG] = {OR_NP, MO_NP, WO_NP, ZI_NP, CO_NP};
    int ok, i;
    dsp_init();
    ok = plat_store_load(OBJ_SETTINGS, &set, sizeof set) == (int)sizeof set && set.magic == SET_MAGIC && set.eng < NENG
         && set.preset < NPRE[set.eng] && set.page < NPAGE && set.octave >= -3 && set.octave <= 3;
    for (i = 0; ok && i < NP[set.eng]; i++)      /* (written so that a NaN fails) */
        if (!(set.v[i] >= SPEC[set.eng][i].lo && set.v[i] <= SPEC[set.eng][i].hi))
            ok = 0;
    if (ok) {
        dsp_set(set.eng, set.v, 1);
        return;
    }
    set.magic = SET_MAGIC;
    set.octave = 0;
    set.page = 0;
    load_preset(ENG_ORBIT, 0);
}

/* ------------------------------------------------------------------- UI --- */
static struct {
    char msg[2][24];
    uint32_t msg_until, keys, btn, view_t, turned[4], cap_t;
    int8_t down[NKEYS];                  /* the note each held key plays (an octave change must not strand it), -1 none */
    uint8_t bar, back;                   /* bar: draw the header, knobs and footer; back: the page ENV came from */
    float spin, glow;                    /* ORBIT's turn, and how lit its path is */
    int cap, last_pct;
    uint32_t late0, late;
} ui;

static void cat(char *d, const char *s) { while (*d) d++; while (*s) *d++ = *s++; *d = 0; }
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

static float to_norm(const pspec_t *s, float v)
{
    float n = (v - s->lo) / (s->hi - s->lo);
    if (s->scale == 1) return fm_log2f(v / s->lo) / fm_log2f(s->hi / s->lo);
    if (s->scale == 2) return fm_powf(n, 1.0f / s->skew);
    return n;
}
static float from_norm(const pspec_t *s, float n)
{
    float v;
    n = fm_clampf(n, 0.0f, 1.0f);
    if (s->scale == 1) v = s->lo * fm_exp2f(n * fm_log2f(s->hi / s->lo));
    else v = s->lo + (s->hi - s->lo) * (s->scale == 2 ? fm_powf(n, s->skew) : n);
    return fm_clampf(v, s->lo, s->hi);
}
static void value_text(const pspec_t *s, float v, char *b)
{
    b[0] = 0;
    if (s->ch) cat(b, s->ch[(int)(v - s->lo + 0.5f)]);
    else if (s->isint) num(b, (int32_t)(v + (v < 0.0f ? -0.5f : 0.5f)));
    else if (s->unit == 1) { num(b, (int32_t)(v + (v < 0.0f ? -0.5f : 0.5f))); cat(b, "%"); }
    else if (s->unit == 3 && v >= 1000.0f) { num1(b, v * 0.001f); cat(b, "S"); }
    else if (s->unit == 3) { num(b, (int32_t)(v + 0.5f)); cat(b, "MS"); }
    else if (s->unit == 2 && v >= 1000.0f) { num1(b, v * 0.001f); cat(b, "K"); }
    else if (s->unit == 2 && v >= 100.0f) num(b, (int32_t)(v + 0.5f));
    else { num1(b, v); if (s->unit == 4) cat(b, "S"); }
}

static void turn_k(int k, int32_t e)
{
    int i = knob(k);
    const pspec_t *s = &SPEC[set.eng][i];
    if (s->isint && s->scale == 1) {                 /* a long range of whole numbers: by a thirtieth, a sample at the least */
        int32_t v = (int32_t)set.v[i], d = v / 32 + 1;
        set.v[i] = fm_clampf((float)(v + e * d), s->lo, (float)ZIP_LOOP);
    } else if (s->isint) set.v[i] = fm_clampf(set.v[i] + (float)e, s->lo, s->hi);
    else set.v[i] = from_norm(s, to_norm(s, set.v[i]) + 0.01f * (float)e);
    if (set.eng == ENG_ZIP && i == ZI_SOURCE && set.v[i] < 1.0f)     /* (no files here) */
        set.v[i] = 1.0f;
    if (set.eng == ENG_WOB && i == WO_WOB_RATE)      /* turning the rate frees the wobble from the tempo */
        set.v[WO_WOB_SYNC] = 0.0f;
    ui.turned[k] = plat_ms();
    ui.bar = dirty = 1;
    dsp_set(set.eng, set.v, 0);
}
static void step_preset(int32_t d)
{
    int e = set.eng, p = set.preset;
    for (; d > 0; d--) if (++p >= NPRE[e]) { e = (e + 1) % NENG; p = 0; }
    for (; d < 0; d++) if (--p < 0) { e = (e + NENG - 1) % NENG; p = NPRE[e] - 1; }
    load_preset(e, p);
    dirty = 1;
    app_say(ENG_NAME[e], PRE[e][p].name);
}
static void step_engine(int32_t d)
{
    int e = (set.eng + (d > 0 ? 1 : NENG - 1)) % NENG;
    load_preset(e, 0);
    dirty = 1;
    app_say("ENGINE", ENG_NAME[e]);
}
static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k, hit;
    int32_t e;
    touch_poll();
    keys = touch_keys();
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        if ((keys & bit) && !(ui.keys & bit)) {
            int32_t note = 53 + (int32_t)k + 12 * set.octave;
            uint32_t v = touch_vel(k);
            if (v < 1u) v = 1u;
            ui.down[k] = (int8_t)note;
            dsp_key(note, (int)v);
            plat_midi_send(0x09u | 0x90u << 8 | (uint32_t)note << 16 | v << 24, TO_USB);
        } else if (!(keys & bit) && (ui.keys & bit) && ui.down[k] >= 0) {
            dsp_key(ui.down[k], 0);
            plat_midi_send(0x08u | 0x80u << 8 | (uint32_t)ui.down[k] << 16, TO_USB);
            ui.down[k] = -1;
        }
    }
    hit = btn & ~ui.btn;
    if (hit >> B_OCTDN & 1u || hit >> B_OCTUP & 1u) {
        char t[6] = "";
        set.octave = (int8_t)clamp(set.octave + (hit >> B_OCTUP & 1u ? 1 : -1), -3, 3);
        dirty = 1;
        num(t, set.octave);
        app_say("OCTAVE", t);
    }
    if (hit >> B_ENV & 1u) {
        if (set.page == 3) set.page = ui.back;
        else { ui.back = set.page; set.page = 3; }
        ui.bar = 1;
    }
    if (hit >> B_HOME & 1u) {
        load_preset(set.eng, set.preset);
        dirty = 1;                       /* what is saved may be another */
        app_say("PRESET", "RELOADED");
    }
    if (hit >> B_SAVE & 1u) {
        int ok = plat_store_save(OBJ_SETTINGS, &set, sizeof set) == 0;
        if (ok) dirty = 0;
        app_say(ok ? "SAVED" : "SAVE FAILED", "");
    }
    if ((e = plat_enc(EN_PRESET)) != 0) step_preset(e);
    if ((e = plat_enc(EN_ALGO)) != 0) step_engine(e);
    if ((e = plat_enc(EN_SELECT)) != 0) { set.page = (uint8_t)clamp(set.page + (e > 0 ? 1 : -1), 0, NPAGE - 1); ui.bar = 1; }
    for (k = 0; k < 4u; k++)
        if ((e = plat_enc(EN_K1 + (int)k)) != 0) turn_k((int)k, e);
    ui.keys = keys;
    ui.btn = btn;
    plat_glow(1);
    plat_leds(btn | (dirty ? 1u << B_SAVE : 0u) | (set.page == 3 ? 1u << B_ENV : 0u), keys);
}
void app_input_only(void) { input(); }

/* ---- drawing: colours add on the black, so the paths glow where they cross */
static const uint8_t HUE[NENG + 1 + COIL_VOICES][3] = {{0xBE, 0x8C, 0xFF}, {0xFF, 0xC1, 0x5E}, {0xA3, 0x6B, 0xFF}, {0xF2, 0xFF, 0x3D}, {0x4D, 0xE8, 0xD0},
    {0xFF, 0x3D, 0xA8}, {0x4D, 0xE8, 0xD0}, {0xFF, 0x8A, 0x4A}, {0x9B, 0x8C, 0xFF}, {0xE8, 0xF0, 0x5A}};
enum { H_LOOP = NENG, H_SPRING };        /* past the engines' own: ZIP's loop, COIL's four springs */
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
static void view_orbit(float dt)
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
static void view_modal(float dt)
{
    /* the object: its first modes as a string of light, moving slower than they sound; below, every mode as it rings */
    static float ph[8];
    int m, i, k;
    int32_t py = 0;
    float amp[8];
    for (m = 0; m < 8; m++) {
        ph[m] += dt * (2.2f + 2.6f * (float)m);
        if (ph[m] > FM_TWO_PI) ph[m] -= FM_TWO_PI;
        amp[m] = fm_minf(1.0f, fm_sqrtf(dsp_view.mlev[m]) * 1.1f) * fm_sinf(ph[m]) * (m ? 0.55f : 1.0f);
    }
    for (k = 2; k >= 0; k--) {
        for (i = 0; i <= 54; i++) {
            float y = 0.0f, u = (float)i / 54.0f;
            int32_t yy;
            for (m = 0; m < 8; m++)
                if (amp[m] > 0.004f || amp[m] < -0.004f) y += amp[m] * fm_sin_turns(0.5f * u * (float)(m + 1));
            yy = 46 - (int32_t)(fm_clampf(y, -1.3f, 1.3f) * 30.0f * (1.0f - 0.38f * (float)k));
            if (i) add_line(12 + (i - 1) * 4, py, 12 + i * 4, yy, shade(1, k ? 0.30f / (float)k : 0.95f, 0.0f), k == 0);
            py = yy;
        }
    }
    cv_rect(12, 136, 216, 1, C_LINE);
    for (m = 0; m < 48; m++) {
        float lv = dsp_view.mlev[m], r = dsp_view.mrat[m], h;
        int32_t x, hh;
        if (r <= 0.0f) continue;
        x = 22 + (int32_t)(fm_clampf(fm_log2f(r), -1.0f, 7.0f) * 26.0f);
        h = lv > 1e-5f ? 1.0f + fm_log2f(lv) * (1.0f / 14.0f) : 0.0f;      /* 84 dB tall */
        hh = (int32_t)(fm_clampf(h, 0.0f, 1.0f) * 48.0f);
        cv_rect(x, 136 - hh, 2, hh, shade(1, 0.35f + 0.65f * h, 0.0f));
        if (hh > 1) cv_rect(x, 135 - hh, 2, 2, C_WHITE);
    }
}
static void view_wob(float dt)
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
static void view_zip(float dt)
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
static void view_coil(float dt)
{
    /* the tank: a spring a voice, each its colour. A kick runs up and down it (its fast ripples ahead of the slow ones, as in the
     * loop) and dies with the sound; HARMONIC draws the wire out straight: a string */
    static float t[COIL_VOICES], amp[COIL_VOICES], lit[COIL_VOICES];
    static uint32_t seen[COIL_VOICES];
    float h = set.v[CO_HARMONIC] * 0.01f, turns = 17.0f + 0.05f * set.v[CO_TENSION], fat = 11.0f * (1.0f - 0.86f * h);
    int v, i, m, any = 0, n = (int)fm_minf(set.v[CO_VOICES], (float)COIL_VOICES);
    for (v = 0; v < COIL_VOICES; v++) any |= dsp_view.chit[v] != 0u;
    for (v = 0; v < n; v++) {
        int32_t px = 0, py = 0, cy = 72 + (2 * v - n + 1) * 17;
        float a[5], lv = dsp_view.clev[v], up;
        if (seen[v] != dsp_view.chit[v]) { seen[v] = dsp_view.chit[v]; t[v] = 0.0f; amp[v] = 1.0f; lit[v] = 1.0f; }
        t[v] += dt;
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
            y = cy - (int32_t)(end * fat * s * (1.0f - 0.25f * fm_fabsf(d)) + 6.0f * d);
            if (i) add_line(px, py, x, y, shade(H_SPRING + v, lit[v] * (c > 0.0f ? 0.95f : 0.45f), 0.55f * fm_minf(1.0f, fm_fabsf(d)) * amp[v]), 0);    /* the far side of each turn is dimmer */
            px = x; py = y;
        }
    }
    if (!any) cv_text((VW - text_w(&FONT_XS, "PLAY A NOTE")) / 2, 2, &FONT_XS, "PLAY A NOTE", C_GRAY);
}
static void draw_view(uint32_t now)
{
    float dt = fm_minf(0.2f, (float)(now - ui.view_t) * 0.001f);
    ui.view_t = now;
    cv_begin(VW, VH, C_BLACK);
    if (dsp_view.eng == set.eng) {
        if (set.eng == ENG_ORBIT) view_orbit(dt);
        else if (set.eng == ENG_MODAL) view_modal(dt);
        else if (set.eng == ENG_WOB) view_wob(dt);
        else if (set.eng == ENG_ZIP) view_zip(dt);
        else view_coil(dt);
    }
    cv_blit(0, VY);
}
static void draw_bars(uint32_t now)
{
    int k, x;
    char t[24];
    uint16_t hue = shade(set.eng, 1.0f, 0.15f);
    cv_begin(240, 28, C_BLACK);
    x = cv_text(8, 6, &FONT_B, ENG_NAME[set.eng], hue);
    (void)x;
    cv_text(232 - text_w(&FONT_XS, PRE[set.eng][set.preset].name), 8, &FONT_XS, PRE[set.eng][set.preset].name, C_WHITE);
    cv_blit(0, 0);
    cv_begin(240, 68, C_BLACK);
    for (k = 0; k < 4; k++) {
        int i = knob(k), hot = ui.turned[k] && now - ui.turned[k] < 700u;
        const pspec_t *s = &SPEC[set.eng][i];
        int32_t cx = 4 + k * 59, w;
        float n = to_norm(s, set.v[i]);
        if (set.eng == ENG_WOB && i == WO_WOB_RATE && set.v[WO_WOB_SYNC] >= 0.5f) {
            t[0] = 0;
            cat(t, WO_SPEC[WO_WOB_DIV].ch[(int)set.v[WO_WOB_DIV]]);
        } else {
            value_text(s, set.v[i], t);
        }
        while (text_w(&FONT_XS, t) > 56) {               /* a long name keeps to its column */
            int l = 0;
            while (t[l]) l++;
            t[l - 1] = 0;
        }
        cv_text(cx, 2, &FONT_XS, set.eng == ENG_WOB && i == WO_WOB_CUT ? "WOBBLE" : s->name, hot ? C_WHITE : C_GRAY);
        cv_text(cx, 17, &FONT_XS, t, hot ? C_WHITE : hue);
        cv_rect(cx, 35, 55, 4, C_LINE);
        if (s->lo < 0.0f && !s->ch) {                    /* a setting with a middle fills from it */
            int32_t z = (int32_t)(to_norm(s, 0.0f) * 55.0f), v = (int32_t)(n * 55.0f);
            w = v - z;
            cv_rect(cx + (w < 0 ? v : z), 35, w < 0 ? -w : w > 0 ? w : 1, 4, hue);
        } else {
            cv_rect(cx, 35, (int32_t)(n * 55.0f + 0.5f), 4, hue);
        }
    }
    cv_rect(0, 45, 240, 1, C_LINE);
    if (now < ui.msg_until) {
        x = cv_text(4, 49, &FONT_XS, ui.msg[0], C_GRAY);
        cv_text(x + 7, 49, &FONT_XS, ui.msg[1], C_WHITE);
    } else {
        cv_text(4, 49, &FONT_XS, PAGE_NAME[set.eng][set.page], C_GRAY);
        for (k = 0; k < NPAGE; k++) cv_rect(84 + k * 9, 55, 5, 5, k == set.page ? hue : C_DIM);
        t[0] = 0;
        cat(t, "OCT ");
        num(t, set.octave);
        cv_text(134, 49, &FONT_XS, t, C_GRAY);
        t[0] = 0;
        if (ui.late) { cat(t, "LATE "); num(t, (int32_t)ui.late); }      /* blocks not ready in time since power-on: each one a click */
        else { cat(t, "CPU "); num(t, ui.last_pct); }
        cv_text(232 - text_w(&FONT_XS, t), 49, &FONT_XS, t, ui.last_pct > 85 ? hue : C_GRAY);
    }
    cv_blit(0, 172);
}
void app_ui_init(void)
{
    int k;
    touch_on(1);
    for (k = 0; k < NKEYS; k++) ui.down[k] = -1;
    lcd_fill(0, 0, 240, 240, C_BLACK);
    ui.cap = 8;
    ui.bar = 1;
}
void app_frame(void)
{
    static uint8_t hot;
    uint32_t now, k, h = 0;
    input();
    now = plat_ms();
    if (now - ui.cap_t >= 250u) {            /* four times a second: the load, and fewer voices for new notes when it is high */
        int pct = (int)plat_cpu_pct();
        ui.cap_t = now;
        if (pct > 88 && ui.cap > 1) dsp_voice_cap(--ui.cap);
        else if (pct < 55 && ui.cap < 8) dsp_voice_cap(++ui.cap);
        if (pct != ui.last_pct) { ui.last_pct = pct; ui.bar = 1; }
        if (now > 2000u) {                   /* (the start's own don't count) */
            uint32_t x = plat_xruns();
            if (!ui.late0) ui.late0 = x + 1u;
            if (x + 1u - ui.late0 != ui.late) { ui.late = x + 1u - ui.late0; ui.bar = 1; }
        }
    }
    for (k = 0; k < 4u; k++) if (ui.turned[k] && now - ui.turned[k] < 700u) h |= 1u << k;
    if (h != hot) { hot = (uint8_t)h; ui.bar = 1; }
    if (ui.msg_until && now >= ui.msg_until) { ui.msg_until = 0; ui.bar = 1; }
    if (ui.bar) { ui.bar = 0; draw_bars(now); }
    if (now - ui.view_t >= 33u) draw_view(now);
    if (ann_on() && ann_where()) app_say(ENG_NAME[set.eng], PRE[set.eng][set.preset].name);
    ann_tick(now);
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "eng")) *got = set.eng;
    else if (!strcmp(what, "playing_eng")) *got = dsp_view.eng;
    else if (!strcmp(what, "preset")) *got = set.preset;
    else if (!strcmp(what, "page")) *got = set.page;
    else if (!strcmp(what, "octave")) *got = set.octave;
    else if (!strcmp(what, "voices")) *got = dsp_view.voices;
    else if (!strcmp(what, "dirty")) *got = dirty;
    else if (!strcmp(what, "k1")) *got = (int)(set.v[PAGE[set.eng][set.page][0]] + 0.5f);
    else return 0;
    return 1;
}
#endif
