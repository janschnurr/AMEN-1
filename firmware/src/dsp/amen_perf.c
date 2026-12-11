/* SPDX-License-Identifier: GPL-3.0-only */
/* AMEN-1's performance effects: see amen_perf.h. Included by fxbus.c (its line is borrowed). */
#include "amen_perf.h"

#define PF_SR 44100.0f
#define PF_X 128                       /* the fades at a loop's seam and in and out, frames (2.9 ms) */
#define PF_SC 8192.0f                  /* the line's scale: x4 headroom over full scale */

static const float PF_DIV[4] = {1.0f, 0.5f, 0.25f, 0.125f};   /* REPEAT: of a beat */
#define PF_ISREP(x) ((x) >= PF_REP4 && (x) <= PF_REP32)
static float pf_div(int fx) { return fx == PF_REV ? 1.0f : PF_DIV[fx - PF_REP4]; }   /* REVERSE: a beat */
static float pf_rand(amen_perf_t *p)                  /* -1..1 */
{
    p->rng = p->rng * 1664525u + 1013904223u;
    return (float)(int32_t)p->rng * (1.0f / 2147483648.0f);
}

void perf_init(amen_perf_t *p)
{
    uint8_t *b = (uint8_t *)p;
    for (uint32_t i = 0; i < sizeof *p; i++)
        b[i] = 0;
    p->buf_fx = -1;
    p->rng = 22222u;
}

void perf_key(amen_perf_t *p, int fx, int on)
{
    if (fx >= 0 && fx < PF_N)
        p->held[fx] = (uint8_t)(on != 0);
}

static inline int16_t pf_q(float x)
{
    float s = x * PF_SC;
    return (int16_t)(s > 32767.0f ? 32767 : s < -32767.0f ? -32767 : (int32_t)s);
}
static int pf_rep_held(const amen_perf_t *p)          /* the shortest REPEAT held, -1 none */
{
    int k;
    for (k = PF_REP32; k >= PF_REP4; k--)
        if (p->held[k])
            return k;
    return -1;
}
static void pf_rep_start(amen_perf_t *p, int fx, float bpm, int32_t frames)
{
    int32_t L = (int32_t)(60.0f / bpm * pf_div(fx) * PF_SR);
    if (L > frames - PF_X)
        L = frames - PF_X;
    if (L < PF_X * 2)
        L = PF_X * 2;
    p->buf_fx = (int8_t)fx;
    p->L = L;
    p->cap = 0;
    p->cap_len = L + PF_X;
    p->rp = -1;
    p->xf = 0;
    p->phase = 2;
}

/* the filter throws: a state-variable filter (topology-preserving), coefficients a block */
static void pf_filter(amen_perf_t *p, float *l, float *r, int n, float bpm)
{
    float dt = (float)n / PF_SR, bar = 240.0f / bpm, fc, g, k = 0.85f, a1, a2, a3;
    int want = p->held[PF_FDOWN] ? 1 : p->held[PF_FUP] ? 2 : 0, i, c;
    if (want) {
        if (p->fmode != want && p->fpos > 0.0f)       /* the other one: from open again */
            p->fpos = 0.0f;
        p->fmode = (int8_t)want;
        p->fpos = fm_minf(p->fpos + dt / bar, 1.0f);
    } else if (p->fmode) {
        p->fpos -= dt / 0.08f;                        /* back in 80 ms */
        if (p->fpos <= 0.0f) {
            p->fpos = 0.0f;
            p->fmode = 0;
            p->lp1[0] = p->lp1[1] = p->lp2[0] = p->lp2[1] = 0.0f;
            return;
        }
    } else
        return;
    fc = p->fmode == 1 ? 18000.0f * fm_exp2f(-p->fpos * 6.5f) : 20.0f * fm_exp2f(p->fpos * 7.6f);
    g = fm_tanf(FM_PI * fm_minf(fc, 19000.0f) / PF_SR);
    a1 = 1.0f / (1.0f + g * (g + k));
    a2 = g * a1;
    a3 = g * a2;
    for (c = 0; c < 2; c++) {
        float *x = c ? r : l, ic1 = p->lp1[c], ic2 = p->lp2[c];
        for (i = 0; i < n; i++) {
            float v3 = x[i] - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            x[i] = p->fmode == 1 ? v2 : x[i] - k * v1 - v2;
        }
        p->lp1[c] = fm_flush(ic1);
        p->lp2[c] = fm_flush(ic2);
    }
}

