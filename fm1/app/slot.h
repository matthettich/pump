/* pump on the FM-1: r47's test of a bigger app slot (fm1.toml, app_end). Copyright (c) 2026 wake.
 * 240,000 bytes that follow from their places, so that the app fills its slot nearly to the end, and a look at the start whether
 * they all came through the update and read back right. For that one version: take SLOT_TEST out of app.h once it is known */
#pragma once
#define SLOT_WORDS 60000u
#if defined PLAT_HOST || defined __wasm__
static int slot_bad(void) { return 0; }
#else
#define SW(i) (((i) + 1u) * 2654435761u ^ ((i) + 1u) << 7)
#define SW4(i) SW(i), SW((i) + 1u), SW((i) + 2u), SW((i) + 3u)
#define SW20(i) SW4(i), SW4((i) + 4u), SW4((i) + 8u), SW4((i) + 12u), SW4((i) + 16u)
#define SW100(i) SW20(i), SW20((i) + 20u), SW20((i) + 40u), SW20((i) + 60u), SW20((i) + 80u)
#define SW500(i) SW100(i), SW100((i) + 100u), SW100((i) + 200u), SW100((i) + 300u), SW100((i) + 400u)
#define SW2K(i) SW500(i), SW500((i) + 500u), SW500((i) + 1000u), SW500((i) + 1500u)
#define SW10K(i) SW2K(i), SW2K((i) + 2000u), SW2K((i) + 4000u), SW2K((i) + 6000u), SW2K((i) + 8000u)
static const volatile uint32_t slot_fill[SLOT_WORDS] = {SW10K(0u), SW10K(10000u), SW10K(20000u), SW10K(30000u), SW10K(40000u), SW10K(50000u)};      /* (volatile: read from the flash, not worked out here) */
static int slot_bad(void)                /* how many of them are wrong */
{
    uint32_t i;
    int n = 0;
    for (i = 0; i < SLOT_WORDS; i++) n += slot_fill[i] != SW(i);
    return n;
}
#endif
