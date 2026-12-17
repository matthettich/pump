/* pump CHIP: Nuked OPM (opm.c / opm.h, unmodified, LGPL-2.1-or-later; YM2151 and YM2164 / OPP) as a shared library. Wrapper: see pump_nuked.h.
 * OPM_Clock is Nuked's phi1 (master / 2): 32 calls = one slot cycle = one frame, so the frame rate is 3579545 / 64 = 55930.4 Hz. */
#include <stdlib.h>
#include <string.h>
#include "pump_nuked.h"
#include "opm.h"

#define PUMPNK_RATE (3579545.0 / 64.0)
#define PEND 512
struct pumpnk_chip {
    opm_t chip; int dac, chiptype;
    float pend[PEND][2]; int pn, pr; int clk;
    int32_t cl, cr;   /* the mixer sums before the DAC, as the chip finishes them (left, right) */
};
static inline int32_t sext(int32_t v) { v &= 0x3ffff; if (v & 0x20000) v -= 0x40000; return v; }
static inline int32_t clamp16(int32_t v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }
int         pumpnk_abi(void) { return 1; }
const char* pumpnk_name(void) { return "Nuked OPM 1.0"; }
double      pumpnk_rate(void) { return PUMPNK_RATE; }
pumpnk_chip* pumpnk_create(void) { pumpnk_chip* c = (pumpnk_chip*)calloc(1, sizeof *c); if (c) OPM_Reset(&c->chip, opm_flags_none); return c; }
void pumpnk_destroy(pumpnk_chip* c) { free(c); }
void pumpnk_reset(pumpnk_chip* c, uint32_t arg) { c->chiptype = arg ? 1 : 0; OPM_Reset(&c->chip, c->chiptype ? opm_flags_ym2164 : opm_flags_none); c->pn = c->pr = c->clk = 0; c->cl = c->cr = 0; }
static void tick(pumpnk_chip* c)   /* one OPM_Clock; catch the finished mixer sums (right ends at cycle 13, left at 29: the sum is in mix2 afterwards) */
{
    int32_t o[2]; OPM_Clock(&c->chip, o, NULL, NULL, NULL);
    if (c->chip.cycles == 14) c->cr = clamp16(sext(c->chip.mix2[1]));
    if (c->chip.cycles == 30) c->cl = clamp16(sext(c->chip.mix2[0]));
}
static void conv(pumpnk_chip* c, float* l, float* r)   /* after 32 clocks */
{
    if (c->dac == 1) { *l = (float)c->cl * (1.0f / 32768.0f); *r = (float)c->cr * (1.0f / 32768.0f); }
    else { *l = (float)c->chip.dac_output[0] * (1.0f / 32768.0f); *r = (float)c->chip.dac_output[1] * (1.0f / 32768.0f); }
}
static void wclock(pumpnk_chip* c)
{
    tick(c);
    if (++c->clk == 32)
    {
        if (c->pn - c->pr < PEND) { float l, r; conv(c, &l, &r); c->pend[c->pn & (PEND - 1)][0] = l; c->pend[c->pn & (PEND - 1)][1] = r; c->pn++; }
        c->clk = 0;
    }
}
void pumpnk_write(pumpnk_chip* c, uint32_t reg, uint32_t v)
{
    OPM_Write(&c->chip, 0, (uint8_t)reg); wclock(c); wclock(c);
    OPM_Write(&c->chip, 1, (uint8_t)v); for (int i = 0; i < 62; ++i) wclock(c);   /* 2 + 62 = 64 clocks: two whole frames, so the frame phase never drifts */
}
void pumpnk_flush(pumpnk_chip* c) { c->pr = c->pn; }
void pumpnk_dac(pumpnk_chip* c, uint32_t mode) { c->dac = mode ? 1 : 0; }
static void next_frame(pumpnk_chip* c, float* l, float* r)
{
    if (c->pr < c->pn) { *l = c->pend[c->pr & (PEND - 1)][0]; *r = c->pend[c->pr & (PEND - 1)][1]; c->pr++; return; }
    if (c->clk) { while (c->clk) wclock(c); if (c->pr < c->pn) { *l = c->pend[c->pr & (PEND - 1)][0]; *r = c->pend[c->pr & (PEND - 1)][1]; c->pr++; return; } }
    for (int i = 0; i < 32; ++i) tick(c);
    conv(c, l, r);
}
void pumpnk_frames(pumpnk_chip* c, float* out, uint32_t n) { for (uint32_t i = 0; i < n; ++i) next_frame(c, out + 2 * i, out + 2 * i + 1); }
