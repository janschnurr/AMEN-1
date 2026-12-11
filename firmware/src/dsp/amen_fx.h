/* SPDX-License-Identifier: GPL-3.0-only */
/* AMEN-1's additions to the X0X effects (fxbus.c), all on the shared master chain:
 *
 *  - TAPE, a COLOR type: an asymmetric soft saturation that loses top end as it is driven, as tape
 *    does; and WOBBLE (any type): wow (a slow pitch drift) and flutter (a fast shimmer), from a short
 *    delay line read at a moving place. Off (0) it is bypassed, and it fades in and out.
 *  - HALL, a SPACE type: ROOM's network with longer, darker decay behind a 28 ms pre-delay.
 *  - SPRING, a SPACE type: two springs (left, right), each a feedback delay whose loop runs through a
 *    chain of stretched allpass filters: they delay the highs less than the lows, so every echo comes
 *    back as the falling chirp of a spring tank (after Valimaki, Parker and Abel, "Parametric spring
 *    reverberation effect", JAES 2010; written for AMEN-1).
 *  - WARM: the master's warmth, on unless switched off in GLO: a gentle soft saturation and a soft
 *    top-end roll-off.
 *
 * The state, its delay lines in it, lives in the pool (engine.c). */
#pragma once
#include <stdint.h>

#define AFX_TW_N 512                 /* WOBBLE's lines, per side: 11.6 ms (base 4 ms, wow and flutter on it) */
#define AFX_PD_N 1240                /* HALL's pre-delay: 28 ms */
#define AFX_SP_L 1789                /* the springs' loops: 40.6 ms, 46.8 ms */
#define AFX_SP_R 2063
#define AFX_SP_AP 12                 /* allpass stages per spring */
#define AFX_SP_K 4                   /* each stretched over this many samples */

typedef struct {
    /* WOBBLE */
    float tw_l[AFX_TW_N], tw_r[AFX_TW_N];
    int32_t tw_w;
    uint32_t wow_ph, flut_ph;
    float tw_mix, tw_depth;          /* the fade between dry and wobbled; the depth, gliding to the knob */
    float wobble;                    /* the knob, 0..1 */
    /* TAPE */
    float tp_lp_l, tp_lp_r, tp_a;    /* the top-end loss: one pole, its coefficient from the drive */
    /* HALL */
    float pre[256];                  /* the pre-delayed send, a block of it (fxbus_process_st) */
    float tmp[4][256];               /* the delay's last block while it is lent (2), ECHO's send (1), SPACE's (3) */
    int16_t pd[AFX_PD_N];
    int32_t pd_w;
    /* SPRING */
    int16_t sp_l[AFX_SP_L], sp_r[AFX_SP_R];
    int32_t sp_wl, sp_wr;
    float ap[2][AFX_SP_AP][AFX_SP_K];
    uint8_t ap_pos;
    float sp_g, sp_lpa, sp_lp[2], sp_hp[2], sp_hpx[2], sp_level;
    int32_t sp_quiet;
    /* WARM */
    float wm_lp_l, wm_lp_r;
} amen_fx_t;

void afx_init(amen_fx_t *a);
void afx_set_wobble(amen_fx_t *a, float v);                     /* 0..1 */
void afx_set_tape(amen_fx_t *a, float drive);                   /* fxbus's drive (0.25 .. 25) */
/* SPRING's decay (0..1, SPACE's SIZE), damping (0..1, DAMP: 0 bright) and level (MIX's gain) */
void afx_set_spring(amen_fx_t *a, float decay, float damp, float level);
void afx_tape(amen_fx_t *a, float *l, float *r, int n, float drive);
void afx_wobble(amen_fx_t *a, float *l, float *r, int n);
void afx_predelay(amen_fx_t *a, const float *in, float *out, int n);
void afx_spring(amen_fx_t *a, const float *in, float *out_l, float *out_r, int n);
void afx_warm(amen_fx_t *a, float *l, float *r, int n);
