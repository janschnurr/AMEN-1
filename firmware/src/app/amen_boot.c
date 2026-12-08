/* SPDX-License-Identifier: GPL-3.0-only */
/* AMEN-1's start screen and its animation (own design). The monogram is a disc (a drum skin seen
 * head on, its centre open like a speaker cone) and, a gap beside it, a bar as tall as the disc
 * (the step, the fader, the "1"). Under it the word mark and the four knob colours.
 *
 * The animation tells what the instrument does: the skin is struck (it swells past its size and
 * settles, a ring runs out from it), the bar rises like a fader, the name fades up, and the four
 * knobs light one after another. About 1.3 s; amen_boot_frame(t) draws the moment t ms in, so
 * the firmware and the simulator play the same frames.
 *
 * Drawn in two 240 x 120 bands through the canvas (CV_MAX is 240 x 144), from code only: no
 * bitmap, no RAM. Shared by the firmware (main_fm1.c) and the simulator (host/x0x_host.c). */
#include "amen_style.h"

#ifndef AMEN_NAME
#define AMEN_NAME "AMEN-1"
#endif
#define AMEN_BOOT_MS 1300u              /* the animation's length; the last frame is the still */

static int32_t am_isqrt(int32_t v)
{
    int32_t r = 0, b = 1 << 14;
    if (v <= 0)
        return 0;
    while (b > v)
        b >>= 2;
    while (b) {                         /* bit by bit: no division, no float */
        if (v >= r + b) {
            v -= r + b;
            r = (r >> 1) + b;
        } else
            r >>= 1;
        b >>= 2;
    }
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

/* a ring (the band between radii r0 < r1) */
static void am_ring(int32_t cx, int32_t cy, int32_t r0, int32_t r1, uint16_t c)
{
    int32_t dy;
    for (dy = -r1; dy <= r1; dy++) {
        int32_t ho = am_isqrt(r1 * r1 - dy * dy), hi = dy * dy < r0 * r0 ? am_isqrt(r0 * r0 - dy * dy) : -1;
        if (hi < 0)
            cv_rect(cx - ho, cy + dy, 2 * ho + 1, 1, c);
        else {
            cv_rect(cx - ho, cy + dy, ho - hi, 1, c);
            cv_rect(cx + hi + 1, cy + dy, ho - hi, 1, c);
        }
    }
}

/* 0..1024 over [t0, t0 + d], cubic ease-out; 0 before, 1024 after */
static int32_t am_ease(uint32_t t, uint32_t t0, uint32_t d)
{
    int32_t u;
    if (t <= t0)
        return 0;
    if (t >= t0 + d)
        return 1024;
    u = 1024 - (int32_t)((t - t0) * 1024u / d);
    return 1024 - (u * u / 1024) * u / 1024;
}

/* a colour from a to b, k of 1024 */
static uint16_t am_mix(uint16_t a, uint16_t b, int32_t k)
{
    int32_t r = ((a >> 11) * (1024 - k) + (b >> 11) * k) >> 10, g = (((a >> 5) & 63) * (1024 - k) + ((b >> 5) & 63) * k) >> 10,
            bl = ((a & 31) * (1024 - k) + (b & 31) * k) >> 10;
    return (uint16_t)((r << 11) | (g << 5) | bl);
}

static void am_boot_band(int32_t y0, uint32_t t)
{
    static const uint16_t knob[4] = {AM_KNOB0, AM_KNOB1, AM_KNOB2, AM_KNOB3};
    int32_t i, w, e, r, h;
    cv_begin(240, 120, AM_BG);
    cv_oy = -y0;                        /* draw in screen coordinates; the band clips */
    cv_y0 = 0;
    cv_y1 = 120;
    /* the ring the strike sends out: from the skin's edge to 100 px, fading */
    e = am_ease(t, 120, 700);
    if (e > 0 && e < 1024) {
        int32_t rr = 40 + e * 60 / 1024;
        am_ring(106, 84, rr - 2, rr, am_mix(AM_PINK, AM_BG, e));
    }
    /* the skin: struck, it swells to 46 and settles back to 40 */
    r = am_ease(t, 0, 260) * 46 / 1024;
    if (t > 260u)
        r = 46 - am_ease(t, 260, 300) * 6 / 1024;
    if (r > 0)
        am_disc(106, 84, r, AM_PINK);
    if (r > 20)
        am_disc(106, 84, r >= 40 ? 14 : 14 * (r - 20) / 20, AM_BG);
    /* the bar rises like a fader */
    h = am_ease(t, 200, 380) * 81 / 1024;
    if (h > 0)
        cv_rect(156, 44 + 81 - h, 18, h, AM_LAV);
    /* the word mark fades up */
    e = am_ease(t, 480, 360);
    if (e > 0) {
        w = text_w(&FONT_M, AMEN_NAME);
        cv_text((240 - w) / 2, 148, &FONT_M, AMEN_NAME, am_mix(AM_BG, AM_INK, e));
    }
    /* the four knobs light one after another, each with a small rise */
    for (i = 0; i < 4; i++) {
        e = am_ease(t, 720 + (uint32_t)i * 90u, 220);
        if (e > 0)
            cv_rect(120 - 34 + i * 18, 192 + 6 - e * 6 / 1024, 14, 14, am_mix(AM_BG, knob[i], e));
    }
    e = am_ease(t, 980, 300);
    if (e > 0) {
        w = text_w(&FONT_T, "DRUM / SYNTH");
        cv_text((240 - w) / 2, 220, &FONT_T, "DRUM / SYNTH", am_mix(AM_BG, AM_MUTE, e));
    }
    cv_oy = 0;
    cv_blit(0, (uint32_t)y0);
}

/* the moment t ms into the animation (t >= AMEN_BOOT_MS: the still) */
static void amen_boot_frame(uint32_t t)
{
    if (t > AMEN_BOOT_MS)
        t = AMEN_BOOT_MS + 400u;        /* every part settled */
    am_boot_band(0, t);
    am_boot_band(120, t);
    lcd_sync();
}

static void amen_boot_screen(void) { amen_boot_frame(AMEN_BOOT_MS); }
