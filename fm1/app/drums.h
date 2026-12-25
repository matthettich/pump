/* pump on the FM-1: the drums. Copyright (c) 2026 wake. Part of dsp.c.
 * Four lanes, one voice each, and one kind of voice for all: a sine that falls in pitch, bent by a second one (FM), beside
 * noise or six detuned squares through a filter, struck once or in a burst, then driven, and held a few samples for grit.
 * A kit says where a lane's voice stands; the glitchy ones also change a little with every hit. */
#pragma once
enum { DR_KICK, DR_SNARE, DR_HAT, DR_PERC, NLANE };
enum { DK_TUNE, DK_DECAY, DK_TONE, DK_LEVEL, DK_NP };    /* a lane's knobs, -1 .. 1, 0 as the kit has it */
typedef struct {
    float f, sweep, fall;                /* Hz; how many times higher it starts; s to get down */
    float ratio, fm;                     /* the second sine's: times the pitch, how far it bends */
    float body, bodyt;                   /* the sine: level, s to -60 dB */
    float air, airt, metal;              /* the noise: level, s; 1 squares, 0 noise */
    float cut, res, high;                /* its filter: Hz, 0 .. 1; 1 high-pass, 0 band-pass */
    int burst; float gap;                /* how many strikes, s between them */
    float drive, hold, wild, open;       /* hold: samples each value stays; wild: how much a hit may differ; open: an accent's longer ring */
    float level, pan;
} drum_t;
#define NKIT 4
static const char *const KIT_NAME[NKIT] = {"DEEP", "SHARP", "SPLINTER", "STATIC"};
static const drum_t KIT[NKIT][NLANE] = {
    {   /* DEEP: a long round kick, a soft snare, thin hats, a tom */
        {47.0f, 3.2f, 0.045f, 1.0f, 0.0f, 1.0f, 0.95f, 0.10f, 0.012f, 0.0f, 2600.0f, 0.1f, 0.0f, 1, 0.0f, 1.3f, 1.0f, 0.0f, 1.3f, 0.95f, 0.0f},
        {178.0f, 1.5f, 0.02f, 1.86f, 0.12f, 0.55f, 0.20f, 0.75f, 0.24f, 0.0f, 3300.0f, 0.15f, 0.6f, 1, 0.0f, 1.0f, 1.0f, 0.0f, 1.2f, 0.62f, 0.0f},
        {400.0f, 1.0f, 0.01f, 1.0f, 0.0f, 0.0f, 0.01f, 1.0f, 0.075f, 1.0f, 7800.0f, 0.25f, 1.0f, 1, 0.0f, 1.0f, 1.0f, 0.0f, 6.0f, 0.42f, 0.18f},
        {118.0f, 1.45f, 0.06f, 1.0f, 0.0f, 0.9f, 0.42f, 0.06f, 0.03f, 0.0f, 1800.0f, 0.1f, 0.0f, 1, 0.0f, 1.1f, 1.0f, 0.0f, 1.4f, 0.60f, -0.25f},
    },
    {   /* SHARP: a short hard kick, and clicks: a woody one for a snare, a tick for hats, a double one high up */
        {52.0f, 5.5f, 0.022f, 1.0f, 0.0f, 1.0f, 0.38f, 0.40f, 0.008f, 0.0f, 4200.0f, 0.1f, 0.2f, 1, 0.0f, 2.6f, 1.0f, 0.0f, 1.2f, 0.92f, 0.0f},
        {1150.0f, 2.6f, 0.0012f, 1.0f, 0.0f, 1.0f, 0.016f, 1.5f, 0.007f, 0.0f, 3600.0f, 0.35f, 0.4f, 1, 0.0f, 2.4f, 1.0f, 0.0f, 1.8f, 0.86f, 0.0f},
        {6800.0f, 1.0f, 0.01f, 1.0f, 0.0f, 0.35f, 0.003f, 1.8f, 0.0045f, 0.0f, 8200.0f, 0.2f, 1.0f, 1, 0.0f, 1.8f, 1.0f, 0.0f, 3.0f, 0.62f, 0.2f},
        {2700.0f, 1.8f, 0.0008f, 1.0f, 0.0f, 0.9f, 0.008f, 0.8f, 0.003f, 0.0f, 5200.0f, 0.3f, 0.5f, 2, 0.011f, 1.8f, 1.0f, 0.0f, 1.6f, 0.60f, -0.3f},
    },
    {   /* SPLINTER: struck glass and wire. A kick bent by its own overtone, a snare in bits, ticking hats, a zap */
        {50.0f, 9.0f, 0.016f, 1.41f, 0.9f, 1.0f, 0.42f, 0.25f, 0.015f, 1.0f, 3000.0f, 0.4f, 0.3f, 1, 0.0f, 2.2f, 1.0f, 0.05f, 1.3f, 0.90f, 0.0f},
        {330.0f, 2.4f, 0.012f, 2.73f, 1.9f, 0.55f, 0.11f, 1.0f, 0.10f, 0.35f, 2500.0f, 0.65f, 0.3f, 3, 0.017f, 1.8f, 3.0f, 0.30f, 1.6f, 0.62f, 0.1f},
        {2300.0f, 1.0f, 0.01f, 1.37f, 1.2f, 0.25f, 0.018f, 0.9f, 0.028f, 0.8f, 9800.0f, 0.5f, 1.0f, 1, 0.0f, 1.2f, 2.0f, 0.35f, 7.0f, 0.44f, -0.3f},
        {640.0f, 5.0f, 0.030f, 0.51f, 2.4f, 0.8f, 0.16f, 0.15f, 0.02f, 0.0f, 5200.0f, 0.4f, 0.2f, 2, 0.041f, 1.6f, 2.0f, 0.50f, 1.6f, 0.42f, 0.35f},
    },
    {   /* STATIC: a broken machine. A square, crushed kick, bursts of static, clicks, a stuttering tone */
        {44.0f, 6.0f, 0.030f, 0.5f, 0.6f, 1.0f, 0.55f, 0.55f, 0.030f, 0.0f, 900.0f, 0.5f, 0.0f, 1, 0.0f, 4.5f, 9.0f, 0.08f, 1.2f, 0.74f, 0.0f},
        {120.0f, 3.0f, 0.02f, 7.1f, 3.0f, 0.35f, 0.07f, 1.3f, 0.13f, 0.0f, 1900.0f, 0.35f, 0.5f, 6, 0.0085f, 2.4f, 7.0f, 0.45f, 1.8f, 0.58f, -0.1f},
        {5200.0f, 1.0f, 0.01f, 1.0f, 0.0f, 0.30f, 0.006f, 1.0f, 0.016f, 0.0f, 6400.0f, 0.6f, 0.8f, 1, 0.0f, 1.5f, 4.0f, 0.55f, 12.0f, 0.50f, 0.3f},
        {290.0f, 1.0f, 0.01f, 3.02f, 1.4f, 0.8f, 0.05f, 0.10f, 0.02f, 0.5f, 2200.0f, 0.4f, 0.2f, 5, 0.030f, 1.8f, 12.0f, 0.70f, 1.8f, 0.42f, -0.35f},
    },
};
static float dr_knob[NLANE][DK_NP];
static int dr_kit;
static struct {
    float ph, ph2, inc, up, upd, fm, b, bd, a, ad, s1, s2, g, k, high, sq[6], sqi, held, hn, hold, drv, out, vl, vr, body, air, metal, ratio, amp;
    int left, wait, gap, on;
} dv[NLANE];
static rng_t dr_rng = {0xD2u};
static float duck_to, duck_now;          /* PUMP: how far the synth is pushed down now */

