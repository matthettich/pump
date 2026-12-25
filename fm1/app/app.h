/* pump on the FM-1: the app's half of the contract with fm1-base. Copyright (c) 2026 wake. */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "PUMP"
#define APP_SPLASH_RGB RGB(150, 110, 255)
#define APP_BLOCK 256u                   /* 5.8 ms at 44.1 kHz */
#define APP_TOUCH                        /* velocity from the keys */

enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_SEQ, OBJ_LOCK, OBJ_NOBJ };
#define APP_STORE_MAP {0xFC000u, 0xDC000u, 0xDE000u, 0xDA000u}

void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);

#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
