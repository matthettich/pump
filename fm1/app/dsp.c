/* pump on the FM-1: the five engines. Copyright (c) 2026 wake.
 * Ported from pump's OrbitEngine.hpp, ModalEngine.hpp and WobEngine.hpp: the same equations and settings in single
 * precision (the FM-1's FPU has no doubles), rendered a voice at a time in 32-sample chunks. Where this differs:
 *   - fewer voices and partials (dsp.h); tanh is a rational curve and sines come from a table
 *   - WOB's wobble runs at 120 BPM until a MIDI clock arrives; its phases are 32-bit integers
 *   - ZIP makes a loop from one frame of 2048 or 4096 points, not four and more overlapped: with random phases the same
 *     noise with the same spectrum. It is made a slice at a time between the chunks,
 *     so a chord's notes start a few milliseconds apart
 *   - MODAL works its modes out again only when something moved
 *   - COIL is built anew: see there */
#include "dsp.h"
#include "fastmath.h"
#include "plat.h"
#include "orbit_cal.h"
#include "zip_frames.h"

#define SR 44100.0f
#define CH DSP_CHUNK
#ifdef PLAT_HOST
#define BARRIER() __sync_synchronize()
#else
#define BARRIER() __asm__ volatile("" ::: "memory")
#endif

#ifdef PLAT_HOST
#define POOL
#else
#define POOL __attribute__((section(".pool")))
#endif

dsp_view_t dsp_view;

/* ---------------------------------------------------------------- shared --- */
#define TAB 2048
static float sint[TAB + 1];
static inline float sin_u(uint32_t ph)          /* a whole turn = 2^32 */
{
    uint32_t i = ph >> 21;
    float f = (float)(ph & 0x1FFFFFu) * (1.0f / 2097152.0f);
    return sint[i] + f * (sint[i + 1] - sint[i]);
}
static inline float sin_r(float x)              /* radians, any size an orbit reaches */
{
    float t = x * (TAB / FM_TWO_PI);
    int32_t i = (int32_t)t;
    float f;
    if ((float)i > t)
        i--;
    f = t - (float)i;
    i &= TAB - 1;
    return sint[i] + f * (sint[i + 1] - sint[i]);
}
static inline float tanh_q(float x)
{
    float x2;
    if (x > 4.9f) return 1.0f;
    if (x < -4.9f) return -1.0f;
    x2 = x * x;
    return x * (135135.0f + x2 * (17325.0f + x2 * (378.0f + x2))) / (135135.0f + x2 * (62370.0f + x2 * (3150.0f + x2 * 28.0f)));
}
/* runs from RAM, out of the way of the flash's cache (whose misses, and so the time, change with every build): all it calls is in it */
#define HOT PLAT_RAM_CODE __attribute__((flatten))
static float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static int clampi(int x, int a, int b) { return x < a ? a : x > b ? b : x; }
static float hz(float note) { return 440.0f * fm_exp2f((note - 69.0f) * (1.0f / 12.0f)); }

typedef struct { uint32_t s; } rng_t;
static inline float rng_bi(rng_t *r)
{
    r->s ^= r->s << 13; r->s ^= r->s >> 17; r->s ^= r->s << 5;
    return (float)(r->s >> 8) * (1.0f / 8388608.0f) - 1.0f;
}
static inline float rng_uni(rng_t *r) { return 0.5f + 0.5f * rng_bi(r); }

enum { A_IDLE, A_ATT, A_DEC, A_SUS, A_REL };
typedef struct { float atk, deck, relk, sus; } env_t;    /* the times (one for all voices) */
typedef struct { float v; int st; } adsr_t;
static float env_coef(float s) { return fm_expf(-9.21034037f / fm_maxf(1.0f, s * SR)); }
static void env_set(env_t *e, float a, float d, float s, float r)
{
    e->atk = 1.0f / fm_maxf(1.0f, a * SR);
    e->deck = env_coef(d); e->relk = env_coef(r); e->sus = clampf(s, 0.0f, 1.0f);
}
static inline float env_next(adsr_t *a, const env_t *e)
{
    switch (a->st) {
    case A_ATT: a->v += e->atk; if (a->v >= 1.0f) { a->v = 1.0f; a->st = A_DEC; } break;
    case A_DEC: a->v = e->sus + (a->v - e->sus) * e->deck; if (a->v - e->sus < 1e-4f) { a->v = e->sus; a->st = A_SUS; } break;
    case A_SUS: a->v = e->sus; break;
    case A_REL: a->v *= e->relk; if (a->v < 1e-5f) { a->v = 0.0f; a->st = A_IDLE; } break;
    default: break;
    }
    return a->v;
}
static void env_gate(adsr_t *a, int on) { if (on) a->st = A_ATT; else if (a->st != A_IDLE) a->st = A_REL; }

/* the notes: poly with stealing, mono and legato with a stack, sustain, bend, wheel (pump's VoiceManager) */
enum { V_START, V_GLIDE, V_RELEASE, V_KILL };
enum { M_POLY, M_MONO, M_LEGATO };
/* A track: an engine, its settings and its notes. tr1 is the synth's own. The notes' allocator, ACID and OPL work on the one tk
 * points at, so that another can play beside it (tools/check/tracks.c); every other engine has one set of voices, and is tr1's.
 * TK names it: as below, the parts of this file that say (*tk) between them serve any track. The screen is tr1's (seen) */
typedef struct {
    struct {
        struct { uint8_t active, held, sus; int note; uint32_t age; } v[8];
        int n, mode, stack[32], sn, sustain;
        uint8_t ssoft[32];                   /* v0soft of each note in the stack, in 255ths */
        float bend, wheel, lfo;              /* lfo: the LFO's part of the pitch, semitones */
        float sl[8];                         /* SLIDE: how far each voice still is from its note */
        float soft, v0soft, down;                    /* RAMP, for WOB and ACID, which don't play by velocity: how much softer the next note is; the one playing; and how far down they are now */
        int from;                            /* and where the next note glides from, 0 it doesn't */
        uint32_t count;
    } vm;
    float P[MAXP];                       /* the settings playing, as the plugin's parameters */
    int eng, newest;
    float vol_now, vol_to;               /* each engine's VOLUME has a trim of its own (vol_to = ...), so that at 0 dB its middling preset is as loud as another's: tools/check/loud.c */
    int room, shed;                      /* what this sound turned out to leave time for, until another is chosen */
    int fx_cap;                          /* the voices with the delay or the reverb on */
    int sliding;                         /* the voices whose slide moved in this chunk, a bit each */
    uint8_t drop[8];                     /* a voice on its way out to make room: the chunks left */
    struct acid *acid;                   /* these two engines' voices, */
    struct opl *opl;
    struct opl_tab *tab;                 /* and OPL's tables */
} trk_t;
static trk_t tr1, *tk = &tr1;
#define TK tr1
#define vm TK.vm
#define P TK.P
#define eng TK.eng
#define newest TK.newest
#define vol_now TK.vol_now
#define vol_to TK.vol_to
#define room TK.room
#define shed TK.shed
#define fx_cap TK.fx_cap
#define sliding TK.sliding
#define drop TK.drop
static inline int seen(void) { return tk == &tr1; }
static void voice_cmd(int kind, int voice, int note, float vel);    /* vel < 0: none, a return to a held note */
/* The FM-1's second core: each engine's voices in two halves, one a core, each into a buffer of its own. The render hands over
 * a half, does the other, and waits. No second core (or it gave up): both here. half: the voices each takes, a bit each */
static float hl[2][CH], hr[2][CH];
static uint32_t half[2];
static void (*volatile half_fn)(int h);
static void half_job(uint32_t arg) { (void)arg; half_fn(1); }
static void both(void (*fn)(int h))
{
    int on2, h, i;
    for (h = 0; h < 2; h++) for (i = 0; i < CH; i++) hl[h][i] = hr[h][i] = 0.0f;
    half_fn = fn;
    BARRIER();
    on2 = half[1] && plat_cpu2_on() && plat_cpu2_run(half_job, 0);
    fn(0);
    if (half[1] && (!on2 || plat_cpu2_wait() != 0)) fn(1);
    BARRIER();
}
static void halves(uint32_t voices)      /* turn about */
{
    int i, h = 0;
    half[0] = half[1] = 0u;
    for (i = 0; i < 32; i++) if (voices >> i & 1u) { half[h] |= 1u << i; h ^= 1; }
}
static void halves_add(float *L, float *R) { int i; for (i = 0; i < CH; i++) { L[i] += hl[0][i] + hl[1][i]; R[i] += hr[0][i] + hr[1][i]; } }
#undef TK
#define TK (*tk)                         /* any track's, from here */
static void vm_setup(int n, int mode)
{
    int i;
    vm.n = mode == M_POLY ? clampi(n, 1, 8) : 1;
    vm.mode = mode;
    for (i = 0; i < 8; i++) { vm.v[i].active = vm.v[i].held = vm.v[i].sus = 0; vm.v[i].note = -1; vm.v[i].age = 0; }
    vm.sn = 0;
    for (i = 0; i < 8; i++) vm.sl[i] = 0.0f;
    vm.from = 0; vm.soft = vm.v0soft = 0.0f;
}
static int own_glide(void);
static void vm_pop(int note)
{
    int i, k = 0;
    for (i = 0; i < vm.sn; i++) if (vm.stack[i] != note) { vm.ssoft[k] = vm.ssoft[i]; vm.stack[k++] = vm.stack[i]; }
    vm.sn = k;
}
static volatile int voice_cap = 8;
static int wob_room = 64;                /* and WOB's: partials */
static int setting;                      /* this block took new settings */
#define BLOCK_TICKS (256u * 240000u / 441u)      /* (24000000 / 44100: that product passes 32 bits) */
_Static_assert(BLOCK_TICKS == 139319u, "a block in 1/24 us");
static uint32_t block_t0;                /* when this block was begun, and */
static int block_c;                      /* the chunk it is at */
/* how far behind the block is, for work that can wait: 0 in time, 1 a little, 2 more. In time: done by 90 % if the rest is like what has been */
#if defined PLAT_HOST || defined __wasm__
static int late_test;                    /* (0, but for the checks) */
#endif
static int behind(void)
{
#if !defined PLAT_HOST && !defined __wasm__
    uint32_t t = plat_ticks24() - block_t0, by = BLOCK_TICKS / 100u * (6u + 21u * (uint32_t)block_c / 2u);
    return t <= by ? 0 : t <= by + BLOCK_TICKS / 25u ? 1 : 2;
#else
    return late_test;                    /* (elsewhere the same notes always sound the same) */
#endif
}
#define DROP 6
static float hit_vel[NLANE + 1], mod_vel;           /* how hard each drum, the bass and the second track (last) played last, for mod.h, and the synth's newest note, */
static int mod_note = 60;                /* and which it was */
static void vm_on(int note, float vel)
{
    int i, p = -1, pass, n = clampi(vm.n, 1, voice_cap < fx_cap ? voice_cap : fx_cap);
    float sl = vm.from ? clampf((float)(vm.from - note), -48.0f, 48.0f) : 0.0f, soft = vm.soft;
    int slid = vm.from != 0;
    if (n > room) n = room;
    if (tk == &tr1) { mod_vel = vel; mod_note = note; } else hit_vel[NLANE] = vel;
    vm.from = 0; vm.soft = 0.0f;
    if (vm.mode != M_POLY) {
        vm.v0soft = soft;
        int leg = vm.v[0].active && vm.v[0].held && (vm.mode == M_LEGATO || slid);      /* (a slide ties, whatever the mode) */
        vm.sl[0] = leg && own_glide() ? 0.0f : sl;
        vm_pop(note);
        if (vm.sn == 32) vm_pop(vm.stack[0]);
        vm.ssoft[vm.sn] = (uint8_t)(255.0f * clampf(soft, 0.0f, 1.0f) + 0.5f);
        vm.stack[vm.sn++] = note;
        vm.v[0].active = vm.v[0].held = 1; vm.v[0].sus = 0; vm.v[0].note = note;
        voice_cmd(leg ? V_GLIDE : V_START, 0, note, vel);
        return;
    }
    for (i = 0; i < vm.n && p < 0; i++) if (vm.v[i].active && vm.v[i].note == note) p = i;
    for (i = 0; i < n && p < 0; i++) if (!vm.v[i].active) p = i;
    for (pass = 0; pass < 2 && p < 0; pass++) {      /* the oldest released one, else the oldest */
        uint32_t best = 0xFFFFFFFFu;
        for (i = 0; i < n; i++)
            if ((pass || (!vm.v[i].held && !vm.v[i].sus)) && vm.v[i].age < best) { best = vm.v[i].age; p = i; }
    }
    if (p < 0) p = 0;
    vm.v[p].active = vm.v[p].held = 1; vm.v[p].sus = 0; vm.v[p].note = note; vm.v[p].age = ++vm.count; drop[p] = 0; vm.sl[p] = sl;
    voice_cmd(V_START, p, note, vel);
}
static void vm_off(int note)
{
    int i;
    if (vm.mode != M_POLY) {
        vm_pop(note);
        if (!vm.v[0].active || vm.v[0].note != note) return;
        if (vm.sn) {
            vm.v[0].note = vm.stack[vm.sn - 1]; vm.sl[0] = 0.0f; vm.v0soft = (float)vm.ssoft[vm.sn - 1] * (1.0f / 255.0f);      /* (a note come back is as soft as it was) */
            voice_cmd(vm.mode == M_LEGATO ? V_GLIDE : V_START, 0, vm.v[0].note, -1.0f);
            return;
        }
        vm.v[0].held = 0;
        if (vm.sustain) vm.v[0].sus = 1; else voice_cmd(V_RELEASE, 0, note, 0.0f);
        return;
    }
    for (i = 0; i < vm.n; i++)
        if (vm.v[i].active && vm.v[i].held && vm.v[i].note == note) {
            vm.v[i].held = 0;
            if (vm.sustain) vm.v[i].sus = 1; else voice_cmd(V_RELEASE, i, note, 0.0f);
        }
}
#undef TK
#define TK tr1                           /* tr1's own again */
static const int NPS[NENG] = {OR_NP, MO_NP, WO_NP, ZI_NP, CO_NP, AC_NP, OL_NP, GS_NP};

/* ----------------------------------------------------------------- ORBIT --- */
typedef struct { float x, y, z; } st_t;
typedef struct { float mean[3], rsd[3], turn; st_t on; } cal_t;
typedef struct { float s[4], G, k; } lad_t;
typedef struct {
    int active, have, note, pull, sub, fade;
    float vel, pitch, target, gain, gains, f, chaos, refc, ph, phi, pullq, par, h;
    st_t s, ref, drift;
    cal_t cal;
    adsr_t amp, mod;
    lad_t fl, fr;
    float x1l, y1l, x1r, y1r;
} ov_t;
static ov_t ov[ORBIT_VOICES];
static struct { env_t amp, mod; int sys; float dg, dcomp, wl[3], wr[3], dcR, gk; int trail_n, trail_every; } oc;

#define RK4(NAME, DX, DY, DZ)                                                                     \
    static inline void NAME(st_t *s, float p, float h)                                            \
    {                                                                                             \
        float x = s->x, y = s->y, z = s->z, ax, ay, az, bx, by, bz, cx, cy, cz, dx, dy, dz, g = 0.5f * h; \
        (void)p;                                                                                  \
        ax = DX; ay = DY; az = DZ;                                                                \
        x = s->x + g * ax; y = s->y + g * ay; z = s->z + g * az;                                  \
        bx = DX; by = DY; bz = DZ;                                                                \
        x = s->x + g * bx; y = s->y + g * by; z = s->z + g * bz;                                  \
        cx = DX; cy = DY; cz = DZ;                                                                \
        x = s->x + h * cx; y = s->y + h * cy; z = s->z + h * cz;                                  \
        dx = DX; dy = DY; dz = DZ;                                                                \
        h *= 1.0f / 6.0f;                                                                         \
        s->x += h * (ax + 2.0f * (bx + cx) + dx);                                                 \
        s->y += h * (ay + 2.0f * (by + cy) + dy);                                                 \
        s->z += h * (az + 2.0f * (bz + cz) + dz);                                                 \
    }
RK4(rk_lorenz, 10.0f * (y - x), x * (p - z) - y, x * y - 2.66666667f * z)
RK4(rk_rossler, -y - z, x + 0.2f * y, 0.2f + z * (x - p))
#define SCROLL_H (-0.714285714f * x - 0.214285714f * (fm_fabsf(x + 1.0f) - fm_fabsf(x - 1.0f)))
RK4(rk_scroll, p * (y - x - SCROLL_H), x - y + z, -28.0f * y)
RK4(rk_thomas, sin_r(y) - p * x, sin_r(z) - p * y, sin_r(x) - p * z)
RK4(rk_halv, -p * x - 4.0f * (y + z) - y * y, -p * y - 4.0f * (z + x) - z * z, -p * z - 4.0f * (x + y) - x * x)
RK4(rk_duff, y, -0.25f * y + x - x * x * x + p * sin_r(z + 1.57079633f), 1.0f)

