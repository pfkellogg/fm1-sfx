/* SPDX-License-Identifier: MIT
 * Copyright (C) 2026 Patrick Kellogg (aikellogg.com). Built on fm1-base by Charles Vestal (MPL-2.0). */
/* BIG SCREEN SFX: sound effects for people making movies, on the M-VAVE FM-1. This header is the app's half of the
 * contract with the platform (device/unity.c, host/plat_host.c). */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "BIG SCREEN SFX"
#define APP_SPLASH_RGB RGB(255, 196, 64)
#define APP_BLOCK 256u                   /* frames per audio block: 5.8 ms at 44.1 kHz */
#define APP_TOUCH                        /* velocity from the keys (lib/touch.h): a soft tap, a quieter hit */
#define APP_REDRAW                       /* the mirror lost a part: the whole screen again */
void app_redraw(void);

/* the store: settings, the panel's calibration (the platform's), the cue pass */
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_CUE, OBJ_PAT, OBJ_NOBJ };
#define APP_STORE_MAP {0xFC000u, 0xDC000u, 0xD8000u, 0xD6000u}

#define APP_FILE_OBJS {{OBJ_SETTINGS, PLAT_FK_SETTINGS, PLAT_FF_READ | PLAT_FF_WRITE, "settings"}, \
                       {OBJ_CUE, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "cue"}, \
                       {OBJ_PAT, PLAT_FK_PATTERN, PLAT_FF_READ | PLAT_FF_WRITE, "pattern"}}
int app_file_busy(void);
void app_file_changed(uint32_t obj);

void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);

#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