/* 1.8.4: GATE, CRUSH, VINYL, RISE: on the mix, each faded in and out (~5 ms) so a key never clicks */
static void pf_more(amen_perf_t *p, float *l, float *r, int n, float bpm)
{
    const float fade = 1.0f / 220.0f;
    int i, c;
    float step = 60.0f / bpm * 0.25f * PF_SR, bar = 240.0f / bpm, dt = (float)n / PF_SR;
    if (p->held[PF_GATE] && !p->gate_was)
        p->gph = 0.0f;                                /* from the press: open, then shut, a 16th each */
    p->gate_was = p->held[PF_GATE];
    if (p->gate_amt > 0.0f || p->held[PF_GATE])
        for (i = 0; i < n; i++) {
            float pos, tgt, g;
            p->gate_amt = fm_clampf(p->gate_amt + (p->held[PF_GATE] ? fade : -fade), 0.0f, 1.0f);
            pos = p->gph / step;
            pos -= fm_floorf(pos);
            tgt = pos < 0.5f ? 1.0f : 0.0f;
            p->gg += (tgt - p->gg) * 0.03f;
            p->gph += 1.0f;
            if (p->gph > step * 64.0f)
                p->gph -= step * 64.0f;
            g = 1.0f - p->gate_amt * (1.0f - p->gg);
            l[i] *= g;
            r[i] *= g;
        }
    if (p->cr_amt > 0.0f || p->held[PF_CRUSH])
        for (i = 0; i < n; i++) {
            p->cr_amt = fm_clampf(p->cr_amt + (p->held[PF_CRUSH] ? fade : -fade), 0.0f, 1.0f);
            if (p->cr_n-- <= 0) {                     /* 1/6 the rate, 16 steps a side */
                p->cr_n = 5;
                p->cr_h[0] = fm_floorf(l[i] * 8.0f + 0.5f) * 0.125f;
                p->cr_h[1] = fm_floorf(r[i] * 8.0f + 0.5f) * 0.125f;
            }
            l[i] += (p->cr_h[0] - l[i]) * p->cr_amt;
            r[i] += (p->cr_h[1] - r[i]) * p->cr_amt;
        }
    if (p->vin_amt > 0.0f || p->held[PF_VINYL])
        for (i = 0; i < n; i++) {
            float pop;
            p->vin_amt = fm_clampf(p->vin_amt + (p->held[PF_VINYL] ? fade : -fade), 0.0f, 1.0f);
            if ((p->rng >> 7) % 2600u == 0u)          /* a crackle now and then */
                p->vin_pop = pf_rand(p) * 0.25f;
            p->vin_pop *= 0.62f;
            pop = p->vin_pop + pf_rand(p) * 0.004f;
            for (c = 0; c < 2; c++) {
                float *x = c ? r : l, y;
                p->vin_hp[c] += (x[i] - p->vin_hp[c]) * 0.035f;   /* the lows out (~250 Hz) */
                y = x[i] - p->vin_hp[c];
                p->vin_lp[c] += (y - p->vin_lp[c]) * 0.38f;       /* the highs out (~3.5 kHz) */
                x[i] += (p->vin_lp[c] * 1.05f + pop - x[i]) * p->vin_amt;
            }
        }
    if (p->held[PF_RISE])
        p->rise_t += dt;
    if (p->held[PF_RISE] || p->rise_lv > 1e-4f) {
        float q = fm_minf(p->rise_t / bar, 1.0f), lvt = p->held[PF_RISE] ? 0.02f + 0.3f * q * q : 0.0f,
              cf = 0.03f + 0.55f * q * q;
        for (i = 0; i < n; i++) {                     /* noise, brighter and louder over a bar */
            float s;
            p->rise_lv += (lvt - p->rise_lv) * (p->held[PF_RISE] ? 0.002f : 0.0005f);
            p->rise_lp += (pf_rand(p) - p->rise_lp) * cf;
            p->rise_hp += (p->rise_lp - p->rise_hp) * 0.02f;
            s = (p->rise_lp - p->rise_hp) * p->rise_lv;
            l[i] += s;
            r[i] += s;
        }
        p->rise_lp = fm_flush(p->rise_lp);
        p->rise_hp = fm_flush(p->rise_hp);
    }
    if (!p->held[PF_RISE] && p->rise_lv < 1e-4f) {
        p->rise_t = 0.0f;
        p->rise_lv = 0.0f;
    }
    for (c = 0; c < 2; c++) {
        p->vin_hp[c] = fm_flush(p->vin_hp[c]);
        p->vin_lp[c] = fm_flush(p->vin_lp[c]);
    }
}