static float orbit_par(int sys, float c)
{
    static const float A[6] = {160.0f, 2.5f, 10.2f, 0.30f, 1.95f, 0.20f}, B[6] = {-132.0f, 6.5f, 5.4f, -0.14f, -0.68f, 0.30f};
    return A[sys] + B[sys] * c;
}
static void orbit_cal(cal_t *c, int sys, float chaos)
{
    float u = chaos * 16.0f, f;
    int i = clampi((int)u, 0, 15), k;
    const float *a = ORBIT_CAL[sys][i], *b = ORBIT_CAL[sys][i + 1], *n;
    f = u - (float)i;
    for (k = 0; k < 3; k++) { c->mean[k] = a[k] + (b[k] - a[k]) * f; c->rsd[k] = 1.0f / (a[3 + k] + (b[3 + k] - a[3 + k]) * f); }
    c->turn = a[6] + (b[6] - a[6]) * f;
    n = f < 0.5f ? a : b;
    c->on.x = n[7]; c->on.y = n[8]; c->on.z = n[9];
}
static void orbit_dir(float phi, float *w)
{
    int a;
    phi -= 3.0f * fm_floorf(phi * (1.0f / 3.0f));
    a = clampi((int)phi, 0, 2);
    w[0] = w[1] = w[2] = 0.0f;
    w[a] = fm_cosf((phi - (float)a) * 1.57079633f);
    w[(a + 1) % 3] = fm_sinf((phi - (float)a) * 1.57079633f);
}
static float drift_n(const ov_t *v, int k)
{
    float d = k == 0 ? v->drift.x / 7.9f : k == 1 ? v->drift.y / 9.0f : (v->drift.z - 23.5f) / 8.6f;
    return clampf(d, -2.5f, 2.5f);
}
static float orbit_chaos(const ov_t *v)
{
    return clampf(P[OR_CHAOS] * 0.01f + P[OR_ENV_CHAOS] * 0.01f * v->mod.v + 0.005f * P[OR_DRIFT_CHAOS] * drift_n(v, 2), 0.0f, 1.0f);
}
static void lad_set(lad_t *l, float fc, float res)
{
    float g = fm_tanf(FM_PI * fc * (1.0f / SR));
    l->G = g / (1.0f + g);
    l->k = 5.2f * res;
}
static void orbit_tune(ov_t *v)
{
    float semis = v->pitch + 12.0f * P[OR_OCTAVE] + P[OR_FINE] * 0.01f + vm.bend * 2.0f + vm.lfo + vm.sl[v - ov] + 0.02f * P[OR_DRIFT_PITCH] * drift_n(v, 0);
    float dts, r, fc;
    v->f = fm_minf(hz(semis), 0.3f * SR);
    v->chaos = orbit_chaos(v);
    orbit_cal(&v->cal, oc.sys, v->chaos);
    v->par = orbit_par(oc.sys, v->chaos);
    dts = v->cal.turn * v->f * (1.0f / SR);
    r = (oc.sys >= 3 ? 20.0f : 40.0f) * v->f * (1.0f / SR);        /* no step longer than a fortieth of a turn, as in the plugin; the smooth and costly systems half as many */
    v->sub = clampi((int)r + 1, 1, 8);
    v->h = dts / (float)v->sub;
    v->phi = v->f * (1.0f / SR);
    fc = P[OR_CUTOFF] * fm_exp2f(P[OR_KEYTRACK] * 0.01f * (semis - 60.0f) * (1.0f / 12.0f) + 0.05f * P[OR_ENV_CUT] * v->mod.v
                                 + 0.02f * P[OR_DRIFT_CUT] * drift_n(v, 1));
    lad_set(&v->fl, clampf(fc, 20.0f, 0.45f * SR), P[OR_RESO] * 0.01f);
    v->fr.G = v->fl.G; v->fr.k = v->fl.k;
    if (v->have && fm_fabsf(v->chaos - v->refc) > 0.03f) v->have = 0;
}
static void orbit_restart(ov_t *v)
{
    v->chaos = orbit_chaos(v);
    orbit_cal(&v->cal, oc.sys, v->chaos);
    v->s = v->cal.on;
    v->have = 0; v->ph = 0.0f; v->pull = 0;
}
static void orbit_cmd(int kind, int vi, int note, float vel)
{
    ov_t *v = &ov[vi];
    int was = v->active, sounding = was && v->amp.v > 1e-3f, k;
    if (kind == V_GLIDE) { v->target = (float)note; v->note = note; return; }
    if (kind == V_RELEASE) { env_gate(&v->amp, 0); env_gate(&v->mod, 0); return; }
    if (kind == V_KILL) { v->active = 0; v->amp.st = A_IDLE; v->amp.v = 0.0f; return; }
    v->active = 1; v->note = note; v->target = (float)note;
    newest = vi;
    if (vel >= 0.0f) v->vel = vel;
    if (!(P[OR_GLIDE] > 0.0f && was)) v->pitch = (float)note;
    v->gain = 1.0f - P[OR_VELOCITY] * 0.01f * (1.0f - v->vel);
    if (vel >= 0.0f || !was) {
        if (!was) {
            for (k = 0; k < 4; k++) v->fl.s[k] = v->fr.s[k] = 0.0f;
            v->x1l = v->y1l = v->x1r = v->y1r = 0.0f;
            v->mod.v = 0.0f;
        }
        env_gate(&v->amp, 1); env_gate(&v->mod, 1);
        if (!sounding) { v->gains = v->gain; v->fade = 0; orbit_restart(v); }
        orbit_tune(v);
    }
}
static void orbit_apply(int fresh)
{
    float d = P[OR_DRIVE] * 0.01f;
    int i, sys = (int)P[OR_SYSTEM];
    env_set(&oc.amp, P[OR_ATTACK] * 0.001f, P[OR_DECAY] * 0.001f, P[OR_SUSTAIN] * 0.01f, P[OR_RELEASE] * 0.001f);
    env_set(&oc.mod, P[OR_MOD_ATTACK] * 0.001f, P[OR_MOD_DECAY] * 0.001f, P[OR_MOD_SUSTAIN] * 0.01f, P[OR_MOD_RELEASE] * 0.001f);
    oc.dg = 1.0f + 7.0f * d * d;
    oc.dcomp = fm_powf(oc.dg, -0.3f) / fm_maxf(1.0f, oc.dg * 0.7f);
    orbit_dir(0.02f * P[OR_AXIS], oc.wl);
    orbit_dir(0.02f * P[OR_AXIS] + 0.015f * P[OR_WIDTH], oc.wr);
    oc.dcR = 0.99886085f;                                /* 8 Hz */
    vol_to = fm_db2lin(P[OR_VOLUME] - 3.0f);
    if (fresh) {
        for (i = 0; i < ORBIT_VOICES; i++) {
            ov[i].active = 0; ov[i].amp.st = ov[i].mod.st = A_IDLE; ov[i].amp.v = ov[i].mod.v = 0.0f;
            ov[i].drift.x = 1.0f + 3.1f * (float)i; ov[i].drift.y = 2.0f - 1.7f * (float)i; ov[i].drift.z = 20.0f + 0.9f * (float)i;
        }
        vm_setup(fm_minf(P[OR_VOICES], (float)ORBIT_VOICES), (int)P[OR_VOICE_MODE]);
        oc.sys = sys;
    } else if (sys != oc.sys) {
        oc.sys = sys;
        for (i = 0; i < ORBIT_VOICES; i++) if (ov[i].active) { orbit_restart(&ov[i]); orbit_tune(&ov[i]); }
    }
}
static inline float lad_run(lad_t *l, float in, float inv)
{
    float G = l->G, H = 1.0f - G, y, d;
    float S = H * (l->s[3] + G * (l->s[2] + G * (l->s[1] + G * l->s[0])));
    int i;
    y = tanh_q((in - l->k * S) * inv);
    for (i = 0; i < 4; i++) { d = (y - l->s[i]) * G; y = d + l->s[i]; l->s[i] = y + d; }
    return y;
}
static void orbit_half(int hh)
{
    float *L = hl[hh], *R = hr[hh];
    int vi, i, k;
    float gk = P[OR_GLIDE] > 0.0f ? 1.0f - fm_expf(-(float)CH / SR * 3000.0f / P[OR_GLIDE]) : 1.0f;
    for (vi = 0; vi < ORBIT_VOICES; vi++) {
        ov_t *v = &ov[vi];
        float G4, comp, invl;
        if (!(half[hh] >> vi & 1u)) continue;
        v->pitch += (v->target - v->pitch) * gk;
        rk_lorenz(&v->drift, 28.0f, 0.78f * P[OR_DRIFT_RATE] * (float)CH / SR);
        orbit_tune(v);
        G4 = v->fl.G * v->fl.G; G4 *= G4;
        comp = 1.0f + 0.5f * v->fl.k;
        invl = 1.0f / (1.0f + v->fl.k * G4);
        if (vi == newest) {
            dsp_view.chaos = v->chaos;
            oc.trail_every = clampi((int)(SR / fm_maxf(1.0f, v->f) / 96.0f + 0.5f), 1, 64);
        }
        if (drop[vi] && --drop[vi] == 0) { orbit_cmd(V_KILL, vi, 0, 0.0f); vm.v[vi].active = 0; continue; }
        for (i = 0; i < CH; i++) {
            float nx, ny, nz, xl, xr, yl, yr, a, fg = 1.0f;
#define STEPS(F) for (k = 0; k < v->sub; k++) F(&v->s, v->par, v->h)
            switch (oc.sys) {
            case 0: STEPS(rk_lorenz); break;
            case 1: STEPS(rk_rossler); break;
            case 2: STEPS(rk_scroll); break;
            case 3: STEPS(rk_thomas); break;
            case 4: STEPS(rk_halv); break;
            default: STEPS(rk_duff); if (v->s.z > FM_TWO_PI) v->s.z -= FM_TWO_PI; break;
            }
            if (!(fm_fabsf(v->s.x) + fm_fabsf(v->s.y) + fm_fabsf(v->s.z) < 1e4f)) { v->s = v->cal.on; v->have = 0; }
            v->ph += v->phi;
            if (v->ph >= 1.0f) {                         /* SYNC: once a period, back towards the first one */
                v->ph -= 1.0f;
                if (!v->have) { v->ref = v->s; v->refc = v->chaos; v->have = 1; }
                else if (P[OR_SYNC] > 0.0f) {
                    v->pull = clampi((int)(SR / v->f * 0.125f), 1, 1 << 20);
                    v->pullq = fm_powf(1.0f - fm_minf(P[OR_SYNC] * 0.01f, 0.999f), 1.0f / (float)v->pull);
                }
            }
            if (v->pull > 0) {
                float q = v->pullq, dz = v->s.z - v->ref.z;
                v->pull--;
                v->s.x = v->ref.x + (v->s.x - v->ref.x) * q;
                v->s.y = v->ref.y + (v->s.y - v->ref.y) * q;
                if (oc.sys == 5) { if (dz > FM_PI) dz -= FM_TWO_PI; else if (dz < -FM_PI) dz += FM_TWO_PI; }
                v->s.z = v->ref.z + dz * q;
            }
            nx = (v->s.x - v->cal.mean[0]) * v->cal.rsd[0];
            ny = (v->s.y - v->cal.mean[1]) * v->cal.rsd[1];
            nz = (v->s.z - v->cal.mean[2]) * v->cal.rsd[2];
            if (vi == newest && ++oc.trail_n >= oc.trail_every) {
                float *t = dsp_view.trail[dsp_view.trail_w & (TRAIL - 1u)];
                oc.trail_n = 0;
                t[0] = nx; t[1] = ny; t[2] = nz;
                dsp_view.trail_w++;
            }
            xl = 0.32f * (oc.wl[0] * nx + oc.wl[1] * ny + oc.wl[2] * nz);
            xr = 0.32f * (oc.wr[0] * nx + oc.wr[1] * ny + oc.wr[2] * nz);
            yl = xl - v->x1l + oc.dcR * v->y1l; v->x1l = xl; v->y1l = yl;
            yr = xr - v->x1r + oc.dcR * v->y1r; v->x1r = xr; v->y1r = yr;
            v->gains += (v->gain - v->gains) * 0.0112746f;       /* 2 ms */
            if (v->fade < 88) { float t = (float)++v->fade * (1.0f / 88.0f); fg = t * t * (3.0f - 2.0f * t); }
            a = env_next(&v->amp, &oc.amp) * v->gains * fg * oc.dcomp;
            if (drop[vi]) a *= (float)(drop[vi] * CH - i) * (1.0f / (float)((DROP - 1) * CH));
            env_next(&v->mod, &oc.mod);
            L[i] += lad_run(&v->fl, tanh_q(oc.dg * yl) * comp, invl) * a;
            R[i] += lad_run(&v->fr, tanh_q(oc.dg * yr) * comp, invl) * a;
            if (v->amp.st == A_IDLE) { v->active = 0; vm.v[vi].active = 0; break; }
        }
    }
}
static void orbit_render(float *L, float *R)
{
    int i, act = 0;
    uint32_t m = 0u;
    for (i = 0; i < ORBIT_VOICES; i++) if (ov[i].active) { m |= 1u << i; act++; }
    halves(m);
    both(orbit_half);
    halves_add(L, R);
    dsp_view.voices = act;
}

/* ----------------------------------------------------------------- MODAL --- */
#define MM 48
typedef struct {
    int active, gate, driven, note, nm, stale;
    float f1, vel, pitch, target, ext, drive, bowph, nz, flut, s1, s2;
    float zr[MM], zi[MM], pr[MM], pi[MM], gin[MM], gnz[MM], ratio[MM], rad[MM];
    rng_t rng;
} mv_t;
/* the engines' big memory, one playing at a time (r74: MODAL's voices too, 9.6 KB less; it used none of it before) */
typedef struct opl_tab { uint16_t log[2][1024], exp[256], sine[256]; } optab_t;
static union { int16_t zip[ZIP_VOICES][2][2][ZIP_LOOP]; float coil[COIL_VOICES][3][2048]; optab_t opl; mv_t modal[MODAL_VOICES]; struct { float line[GLOSS_VOICES][2][1476]; int16_t wave[6][2080]; } gloss; } zcmem POOL;   /* one engine plays at a time */
#define mvs zcmem.modal
static int m_here;                       /* MODAL's voices are in that memory, as it left them (apply() says when another engine came) */
static float mratio[MM], mlevel[MM];                           /* the model's partials and their levels (r73: its row alone, 2.7 KB less) */
static int m_model = -1;
static float m_rr[MM], m_a[MM], m_vib, m_pl[3], m_pr[3];       /* what the settings alone decide */
static int m_modes;

static void modal_tables(int model)      /* the same numbers r12 to r72 kept for all eight models, worked out when MODEL changes */
{
    static const float bar[6] = {1.0f, 2.756f, 5.404f, 8.933f, 13.344f, 18.638f}, mar[5] = {1.0f, 3.99f, 10.07f, 17.5f, 26.6f};
    static const float mem[16] = {1.0f, 1.593f, 2.136f, 2.296f, 2.653f, 2.918f, 3.156f, 3.501f, 3.600f, 3.652f, 4.060f, 4.154f, 4.601f, 4.832f, 4.903f, 5.131f};
    static const float bell[12] = {0.5f, 1.0f, 1.183f, 1.506f, 2.0f, 2.514f, 2.662f, 3.011f, 4.166f, 5.433f, 6.796f, 8.215f};
    static const float gl[8] = {1.0f, 2.32f, 4.25f, 6.63f, 9.38f, 12.6f, 16.2f, 20.1f};
    static const uint8_t plate[MM] = {2, 5, 8, 10, 13, 17, 18, 20, 25, 26, 29, 32, 34, 37, 40, 41, 45, 50, 52, 53, 58, 61, 65, 68, 72, 73, 74, 80, 82, 85, 89, 90, 97, 98, 100, 101, 104, 106, 109, 113, 116, 117, 125, 128, 130, 136, 145, 149};       /* a square plate: the sums a^2 + b^2 (a, b 1 to 10) in order, as r72 searched for them */
    int k;
    if (model == m_model) return;
    m_model = model;
    for (k = 0; k < MM; k++) {
        float n = (float)(k + 1);
        switch (model) {
        case 0: mratio[k] = k < 6 ? bar[k] : (2.0f * n + 1.0f) * (2.0f * n + 1.0f) / 9.0f; mlevel[k] = fm_powf(n, -0.9f); break;
        case 1: mratio[k] = k < 5 ? mar[k] : mar[4] * n * n / 25.0f; mlevel[k] = k == 0 ? 1.0f : 0.5f * fm_powf(n, -1.1f); break;
        case 2: mratio[k] = n; mlevel[k] = 1.0f / n; break;
        case 3: mratio[k] = k < 16 ? mem[k] : mem[15] + (float)(k - 15) * 0.32f; mlevel[k] = fm_powf(n, -0.6f); break;
        case 4: mratio[k] = (float)plate[k] * 0.5f; mlevel[k] = fm_powf(n, -0.7f); break;
        case 5: mratio[k] = k < 12 ? bell[k] : bell[11] + (float)(k - 11) * 1.32f; mlevel[k] = k < 5 ? (k == 4 ? 1.0f : 0.7f) : 0.6f * fm_powf(n - 4.0f, -0.8f); break;
        case 6: mratio[k] = 2.0f * n - 1.0f; mlevel[k] = 1.0f / (2.0f * n - 1.0f); break;
        default: mratio[k] = k < 8 ? gl[k] : gl[7] + (float)(k - 7) * 4.3f; mlevel[k] = fm_powf(n, -1.2f); break;
        }
    }
}
/* v->stale: 1 the pitch alone moved, 2 anything else */
static inline void modal_turn(mv_t *v, int m, float f)
{
    uint32_t w = (uint32_t)(f * (4294967296.0f / SR));
    float c = sin_u(w + 0x40000000u), n = sin_u(w), k = v->rad[m] * (1.5f - 0.5f * (c * c + n * n));    /* on the circle exactly: a long ring keeps its length */
    v->pr[m] = k * c; v->pi[m] = k * n;
}
static void modal_tune(mv_t *v)
{
    float f1 = hz(v->pitch + 12.0f * P[MO_OCTAVE] + vm.bend * 2.0f + vm.lfo + vm.sl[v - mvs] + P[MO_VIBRATO] * 0.005f * fm_sinf(FM_TWO_PI * m_vib));
    float D = 1.0f - P[MO_MATERIAL] * 0.01f, vg = 1.0f - P[MO_VELOCITY] * 0.01f * (1.0f - v->vel), norm = 0.0f, k;
    int ex = (int)P[MO_EXCITER], m, nm = 0;
    if (v->stale == 1 && v->nm && f1 * m_rr[v->nm - 1] <= SR * 0.45f && (v->nm == m_modes || f1 * m_rr[v->nm] > SR * 0.45f)) {
        for (m = 0; m < v->nm; m++) modal_turn(v, m, f1 * m_rr[m]);
        v->f1 = f1; v->stale = 0;
        return;
    }
    D = 3.0f * D * D + 0.004f;
    v->driven = ex >= 2 && v->gate;
    for (m = 0; m < m_modes; m++) {
        float f = f1 * m_rr[m], t60, dec, a = m_a[m] * vg;
        if (f > SR * 0.45f) break;
        t60 = P[MO_DECAY] / (1.0f + D * fm_maxf(0.0f, m_rr[m] - 1.0f));
        if (!v->gate) t60 = fm_minf(t60, P[MO_DAMP]);
        dec = 6.90775528f / t60;                         /* nepers a second */
        v->rad[m] = fm_expf(-dec * (1.0f / SR));
        modal_turn(v, m, f);
        v->gin[m] = v->driven || ex == 2 ? a * (1.0f - fm_expf(-dec / f1)) * 0.9f : a;
        v->gnz[m] = a * fm_sqrtf(fm_minf(1.0f, 2.0f * dec * (1.0f / SR))) * 3.0f;
        v->ratio[m] = m_rr[m];
        norm += m_a[m] * m_a[m];
        nm++;
    }
    k = 0.35f / fm_maxf(0.2f, fm_sqrtf(norm));
    for (m = 0; m < nm; m++) { v->gin[m] *= k; v->gnz[m] *= k; }
    for (; m < MM; m++) v->zr[m] = v->zi[m] = 0.0f;
    v->nm = nm; v->f1 = f1; v->stale = 0;
}
static void modal_cmd(int kind, int vi, int note, float vel)
{
    mv_t *v = &mvs[vi];
    int was = v->active, k;
    if (kind == V_GLIDE) { v->target = (float)note; v->note = note; if (!v->stale) v->stale = 1; dsp_view.mnotes++; return; }
    if (kind == V_RELEASE) { v->gate = 0; v->stale = 2; return; }
    if (kind == V_KILL) { v->active = v->gate = 0; return; }
    v->active = v->gate = 1; v->note = note; v->target = (float)note;
    newest = vi; dsp_view.mnotes++;
    if (vel >= 0.0f) { v->vel = vel; v->ext = 0.0f; v->drive = 0.0f; }
    if (!(P[MO_GLIDE] > 0.0f && was)) v->pitch = (float)note;
    if (!was) for (k = 0; k < MM; k++) v->zr[k] = v->zi[k] = 0.0f;
    v->stale = 2;
    modal_tune(v);
}
static void modal_apply(int fresh)
{
    int m, i, model = clampi((int)P[MO_MODEL], 0, 7);
    float st = 1.0f + P[MO_STRETCH] * 0.003f, x = P[MO_POSITION] * 0.005f + 0.0025f, br = P[MO_BRIGHT] * 0.012f;
    m_modes = clampi((int)P[MO_MODES], 1, MM); dsp_view.object = (uint8_t)model;
    modal_tables(model);
    for (m = 0; m < m_modes; m++) {
        m_rr[m] = fm_powf(mratio[m], st);
        m_a[m] = mlevel[m] * (fm_fabsf(fm_sinf(FM_PI * (float)(m + 1) * x)) + 0.02f) * fm_powf(m_rr[m], br);
    }
    for (m = 0; m < 3; m++) {                            /* mode 0 in the middle, 1 and 2 on the way out, the rest at SPREAD: */
        float pan = P[MO_SPREAD] * 0.01f * (float)(m + 1) / 3.0f;      /* the near and the far side's gains at a third, two and all */
        m_pl[m] = fm_sqrtf(0.5f * (1.0f + pan)); m_pr[m] = fm_sqrtf(0.5f * (1.0f - pan));
    }
    vol_to = fm_db2lin(P[MO_VOLUME] + 4.5f);
    if (fresh && !m_here) {              /* after another engine: what lies there is not a voice's */
        uint32_t *z = (uint32_t *)mvs; unsigned k;
        for (k = 0; k < sizeof mvs / 4u; k++) z[k] = 0u;
        m_here = 1;
    }
    for (i = 0; i < MODAL_VOICES; i++) {
        mvs[i].stale = 2;
        if (fresh) { mvs[i].active = mvs[i].gate = 0; mvs[i].rng.s = 0xA11u + 131u * (uint32_t)i; }
    }
    if (fresh) vm_setup(fm_minf(P[MO_VOICES], (float)MODAL_VOICES), (int)P[MO_VOICE_MODE]);
}
/* the exciter for one chunk into d; 0 nothing to say, 1 it drives the modes by gin, 2 by gnz (the bow's slips, which go by
 * gin, apart: their places in at[], sizes in amt[], how many in *np) */
