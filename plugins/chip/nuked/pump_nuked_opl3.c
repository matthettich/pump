/* pump CHIP: Nuked OPL3 (opl3.c / opl3.h, unmodified, LGPL-2.1-or-later) as a shared library. Wrapper: see pump_nuked.h.
 * The chip runs at its own rate (14318180 / 288 = 49715.9 Hz) with OPL3_Generate (never OPL3_GenerateResampled), each frame through the DAC stage. */
#include <stdlib.h>
#include <string.h>
#include "pump_nuked.h"
#include "opl3.h"

#define PUMPNK_RATE (14318180.0 / 288.0)
struct pumpnk_chip { opl3_chip chip; int dac; };

static inline int dacq(int x)   /* YAC512: |x| < 512 exact; each doubling above drops one more LSB (shift 1 at 512, up to 6 at 16384); floor in two's complement */
{
    int a = x < 0 ? -x : x, s = a >= 16384 ? 6 : a >= 8192 ? 5 : a >= 4096 ? 4 : a >= 2048 ? 3 : a >= 1024 ? 2 : a >= 512 ? 1 : 0;
    return x & ~((1 << s) - 1);
}
int         pumpnk_abi(void) { return 1; }
const char* pumpnk_name(void) { return "Nuked OPL3 1.8"; }
double      pumpnk_rate(void) { return PUMPNK_RATE; }
pumpnk_chip* pumpnk_create(void) { pumpnk_chip* c = (pumpnk_chip*)calloc(1, sizeof *c); if (c) OPL3_Reset(&c->chip, (uint32_t)(PUMPNK_RATE + 0.5)); return c; }
void pumpnk_destroy(pumpnk_chip* c) { free(c); }
void pumpnk_reset(pumpnk_chip* c, uint32_t arg) { OPL3_Reset(&c->chip, arg ? arg : (uint32_t)(PUMPNK_RATE + 0.5)); }
void pumpnk_write(pumpnk_chip* c, uint32_t reg, uint32_t v) { OPL3_WriteReg(&c->chip, (uint16_t)reg, (uint8_t)v); }
void pumpnk_flush(pumpnk_chip* c) { (void)c; }
void pumpnk_dac(pumpnk_chip* c, uint32_t mode) { c->dac = mode ? 1 : 0; }
void pumpnk_frames(pumpnk_chip* c, float* out, uint32_t n)
{
    for (uint32_t i = 0; i < n; ++i)
    {
        int16_t s[2]; OPL3_Generate(&c->chip, s);
        if (!c->dac) { out[2 * i] = (float)dacq(s[0]) * (1.0f / 32768.0f); out[2 * i + 1] = (float)dacq(s[1]) * (1.0f / 32768.0f); }
        else { out[2 * i] = (float)s[0] * (1.0f / 32768.0f); out[2 * i + 1] = (float)s[1] * (1.0f / 32768.0f); }
    }
}
