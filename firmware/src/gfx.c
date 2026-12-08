/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Small-canvas renderer (no full framebuffer). Draw text/lines into
 * an off-screen strip, then blit it in one DMA transfer. Pixels are stored
 * byte-swapped (the panel takes RGB565 big-endian). */
typedef struct {               /* proportional, see tools/gen_font.py */
    uint8_t h;
    uint8_t pad;               /* bitmap starts this many pixels left of the pen */
    uint8_t first, last;
    const uint8_t *adv;        /* advance per glyph */
    const uint8_t *bw;         /* bitmap width per glyph (starts FONT_PAD left of the pen) */
    const uint16_t *off;       /* byte offset of each glyph */
    const uint8_t *data;
} felucca_font_t;
#include "felucca_font.h"

#define CV_MAX (240u * 144u)      /* X0X: the main area, both bands, is 240 x 144 */
static uint16_t cv_px[CV_MAX] __attribute__((section(".pool")));
static uint32_t cv_w, cv_h;
static int32_t cv_oy;            /* y offset for graph drawing */
static int32_t cv_y0, cv_y1;     /* X0X: the rows drawing may touch (cv_band) */

#define RGB(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))
#define C_BLACK 0x0000u
#define C_WHITE 0xFFFFu              /* accent only: what is being touched / where we are */
/* AMEN-1 themes (SPEC.md 7.1), picked as THEME in GLOBAL. X0X's five steps stay (structure:
 * C_LINE, C_DIM, C_GRAY; secondary text C_AMB; values C_HI), and each theme adds its background
 * (never pure black), its ink, the colour text takes on a filled chip, the four knobs' fixed
 * colours (OP-1 principle: a parameter is always drawn in its knob's colour), the active-state
 * accent (mint), the warning colour (peach), recording, and the two modes' colours. */
typedef struct {
    const char *name;
    uint16_t c[5];               /* line, dim, gray, secondary, values / highlight */
    uint16_t bg, ink, onfill;
    uint16_t knob[4];
    uint16_t act, warn, rec;
    uint16_t drum, synth;
} palette_t;
static const palette_t PALETTES[] = {
    {"AMEN", {RGB(48, 30, 58), RGB(86, 62, 100), RGB(156, 128, 170), RGB(196, 170, 255), RGB(255, 90, 174)},
     RGB(26, 14, 32), RGB(250, 236, 246), RGB(26, 14, 32),
     {RGB(255, 79, 168), RGB(185, 156, 255), RGB(88, 232, 190), RGB(255, 170, 120)},
     RGB(88, 232, 190), RGB(255, 170, 120), RGB(255, 84, 104), RGB(255, 79, 168), RGB(185, 156, 255)},
    {"PAPER", {RGB(222, 206, 226), RGB(190, 166, 198), RGB(120, 96, 130), RGB(112, 64, 190), RGB(208, 22, 127)},
     RGB(246, 238, 246), RGB(42, 20, 48), RGB(255, 250, 253),
     {RGB(208, 22, 127), RGB(122, 80, 214), RGB(14, 150, 112), RGB(214, 100, 30)},
     RGB(14, 150, 112), RGB(214, 100, 30), RGB(220, 40, 70), RGB(208, 22, 127), RGB(122, 80, 214)},
    {"NIGHT", {RGB(30, 34, 58), RGB(60, 66, 100), RGB(130, 136, 176), RGB(150, 200, 255), RGB(88, 232, 190)},
     RGB(14, 14, 28), RGB(232, 238, 255), RGB(14, 14, 28),
     {RGB(255, 79, 168), RGB(150, 170, 255), RGB(88, 232, 190), RGB(255, 190, 110)},
     RGB(88, 232, 190), RGB(255, 190, 110), RGB(255, 84, 104), RGB(255, 79, 168), RGB(150, 170, 255)},
    {"MONO", {RGB(40, 40, 44), RGB(80, 80, 86), RGB(150, 150, 156), RGB(200, 200, 206), RGB(240, 240, 244)},
     RGB(16, 16, 18), RGB(250, 250, 252), RGB(16, 16, 18),
     {RGB(255, 255, 255), RGB(205, 205, 210), RGB(160, 160, 166), RGB(120, 120, 126)},
     RGB(255, 255, 255), RGB(200, 200, 206), RGB(255, 84, 104), RGB(240, 240, 244), RGB(190, 190, 196)},
};
#define NPALETTES (sizeof(PALETTES) / sizeof(PALETTES[0]))
static uint16_t pal[5];
static const palette_t *theme = &PALETTES[0];
#define C_LINE pal[0]                /* 1 rules, separators */
#define C_DIM pal[1]                 /* 2 inactive, empty steps, units */
#define C_GRAY pal[2]                /* 3 labels */
#define C_AMB pal[3]                 /* 4 secondary text */
#define C_HI pal[4]                  /* 5 values, curves, highlights */
#define C_BG (theme->bg)             /* the background */
#define C_INK (theme->ink)           /* text and marks at full strength */
#define C_ONFILL (theme->onfill)     /* text on a filled chip */
#define C_KNOB(i) (theme->knob[(i) & 3])
#define C_ACT (theme->act)           /* active: playing, the playhead */
#define C_WARN (theme->warn)
#define C_REC (theme->rec)
#define C_DRUM (theme->drum)
#define C_SYNTH (theme->synth)

static void palette_set(uint32_t i)
{
    uint32_t k;
    theme = &PALETTES[i % NPALETTES];
    for (k = 0; k < 5u; k++)
        pal[k] = theme->c[k];
}

static inline uint16_t swap16(uint32_t c) { return (uint16_t)(((c >> 8) & 0xFFu) | ((c & 0xFFu) << 8)); }

