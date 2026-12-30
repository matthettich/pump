/* A second track, ACID or OPL, beside every engine, and GLOSS (the synth's own, borrowed: one voice) beside those it plays beside:
 * each sounds to the last bit as it does alone, and the screen is the first's.
 * gcc -O2 -DPLAT_HOST -I$FM1_BASE/include tracks.c ../../app/zip_frames.c -lm */
#include "../../app/dsp.c"
#include "cores.h"
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#define NB 260
static const preset_t *const T[NENG] = {OR_PRESET, MO_PRESET, WO_PRESET, ZI_PRESET, CO_PRESET, AC_PRESET, OL_PRESET, GS_PRESET};
static float (*a)[NB][512], (*b)[NB][512];         /* two runs each, shared with the processes that make them */
static dsp_view_t (*see)[NB];
static trk_t t2;
static acid_t ac2;
static opl_t opl2;
static optab_t tab2;
#undef TK
#define TK (*tk)
static void second(int e, int p, int n, float *o)     /* block n of the second track, its notes with it */
{
    int i, c;
    tk = &t2;
    if (n == 0) {
        ac2.rng.s = 0xAC1Du;
        t2.acid = &ac2; t2.opl = &opl2; t2.tab = &tab2; room = fx_cap = 8; eng = e;
        for (i = 0; i < NPS[e]; i++) P[i] = T[e][p].v[i];
        apply(1);
    }
    if (n % 40 == 10) { vm_on(40 + n / 10, 0.9f); vm_on(47 + n / 10, 0.5f); vm_on(52, 1.0f); }
    if (n % 40 == 20) { vm.from = 45; vm_on(50, 0.7f); vm_off(52); }
    if (n % 40 == 30) for (i = 0; i < 128; i++) vm_off(i);
    if (n == 95) { int q = e == ENG_OPL ? OL_FEEDBACK : e == ENG_GLOSS ? GS_RES : AC_RES; P[q] = SPECS[e][q].hi; apply(0); }
    memset(o, 0, 512 * sizeof *o);
    for (c = 0; c < 256; c += CH) { slide_tick(c / CH); if (e == ENG_OPL) opl_render(o + c, o + 256 + c); else if (e == ENG_GLOSS) gloss_render(o + c, o + 256 + c); else acid_render(o + c, o + 256 + c); }
    tk = &tr1;
}
#undef TK
#define TK tr1
static void run(int e, int p, int e2, int p2, float (*x)[512], float (*y)[512], dsp_view_t *w)      /* e or e2 -1: not that one */
{
    int n, i;
    pid_t id = fork();                   /* (each from the same beginning) */
    if (id) { waitpid(id, &i, 0); if (i) { puts("FAIL a run crashed"); _exit(1); } return; }
    dsp_init();
    if (e >= 0) { dsp_set(e, T[e][p].v, 1); for (i = 0; i < 40; i++) dsp_render(x[0], x[0] + 256, 256); }
    for (n = 0; n < NB; n++) {
        if (e >= 0) {
            if (n % 50 == 5) { dsp_midi(0x90, 48, 100); dsp_midi(0x90, 55, 80); dsp_midi(0x90, 60, 120); }
            if (n % 50 == 30) { dsp_midi(0x80, 48, 0); dsp_midi(0x80, 55, 0); dsp_midi(0x80, 60, 0); }
            dsp_render(x[n], x[n] + 256, 256);
        }
        if (e2 >= 0) second(e2, p2, n, y[n]);
        if (w) w[n] = dsp_view;
    }
    _exit(0);
}
static int same_view(void)
{
    int n;
    unsigned i;
    for (n = 0; n < NB; n++) for (i = 0; i < sizeof(dsp_view_t); i++) if (((char *)&see[0][n])[i] != ((char *)&see[1][n])[i]) { printf("block %d, byte %u of %u\n", n, i, (unsigned)sizeof(dsp_view_t)); return 0; }
    return 1;
}
int main(void)
{
    static const struct { int e, p; } S[] = {{ENG_ACID, 0}, {ENG_ACID, 7}, {ENG_ACID, 13}, {ENG_OPL, 0}, {ENG_OPL, 3}, {ENG_OPL, 11},
        {ENG_GLOSS, 0}, {ENG_GLOSS, 7}, {ENG_GLOSS, 11}, {ENG_GLOSS, 14}, {ENG_GLOSS, 16}, {ENG_GLOSS, 21}, {ENG_GLOSS, 23}};       /* (a preset of each of GLOSS's machines) */
    int e, s, i, k, bad = 0, n = 0;
    a = mmap(0, 2 * sizeof *a, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0); b = mmap(0, 2 * sizeof *b, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    see = mmap(0, 2 * sizeof *see, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    for (s = 0; s < (int)(sizeof S / sizeof S[0]); s++) for (e = 0; e < NENG; e++) for (k = 0; k < 2; k++) {
        double m = 0, m2 = 0;
        int p = k ? 5 : 0, one, two, scr;
        if (S[s].e == ENG_GLOSS && !two_fits(e)) continue;      /* (there it is silent: two.c) */
        run(-1, 0, S[s].e, S[s].p, 0, b[0], 0);
        run(e, p, -1, 0, a[0], 0, see[0]);
        run(e, p, -1, 0, a[1], 0, see[1]);          /* (does it repeat at all? if not, this says nothing) */
        if (memcmp(a[0], a[1], sizeof a[0]) || !same_view()) { printf("engine %d preset %d doesn't repeat by itself\n", e, p); bad++; continue; }
        run(e, p, S[s].e, S[s].p, a[1], b[1], see[1]);
        for (i = 0; i < NB * 512; i++) { m = fmax(m, fabsf(a[0][0][i])); m2 = fmax(m2, fabsf(b[0][0][i])); }
        one = memcmp(a[0], a[1], sizeof a[0]) == 0; two = memcmp(b[0], b[1], sizeof b[0]) == 0; scr = same_view();
        n++;
        if (!one || !two || !scr || m < 0.01 || m2 < 0.01) { printf("FAIL engine %d preset %d beside %d.%d: %s%s%s peaks %.3f %.3f\n", e, p, S[s].e, S[s].p, one ? "" : "the first changed ", two ? "" : "the second changed ", scr ? "" : "the screen changed", m, m2); bad++; }
    }
    printf("pairs: %d, failures: %d\n", n, bad);
    return bad != 0;
}
