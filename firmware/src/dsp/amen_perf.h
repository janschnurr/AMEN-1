/* SPDX-License-Identifier: GPL-3.0-only */
/* AMEN-1's performance effects (FX > PERFORM): held on the white keys, over the whole mix, after the
 * effects chain and before the master (so the limiter keeps them in bounds).
 *   REPEAT 1/4 .. 1/32: what plays is caught (tempo-synced) and looped while the key is held.
 *   FILTER DOWN / UP:   a low-pass closing, or a high-pass opening, over a bar; back at once on release.
 *   ECHO:               the whole mix into the delay, its feedback raised; it rings out on release.
 *   TAPE STOP:          the mix slows to a stop over a beat, as a tape machine switched off.
 * REPEAT and TAPE STOP borrow the delay's line (fxbus_lend): there is no RAM for a line of their own.
 * The delay fades out first and is cleared, a little a block, when it is handed back. */
#ifndef AMEN_PERF_H
#define AMEN_PERF_H
#include <stdint.h>

enum { PF_REP4, PF_REP8, PF_REP16, PF_REP32, PF_FDOWN, PF_FUP, PF_ECHO, PF_STOP, PF_N };

typedef struct {
    uint8_t held[PF_N];          /* the keys, as the UI sends them */
    /* the borrowed line: REPEAT or TAPE STOP, one at a time */
    int8_t buf_fx;               /* the effect that has it (PF_REP4.., PF_STOP), -1 none */
    uint8_t phase;               /* 0 idle, 1 waiting for the line, 2 running, 3 back to the live mix */
    int32_t cap, cap_len;        /* frames caught, and to catch (REPEAT) */
    int32_t L;                   /* the loop, frames */
    int32_t rp, prp, xf;         /* the read, the read faded out, frames of the fade left */
    int32_t xf_out;              /* phase 3: frames of the fade to the live mix left */
    float tw, trp, rate, tt;     /* TAPE STOP: the write, the read (frames), the speed, time in it (s) */
    /* the filter throws */
    float fpos, fdir;            /* 0 open .. 1 closed; +1 closing, -1 opening */
    int8_t fmode;                /* 0 off, 1 low-pass, 2 high-pass */
    float lp1[2], lp2[2];        /* the state-variable filter */
    float echo;                  /* the throw's send, gliding */
    float vis;                   /* for the picture: the effect's progress 0..1 */
} amen_perf_t;

void perf_init(amen_perf_t *p);
void perf_key(amen_perf_t *p, int fx, int on);   /* the audio ISR (from the command queue) */
#endif