static void cv_begin(uint32_t w, uint32_t h, uint16_t bg)
{
    uint32_t i, n;
    if (w * h > CV_MAX)
        h = CV_MAX / w;
    lcd_sync();                     /* the last blit may still read cv_px */
    cv_w = w;
    cv_h = h;
    cv_oy = cv_y0 = 0;
    cv_y1 = (int32_t)h;
    n = w * h;
    for (i = 0; i < n; i++)
        cv_px[i] = swap16(bg);
}

/* X0X: draw the next things as if the canvas were rows y0 .. y0+h-1 alone (one band of a
 * canvas that holds several, sent in one transfer so the bands change on screen together) */
static void cv_band(int32_t y0, int32_t h)
{
    cv_oy = cv_y0 = y0;
    cv_y1 = y0 + h;
}

static void cv_blit(uint32_t x, uint32_t y) { lcd_blit(x, y, cv_w, cv_h, cv_px); }

/* canvas rows r0 .. cv_h-1 only, to screen row y + r0 */
static void cv_blit_from(uint32_t x, uint32_t y, uint32_t r0)
{
    if (r0 < cv_h)
        lcd_blit(x, y + r0, cv_w, cv_h - r0, cv_px + r0 * cv_w);
}

static inline void cv_pset(int32_t x, int32_t y, uint16_t c)
{
    y += cv_oy;
    if ((uint32_t)x < cv_w && y >= cv_y0 && y < cv_y1)
        cv_px[(uint32_t)y * cv_w + (uint32_t)x] = swap16(c);
}

static void cv_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{
    int32_t x1 = x + w, y1 = y + h + cv_oy, i;
    uint16_t sc = swap16(c);
    y += cv_oy;                             /* clipped once, then filled row by row */
    if (x < 0)
        x = 0;
    if (y < cv_y0)
        y = cv_y0;
    if (x1 > (int32_t)cv_w)
        x1 = (int32_t)cv_w;
    if (y1 > cv_y1)
        y1 = cv_y1;
    for (; y < y1; y++)
        for (i = x; i < x1; i++)
            cv_px[(uint32_t)y * cv_w + (uint32_t)i] = sc;
}

static void cv_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c)
{
    int32_t dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int32_t dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int32_t err = dx + dy, guard = 2000;
    while (guard--) {                       /* bounded: a line is never longer than 480 px */
        int32_t e2 = 2 * err;               /* both tests use the same error value */
        cv_pset(x0, y0, c);
        if (x0 == x1 && y0 == y1)
            break;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

/* glyph index of a character: lower case folds to upper case when the font
 * has none, anything missing (and C1 controls) draws as '?' */
static uint32_t glyph(const felucca_font_t *f, uint32_t ch)
{
    if (ch >= 'a' && ch <= 'z' && f->last < 'a')
        ch -= 32u;
    if (ch < f->first || ch > f->last || (ch >= 127u && ch < 160u))
        ch = '?';
    return ch - f->first;
}

/* text in colour c, each pixel's coverage blended over what is already on the canvas (an
 * anti-aliased face on a coloured box gets no dark fringe); returns the end x */
static int32_t cv_text(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    uint32_t r = c >> 11, g = (c >> 5) & 63u, b = c & 31u;
    for (; *s; s++) {
        uint32_t gi = glyph(f, (uint8_t)*s), gx, gy, w, bpr;
        const uint8_t *gd;
        w = f->bw[gi];
        bpr = (w + 1u) / 2u;
        gd = f->data + f->off[gi];
        for (gy = 0; gy < f->h; gy++)
            for (gx = 0; gx < w; gx++) {
                uint32_t a = gd[gy * bpr + gx / 2u];
                int32_t px = x - f->pad + (int32_t)gx, py = y + (int32_t)gy + cv_oy;
                a = (gx & 1u) ? (a & 15u) : (a >> 4);
                if (!a || (uint32_t)px >= cv_w || py < cv_y0 || py >= cv_y1)
                    continue;
                if (a == 15u) {
                    cv_px[(uint32_t)py * cv_w + (uint32_t)px] = swap16(c);
                } else {
                    uint32_t bg = swap16(cv_px[(uint32_t)py * cv_w + (uint32_t)px]);
                    uint32_t br = bg >> 11, bgg = (bg >> 5) & 63u, bb = bg & 31u;
                    uint32_t nr = (r * a + br * (15u - a)) / 15u, ng = (g * a + bgg * (15u - a)) / 15u,
                             nb = (b * a + bb * (15u - a)) / 15u;
                    cv_px[(uint32_t)py * cv_w + (uint32_t)px] = swap16((nr << 11) | (ng << 5) | nb);
                }
            }
        x += f->adv[gi];
    }
    return x;
}

static int32_t text_w(const felucca_font_t *f, const char *s)
{
    int32_t w = 0;
    for (; *s; s++)
        w += f->adv[glyph(f, (uint8_t)*s)];
    return w;
}

/* one-shot: text in a box, cleared to black, blitted */
static void draw_text_box(uint32_t x, uint32_t y, uint32_t w, const felucca_font_t *f, const char *s,
                          uint16_t c, int align)
{
    int32_t tw = text_w(f, s), tx = 0;
    cv_begin(w, f->h, C_BLACK);
    if (align == 1)
        tx = ((int32_t)w - tw) / 2;
    else if (align == 2)
        tx = (int32_t)w - tw;
    cv_text(tx, 0, f, s, c);
    cv_blit(x, y);
    lcd_sync();                     /* one-shots (boot, crash, UBOOT, update) finish here */
}
