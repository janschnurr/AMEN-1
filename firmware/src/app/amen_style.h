/* SPDX-License-Identifier: GPL-3.0-only */
/* AMEN-1 design tokens (SPEC.md section 7.1): the pink/lilac palette that matches the FM-1's
 * case, and the fixed colour of each of the four knobs (OP-1 principle: a parameter is always
 * drawn in its knob's colour). Needs RGB() from gfx.c. */
#pragma once

#define AM_BG RGB(26, 14, 32)        /* very dark aubergine: the background, never pure black */
#define AM_BG2 RGB(44, 26, 54)       /* raised surfaces, rules */
#define AM_INK RGB(250, 236, 246)    /* text on the background */
#define AM_MUTE RGB(150, 124, 164)   /* labels, secondary text */
#define AM_PINK RGB(255, 64, 160)    /* primary: magenta, as the case */
#define AM_LAV RGB(186, 156, 255)    /* secondary: lavender */
#define AM_MINT RGB(88, 232, 190)    /* active states (cool contrast) */
#define AM_PEACH RGB(255, 170, 120)  /* warnings (warm) */

/* knob i (0..3, K1..K4) always has this colour */
#define AM_KNOB0 AM_PINK
#define AM_KNOB1 AM_LAV
#define AM_KNOB2 AM_MINT
#define AM_KNOB3 AM_PEACH
