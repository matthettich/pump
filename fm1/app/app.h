/* pump on the FM-1: the app's half of the contract with fm1-base. Copyright (c) 2026 wake. */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "PUMP"
#define APP_SPLASH_RGB RGB(150, 110, 255)
#define APP_BLOCK 256u                   /* 5.8 ms at 44.1 kHz */
#define FM1B_ERASE_SLICED 1              /* a save erases the flash in windows of 1 ms, the sound on between them */
#define APP_STORE_BOUNCE 1               /* the store works through one 256-byte page, not a whole object: 3.6 KB of RAM less (r73); the same flash */
#define APP_TOUCH                        /* velocity from the keys */

enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_SEQ, OBJ_LOCK, OBJ_USER, OBJ_USER2, OBJ_DRUM, OBJ_BASS, OBJ_DRUMX, OBJ_TWO, OBJ_TWOLOCK, OBJ_MOD, OBJ_GROW, OBJ_NOBJ };
#define APP_STORE_MAP {0xFC000u, 0xDC000u, 0xDE000u, 0xDA000u, 0xD8000u, 0xD6000u, 0xD4000u, 0xD2000u, 0xD0000u, 0xE5000u, 0xCE000u, 0xCC000u, 0xCA000u}

void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);

#define APP_TICK_FAST                    /* MIDI clock out */
void app_tick_fast(void);
#define APP_SYSEX                        /* presets to and from a computer (user.h) */
int app_sysex(const uint8_t *p, uint32_t n);

#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