static int modal_excite(mv_t *v, float *d, int *at, float *amt, int *np)
{
    float h = P[MO_HARDNESS] * 0.01f, nzp = P[MO_NOISE] * 0.01f;
    int i, ex = (int)P[MO_EXCITER];
    if (ex < 2) {
        float len = ex == 1 ? 0.0015f + (1.0f - h) * 0.012f : 0.0003f + (1.0f - h) * (1.0f - h) * 0.006f;
        float end = ex == 1 ? len : fm_maxf(len, nzp > 0.0f ? 0.01f : 0.0f), g = ex == 1 ? 2.5f / fm_sqrtf(len * SR) : FM_PI * 0.5f / (len * SR);
        if (v->ext >= end) { v->ext += (float)CH / SR; return 0; }
        for (i = 0; i < CH; i++) {
            float t = v->ext, y = 0.0f;
            v->ext += 1.0f / SR;
            if (ex == 1) {
                if (t < len) {
                    v->nz += (rng_bi(&v->rng) - v->nz) * (0.08f + 0.9f * h);
                    y = v->nz * (1.0f - t / len) * g;
                    if (t * SR < 0.5f) y += 0.35f;
                }
            } else {
                if (t < len) y = fm_sinf(FM_PI * t / len) * g;
                if (nzp > 0.0f && t < 0.01f) y += rng_bi(&v->rng) * nzp * 1.5f * (1.0f - t * 100.0f) * 0.0476190f;
            }
            d[i] = y;
        }
        return 1;
    } else {
        float target = v->gate ? 0.15f + 0.0085f * P[MO_PRESSURE] : 0.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
        v->ext += (float)CH / SR;
        if (v->drive < 1e-5f && !v->gate) return 0;
        if (ex == 3) {
            float g = fm_tanf(FM_PI * fm_minf(v->f1 * (1.0f + 0.6f * h), SR * 0.45f) / SR), k = 1.0f / (1.0f + 5.0f * (1.0f - nzp));
            a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
        }
        for (i = 0; i < CH; i++) {
            float nz = rng_bi(&v->rng);
            v->drive += (target - v->drive) * (target > v->drive ? 0.0012f : 0.003f);
            if (ex == 2) {
                v->bowph += v->f1 * (1.0f / SR) * (1.0f + 0.006f * nz);
                if (v->bowph >= 1.0f) { v->bowph -= 1.0f; if (*np < CH) { at[*np] = i; amt[(*np)++] = v->drive * (0.3f + 0.5f * h); } }
                v->nz += (nz - v->nz) * (0.05f + 0.6f * h);
                d[i] = v->nz * (0.25f + 0.75f * nzp) * v->drive * 0.22f;
            } else {
                float v3 = nz - v->s2, v1 = a1 * v->s1 + a2 * v3, v2 = v->s2 + a2 * v->s1 + a3 * v3;
                v->flut += (rng_bi(&v->rng) - v->flut) * 0.0005f;
                v->s1 = 2.0f * v1 - v->s1; v->s2 = 2.0f * v2 - v->s2;
                d[i] = (v1 * 2.0f + nz * nzp * 0.3f) * v->drive * (1.0f + 0.6f * v->flut) * 0.11f;
            }
        }
        return 2;
    }
}
static struct { float gk, bus[2][4][CH]; int bent; uint32_t tick; } mj;
static void modal_half(int hh)
{
    float d[CH], amt[CH + 1], (*bus)[CH] = mj.bus[hh], *L = hl[hh], *R = hr[hh];
    const float gk = mj.gk;
    const int bent = mj.bent;
    const uint32_t tick = mj.tick;
    int at[CH + 1], vi, m, i;
    for (i = 0; i < CH; i++) bus[0][i] = bus[1][i] = bus[2][i] = bus[3][i] = 0.0f;     /* 0 the middle, 2 left, 3 right */
    for (vi = 0; vi < MODAL_VOICES; vi++) {
        mv_t *v = &mvs[vi];
        float en = 0.0f;
        int on, np = 0;
        if (!(half[hh] >> vi & 1u)) continue;
        if (fm_fabsf(v->target - v->pitch) > 0.001f) { v->pitch += (v->target - v->pitch) * gk; if (!v->stale) v->stale = 1; }
        if ((bent || (P[MO_VIBRATO] > 0.0f && ((tick + (uint32_t)vi) & 3u) == 0u)) && !v->stale) v->stale = 1;    /* a bend: all at once; vibrato: every 4th chunk, voices in turn */
        if (v->stale) modal_tune(v);
        if (drop[vi] && --drop[vi] == 0) { voice_cmd(V_KILL, vi, 0, 0.0f); v->active = 0; vm.v[vi].active = 0; continue; }
        on = modal_excite(v, d, at, amt, &np);
        if (drop[vi]) on = np = 0;       /* its modes die away at once */
        at[np] = CH;
        for (m = 0; m < v->nm; m++) {
            float zr = v->zr[m], zi = v->zi[m], pr = v->pr[m], pi = v->pi[m], t;
            if (drop[vi]) { pr *= 0.955f; pi *= 0.955f; }
            if (!on && zr * zr + zi * zi < 1e-13f) { v->zr[m] = v->zi[m] = 0.0f; continue; }     /* this mode has died */
            if (m == 1 || m == 2) {                      /* (two modes with a place of their own) */
                float a = m == 1 ? m_pr[0] : m_pl[1], b = m == 1 ? m_pl[0] : m_pr[1], g = on == 1 ? v->gin[m] : on ? v->gnz[m] : 0.0f;
                int k = 0;
                for (i = 0; i < CH; i++) {
                    t = zr * pr - zi * pi;
                    if (on) t += g * d[i];
                    if (i == at[k]) t += v->gin[m] * amt[k++];
                    zi = zr * pi + zi * pr; zr = t;
                    L[i] += zi * a; R[i] += zi * b;
                }
            } else {
                float *o = m == 0 ? bus[0] : (m & 1) ? bus[3] : bus[2];
                if (on) {
                    float g = on == 1 ? v->gin[m] : v->gnz[m];
                    int k = 0;
                    for (i = 0;; k++) {                  /* up to each slip of the bow */
                        int to = at[k];
                        for (; i < to; i++) {
                            t = zr * pr - zi * pi + g * d[i];
                            zi = zr * pi + zi * pr; zr = t;
                            o[i] += zi;
                        }
                        if (to >= CH) break;
                        t = zr * pr - zi * pi + g * d[i] + v->gin[m] * amt[k];
                        zi = zr * pi + zi * pr; zr = t;
                        o[i++] += zi;
                    }
                } else {
                    for (i = 0; i < CH; i++) {
                        t = zr * pr - zi * pi;
                        zi = zr * pi + zi * pr; zr = t;
                        o[i] += zi;
                    }
                }
            }
            v->zr[m] = zr; v->zi[m] = zi;
            en += zr * zr + zi * zi;
        }
        if (!v->gate && !on && en < 1e-12f && v->ext > 0.05f) { v->active = 0; vm.v[vi].active = 0; }
    }
}
static void modal_render(float *L, float *R)
{
    static uint32_t tick;
    float gk = P[MO_GLIDE] > 0.0f ? 1.0f - fm_expf(-(float)CH / SR * 3000.0f / P[MO_GLIDE]) : 1.0f;
    static float bend_was, lfo_was;
    int vi, m, i, act = 0, bent = vm.bend != bend_was || vm.lfo != lfo_was;
    bend_was = vm.bend; lfo_was = vm.lfo;
    if (sliding) bent = 1;
    m_vib += P[MO_VIB_RATE] * (float)CH / SR;
    if (m_vib >= 1.0f) m_vib -= 1.0f;
    tick++;
    { uint32_t mm = 0u; for (vi = 0; vi < MODAL_VOICES; vi++) if (mvs[vi].active) { mm |= 1u << vi; act++; } halves(mm); }
    mj.gk = gk; mj.bent = bent; mj.tick = tick;
    both(modal_half);
    halves_add(L, R);
    if (!half[1]) for (i = 0; i < CH; i++) mj.bus[1][0][i] = mj.bus[1][2][i] = mj.bus[1][3][i] = 0.0f;
    if (act)
        for (i = 0; i < CH; i++) {
            float c = (mj.bus[0][0][i] + mj.bus[1][0][i]) * 0.70710678f, a = mj.bus[0][2][i] + mj.bus[1][2][i], e = mj.bus[0][3][i] + mj.bus[1][3][i];
            L[i] += c + a * m_pl[2] + e * m_pr[2];
            R[i] += c + a * m_pr[2] + e * m_pl[2];
        }
    if ((tick & 7u) == 0u) {
        mv_t *v = &mvs[clampi(newest, 0, MODAL_VOICES - 1)];
        dsp_view.nm = v->active ? v->nm : 0;
        for (m = 0; m < MM; m++) {
            dsp_view.mlev[m] = v->active && m < v->nm ? fm_sqrtf(v->zr[m] * v->zr[m] + v->zi[m] * v->zi[m]) : 0.0f;
            dsp_view.mrat[m] = m < v->nm ? v->ratio[m] : 0.0f;
        }
    }
    dsp_view.voices = act;
}

/* ------------------------------------------------------------------- WOB --- */
#define WN WOB_PARTIALS
static struct {
    float base[WN + 1], bb[WN + 1], pl[WN + 1], pr[WN + 1], a[WN + 1], m0[WN + 1];
    uint32_t pa[WN + 1], pb[WN + 1], psub;
    float spray[WN + 1], dph[WN + 1], dt[WN + 1], da[WN + 1], dcur[WN + 1], damp[WN + 1], drate[WN + 1];
    float na, nb, srcmax, dk, dn, fe, lf, inc, lph, lsm, sh, wt, vF1, vF2;
    int note, sounding, go, glidefrom, n;
    adsr_t env; env_t e;
    rng_t rng;
    rng_t r2[2];                         /* DRIFT's, one a core */
} w;
static volatile float bpm = 120.0f;

static void wob_spectrum(float s, float tilt, float *out, float *e2, float *mx)
{
    float oe = P[WO_ODD_EVEN] * 0.01f;
    int k;
    *e2 = 0.0f; *mx = 1e-9f;
    for (k = 1; k <= WN; k++) {
        float a = 0.0f, fk = (float)k;
        int odd = k & 1;
        if (k <= w.n) {
            if (s <= 0.5f) a = odd ? 1.0f / fk : (1.0f - 2.0f * s) / fk;
            else {
                float t = (s - 0.5f) * 2.0f;
                a = odd ? ((1.0f - t) / fk + t / (fk * fk)) * ((t > 0.5f && (((k - 1) / 2) & 1)) ? -1.0f : 1.0f) : 0.0f;
            }
            a *= fm_powf(fk, tilt);
            if (oe > 0.0f && !odd) a *= 1.0f - oe;
            else if (oe < 0.0f && odd && k > 1) a *= 1.0f + oe;
        }
        out[k] = a; *e2 += a * a; *mx = fm_maxf(*mx, fm_fabsf(a));
    }
}
static void wob_apply(int fresh)
{
    float ea, ma, eb, mb, dn = P[WO_DETUNE] > 0.5f ? 1.35f : 1.0f, d = P[WO_DRIVE] * 0.01f, st = P[WO_STRETCH] * 0.000015f;
    int k;
    w.n = clampi((int)P[WO_PARTIALS], 1, WN);
    wob_spectrum(P[WO_SHAPE] * 0.01f, P[WO_TILT] * 0.01f, w.base, &ea, &ma);
    wob_spectrum(P[WO_SHAPE_B] * 0.01f, P[WO_TILT_B] * 0.01f, w.bb, &eb, &mb);
    for (k = 1; k <= WN; k++) {
        float fk = (float)k, pan = ((k & 1) ? -1.0f : 1.0f) * P[WO_WIDTH] * 0.01f * fm_minf(1.0f, (fk - 1.0f) * 0.25f);
        w.pl[k] = fm_sqrtf(1.0f - pan); w.pr[k] = fm_sqrtf(1.0f + pan);
        w.m0[k] = fk * (1.0f + st * fk * fk) * fm_powf(fk, P[WO_INHARM] * 0.0035f)
                  * fm_exp2f(P[WO_SPRAY] * 0.35f * w.spray[k] * fm_minf(1.0f, (fk - 1.0f) / 3.0f) * (1.0f / 1200.0f));
    }
    w.na = 0.34f / fm_maxf(0.25f, fm_sqrtf(ea)) / dn; w.nb = 0.34f / fm_maxf(0.25f, fm_sqrtf(eb)) / dn;
    w.srcmax = ma;
    w.dk = d > 0.001f ? 1.0f + d * d * 12.0f : 0.0f;
    w.dn = w.dk > 0.0f ? 0.5f / fm_tanhf(w.dk * 0.5f) : 1.0f;
    env_set(&w.e, P[WO_ATTACK] * 0.001f, P[WO_DECAY] * 0.001f, P[WO_SUSTAIN] * 0.01f, P[WO_RELEASE] * 0.001f);
    vol_to = fm_db2lin(P[WO_VOLUME] - 4.0f);
    if (fresh) {
        vm_setup(1, P[WO_LEGATO] >= 0.5f ? M_LEGATO : M_MONO);
        w.sounding = 0; w.env.st = A_IDLE; w.env.v = 0.0f; w.lf = 0.0f; w.inc = 0.0f;
        for (k = 0; k <= WN; k++) w.a[k] = 0.0f;
    } else {
        vm.mode = P[WO_LEGATO] >= 0.5f ? M_LEGATO : M_MONO;
    }
}
static float wob_shape(float ph)
{
    switch ((int)P[WO_WOB_SHAPE]) {
    case 1: return ph < 0.5f ? ph * 2.0f : 2.0f - ph * 2.0f;
    case 2: return 1.0f - ph;
    case 3: return ph;
    case 4: return ph < 0.5f ? 1.0f : 0.0f;
    case 5: return w.sh;
    default: return 0.5f - 0.5f * fm_cosf(FM_TWO_PI * ph);
    }
}
static void wob_cmd(int kind, int vi, int note, float vel)
{
    int was = w.sounding && w.env.st != A_REL, k;
    (void)vi; (void)vel;
    if (kind == V_RELEASE) { env_gate(&w.env, 0); return; }
    if (kind == V_KILL) { w.env.st = A_IDLE; w.env.v = 0.0f; w.sounding = 0; return; }
    w.note = note;
    w.glidefrom = w.sounding && P[WO_GLIDE] > 0.5f;
    if (kind == V_START || !was) {
        if (!w.sounding || w.env.v < 0.002f) for (k = 1; k <= WN; k++) { w.pa[k] = 0; w.a[k] = 0.0f; w.psub = 0; }
        env_gate(&w.env, 1);
        w.fe = 1.0f; w.wt = 0.0f;
        if (P[WO_WOB_RETRIG] >= 0.5f) { w.lph = P[WO_WOB_PHASE] * 0.01f; w.lsm = wob_shape(w.lph); w.sh = 0.5f + 0.5f * rng_bi(&w.rng); }
    }
    if (!w.sounding) { w.sounding = 1; w.glidefrom = 0; }
    w.go = 1;
}
/* WOB_TURN: a partial within a chunk is a point going round, c a half step behind: c -= e s, s += e c with e = 2 sin(step / 2)
 * stays on the circle, for two products a sample where the table took a dozen operations. Each chunk starts from the table */
static struct { float f, dr, kk, rfc, iq2, form, F1, F2, comb, chz, na, nb, gain, det; int mode; } wj;
static void wob_half(int hh)
{
    const float dt = (float)CH / SR, nyq = SR * 0.5f, f = wj.f, dr = wj.dr, kk = wj.kk, rfc = wj.rfc, iq2 = wj.iq2, form = wj.form, F1 = wj.F1, F2 = wj.F2, comb = wj.comb, chz = wj.chz, na = wj.na, nb = wj.nb, gain = wj.gain, det = wj.det;
    const int mode = wj.mode;
    float *L = hl[hh], *R = hr[hh];
    int k, i;
    for (k = 1 + hh; k <= w.n; k += 2) {
        float b0 = k > wob_room ? 0.0f : w.base[k] * na + w.bb[k] * nb, a = 0.0f, m = w.m0[k], fk, a0 = w.a[k], da, dph;
        uint32_t pa, ia, pb, ib;
        if (dr > 0.0f) {
            w.dph[k] += dt * P[WO_DRIFT_RATE] * w.drate[k];
            if (w.dph[k] >= 1.0f) { w.dph[k] -= fm_floorf(w.dph[k]); w.dt[k] = rng_bi(&w.r2[hh]); w.da[k] = rng_bi(&w.r2[hh]); }
            w.dcur[k] += (w.dt[k] - w.dcur[k]) * kk; w.damp[k] += (w.da[k] - w.damp[k]) * kk;
            m *= 1.0f + dr * 25.0f * 0.000577790f * w.dcur[k] * fm_minf(1.0f, (float)(k - 1) * 0.5f + 0.2f);   /* cents, near enough */
        }
        fk = f * m;
        if (b0 != 0.0f && fk < nyq * 0.92f) {
            float x = fk * rfc, x2 = x * x, d1 = 1.0f - x2, d2 = d1 * d1, r2 = fm_rsqrtf(d2 + x2 * iq2 + 1e-12f), rb = fm_rsqrtf(d2 + 2.0f * x2), g;
            g = mode == 1 ? x2 * iq2 * r2 * r2 : mode == 2 ? x2 * x2 * r2 * rb : r2 * rb;
            if (form > 0.0f) {
                float lk = fm_log2f(fm_maxf(1.0f, fk)), g1 = (lk - F1) * 3.125f, g2 = (lk - F2) * 3.125f;
                g *= 1.0f - form + form * (0.1f + 2.6f * (fm_expf(-g1 * g1) + 0.6f * fm_expf(-g2 * g2)));
            }
            if (comb > 0.0f) g *= 1.0f - comb * (0.5f + 0.5f * sin_r(FM_TWO_PI * (fk * chz + 0.25f)));
            if (fk > nyq * 0.8f) g *= (nyq * 0.92f - fk) / (nyq * 0.12f);
            a = b0 * g * gain * (1.0f + 0.6f * dr * w.damp[k]);
        }
        w.a[k] = a;
        dsp_view.plev[k] = fm_fabsf(a) / fm_maxf(1e-9f, w.na * w.srcmax);
        if (fm_fabsf(a0) + fm_fabsf(a) < 1e-7f) {        /* silent: only its phase moves on */
            dph = w.inc * m;
            dph -= fm_floorf(dph);
            w.pa[k] += (uint32_t)(dph * 4294967040.0f) * CH; w.pb[k] += (uint32_t)(dph * 4294967040.0f) * CH;
            continue;
        }
        dph = w.inc * m;
        if (dph >= 0.46f) continue;
        da = (a - a0) * (1.0f / CH);
        pa = w.pa[k];
        if (det > 0.0f) {
            float pl = w.pl[k], pr = w.pr[k];
            pb = w.pb[k];
            ia = (uint32_t)(dph / det * 4294967296.0f); ib = (uint32_t)(dph * det * 4294967296.0f);
            {
                float s1 = sin_u(pa), c1 = sin_u(pa - ia / 2u + 0x40000000u), e1 = 2.0f * sin_u(ia / 2u), s2 = sin_u(pb), c2 = sin_u(pb - ib / 2u + 0x40000000u), e2 = 2.0f * sin_u(ib / 2u);
                for (i = 0; i < CH; i++) {               /* (WOB_TURN) */
                    float sa, sb;
                    a0 += da;
                    sa = s1 * a0; sb = s2 * a0;
                    L[i] += sa * pl + sb * pr; R[i] += sa * pr + sb * pl;
                    c1 -= e1 * s1; s1 += e1 * c1; c2 -= e2 * s2; s2 += e2 * c2;
                }
            }
            pa += ia * CH; pb += ib * CH;
            w.pb[k] = pb;
        } else {
            float pl = w.pl[k], pr = w.pr[k];
            ia = (uint32_t)(dph * 4294967296.0f);
            {
                float s1 = sin_u(pa), c1 = sin_u(pa - ia / 2u + 0x40000000u), e1 = 2.0f * sin_u(ia / 2u);
                for (i = 0; i < CH; i++) {
                    float s;
                    a0 += da;
                    s = s1 * a0;
                    L[i] += s * pl; R[i] += s * pr;
                    c1 -= e1 * s1; s1 += e1 * c1;
                }
            }
            pa += ia * CH;
        }
        w.pa[k] = pa;
    }
}
static void wob_render(float *L, float *R)
{
    static const float Q[18] = {0.0625f, 0.0833333f, 0.125f, 0.1875f, 0.1666667f, 0.25f, 0.375f, 0.3333333f, 0.5f, 0.75f, 0.6666667f, 1.0f, 1.5f, 1.3333333f, 2.0f, 3.0f, 4.0f, 8.0f};
    static const float VOW[5][2] = {{730.0f, 1090.0f}, {530.0f, 1840.0f}, {270.0f, 2290.0f}, {570.0f, 840.0f}, {300.0f, 870.0f}};
    const float dt = (float)CH / SR, nyq = SR * 0.5f;
    float u, depth, wd = 1.0f, semis, lt, f, fc, vow, form = P[WO_FORMANT] * 0.01f, comb = P[WO_COMB] * 0.01f, chz, mo, na, nb, gain, dr = P[WO_DRIFT] * 0.01f;
    float q, iq2, rfc, F1 = 0.0f, F2 = 0.0f, det = P[WO_DETUNE] > 0.5f ? fm_exp2f(P[WO_DETUNE] * (1.0f / 2400.0f)) : 0.0f, kk;
    int k, i, mode = (int)P[WO_FILTER_MODE];
    w.lph += P[WO_WOB_SYNC] >= 0.5f ? dt * bpm / 60.0f / Q[clampi((int)P[WO_WOB_DIV], 0, 17)] : dt * P[WO_WOB_RATE];
    if (w.lph >= 1.0f) { w.lph -= fm_floorf(w.lph); w.sh = 0.5f + 0.5f * rng_bi(&w.rng); }
    w.lsm += (wob_shape(w.lph) - w.lsm) * (P[WO_WOB_SMOOTH] > 0.1f ? 1.0f - fm_expf(-dt / (P[WO_WOB_SMOOTH] * 0.0004f)) : 1.0f);
    w.wt += dt * 1000.0f;
    if (P[WO_WOB_DELAY] > 0.5f || P[WO_WOB_FADE] > 0.5f) wd = clampf((w.wt - P[WO_WOB_DELAY]) / fm_maxf(0.5f, P[WO_WOB_FADE]), 0.0f, 1.0f);
    depth = clampf((P[WO_WOB_DEPTH] + vm.wheel * P[WO_WHEEL]) * 0.01f, 0.0f, 1.0f) * wd;
    u = w.lsm * depth;
    dsp_view.wob = u;
    dsp_view.voices = w.sounding;
    if (!w.sounding) { for (k = 1; k <= WN; k++) dsp_view.plev[k] = 0.0f; return; }

    semis = (float)w.note + P[WO_OCTAVE] * 12.0f + P[WO_TUNE] + vm.bend * 2.0f + vm.lfo + vm.sl[0] + P[WO_WOB_PITCH] * u;
    lt = (semis - 69.0f) * (1.0f / 12.0f);               /* octaves from A 440 */
    if (w.go) { w.go = 0; if (!w.glidefrom) w.lf = lt; }
    if (w.glidefrom) { w.lf += (lt - w.lf) * (1.0f - fm_expf(-dt * 3000.0f / P[WO_GLIDE])); if (fm_fabsf(w.lf - lt) < 1e-4f) w.glidefrom = 0; }
    else w.lf = lt;                                      /* (bend and the wobble move a held note) */
    f = 440.0f * fm_exp2f(w.lf);
    w.inc = f * (1.0f / SR);
    w.fe *= fm_expf(-dt * 4600.0f / fm_maxf(1.0f, P[WO_FILTER_DECAY]));
    fc = clampf(P[WO_CUTOFF] * fm_exp2f(P[WO_FILTER_ENV] * w.fe + P[WO_WOB_CUT] * u + P[WO_KEY_TRACK] * 0.01f * fm_log2f(f * (1.0f / 65.406f))), 20.0f, nyq * 0.98f);
    vow = clampf((P[WO_VOWEL] + P[WO_WOB_VOWEL] * u) * 0.01f, 0.0f, 1.0f) * 4.0f;
    if (form > 0.0f) {
        int vi = clampi((int)vow, 0, 3);
        float vt = vow - (float)vi;
        F1 = fm_log2f(VOW[vi][0] + (VOW[vi + 1][0] - VOW[vi][0]) * vt); F2 = fm_log2f(VOW[vi][1] + (VOW[vi + 1][1] - VOW[vi][1]) * vt);
    }
    chz = 1.0f / (60.0f * fm_exp2f(clampf((P[WO_COMB_FREQ] + P[WO_WOB_COMB] * u) * 0.01f, 0.0f, 1.0f) * 6.0f));
    mo = clampf((P[WO_MORPH] + P[WO_WOB_MORPH] * u) * 0.01f, 0.0f, 1.0f);
    na = (1.0f - mo) * w.na; nb = mo * w.nb;
    gain = 1.0f - P[WO_WOB_AMP] * 0.01f * depth * (1.0f - w.lsm);
    q = 0.6f + P[WO_RES] * P[WO_RES] * 0.0011f; iq2 = 1.0f / (q * q); rfc = 1.0f / fc;
    kk = 1.0f - fm_expf(-dt * P[WO_DRIFT_RATE] * 3.0f);

    wj.f = f; wj.dr = dr; wj.kk = kk; wj.rfc = rfc; wj.iq2 = iq2; wj.form = form; wj.F1 = F1; wj.F2 = F2; wj.comb = comb; wj.chz = chz; wj.na = na; wj.nb = nb; wj.gain = gain; wj.det = det; wj.mode = mode;
    half[0] = 1u; half[1] = w.n > 1;
    both(wob_half);
    halves_add(L, R);
    if (P[WO_SUB] > 0.0f) {
        float sa = P[WO_SUB] * 0.0045f, d = w.inc * (P[WO_SUB_OCT] >= 0.5f ? 0.25f : 0.5f);
        uint32_t is = (uint32_t)((d - fm_floorf(d)) * 4294967040.0f);
        for (i = 0; i < CH; i++) { float s = sin_u(w.psub) * sa; L[i] += s; R[i] += s; w.psub += is; }
    }
    for (i = 0; i < CH; i++) {
        float a = env_next(&w.env, &w.e);
        L[i] *= a; R[i] *= a;
        if (w.dk > 0.0f) { L[i] = tanh_q(L[i] * w.dk) * w.dn; R[i] = tanh_q(R[i] * w.dk) * w.dn; }
    }
    if (w.env.st == A_IDLE) { w.sounding = 0; vm.v[0].active = 0; }
    dsp_view.cut = fc; dsp_view.f0 = f;
}