static float dr_fade(float s) { return fm_exp2f(-9.96578428f / (fm_maxf(s, 0.002f) * SR)); }        /* a sample's share of s to -60 dB */
static void drum_hit(int n, float vel, int accent, float pump)
{
    const drum_t *d = &KIT[dr_kit][n];
    const float *kn = dr_knob[n];
    float len = fm_exp2f(2.0f * kn[DK_DECAY]) * (accent ? d->open : 1.0f), bend = fm_exp2f(kn[DK_TUNE] + d->wild * rng_bi(&dr_rng)), odd = 1.0f + 0.6f * d->wild * rng_bi(&dr_rng), f;
    int burst = d->burst;
    if (accent && n != DR_HAT) len = 1.0f + (len - 1.0f);
    if (d->wild > 0.2f && burst > 1) burst = 1 + (int)(rng_uni(&dr_rng) * (float)(2 * burst - 1));
    f = fm_minf(d->f * bend, 9000.0f);
    dv[n].inc = f / SR; dv[n].up = d->sweep - 1.0f; dv[n].upd = dr_fade(d->fall * 6.0f);
    dv[n].ratio = d->ratio; dv[n].fm = d->fm * fm_exp2f(2.0f * kn[DK_TONE]) * 0.159f;
    dv[n].bd = dr_fade(d->bodyt * len); dv[n].ad = dr_fade(d->airt * len * odd);
    f = fm_clampf(d->cut * fm_exp2f(1.5f * kn[DK_TONE] + 0.8f * d->wild * rng_bi(&dr_rng)), 60.0f, 12000.0f);
    dv[n].g = 2.0f * fm_sinf(FM_PI * f / (2.0f * SR)); dv[n].k = 1.6f - 1.35f * d->res;          /* (two steps a sample) */
    dv[n].high = d->high; dv[n].metal = d->metal; dv[n].body = d->body; dv[n].air = d->air; dv[n].sqi = 1.0f * bend;
    dv[n].hold = d->hold * odd; dv[n].drv = d->drive;
    dv[n].amp = d->level * vel * fm_exp2f(2.0f * kn[DK_LEVEL]) * (kn[DK_LEVEL] <= -0.99f ? 0.0f : 1.0f);
    dv[n].vl = 1.0f - fm_maxf(0.0f, d->pan); dv[n].vr = 1.0f + fm_minf(0.0f, d->pan);
    dv[n].left = burst - 1; dv[n].gap = dv[n].wait = (int)(d->gap * odd * SR);
    dv[n].ph = 0.0f; dv[n].ph2 = 0.0f; dv[n].b = dv[n].a = 1.0f; dv[n].on = 1; dv[n].hn = 1e6f;
    if (n == DR_KICK) duck_to = pump;
}
static void drums_run(float *l, float *r, float level)   /* a chunk, added to the synth's, which the kick has pushed down */
{
    static const float HF[6] = {205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f};
    int n, i, k;
    for (i = 0; i < CH; i++) {
        duck_now += (duck_to - duck_now) * (duck_to > duck_now ? 0.012f : 0.0006f);
        if (duck_now > duck_to - 0.02f) duck_to *= 0.9f;
        l[i] *= 1.0f - duck_now; r[i] *= 1.0f - duck_now;
    }
    for (n = 0; n < NLANE; n++) {
        float gl = dv[n].amp * dv[n].vl * level, gr = dv[n].amp * dv[n].vr * level, norm = 1.0f / tanh_q(dv[n].drv);
        if (!dv[n].on) continue;
        for (i = 0; i < CH; i++) {
            float x = 0.0f, o, inc = dv[n].inc * (1.0f + dv[n].up);
            if (dv[n].left > 0 && --dv[n].wait <= 0) { dv[n].left--; dv[n].wait = dv[n].gap; dv[n].a = 1.0f; dv[n].b = fm_maxf(dv[n].b, 0.7f); }
            dv[n].up *= dv[n].upd; dv[n].b *= dv[n].bd; dv[n].a *= dv[n].ad;
            dv[n].ph += inc; if (dv[n].ph >= 1.0f) dv[n].ph -= 1.0f;
            if (dv[n].fm > 0.001f) { dv[n].ph2 += inc * dv[n].ratio; dv[n].ph2 -= fm_floorf(dv[n].ph2); x = fm_sin_turns(dv[n].ph2) * dv[n].fm * dv[n].b; }
            x += dv[n].ph; x -= fm_floorf(x);
            o = fm_sin_turns(x) * dv[n].b * dv[n].body;
            if (dv[n].a > 1e-4f) {
                float w = 0.0f, h;
                if (dv[n].metal > 0.0f) for (k = 0; k < 6; k++) { dv[n].sq[k] += HF[k] * 4.1f / SR * dv[n].sqi; if (dv[n].sq[k] >= 1.0f) dv[n].sq[k] -= 1.0f; w += dv[n].sq[k] < 0.5f ? 0.3f : -0.3f; }
                w = w * dv[n].metal + (1.0f - dv[n].metal) * rng_bi(&dr_rng);
                h = w - dv[n].s2 - dv[n].k * dv[n].s1; dv[n].s1 += dv[n].g * h; dv[n].s2 += dv[n].g * dv[n].s1;
                o += (h * dv[n].high + dv[n].s1 * (1.0f - dv[n].high)) * dv[n].a * dv[n].air;
            }
            dv[n].hn += 1.0f;
            if (dv[n].hn >= dv[n].hold) { dv[n].hn = dv[n].hn > 1e5f ? 0.0f : dv[n].hn - dv[n].hold; dv[n].held = tanh_q(o * dv[n].drv) * norm; }
            l[i] += dv[n].held * gl; r[i] += dv[n].held * gr;
        }
        if (dv[n].a < 1e-4f && dv[n].b * dv[n].body < 1e-4f && dv[n].left <= 0) { dv[n].on = 0; dv[n].held = dv[n].s1 = dv[n].s2 = 0.0f; }
    }
}