void perf_process(amen_perf_t *p, fxbus_t *f, float *l, float *r, int n, float bpm)
{
    int32_t frames = f->dlen / 2, i;
    int16_t *buf;
    if (bpm < 40.0f)
        bpm = 40.0f;
    f->throw_on = p->held[PF_ECHO] && f->lend == 0;   /* ECHO: fxbus does it (its delay) */
    f->sthrow_on = p->held[PF_SPACE];                 /* SPACE: fxbus too (its reverb) */

    if (p->phase == 0) {                              /* a REPEAT or TAPE STOP pressed: ask for the line */
        int rep = pf_rep_held(p);
        if (rep >= 0 || p->held[PF_STOP] || p->held[PF_REV]) {
            p->buf_fx = (int8_t)(rep >= 0 ? rep : p->held[PF_REV] ? PF_REV : PF_STOP);
            p->phase = 1;
            fxbus_lend(f, 1);
        }
    }
    if (p->phase == 1) {
        if (f->lend == 0 || f->lend == 3)             /* (never left waiting for a line nobody lends) */
            fxbus_lend(f, 1);
        if (f->lend != 2) {                           /* the delay fades out this block */
            pf_filter(p, l, r, n, bpm);
            return;
        }
        if (p->buf_fx == PF_STOP) {
            p->tw = 0.0f;
            p->trp = 0.0f;
            p->rate = 1.0f;
            p->tt = 0.0f;
            p->phase = 2;
        } else
            pf_rep_start(p, p->buf_fx, bpm, frames);
    }
    if (p->phase == 2) {                              /* let go, or another length: fade back to the live mix */
        int rep = pf_rep_held(p);
        if (p->buf_fx == PF_STOP ? !p->held[PF_STOP] : p->buf_fx == PF_REV ? !p->held[PF_REV] : rep != p->buf_fx) {
            if (PF_ISREP(p->buf_fx) && rep >= 0 && p->rp >= 0 && PF_DIV[rep - PF_REP4] < PF_DIV[p->buf_fx - PF_REP4]) {
                int32_t L = (int32_t)(60.0f / bpm * PF_DIV[rep - PF_REP4] * PF_SR);   /* shorter: the same catch, */
                if (L < PF_X * 2)                                                   /* looped tighter */
                    L = PF_X * 2;
                p->prp = p->rp;
                p->rp = 0;
                p->xf = PF_X;
                p->L = L;
                p->buf_fx = (int8_t)rep;
            } else if (PF_ISREP(p->buf_fx) && p->rp < 0 && rep >= 0)
                pf_rep_start(p, rep, bpm, frames);    /* still catching: start over at the new length */
            else {
                p->phase = 3;
                p->xf_out = PF_X * 2;
            }
        }
    }
    buf = f->dbuf;
    if (p->phase >= 2 && p->buf_fx == PF_STOP) {      /* TAPE STOP: a ring written as it comes, read slowing */
        float T = fm_clampf(60.0f / bpm, 0.25f, 0.8f);
        for (i = 0; i < n; i++) {
            int32_t w = (int32_t)p->tw % frames, i0, i1;
            float fr, y0, y1, gl, gr2, g;
            buf[2 * w] = pf_q(l[i]);
            buf[2 * w + 1] = pf_q(r[i]);
            p->tw += 1.0f;
            if (p->phase == 2) {
                p->tt += 1.0f / PF_SR;
                p->rate = fm_maxf(1.0f - p->tt / T, 0.0f);
            }
            i0 = (int32_t)p->trp;
            fr = p->trp - (float)i0;
            i1 = (float)(i0 + 1) < p->tw ? i0 + 1 : i0;
            i0 %= frames;
            i1 %= frames;
            g = p->rate < 0.15f ? p->rate / 0.15f : 1.0f;
            y0 = (float)buf[2 * i0] * (1.0f / PF_SC);
            y1 = (float)buf[2 * i1] * (1.0f / PF_SC);
            gl = (y0 + (y1 - y0) * fr) * g;
            y0 = (float)buf[2 * i0 + 1] * (1.0f / PF_SC);
            y1 = (float)buf[2 * i1 + 1] * (1.0f / PF_SC);
            gr2 = (y0 + (y1 - y0) * fr) * g;
            p->trp += p->rate;
            if (p->phase == 3) {
                float a = (float)p->xf_out / (float)(PF_X * 2);
                l[i] += (gl - l[i]) * a;
                r[i] += (gr2 - r[i]) * a;
                if (p->xf_out > 0)
                    p->xf_out--;
            } else {
                l[i] = gl;
                r[i] = gr2;
            }
        }
        if (p->tw >= (float)(4 * frames)) {           /* (the counts kept small, exact in float) */
            p->tw -= (float)(2 * frames);
            p->trp -= (float)(2 * frames);
        }
        p->vis = 1.0f - p->rate;
    } else if (p->phase >= 2) {                       /* REPEAT: catch, then loop with a faded seam */
        if (p->phase == 3 && p->rp < 0)
            p->xf_out = 0;                            /* let go while still catching: it was the live mix */
        for (i = 0; i < n; i++) {
            float xl = l[i], xr = r[i], ol, orr;
            if (p->cap < p->cap_len) {
                buf[2 * p->cap] = pf_q(xl);
                buf[2 * p->cap + 1] = pf_q(xr);
                p->cap++;
            }
            if (p->rp < 0) {
                if (p->cap <= p->L)
                    continue;                         /* the first pass: the live mix (it is what is caught) */
                p->rp = 0;                            /* the loop begins, faded in over the catch's tail */
                p->prp = p->L;
                p->xf = PF_X;
            }
            if (p->buf_fx == PF_REV) {                /* REVERSE: read backwards, the seam dipped */
                int32_t q = p->L - 1 - p->rp, e = p->rp < p->L - 1 - p->rp ? p->rp : p->L - 1 - p->rp;
                float w = e < PF_X ? (float)e / (float)PF_X : 1.0f;
                ol = (float)buf[2 * q] * (1.0f / PF_SC) * w;
                orr = (float)buf[2 * q + 1] * (1.0f / PF_SC) * w;
                p->xf = 0;
            } else {
                ol = (float)buf[2 * p->rp] * (1.0f / PF_SC);
                orr = (float)buf[2 * p->rp + 1] * (1.0f / PF_SC);
            }
            if (p->xf > 0) {
                float a = (float)p->xf / (float)PF_X;
                ol += ((float)buf[2 * p->prp] * (1.0f / PF_SC) - ol) * a;
                orr += ((float)buf[2 * p->prp + 1] * (1.0f / PF_SC) - orr) * a;
                p->prp++;
                p->xf--;
            }
            if (++p->rp >= p->L) {
                p->prp = p->L;
                p->rp = 0;
                p->xf = PF_X;
            }
            if (p->phase == 3) {
                float a = (float)p->xf_out / (float)(PF_X * 2);
                l[i] = xl + (ol - xl) * a;
                r[i] = xr + (orr - xr) * a;
                if (p->xf_out > 0)
                    p->xf_out--;
            } else {
                l[i] = ol;
                r[i] = orr;
            }
        }
        p->vis = p->rp < 0 ? 0.0f : (float)p->rp / (float)p->L;
    }
    if (p->phase == 3 && p->xf_out == 0) {            /* back to the live mix: the line goes home */
        if (p->buf_fx != PF_STOP && pf_rep_held(p) >= 0)
            pf_rep_start(p, pf_rep_held(p), bpm, frames);   /* (a longer REPEAT: caught afresh) */
        else {
            p->phase = 0;
            p->buf_fx = -1;
            p->vis = 0.0f;
            fxbus_lend(f, 0);
        }
    }
    pf_filter(p, l, r, n, bpm);
    pf_more(p, l, r, n, bpm);
}
