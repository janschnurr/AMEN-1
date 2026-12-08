/* SPDX-License-Identifier: GPL-3.0-only */
/* AMEN-1's start screen (own design): a monogram of a disc (the drum skin, the sound) and a bar
 * (the step, the "1"), the word mark, and the four knob colours as four squares. Drawn in two
 * 240 x 120 bands through the canvas (CV_MAX is 240 x 144), from code only: no bitmap, no RAM.
 * Shared by the firmware (main_fm1.c) and the simulator (host/x0x_host.c). Needs gfx.c. */
#include "amen_style.h"

#ifndef AMEN_NAME
#define AMEN_NAME "AMEN-1"
#endif

static int32_t am_isqrt(int32_t v)
{
    int32_t r = 0;
    while ((r + 1) * (r + 1) <= v)
        r++;
    return r;
}

/* a filled disc, rows clipped by the canvas band */
static void am_disc(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    int32_t dy;
    for (dy = -r; dy <= r; dy++) {
        int32_t hw = am_isqrt(r * r - dy * dy);
        cv_rect(cx - hw, cy + dy, 2 * hw + 1, 1, c);
    }
}

static void am_boot_band(int32_t y0)
{
    static const uint16_t knob[4] = {AM_KNOB0, AM_KNOB1, AM_KNOB2, AM_KNOB3};
    int32_t i, w;
    cv_begin(240, 120, AM_BG);
    cv_oy = -y0;                      /* draw in screen coordinates; the band clips */
    cv_y0 = 0;
    cv_y1 = 120;
    /* monogram, centred as one group: the disc (a drum skin seen head on, its centre open like
     * a speaker cone) and, a gap beside it, the bar as tall as the disc (the step, the "1") */
    am_disc(106, 84, 40, AM_PINK);
    am_disc(106, 84, 14, AM_BG);
    cv_rect(156, 44, 18, 81, AM_LAV);
    /* word mark */
    w = text_w(&FONT_M, AMEN_NAME);
    cv_text((240 - w) / 2, 148, &FONT_M, AMEN_NAME, AM_INK);
    /* the four knob colours */
    for (i = 0; i < 4; i++)
        cv_rect(120 - 34 + i * 18, 192, 14, 14, knob[i]);
    w = text_w(&FONT_T, "DRUM / SYNTH");
    cv_text((240 - w) / 2, 220, &FONT_T, "DRUM / SYNTH", AM_MUTE);
    cv_oy = 0;
    cv_blit(0, (uint32_t)y0);
}

static void amen_boot_screen(void)
{
    am_boot_band(0);
    am_boot_band(120);
    lcd_sync();
}
