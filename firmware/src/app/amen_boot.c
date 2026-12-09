/* SPDX-License-Identifier: GPL-3.0-only */
/* AMEN-1's start screen and its animation (own design): what a beatmaker does with an old
 * sampler. A drum break is recorded (its wave runs into the sampler's display), chopped into four
 * slices, and played back; each slice strikes a pad in a knob's colour and leaves a letter of AMEN
 * in it (block letters on a 5 x 5 grid). The sixteen steps under the pads light the break's
 * rhythm as it plays, and a bar rises beside the pads like a fader (the "1"). No recording is
 * used: the wave is drawn from the rhythm, so the picture is the idea of the break, not a copy.
 * About 1.8 s; amen_boot_frame(t) draws the moment t ms in, so the firmware and the simulator
 * play the same frames.
 *
 * Drawn in two 240 x 120 bands through the canvas (CV_MAX is 240 x 144), from code only: no
 * bitmap, no RAM. Shared by the firmware (main_fm1.c) and the simulator (host/x0x_host.c). */
#include "amen_style.h"

#ifndef AMEN_NAME
#define AMEN_NAME "AMEN-1"
#endif
#define AMEN_BOOT_MS 1800u              /* the animation's length; the last frame is the still */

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

/* the letters, 5 rows of 5 bits each (bit 4 the left cell) */
static const uint8_t AM_GLYPH[4][5] = {
    {0x0E, 0x11, 0x1F, 0x11, 0x11},                   /* A */
    {0x11, 0x1B, 0x15, 0x11, 0x11},                   /* M */
    {0x1F, 0x10, 0x1E, 0x10, 0x1F},                   /* E */
    {0x11, 0x19, 0x15, 0x13, 0x11},                   /* N */
};
#define AM_PAD 44                                     /* a pad's side */
#define AM_PX0 12                                     /* the first pad's left edge */
#define AM_PGAP 6
#define AM_PCY 118                                    /* the pads' centre line */
#define AM_WX 12                                      /* the sampler's display: the wave's box */
#define AM_WW 216
#define AM_WY 26
#define AM_WH 48
#define AM_REC 520u                                   /* the recording's end */
#define AM_PLAY 760u                                  /* the playback's start ... */
#define AM_STEP 50u                                   /* ... a 16th at a time */
/* a break's bar: 2 kick, 1 snare, 0 none (the classic funk break's shape; a rhythm, no recording) */
static const uint8_t AM_BEAT[16] = {2, 0, 2, 0, 1, 0, 0, 1, 0, 1, 2, 2, 0, 0, 1, 0};

/* a pad of side n centred on (cx, cy), its corners cut */
static void am_pad(int32_t cx, int32_t cy, int32_t n, uint16_t c)
{
    int32_t x = cx - n / 2, y = cy - n / 2;
    cv_rect(x + 2, y, n - 4, 1, c);
    cv_rect(x + 1, y + 1, n - 2, 1, c);
    cv_rect(x, y + 2, n, n - 4, c);
    cv_rect(x + 1, y + n - 2, n - 2, 1, c);
    cv_rect(x + 2, y + n - 1, n - 4, 1, c);
}

/* the wave's half height at column x (0..AM_WW-1): each hit a burst that decays, a little noise */
static int32_t am_wave(int32_t x)
{
    int32_t st = x * 16 / AM_WW, a = 1, k;
    uint32_t hsh = (uint32_t)x * 2654435761u;
    for (k = st; k >= 0 && k > st - 3; k--)
        if (AM_BEAT[k]) {
            int32_t d = x - k * AM_WW / 16, pk = AM_BEAT[k] == 2 ? 23 : 18;
            a += pk * 6 / (6 + d);
        }
    a += 1 + ((x * 2 / (AM_WW / 16)) & 1 ? 0 : 2);    /* the hats under it all, on the eighths */
    return a * (10 + (int32_t)(hsh >> 29)) / 16;
}