/* ------------------------------------------------------------------- ZIP --- */
typedef struct { int len; float pos, g; } zl_t;             /* a loop: its samples are zbuf[voice][which][side] */
typedef struct {
    int active, pend, pendnote, pendoff, fade, has, want, ci, note, onset, seam, tick;
    uint32_t gen, seed, since;
    float pendvel, vel, pitch, on, target, gain, pos, cyc, rate, xf, xfi, kl, kr, ll, lr;
    zl_t lp[2];
    adsr_t amp;
    lad_t fl, fr;
    float inv, comp;                     /* the filter's, at the end of the last chunk; inv 0: a new note */
} zv_t;
static zv_t zv[ZIP_VOICES];
#define zbuf zcmem.zip
static float zre[4096] POOL, zim[4096] POOL, zshape[2048] POOL;     /* one frame's workspace; tilt and the two cuts by bin */
static float zpow[256];                                     /* a stored byte as a power */
static struct { env_t e; uint32_t gen; int len, edge, rot, mode; float tilt, lo, hi; rng_t rng; } zc;
/* the loop being made, a slice a chunk (zip_job): one at a time, for voice vi */
static struct { int stage, idle, vi, idx, G, k, i, fl, len, edge, rot, st; const unsigned *fr[4]; float step, cut, sh, wd, amp, peak; uint32_t gen; uint16_t off[8]; rng_t r; } zj;

#define ZN 4096
/* x <- the sum over k of X[k] e^{+2 pi i k t / ZN}, in place, one radix-4 pass a call (len 4096, 1024 .. 4), t in bit-reversed order */
static struct { int a, b; float peak[2]; rng_t r[2]; } zp;      /* what the two halves of a slice take from and to, and find */
static HOT void zip_fft(int len, int hh)       /* hh: which half of it */
{
    int j, s, q = len >> 2;
    uint32_t st = 0xFFFFFFFFu / (uint32_t)len + 1u;
    int from = q > 1 ? (hh ? q >> 1 : 0) : 0, to = q > 1 ? (hh ? q : q >> 1) : 1, begin = q > 1 ? 0 : hh * (ZN / 2), end = q > 1 ? ZN : (hh + 1) * (ZN / 2);
    for (j = from; j < to; j++) {
        uint32_t p = st * (uint32_t)j;
        float c1 = sin_u(p + 0x40000000u), s1 = sin_u(p), c2 = c1 * c1 - s1 * s1, s2 = 2.0f * c1 * s1, c3 = c1 * c2 - s1 * s2, s3 = c1 * s2 + s1 * c2;
        for (s = begin + j; s < end; s += len) {
            float *r = zre + s, *i = zim + s;
            float ar = r[0] + r[2 * q], ai = i[0] + i[2 * q], br = r[q] + r[3 * q], bi = i[q] + i[3 * q];
            float cr = r[0] - r[2 * q], ci = i[0] - i[2 * q], dr = i[3 * q] - i[q], di = r[q] - r[3 * q];    /* d: i (b - d) */
            float tr = ar - br, ti = ai - bi;
            r[0] = ar + br; i[0] = ai + bi;
            r[q] = tr * c2 - ti * s2; i[q] = tr * s2 + ti * c2;
            tr = cr + dr; ti = ci + di;
            r[2 * q] = tr * c1 - ti * s1; i[2 * q] = tr * s1 + ti * c1;
            tr = cr - dr; ti = ci - di;
            r[3 * q] = tr * c3 - ti * s3; i[3 * q] = tr * s3 + ti * c3;
        }
    }
}
static inline uint32_t bitrev(uint32_t x, int bits)
{
    x = (x & 0x5555u) << 1 | ((x >> 1) & 0x5555u); x = (x & 0x3333u) << 2 | ((x >> 2) & 0x3333u);
    x = (x & 0x0F0Fu) << 4 | ((x >> 4) & 0x0F0Fu); x = (x & 0x00FFu) << 8 | ((x >> 8) & 0x00FFu);
    return x >> (16 - bits);
}
/* sample t of the sound as the plugin overlaps it: four windowed frames, a hop of 1024 apart. The frames here are the one
 * frame read from four places (off[]), which turns every partial's phase by its own amount, as fresh random phases would */
