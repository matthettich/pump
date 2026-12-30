/* pump on the FM-1: the speed test (GLO's second page). Copyright (c) 2026 wake. Part of dsp.c.
 * How long the render takes on this very FM-1, for the heaviest sounds, and for five small loops of known work: the emulator's
 * answers to compare with are in the README. */
#pragma once
#include "plat.h"
static float sp_x[CH];
#define SP_LOOP { \
    int m; \
    for (m = 0; m < 40; m++, s++) { \
        float w1 = s->w1, w2 = s->w2, w3 = s->w3, w4 = s->w4, v = s->v; \
        int i; \
        for (i = 0; i < CH; i++) { float w; v = 0.3f * (w3 - v) + w4; w = x[i] - 0.4f * v; w4 = w3; w3 = w2; w2 = w1; w1 = w; x[i] = 0.4f * w + v; } \
        s->w1 = w1; s->w2 = w2; s->w3 = w3; s->w4 = w4; s->v = v; \
    } }
static __attribute__((noinline)) void sp_flash(csec_t *restrict s, float *restrict x) SP_LOOP
static PLAT_RAM_CODE __attribute__((noinline)) void sp_ram(csec_t *restrict s, float *restrict x) SP_LOOP
static uint32_t sp_kernel(int k)         /* ticks, 24 a microsecond */
{
    static volatile uint32_t sink;
    uint32_t t, a = 1u;
    int i, j;
    float f = 0.0f;
    for (i = 0; i < CH; i++) sp_x[i] = (float)(i & 7) * 0.1f;
    if (k < 2) gd_forget();              /* (these two work in COIL's memory, where the second track's GLOSS may have DIGI's waves) */
    for (i = 0; i <= COIL_SECT; i++) csec[0][0][i].w1 = csec[0][0][i].w2 = csec[0][0][i].w3 = csec[0][0][i].w4 = csec[0][0][i].v = 0.01f;
    t = plat_ticks24();
    if (k == 0) for (i = 0; i < 10; i++) sp_flash(csec[0][0], sp_x);
    else if (k == 1) for (i = 0; i < 10; i++) PLAT_FAR(sp_ram)(csec[0][0], sp_x);
    else if (k == 2) for (i = 0; i < 30000; i++) { a = a * 1664525u + 1013904223u; a ^= a >> 7; }
    else if (k == 3) { for (j = 0; j < 8; j++) for (i = 0; i < 4096; i += 4) f += zre[i] + zre[i + 1] + zre[i + 2] + zre[i + 3]; }
    else for (i = 0; i < 1024; i++) a += ((const unsigned char *)ZIP_BITS)[(uint32_t)i * 64u];
    t = plat_ticks24() - t;
    sink = a + (uint32_t)(int32_t)fm_clampf(f, -1e6f, 1e6f);
    (void)sink;
    return t;
}
