/* SPDX-License-Identifier: MIT
 * BIG SCREEN SFX: the pictures (app/icons.c, tools/build_icons.py) */
#pragma once
#include <stdint.h>
#define ICON_S 64
#define ICON_N 240
/* bank b: its picture ICON_BANK(b), its sound i ICON_SND(b, i); then BOOM and SLATE. A picture: bytes (len-1) << 4 |
 * colour, colour 0 transparent, the others ICON_PAL[picture][colour] (RGB565), row by row */
#define ICON_BANK(b) ((b) * 17u)
#define ICON_SND(b, i) ((b) * 17u + 1u + (i))
#define ICON_BOOM 238u
#define ICON_SLATE 239u
extern const uint16_t ICON_PAL[240][16];
extern const uint32_t ICON_OFF[241];
extern const uint8_t ICON_DATA[225777];