static void am_boot_band(int32_t y0, uint32_t t)
{
    static const uint16_t knob[4] = {AM_KNOB0, AM_KNOB1, AM_KNOB2, AM_KNOB3};
    int32_t i, e, h, w, x, rec, ph;
    cv_begin(240, 120, AM_BG);
    cv_oy = -y0;                        /* draw in screen coordinates; the band clips */
    cv_y0 = 0;
    cv_y1 = 120;
    /* the display */
    cv_rect(AM_WX - 4, AM_WY - 4, AM_WW + 8, AM_WH + 8, AM_BG2);
    cv_rect(AM_WX - 2, AM_WY - 2, AM_WW + 4, AM_WH + 4, AM_BG);
    rec = t >= AM_REC ? AM_WW : (int32_t)(t * (uint32_t)AM_WW / AM_REC);
    ph = t < AM_PLAY ? -1 : (int32_t)((t - AM_PLAY) * (uint32_t)AM_WW / (16u * AM_STEP));
    for (x = 0; x < rec; x++) {                       /* the wave as it is recorded, then played */
        int32_t a = am_wave(x), sl = x * 4 / AM_WW;
        uint16_t c = x < ph ? knob[sl] : x >= rec - 3 && t < AM_REC ? AM_INK : AM_MUTE;
        if (a > AM_WH / 2 - 1)
            a = AM_WH / 2 - 1;
        cv_rect(AM_WX + x, AM_WY + AM_WH / 2 - a, 1, 2 * a + 1, c);
    }
    if (t < AM_REC && (t / 120u) % 2u == 0u)          /* recording: a blinking dot */
        cv_rect(AM_WX + 2, AM_WY + 2, 5, 5, AM_PEACH);
    for (i = 1; i < 4; i++) {                         /* the chop: three cuts drop in */
        e = am_ease(t, AM_REC + (uint32_t)(i - 1) * 60u, 140);
        if (e > 0)
            cv_rect(AM_WX + i * AM_WW / 4 - 1, AM_WY - 2, 2, (AM_WH + 4) * e / 1024, AM_INK);
    }
    if (ph >= 0 && ph < AM_WW)                        /* the playhead */
        cv_rect(AM_WX + ph, AM_WY - 2, 1, AM_WH + 4, AM_INK);
    /* the pads: each slice strikes one as the playhead enters it */
    for (i = 0; i < 4; i++) {
        int32_t cx = AM_PX0 + AM_PAD / 2 + i * (AM_PAD + AM_PGAP), n, r, c;
        uint32_t t0 = AM_PLAY + (uint32_t)i * 4u * AM_STEP;
        uint16_t col;
        if (t < t0) {
            am_pad(cx, AM_PCY, AM_PAD, am_mix(AM_BG, AM_BG2, am_ease(t, 0, 300)));
            continue;
        }
        e = am_ease(t, t0, 520);                      /* the ring the strike sends out */
        if (e < 1024) {
            int32_t rr = AM_PAD / 2 + 4 + e * 30 / 1024;
            am_ring(cx, AM_PCY, rr - 2, rr, am_mix(knob[i], AM_BG, e));
        }
        if (t < t0 + 60u)                             /* the skin swells and settles, flashes and cools */
            n = AM_PAD + (int32_t)(t - t0) * 8 / 60;
        else
            n = AM_PAD + 8 - am_ease(t, t0 + 60u, 240) * 8 / 1024;
        col = am_mix(AM_INK, knob[i], am_ease(t, t0, 220));
        am_pad(cx, AM_PCY, n, col);
        c = 6 * n / AM_PAD;
        for (r = 0; r < 5; r++) {
            int32_t b;
            for (b = 0; b < 5; b++)
                if (AM_GLYPH[i][r] & (0x10 >> b))
                    cv_rect(cx - 5 * c / 2 + b * c, AM_PCY - 5 * c / 2 + r * c, c, c, AM_BG);
        }
    }
    /* the "1": a bar rising like a fader beside the pads */
    h = am_ease(t, AM_PLAY + 16u * AM_STEP - 120u, 300) * AM_PAD / 1024;
    if (h > 0)
        cv_rect(AM_PX0 + 4 * (AM_PAD + AM_PGAP) + 2, AM_PCY + AM_PAD / 2 - h, 12, h, AM_INK);
    /* sixteen steps: the break's hits stay lit in their slice's colour */
    for (i = 0; i < 16; i++) {
        uint32_t lit = AM_PLAY + (uint32_t)i * AM_STEP;
        uint16_t col = am_mix(AM_BG, AM_BG2, am_ease(t, 0, 300));
        if (t >= lit)
            col = am_mix(AM_INK, AM_BEAT[i] ? knob[i / 4] : AM_BG2, am_ease(t, lit, 200));
        cv_rect(AM_PX0 + 2 + i * 27 / 2, 166, 9, 9, col);
    }
    e = am_ease(t, AM_PLAY + 16u * AM_STEP, 300);
    if (e > 0) {
        w = text_w(&FONT_T, AMEN_NAME "   KITS + SYNTHS");
        cv_text((240 - w) / 2, 196, &FONT_T, AMEN_NAME "   KITS + SYNTHS", am_mix(AM_BG, AM_MUTE, e));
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