static inline void zip_at(int t, float *a, float *b)
{
    int h = t >> 10, p = t & 1023, f;
    float s2 = 0.5f * sint[p >> 1], c2 = 0.5f * sint[(p >> 1) + TAB / 4], w[4], x = 0.0f, y = 0.0f;
    w[0] = 0.5f - c2; w[1] = 0.5f + s2; w[2] = 0.5f + c2; w[3] = 0.5f - s2;     /* the newest frame first: a Hann window's quarters */
    for (f = 0; f < 4; f++) {
        uint32_t q = (uint32_t)(t + zj.off[h + 3 - f]) & (ZN - 1u);
        x += zre[q] * w[f]; y += zim[q] * w[f];
    }
    *a = x; *b = y;
}
static float zip_semis(void) { return 12.0f * P[ZI_OCTAVE] + P[ZI_TUNE] + vm.bend * 2.0f + vm.lfo; }
static void zip_tune(zv_t *v)
{
    float s = zip_semis() + vm.sl[v - zv];
    v->rate = fm_exp2f(s * (1.0f / 12.0f));
    v->cyc = fm_minf(hz(v->pitch + s) * 0.25f * (float)(1 << (int)P[ZI_RATIO]) * (1.0f / SR), 0.45f);
}
static float zip_rate(const zv_t *v, int len) { return zc.mode == 1 ? v->cyc * (float)len : v->rate; }
/* a new loop: one frame of the frozen sound at the note, and LOOP samples of it. Begun here, made by zip_job */
static void zip_grab(zv_t *v, int vi, int reseed)
{
    int si = clampi((int)P[ZI_SOURCE], 1, 7) - 1, g;
    const zip_src_t *S = &ZIP_SRC[si];
    float semis = zip_semis(), trk = zc.mode == 2 ? 1.0f : P[ZI_TRACK] * 0.01f, rate, shift, ph = P[ZI_PHASE] * 0.01f, q = 1.0f - ph;
    if (reseed) { rng_bi(&zc.rng); v->seed = zc.rng.s; }
    zj.r.s = v->seed;
    zp.r[0].s = v->seed ^ 0x5bd1e995u; zp.r[1].s = v->seed * 1664525u + 1013904223u;
    if (!zp.r[0].s) zp.r[0].s = 1u;
    if (!zp.r[1].s) zp.r[1].s = 1u;
    zj.vi = vi; zj.idx = v->has ? v->ci ^ 1 : v->ci; zj.gen = zc.gen;
    zj.len = zc.len; zj.edge = zc.edge; zj.rot = zc.rot; zj.st = (int)P[ZI_LOOP_START];
    zj.G = clampi((int)P[ZI_GRAINS] + (int)(P[ZI_BLUR] * 0.04f + 0.5f), 1, 4);      /* (each stored moment is an average already) */
    zip_tune(v);
    if (zc.mode == 1) {
        rate = fm_maxf(1e-3f, v->cyc * (float)zj.len);
        shift = (v->pitch + semis - (float)S->root) * trk - 12.0f * fm_log2f(rate);
    } else {
        rate = v->rate;
        shift = ((zc.mode == 0 ? v->on : v->pitch) - (float)S->root) * trk;
    }
    if (v->has && P[ZI_REFRESH] >= 0.5f) { v->pos += P[ZI_SPEED] * 0.01f * (float)v->since / SR / S->seconds; v->pos -= fm_floorf(v->pos); }
    for (g = 0; g < zj.G; g++) {
        float p = v->pos + (zj.G == 1 ? 0.0f : P[ZI_SPRAY] * 0.0025f * rng_bi(&zj.r));
        p -= fm_floorf(p);
        zj.fr[g] = ZIP_AT[si][clampi((int)(p * (float)(ZIP_FRAMES - 1) + 0.5f), 0, ZIP_FRAMES - 1)];
    }
    zj.step = SR / 48000.0f * fm_exp2f(-shift * (1.0f / 12.0f));                     /* source bins a bin */
    zj.cut = 0.47f * (float)ZN / fm_maxf(1.0f, rate);
    zj.sh = P[ZI_SHIMMER] * 0.015f * (1.0f / 65536.0f); zj.wd = P[ZI_WIDTH] * 0.01f;
    zj.amp = S->max / fm_sqrtf((float)zj.G) * (2.0f * 0.631f / 6144.0f) * (1.0f + 0.57f * q) * (1.0f - 0.5f * ph * ph * ph);
    for (g = 0; g < 8; g++) zj.off[g] = (uint16_t)((0.5f + 0.5f * rng_bi(&zj.r)) * 4095.0f * q * q * q);    /* PHASE: the frames in step */
    zre[0] = zim[0] = zre[ZN / 2] = zim[ZN / 2] = 0.0f;
    zj.k = 1; zj.i = 0; zj.fl = ZN; zj.peak = 1e-9f; zj.stage = 1;
    v->want = 0;
}
/* the loop is made: play it */
static void zip_swap(void)
{
    zv_t *v = &zv[zj.vi];
    zl_t *lp = &v->lp[zj.idx];
    int i;
    lp->g *= zj.amp;
    lp->len = zj.len;
    if (!v->has) { v->ci = zj.idx; v->has = 1; v->xf = 1.0f; lp->pos = 0.0f; }
    else {
        float iv = P[ZI_REFRESH] < 0.5f ? 1024.0f : (float)v->since, fl = P[ZI_XFADE] * 0.01f * fm_maxf(1.0f, iv);
        lp->pos = (float)(int)(v->lp[v->ci].pos * (float)zj.len / (float)v->lp[v->ci].len);
        if (lp->pos >= (float)zj.len) lp->pos = 0.0f;
        if (P[ZI_XFADE] > 0.0f) { v->xf = 0.0f; v->xfi = (float)CH / fm_maxf((float)CH, fl); }
        else { v->xf = 0.0f; v->xfi = 1.0f / 6.0f; }         /* (the plugin cuts: a click each time. 4 ms) */
    }
    v->since = 0; v->gen = zj.gen;
    if (zj.vi == newest) {
        const int16_t *bl = zbuf[zj.vi][zj.idx][0];
        for (i = 0; i < ZIP_WAVE; i++) {                   /* the largest sample of each stretch, its sign kept */
            int a = i * zj.len / ZIP_WAVE, b = (i + 1) * zj.len / ZIP_WAVE, h = bl[a];
            for (; a < b; a += 3) if ((bl[a] < 0 ? -bl[a] : bl[a]) > (h < 0 ? -h : h)) h = bl[a];
            dsp_view.zw[i] = (float)h * (2.8f / 32000.0f);
        }
        dsp_view.zlen = zj.len;
        dsp_view.zgrab++;
    }
}
/* one slice of the work, each about the same, both cores at it: zip_part does a half, zip_job hands them out and moves on */
static void zip_part(int hh)
{
    int k, n, i, g, mid = (zp.a + zp.b) >> 1, from = hh ? mid : zp.a, to = hh ? zp.b : mid;
    if (zj.stage == 1) {                                   /* the spectrum */
        float p0 = 0.0f, p1 = 0.0f;                        /* its power in bins had and had + 1 */
        int had = -2;
        for (k = from; k < to; k++) {
            float at = (float)k * zj.step, pw, m, a, b, c, d;
            uint32_t pl, pr, r2;
            i = (int)at;
            if (i >= ZIP_BINS - 1 || (float)k > zj.cut) { zre[k] = zim[k] = zre[ZN - k] = zim[ZN - k] = 0.0f; continue; }
            if (i != had) {
                if (i == had + 1) p0 = p1; else for (p0 = 0.0f, g = 0; g < zj.G; g++) p0 += zpow[zip_bin(zj.fr[g], i)];
                for (p1 = 0.0f, g = 0; g < zj.G; g++) p1 += zpow[zip_bin(zj.fr[g], i + 1)];
                had = i;
            }
            pw = p0 + (p1 - p0) * (at - (float)i);
            if (pw < 1e-9f) { zre[k] = zim[k] = zre[ZN - k] = zim[ZN - k] = 0.0f; continue; }
            m = pw * fm_rsqrtf(pw) * zshape[k];
            rng_bi(&zp.r[hh]); pl = zp.r[hh].s;
            rng_bi(&zp.r[hh]); r2 = zp.r[hh].s;
            m *= 1.0f + zj.sh * ((float)(r2 & 0xFFFFu) - 32768.0f);
            pr = pl + ((uint32_t)(int32_t)((float)((int32_t)r2 >> 16) * zj.wd) << 16);
            pl >>= 21; pr >>= 21;                          /* (phases of noise: the table's own steps will do) */
            a = m * sint[(pl + TAB / 4) & (TAB - 1)]; b = m * sint[pl];
            c = m * sint[(pr + TAB / 4) & (TAB - 1)]; d = m * sint[pr];
            zre[k] = a - d; zim[k] = b + c;                /* the left channel in the real part, the right in the imaginary */
            zre[ZN - k] = a + d; zim[ZN - k] = c - b;
        }
    } else if (zj.stage == 2) PLAT_FAR(zip_fft)(zj.fl, hh);          /* the transform, a pass a slice */
    else if (zj.stage == 3) {                              /* into order */
        for (n = from; n < to; n++) {
            uint32_t a = (uint32_t)n, b = bitrev(a, 12);
            if (a < b) { float t = zre[a]; zre[a] = zre[b]; zre[b] = t; t = zim[a]; zim[a] = zim[b]; zim[b] = t; }
        }
    } else if (zj.stage == 4) {                            /* its size, near enough: the 16 bits keep 9 dB over it */
        float p = 1e-9f;
        for (n = hh * 7; n < zj.len; n += 14) {
            float a, b;
            zip_at(zj.st + n, &a, &b);
            p = fm_maxf(p, fm_maxf(fm_fabsf(a), fm_fabsf(b)));
        }
        zp.peak[hh] = p;
    } else {                                               /* the loop's samples */
        int16_t *bl = zbuf[zj.vi][zj.idx][0], *br = zbuf[zj.vi][zj.idx][1];
        float q15 = 1.0f / zv[zj.vi].lp[zj.idx].g;
        for (i = from; i < to; i++) {
            float a, b;
            zip_at(zj.st + i, &a, &b);
            if (i < zj.edge) {                             /* EDGE: into the seam, what came after the end */
                float x = ((float)i + 0.5f) / (float)zj.edge * 1.57079633f, wh = sin_r(x), wt = sin_r(x + 1.57079633f), c, d;
                zip_at(zj.st + zj.len + i, &c, &d);
                a = a * wh + c * wt; b = b * wh + d * wt;
            }
            bl[i] = (int16_t)clampf(a * q15, -32700.0f, 32700.0f);
            br[i >= zj.rot ? i - zj.rot : i + zj.len - zj.rot] = (int16_t)clampf(b * q15, -32700.0f, 32700.0f);
        }
    }
}
static void zip_job(void)
{
    half[0] = half[1] = 1u;
    if (zj.stage == 1) {
        int top = clampi((int)fm_minf(zj.cut + 1.0f, (float)(ZIP_BINS - 1) / zj.step + 1.0f), 1, ZN / 2);       /* nothing from here on */
        zp.a = zj.k; zp.b = zj.k < top && zj.k + 256 < ZN / 2 ? zj.k + 256 : ZN / 2;
        both(zip_part);
        zj.k = zp.b;
        if (zj.k >= ZN / 2) zj.stage = 2;
    } else if (zj.stage == 2) {
        both(zip_part);
        zj.fl >>= 2;
        if (zj.fl < 4) zj.stage = 3;
    } else if (zj.stage == 3) {
        zp.a = zj.i; zp.b = zj.i + 2048;
        both(zip_part);
        zj.i = zp.b;
        if (zj.i >= ZN) { zj.i = 0; zj.stage = 4; }
    } else if (zj.stage == 4) {
        both(zip_part);
        zv[zj.vi].lp[zj.idx].g = fm_maxf(zp.peak[0], zp.peak[1]) * 2.8f / 32000.0f;
        zj.stage = 5;
    } else {
        int n = zj.i < zj.edge ? 160 : 384;
        zp.a = zj.i; zp.b = zj.i + n < zj.len ? zj.i + n : zj.len;
        both(zip_part);
        zj.i = zp.b;
        if (zj.i >= zj.len) { zj.stage = 0; zip_swap(); }
    }
}
static void zip_start(zv_t *v, int note, float vel)
{
    if (zj.stage && &zv[zj.vi] == v) zj.stage = 0;         /* a loop being made for the note before: never mind it */
    v->active = 1; v->pend = v->fade = 0;
    v->note = note; v->target = v->pitch = v->on = (float)note;
    v->vel = vel; v->gain = 1.0f - P[ZI_VELOCITY] * 0.01f * (1.0f - vel);
    v->amp.v = 0.0f; v->amp.st = A_ATT;
    v->has = 0; v->want = 1; v->ci = 0; v->xf = 1.0f; v->onset = 0; v->seam = 0; v->since = 0; v->tick = 0;
    v->pos = P[ZI_POSITION] * 0.01f;
    v->kl = v->kr = v->ll = v->lr = 0.0f;
    v->inv = 0.0f;
    v->fl.s[0] = v->fl.s[1] = v->fl.s[2] = v->fl.s[3] = v->fr.s[0] = v->fr.s[1] = v->fr.s[2] = v->fr.s[3] = 0.0f;
}
static void zip_cmd(int kind, int vi, int note, float vel)
{
    zv_t *v = &zv[vi];
    int was = v->active;
    if (kind == V_GLIDE) { v->target = (float)note; v->note = note; return; }
    if (kind == V_RELEASE) { if (v->pend) v->pendoff = 1; else env_gate(&v->amp, 0); return; }
    if (kind == V_KILL) { v->active = v->pend = 0; v->amp.st = A_IDLE; v->amp.v = 0.0f; return; }
    if (vel < 0.0f) { v->note = note; v->target = v->on = (float)note; if (!(P[ZI_GLIDE] > 0.0f && was)) v->pitch = (float)note; return; }
    newest = vi;
    if (was && P[ZI_GLIDE] > 0.0f && vm.n == 1 && !v->pend) {
        v->note = note; v->target = v->on = (float)note; v->vel = vel; v->gain = 1.0f - P[ZI_VELOCITY] * 0.01f * (1.0f - vel);
        env_gate(&v->amp, 1); v->want = 1;
        return;
    }
    if (was && v->amp.v > 1e-3f) { v->pend = 1; v->pendnote = note; v->pendvel = vel; v->pendoff = 0; if (!v->fade) v->fade = 5; return; }
    zip_start(v, note, vel);
}
static void zip_apply(int fresh)
{
    static float was[MAXP];
    static const unsigned char FRAME[] = {ZI_SOURCE, ZI_POSITION, ZI_SPRAY, ZI_GRAINS, ZI_BLUR, ZI_TRACK, ZI_TILT, ZI_SHIMMER, ZI_LOW, ZI_HIGH, ZI_PHASE, ZI_WIDTH,
                                          ZI_LOOP, ZI_LOOP_START, ZI_PITCH_MODE, ZI_RATIO, ZI_EDGE, ZI_SPREAD};
    unsigned i, moved = 0;
    int k;
    env_set(&zc.e, P[ZI_ATTACK] * 0.001f, P[ZI_DECAY] * 0.001f, P[ZI_SUSTAIN] * 0.01f, P[ZI_RELEASE] * 0.001f);
    zc.len = clampi((int)P[ZI_LOOP], 64, ZIP_LOOP);
    zc.edge = clampi((int)(P[ZI_EDGE] * 0.005f * (float)zc.len + 0.5f), 0, 1024);
    zc.rot = (int)(P[ZI_SPREAD] * 0.0025f * (float)zc.len + 0.5f);
    zc.mode = clampi((int)P[ZI_PITCH_MODE], 0, 2);
    if (fresh || P[ZI_TILT] != zc.tilt || P[ZI_LOW] != zc.lo || P[ZI_HIGH] != zc.hi) {
        float rh;
        zc.tilt = P[ZI_TILT]; zc.lo = P[ZI_LOW]; zc.hi = P[ZI_HIGH];
        rh = 1.0f / zc.hi;
        for (k = 1; k < 2048; k++) {
            float f = (float)k * (SR / 4096.0f), a = zc.lo / f, b = f * rh, m;
            a *= a; a *= a; b *= b; b *= b;
            m = 1.0f / ((1.0f + a) * (1.0f + b));
            zshape[k] = zc.tilt != 0.0f ? m * fm_exp2f(zc.tilt * 0.01f * fm_log2f(f * 0.001f)) : m;
        }
    }
    for (i = 0; i < sizeof FRAME; i++) if (P[FRAME[i]] != was[FRAME[i]]) moved = 1;
    for (i = 0; i < MAXP; i++) was[i] = P[i];
    if (moved) zc.gen++;
    vol_to = fm_db2lin(P[ZI_VOLUME] - 8.0f);
    if (fresh) {
        zj.stage = 0;
        for (k = 0; k < ZIP_VOICES; k++) { zv[k].active = zv[k].pend = 0; zv[k].amp.st = A_IDLE; zv[k].amp.v = 0.0f; }
        vm_setup(fm_minf(P[ZI_VOICES], (float)ZIP_VOICES), (int)P[ZI_VOICE_MODE]);
    }
}
static inline float zip_read(const int16_t *x, int len, int i1, float f)
{
    int i0 = i1 > 0 ? i1 - 1 : len - 1, i2 = i1 + 1 >= len ? 0 : i1 + 1, i3 = i2 + 1 >= len ? 0 : i2 + 1;
    float p0 = (float)x[i0], p1 = (float)x[i1], p2 = (float)x[i2], p3 = (float)x[i3];
    return p1 + 0.5f * f * (p2 - p0 + f * (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3 + f * (3.0f * (p1 - p2) + p3 - p0)));
}
/* a chunk of a loop into (add 0) or onto l, r, its gain going g0 -> g1; the bit i of the result: it wrapped after sample i */
static uint32_t zip_play(zl_t *lp, const int16_t (*b)[ZIP_LOOP], float rate, float g0, float g1, int add, float *l, float *r)
{
    int i, len = lp->len, i1 = (int)lp->pos;
    float g = g0 * lp->g, dg = (g1 - g0) * lp->g * (1.0f / CH), pos = lp->pos, fl = (float)len;
    uint32_t w = 0;
    if (!add) for (i = 0; i < CH; i++) l[i] = r[i] = 0.0f;
    if (rate == 1.0f && pos == (float)i1) {
        for (i = 0; i < CH; i++) {
            l[i] += (float)b[0][i1] * g; r[i] += (float)b[1][i1] * g;
            g += dg;
            if (++i1 >= len) { i1 = 0; w |= 1u << i; }
        }
        lp->pos = (float)i1;
        return w;
    }
    for (i = 0; i < CH; i++) {
        float f;
        i1 = (int)pos; f = pos - (float)i1;
        l[i] += zip_read(b[0], len, i1, f) * g; r[i] += zip_read(b[1], len, i1, f) * g;
        g += dg;
        pos += rate;
        if (pos >= fl) { do pos -= fl; while (pos >= fl); w |= 1u << i; }
    }
    lp->pos = pos;
    return w;
}
static struct { float gk, grit; int filt; } zh;
static void zip_half(int hh)
{
    const float gk = zh.gk, grit = zh.grit;
    const int filt = zh.filt;
    float l[CH], r[CH], *L = hl[hh], *R = hr[hh];
    int t, i;
    for (t = 0; t < ZIP_VOICES; t++) {
        zv_t *v = &zv[t];
        uint32_t wrapped;
        float g0 = 1.0f, g1 = 1.0f;
        if (!(half[hh] >> t & 1u)) continue;
        v->pitch += (v->target - v->pitch) * gk;
        zip_tune(v);
        if (!v->has) { v->since += CH; continue; }
        if (v->pend) { drop[t] = 0; g0 = (float)v->fade * 0.2f; g1 = (float)(v->fade - 1) * 0.2f; }
        else if (drop[t]) { g0 = (float)drop[t] * (1.0f / DROP); g1 = (float)--drop[t] * (1.0f / DROP); }
        if (v->xf >= 1.0f)
            wrapped = zip_play(&v->lp[v->ci], (const int16_t(*)[ZIP_LOOP])zbuf[t][v->ci], zip_rate(v, v->lp[v->ci].len), 1.0f, 1.0f, 0, l, r);
        else {
            float x0 = v->xf, x1 = fm_minf(1.0f, x0 + v->xfi);
            int o = v->ci, n = o ^ 1;
            wrapped = zip_play(&v->lp[o], (const int16_t(*)[ZIP_LOOP])zbuf[t][o], zip_rate(v, v->lp[o].len), sin_r((1.0f - x0) * 1.57079633f), sin_r((1.0f - x1) * 1.57079633f), 0, l, r);
            zip_play(&v->lp[n], (const int16_t(*)[ZIP_LOOP])zbuf[t][n], zip_rate(v, v->lp[n].len), sin_r(x0 * 1.57079633f), sin_r(x1 * 1.57079633f), 1, l, r);
            v->xf = x1;
            if (x1 >= 1.0f) v->ci = n;
        }
        if (grit > 0.0f) {                                 /* fewer bits, and the seam's step again, dying away */
            float q = fm_exp2f(9.0f * grit - 15.0f), rq = 1.0f / q;
            for (i = 0; i < CH; i++) {
                float a = l[i], b = r[i];
                if (grit > 0.02f) { a = (float)(int32_t)(a * rq + (a < 0.0f ? -0.5f : 0.5f)) * q; b = (float)(int32_t)(b * rq + (b < 0.0f ? -0.5f : 0.5f)) * q; }
                if (v->seam) { v->kl = (a - v->ll) * grit * 1.5f; v->kr = (b - v->lr) * grit * 1.5f; v->seam = 0; }
                v->ll = a; v->lr = b;
                if (wrapped >> i & 1u) v->seam = 1;
                l[i] = a + v->kl; r[i] = b + v->kr;
                v->kl *= 0.82f; v->kr *= 0.82f;
            }
        }
        if (filt) {
            float G4, comp, inv, G0 = v->fl.G, inv0 = v->inv, comp0 = v->comp, dG, di, dc;
            lad_set(&v->fl, clampf(P[ZI_CUTOFF] * fm_exp2f(P[ZI_ENV_AMT] * 0.06f * v->amp.v), 20.0f, 20000.0f), P[ZI_RESO] * 0.01f);
            v->fr.G = v->fl.G; v->fr.k = v->fl.k;
            G4 = v->fl.G * v->fl.G; G4 *= G4; comp = 1.0f + 0.5f * v->fl.k; inv = 1.0f / (1.0f + v->fl.k * G4);
            if (v->inv <= 0.0f) { G0 = v->fl.G; inv0 = inv; comp0 = comp; }
            v->inv = inv; v->comp = comp;
            dG = (v->fl.G - G0) * (1.0f / CH); di = (inv - inv0) * (1.0f / CH); dc = (comp - comp0) * (1.0f / CH);        /* in a line over the chunk: steps would tick */
            v->fl.G = v->fr.G = G0;
            for (i = 0; i < CH; i++) {
                v->fl.G = v->fr.G = G0 += dG; inv0 += di; comp0 += dc;
                l[i] = lad_run(&v->fl, tanh_q(l[i]) * comp0, inv0); r[i] = lad_run(&v->fr, tanh_q(r[i]) * comp0, inv0);
            }
        }
        for (i = 0; i < CH; i++) {
            float a = env_next(&v->amp, &zc.e) * v->gain;
            if (v->onset < 96) a *= (float)v->onset++ * (1.0f / 96.0f);
            if (g0 < 1.0f || g1 < 1.0f) a *= g0 + (g1 - g0) * (float)i * (1.0f / CH);
            L[i] += l[i] * a; R[i] += r[i] * a;
        }
        v->since += CH;
        if (v->pend) v->fade--;
        else if (v->amp.st == A_IDLE || g1 <= 0.0f) { v->active = 0; vm.v[t].active = 0; }
    }
}
static int two_acid(void);               /* the second track plays, with ACID: a slice less (two.h) */
static void zip_render(float *L, float *R)
{
    static const float Q[18] = {0.0625f, 0.0833333f, 0.125f, 0.1875f, 0.1666667f, 0.25f, 0.375f, 0.3333333f, 0.5f, 0.75f, 0.6666667f, 1.0f, 1.5f, 1.3333333f, 2.0f, 3.0f, 4.0f, 8.0f};
    int t, i, j, act = 0, rm = (int)P[ZI_REFRESH], filt = P[ZI_CUTOFF] < 19900.0f || P[ZI_ENV_AMT] != 0.0f || P[ZI_RESO] > 0.0f;
    float every = rm == 1 ? P[ZI_REFRESH_HOPS] * 1024.0f : Q[clampi((int)P[ZI_REFRESH_NOTE], 0, 17)] * 60.0f / bpm * SR, grit = P[ZI_GRIT] * 0.01f;
    float gk = P[ZI_GLIDE] > 0.0f ? 1.0f - fm_expf(-(float)CH / SR * 3000.0f / P[ZI_GLIDE]) : 1.0f;
    for (t = 0; t < ZIP_VOICES; t++) act += zv[t].active;
    if (!zj.stage) {                                       /* the next loop to make: a new note's first, then whoever waited longest */
        zv_t *best = 0;
        for (t = 0; t < ZIP_VOICES; t++) {
            zv_t *v = &zv[t];
            if (!v->active || v->pend) continue;
            if (v->has && rm && (float)v->since >= every) v->want = 1;
            if (v->has && v->gen != zc.gen && v->since >= 1024u && !v->want) v->want = 2;
            if (!v->want || (v->has && v->xf < 1.0f)) continue;
            if (!best || (!v->has && best->has) || (v->has == best->has && v->since > best->since)) best = v;
        }
        if (best) zip_grab(best, (int)(best - zv), best->want == 1 || rm);
    }
    if (zj.stage && !zv[zj.vi].active) zj.stage = 0;
    act = 0;
    for (t = 0; t < ZIP_VOICES; t++) act += zv[t].active;
    i = (act < 3 ? 3 : 2) - two_acid() - (zj.stage ? behind() : 0);     /* slices a chunk: what the voices leave time for, */
    if (i <= 0) { i = zj.idle; zj.idle ^= 1; } else zj.idle = 0;        /* and every other chunk one at least */
    for (; i > 0 && zj.stage; i--) zip_job();
    {
        uint32_t m = 0u;
        for (t = 0; t < ZIP_VOICES; t++) if (zv[t].active) m |= 1u << t;
        halves(m);
        zh.gk = gk; zh.grit = grit; zh.filt = filt;
        both(zip_half);
        halves_add(L, R);
    }
    for (t = 0; t < ZIP_VOICES; t++) {   /* (these touch what both halves read) */
        zv_t *v = &zv[t];
        if (v->active && v->pend && v->fade <= 0) { j = v->pendoff; zip_start(v, v->pendnote, v->pendvel); if (j) env_gate(&v->amp, 0); }
    }
    dsp_view.voices = act;
}

/* ------------------------------------------------------------------ COIL ---
 * Springs tuned to notes: pump COIL's dispersive waveguides (CoilEngine.hpp, Voice) in single precision.
 *
 * A spring is a loop one cycle of the note long: a delay, a cascade of up to 80 allpasses (the dispersion, whose stretched
 * partials are the clang) and a low-pass at the spring's transition (about 4.3 kHz). HARMONIC takes the dispersion out and
 * opens the low-pass: a clean string. What makes it fit here: nothing passes the loop above its low-pass, so each voice
 * runs its loops at the lowest rate that holds them (SR / 4, SR / 2 or SR). At SR / 4 the 80 sections cost what 20 would,
 * and each is 4x less stretched, so its state is three floats. The voices of a rate are summed, then brought up to SR
 * together. The part of the sound above the transition (the high path) is one loop a voice at SR, where the plugin has one
 * a spring. Left out: the digital models, the TANK, the bow, the modulation matrix. */
#define COIL_LANES 3
#define COIL_SECT 80
#define COIL_LINE 2048                  /* a loop's delay (a power of two): 29 Hz at SR with the widest spread */
#define COIL_HF 32
#define COIL_FADE 6                     /* chunks */
#define COIL_LOAD 52                    /* sections a sample a voice, all its springs' together: what four voices leave time for */
#define COIL_LAG 8                      /* the fractional read: 8-point Lagrange, whose gain is never over 1 (a windowed sinc's
                                         * ripple is, and a partial that gains a hair a pass never dies), and room to shift it */
#define COIL_TAPS (COIL_LAG + 2)
#define COIL_UP 12                      /* taps a phase of the way back up to SR */

typedef struct { float w1, w2, w3, w4, v; } csec_t;    /* at SR; below it a section's state is its last two outputs, w1 and w2 */
typedef struct {
    int active, held, note, model, lanes, dec, sect, kint, hw, quiet;
    uint32_t w;                         /* where the loops write next */
    float freq, energy, vel, more, hz0, h0, t0, o0, s0, d0;     /* (.0: as the note was struck) */
    float dl[COIL_LANES], dlt[COIL_LANES], g[COIL_LANES], gt[COIL_LANES];     /* now and where they glide to */
    float ap[COIL_LANES], apt[COIL_LANES], et[COIL_LANES];
    float b0[COIL_LANES], b1[COIL_LANES], b2[COIL_LANES], a1[COIL_LANES], a2[COIL_LANES], ic1[COIL_LANES], ic2[COIL_LANES], dc[COIL_LANES];
    float pl[COIL_LANES], pr[COIL_LANES], kg[COIL_LANES], per[COIL_LANES], cw[COIL_LANES], sw[COIL_LANES];
    float dh, gh, nh, nhc, hin, hs, hlp;     /* the high path */
    float bt, bamp, batt, bcr, bcrk, bth, bthk;                                /* the kick: its age and its envelopes */
    uint32_t bph, binc;
    float wf[COIL_LANES], wo[COIL_LANES], wt[COIL_LANES], ws[COIL_LANES];     /* the wobble: from, to, where, how fast */
    int fade, pend, pendnote, pendoff;  /* taken for another note while it rings: chunks left of its fade, then that note */
    float pendvel;
    int wait;                           /* silent, its note (pend) to start when a block has room */
} cv_t;
static int coil_room;                   /* springs that may still be set up in this block: it takes a good part of one each, so a chord is spread over two */
static cv_t cvv[COIL_VOICES];
#define cline zcmem.coil                /* the loops' delays: in ZIP's loop memory */
static float chf[COIL_VOICES][COIL_LINE] POOL;
static csec_t csec[COIL_VOICES][COIL_LANES][COIL_SECT + 1] POOL;
static float chs[COIL_VOICES][COIL_HF + 1];
static float cfir[65][COIL_LAG], cupf[4][COIL_UP];
static float cbus[2][2][COIL_UP - 1 + CH];             /* SR / 2 and SR / 4, left and right, with the last inputs in front */
static struct { float voices, bend, lfo, hp[2][2], pk[2][2], ha1, ha2, ha3, hk, pa1, pa2, pa3, pk1, pg, glide, ak; rng_t rng; } cc;

static const float COIL_TRAVEL[4][3] = { { 0.0165f, 0.0205f, 0 }, { 0.0140f, 0.0176f, 0.0213f }, { 0.0091f, 0.0112f, 0 }, { 0.0222f, 0.0268f, 0.0311f } };
static const float COIL_PAN[4][3] = { { -1, 1, 0 }, { -1, 0, 1 }, { -1, 1, 0 }, { -1, 0.15f, 1 } };
static const float COIL_DET[3] = { -0.018f, 0.014f, -0.006f };

