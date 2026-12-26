/* the bass: in tune on every note, no click where a note takes over from another, as long as HOLD says, and nothing left.
 * gcc -O2 -DPLAT_HOST -I$FM1_BASE/include bass.c ../../app/zip_frames.c -lm; "bass wav" writes /tmp/out/bassline.raw (s16 mono, 44.1 kHz) */
#include "../../app/dsp.c"
#include "cores.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
static float L[CH], R[CH], rec[44100 * 12];
static int bad;
static void fail(int c, const char *s) { if (c) { bad++; printf("FAILED: %s\n", s); } }
static int play(int n)                   /* chunks, into rec */
{
    int i, k; for (k = 0; k < n; k++) { memset(L, 0, sizeof L); memset(R, 0, sizeof R); drums_run(L, R); for (i = 0; i < CH; i++) { rec[k * CH + i] = L[i]; if (!isfinite(L[i])) bad++; } } return n * CH;
}
static double freq(int from, int to)     /* by its rising zero crossings */
{
    int i, n = 0; double a = 0, b = 0;
    for (i = from + 1; i < to; i++) if (rec[i - 1] < 0 && rec[i] >= 0) { double t = i - 1 + rec[i - 1] / (rec[i - 1] - rec[i]); if (!n) a = t; b = t; n++; }
    return n > 1 ? (n - 1) * 44100.0 / (b - a) : 0;
}
int main(int c, char **v)
{
    static const bass_set_t B = BASS_DEFAULTS; int n, i, k, m; double worst = 0, w90 = 0;
    (void)v; dsp_init(); dsp_kit = (drum_set_t){{0}, 40, 75, 0, {{0}}}; for (i = 0; i < NPAT; i++) { dsp_pat[i].steps = 16; dsp_pat[i].rate = 3; }
    for (n = BASS_LO; n <= BASS_HI; n++) {       /* in tune, once the sweep is over */
        double f, want = 440 * pow(2, (n - 69) / 12.0); dsp_bass = B; dsp_bass.hold = 64; drums_quiet(); bass_hit(n, 1, 0); k = play(1000);
        f = 1200 * log2(freq(13000, k) / want); worst = fmax(worst, fabs(f)); f = 1200 * log2(freq(3969, k) / want); w90 = fmax(w90, fabs(f));
    }
    printf("in tune within %.2f cents (from 90 ms on %.1f)\n", worst, w90); fail(worst > 1 || w90 > 5, "the bass is in tune");
    {   /* a new note on top of a held one: no step in the wave beyond what the waves themselves have */
        double d0 = 0, d1 = 0; int last = 2; rec[0] = rec[1] = 0; dsp_bass = B; dsp_bass.hold = 64; dsp_bass.punch = 0; drums_quiet();
        for (m = 0; m < 200; m++) { int at; double p2 = rec[last - 2], p1 = rec[last - 1]; bass_hit(30 + m * 7 % 24, m % 3 ? 1 : 0.45f, 0); at = play(20 + m % 37); last = at; for (i = 0; i < at; i++) { double d = fabs(rec[i] - 2 * p1 + p2); p2 = p1; p1 = rec[i]; if (i < CH + 2) d1 = fmax(d1, d); else d0 = fmax(d0, d); } }
        printf("sharpest bend held %.4f, at a new note %.4f\n", d0, d1); fail(d1 > 0.02, "a new note clicks");
    }
    for (m = 0; m <= 64; m += 16) {      /* HOLD */
        double top = 0; dsp_bass = B; dsp_bass.hold = (uint8_t)m; dsp_bass.decay = -100; drums_quiet(); bass_hit(48, 1, 0); k = play(3600); for (i = 0; i < k; i++) top = fmax(top, fabs(rec[i]));
        for (i = k - 1; i > 0 && fabs(rec[i]) < 0.7 * top; i--) { } printf("HOLD %d: %.0f ms at level (%.0f)\n", m / 4, i / 44.1, m * 125 / 4.0); fail(fabs(i / 44.1 - m * 125 / 4.0) > 60, "HOLD"); fail(bs.on, "it ends");
    }
    for (m = 0; m <= 100; m += 25) { double e = 0, p = 0, h3 = 0, h1 = 0, s; dsp_bass = B; dsp_bass.hold = 64; dsp_bass.drive = (uint8_t)m; drums_quiet(); bass_hit(45, 1, 0); k = play(1000); { double a[4] = {0}; for (i = 8000; i < k; i++) { s = i * 2 * M_PI * 110 / 44100; e += rec[i] * rec[i]; p = fmax(p, fabs(rec[i])); a[0] += rec[i] * sin(s); a[1] += rec[i] * cos(s); a[2] += rec[i] * sin(3 * s); a[3] += rec[i] * cos(3 * s); } h1 = hypot(a[0], a[1]); h3 = hypot(a[2], a[3]); }
        printf("DRIVE %d: peak %.2f, %.1f dB, third harmonic %.1f dB\n", m, p, 10 * log10(e / (k - 8000)), 20 * log10(h3 / h1 + 1e-9)); fail(p > 0.9, "too loud"); }
    { double e = 0; drums_quiet(); drum_hit(DR_KICK, 1, 0); k = play(300); for (i = 0; i < k; i++) e = fmax(e, fabs(rec[i])); printf("the kick's peak %.2f\n", e); }
    if (c > 1) {     /* a line, with DEEP's kick */
        static const uint8_t N[16] = {33, 0, 0, 33, 0, 0, 45, 0, 36, 0, 0, 36, 0, 40, 43, 0}; FILE *o = fopen("/tmp/out/bassline.raw", "wb"); int s; if (!o) { perror("/tmp/out"); return 1; } dsp_bass = B; drums_quiet();
        for (s = 0; s < 64; s++) { if (s % 4 == 0) drum_hit(DR_KICK, 1, 0); if (N[s % 16]) bass_hit(N[s % 16], 0.78f, 0); k = play(172); for (i = 0; i < k; i++) { short q = (short)(20000 * rec[i]); fwrite(&q, 2, 1, o); } } fclose(o);
    }
    printf("failures: %d\n", bad); return bad != 0;
}
