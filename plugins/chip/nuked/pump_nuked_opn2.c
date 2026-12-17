/* pump CHIP: Nuked OPN2 (ym3438.c / ym3438.h, unmodified, LGPL-2.1-or-later) as a shared library. Wrapper: see pump_nuked.h.
 * OPN2_Clock is called 24 times per frame (one slot cycle) and the 24 outputs are summed, so the frame rate is 53693175 / 7 / 144 = 53267.04 Hz.
 * Nuked's chip type is a library global: it is set again before every frame, so instances in different DAC modes work one after the other; two
 * instances in DIFFERENT modes rendering at the very same moment on two threads can still pick up each other's mode for a frame (see HANDOVER). */
#include <stdlib.h>
#include <string.h>
#include "pump_nuked.h"
#include "ym3438.h"

#define PUMPNK_RATE (53693175.0 / 7.0 / 144.0)
#define PEND 512
struct pumpnk_chip {
    ym3438_t chip;
    int dac;                 /* 0 YM2612, 1 YM3438, 2 Clean */
    float pend[PEND][2]; int pn, pr;   /* frames made while registers were written (ring) */
    int clk; int32_t accl, accr;       /* clocks done inside a write: part of a frame */
    float dcl, dcr;          /* Clean: the chip's constant offset, a slow average, taken out */
};
int         pumpnk_abi(void) { return 1; }
const char* pumpnk_name(void) { return "Nuked OPN2 1.0.9"; }
double      pumpnk_rate(void) { return PUMPNK_RATE; }
static void apply_type(pumpnk_chip* c) { OPN2_SetChipType(c->dac == 0 ? ym3438_mode_ym2612 : 0); }
pumpnk_chip* pumpnk_create(void) { pumpnk_chip* c = (pumpnk_chip*)calloc(1, sizeof *c); if (c) { apply_type(c); OPN2_Reset(&c->chip); } return c; }
void pumpnk_destroy(pumpnk_chip* c) { free(c); }
void pumpnk_reset(pumpnk_chip* c, uint32_t arg) { (void)arg; apply_type(c); OPN2_Reset(&c->chip); c->pn = c->pr = c->clk = 0; c->accl = c->accr = 0; c->dcl = c->dcr = 0; }
static void conv(pumpnk_chip* c, int32_t l, int32_t r, float* ol, float* orr)
{
    float a = (float)l * (1.0f / 32768.0f), b = (float)r * (1.0f / 32768.0f);
    if (c->dac == 2) { c->dcl += (a - c->dcl) * 0.001f; c->dcr += (b - c->dcr) * 0.001f; a -= c->dcl; b -= c->dcr; }
    *ol = a; *orr = b;
}
static void wclock(pumpnk_chip* c)
{
    Bit16s b[2]; apply_type(c); OPN2_Clock(&c->chip, b); c->accl += b[0]; c->accr += b[1];
    if (++c->clk == 24)
    {
        if (c->pn - c->pr < PEND) { float l, r; conv(c, c->accl, c->accr, &l, &r); c->pend[c->pn & (PEND - 1)][0] = l; c->pend[c->pn & (PEND - 1)][1] = r; c->pn++; }
        c->clk = 0; c->accl = c->accr = 0;
    }
}
void pumpnk_write(pumpnk_chip* c, uint32_t reg, uint32_t v)
{
    uint32_t p = (reg >> 8) & 1 ? 2 : 0;
    OPN2_Write(&c->chip, p, (uint8_t)reg); wclock(c); wclock(c);
    OPN2_Write(&c->chip, p + 1, (uint8_t)v); for (int i = 0; i < 32; ++i) wclock(c);
}
void pumpnk_flush(pumpnk_chip* c) { c->pr = c->pn; }
void pumpnk_dac(pumpnk_chip* c, uint32_t mode) { c->dac = mode > 2 ? 0 : (int)mode; apply_type(c); }
static void next_frame(pumpnk_chip* c, float* l, float* r)
{
    if (c->pr < c->pn) { *l = c->pend[c->pr & (PEND - 1)][0]; *r = c->pend[c->pr & (PEND - 1)][1]; c->pr++; return; }
    if (c->clk) { while (c->clk) wclock(c); if (c->pr < c->pn) { *l = c->pend[c->pr & (PEND - 1)][0]; *r = c->pend[c->pr & (PEND - 1)][1]; c->pr++; return; } }
    int32_t sl = 0, sr = 0; Bit16s b[2];
    apply_type(c);
    for (int i = 0; i < 24; ++i) { OPN2_Clock(&c->chip, b); sl += b[0]; sr += b[1]; }
    conv(c, sl, sr, l, r);
}
void pumpnk_frames(pumpnk_chip* c, float* out, uint32_t n) { for (uint32_t i = 0; i < n; ++i) next_frame(c, out + 2 * i, out + 2 * i + 1); }