static float coil_atan(float t)          /* abs 2e-7 */
{
    float a = fm_fabsf(t), o = 0.0f, z, s = t < 0.0f ? -1.0f : 1.0f;
    if (a > 2.41421356f) { o = 1.57079633f; a = -1.0f / a; }
    else if (a > 0.41421356f) { o = 0.785398163f; a = (a - 1.0f) / (a + 1.0f); }
    z = a * a;
    return s * (o + a + a * z * (-0.333329491539f + z * (0.199777106478f + z * (-0.138776856032f + z * 0.0805374449538f))));
}
static float coil_lag(float w, int k, float eta, float a)       /* a stretched section's phase lag at w */
{
    float phi = (float)k * w + w - 2.0f * coil_atan(eta * fm_sinf(w) / (1.0f + eta * fm_cosf(w)));
    return phi - 2.0f * coil_atan(a * fm_sinf(phi) / (1.0f + a * fm_cosf(phi)));
}
/* the loop's low-pass at the voice's rate rs: poles where an analog Butterworth's would land, zeros so its gain is that of
 * the plugin's (a trapezoidal one at SR): flat at 0, and the same at 3/4 of the cut. A plain one at rs would damp the partials
 * far less, and the clang would never die. Sets the lag and the loss at w (rad / sample at rs) */
static void coil_loop(cv_t *v, int l, float cut, float rs, float w, float *lag, float *mag)
{
    float w0 = FM_TWO_PI * cut / rs, r = fm_expf(-0.70710678f * w0), a1 = -2.0f * r * fm_cosf(0.70710678f * w0), a2 = r * r;
    float A0 = (1.0f + a1 + a2) * (1.0f + a1 + a2), A1 = (1.0f - a1 + a2) * (1.0f - a1 + a2), A2 = -4.0f * a2;
    float g = 1.0f / fm_tanf(FM_PI * cut / SR), q1[2], q2[2], y[2], det, B1, B2, W, c, n;
    if (rs > 0.9f * SR) {                /* at SR: the plugin's own */
        float k = 1.0f / (1.0f + 1.41421356f * g + g * g);
        v->b0[l] = v->b2[l] = k; v->b1[l] = 2.0f * k; a1 = 2.0f * (1.0f - g * g) * k; a2 = (1.0f - 1.41421356f * g + g * g) * k;
    } else {
        float f = 0.75f, u = fm_sinf(0.5f * f * w0), t = fm_tanf(FM_PI * cut * f / SR) * g, q0;
        q1[0] = 1.0f; q2[0] = 4.0f; y[0] = A1 + 4.0f * A2;       /* flat at 0 (or it bulges over 1 there, and rings for ever) */
        q1[1] = u * u; q0 = 1.0f - q1[1]; q2[1] = 4.0f * q0 * q1[1];
        t *= t; y[1] = (A0 * q0 + A1 * q1[1] + A2 * q2[1]) / (1.0f + t * t) - A0 * q0;
        det = q1[0] * q2[1] - q1[1] * q2[0];
        B1 = fm_maxf(0.0f, (y[0] * q2[1] - y[1] * q2[0]) / det); B2 = (q1[0] * y[1] - q1[1] * y[0]) / det;
        c = 1.0f + a1 + a2; n = fm_sqrtf(B1); W = 0.5f * (c + n);
        v->b0[l] = 0.5f * (W + fm_sqrtf(fm_maxf(0.0f, W * W + B2))); v->b1[l] = 0.5f * (c - n); v->b2[l] = -0.25f * B2 / v->b0[l];
        c /= v->b0[l] + v->b1[l] + v->b2[l]; v->b0[l] *= c; v->b1[l] *= c; v->b2[l] *= c;
    }
    v->a1[l] = a1; v->a2[l] = a2;
    {   /* H at w */
        float c1 = fm_cosf(w), s1 = fm_sinf(w), c2 = c1 * c1 - s1 * s1, s2 = 2.0f * s1 * c1;
        float nr = v->b0[l] + v->b1[l] * c1 + v->b2[l] * c2, ni = v->b1[l] * s1 + v->b2[l] * s2, dr = 1.0f + a1 * c1 + a2 * c2, di = a1 * s1 + a2 * s2;
        *lag = coil_atan(ni / nr) - coil_atan(di / dr);
        *mag = fm_sqrtf((nr * nr + ni * ni) / (dr * dr + di * di));
    }
}
/* the settings at this pitch; fresh: a note starts (its rate and its sections are chosen here and stay) */
static void coil_design(cv_t *v, int fresh)
{
    const float *t, *pan;
    float h = P[CO_HARMONIC] * 0.01f, sp = P[CO_SPREAD] * 0.01f, ten = P[CO_TENSION] * 0.01f;
    float fc = 4350.0f * fm_exp2f(0.286881148f * ten), ls = fm_exp2f(-0.22f * ten);
    float a0 = 0.54f - 0.07f * ten + 0.001f * P[CO_DRIP], disp0 = (1.0f + a0) / (1.0f - a0);
    float t60 = v->held ? P[CO_DECAY] : fm_minf(P[CO_DECAY], P[CO_RELEASE]);
    float thin = fm_clampf((0.46f * fc - v->freq) / (0.23f * fc), 0.0f, 1.0f), tone = fm_exp2f(0.016f * P[CO_TONE]) * (1.0f + 3.0f * h);
    float gm = 0.0f, rs, cut[COIL_LANES], a[COIL_LANES], per[COIL_LANES], cmax = 0.0f, hl;
    int l;
    if (fresh) v->model = clampi((int)P[CO_MODEL], 0, 3);        /* a ringing note keeps the tank it was struck in */
    t = COIL_TRAVEL[v->model]; pan = COIL_PAN[v->model];
    if (fresh) v->lanes = t[2] > 0.0f ? 3 : 2;
    for (l = 0; l < v->lanes; l++) gm += fm_log2f(t[l] / t[0]) / (float)v->lanes;
    for (l = 0; l < v->lanes; l++) {
        float r = fm_exp2f(sp * (fm_log2f(t[l] / t[0]) - gm)), d = disp0 * fm_powf(t[l] * ls * 50.0f, 0.8f);
        per[l] = SR / v->freq * r;
        a[l] = fm_clampf((d - 1.0f) / (d + 1.0f), 0.10f, 0.82f) * (1.0f - h) * thin;
        cut[l] = fm_minf(0.45f * SR, fm_maxf(fc * (1.0f + COIL_DET[l]) * tone, 8.0f * v->freq / r));
        cmax = fm_maxf(cmax, cut[l]);
    }
    if (fresh) {
        v->dec = cmax < 0.455f * SR * 0.25f ? 4 : cmax < 0.455f * SR * 0.5f ? 2 : 1;
        v->more = 1.0f;
    }
rate:
    if (fresh) v->kint = v->dec == 1 ? 3 : 1;
    rs = SR / (float)v->dec;
    if (fresh) v->sect = COIL_SECT;
    for (l = 0; l < v->lanes; l++) {     /* the transition: where the section's delay turns the phase by half a cycle */
        float w = FM_TWO_PI * fc * (1.0f + COIL_DET[l]) / rs, x = 0.5f * ((float)(v->kint + 1) * w - FM_PI), tn = fm_tanf(x);
        v->et[l] = fm_clampf(tn / (fm_sinf(w) - tn * fm_cosf(w)), -0.95f, 0.95f);
        if (fresh) {
            float dc = ((float)v->kint + (1.0f - v->et[l]) / (1.0f + v->et[l])) * (1.0f - a[l]) / (1.0f + a[l]);
            int m = (int)(0.7f * per[l] / (float)v->dec / dc);
            if (m < v->sect) v->sect = m;
        }
    }
    if (fresh) {
        int most;
        v->sect = (int)((float)v->sect * (1.0f - h) * thin + 0.5f);
        if (v->dec == 1 && v->sect * v->lanes > COIL_LOAD * 2 / 3) { v->dec = 2; goto rate; }      /* bright, with many sections: what is over 10 kHz goes */
        most = COIL_LOAD * v->dec / v->lanes;
        if (v->sect > most) { v->more = (float)v->sect / (float)most; v->sect = most; }         /* fewer, each bending the phase that much more */
    }
    if (v->more > 1.0f)
        for (l = 0; l < v->lanes; l++) {
            float x = (1.0f + a[l]) / (1.0f - a[l]), k = 0.5f * (x - 1.0f / x) * v->more;
            x = k + fm_sqrtf(k * k + 1.0f);
            a[l] = (x - 1.0f) / (x + 1.0f);
        }
again:
    for (l = 0; l < v->lanes; l++) {
        float p = per[l] / (float)v->dec, w = FM_TWO_PI / p, g, lp, mag, d;
        coil_loop(v, l, fm_minf(cut[l], 0.47f * rs), rs, w, &lp, &mag);                  /* the low-pass at the note: its lag, */
        d = p - ((float)v->sect * coil_lag(w, v->kint, v->et[l], a[l]) + lp) / w;
        if (d < (float)COIL_TAPS && v->sect > 0) {
            if (fresh) { v->sect--; goto again; }
            {   /* HARMONIC or TENSION turned while it rings: its sections stay, so it takes only as much as still fits, in tune */
                float lo = a[l], hi = 0.9f;
                int k;
                for (k = 0; k < 9; k++) {
                    float mid = 0.5f * (lo + hi);
                    d = p - ((float)v->sect * coil_lag(w, v->kint, v->et[l], mid) + lp) / w;
                    if (d < (float)COIL_TAPS) lo = mid; else hi = mid;
                }
                a[l] = hi; d = p - ((float)v->sect * coil_lag(w, v->kint, v->et[l], hi) + lp) / w;
            }
        }
        v->per[l] = per[l]; v->cw[l] = fm_cosf(w); v->sw[l] = fm_sinf(w);
        v->dlt[l] = fm_clampf(d, (float)(COIL_TAPS / 2 + 1), (float)(COIL_LINE - 64));
        v->apt[l] = a[l];
        v->gt[l] = fm_minf(0.99995f, fm_exp2f(-9.96578428f * per[l] / SR / t60) / mag);     /* and its loss, made up */
        d = (pan[l] + 1.0f) * 0.785398163f;
        g = 0.6f * fm_sqrtf(2.0f / (float)v->lanes);
        v->pl[l] = g * fm_cosf(d); v->pr[l] = g * fm_sinf(d);
    }
    hl = 1.24f * SR / v->freq;
    v->dh = fm_clampf(hl - (float)COIL_HF * 3.44444444f - 1.0f, 2.0f, (float)(COIL_LINE - 8));
    v->gh = fm_exp2f(-24.9144607f * hl / SR / t60);
    v->hin = 0.5f * thin * (1.0f - h);
    v->nh = 0.35f * fm_sqrtf(fm_sqrtf(1.0f - v->gh * v->gh)) * fm_sqrtf(2.0f / (float)v->lanes) * (v->lanes == 3 ? 1.35f : 1.0f) * (1.0f - h) * thin;
    if (fresh) v->nhc = v->nh;
    if (fresh)
        for (l = 0; l < v->lanes; l++) { v->dl[l] = v->dlt[l]; v->g[l] = v->gt[l]; v->ap[l] = v->apt[l]; }
}
static float coil_hz(int note, int vi) { return fm_clampf(440.0f * fm_exp2f(((float)note + 12.0f * P[CO_OCTAVE] + vm.bend * P[CO_BEND] + vm.lfo + vm.sl[vi] - 69.0f) * (1.0f / 12.0f)), 30.0f, 4300.0f); }
static void coil_clear(int i)
{
    cv_t *v = &cvv[i];
    int l, k;
    for (l = 0; l < COIL_LANES; l++) {
        for (k = 0; k < COIL_LINE; k++) cline[i][l][k] = 0.0f;
        for (k = 0; k <= COIL_SECT; k++) csec[i][l][k].w1 = csec[i][l][k].w2 = csec[i][l][k].w3 = csec[i][l][k].w4 = csec[i][l][k].v = 0.0f;
        v->ic1[l] = v->ic2[l] = v->dc[l] = 0.0f;
    }
    for (k = 0; k < COIL_LINE; k++) chf[i][k] = 0.0f;
    for (k = 0; k <= COIL_HF; k++) chs[i][k] = 0.0f;
    v->hlp = 0.0f; v->hs = 0.0f; v->energy = 0.0f; v->w = 0; v->hw = 0;
}
/* the same note again adds its kick to the ringing spring, if nothing the spring is built from has moved */
static int coil_same(const cv_t *v)
{
    return v->model == clampi((int)P[CO_MODEL], 0, 3) && v->hz0 == coil_hz(v->note, (int)(v - cvv)) && v->h0 == P[CO_HARMONIC] && v->t0 == P[CO_TENSION] && v->o0 == P[CO_TONE] && v->s0 == P[CO_SPREAD] && v->d0 == P[CO_DRIP];
}
static int coil_turn, coil_nth;            /* (the waiting ones are numbered as they came) */
static int coil_first(void) { int i, m = 0; for (i = 0; i < COIL_VOICES; i++) if (cvv[i].active && cvv[i].wait && (!m || cvv[i].wait < m)) m = cvv[i].wait; return m; }
static int coil_waits(void) { int i; for (i = 0; i < COIL_VOICES; i++) if (cvv[i].active && cvv[i].wait) return 1; return 0; }
static void coil_cmd(int kind, int voice, int note, float vel)
{
    cv_t *v = &cvv[voice];
    int l, was = v->active, dec = v->dec, sect = v->sect, model = v->model;
    if (kind == V_RELEASE) {
        if (v->pend) v->pendoff = 1;
        else { v->held = 0; if (was) coil_design(v, 0); }
        return;
    }
    if (kind == V_KILL) { v->active = v->pend = v->fade = v->wait = 0; return; }
    if (vel < 0.0f) vel = 0.8f;
    if (was && !(note == v->note && !v->pend && coil_same(v))) {      /* it rings at another pitch or in another tank: down first (4 ms) */
        v->pend = 1; v->pendnote = note; v->pendvel = vel; v->pendoff = 0;
        if (!v->fade && !v->wait) v->fade = COIL_FADE;
        return;
    }
    if (!was) {
        if (coil_room <= 0 || (!coil_turn && coil_waits())) { v->active = v->pend = 1; v->wait = ++coil_nth; v->pendnote = note; v->pendvel = vel; v->pendoff = 0; v->energy = 0.0f; return; }
        coil_room--;
    }
    newest = voice; dsp_view.cnote[voice] = (uint8_t)clampi(note, 0, 127); dsp_view.chit[voice]++;
    v->note = note; v->freq = coil_hz(note, (int)(v - cvv)); v->held = 1; v->vel = vel; v->quiet = 0;
    coil_design(v, 1);
    if (!was || dec != v->dec || sect != v->sect || model != v->model) coil_clear(voice);
    for (l = 0; l < COIL_LANES; l++)     /* the wobble goes on from note to note; the first time, from anywhere */
        if (v->ws[l] == 0.0f) { v->wf[l] = rng_bi(&cc.rng); v->wo[l] = rng_bi(&cc.rng); v->wt[l] = rng_uni(&cc.rng); v->ws[l] = (0.7f + 0.6f * rng_uni(&cc.rng)) * (float)CH / SR; }
    v->active = 1; v->pend = v->fade = 0;
    v->hz0 = v->freq; v->h0 = P[CO_HARMONIC]; v->t0 = P[CO_TENSION]; v->o0 = P[CO_TONE]; v->s0 = P[CO_SPREAD]; v->d0 = P[CO_DRIP];
    /* the kick: a crack of noise and a thump, a little different every time */
    v->bt = 0.0f;
    v->bamp = (1.0f - P[CO_VELOCITY] * 0.01f * (1.0f - vel)) * 1.2f;
    v->batt = 1.0f; v->bcr = 0.9f * (0.4f + 0.012f * P[CO_EXCITE]); v->bth = 0.8f * (1.6f - 0.012f * P[CO_EXCITE]);
    v->bcrk = fm_expf(-1.0f / (SR * (0.008f + 0.010f * rng_uni(&cc.rng)))); v->bthk = fm_expf(-1.0f / (SR * 0.035f));
    v->bph = 0; v->binc = (uint32_t)((120.0f + 90.0f * rng_uni(&cc.rng)) * (4294967296.0f / SR));
    for (l = 0; l < COIL_LANES; l++) v->kg[l] = 0.7f + 0.3f * rng_uni(&cc.rng);
}
static void coil_apply(int fresh)
{
    float g = fm_tanf(FM_PI * 70.0f / SR), fc = 4350.0f * fm_exp2f(0.00286881148f * P[CO_TENSION]);
    int i;
    cc.ha1 = 1.0f / (1.0f + g * (g + 1.41421356f)); cc.ha2 = g * cc.ha1; cc.ha3 = g * cc.ha2;
    g = fm_tanf(FM_PI * 0.5f * fc / SR);
    cc.pk1 = 1.0f / 0.8f; cc.pa1 = 1.0f / (1.0f + g * (g + cc.pk1)); cc.pa2 = g * cc.pa1; cc.pa3 = g * cc.pa2;
    cc.pg = 0.0125f * P[CO_DRIP] * cc.pk1;
    vol_to = fm_db2lin(P[CO_VOLUME] - 8.5f);
    if (fresh) {
        for (i = 0; i < COIL_VOICES; i++) cvv[i].active = cvv[i].pend = cvv[i].fade = cvv[i].wait = 0;
        vm_setup(fm_minf(P[CO_VOICES], (float)COIL_VOICES), M_POLY);
        cc.voices = P[CO_VOICES];
    } else if (cc.voices != P[CO_VOICES]) {     /* fewer or more: what rings is let go */
        cc.voices = P[CO_VOICES];
        for (i = 0; i < COIL_VOICES; i++) if (cvv[i].active) { cvv[i].held = 0; if (cvv[i].pend) cvv[i].pendoff = 1; }
        vm_setup(fm_minf(P[CO_VOICES], (float)COIL_VOICES), M_POLY);
    }
    for (i = 0; i < COIL_VOICES; i++) if (cvv[i].active && !cvv[i].wait) coil_design(&cvv[i], 0);
}
static void coil_init(void)
{
    int p, k;
    cc.rng.s = 0xC011A5u;
    cc.glide = 1.0f - fm_expf(-(float)CH / (0.03f * SR)); cc.ak = fm_expf(-1.0f / (0.0004f * SR));
    for (p = 0; p < 65; p++) {
        float d = (float)(COIL_LAG / 2 - 1) + (float)p / 64.0f;
        int j;
        for (k = 0; k < COIL_LAG; k++)
            for (cfir[p][k] = 1.0f, j = 0; j < COIL_LAG; j++)
                if (j != k) cfir[p][k] *= (d - (float)j) / (float)(k - j);
    }
    for (p = 0; p < 4; p++) {
        float s = 0.0f;
        for (k = 0; k < COIL_UP; k++) {  /* newest input last */
            float x = (float)k - (float)(COIL_UP / 2 - 1) - (float)p * 0.25f, u = x / (float)(COIL_UP / 2 + 0.25f);
            float y = fm_fabsf(x) < 1e-4f ? 0.96f : fm_sinf(0.96f * FM_PI * x) / (FM_PI * x);
            cupf[p][k] = fm_fabsf(u) >= 1.0f ? 0.0f : y * (0.42f + 0.5f * fm_cosf(FM_PI * u) + 0.08f * fm_cosf(2.0f * FM_PI * u)); s += cupf[p][k];
        }
        for (k = 0; k < COIL_UP; k++) cupf[p][k] /= s;
    }
}

/* the sections over n samples. Each is (a + D) / (1 + a D), D = z^-k T(z), T a one-pole allpass by e.
 * Below SR k is 1: an allpass of order 2, y = a (x - y2) + b (x1 - y1) + x2 with b = e (1 + a), whose past inputs are the
 * past outputs of the one before: s[0] is the cascade's input, and three go through at once in registers */
