#pragma once
#include <stdint.h>
#define ZIP_FRAMES 24
#define ZIP_BINS 1536                    /* to 18 kHz: a bin is 48000 / 4096 Hz */
typedef struct { int root; float seconds, max; } zip_src_t;
extern const zip_src_t ZIP_SRC[7];
/* a byte a bin, packed 32 at a time: where their words are << 12 | bits each << 8 | the least of them */
extern const unsigned ZIP_AT[7][ZIP_FRAMES][ZIP_BINS / 32], ZIP_BITS[];
static inline uint32_t zip_bin(const unsigned *at, int i)
{
    uint32_t a = at[i >> 5], w = a >> 8 & 15u, b = (uint32_t)(i & 31) * w;
    const unsigned *d = &ZIP_BITS[(a >> 12) + (b >> 5)];
    b &= 31u;
    return (a & 255u) + ((d[0] >> b | d[1] << 1 << (31u - b)) & ((1u << w) - 1u));
}
