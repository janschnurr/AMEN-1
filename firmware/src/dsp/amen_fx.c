/* SPDX-License-Identifier: GPL-3.0-only */
/* AMEN-1's additions to the X0X effects: TAPE, WOBBLE, HALL's pre-delay, SPRING, WARM (amen_fx.h). */
#include "amen_fx.h"
#include "fastmath.h"

#define SR 44100.0f
#define Q16 2048.0f                   /* the int16 lines: 1/2048 a step, +-16 full scale (as fxbus's delay) */
#define IQ16 (1.0f / 2048.0f)

static inline int16_t q16(float x)
{
    float v = x * Q16;
    v = v > 32767.0f ? 32767.0f : v < -32768.0f ? -32768.0f : v;
    return (int16_t)(v < 0.0f ? v - 0.5f : v + 0.5f);
}

void afx_init(amen_fx_t *a)
{
    uint8_t *p = (uint8_t *)a;
    for (unsigned i = 0; i < sizeof(*a); ++i)
        p[i] = 0;
    a->tp_a = 0.3f;
    afx_set_spring(a, 0.5f, 0.5f, 0.8f);
}

void afx_set_wobble(amen_fx_t *a, float v) { a->wobble = fm_clampf(v, 0.0f, 1.0f); }

/* TAPE's top end: the harder it is driven, the darker (a one-pole low-pass from ~14 kHz to ~5 kHz) */
void afx_set_tape(amen_fx_t *a, float drive)
{
    float d = fm_clampf((drive - 0.25f) / 12.0f, 0.0f, 1.0f), fc = 14000.0f - 9000.0f * d;
    a->tp_a = fm_expf(-6.2831853f * fc / SR);
}

/* TAPE: asymmetric soft saturation (a little even harmonic, as tape's), normalized so that a quiet
 * signal keeps its level, then the top-end loss */
void afx_tape(amen_fx_t *a, float *l, float *r, int n, float drive)
{
    const float k = fm_maxf(drive, 0.25f), b = 0.18f, tb = fm_tanhf(b), g = 1.0f / (k * (1.0f - tb * tb));
    const float pa = a->tp_a, pb = 1.0f - pa;
    float zl = a->tp_lp_l, zr = a->tp_lp_r;
    for (int i = 0; i < n; ++i) {
        float yl = (fm_tanhf(l[i] * k + b) - tb) * g, yr = (fm_tanhf(r[i] * k + b) - tb) * g;
        zl = pb * yl + pa * zl;
        zr = pb * yr + pa * zr;
        l[i] = zl;
        r[i] = zr;
    }
    a->tp_lp_l = fm_flush(zl);
    a->tp_lp_r = fm_flush(zr);
}

/* WOBBLE: read 4 ms behind, moved by wow (0.55 Hz, up to 1.6 ms) and flutter (6.5 Hz, up to 0.12 ms);
 * the two sides a little apart. Fades in from dry and back out, and sleeps when off */
void afx_wobble(amen_fx_t *a, float *l, float *r, int n)
{
    const float want = a->wobble > 0.001f ? 1.0f : 0.0f;
    const uint32_t wow_inc = (uint32_t)(0.55f / SR * 4294967296.0f), flut_inc = (uint32_t)(6.5f / SR * 4294967296.0f);
    float mix = a->tw_mix, depth = a->tw_depth;
    int32_t w = a->tw_w;
    if (want == 0.0f && mix <= 0.0f)
        return;
    if (mix <= 0.0f) {                                   /* waking: the lines start silent, from dry */
        for (int i = 0; i < AFX_TW_N; ++i)
            a->tw_l[i] = a->tw_r[i] = 0.0f;
        w = 0;
    }
    for (int i = 0; i < n; ++i) {
        float wl, wr, dl, dr, fl, fr;
        int32_t il, ir, jl, jr;
        uint32_t wp = a->wow_ph, fp = a->flut_ph;
        a->wow_ph = wp + wow_inc;
        a->flut_ph = fp + flut_inc;
        depth += (a->wobble - depth) * 0.0005f;
        mix += (want - mix) * 0.002f;
        if (want == 0.0f && mix < 0.001f)
            mix = 0.0f;
        a->tw_l[w] = l[i];
        a->tw_r[w] = r[i];
        {
            float wow = fm_sin_turns((float)wp * (1.0f / 4294967296.0f)), wow2 = fm_sin_turns((float)(wp + 0x30000000u) * (1.0f / 4294967296.0f));
            float flt = fm_sin_turns((float)fp * (1.0f / 4294967296.0f));
            dl = 176.0f + depth * (70.0f * wow + 5.3f * flt);
            dr = 176.0f + depth * (70.0f * wow2 + 5.3f * flt);
        }
        fl = (float)w - dl + (float)AFX_TW_N;
        fr = (float)w - dr + (float)AFX_TW_N;
        il = (int32_t)fl;
        ir = (int32_t)fr;
        fl -= (float)il;
        fr -= (float)ir;
        il %= AFX_TW_N;
        ir %= AFX_TW_N;
        jl = (il + 1) % AFX_TW_N;
        jr = (ir + 1) % AFX_TW_N;
        wl = a->tw_l[il] + (a->tw_l[jl] - a->tw_l[il]) * fl;
        wr = a->tw_r[ir] + (a->tw_r[jr] - a->tw_r[ir]) * fr;
        l[i] += (wl - l[i]) * mix;
        r[i] += (wr - r[i]) * mix;
        if (++w >= AFX_TW_N)
            w = 0;
    }
    a->tw_mix = mix;
    a->tw_depth = depth;
    a->tw_w = w;
}

