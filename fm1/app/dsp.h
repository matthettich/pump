/* pump on the FM-1: ORBIT, MODAL, WOB, ZIP and COIL in single precision. Copyright (c) 2026 wake. */
#pragma once
#include <stdint.h>
#include "presets.h"

enum { ENG_ORBIT, ENG_MODAL, ENG_WOB, ENG_ZIP, ENG_COIL, NENG };
#define DSP_CHUNK 32                     /* the control tick, as in the plugins */
#define ORBIT_VOICES 6                   /* the plugins have 8; these are what one core carries */
#define MODAL_VOICES 6
#define WOB_PARTIALS 64                  /* the plugin has up to 256 */
#define ZIP_VOICES 6
#define ZIP_LOOP 2048                    /* the longest loop, samples (the plugin's: 4096) */
#define ZIP_WAVE 116                     /* points of its picture */
#define COIL_VOICES 4
#define TRAIL 512                        /* points of ORBIT's path (a power of two) */

void dsp_init(void);
/* main loop: play these settings from the next block on (another engine or preset: after a short fade) */
void dsp_set(int eng, const float *v, int fresh);
void dsp_key(int note, int vel);         /* main loop: vel 0 = off */
void dsp_midi(uint32_t st, uint32_t d1, uint32_t d2);   /* render context */
void dsp_render(float *l, float *r, int n);             /* render context; n a multiple of DSP_CHUNK */
void dsp_bpm(float b);                   /* WOB's clock */
void dsp_voice_cap(int cap);             /* new notes keep to this many voices */
void dsp_panic(void);

/* what the screen reads: written by the render, a torn read only misplaces a pixel */
typedef struct {
    volatile int eng, voices;
    volatile float level;
    float trail[TRAIL][3];               /* ORBIT: the newest voice's path, centred and scaled */
    volatile uint32_t trail_w;
    volatile float chaos;
    volatile float mlev[48], mrat[48];   /* MODAL: the newest voice's modes */
    volatile int nm;
    volatile float plev[WOB_PARTIALS + 1];   /* WOB: each partial's level, 1-based */
    volatile float wob, cut, f0;
    volatile float zw[ZIP_WAVE];         /* ZIP: the newest voice's loop, its peak at 1 */
    volatile int zlen;
    volatile uint32_t zgrab;             /* loops grabbed so far */
    volatile float clev[COIL_VOICES];    /* COIL: each voice's level */
    volatile uint32_t chit[COIL_VOICES]; /* and its kicks so far */
} dsp_view_t;
extern dsp_view_t dsp_view;
