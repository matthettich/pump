/* pump on the FM-1: the drums. Copyright (c) 2026 wake. Part of dsp.c.
 * Four drums, one voice each, and one kind of voice for all: a sine that falls in pitch, bent by a second one (FM), beside
 * noise or six detuned squares through a filter, struck once or in a burst, then driven, and held a few samples for grit.
 * A kit says where a lane's voice stands; the glitchy ones also change a little with every hit.
 * And a bass: the kick's sine once more, but in tune, with a note a step, held as long as it is told. */
#pragma once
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
const char *const KIT_NAME[NKIT] = {"DEEP", "SHARP", "SPLINTER", "STATIC"};
static const drum_t KIT[NKIT][NDRUM] = {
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
drum_pat_t dsp_drum[NPAT] PLAT_SPARE;
drum_set_t dsp_kit;
bass_set_t dsp_bass = BASS_DEFAULTS;
static struct {
    float ph, ph2, inc, up, upd, fm, b, bd, a, ad, s1, s2, g, k, high, sqi, held, hn, hold, drv, out, vl, vr, body, air, metal, ratio, amp;
    uint32_t sq[6];
    int left, wait, gap, on;
} dv[NDRUM];
static rng_t dr_rng = {0xD2u}, dr_r2[2] = {{0xD3u}, {0xD4F1u}};
static float duck_to, duck_now;          /* PUMP: how far the synth is pushed down now */

static float dr_fade(float s) { return fm_exp2f(-9.96578428f / (fm_maxf(s, 0.002f) * SR)); }        /* a sample's share of s to -60 dB */
static void drum_hit(int n, float vel, int accent)
{
    const drum_t *d = &KIT[drum_kit(dsp_kit.kit, n)][n];
    float len, bend, odd, f, kn[DK_NP];
    int burst = d->burst, i;
    for (i = 0; i < DK_NP; i++) kn[i] = 0.01f * (float)dsp_kit.knob[n][i];
    len = fm_exp2f(2.0f * kn[DK_DECAY]) * (accent ? d->open : 1.0f); bend = fm_exp2f(kn[DK_TUNE] + d->wild * rng_bi(&dr_rng)); odd = 1.0f + 0.6f * d->wild * rng_bi(&dr_rng);
    if (d->wild > 0.2f && burst > 1) burst = 1 + (int)(rng_uni(&dr_rng) * (float)(2 * burst - 1));
    f = fm_minf(d->f * bend, 9000.0f);
    dv[n].inc = f / SR; dv[n].up = d->sweep - 1.0f; dv[n].upd = dr_fade(d->fall * 6.0f);
    dv[n].ratio = d->ratio; dv[n].fm = d->fm * fm_exp2f(2.0f * kn[DK_TONE]) * 0.159f;
    dv[n].bd = dr_fade(d->bodyt * len); dv[n].ad = dr_fade(d->airt * len * odd);
    f = fm_clampf(d->cut * fm_exp2f(1.5f * kn[DK_TONE] + 0.8f * d->wild * rng_bi(&dr_rng)), 60.0f, 12000.0f);
    dv[n].g = 2.0f * fm_sinf(FM_PI * f / (2.0f * SR)); dv[n].k = 1.6f - 1.35f * d->res;          /* (two steps a sample) */
    dv[n].high = d->high; dv[n].metal = d->metal; dv[n].body = d->body; dv[n].air = d->air; dv[n].sqi = 1.0f * bend;
    dv[n].hold = d->hold * odd; dv[n].drv = d->drive;
    dv[n].amp = d->level * vel * (kn[DK_LEVEL] <= -0.99f ? 0.0f : fm_exp2f(2.0f * kn[DK_LEVEL]));
    dv[n].vl = 1.0f - fm_maxf(0.0f, d->pan); dv[n].vr = 1.0f + fm_minf(0.0f, d->pan);
    dv[n].left = burst - 1; dv[n].gap = dv[n].wait = (int)(d->gap * odd * SR);
    dv[n].ph = 0.0f; dv[n].ph2 = 0.0f; dv[n].b = dv[n].a = 1.0f; dv[n].on = 1; dv[n].hn = 1e6f;
    if (n == DR_KICK) duck_to = 0.009f * (float)dsp_kit.pump * vel;
}
/* ---- the bass. A new note takes over from the old one where its wave is, its level there in a chunk: no click, however long
 * either is. The sweep ends on the note itself */
static struct { float ph, inc, up, upd, b, bd, g, gt, drv; int on, rise, hold; } bs;      /* b: the envelope; rise: the chunk it comes up in; hold: chunks at full level */
static void bass_hit(int note, float vel, int accent)
{
    int pat = sq.on ? sq.pat : clampi(dsp_patn, 0, NPAT - 1);
    if (note < BASS_LO || note > BASS_HI) note = clampi(dsp_bass.pitch, BASS_LO, BASS_HI);
    if (!bs.on) { bs.ph = bs.b = 0.0f; bs.g = 0.0f; }
    bs.inc = hz((float)note + 0.01f * dsp_tune) / SR;
    bs.up = 0.045f * (float)dsp_bass.punch; bs.upd = dr_fade(0.03f * fm_exp2f(0.04f * (float)dsp_bass.fall));
    bs.bd = dr_fade(0.9f * fm_exp2f(0.02f * (float)dsp_bass.decay) * (accent ? 1.2f : 1.0f));
    bs.drv = 0.2f * fm_exp2f(0.05f * (float)dsp_bass.drive);
    bs.hold = (int)(0.25f * (float)dsp_bass.hold * 60.0f / (bpm * STEPS_A_BEAT[clampi(dsp_pat[pat].rate, 0, 5)]) * (SR / CH));
    bs.gt = 0.62f * vel * (dsp_bass.level <= -99 ? 0.0f : fm_exp2f(0.02f * (float)dsp_bass.level));
    bs.rise = bs.on = 1;
}
static void bass_stop(void) { bs.hold = 0; bs.bd = fm_minf(bs.bd, dr_fade(0.09f)); }      /* it isn't left standing */
static HOT void bass_run(float *l, float *r, float level)
{
    float ph = bs.ph, inc = bs.inc, up = bs.up, upd = bs.upd, b = bs.b, bd = 1.0f, db = 0.0f, g = bs.g * level, dg = (bs.gt - bs.g) * level * (1.0f / CH), drv = bs.drv, norm = 1.0f / tanh_q(drv);
    int i;
    if (bs.rise) { db = (1.0f - b) * (1.0f / CH); bs.rise = 0; }
    else if (bs.hold > 0) bs.hold--;
    else bd = bs.bd;
    for (i = 0; i < CH; i++) {
        float y;
        b = b * bd + db; g += dg;
        ph += inc * (1.0f + up); up *= upd; if (ph >= 1.0f) ph -= 1.0f;
        y = tanh_q(fm_sin_turns(ph) * b * drv) * norm * g;
        l[i] += y; r[i] += y;
    }
    bs.ph = ph; bs.up = up < 1e-5f ? 0.0f : up; bs.b = b; bs.g = bs.gt;
    if (b < 1e-4f && bs.hold <= 0) bs.on = 0;
}
static void drums_half(int hh);
static void drums_run(float *l, float *r)                /* a chunk, added to the synth's, which the kick has pushed down */
{
    int i;
    if (duck_to > 1e-4f || duck_now > 1e-4f) for (i = 0; i < CH; i++) {
        duck_now += (duck_to - duck_now) * (duck_to > duck_now ? 0.012f : 0.0006f);
        if (duck_now > duck_to - 0.02f) duck_to *= 0.9f;
        l[i] *= 1.0f - duck_now; r[i] *= 1.0f - duck_now;
    }
    half[0] = (dv[0].on ? 1u : 0u) | (dv[2].on ? 4u : 0u); half[1] = (dv[1].on ? 2u : 0u) | (dv[3].on ? 8u : 0u);
    if (!half[0]) { half[0] = half[1]; half[1] = 0u; }
    else if (!half[1] && half[0] == 5u) { half[0] = 1u; half[1] = 4u; }
    if (bs.on) half[half[0] && (half[1] == 0u || (half[1] & (half[1] - 1u)) == 0u)] |= 1u << DR_BASS;        /* (to the core with less to do) */
    if (!half[0]) return;
    both(drums_half);
    halves_add(l, r);
}
static HOT void drums_half(int hh)            /* a pass each for the sine, the noise or squares, and the rest: a loop with everything in it takes over twice as long */
{
    static const float HF[6] = {205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f};
    float *l = hl[hh], *r = hr[hh], level = 0.00016f * (float)dsp_kit.level * (float)dsp_kit.level, x[CH];     /* 0.9 at 75 */
    int n, i;
    if (half[hh] >> DR_BASS & 1u) bass_run(l, r, level);
    for (n = 0; n < NDRUM; n++) {
        float gl = dv[n].amp * dv[n].vl * level, gr = dv[n].amp * dv[n].vr * level, drv = dv[n].drv, norm = 1.0f / tanh_q(drv);
        int at = CH;                     /* the burst's next strike, if it is in this chunk */
        if (!(half[hh] >> n & 1u)) continue;
        if (dv[n].left > 0) {
            if (dv[n].wait <= CH) { at = dv[n].wait > 0 ? dv[n].wait - 1 : 0; dv[n].left--; dv[n].wait = dv[n].gap - (CH - at); }
            else dv[n].wait -= CH;
        }
        if (dv[n].body > 0.0f && (dv[n].b > 1e-4f || at < CH)) {
            float up = dv[n].up, upd = dv[n].upd, b = dv[n].b * dv[n].body, bd = dv[n].bd, ph = dv[n].ph, inc = dv[n].inc, again = 0.7f * dv[n].body;
            if (dv[n].fm > 0.001f) {
                float ph2 = dv[n].ph2, ra = dv[n].ratio, fm = dv[n].fm / dv[n].body;
                for (i = 0; i < CH; i++) {
                    float d = inc * (1.0f + up), q;
                    if (i == at && b < again) b = again;
                    up *= upd; b *= bd;
                    ph += d; if (ph >= 1.0f) ph -= 1.0f;
                    ph2 += d * ra; ph2 -= fm_floorf(ph2);
                    q = ph + fm_sin_turns(ph2) * fm * b; q -= fm_floorf(q);
                    x[i] = fm_sin_turns(q) * b;
                }
                dv[n].ph2 = ph2;
            } else for (i = 0; i < CH; i++) {
                if (i == at && b < again) b = again;
                b *= bd;
                ph += inc * (1.0f + up); up *= upd; if (ph >= 1.0f) ph -= 1.0f;
                x[i] = fm_sin_turns(ph) * b;
            }
            dv[n].up = up; dv[n].ph = ph; dv[n].b = b / dv[n].body;
        } else { for (i = 0; i < CH; i++) x[i] = 0.0f; dv[n].b = 0.0f; }
        if (dv[n].a > 1e-4f || at < CH) {
            float a = dv[n].a * dv[n].air, ad = dv[n].ad, s1 = dv[n].s1, s2 = dv[n].s2, g = dv[n].g, k = dv[n].k, hi = dv[n].high, bp = 1.0f - hi, me = 0.3f * dv[n].metal, no = (1.0f - dv[n].metal) * 4.656612875e-10f, air = dv[n].air;
            uint32_t ns = dr_r2[hh].s;
            if (me > 0.0f) {
                uint32_t q0 = dv[n].sq[0], q1 = dv[n].sq[1], q2 = dv[n].sq[2], q3 = dv[n].sq[3], q4 = dv[n].sq[4], q5 = dv[n].sq[5], d[6];
                for (i = 0; i < 6; i++) d[i] = (uint32_t)(HF[i] * (4.1f / SR * 65536.0f) * dv[n].sqi) << 16;
                for (i = 0; i < CH; i++) {
                    float w, h;
                    q0 += d[0]; q1 += d[1]; q2 += d[2]; q3 += d[3]; q4 += d[4]; q5 += d[5];
                    ns = ns * 1664525u + 1013904223u;
                    w = me * (float)(6 - 2 * (int)((q0 >> 31) + (q1 >> 31) + (q2 >> 31) + (q3 >> 31) + (q4 >> 31) + (q5 >> 31))) + no * (float)(int32_t)ns;
                    if (i == at) a = air;
                    a *= ad;
                    h = w - s2 - k * s1; s1 += g * h; s2 += g * s1;
                    x[i] += (h * hi + s1 * bp) * a;
                }
                dv[n].sq[0] = q0; dv[n].sq[1] = q1; dv[n].sq[2] = q2; dv[n].sq[3] = q3; dv[n].sq[4] = q4; dv[n].sq[5] = q5;
            } else for (i = 0; i < CH; i++) {
                float h;
                ns = ns * 1664525u + 1013904223u;
                if (i == at) a = air;
                a *= ad;
                h = no * (float)(int32_t)ns - s2 - k * s1; s1 += g * h; s2 += g * s1;
                x[i] += (h * hi + s1 * bp) * a;
            }
            dv[n].a = air > 0.0f ? a / air : 0.0f; dv[n].s1 = s1; dv[n].s2 = s2; dr_r2[hh].s = ns;
        }
        {
            float hn = dv[n].hn, hold = dv[n].hold, y = dv[n].held;
            if (hold <= 1.0f) for (i = 0; i < CH; i++) { y = tanh_q(x[i] * drv) * norm; l[i] += y * gl; r[i] += y * gr; }
            else for (i = 0; i < CH; i++) {
                hn += 1.0f;
                if (hn >= hold) { hn = hn > 1e5f ? 0.0f : hn - hold; y = tanh_q(x[i] * drv) * norm; }
                l[i] += y * gl; r[i] += y * gr;
            }
            dv[n].hn = hn; dv[n].held = y;
        }
        if (dv[n].a < 1e-4f && dv[n].b * dv[n].body < 1e-4f && dv[n].left <= 0) { dv[n].on = 0; dv[n].held = dv[n].s1 = dv[n].s2 = 0.0f; }
    }
}
static struct { int k, left[NLANE], skip, note, muted; float next[NLANE], gap[NLANE], vel[NLANE]; } ds = {.k = -1};           /* the steps: skip: lanes just recorded ahead of theirs; note: the bass's */
static void drums_quiet(void) { int n; for (n = 0; n < NDRUM; n++) { dv[n].on = 0; ds.left[n] = 0; dv[n].left = 0; dv[n].s1 = dv[n].s2 = dv[n].held = 0.0f; } bs.on = ds.left[DR_BASS] = 0; duck_to = duck_now = 0.0f; }
/* ---- their steps: as long as the synth's and beginning with them, but their pattern has a length of its own and goes round by itself */
static void drum_strike(int n, float vel, int accent, int note)
{
    if (n == DR_BASS) bass_hit(note, vel, accent); else drum_hit(n, vel, accent);
    dsp_view.dhit[n]++;
}
static void drums_begin(void) { int n; ds.k = -1; ds.skip = 0; for (n = 0; n < NLANE; n++) ds.left[n] = 0; }
static void drums_step(int pat, float beat)              /* beat: sq.beats now */
{
    const drum_pat_t *p = &dsp_drum[pat];
    float gap = seq_len(&dsp_pat[pat], sq.k) / STEPS_A_BEAT[clampi(dsp_pat[pat].rate, 0, 5)];
    int n;
    ds.k = (ds.k + 1) % clampi(p->len, 1, NSTEP);
    for (n = 0; n < NLANE; n++) {
        uint32_t s = p->s[n][ds.k], hits = DS_HITS(s);
        ds.left[n] = 0;
        if (!(s & 3u) || ds.skip >> n & 1 || dsp_kit.mute >> n & 1u || rng_uni(&dr_rng) * 8.0f >= (float)DS_CHANCE(s)) continue;
        ds.vel[n] = (s & 3u) == DS_SOFT ? 0.45f : (s & 3u) == DS_HIT ? 0.78f : 1.0f;
        if (n == DR_BASS) ds.note = p->note[ds.k];
        drum_strike(n, ds.vel[n], (s & 3u) == DS_ACCENT, ds.note);
        ds.left[n] = (int)hits - 1; ds.gap[n] = gap / (float)hits; ds.next[n] = beat + ds.gap[n];
    }
    ds.skip = 0;
}
static void drums_more(float beat)                       /* several in a step */
{
    int n;
    for (n = 0; n < NLANE; n++) if (dsp_kit.mute >> n & 1u) ds.left[n] = 0; else if (ds.left[n] > 0 && beat >= ds.next[n]) { ds.left[n]--; ds.next[n] += ds.gap[n]; drum_strike(n, ds.vel[n] * 0.8f, 0, ds.note); }
    n = dsp_kit.mute >> DR_BASS & 1u;
    if (n && !ds.muted) bass_stop();
    ds.muted = n;
}
static volatile uint32_t dqw, dqr;
static volatile uint16_t dq[16];          /* the lane, the bass's note << 3, how hard << 10 */
void dsp_drum_key(int lane, int vel)                     /* the main loop: a drum by hand; recorded while it plays, if REC is on */
{
    if (dqw - dqr >= 16u) return;
    dq[dqw % 16u] = (uint16_t)(lane | clampi(vel, 1, 127) >> 1 << 10);
    BARRIER();
    dqw++;
}
void dsp_bass_key(int note, int vel)
{
    if (dqw - dqr >= 16u) return;
    dq[dqw % 16u] = (uint16_t)(DR_BASS | clampi(note, 0, 127) << 3 | clampi(vel, 1, 127) >> 1 << 10);
    BARRIER();
    dqw++;
}
static void drum_in(int n, float vel, int note)
{
    drum_strike(n, vel, vel > 0.85f, note);
    if (dsp_rec && sq.on) {
        drum_pat_t *p = &dsp_drum[sq.pat];
        int len = clampi(p->len, 1, NSTEP), ahead = sq.t >= seq_start(&dsp_pat[sq.pat], sq.k + 1) - 0.5f, k = ds.k < 0 ? 0 : ahead ? (ds.k + 1) % len : ds.k % len;
        if (ahead || ds.k < 0) ds.skip |= 1 << n;
        p->s[n][k] = (uint8_t)((p->s[n][k] & 3u ? p->s[n][k] & ~3u : 0u) | (vel > 0.85f ? DS_ACCENT : vel < 0.5f ? DS_SOFT : DS_HIT));
        if (n == DR_BASS) p->note[k] = (uint8_t)note;
        dsp_seq_edits++;
    }
}
static void drum_keys(void)
{
    while (dqr != dqw) { uint32_t q = dq[dqr % 16u]; dqr++; drum_in((int)(q & 7u), (float)((q >> 10) * 2u + 1u) / 127.0f, (int)(q >> 3 & 127u)); }
}
static int drum_of(int note)             /* General MIDI's, channel 10 */
{
    return note <= 36 ? DR_KICK : note >= 37 && note <= 40 ? DR_SNARE : note == 42 || note == 44 || note == 46 ? DR_HAT : DR_PERC;
}
