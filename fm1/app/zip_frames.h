#pragma once
#define ZIP_FRAMES 24
#define ZIP_BINS 1536                    /* to 18 kHz: a bin is 48000 / 4096 Hz */
typedef struct { int root; float seconds, max; } zip_src_t;
extern const zip_src_t ZIP_SRC[7];
extern const unsigned char ZIP_MAG[7][ZIP_FRAMES][ZIP_BINS];