/* HALL's pre-delay: in, 28 ms later, into out (may be the same buffer) */
void afx_predelay(amen_fx_t *a, const float *in, float *out, int n)
{
    int32_t w = a->pd_w;
    for (int i = 0; i < n; ++i) {
        float x = in[i];
        out[i] = (float)a->pd[w] * IQ16;
        a->pd[w] = q16(x);
        if (++w >= AFX_PD_N)
            w = 0;
    }
    a->pd_w = w;
}

/* SPRING: SIZE sets the loop gain (decay ~0.4 .. 3 s), DAMP the loop's low-pass (6 kHz .. 1.8 kHz) */
void afx_set_spring(amen_fx_t *a, float decay, float damp, float level)
{
    float fc = 6000.0f - 4200.0f * fm_clampf(damp, 0.0f, 1.0f);
    a->sp_g = 0.55f + 0.37f * fm_clampf(decay, 0.0f, 1.0f);
    a->sp_lpa = fm_expf(-6.2831853f * fc / SR);
    a->sp_level = level;
}

void afx_spring(amen_fx_t *a, const float *in, float *out_l, float *out_r, int n)
{
    const float g = a->sp_g, la = a->sp_lpa, lb = 1.0f - la, lvl = a->sp_level * 1.6f;
    const float apc = 0.62f;                              /* the allpasses' coefficient: the chirp's sweep */
    int any = 0;
    for (int i = 0; i < n; ++i)
        any |= in[i] != 0.0f;
    if (!any && a->sp_quiet > AFX_SP_R * 2)
        return;                                          /* silent in, the loops long silent */
    a->sp_quiet = any ? 0 : a->sp_quiet + n;
    int32_t wl = a->sp_wl, wr = a->sp_wr;
    uint8_t pos = a->ap_pos;
    for (int i = 0; i < n; ++i) {
        float x = in[i], hp, y[2];
        /* the input: high-passed at ~250 Hz (a spring does not carry the lows) */
        for (int s = 0; s < 2; ++s) {
            const int16_t *line = s ? a->sp_r : a->sp_l;
            int32_t w = s ? wr : wl;
            float fb = (float)line[w] * IQ16, v;
            hp = x - a->sp_hpx[s] + 0.965f * a->sp_hp[s];
            a->sp_hpx[s] = x;
            a->sp_hp[s] = hp;
            a->sp_lp[s] = lb * fb + la * a->sp_lp[s];   /* the loop's damping */
            v = hp * 0.5f + g * a->sp_lp[s];
            for (int k = 0; k < AFX_SP_AP; ++k) {        /* the dispersion: stretched allpasses */
                float *st = a->ap[s][k], old = st[pos], wv = v - apc * old;   /* old: K samples back */
                v = apc * wv + old;
                st[pos] = wv;
            }
            y[s] = fb;
            ((int16_t *)line)[w] = q16(v);
        }
        out_l[i] += y[0] * lvl;
        out_r[i] += y[1] * lvl;
        pos = (uint8_t)((pos + 1u) % AFX_SP_K);
        if (++wl >= AFX_SP_L)
            wl = 0;
        if (++wr >= AFX_SP_R)
            wr = 0;
    }
    for (int s = 0; s < 2; ++s) {
        a->sp_lp[s] = fm_flush(a->sp_lp[s]);
        a->sp_hp[s] = fm_flush(a->sp_hp[s]);
        for (int k = 0; k < AFX_SP_AP; ++k)
            for (int j = 0; j < AFX_SP_K; ++j)
                a->ap[s][k][j] = fm_flush(a->ap[s][k][j]);
    }
    a->sp_wl = wl;
    a->sp_wr = wr;
    a->ap_pos = pos;
}

/* WARM: y = x / (1 + 0.12 |x|) scaled back to unity at low levels (the peaks round off a little:
 * about 1 dB at full scale), and a gentle one-pole roll-off from ~16 kHz */
void afx_warm(amen_fx_t *a, float *l, float *r, int n)
{
    const float c = 0.12f, pa = 0.10f, pb = 1.0f - pa;  /* exp(-2 pi 16000 / 44100) ~ 0.10 */
    float zl = a->wm_lp_l, zr = a->wm_lp_r;
    for (int i = 0; i < n; ++i) {
        float yl = l[i] / (1.0f + c * fm_fabsf(l[i])), yr = r[i] / (1.0f + c * fm_fabsf(r[i]));
        zl = pb * yl + pa * zl;
        zr = pb * yr + pa * zr;
        l[i] = zl;
        r[i] = zr;
    }
    a->wm_lp_l = fm_flush(zl);
    a->wm_lp_r = fm_flush(zr);
}