static void coil_sections1(csec_t *restrict s, int m, float *restrict x, int n, float a, float b)
{
    float x1 = s[0].w1, x2 = s[0].w2;
    int i;
    s[0].w1 = x[n - 1]; s[0].w2 = n > 1 ? x[n - 2] : x1;
    s++;
    for (; m >= 3; m -= 3, s += 3) {
        float p1 = s[0].w1, p2 = s[0].w2, q1 = s[1].w1, q2 = s[1].w2, r1 = s[2].w1, r2 = s[2].w2, l1 = r1, l2 = r2;
        for (i = 0; i < n; i++) {
            float in = x[i], p, q, r;
            p = a * (in - p2) + b * (x1 - p1) + x2; x2 = x1; x1 = in;
            q = a * (p - q2) + b * (p1 - q1) + p2; p2 = p1; p1 = p;
            r = a * (q - r2) + b * (q1 - r1) + q2; q2 = q1; q1 = q;
            r2 = r1; r1 = r;
            x[i] = r;
        }
        s[0].w1 = p1; s[0].w2 = p2; s[1].w1 = q1; s[1].w2 = q2; s[2].w1 = r1; s[2].w2 = r2;
        x1 = l1; x2 = l2;                /* the next one's past inputs: this one's outputs before these n */
    }
    for (; m > 0; m--, s++) {
        float p1 = s[0].w1, p2 = s[0].w2, l1 = p1, l2 = p2;
        for (i = 0; i < n; i++) {
            float in = x[i], p = a * (in - p2) + b * (x1 - p1) + x2;
            x2 = x1; x1 = in; p2 = p1; p1 = p; x[i] = p;
        }
        s[0].w1 = p1; s[0].w2 = p2; x1 = l1; x2 = l2;
    }
}
static void coil_sections3(csec_t *restrict s, int m, float *restrict x, int n, float a, float e)
{
    for (; m > 0; m--, s++) {
        float w1 = s->w1, w2 = s->w2, w3 = s->w3, w4 = s->w4, v = s->v;
        int i;
        for (i = 0; i < n; i++) {
            float w;
            v = e * (w3 - v) + w4;
            w = x[i] - a * v;
            w4 = w3; w3 = w2; w2 = w1; w1 = w;
            x[i] = a * w + v;
        }
        s->w1 = w1; s->w2 = w2; s->w3 = w3; s->w4 = w4; s->v = v;
    }
}
/* taps that read d samples ago at SR / D, with the slight loss of the plugin's cubic read at SR: it adds up, a pass at a
 * time, to a good part of how the top dies away. Returns the integer part */
static int coil_read(float d, int D, float *c)
{
    float ds = d * (float)D, f, q[4];
    int j, k, di = (int)d, is = (int)ds;
    f = ds - (float)is;
    q[0] = f * (-0.5f + f * (1.0f - 0.5f * f)); q[1] = 1.0f + f * f * (-2.5f + 1.5f * f);
    q[2] = f * (0.5f + f * (2.0f - 1.5f * f)); q[3] = f * f * (-0.5f + 0.5f * f);
    for (j = 0; j < COIL_TAPS; j++) c[j] = 0.0f;
    if (D == 1) { for (j = 0; j < 4; j++) c[COIL_TAPS / 2 - 2 + j] = q[j]; return di; }
    for (k = 0; k < 4; k++) {
        float x = (float)(is - 1 + k) / (float)D - (float)di;       /* where this one is, from -0.5 to 1.75 */
        int o = (int)(x + 4.0f) - 4, p = (int)((x - (float)o) * 64.0f + 0.5f);      /* (quarters: exactly on the table) */
        for (j = 0; j < COIL_TAPS; j++) { int m = j - 1 - o; if (m >= 0 && m < COIL_LAG) c[j] += q[k] * cfir[p][m]; }
    }
    return di;
}
static float cbx[2][2][CH / 2];         /* the second half's part of cbus */
static rng_t cr2[2] = {{0xC011u}, {0x5C011u}};
static HOT void coil_voice(int vi, int hh)
{
    cv_t *v = &cvv[vi];
    float *restrict L = hl[hh], *restrict R = hr[hh];
    rng_t *rg = &cr2[hh];
    float k[CH], y[CH], *oL, *oR, e = 0.0f, glide = cc.glide, kick = 0.0f;
    int D = v->dec, n = CH / D, l, i, j;
    float f0 = v->fade ? (float)v->fade * (1.0f / COIL_FADE) : 1.0f, fd = v->fade ? -(1.0f / COIL_FADE) / (float)n : 0.0f;
    if (D == 1) { oL = L; oR = R; }
    else if (hh) { oL = cbx[D >> 2][0]; oR = cbx[D >> 2][1]; }
    else { oL = cbus[D >> 2][0] + COIL_UP - 1; oR = cbus[D >> 2][1] + COIL_UP - 1; }
    /* the kick, at SR for the high path and at the loops' rate for them (noise of the same density: 1 / sqrt D) */
    if (v->bt < 0.25f) {
        float nz = D == 4 ? 0.5f : D == 2 ? 0.70710678f : 1.0f, ak = cc.ak;
        int hf = v->hin > 0.0f, w = v->hw;
        kick = 1.0f;
        for (i = 0; i < CH; i++) {
            float cr = rng_bi(rg) * (1.0f - v->batt) * v->bcr, th = sin_u(v->bph) * fm_minf(1.0f, v->bt * 1000.0f) * v->bth;
            if (i % D == 0) k[i / D] = v->bamp * (cr * nz + th);
            if (hf) chf[vi][(w + i) & (COIL_LINE - 1)] = v->bamp * (cr + th) * v->hin;       /* picked up below */
            v->batt *= ak; v->bcr *= v->bcrk; v->bth *= v->bthk; v->bph += v->binc; v->bt += 1.0f / SR;
        }
        v->hs = 1.0f;
    }
    for (l = 0; l < v->lanes; l++) {
        float *line = cline[vi][l], ic1 = v->ic1[l], ic2 = v->ic2[l], dc = v->dc[l], b0 = v->b0[l], b1 = v->b1[l], b2 = v->b2[l], a1 = v->a1[l], a2 = v->a2[l], g, pl = v->pl[l], pr = v->pr[l];
        float d, c[COIL_TAPS], f;
        int di, done;
        v->dl[l] += (v->dlt[l] - v->dl[l]) * glide; v->g[l] += (v->gt[l] - v->g[l]) * glide; v->ap[l] += (v->apt[l] - v->ap[l]) * glide;
        g = v->g[l];
        v->wt[l] += v->ws[l];
        if (v->wt[l] >= 1.0f) { v->wf[l] = v->wo[l]; v->wo[l] = rng_bi(rg); v->wt[l] = 0.0f; v->ws[l] = (0.7f + 0.6f * rng_uni(rg)) * (float)CH / SR; }
        f = v->wt[l]; f = f * f * (3.0f - 2.0f * f);
        d = v->dl[l] * (1.0f + 0.00004f * P[CO_WOBBLE] * (v->wf[l] + (v->wo[l] - v->wf[l]) * f));
        if (d < (float)(COIL_TAPS / 2 + 1)) d = (float)(COIL_TAPS / 2 + 1);
        di = coil_read(d, D, c);
        if (D > 1) {                     /* exactly no loss at the note itself: a hundredth of a dB is 10 dB a second at C6 */
            float zr = 1.0f, zi = 0.0f, sr = 0.0f, si = 0.0f;
            for (j = 0; j < COIL_TAPS; j++) { float t = zr * v->cw[l] - zi * v->sw[l]; sr += c[j] * zr; si += c[j] * zi; zi = zr * v->sw[l] + zi * v->cw[l]; zr = t; }
            zr = fm_rsqrtf(sr * sr + si * si);
            for (j = 0; j < COIL_TAPS; j++) c[j] *= zr;
        }
        /* c[TAPS/2 - 1] reads d samples ago, c[TAPS/2] one older; the newest tap is TAPS/2 - 1 newer */
        for (done = 0; done < n;) {
            int m = di - (COIL_TAPS / 2 - 1), at = (int)((v->w + (uint32_t)done - (uint32_t)di + (COIL_TAPS / 2 - 1)) & (COIL_LINE - 1));
            if (m > n - done) m = n - done;
            for (i = 0; i < m; i++, at = (at + 1) & (COIL_LINE - 1)) {
                float t;
                if (at >= COIL_TAPS - 1) {
                    const float *q = line + at;
                    t = c[3] * q[-3] + c[4] * q[-4] + c[5] * q[-5] + c[6] * q[-6];
                    if (D > 1) t += c[0] * q[0] + c[1] * q[-1] + c[2] * q[-2] + c[7] * q[-7] + c[8] * q[-8] + c[9] * q[-9];
                } else for (t = 0.0f, j = 0; j < COIL_TAPS; j++) t += c[j] * line[(at - j) & (COIL_LINE - 1)];
                e += fm_fabsf(t);
                y[i] = g * t;
                if (v->fade) t *= f0 + fd * (float)(done + i);
                oL[done + i] += pl * t; oR[done + i] += pr * t;
            }
            if (kick != 0.0f) for (i = 0; i < m; i++) y[i] += k[done + i] * v->kg[l];
            if (v->sect > 0) { if (v->kint == 1) coil_sections1(csec[vi][l], v->sect, y, m, v->ap[l], v->et[l] * (1.0f + v->ap[l])); else coil_sections3(csec[vi][l], v->sect, y, m, v->ap[l], v->et[l]); }
            for (i = 0; i < m; i++) {
                float v2 = b0 * y[i] + ic1;
                ic1 = b1 * y[i] - a1 * v2 + ic2; ic2 = b2 * y[i] - a2 * v2;
                dc += (v2 - dc) * 0.0000712f * (float)D;             /* only keeps DC out */
                line[(v->w + (uint32_t)(done + i)) & (COIL_LINE - 1)] = v2 - dc;
            }
            done += m;
        }
        v->ic1[l] = fm_flush(ic1); v->ic2[l] = fm_flush(ic2); v->dc[l] = fm_flush(dc);
    }
    v->w += (uint32_t)n;
    /* the high path: 1.24 periods through plain allpasses, high frequencies first */
    if (v->hs > 1e-8f) {
        float *b = chf[vi], f, gh = v->gh, lp = v->hlp, nh = v->nhc, dn = (v->nh - v->nhc) * (1.0f / CH), s2 = 0.0f;
        int di = (int)v->dh, w = v->hw, done, live = kick != 0.0f && v->hin > 0.0f;
        f = v->dh - (float)di;
        for (done = 0; done < CH;) {
            int m = di < 2 ? 1 : di;
            if (m > CH - done) m = CH - done;
            for (i = 0; i < m; i++) {
                int q = w + done + i - di;
                float t = b[(q - 1) & (COIL_LINE - 1)] * (1.0f - f) + b[(q - 2) & (COIL_LINE - 1)] * f;
                s2 += t * t;
                { float o = (nh += dn) * t; if (v->fade) o *= f0 + fd * (float)(done + i) * (1.0f / (float)D); L[done + i] += o; R[done + i] += o; }
                y[i] = gh * t + (live ? b[(w + done + i) & (COIL_LINE - 1)] : 0.0f);
            }
            {   /* y = a (x - y1) + x1, a = -0.55: each one's past input is the past output of the one before; four at once */
                float *s = chs[vi], x1 = s[0];
                s[0] = y[m - 1];
                for (j = 1; j <= COIL_HF; j += 4) {
                    float p1 = s[j], q1 = s[j + 1], r1 = s[j + 2], t1 = s[j + 3], l1 = t1;
                    for (i = 0; i < m; i++) {
                        float in = y[i], p, q, r, t;
                        p = x1 - 0.55f * (in - p1); x1 = in;
                        q = p1 - 0.55f * (p - q1); p1 = p;
                        r = q1 - 0.55f * (q - r1); q1 = q;
                        t = r1 - 0.55f * (r - t1); r1 = r;
                        t1 = t; y[i] = t;
                    }
                    s[j] = p1; s[j + 1] = q1; s[j + 2] = r1; s[j + 3] = t1;
                    x1 = l1;
                }
            }
            for (i = 0; i < m; i++) { lp += (y[i] - lp) * 0.88f; b[(w + done + i) & (COIL_LINE - 1)] = lp; }
            done += m;
        }
        v->nhc = v->nh; v->hlp = lp; v->hw = (w + CH) & (COIL_LINE - 1);
        v->hs = v->bt < 0.25f ? 1.0f : v->hs + (s2 * (1.0f / CH) - v->hs) * 0.05f;
    }
    v->energy += (e / (float)n - v->energy) * 0.016f;
    if (!v->held && !v->pend && v->bt >= 0.25f && v->energy < 1e-5f) { if (++v->quiet > (int)(0.05f * SR / CH)) v->active = 0; }
    else v->quiet = 0;
}
static void coil_half(int hh)
{
    int i;
    for (i = 0; i < COIL_VOICES; i++) if (half[hh] >> i & 1u) PLAT_FAR(coil_voice)(i, hh);
}
static HOT __attribute__((noinline)) void coil_out(float *L, float *R, const int *any)        /* the springs' buses up to SR, and the output */
{
    static int tail[2];
    int i, j, c;
    for (c = 0; c < 2; c++) {
        int D = c ? 4 : 2, n = CH / D, p;
        if (any[c]) tail[c] = COIL_UP;
        if (tail[c] <= 0) continue;
        tail[c]--;
        for (j = 0; j < 2; j++) {
            float *b = cbus[c][j], *o = j ? R : L;
            for (i = 0; i < n; i++)
                for (p = 0; p < D; p++) {
                    const float *f = cupf[p * (4 / D)], *q = b + i;
                    *o++ += f[0] * q[0] + f[1] * q[1] + f[2] * q[2] + f[3] * q[3] + f[4] * q[4] + f[5] * q[5]
                          + f[6] * q[6] + f[7] * q[7] + f[8] * q[8] + f[9] * q[9] + f[10] * q[10] + f[11] * q[11];
                }
            for (i = 0; i < COIL_UP - 1; i++) b[i] = b[i + n];
        }
    }
    /* the output transducer: 70 Hz high-pass and DRIP's peak in the chirp band; then WIDTH and VOLUME */
    for (j = 0; j < 2; j++) {
        float *o = j ? R : L, h1 = cc.hp[j][0], h2 = cc.hp[j][1], p1 = cc.pk[j][0], p2 = cc.pk[j][1];
        for (i = 0; i < CH; i++) {
            float v3 = o[i] - h2, v1 = cc.ha1 * h1 + cc.ha2 * v3, v2 = h2 + cc.ha2 * h1 + cc.ha3 * v3, x = o[i] - 1.41421356f * v1 - v2;
            h1 = 2.0f * v1 - h1; h2 = 2.0f * v2 - h2;
            v3 = x - p2; v1 = cc.pa1 * p1 + cc.pa2 * v3; v2 = p2 + cc.pa2 * p1 + cc.pa3 * v3;
            p1 = 2.0f * v1 - p1; p2 = 2.0f * v2 - p2;
            o[i] = x + cc.pg * v1;
        }
        cc.hp[j][0] = fm_flush(h1); cc.hp[j][1] = fm_flush(h2); cc.pk[j][0] = fm_flush(p1); cc.pk[j][1] = fm_flush(p2);
    }
    for (i = 0; i < CH; i++) {
        float m = 0.5f * (L[i] + R[i]), s = 0.005f * (L[i] - R[i]) * P[CO_WIDTH];
        L[i] = m + s; R[i] = m - s;
    }
}
static void coil_render(float *L, float *R)
{
    int i, j, c, act = 0, any[2] = { 0, 0 };
    for (c = 0; c < 2; c++) for (j = 0; j < 2; j++) for (i = 0; i < CH / (c ? 4 : 2); i++) cbus[c][j][COIL_UP - 1 + i] = cbx[c][j][i] = 0.0f;
    if (cc.bend != vm.bend || cc.lfo != vm.lfo) {
        cc.bend = vm.bend; cc.lfo = vm.lfo;
        for (i = 0; i < COIL_VOICES; i++) if (cvv[i].active && !cvv[i].wait) { cvv[i].freq = coil_hz(cvv[i].note, i); coil_design(&cvv[i], 0); }
    } else if (sliding) for (i = 0; i < COIL_VOICES; i++) if (sliding >> i & 1 && cvv[i].active && !cvv[i].wait) { cvv[i].freq = coil_hz(cvv[i].note, i); coil_design(&cvv[i], 0); }
    if (shed == 1) {                     /* (as shed_run) */
        int p = -1, pass;
        for (pass = 0; pass < 2 && p < 0; pass++)
            for (i = 0; i < COIL_VOICES; i++) if (cvv[i].active && !cvv[i].pend && !cvv[i].fade && (pass || !cvv[i].held) && (p < 0 || vm.v[i].age < vm.v[p].age)) p = i;
        if (p >= 0) cvv[p].fade = COIL_FADE;
        shed = 2;
    }
    {
        uint32_t m = 0u;
        for (i = 0; i < COIL_VOICES; i++) if (cvv[i].active && !cvv[i].wait) { m |= 1u << i; if (cvv[i].dec > 1) any[cvv[i].dec >> 2] = 1; }
        halves(m);
        both(coil_half);
        halves_add(L, R);
        for (c = 0; c < 2; c++) if (any[c]) for (j = 0; j < 2; j++) for (i = 0; i < CH / (c ? 4 : 2); i++) cbus[c][j][COIL_UP - 1 + i] += cbx[c][j][i];
    }
    for (i = 0; i < COIL_VOICES; i++) {
        if (!cvv[i].active) { dsp_view.clev[i] = 0.0f; continue; }
        act++;
        dsp_view.clev[i] = cvv[i].energy;
        if (cvv[i].wait ? coil_room > 0 && cvv[i].wait == coil_first() : cvv[i].fade && --cvv[i].fade == 0) {          /* quiet now: the note that took it */
            int note = cvv[i].pendnote, off = cvv[i].pendoff, next = cvv[i].pend;
            cvv[i].active = cvv[i].pend = cvv[i].wait = 0;
            coil_turn = 1;               /* (it has waited: new ones go after it) */
            if (next) coil_cmd(V_START, i, note, cvv[i].pendvel);
            coil_turn = 0;
            if (next && off) coil_cmd(V_RELEASE, i, note, 0.0f);
        }
        if (!cvv[i].active) vm.v[i].active = 0;
    }
    dsp_view.voices = act;
    if (!(fm_fabsf(cc.hp[0][0]) + fm_fabsf(cc.hp[1][0]) + fm_fabsf(cc.pk[0][0]) + fm_fabsf(cc.pk[1][0]) < 1e6f)) {       /* never seen: but nothing may stay silent for good */
        for (j = 0; j < 2; j++) for (i = 0; i < 2; i++) cc.hp[j][i] = cc.pk[j][i] = 0.0f;
        for (c = 0; c < 2; c++) for (j = 0; j < 2; j++) for (i = 0; i < COIL_UP - 1 + CH; i++) cbus[c][j][i] = 0.0f;
        for (i = 0; i < COIL_VOICES; i++) { cvv[i].active = 0; vm.v[i].active = 0; cvv[i].pend = cvv[i].fade = cvv[i].wait = 0; }
        for (i = 0; i < CH; i++) L[i] = R[i] = 0.0f;
    }
    PLAT_FAR(coil_out)(L, R, any);
}

/* ------------------------------------------------------------------ ACID --- */
#undef TK
#define TK (*tk)                         /* any track's, from here */
#include "acid.h"
/* ----------------------------------------------------------------- GLOSS --- */
#include "gloss.h"
/* ------------------------------------------------------------------- OPL --- */
#include "opl.h"

/* ------------------------------------------------------------------ host --- */
static void voice_cmd(int kind, int voice, int note, float vel)
{
    if (eng == ENG_ORBIT) orbit_cmd(kind, voice, note, vel);
    else if (eng == ENG_MODAL) modal_cmd(kind, voice, note, vel);
    else if (eng == ENG_WOB) wob_cmd(kind, voice, note, vel);
    else if (eng == ENG_ZIP) zip_cmd(kind, voice, note, vel);
    else if (eng == ENG_ACID) acid_cmd(kind, voice, note, vel);
    else if (eng == ENG_OPL) opl_cmd(kind, voice, note, vel);
    else if (eng == ENG_GLOSS) gloss_cmd(kind, voice, note, vel);
    else coil_cmd(kind, voice, note, vel);
}
static void two_move(int e);
static int two_gloss(void);              /* the second track is GLOSS, and awake (two.h) */
static void apply(int fresh)
{
    if (fresh && seen()) two_move(eng);
    if (fresh && seen() && eng != ENG_MODAL) m_here = 0;       /* (its voices' memory, as GLOSS's waves' in the next line) */
    if (fresh && seen() && eng != ENG_GLOSS && (!two_gloss() || eng == ENG_ZIP || eng == ENG_COIL)) gd_forget();       /* (its waves' memory is another's now; beside the second track's GLOSS only ZIP and COIL write there) */
    if (eng == ENG_ORBIT) orbit_apply(fresh);
    else if (eng == ENG_MODAL) modal_apply(fresh);
    else if (eng == ENG_WOB) wob_apply(fresh);
    else if (eng == ENG_ZIP) zip_apply(fresh);
    else if (eng == ENG_ACID) acid_apply(fresh);
    else if (eng == ENG_OPL) opl_apply(fresh);
    else if (eng == ENG_GLOSS) gloss_apply(fresh);
    else coil_apply(fresh);
    if (fresh) { vol_now = vol_to; newest = 0; }
    if (seen()) dsp_view.playing = eng;
}

static int own_glide(void)               /* the engine glides between tied notes by itself */
{
    static const uint8_t G[NENG] = {OR_GLIDE, MO_GLIDE, WO_GLIDE, ZI_GLIDE, 0, AC_SLIDE, OL_GLIDE, GS_GLIDE};
    return eng != ENG_COIL && P[G[eng]] > 0.5f;
}
static void slide_tick(int c)            /* SLIDE: there in some 80 ms. MODAL and COIL work out a filter for every partial, so theirs moves once a block */
{
    int i, slow = eng == ENG_COIL || eng == ENG_MODAL;
    sliding = 0;
    if (slow && c) return;
    for (i = 0; i < 8; i++) if (vm.sl[i] != 0.0f) { vm.sl[i] *= slow ? 0.8128f : 0.97442f; if (fm_fabsf(vm.sl[i]) < 0.01f) vm.sl[i] = 0.0f; sliding |= 1 << i; }
}
#undef TK
#define TK tr1                           /* tr1's own again */
static const int NV[NENG] = {ORBIT_VOICES, MODAL_VOICES, 1, ZIP_VOICES, COIL_VOICES, 1, OPL_VOICES, GLOSS_VOICES};     /* the voices an engine has */
#include "grow.h"
#include "seq.h"
#include "drums.h"
#include "play.h"
#include "fx.h"
#include "punch.h"
#include "two.h"

/* the main loop's side: one set of settings waiting (seq odd while it is written), and the keys */
static float want[MAXP];
static int want_eng, want_fresh;
static volatile uint32_t want_seq, want_done;
#define KQ 64u
static volatile uint16_t kq[KQ];
static volatile uint32_t kw, kr;
static int fading;

void dsp_set(int e, const float *v, int fresh)
{
    int i;
    want_seq++;
    BARRIER();
    for (i = 0; i < MAXP; i++) want[i] = i < NPS[e] ? v[i] : 0.0f;
    want_eng = e;
    want_fresh |= fresh;
    BARRIER();
    want_seq++;
}
void dsp_key(int note, int vel)
{
    if (kw - kr >= KQ) return;
    kq[kw % KQ] = (uint16_t)(note | vel << 8);
    BARRIER();
    kw++;
}
void dsp_two_key(int note, int vel) { dsp_key(note | 128, vel); }
static uint32_t mq[KQ], mw, mr;          /* MIDI waiting for the block (all in the render) */
int dsp_midi(uint32_t st, uint32_t d1, uint32_t d2)
{
    if (mw - mr >= KQ) return 0;
    mq[mw++ % KQ] = st | d1 << 8 | d2 << 16;
    return 1;
}
static volatile int brought;
int dsp_brought(void) { return want_seq == want_done ? brought : 0; }
static void sound_take(int at)           /* a pattern begins and brings its sound */
{
    int i;
    seq_quiet();
    for (i = 0; i < MAXP; i++) setv[i] = nx[at].v[i];
    room = 8; wob_room = WOB_PARTIALS; shed = 0; for (i = 0; i < 8; i++) drop[i] = 0;
    eng = nx[at].en;
    mo.n = 0; lk.step = -1;
    locks_run(2);
    nx[at].pat = -1;
    brought = at + 1;
    dsp_view.sounds++;
}
static void midi_run(uint32_t st, uint32_t d1, uint32_t d2)
{
    int i;
    if (st == 0xF1u) { drum_in(drum_of((int)d1), (float)d2 / 127.0f, 0, 0xFFFF); return; }           /* (channel 10's, from midi_in: a number no MIDI message with a note has) */
    if (st >= 0xF2u && st <= 0xF4u) { two_midi(st, d1, d2); return; }        /* (the second track's channel, the same way) */
    switch (st & 0xF0u) {
    case 0x90: if (d2) { note_in((int)d1, (float)d2 / 127.0f); break; }   /* fall through: velocity 0 is off */
    /* fallthrough */
    case 0x80: note_out((int)d1); break;
    case 0xF0:
        sq.fa = 0;
        if (start_sound()) { sound_take(1); two_doze(); lfo_setting(); }
        if (dsp_play) seq_start_over(); else { while (sq.rn > 0) rec_end(0); seq_quiet(); seq_begin(0); } break;    /* (MIDI's start, from dsp_clock) */
    case 0xE0: vm.bend = ((float)(d2 << 7 | d1) - 8192.0f) / 8192.0f; break;
    case 0xB0:
        if (d1 == 120u) drums_quiet();
        if (d1 == 1u) vm.wheel = (float)d2 / 127.0f;
        else if (d1 == 64u) {
            int on = d2 >= 64u;
            if (vm.sustain && !on)
                for (i = 0; i < vm.n; i++)
                    if (vm.v[i].active && vm.v[i].sus) { vm.v[i].sus = 0; voice_cmd(V_RELEASE, i, vm.v[i].note, 0.0f); }
            vm.sustain = on;
        } else if (d1 == 120u || d1 == 123u) {
            for (i = 0; i < vm.n; i++) {
                if (vm.v[i].active) voice_cmd(d1 == 120u ? V_KILL : V_RELEASE, i, vm.v[i].note, 0.0f);
                vm.v[i].held = vm.v[i].sus = 0;
                if (d1 == 120u) vm.v[i].active = 0;
            }
            if (d1 == 120u) { fx_clear(); pl.what = 0; }         /* (a punch-in held in the delay's line begins anew: what it had is gone) */
            if (d1 == 120u) for (i = 0; i < NV[eng]; i++) voice_cmd(V_KILL, i, 0, 0.0f);        /* (also those a new VOICES let go of) */
            vm.sn = 0;
            ar.n = ar.sn = 0;
            live[0] = live[1] = live[2] = live[3] = 0u;
            while (sq.rn > 0) rec_end(0);
            if (sq.entry && !sq.on) {        /* (or the next note would take the place of these) */
                int one = tw.entry && tw.ep == sq.ep && tw.ec == sq.ec;
                both_ = seq_entered() && one;        /* (each at a step of its own: each moves on from it) */
            }
            sq.sn = sq.reps = sq.entry = 0;
        }
        if (d1 == 120u) { two_panic(); mod_panic(); }    /* (what a drum threw is back too, its strikes counted at the panic) */
        both_ = 0;       /* (after the synth: where both are at one step, the synth's length counts, and it moves on once) */
        break;
    default: break;
    }
}
void dsp_bpm(float b) { bpm = clampf(b, 20.0f, 300.0f); }
/* the render runs late: new notes keep to fewer voices (cap), those sounding finish */
dsp_speed_t dsp_speed;
#include "speed.h"
void dsp_took(uint32_t t)
{
    if (dsp_speed.on) {
        if (dsp_speed.rest) { dsp_speed.rest = 0; return; }
        dsp_speed.rest = t > BLOCK_TICKS * 9u / 10u;     /* the next one silent: or nothing else on the FM-1 would get a turn, the test's own end included */
        dsp_speed.sum += t; dsp_speed.n++; if (t > dsp_speed.most) dsp_speed.most = t;
        return;
    }
#if !defined PLAT_HOST && !defined __wasm__
    static uint32_t calm;
    if (setting) return;                 /* (a preset or a setting being taken in: once, and not the notes' doing) */
    if (t > BLOCK_TICKS * 97u / 100u && dsp_view.voices > 2 && !shed) { room = dsp_view.voices - 1; shed = 1; }      /* too much for this FM-1: a note less from here on */
    calm = t < BLOCK_TICKS * 6u / 10u ? calm + 1u : 0u;
    if (t > BLOCK_TICKS * 97u / 100u && eng == ENG_WOB && wob_room > 16) wob_room -= 4;
    if (calm > 860u) { calm = 0u; if (room < 8) room++; if (wob_room < WOB_PARTIALS) wob_room += 4; }        /* (five easy seconds: one may come back) */
#endif
}
void dsp_voice_cap(int cap) { voice_cap = clampi(cap, 1, 8); }
#ifdef PLAT_HOST
#undef TK
#define TK (*t)
int dsp_held(int what)                   /* the notes held: the synth's, the second track's; 2: the synth's that only the pedal holds (the simulator's checks) */
{
    const trk_t *t = what == 1 ? &tr2 : &tr1;
    int i, n = 0;
    for (i = 0; i < 8; i++) n += vm.v[i].active && (what == 2 ? vm.v[i].sus : vm.v[i].held);
    return n;
}
#undef TK
#define TK tr1
#endif
void dsp_panic(void)
{
    while (mr != mw) { uint32_t m = mq[mr++ % KQ]; if ((m & 0xF0u) > 0x90u) midi_run(m & 0xFFu, (m >> 8) & 0xFFu, m >> 16); }     /* (a bend or a pedal still counts) */
    midi_run(0xB0u, 120u, 0u);
    two_panic();
    kr = kw;
}
void dsp_init(void)
{
    int i;
    rng_t r = {0x5EEDu};
    tr1.acid = &ac1; tr1.opl = &opl1; tr1.tab = &zcmem.opl; room = fx_cap = 8;
    tr2.acid = &ac2; tr2.opl = &opl2; tr2.tab = 0;
    if (!ac1.rng.s) ac1.rng.s = 0xAC1Du;
    ac2.rng.s = 0xAC2Du;
    for (i = 0; i <= TAB; i++) sint[i] = fm_sinf(FM_TWO_PI * (float)i / (float)TAB);
    coil_init();
    fx_init();
    for (i = 1; i <= WN; i++) {
        w.r2[0].s = 0xD1Fu; w.r2[1].s = 0xD2F7u;
        w.spray[i] = rng_bi(&r); w.dph[i] = 0.5f + 0.5f * rng_bi(&r); w.dt[i] = rng_bi(&r); w.da[i] = rng_bi(&r);
        w.drate[i] = 1.0f + 0.3f * rng_bi(&r); w.pb[i] = (uint32_t)i * 2654435769u;
    }
    w.rng.s = 0xB0B5u;
    zc.rng.s = 0x9E3779B9u;
    for (i = 1; i < 256; i++) zpow[i] = fm_exp2f((float)(i - 255) * 0.110730936f);     /* a third of a dB a step */
    for (i = 0; i < MAXP; i++) P[i] = i < OR_NP ? OR_PRESET[0].v[i] : 0.0f;
    eng = ENG_ORBIT;
    apply(1);
}
/* the low end (r76), before the ceiling. Nothing below 28 Hz (12 dB an octave): what no speaker plays still took the ceiling's room, and
 * pushed all the rest down with it. And below some 100 Hz what the two sides have in common alone: lows that differ between
 * left and right cancel in the room and in mono. Two filters that stay exact this low in single precision (trapezoidal
 * state-variable ones), on the sides' sum and on their difference */
#define LOW_K 1.41421356f
static struct { float m1, m2, s1, s2; } lo;
static void low_run(float *l, float *r)        /* (in flash: from RAM the render's jump doesn't reach it, and it is timed where it is) */
{
    float m1 = lo.m1, m2 = lo.m2, s1 = lo.s1, s2 = lo.s2;
    int i;
    for (i = 0; i < CH; i++) {
        float m = 0.5f * (l[i] + r[i]), s = 0.5f * (l[i] - r[i]), v1, v2, v3;
        v3 = m - m2; v1 = 0.997183097f * m1 + 0.00198904587f * v3; v2 = m2 + 0.00198904587f * m1 + 3.96747948e-06f * v3;      /* 28 Hz */
        m1 = 2.0f * v1 - m1; m2 = 2.0f * v2 - m2; m -= LOW_K * v1 + v2;
        v3 = s - s2; v1 = 0.989976013f * s1 + 0.00705250336f * v3; v2 = s2 + 0.00705250336f * s1 + 5.0241423e-05f * v3;       /* 100 Hz */
        s1 = 2.0f * v1 - s1; s2 = 2.0f * v2 - s2; s -= LOW_K * v1 + v2;
        l[i] = m + s; r[i] = m - s;
    }
    if (!(fm_fabsf(m1) + fm_fabsf(m2) > 1e-18f)) m1 = m2 = 0.0f;     /* (silence: no numbers too small to count with; nor one that is none) */
    if (!(fm_fabsf(s1) + fm_fabsf(s2) > 1e-18f)) s1 = s2 = 0.0f;
    lo.m1 = m1; lo.m2 = m2; lo.s1 = s1; lo.s2 = s2;
}
/* the ceiling, -1 dBFS: one chunk late (0.7 ms), so it sees a peak coming and turns down along a line to meet it. (One that
 * acts on the peak itself cuts its top off: a crackle whenever a few loud notes line up.) Its gain at each chunk's ends is
 * what both chunks there need, so the line between is never too high. Having turned down it stays there 17 ms before it comes
 * back up (r76): half a wave of 30 Hz, so a kick or a bass note that is too loud is turned down once, and not bent wave by wave.
 * Returns the chunk's peak */
#define LIM_HOLD 24
static float limit(float *l, float *r)
{
    static float hl[CH], hr[CH], need = 1.0f, at = 1.0f;
    static int held;
    float pk = 0.0f, nx, lim, to, g = at, dg, out = 0.0f;
    int i;
    for (i = 0; i < CH; i++) {
        float a = fm_maxf(fm_fabsf(l[i]), fm_fabsf(r[i]));
        if (!(a < 1e6f)) { l[i] = r[i] = 0.0f; a = 0.0f; }
        pk = fm_maxf(pk, a);
    }
    nx = pk > 0.891f ? 0.891f / pk : 1.0f;
    to = held > 0 ? at : at + (1.0f - at) * 0.012f;                  /* back up over some 60 ms, once it has held */
    lim = fm_minf(need, nx);
    if (lim < to) { to = lim; held = LIM_HOLD; }
    else if (lim < 1.0f && lim < at * 1.03f) held = LIM_HOLD;        /* (the next wave asks for as much, or nearly: it stays) */
    else if (held > 0) held--;
    dg = (to - at) * (1.0f / CH);
    for (i = 0; i < CH; i++) {
        float a = l[i], b = r[i];
        g += dg;
        l[i] = hl[i] * g; r[i] = hr[i] * g;
        hl[i] = a; hr[i] = b;
        out = fm_maxf(out, fm_maxf(fm_fabsf(l[i]), fm_fabsf(r[i])));
    }
    at = to; need = nx;
    return out;
}
static void shed_run(void)               /* the oldest goes, in 4 ms: one let go if there is one (COIL picks its own) */
{
    int i, p = -1, pass;
    if (shed == 1 && eng != ENG_COIL) {
        for (pass = 0; pass < 2 && p < 0; pass++)
            for (i = 0; i < vm.n; i++) if (vm.v[i].active && !drop[i] && (pass || !vm.v[i].held) && (p < 0 || vm.v[i].age < vm.v[p].age)) p = i;
        if (p >= 0) drop[p] = DROP;
        shed = 2;
    } else if (shed > 1 && ++shed > 25) shed = 0;        /* (its fade first, then a look at what that brought) */
}
void dsp_render(float *l, float *r, int n)
{
    static float tempo = 120.0f, trem = 1.0f;
    int i, c, take = want_seq != want_done && !(want_seq & 1u), fresh = 0, due = seq_sound_due(n), dip = due == 1;      /* dip: this block down to silence, for the sound of the pattern after it */
    float peak = 0.0f;
    int more;
    int hush = (take && want_fresh && (due != 2 || !sq.on)) || (sq.fa && start_sound());       /* (due 2: the block before went down for it) */
    static int out_was;
    int out = (take && two_leaves(want_eng)) || (due && two_leaves(nx[0].en)) || (sq.fa && start_sound() && two_leaves(nx[1].en));     /* the second track's GLOSS can't stay beside the sound on its way */
    block_t0 = plat_ticks24();
    if (hush && !fading && dsp_view.voices) { fading = 1; take = 0; }      /* one block down to silence first */
    else if (out && !out_was && !dip) { fading = 1; take = 0; }            /* (for the second track's sake, if not for the synth's) */
    else fading = 0;
    out = out && (fading || dip);
    if (due == 2 && !fading) {           /* a pattern begins in this block: its sound, not one set for the pattern before */
        if (take) { want_done = want_seq; want_fresh = 0; take = 0; }
        sound_take(0);
    }
    if (take) {
        fresh = want_fresh || want_eng != eng;
        want_done = want_seq; want_fresh = 0;
        for (i = 0; i < MAXP; i++) setv[i] = want[i];
        eng = want_eng;
        brought = 0;
        if (fresh) { mo.n = 0; room = 8; wob_room = WOB_PARTIALS; shed = 0; for (i = 0; i < 8; i++) drop[i] = 0; }
        locks_run(1 + fresh);
    }
    two_block();
    if (out) tw.fading = 1;              /* (in the block the synth goes down in) */
    out_was = out;
    clock_block();
    if (dsp_arp[AR_TEMPO] != tempo) { tempo = dsp_arp[AR_TEMPO]; dsp_bpm(tempo); }     /* (a MIDI clock sets it over again) */
    block_c = 0;
    coil_room = !tw.busy || coil_waits();        /* springs: one at once, beside the second track once there is time for it; one that waited comes first, so one a block at least */
    more = !coil_room || !tw.busy;       /* another in this block, but not beside the second track */
    if (!take && !fading) locks_run(0);  /* (a lock changed, or the effects' or the LFO's settings) */
    if (!fading) { arp_switch(); lfo_setting(); }
    drum_keys();
    dsp_view.dstep = sq.on ? ds.k : -1;
    if (!fading && want_seq == want_done) {              /* the notes (they wait for a sound on its way, and while the old one fades) */
        while (mr != mw) { uint32_t m = mq[mr++ % KQ]; midi_run(m & 0xFFu, (m >> 8) & 0xFFu, m >> 16); }
        grow_asked();                    /* (once a block) */
        if (sq.again) { sq.again = 0; midi_run(0xF0u, 0u, 0u); }
        while (kr != kw) {
            uint32_t k = kq[kr % KQ];
            kr++;
            if (k & 128u) { two_midi(0xF2u, k & 127u, k >> 8); continue; }
            if (k >> 8) note_in((int)(k & 127u), (float)(k >> 8) / 127.0f); else note_out((int)(k & 127u));
        }
    }
    for (i = 0; i < n; i++) l[i] = r[i] = 0.0f;
    setting = take || due == 2;
    if (dsp_speed.on && dsp_speed.rest) return;
    if (dsp_speed.kern) { uint32_t t = sp_kernel(dsp_speed.kern - 1) / 24u; if (t < dsp_speed.us) dsp_speed.us = t; return; }
    for (c = 0; c + CH <= n; c += CH) {
        block_c = c / CH;
        if (more && c && !behind()) { coil_room++; more = 0; }
        if (!fading) { seq_tick(); arp_tick(); }
        lfo_tick(c / CH);
        slide_tick(c / CH);
        if (shed) shed_run();
        if (eng == ENG_ORBIT) orbit_render(l + c, r + c);
        else if (eng == ENG_MODAL) modal_render(l + c, r + c);
        else if (eng == ENG_WOB) wob_render(l + c, r + c);
        else if (eng == ENG_ZIP) zip_render(l + c, r + c);
        else if (eng == ENG_ACID) acid_render(l + c, r + c);
        else if (eng == ENG_OPL) opl_render(l + c, r + c);
        else if (eng == ENG_GLOSS) gloss_render(l + c, r + c);
        else coil_render(l + c, r + c);
        if ((eng == ENG_WOB || eng == ENG_ACID) && (vm.down != 0.0f || vm.v0soft != 0.0f)) {
            float d = vm.down, dd = (vm.v0soft - d) * (1.0f / CH);
            int j;
            for (j = 0; j < CH; j++) { d += dd; l[c + j] *= 1.0f - d; r[c + j] *= 1.0f - d; }
            vm.down = vm.v0soft;
        }
        for (i = c; i < c + CH; i++) {                   /* volume and the fade */
            float g;
            vol_now += (vol_to - vol_now) * 0.0011f;
            trem += (lf.trem - trem) * 0.01f;       /* the LFO's LEVEL, its corners rounded (2 ms) */
            g = (fading || dip ? vol_now * (float)(n - 1 - i) / (float)n : vol_now) * trem;
            l[i] *= g; r[i] *= g;
        }
        if (dsp_two_fx) two_run(l + c, r + c, n - c);    /* (the second track: over a change of the synth's preset too, and the kick pushes it down) */
        fx_run(l + c, r + c);                            /* (chunk by chunk: a step's locks may change them within the block) */
        if (!dsp_two_fx) two_run(l + c, r + c, n - c);
        drums_run(l + c, r + c);                         /* (dry, and over a change of preset) */
        punch_run(l + c, r + c);
        low_run(l + c, r + c);
        peak = fm_maxf(peak, limit(l + c, r + c));
    }
    seq_near();
    dsp_view.level = fm_maxf(peak, dsp_view.level * 0.9f);
}
