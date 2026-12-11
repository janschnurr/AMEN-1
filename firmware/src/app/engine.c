/* SPDX-License-Identifier: GPL-3.0-only */
/* X0X audio engine; see engine.h. */
#include "engine.h"
#include "plat.h"
#include "../dsp/drum909.h"
#include "../dsp/drum808.h"
#include "../dsp/bass303.h"
#include "../dsp/breaks.h"
#include "../dsp/synth.h"
#include "../dsp/fxbus.h"
#include "../dsp/master.h"
#include "../dsp/fastmath.h"

#define POOL X0X_POOL

/* time per stage of the render, in plat_cycles() units (the CPU's cycles, or the 24 MHz timer):
 * running totals (wrapping; the PERF screen takes differences) and the frames rendered. */
volatile uint32_t eng_prof[ENG_PROF_N], eng_prof_frames;
#define PROF_T(v) uint32_t v = plat_cycles()
#define PROF_ADD(k, t0) (eng_prof[k] += plat_cycles() - (t0))

/* ---------------------------------------------------------------- state --- */
seq_t seq;
volatile uint8_t eng_step[NTRACKS];
volatile uint16_t eng_peak[NPARTS];
volatile uint8_t eng_hit[NKIT][NDRUM];
int16_t eng_scope[SCOPE_N];
volatile uint32_t eng_scope_w;
volatile int eng_pscope_part = -1;

static drum909_t d909 POOL;
static drum808_t d808 POOL;
static bass303_t b303[NBASS] POOL;
static breaks_t brk POOL;
static fxbus_t fx POOL;
static amen_perf_t perf POOL;
static float perf_gd = 1.0f, perf_gs = 1.0f;      /* 1.8.4: PERFORM's DROP and DRUMS, the gains now (render_sub) */               /* AMEN-1: FX > PERFORM, after fx (dsp/amen_perf.h) */
static master_t mst;
#define DLY_LEN 88200
static int16_t dly_buf[DLY_LEN] POOL;
static volatile uint8_t brk_hold;      /* main loop is rewriting the break loops: ISR leaves it alone */
static motion_t mot;
static const sound_t *mot_base_snd;    /* the knobs' own values (the project's mirror) */
static uint8_t mot_playing;
static volatile uint8_t mot_on = 1;
static uint8_t mot_was_on = 1;
void engine_motion_enable(int on) { mot_on = (uint8_t)(on != 0); }   /* the ISR releases the knobs */
static volatile uint8_t mot_release_req;
void engine_motion_reset(void) { mot_release_req = 1; }   /* lanes changed under it (undo): knobs back */

/* overload guard: past the CPU (a block over 92%, or 85% on average) the two 303s drop their
 * oversampling (~12% of the CPU: a little aliasing on bright notes) and the 808's voices end at
 * -50 dB instead of -90 (~2%); after 3 s back under 65% both return. The platform reports each
 * block's load after rendering it (engine_load, same context as engine_render); the change is
 * made at the start of the next block. Off during the PERF test, which measures the full cost. */
#define GUARD_ON_LAST 92u
#define GUARD_ON_AVG 85u
#define GUARD_OFF 65u
#define GUARD_CALM_FRAMES (3u * 44100u)
extern float drum808_quiet;
static uint8_t guard_on, guard_applied, guard_enabled = 1;
static uint32_t guard_avg_q8, guard_calm;
volatile uint32_t eng_guard_count;
void engine_guard_enable(int on) { guard_enabled = (uint8_t)(on != 0); }
int engine_guard_active(void) { return guard_on; }
float engine_fx_dl_wb(void) { return fx.dl_wb; }
int engine_fx_dl_ping(void) { return fx.dl_ping; }
void engine_load(uint32_t pct, uint32_t frames)
{
    guard_avg_q8 = (guard_avg_q8 * 15u + pct * 256u) / 16u;
    if (!guard_enabled) {
        guard_on = 0;
        guard_calm = 0;
    } else if (!guard_on) {
        if (pct > GUARD_ON_LAST || guard_avg_q8 > GUARD_ON_AVG * 256u) {
            guard_on = 1;
            guard_calm = 0;
            eng_guard_count++;
        }
    } else if (pct >= GUARD_OFF || guard_avg_q8 >= GUARD_OFF * 256u) {
        guard_calm = 0;
    } else if ((guard_calm += frames) >= GUARD_CALM_FRAMES) {
        guard_on = 0;
    }
}
static void guard_apply(void)
{
    int k;
    if (guard_on == guard_applied)
        return;
    guard_applied = guard_on;
    for (k = 0; k < NBASS; k++)
        bass303_set_lite(&b303[k], guard_on);
    drum808_quiet = guard_on ? 3.2e-3f : 3.2e-5f;
}

/* mixer: per part Level, Rev send, Dly send (a drum machine's add to its voices' own sends) */
static const x0x_param_t MIX_P[MX_NPARAMS] = {{"LEVEL", 127, 100, 0}, {"REV", 127, 0, 0}, {"DLY", 127, 0, 0},
                                               {"PAN", 127, 64, 0},
                                               {"FILTER", 127, 64, 0}, {"RESO", 127, 0, 0}, {"DRIVE", 127, 0, 0},
                                               {"LOW", 127, 64, 0}, {"MID", 127, 64, 0}, {"FREQ", 127, 64, 0}, {"HIGH", 127, 64, 0},
                                               {"BITS", 127, 0, 0}, {"RATE", 127, 0, 0}, {"WOBBLE", 127, 0, 0}, {"NOISE", 127, 0, 0},
                                               {"COMP", 127, 0, 0}};
static const char *const PART_NAMES[NPARTS] = {"909", "808", "303 A", "303 B", "BREAK"};
static float mix_level[NPARTS], mix_rev[NPARTS], mix_dly[NPARTS];
/* AMEN-1: each part's insert (FX > TRACK): drive, then a DJ filter (left of the middle a low-pass
 * closing, right of it a high-pass opening; a topology-preserving state-variable filter), on its dry
 * sides and its sends alike, so the delay and the space hear the track as it sounds. Idle: nothing */
typedef struct {
    float ic1[4], ic2[4];       /* the filter, a state per channel (L, R, rev, dly) */
    float pos, drv;             /* the knobs, gliding */
    uint8_t fp, rp, dp;         /* the pots (apply_param) */
    /* 1.9: EQ, DUSTY and COMP (on the dry sides: the sends hear it through COMP's gain only) */
    uint8_t eq[4], du[4], cp;   /* the pots: LOW MID FREQ HIGH; BITS RATE WOBBLE NOISE; COMP */
    float eqg[4];               /* the EQ's gains and frequency, gliding */
    float eqs[2][4];            /* per dry side: the low split's two one-poles, the high split's two */
    float dug[4];               /* DUSTY's knobs, gliding */
    float hold[2], hph;         /* RATE: the sample held, the phase to the next */
    float wph, nenv, hiss[2];   /* WOBBLE's phase; NOISE: the track's own loudness, the hiss's tone */
    uint32_t rng, wpos;
    float cenv, cg;             /* COMP: the level, the gain */
} trk_t;
static trk_t trk[NPARTS] POOL;
static int16_t trk_wob[NPARTS][2][256] POOL;       /* WOBBLE: the last 256 samples of each dry side */
volatile float eng_trk_gr[NPARTS] = {1, 1, 1, 1, 1};

static float eq_gain(float v)                         /* 0 the band gone, 64 flat, 127 +12 dB */
{
    return v < 64.0f ? (v / 64.0f) * (v / 64.0f) : 1.0f + (v - 64.0f) / 63.0f * 2.98f;
}
/* 1.9: the track's EQ, DUSTY and COMP. EQ: an isolator, the sound split in three (under FREQ / 5,
 * over FREQ x 5, the mid between; FREQ 150 Hz..6 kHz), each band its gain (0 kills it, all three flat
 * is the sound untouched). DUSTY: fewer bits, a lower rate (the sample held), a wow and flutter (the
 * sound read late, by a moving amount, from its own last 256 samples), crackle and hiss that follow the
 * track's own loudness. COMP: a compressor that lets the hit through (10 ms) and then holds it down */
static void trk_more(int p, float *const *ch, int nch, uint32_t n)
{
    trk_t *t = &trk[p];
    float a = fm_minf((float)n / 1100.0f, 1.0f);
    int c, nd = nch < 2 ? nch : 2, k, eq_on, du_on;
    uint32_t i;
    for (k = 0; k < 4; k++) {
        t->eqg[k] += ((float)t->eq[k] - t->eqg[k]) * a;
        t->dug[k] += ((float)t->du[k] * (1.0f / 127.0f) - t->dug[k]) * a;
        if (fm_fabsf((float)t->eq[k] - t->eqg[k]) < 0.02f)
            t->eqg[k] = (float)t->eq[k];
        if (t->du[k] == 0 && t->dug[k] < 0.001f)
            t->dug[k] = 0.0f;
    }
    eq_on = t->eqg[0] != 64.0f || t->eqg[1] != 64.0f || t->eqg[3] != 64.0f;
    if (eq_on) {                                      /* an isolator: low + mid + high is the sound exactly */
        float gl = eq_gain(t->eqg[0]), gm = eq_gain(t->eqg[1]), gh = eq_gain(t->eqg[3]);
        float fc = 150.0f * fm_exp2f(t->eqg[2] / 127.0f * 5.32f);
        float al = 1.0f - fm_expf(-FM_TWO_PI * fc * 0.2f / 44100.0f), ah = 1.0f - fm_expf(-FM_TWO_PI * fm_minf(fc * 5.0f, 16000.0f) / 44100.0f);
        for (c = 0; c < nd; c++) {
            float *x = ch[c], l1 = t->eqs[c][0], l2 = t->eqs[c][1], h1 = t->eqs[c][2], h2 = t->eqs[c][3];
            for (i = 0; i < n; i++) {
                float v = x[i];
                l1 += (v - l1) * al;                  /* two one-poles each: 12 dB an octave */
                l2 += (l1 - l2) * al;
                h1 += (v - h1) * ah;
                h2 += (h1 - h2) * ah;
                x[i] = gl * l2 + gm * (h2 - l2) + gh * (v - h2);
            }
            t->eqs[c][0] = fm_flush(l1);
            t->eqs[c][1] = fm_flush(l2);
            t->eqs[c][2] = fm_flush(h1);
            t->eqs[c][3] = fm_flush(h2);
        }
    } else {
        for (c = 0; c < 2; c++)
            for (k = 0; k < 4; k++)
                t->eqs[c][k] = 0.0f;
    }
    if (t->cp || t->cg < 0.999f) {                   /* COMP: on the dry sides' loudness, the gain on all */
        float amt = (float)t->cp / 127.0f, thr = fm_exp2f(-1.0f - amt * 4.5f), ex = 0.75f * amt;
        float att = 1.0f - fm_expf(-1.0f / (0.010f * 44100.0f)), rel = 1.0f - fm_expf(-1.0f / (0.14f * 44100.0f));
        float mk = 1.0f + amt * 1.4f, g0 = t->cg, g1;
        for (i = 0; i < n; i++) {
            float l = fm_fabsf(ch[0][i]);
            if (nd > 1)
                l = fm_maxf(l, fm_fabsf(ch[1][i]));
            t->cenv += (l - t->cenv) * (l > t->cenv ? att : rel);
        }
        t->cenv = fm_flush(t->cenv);
        g1 = t->cenv > thr ? fm_exp2f(-ex * fm_log2f(t->cenv / thr)) : 1.0f;
        eng_trk_gr[p] = g1;
        g1 *= t->cp ? mk : 1.0f;
        if (!t->cp)
            g1 = 1.0f;
        t->cg = g1;
        for (c = 0; c < nch; c++)
            for (i = 0; i < n; i++)
                ch[c][i] *= g0 + (g1 - g0) * (float)i / (float)n;
        if (!t->cp && fm_fabsf(g1 - 1.0f) < 0.001f)
            t->cg = 1.0f;
    } else {
        eng_trk_gr[p] = 1.0f;
        t->cenv = 0.0f;
        t->cg = 1.0f;
    }
    du_on = t->dug[0] > 0.0f || t->dug[1] > 0.0f || t->dug[2] > 0.0f || t->dug[3] > 0.0f;
    if (!du_on)
        return;
    {
        float q = fm_exp2f(12.0f - 8.0f * t->dug[0]), iq = 1.0f / q;
        float step = 1.0f / (1.0f + t->dug[1] * t->dug[1] * 9.0f);
        float wd = t->dug[2] * 90.0f, nz = t->dug[3] * t->dug[3];
        float winc = FM_TWO_PI * 0.55f / 44100.0f;
        uint32_t wp = t->wpos;
        for (i = 0; i < n; i++) {
            float l = fm_fabsf(ch[0][i]), w = 0.0f, crack = 0.0f;
            t->nenv += (l > t->nenv ? 0.01f : 0.00003f) * (l - t->nenv);
            if (wd > 0.0f) {                          /* wow (0.55 Hz) and a little flutter (7 Hz) */
                t->wph += winc;
                if (t->wph > FM_TWO_PI)
                    t->wph -= FM_TWO_PI;
                w = wd * (0.5f + 0.42f * fm_sinf(t->wph) + 0.08f * fm_sinf(t->wph * 12.7f));
            }
            if (nz > 0.0f) {
                t->rng = t->rng * 1664525u + 1013904223u;
                if ((t->rng >> 20) < (uint32_t)(nz * 6.0f))   /* a crackle now and then */
                    crack = ((float)(int32_t)t->rng * (1.0f / 2147483648.0f)) * 0.5f * nz;
            }
            t->hph += step;
            for (c = 0; c < nd; c++) {
                float v = ch[c][i];
                if (wd > 0.0f) {
                    int16_t *b = trk_wob[p][c];
                    float r = (float)wp - w - 1.0f, fr;
                    int ri;
                    b[wp & 255u] = (int16_t)(fm_clampf(v, -3.9f, 3.9f) * 8192.0f);
                    ri = (int)fm_floorf(r);
                    fr = r - (float)ri;
                    v = ((float)b[(uint32_t)ri & 255u] * (1.0f - fr) + (float)b[(uint32_t)(ri + 1) & 255u] * fr) * (1.0f / 8192.0f);
                }
                if (t->dug[1] > 0.0f) {               /* RATE: hold */
                    if (t->hph >= 1.0f)
                        t->hold[c] = v;
                    v = t->hold[c];
                }
                if (t->dug[0] > 0.0f)                 /* BITS */
                    v = fm_floorf(v * q + 0.5f) * iq;
                if (nz > 0.0f) {                      /* NOISE: hiss and crackle, only while the track sounds */
                    float e = fm_minf(t->nenv * 6.0f, 1.0f);
                    t->rng = t->rng * 1664525u + 1013904223u;
                    t->hiss[c] += (((float)(int32_t)t->rng * (1.0f / 2147483648.0f)) - t->hiss[c]) * 0.35f;
                    v += (t->hiss[c] * 0.02f * nz + crack) * e;
                }
                ch[c][i] = v;
            }
            if (t->hph >= 1.0f)
                t->hph -= 1.0f;
            wp++;
        }
        t->wpos = wp;
        t->nenv = fm_flush(t->nenv);
    }
}
static void trk_filt(int p, float *const *ch, int nch, uint32_t n)
{
    trk_t *t = &trk[p];
    float a = fm_minf((float)n / 1100.0f, 1.0f), g, k, a1, a2, a3, fc, dg, comp;
    int mode, c;
    uint32_t i;
    t->pos += ((float)t->fp - t->pos) * a;
    t->drv += ((float)t->dp * (1.0f / 127.0f) - t->drv) * a;
    if (fm_fabsf((float)t->fp - t->pos) < 0.01f)
        t->pos = (float)t->fp;
    mode = t->pos < 60.0f ? 1 : t->pos > 68.0f ? 2 : 0;
    if (t->drv > 0.002f) {                            /* drive: a soft clip, its loudness held near */
        dg = 1.0f + t->drv * 6.0f;
        comp = 1.0f / (0.6f + 0.4f * dg);
        for (c = 0; c < nch; c++)
            for (i = 0; i < n; i++)
                ch[c][i] = fm_tanhf(ch[c][i] * dg) * comp;
    }
    if (!mode) {
        for (c = 0; c < 4; c++)
            t->ic1[c] = t->ic2[c] = 0.0f;
        return;
    }
    fc = mode == 1 ? 20.0f * fm_exp2f(t->pos / 60.0f * 10.0f) : 20.0f * fm_exp2f((t->pos - 68.0f) / 59.0f * 9.5f);
    g = fm_tanf(FM_PI * fm_minf(fc, 19000.0f) / 44100.0f);
    k = 2.0f - 1.85f * (float)t->rp / 127.0f;
    a1 = 1.0f / (1.0f + g * (g + k));
    a2 = g * a1;
    a3 = g * a2;
    for (c = 0; c < nch; c++) {
        float *x = ch[c], i1 = t->ic1[c], i2 = t->ic2[c];
        for (i = 0; i < n; i++) {
            float v3 = x[i] - i2, v1 = a1 * i1 + a2 * v3, v2 = i2 + a2 * i1 + a3 * v3;
            i1 = 2.0f * v1 - i1;
            i2 = 2.0f * v2 - i2;
            x[i] = mode == 1 ? v2 : x[i] - k * v1 - v2;
        }
        t->ic1[c] = fm_flush(i1);
        t->ic2[c] = fm_flush(i2);
    }
}
static void trk_process(int p, float *const *ch, int nch, uint32_t n)
{
    trk_filt(p, ch, nch, n);
    trk_more(p, ch, nch, n);
}
/* pan: a balance law. Centre is full level on both sides (a centred mix is the mono one exactly);
 * turning toward a side fades the other out along a quarter cosine, the near side stays at 1 */
static float mix_pl[NPARTS] = {1, 1, 1, 1, 1}, mix_pr[NPARTS] = {1, 1, 1, 1, 1};

/* ------------------------------------------------------- command queue --- */
/* uint32 commands, single producer (main loop) / single consumer (audio ISR):
 * type:4 | a:8 | b:8 | c:12 */
enum { C_PARAM_T0 = 0, C_DRUM = 8, C_BON, C_BOFF, C_BRK, C_NOP, C_SYN, C_PERF };
enum { SY_ON, SY_OFF, SY_SET, SY_ENG, SY_ALLOFF, SY_ARP, SY_ARPADD, SY_ARPDEL, SY_ARPCLR };   /* C_SYN's a: what */
#define CQ 1024u
static uint32_t cq[CQ];
static volatile uint32_t cq_w, cq_r;

static void cq_put(uint32_t type, uint32_t a, uint32_t b, uint32_t c)
{
    uint32_t w = cq_w;
    if (w - cq_r >= CQ)
        return;                        /* full: drop (a param flood; the mirror still has it) */
    cq[w % CQ] = (type << 28) | ((a & 0xFFu) << 20) | ((b & 0xFFu) << 12) | (c & 0xFFFu);
    __asm__ volatile("" ::: "memory");
    cq_w = w + 1;
}

/* ------------------------------------------------------------ params --- */
/* Return fxbus.h's parameter at T_FX's voice v, index i (engine.h), or -1 if there is none. */
static int fx_param_at(int v, int i)
{
    const int k = v * NPARAMS_MAX + i;
    return v >= 0 && i >= 0 && i < NPARAMS_MAX && k < fxbus_nparams() ? k : -1;
}

int engine_nvoices(int t)
{
    switch (t) {
    case T_909: return DR_NUM + 1;
    case T_808: return D8_NUM + 1;
    case T_303: return NBASS;
    case T_FX: return (fxbus_nparams() + NPARAMS_MAX - 1) / NPARAMS_MAX;
    case T_MIX: return NPARTS;
    default: return 1;
    }
}

int engine_nparams(int t, int v)
{
    switch (t) {
    case T_909: return drum909_nparams(v);
    case T_808: return drum808_nparams(v);
    case T_303: return bass303_nparams();
    case T_BRK: return 3;                                /* Level, Pitch, Filter (sends: the mixer's; the rest: the pattern's) */
    case T_FX: {
        const int n = fxbus_nparams() - v * NPARAMS_MAX;
        return v < 0 || n < 0 ? 0 : n > NPARAMS_MAX ? NPARAMS_MAX : n;
    }
    case T_MIX: return MX_NPARAMS;                       /* every part: Level, Rev send, Dly send */
    case T_MST: return master_nparams();
    default: return 0;
    }
}

const x0x_param_t *engine_param(int t, int v, int i)
{
    switch (t) {
    case T_909: return drum909_param(v, i);
    case T_808: return drum808_param(v, i);
    case T_303: return bass303_param(i);
    case T_BRK: return breaks_param(BRK_NSET + i);
    case T_FX: return fxbus_param(fx_param_at(v, i));
    case T_MIX: return (i >= 0 && i < MX_NPARAMS) ? &MIX_P[i] : 0;
    case T_MST: return master_param(i);
    default: return 0;
    }
}

static const char *const N909[DR_NUM + 1] = {"BD", "SD", "LT", "MT", "HT", "RS", "CP", "CH", "OH", "CR", "RD", "KIT"};
static const char *const N808[D8_NUM + 1] = {"BD", "SD", "LT", "MT", "HT", "RS", "CP", "CB", "CY", "OH", "CH", "KIT"};

const char *engine_voice_name(int t, int v)
{
    switch (t) {
    case T_909: return (v >= 0 && v <= DR_NUM) ? N909[v] : "";
    case T_808: return (v >= 0 && v <= D8_NUM) ? N808[v] : "";
    case T_303: return v ? "303 B" : "303 A";
    case T_MIX: return (v >= 0 && v < NPARTS) ? PART_NAMES[v] : "";
    case T_BRK: return "BREAK";
    case T_FX: return "FX";
    case T_MST: return "MASTER";
    default: return "";
    }
}

static void apply_param(int t, int v, int i, int val)    /* ISR */
{
    switch (t) {
    case T_909: drum909_set(&d909, v, i, val); break;
    case T_808: drum808_set(&d808, v, i, val); break;
    case T_303: if (v >= 0 && v < NBASS) bass303_set(&b303[v], i, val); break;
    case T_BRK: breaks_set(&brk, BRK_NSET + i, val); break;
    case T_FX: fxbus_set(&fx, fx_param_at(v, i), val); break;
    case T_MIX:
        if (v < 0 || v >= NPARTS)
            break;
        if (i == MX_LEVEL)
            mix_level[v] = (float)val * (float)val / (100.0f * 100.0f);     /* 100 = unity, square law */
        else if (i == MX_REV)
            mix_rev[v] = (float)val / 127.0f;
        else if (i == MX_DLY)
            mix_dly[v] = (float)val / 127.0f;
        else if (i == MX_PAN)
            x0x_pan_gains(val, &mix_pl[v], &mix_pr[v]);
        else if (i == MX_FILT)
            trk[v].fp = (uint8_t)val;
        else if (i == MX_RESO)
            trk[v].rp = (uint8_t)val;
        else if (i == MX_DRIVE)
            trk[v].dp = (uint8_t)val;
        else if (i >= MX_EQLO && i <= MX_EQHI)
            trk[v].eq[i - MX_EQLO] = (uint8_t)val;
        else if (i >= MX_BITS && i <= MX_NOISE)
            trk[v].du[i - MX_BITS] = (uint8_t)val;
        else if (i == MX_COMP)
            trk[v].cp = (uint8_t)val;
        break;
    case T_MST: master_set(&mst, i, val); break;
    default: break;
    }
}

void engine_set(int t, int v, int i, int val) { cq_put((uint32_t)t, (uint32_t)v, (uint32_t)i, (uint32_t)val); }

/* the output's scale: Felucca's -6 dBFS ceiling of the 24-bit codec (2^22), or its full scale (LOUD); the
 * clamp keeps an over from wrapping (normal: the codec's own full scale, as before) */
static volatile float out_scale = 4194303.0f, out_lim = 2.0f;
void engine_out_loud(int on)
{
    out_scale = on ? 8388607.0f : 4194303.0f;
    out_lim = on ? 1.0f : 2.0f;
}

/* USB AUDIO FULL (#12): the render at full level, for the USB tap, and the MASTER knob after it, for
 * the speaker, headphones and line out (with the master's ~10 ms glide). The limiter then works at
 * full level too: turned down, the FM-1 plays what it sends, quieter. */
static volatile int usb_full;
static float vol_after = -1.0f;
void engine_usb_full(int on) { usb_full = on; }
void engine_warm(int on) { fxbus_set_warm(&fx, on); }   /* (one byte the render reads) */
/* AMEN-1, for the FX pictures (single floats the render writes: a read is whole) */
float engine_pump_db(void) { return mst.pump; }
float engine_comp_gr_db(void) { return mst.gr_view; }
float engine_delay_ms(void) { return fx.dl_time_ms; }

/* AMEN-1: GLO SPEAKER OFF: the jack's output (the speaker's too: they share it) silent while nothing is
 * plugged, faded over ~10 ms; the jack read held steady for 200 ms (a plug bounces ~150 ms). After the
 * USB tap: USB audio always plays */
static volatile uint8_t spk_off = 1;        /* AMEN-1 1.7: the speaker off until switched on (GLO) */
void engine_speaker(int on) { spk_off = (uint8_t)!on; }
static void speaker_gate(int32_t *out_lr, uint32_t n)
{
    static float g = 1.0f;
    static uint8_t plugged = 1, seen = 1;
    static uint32_t steady;
    float tgt;
    uint32_t i;
    uint8_t now = (uint8_t)(plat_headphones() != 0);
    if (now != seen) {
        seen = now;
        steady = 0;
    } else if (steady < 8820u) {
        steady += n;
        if (steady >= 8820u)
            plugged = now;
    }
    tgt = spk_off && !plugged ? 0.0f : 1.0f;
    if (g == tgt) {
        if (tgt == 0.0f)
            for (i = 0; i < 2u * n; i++)
                out_lr[i] = 0;
        return;
    }
    for (i = 0; i < n; i++) {
        g += (tgt - g) * 0.0022651f;
        if (fm_fabsf(tgt - g) < 1e-4f)
            g = tgt;
        out_lr[2u * i] = (int32_t)((float)out_lr[2u * i] * g);
        out_lr[2u * i + 1u] = (int32_t)((float)out_lr[2u * i + 1u] * g);
    }
}

void engine_volume(int32_t *out_lr, uint32_t n)
{
    float vol = (float)plat_master() / 4096.0f, v = vol_after < 0.0f ? vol : vol_after;
    uint32_t i;
    speaker_gate(out_lr, n);
    if (!usb_full) {
        vol_after = -1.0f;
        return;
    }
    for (i = 0; i < n; i++) {
        if (v != vol) {
            v += (vol - v) * 0.0022651f;
            if (fm_fabsf(vol - v) < 1e-5f)
                v = vol;
        }
        out_lr[2u * i] = (int32_t)((float)out_lr[2u * i] * v);
        out_lr[2u * i + 1u] = (int32_t)((float)out_lr[2u * i + 1u] * v);
    }
    vol_after = v;
}

void engine_sound_defaults(sound_t *s)
{
    int t, v, i;
    uint8_t *z = (uint8_t *)s;
    for (i = 0; i < (int)sizeof *s; i++)
        z[i] = 0;
    for (t = 0; t < NTARGETS; t++)
        for (v = 0; v < engine_nvoices(t) && v < NVOICES_MAX; v++)
            for (i = 0; i < engine_nparams(t, v) && i < NPARAMS_MAX; i++) {
                const x0x_param_t *p = engine_param(t, v, i);
                s->v[t][v][i] = p ? p->def : 0;
            }
    /* the factory mix: big beat (Chemical Brothers, Fatboy Slim), balanced by tools/mix_report.py
     * against a funk break, a 909 kick under it and a 303 line. The break leads, the kick sits
     * under it, the 303 screams through its RAT; the master squeezes and pumps. Each engine's
     * own voicing (its pot defaults) is left as its original; only these are X0X's. */
    s->v[T_MIX][PART_909][MX_LEVEL] = 75;            /* 9W9's kit is hot (it drives its own glue): -5 dB */
    s->v[T_909][DR_BD][3] = 61;                      /* its kick under the break, its clap and hats over */
    s->v[T_909][DR_BD][2] = 80;                      /* the kick: a little shorter, and driven. Its Attack */
    s->v[T_909][DR_BD][6] = 30;                      /* stays 9W9's 13: at 50 its tick was 12 dB louder, a click on every kick */
    s->v[T_909][DR_OH][1] = 60;
    s->v[T_MIX][PART_808][MX_LEVEL] = 112;
    s->v[T_808][D8_KIT][0] = 127;                    /* kit level */
    s->v[T_BRK][0][0] = 127;                         /* the break: full level, part a little over unity */
    s->v[T_MIX][PART_BRK][MX_LEVEL] = 120;
    s->v[T_MIX][PART_BRK][MX_REV] = 25;
    for (v = 0; v < NBASS; v++) {                    /* acid: low cutoff, high resonance, a long sweep, RAT */
        s->v[T_303][v][BASS303_CUTOFF] = 48;
        s->v[T_303][v][BASS303_RESO] = 100;
        s->v[T_303][v][BASS303_ENVMOD] = 85;
        s->v[T_303][v][BASS303_ACCENT] = 100;
        s->v[T_303][v][BASS303_VOLUME] = 110;           /* (before the drive's rescaling: Volume 127, */
        s->v[T_303][v][BASS303_DRIVE] = 110;            /* Drive 45; bass303_pre_rescale) */
        s->v[T_303][v][BASS303_DRVTYPE] = 2;
        s->v[T_MIX][PART_303A + v][MX_LEVEL] = 74;   /* the RAT makes it dense: -5 dB (square law) */
        s->v[T_MIX][PART_303A + v][MX_DLY] = v ? 60 : 80;
        s->v[T_MIX][PART_303A + v][MX_REV] = 12;
    }
    s->v[T_909][DR_CP][5] = 50;                      /* the clap in the room (90 drowned it) */
    s->v[T_909][DR_LT][1] = 92;                      /* the toms: shorter than 9W9's (its low tom rang */
    s->v[T_909][DR_MT][1] = 88;                      /* on for 1.7 s, which reads as reverb) */
    s->v[T_909][DR_HT][1] = 90;
    s->v[T_FX][0][FX_DL_TYPE] = 1;                   /* tape delay, dotted eighths */
    s->v[T_MST][0][MST_RATIO] = 4;                   /* 4:1 */
    s->v[T_MST][0][MST_THRESH] = 64;                 /* -24 dB */
    s->v[T_MST][0][MST_MAKEUP] = 85;                 /* +16 dB: into the limiter */
    s->v[T_MST][0][MST_ATTACK] = 85;                 /* 10 ms: faster grabbed each kick hard enough to click */
    s->v[T_MST][0][MST_RELEASE] = 58;                /* 100 ms: it breathes with the beat */
    s->v[T_MST][0][MST_PUMP] = 21;                   /* 4 dB of 909-keyed pump */
    s->v[T_MST][0][MST_COMP1] = 95;                  /* the one-knob COMP's nearest to the squash above */
    s->v[T_FX][1][0] = (uint8_t)(16 + s->v[T_FX][0][FX_DL_WEAR] * 111 / 127);   /* TAPE (ui.c R_TAPE): on, its wear */
}

void engine_sound_centre_drum_pans(sound_t *s)
{
    int t, v;
    for (t = T_909; t <= T_808; t++)
        for (v = 0; v < NDRUM && v < NVOICES_MAX; v++) {
            int i = engine_nparams(t, v) - 1;           /* PAN is every voice's last pot */
            const x0x_param_t *p = engine_param(t, v, i);
            if (p && p->def == 64 && p->max == 127)
                s->v[t][v][i] = 64;
        }
}

void engine_apply_sound(const sound_t *s)
{
    int t, v, i;
    engine_set(T_MST, 0, MST_COMP1, s->v[T_MST][0][MST_COMP1]);   /* the macros first: the pots they set */
    engine_set(T_MST, 0, MST_DJF, s->v[T_MST][0][MST_DJF]);       /* follow as saved (a project's own sound) */
    for (t = 0; t < NTARGETS; t++)
        for (v = 0; v < engine_nvoices(t) && v < NVOICES_MAX; v++)
            for (i = 0; i < engine_nparams(t, v) && i < NPARAMS_MAX; i++)
                if (t != T_MST || i < MST_COMP1)
                    engine_set(t, v, i, s->v[t][v][i]);
    engine_set(T_MST, 0, MST_FTYPE, s->v[T_MST][0][MST_FTYPE]);   /* AMEN-1: last, over MODE as saved */
}

void engine_drum(int kit, int voice, float vel)
{
    cq_put(C_DRUM, (uint32_t)kit, (uint32_t)voice, (uint32_t)(vel * 4095.0f));
}
void engine_bass_on(int part, int note, int accent, int slide)
{
    cq_put(C_BON, (uint32_t)part, (uint32_t)note, (uint32_t)((accent ? 1 : 0) | (slide ? 2 : 0)));
}
void engine_bass_off(int part) { cq_put(C_BOFF, (uint32_t)part, 0, 0); }
void engine_brk_live(int key, int down) { cq_put(C_BRK, (uint32_t)key, (uint32_t)(down != 0), 0); }
/* AMEN-1 SYNTH part (dsp/synth.c): played and set through the queue, like the rest */
static volatile uint8_t syn_poly;        /* AMEN-1: the main loop's, read by midi_in: the live layer is no 303 */
/* AMEN-1 1.7: three synth layers (BASS, CHORDS, LEAD: synth.c's parts). The keys play the live layer; each
 * command carries its layer (a's high nibble), so a switch never sends a queued one to the wrong part.
 * syn_live / syn_acid: the main loop's, read by the audio (the live layer; the layers on the 303) */
static uint8_t syn_ui;                   /* the main loop's live layer, put into its commands */
static volatile uint8_t syn_live, syn_acid;
void engine_syn_layer(int layer, int acid_mask)
{
    syn_ui = (uint8_t)(layer < 0 ? 0 : layer >= SYN_NPART ? SYN_NPART - 1 : layer);
    syn_acid = (uint8_t)acid_mask;
    syn_live = syn_ui;
}
void engine_syn_to(int layer) { syn_ui = (uint8_t)(layer < 0 ? 0 : layer >= SYN_NPART ? SYN_NPART - 1 : layer); }
float engine_syn_peak(int layer) { return synth_peak_take(layer); }
#define SYQ(what) ((uint32_t)(what) | (uint32_t)syn_ui << 4)
void engine_perf(int fx, int on) { cq_put(C_PERF, (uint32_t)fx, (uint32_t)(on != 0), 0); }
float engine_perf_vis(int *which)
{
    float bar = 240.0f / fm_maxf(seq_tempo_steady(&seq), 40.0f);
    *which = perf.buf_fx >= 0 ? perf.buf_fx : perf.fmode ? (perf.fmode == 1 ? PF_FDOWN : PF_FUP) : fx.throw_g > 0.01f ? PF_ECHO : -1;
    if (*which >= 0)
        return perf.buf_fx >= 0 ? perf.vis : perf.fmode ? perf.fpos : fx.throw_g;
    /* 1.8.4: the newer ones: a key held first, then one still fading out */
    {
        static const int8_t K[7] = {PF_RISE, PF_SPACE, PF_VINYL, PF_CRUSH, PF_GATE, PF_DROP, PF_DRUMS};
        float v[7];
        int j;
        v[0] = perf.rise_lv > 0.01f ? fm_minf(perf.rise_t / bar, 1.0f) : 0.0f;
        v[1] = fx.sthrow_g;
        v[2] = perf.vin_amt;
        v[3] = perf.cr_amt;
        v[4] = perf.gate_amt;
        v[5] = 1.0f - perf_gd;
        v[6] = 1.0f - perf_gs;
        for (j = 0; j < 7; j++)
            if (perf.held[K[j]]) {
                *which = K[j];
                return K[j] == PF_RISE ? fm_minf(perf.rise_t / bar, 1.0f) : fm_maxf(v[j], 0.02f);
            }
        for (j = 0; j < 7; j++)
            if (v[j] > 0.01f) {
                *which = K[j];
                return v[j];
            }
    }
    return 0.0f;
}
void engine_syn_midi(int poly) { syn_poly = (uint8_t)(poly != 0); }
void engine_syn_on(int note, int vel) { cq_put(C_SYN, SYQ(SY_ON), (uint32_t)note & 127u, (uint32_t)vel & 127u); }
void engine_syn_off(int note) { cq_put(C_SYN, SYQ(SY_OFF), (uint32_t)note & 127u, 0); }
void engine_syn_all_off(void) { cq_put(C_SYN, SYQ(SY_ALLOFF), 0, 0); }
void engine_syn_engine(int e) { cq_put(C_SYN, SYQ(SY_ENG), (uint32_t)e, 0); }
void engine_syn_set(int i, int v) { cq_put(C_SYN, SYQ(SY_SET), (uint32_t)i, (uint32_t)(v + 2048) & 0xFFFu); }   /* signed */
void engine_arp(int mode, int rate) { cq_put(C_SYN, SYQ(SY_ARP), (uint32_t)mode, (uint32_t)rate); }
void engine_arp_add(int note) { cq_put(C_SYN, SYQ(SY_ARPADD), (uint32_t)note & 127u, 0); }
void engine_arp_del(int note) { cq_put(C_SYN, SYQ(SY_ARPDEL), (uint32_t)note & 127u, 0); }
void engine_arp_clear(void) { cq_put(C_SYN, SYQ(SY_ARPCLR), 0, 0); }

/* ------------------------------------------------------------------ arp --- */
/* AMEN-1's arpeggiator: the held notes (sorted) played one by one on the SYNTH part, in the audio ISR so
 * its notes land on the sample: engine_render cuts its stretches at the arp's next note as at the
 * sequencer's events. Its grid: RATE's share of a beat at the tempo in effect, restarted on every beat
 * of the drums while the beat plays (so it sits on the drums), free-running while stopped. Each note
 * sounds half its step. */
enum { ARP_OFF, ARP_UP, ARP_DOWN, ARP_UPDN, ARP_RAND };
#define ARP_MAX 24
static const float ARP_PER_BEAT[ENGINE_NARPRATE] = {1.0f, 2.0f, 3.0f, 4.0f, 6.0f, 8.0f};   /* 1/4 1/8 1/8T 1/16 1/16T 1/32 */
static struct {
    uint8_t mode, rate, n, pos, up, sounding, vel;
    uint8_t note[ARP_MAX];                /* the held notes, low to high */
    float to_next, to_off;                /* samples to the next note, to this one's end (<= 0: none) */
    uint32_t rnd;
    uint8_t just;                         /* it fired in this stretch's step: a beat there adds none */
    uint8_t part, spart;                  /* the layer it plays (its notes'), the one sounding on */
} arp X0X_POOL;
volatile uint32_t eng_arp_notes;          /* the arp's notes so far (the simulator's tests) */
static float arp_period(void)
{
    float bpm = seq_tempo(&seq);
    return 44100.0f * 60.0f / (bpm < 30.0f ? 30.0f : bpm) / ARP_PER_BEAT[arp.rate % ENGINE_NARPRATE];
}
static void arp_stop_note(void)
{
    if (arp.sounding) {
        synth_note_off(arp.spart, arp.sounding);
        arp.sounding = 0;
    }
    arp.to_off = 0.0f;
}
static void arp_fire(void)
{
    int i;
    float per = arp_period();
    arp.to_next = per;
    arp.just = 1;
    arp_stop_note();
    if (!arp.mode || !arp.n)
        return;
    switch (arp.mode) {
    case ARP_UP: i = arp.pos % arp.n; arp.pos = (uint8_t)((i + 1) % arp.n); break;
    case ARP_DOWN: i = arp.n - 1 - arp.pos % arp.n; arp.pos = (uint8_t)((arp.pos % arp.n + 1) % arp.n); break;
    case ARP_UPDN:                                       /* up and down, the ends once each */
        if (arp.n == 1) {
            i = 0;
            break;
        }
        if (arp.pos >= arp.n)
            arp.pos = (uint8_t)(arp.n - 1);
        i = arp.pos;
        if (arp.up && arp.pos + 1 >= arp.n)
            arp.up = 0;
        else if (!arp.up && arp.pos == 0)
            arp.up = 1;
        arp.pos = (uint8_t)(arp.up ? arp.pos + 1 : arp.pos - 1);
        break;
    default:
        arp.rnd = arp.rnd * 1664525u + 1013904223u;
        i = (int)((arp.rnd >> 16) % arp.n);
        break;
    }
    arp.sounding = arp.note[i];
    eng_arp_notes++;
    arp.spart = arp.part;
    synth_note_on(arp.spart, arp.sounding, arp.vel ? arp.vel : 100);
    arp.to_off = per * 0.5f;
}
static void arp_cmd(uint32_t a, uint32_t b, uint32_t v)
{
    int i, j;
    if ((a & 15u) != SY_ARPCLR || (a >> 4) == arp.part)  /* the layer the arp plays: the keys' (a clear of */
        arp.part = (uint8_t)((a >> 4) % SYN_NPART);     /* another layer's notes leaves it be) */
    else
        return;
    switch (a & 15u) {
    case SY_ARP:
        if (!b && arp.mode)
            arp_stop_note();
        arp.mode = (uint8_t)b;
        arp.rate = (uint8_t)((v & 7u) % ENGINE_NARPRATE);
        arp.vel = (uint8_t)(v >> 3 & 127u);
        break;
    case SY_ARPADD:
        for (i = 0; i < arp.n && arp.note[i] < b; i++)
            ;
        if ((i < arp.n && arp.note[i] == b) || arp.n >= ARP_MAX)
            break;
        for (j = arp.n; j > i; j--)
            arp.note[j] = arp.note[j - 1];
        arp.note[i] = (uint8_t)b;
        if (!arp.n++ && !seq.playing)                   /* the first note while stopped: at once */
            arp_fire();
        break;
    case SY_ARPDEL:
        for (i = 0; i < arp.n && arp.note[i] != b; i++)
            ;
        if (i == arp.n)
            break;
        for (arp.n--; i < arp.n; i++)
            arp.note[i] = arp.note[i + 1];
        if (!arp.n) {
            arp_stop_note();
            arp.pos = 0;
            arp.up = 1;
        }
        break;
    default:
        arp.n = 0;
        arp.pos = 0;
        arp.up = 1;
        arp_stop_note();
        break;
    }
}
/* samples until the arp's next event (n when none comes in n) */
static uint32_t arp_until(uint32_t n)
{
    float t = n;
    if (!arp.mode)
        return n;
    if (arp.to_next < t)
        t = arp.to_next;
    if (arp.to_off > 0.0f && arp.to_off < t)
        t = arp.to_off;
    return t < 1.0f ? 1u : (uint32_t)(t + 0.999f) < n ? (uint32_t)(t + 0.999f) : n;
}
static void arp_advance(uint32_t k)
{
    if (!arp.mode)
        return;
    arp.to_next -= (float)k;
    if (arp.to_off > 0.0f) {
        arp.to_off -= (float)k;
        if (arp.to_off <= 0.0f)
            arp_stop_note();
    }
    if (arp.to_next <= 0.0f)
        arp_fire();
}

/* ------------------------------------------------------- sequencer sink --- */
/* probability: each part's (and drum track's) chance on the step playing now, set by its T_PROB lane
 * before the step fires (motion_step runs first); 100 = always */
static uint8_t prob[NPARTS][NDRUM];
static uint32_t prob_rng = 0x2545F491u;
static int prob_skip(int part, int v)                 /* ISR: 1 = this hit does not play */
{
    uint32_t p = prob[part][v];
    if (p > 100u && p < PROB_COND + PROB_NCOND) {      /* A:B: the A-th of every B passes (seq_track_t.bars) */
        int a, b;
        prob_cond((int)p - PROB_COND, &a, &b);
        return (int)(seq.t[part].bars % (uint32_t)b) != a - 1;
    }
    if (p >= 100u)
        return 0;
    prob_rng ^= prob_rng << 13;
    prob_rng ^= prob_rng >> 17;
    prob_rng ^= prob_rng << 5;
    return prob_rng % 100u >= p;
}
static void s_drum(void *x, int kit, int v, float vel);

/* ------------------------------------------- AMEN-1 1.7: step velocity and nudge --- */
/* A step's byte (the UI's, saved in pattern places): bits 0-3 its velocity (0: as it was, 1..15: n/16 of that),
 * bits 4-7 its nudge, -7..7 sixteenths of a step (negative: early). The drums' [NKIT][NDRUM][NSTEPS], the synth
 * layers' [SYN_NPART][NSTEPS] (a step's notes alike). A late one waits in nq; an early one is put there when the
 * step before fires, and its step then leaves it out. */
static const uint8_t *volatile stx_drum, *volatile stx_syn;
void engine_stepx(const uint8_t *drum, const uint8_t *syn)
{
    stx_drum = drum;
    stx_syn = syn;
}
static float stx_vel(uint32_t x) { return (x & 15u) ? (float)(x & 15u) / 16.0f : 1.0f; }
static int stx_nudge(uint32_t x) { int n = (int)(x >> 4 & 15u); return n >= 8 ? n - 16 : n; }
static uint32_t drum_x(int k, int v, int p)
{
    const uint8_t *d = stx_drum;
    return d && (unsigned)k < NKIT && (unsigned)v < NDRUM && (unsigned)p < NSTEPS ? d[(k * NDRUM + v) * NSTEPS + p] : 0u;
}
static uint32_t syn_x(int L, int p)
{
    const uint8_t *d = stx_syn;
    return d && (unsigned)L < SYN_NPART && (unsigned)p < NSTEPS ? d[L * NSTEPS + p] : 0u;
}
#define NQ 48
static struct {
    uint32_t left;                        /* samples to go */
    uint8_t type, a, b, c;                /* 0: a drum hit (kit, voice, velocity * 255); 1: a synth step's notes (layer,
                                           * step, steps more they sound: 1 when early) */
} nq[NQ] X0X_POOL;
static uint8_t nq_n;
static uint32_t drum_pre_now[NKIT], drum_pre_next[NKIT];   /* bit v: its hit on this / the next step played early */
static int8_t syn_pre[SYN_NPART];                          /* step + 1 whose notes were played early */
volatile uint32_t eng_nudged;                              /* hits and steps played off the grid (the tests) */
static uint32_t nudge_samples(int n)                       /* n sixteenths of a step; early: from the step before */
{
    uint32_t st = seq_step_q8(&seq, RATE_16) >> 8;
    return (uint32_t)(n < 0 ? 16 + n : n) * st / 16u;
}
static void nq_put(uint32_t left, int type, int a, int b, int c)
{
    if (nq_n >= NQ)
        return;
    nq[nq_n].left = left ? left : 1u;
    nq[nq_n].type = (uint8_t)type;
    nq[nq_n].a = (uint8_t)a;
    nq[nq_n].b = (uint8_t)b;
    nq[nq_n].c = (uint8_t)c;
    nq_n++;
}
static void nq_clear(void)
{
    int k;
    nq_n = 0;
    for (k = 0; k < NKIT; k++)
        drum_pre_now[k] = drum_pre_next[k] = 0;
    for (k = 0; k < SYN_NPART; k++)
        syn_pre[k] = 0;
}
static uint32_t nq_until(uint32_t n)
{
    uint32_t i;
    for (i = 0; i < nq_n; i++)
        if (nq[i].left < n)
            n = nq[i].left;
    return n ? n : 1u;
}
static void trk_on(int L, int p, int extra);
static void nq_advance(uint32_t k)
{
    uint32_t i = 0;
    while (i < nq_n) {
        if (nq[i].left > k) {
            nq[i++].left -= k;
            continue;
        }
        {
            uint8_t ty = nq[i].type, a = nq[i].a, b = nq[i].b, c = nq[i].c;
            nq[i] = nq[--nq_n];                          /* (out first: what it fires may put more in) */
            eng_nudged++;
            if (ty == 0) {
                if (!prob_skip(a, b))
                    s_drum(0, a, b, (float)c / 255.0f);
            } else
                trk_on(a, b, c);
        }
    }
}
/* a drum track's step: its early hits for the step after go in now */
static void drum_pre_step(int k, int p)
{
    const dpart_t *d;
    int q, v;
    drum_pre_now[k] = drum_pre_next[k];
    drum_pre_next[k] = 0;
    if (!stx_drum || !seq.pat)
        return;
    q = seq_next_step(&seq, TRK_DRUM + k, p);
    if (q < 0 || q >= NSTEPS)
        return;
    d = &seq.pat[seq.ppat[TRK_DRUM + k]].drum[k];
    for (v = 0; v < NDRUM; v++) {
        uint32_t x = drum_x(k, v, q);
        if (stx_nudge(x) >= 0 || !(d->hit[v][q >> 5] >> (q & 31) & 1u) || ((seq.mute | seq.vmute) & (1u << (k * NDRUM + v))))
            continue;
        nq_put(nudge_samples(stx_nudge(x)), 0, k, v, (int)(fm_minf((float)seq.accent_q7 / 127.0f * stx_vel(x), 1.0f) * 255.0f));
        drum_pre_next[k] |= 1u << v;
    }
}

volatile uint8_t eng_rec_skip[NKIT][NDRUM];
static int s_drum_seq(void *x, int kit, int v, float vel)
{
    uint32_t sx;
    int nu;
    if ((unsigned)kit < NKIT && (unsigned)v < NDRUM && eng_rec_skip[kit][v]) {
        eng_rec_skip[kit][v] = 0;        /* recorded a moment early: the live hit was this step's */
        return 0;
    }
    if ((unsigned)kit < NKIT && (unsigned)v < NDRUM && (drum_pre_now[kit] >> v & 1u)) {
        drum_pre_now[kit] &= ~(1u << v); /* nudged early: it played already */
        return 0;
    }
    if (prob_skip(kit, v))
        return 0;
    sx = drum_x(kit, v, eng_step[TRK_DRUM + kit]);
    vel *= stx_vel(sx);
    nu = stx_nudge(sx);
    if (nu > 0) {                        /* late: it waits */
        nq_put(nudge_samples(nu), 0, kit, v, (int)(fm_minf(vel, 1.0f) * 255.0f));
        return 1;
    }
    s_drum(x, kit, v, vel);
    return 1;
}
static void s_drum(void *x, int kit, int v, float vel)
{
    (void)x;
    if (v == 0)                          /* BD (both kits' track 1): the master's PUMP key */
        master_key(&mst, kit, vel);
    if ((unsigned)kit < NKIT && (unsigned)v < NDRUM)   /* MIX's drum pages: the track's meter jumps */
        eng_hit[kit][v] = (uint8_t)(vel >= 1.0f ? 255 : (int)(vel * 255.0f));
    if (kit == 0)
        drum909_trigger(&d909, v, vel);
    else                                 /* the 808's unaccented hit sits at D8_VEL_NORMAL, not at our 909 level */
        drum808_trigger(&d808, v, vel >= 0.999f ? 1.0f : vel * (D8_VEL_NORMAL / (88.0f / 127.0f)));
}
static void s_bon(void *x, int p, int note, int acc, int sl)
{
    (void)x;
    if (prob_skip(PART_303A + p, 0))                  /* skipped: a rest */
        bass303_note_off(&b303[p]);
    else
        bass303_note_on(&b303[p], note, acc, sl);
}
static void s_boff(void *x, int p) { (void)x; bass303_note_off(&b303[p]); }
static uint8_t brk_applied[BRK_NSET];  /* the pattern settings the break was last given */
static void s_brk(void *x, int s16, int bar, float spb, int en)
{
    const brkpart_t *bp = &seq.pat[seq.ppat[TRK_BRK]].brk;
    int i;
    if (en && prob_skip(PART_BRK, 0))
        en = 0;
    (void)x;
    if (brk_hold)
        return;
    breaks_set_quiet(&brk, bp->steps == 0 || (seq.mute & (1u << MUTE_BRK)));   /* unheard: stop decoding */
    for (i = 0; i < BRK_NSET; i++)       /* follow the playing pattern's settings (12 compares) */
        if (bp->set[i] != brk_applied[i]) {
            brk_applied[i] = bp->set[i];
            breaks_set(&brk, i, bp->set[i]);
        }
    breaks_pin(&brk, (int)bp->slice[s16 & 15] - 1);   /* the step's own slice, if it has one */
    breaks_step(&brk, s16, bar, spb, en);
}
static void s_brkstop(void *x) { (void)x; breaks_stop(&brk); }
static void s_midi(void *x, uint8_t st, uint8_t d1, uint8_t d2)
{
    uint32_t cin = st >= 0xF0 ? 0x0Fu : (uint32_t)(st >> 4);
    (void)x;
    plat_midi_out(cin | ((uint32_t)st << 8) | ((uint32_t)d1 << 16) | ((uint32_t)d2 << 24));
}
/* ------------------------------------------------------- the synth's notes --- */
static const synpart_t *volatile trk_parts[SYN_NPART];
static struct {
    uint8_t n;
    uint8_t note[8], left[8];             /* sounding: steps still to go */
    int8_t skip;                          /* step + 1 whose notes in skip_m are not played once (0: none) */
    uint8_t skip_m;
} snts[SYN_NPART] X0X_POOL;
volatile uint32_t eng_trk_notes;
void engine_synpart(int layer, const synpart_t *p)
{
    if (layer >= 0 && layer < SYN_NPART)
        trk_parts[layer] = p;
}
void engine_syn_skip(int layer, int step, uint32_t mask)
{
    if (layer < 0 || layer >= SYN_NPART)
        return;
    snts[layer].skip_m = (uint8_t)mask;
    snts[layer].skip = (int8_t)(step + 1);
}
/* a key of a layer's track, as the keys would press it: the 303 for an ACID layer, the arp when it is on
 * and the layer is the one played live (the arp is the keys'), else the layer's part */
static void trk_key_v(int L, int note, int on, int vel);
static void trk_key(int L, int note, int on) { trk_key_v(L, note, on, 100); }
static void trk_key_v(int L, int note, int on, int vel)
{
    if (syn_acid >> L & 1u) {
        if (on)
            bass303_note_on(&b303[0], note, 0, 0);
        else
            bass303_note_off(&b303[0]);
    } else if (arp.mode && L == syn_live)
        arp_cmd((on ? SY_ARPADD : SY_ARPDEL) | (uint32_t)L << 4, (uint32_t)note, 0);
    else if (on)
        synth_note_on(L, note, vel);
    else
        synth_note_off(L, note);
}
static void trk_all_off(void)
{
    int L;
    for (L = 0; L < SYN_NPART; L++)
        while (snts[L].n)
            trk_key(L, snts[L].note[--snts[L].n], 0);
}
#define snt (snts[L])
/* a layer's step's notes struck (its velocity), each to sound its length (+ extra steps: 1 when played early,
 * before the step's boundary counts one off) */
static void trk_on(int L, int p, int extra)
{
    const synpart_t *sp = (unsigned)L < SYN_NPART ? trk_parts[L] : 0;
    int i, j, vel;
    if (!sp || sp->magic != SYNP_MAGIC || p < 0 || p >= NSTEPS || !seq.playing)
        return;
    vel = (int)(100.0f * stx_vel(syn_x(L, p)) + 0.5f);
    for (j = 0; j < SYNP_N; j++) {
        int n = sp->note[p][j], l = sp->len[p][j];
        if (!n || (snt.skip == p + 1 && (snt.skip_m >> j & 1u)))
            continue;
        for (i = 0; i < snt.n && snt.note[i] != n; i++)
            ;
        if (i == snt.n) {
            if (snt.n >= 8)
                continue;
            snt.n++;
        } else
            trk_key(L, n, 0);                         /* sounding still: struck again */
        snt.note[i] = (uint8_t)n;
        snt.left[i] = (uint8_t)((l < 1 ? 1 : l) + extra);
        trk_key_v(L, n, 1, vel < 1 ? 1 : vel);
        eng_trk_notes++;
    }
}
static int synp_has(const synpart_t *sp, int p)
{
    int j;
    if (!sp || sp->magic != SYNP_MAGIC || p < 0 || p >= NSTEPS)
        return 0;
    for (j = 0; j < SYNP_N; j++)
        if (sp->note[p][j])
            return 1;
    return 0;
}
static void trk_step_layer(int L, int p)
{
    int i, q, nu;
    for (i = 0; i < snt.n;)                           /* the notes whose time is up */
        if (!--snt.left[i]) {
            trk_key(L, snt.note[i], 0);
            snt.n--;
            snt.note[i] = snt.note[snt.n];
            snt.left[i] = snt.left[snt.n];
        } else
            i++;
    if (p < 0 || p >= NSTEPS)
        return;
    nu = stx_nudge(syn_x(L, p));
    if (syn_pre[L] == p + 1)                          /* nudged early: they play already */
        syn_pre[L] = 0;
    else if (nu > 0 && synp_has(trk_parts[L], p))      /* late: they wait */
        nq_put(nudge_samples(nu), 1, L, p, 0);
    else
        trk_on(L, p, 0);
    if (snt.skip == p + 1)
        snt.skip = 0;
    q = seq_next_step(&seq, TRK_DRUM, p);             /* the step after, early */
    nu = stx_nudge(syn_x(L, q));
    if (nu < 0 && synp_has(trk_parts[L], q)) {
        nq_put(nudge_samples(nu), 1, L, q, 1);
        syn_pre[L] = (int8_t)(q + 1);
    }
}
#undef snt
static void trk_step(int p)
{
    int L;
    for (L = 0; L < SYN_NPART; L++)
        trk_step_layer(L, p);
}

static void s_step(void *x, int t, int p)
{
    (void)x;
    eng_step[t] = (uint8_t)p;
    if (t >= TRK_DRUM && t < TRK_DRUM + NKIT)
        drum_pre_step(t - TRK_DRUM, p);
    if (t == TRK_DRUM)
        trk_step(p);
    if (t == TRK_DRUM && arp.mode && (p & 3) == 0 && !arp.just)   /* a beat of the drums: the arp's grid again */
        arp_fire();
    if (mot_on)
        motion_step(&mot, t, seq.ppat[t], p, seq_next_step(&seq, t, p), seq_part_len(&seq, t));
}

/* --------------------------------------------------------------- motion --- */
static int mot_base(void *x, int t, int v, int i)
{
    (void)x;
    if (t >= NTARGETS)
        return 100;                                   /* T_PROB: always */
    return mot_base_snd ? mot_base_snd->v[t][v][i] : 0;
}
static void cc_motion(int t, int v, int i, int val);
static void mot_apply(void *x, int t, int v, int i, int val)
{
    (void)x;
    if (t == T_PROB) {
        if ((v >> 4) < NPARTS && (v & 15) < NDRUM)
            prob[v >> 4][v & 15] = (uint8_t)val;
    } else if (t < NTARGETS) {
        apply_param(t, v, i, val);
        cc_motion(t, v, i, val);                      /* CC OUT ALL: what the lane plays goes out too */
    }
}

int engine_motion_part(int t, int v)
{
    switch (t) {
    case T_909: return PART_909;
    case T_808: return PART_808;
    case T_303: return PART_303A + (v & 1);
    case T_BRK: return PART_BRK;
    case T_MIX: return v < NPARTS ? v : PART_909;
    case T_PROB: return (v >> 4) < NPARTS ? v >> 4 : PART_909;
    default: return PART_909;                     /* FX, master: the bar */
    }
}
int engine_motion_value(int k) { return motion_value(&mot, k); }
void engine_motion_rec(int k) { motion_req_rec(&mot, k); }
void engine_motion_hold(int k) { motion_req_hold(&mot, k); }
static const seq_sink_t SINK = {s_drum_seq, s_bon, s_boff, s_brk, s_brkstop, s_midi, s_step, 0};

/* ------------------------------------------------------------- MIDI CC --- */
/* The fixed CC map (engine.h). A part's CCs on its own channel, the mixer's, the FX's and the master's on
 * MIX MIDI CH. In: the ISR passes each CC to the main loop through a ring (ui.c midicc.c sets it as its
 * knob). Out: the main loop sends what is changed by hand, the ISR what the lanes play (ALL), notes first. */
static const uint8_t BASS_CC[BASS303_NPARAMS] = {16, 17, 18, 19, 20, 21, 24, 25, 22, 26, 23, 27};
/* each drum voice's Level, Tune and Decay pots (255: none); tests/host/midicc_test.c checks them by name */
#define NO_POT 255u
static const uint8_t DRUM_POT[NKIT][NDRUM][3] = {
    {{3, 0, 2}, {4, 0, 3}, {2, 0, 1}, {2, 0, 1}, {2, 0, 1}, {0, 1, NO_POT}, {0, 1, 2}, {1, 2, 0}, {1, 2, 0},
     {1, 0, 2}, {1, 0, 2}},
    {{0, 3, 2}, {0, 3, 4}, {0, 1, 2}, {0, 1, 2}, {0, 1, 2}, {0, 1, 2}, {0, 1, 2}, {0, 1, 2}, {0, 2, 1},
     {0, 2, 1}, {0, 1, 2}}};
static const uint8_t DRUM_CC0[3] = {102, 20, 70};       /* voice 1's Level, Tune, Decay; voice k: + k */
static const uint8_t KIT_ACCENT[NKIT] = {0, 1};         /* the kit's Accent pot */
static const uint8_t MIX_CC[MX_NPARAMS] = {7, 91, 93, 10, 85, 86, 87, 255, 255, 255, 255, 255, 255, 255, 255, 255};   /* a part's level, sends, pan;
                                                                      * AMEN-1: its filter, reso, drive (CCs GM leaves free); 1.9's EQ, DUSTY, COMP: none (255) */
#define MIX_LEVEL_CC 102                                /* MIX MIDI CH: the parts' levels, 102-106 */
static const struct { uint8_t cc, t, v, i; } MIXCH_MAP[] = {   /* MIX MIDI CH; the aliases last */
    {16, T_FX, 0, FX_DRIVE},       {17, T_MST, 0, MST_COMP1},    {18, T_MST, 0, MST_PUMP},
    {19, T_MST, 0, MST_DJF},       {71, T_MST, 0, MST_RESO},     {20, T_FX, 0, FX_RV_DECAY},
    {21, T_FX, 0, FX_RV_TONE},     {22, T_FX, 0, FX_DL_TIME},    {23, T_FX, 0, FX_DL_FDBK},
    {24, T_FX, 0, FX_DL_TONE},     {25, T_FX, 1, 0},             {74, T_MST, 0, MST_DJF}};
#define MIXCH_SENT 11                                   /* the entries before the aliases */
static volatile uint8_t cc_mode POOL, cc_mix POOL;      /* CC OUT; MIX MIDI CH 0-15 (SEQ_CH_OFF: none) */
void engine_cc_config(int mode, int mix_ch)
{
    cc_mode = (uint8_t)mode;
    cc_mix = (uint8_t)mix_ch;
}
int engine_cc_chan(int role) { return role < NPARTS ? seq.ch[role] : cc_mix; }

int engine_cc_param(int role, int cc, int *t, int *v, int *i)
{
    uint32_t k;
    int p = -1, kit;
    *v = 0;
    if (role < NPARTS)
        for (k = 0; k < MX_NPARAMS; k++)
            if (MIX_CC[k] == cc) {
                *t = T_MIX;
                *v = role;
                *i = (int)k;
                return 1;
            }
    switch (role) {
    case PART_909:
    case PART_808:
        kit = role == PART_808;
        *t = kit ? T_808 : T_909;
        if (cc == 12) {
            *v = NDRUM;
            *i = KIT_ACCENT[kit];
            return 1;
        }
        for (k = 0; k < 3; k++)
            if (cc >= DRUM_CC0[k] && cc < DRUM_CC0[k] + NDRUM && DRUM_POT[kit][cc - DRUM_CC0[k]][k] != NO_POT) {
                *v = cc - DRUM_CC0[k];
                *i = DRUM_POT[kit][*v][k];
                return 1;
            }
        return 0;
    case PART_303A:
    case PART_303B:
        *t = T_303;
        *v = role - PART_303A;
        p = cc == 74 ? BASS303_CUTOFF : cc == 71 ? BASS303_RESO : cc == 75 ? BASS303_DECAY : -1;   /* the aliases */
        for (k = 0; p < 0 && k < BASS303_NPARAMS; k++)
            if (BASS_CC[k] == cc)
                p = (int)k;
        *i = p;
        return p >= 0;
    case PART_BRK:
        *t = T_BRK;
        *i = cc == 16 || cc == 74 ? 2 : cc == 17 ? 0 : cc == 18 ? 1 : -1;   /* Filter, Level, Pitch */
        return *i >= 0;
    default:
        if (cc >= MIX_LEVEL_CC && cc < MIX_LEVEL_CC + NPARTS) {
            *t = T_MIX;
            *v = cc - MIX_LEVEL_CC;
            *i = MX_LEVEL;
            return 1;
        }
        for (k = 0; k < sizeof MIXCH_MAP / sizeof MIXCH_MAP[0]; k++)
            if (MIXCH_MAP[k].cc == cc) {
                *t = MIXCH_MAP[k].t;
                *v = MIXCH_MAP[k].v;
                *i = MIXCH_MAP[k].i;
                return 1;
            }
        return 0;
    }
}

int engine_cc_of(int t, int v, int i, int *role)
{
    uint32_t k;
    switch (t) {
    case T_MIX:
        *role = v;
        return v >= 0 && v < NPARTS && i >= 0 && i < MX_NPARAMS && MIX_CC[i] != 255 ? MIX_CC[i] : -1;
    case T_303:
        *role = PART_303A + (v & 1);
        return i >= 0 && i < BASS303_NPARAMS ? BASS_CC[i] : -1;
    case T_909:
    case T_808: {
        int kit = t == T_808;
        *role = kit;
        if (v == NDRUM)
            return i == KIT_ACCENT[kit] ? 12 : -1;
        if (v < 0 || v >= NDRUM)
            return -1;
        for (k = 0; k < 3; k++)
            if (DRUM_POT[kit][v][k] == i)
                return DRUM_CC0[k] + v;
        return -1;
    }
    case T_BRK:
        *role = PART_BRK;
        return i == 0 ? 17 : i == 1 ? 18 : i == 2 ? 16 : -1;
    default:
        *role = NPARTS;
        for (k = 0; k < MIXCH_SENT; k++)
            if (MIXCH_MAP[k].t == t && MIXCH_MAP[k].v == v && MIXCH_MAP[k].i == i)
                return MIXCH_MAP[k].cc;
        return -1;
    }
}

static int cc_scaled(int t, int v, int i, int val)       /* a pot's value as 0..127 */
{
    const x0x_param_t *d = engine_param(t, v, i);
    int max = d && d->max ? d->max : 127;
    return (val * 127 + max / 2) / max;
}
static void cc_put(int ch, int cc, int val, int isr)
{
    uint32_t pkt = 0x0Bu | (uint32_t)(0xB0 | ch) << 8 | (uint32_t)cc << 16 | (uint32_t)val << 24;
    if (isr)
        plat_midi_out(pkt);
    else
        plat_midi_out_main(pkt);
}
/* a parameter's CC out, on its part's channel or MIX MIDI CH (a part's level also on MIX MIDI CH's 102-106):
 * the packets sent, 0 none */
static int cc_out(int t, int v, int i, int val, uint32_t *key, int isr)
{
    int role, cc = engine_cc_of(t, v, i, &role), ch, x, n = 0;
    if (cc < 0)
        return 0;
    x = cc_scaled(t, v, i, val);
    x = x < 0 ? 0 : x > 127 ? 127 : x;
    ch = engine_cc_chan(role);
    if (ch < 16) {
        cc_put(ch, cc, x, isr);
        *key = (uint32_t)ch << 16 | (uint32_t)cc << 8 | (uint32_t)x;
        n++;
    }
    if (t == T_MIX && i == MX_LEVEL && cc_mix < 16) {
        cc_put(cc_mix, MIX_LEVEL_CC + v, x, isr);
        if (!n)
            *key = (uint32_t)cc_mix << 16 | (uint32_t)(MIX_LEVEL_CC + v) << 8 | (uint32_t)x;
        n++;
    }
    return n;
}
#define CC_ROOM 16                                      /* the out queue keeps this much for the notes */
int engine_cc_send(int t, int v, int i, int val)
{
    uint32_t key;
    if (cc_mode == CC_OUT_OFF || plat_midi_out_room() < CC_ROOM + 2)
        return 0;
    return cc_out(t, v, i, val, &key, 0);
}

/* ALL: the lanes' CCs, at most CC_LANES_BLOCK a block and only with room for the notes left; the last
 * CC_ECHO_N sent, so a DAW sending them back is not taken for a hand on the knob */
#define CC_LANES_BLOCK 4
#define CC_ECHO_N 16u
static uint8_t cc_lanes_sent POOL;
static volatile uint32_t cc_echo[CC_ECHO_N] POOL;
static uint8_t cc_echo_w POOL;
static void cc_motion(int t, int v, int i, int val)    /* ISR */
{
    uint32_t key = 0;
    int n;
    if (cc_mode != CC_OUT_ALL || cc_lanes_sent + (t == T_MIX && i == MX_LEVEL ? 2 : 1) > CC_LANES_BLOCK ||
        plat_midi_out_room() < CC_ROOM + 2)
        return;                                         /* (a level goes out twice: its part's 7 and 102-106) */
    n = cc_out(t, v, i, val, &key, 1);
    if (n) {
        cc_lanes_sent = (uint8_t)(cc_lanes_sent + n);
        cc_echo[cc_echo_w++ % CC_ECHO_N] = key | 1u << 24;
    }
}
int engine_cc_echo(uint32_t pkt)
{
    uint32_t key = (pkt >> 8 & 15u) << 16 | (pkt >> 16 & 0x7Fu) << 8 | (pkt >> 24 & 0x7Fu) | 1u << 24, k;
    if (cc_mode != CC_OUT_ALL)
        return 0;
    for (k = 0; k < CC_ECHO_N; k++)
        if (cc_echo[k] == key)
            return 1;
    return 0;
}

/* the CCs that came in, for the main loop (raw USB-MIDI packets); full, the newest is dropped */
#define CC_INQ 32u
static volatile uint32_t cc_inq[CC_INQ] POOL;
static volatile uint8_t cc_in_w POOL, cc_in_r POOL;
static void cc_in_put(uint32_t pkt)
{
    uint8_t w = cc_in_w;
    if ((uint8_t)(w - cc_in_r) >= CC_INQ)
        return;
    cc_inq[w % CC_INQ] = pkt;
    __asm__ volatile("" ::: "memory");
    cc_in_w = (uint8_t)(w + 1u);
}
int engine_cc_take(uint32_t *pkt)
{
    uint8_t r = cc_in_r;
    if (r == cc_in_w)
        return 0;
    *pkt = cc_inq[r % CC_INQ];
    __asm__ volatile("" ::: "memory");
    cc_in_r = (uint8_t)(r + 1u);
    return 1;
}

/* ---------------------------------------------------------------- MIDI in --- */
static uint8_t bass_held[NBASS];       /* note held from MIDI, for legato = slide */
static uint8_t brk_held POOL;          /* the break's slices held from MIDI (bit: key) */

static void midi_in(uint32_t pkt)
{
    uint8_t st = (uint8_t)(pkt >> 8), d1 = (uint8_t)(pkt >> 16) & 0x7F, d2 = (uint8_t)(pkt >> 24) & 0x7F;
    uint8_t ch = st & 0x0F, ty = st & 0xF0;
    int k, v;
    switch (st) {
    case 0xF8: seq_ext_clock(&seq); return;
    case 0xFA: seq_start(&seq); return;
    case 0xFB: seq_continue(&seq); return;
    case 0xFC: seq_stop(&seq); return;
    default: break;
    }
    if (ty == 0xB0) {
        if (d1 == 120 || d1 == 123) {                   /* all sound / notes off: the part's MIDI-held notes */
            for (k = 0; k < NBASS; k++)
                if (seq.ch[TRK_BASS0 + k] == ch && bass_held[k]) {
                    bass303_note_off(&b303[k]);
                    bass_held[k] = 0;
                }
            if (seq.ch[TRK_BRK] == ch) {
                for (k = 0; k < 8; k++)
                    if (brk_held >> k & 1u)
                        breaks_live(&brk, k, 0);
                brk_held = 0;
            }
        } else
            cc_in_put(pkt);                             /* the main loop's (ui.c midicc.c) */
        return;
    }
    if (ty == 0x90 && d2 == 0)
        ty = 0x80;
    for (k = 0; k < NKIT; k++)                          /* each part on its own channel (GLO): the drum */
        if (seq.ch[k] == ch && ty == 0x90) {             /* machines on GM drum notes */
            static const uint8_t GM[NDRUM] = {36, 38, 41, 45, 50, 37, 39, 42, 46, 49, 51};
            static const uint8_t GM8[NDRUM] = {36, 38, 41, 45, 50, 37, 39, 56, 49, 46, 42};
            for (v = 0; v < NDRUM; v++)
                if ((k ? GM8 : GM)[v] == d1)
                    s_drum(0, k, v, (float)d2 / 127.0f);
        }
    if (syn_poly && seq.ch[PART_303A] == ch) {         /* AMEN-1: SYNTH MIDI CH plays the synth's flavor */
        if (ty == 0x90)
            synth_note_on(syn_live, d1, d2);
        else if (ty == 0x80)
            synth_note_off(syn_live, d1);
        return;
    }
    for (k = 0; k < NBASS; k++)                         /* the 303s: overlapping notes slide */
        if (seq.ch[TRK_BASS0 + k] == ch) {
            if (ty == 0x90) {
                bass303_note_on(&b303[k], d1, d2 >= 100, bass_held[k] != 0);
                bass_held[k] = d1;
            } else if (ty == 0x80 && bass_held[k] == d1) {
                bass303_note_off(&b303[k]);
                bass_held[k] = 0;
            }
        }
    if (seq.ch[TRK_BRK] == ch && (ty == 0x90 || ty == 0x80) && d1 >= 36 && d1 <= 43) {   /* the break's slices */
        breaks_live(&brk, d1 - 36, ty == 0x90);
        brk_held = (uint8_t)(ty == 0x90 ? brk_held | 1u << (d1 - 36) : brk_held & ~(1u << (d1 - 36)));
    }
}

/* ---------------------------------------------------------------- render --- */
static void drain(void)
{
    uint32_t r = cq_r, pkt;
    int guard = 64;
    while (r != cq_w) {
        uint32_t c = cq[r % CQ], type = c >> 28, a = (c >> 20) & 0xFFu, b = (c >> 12) & 0xFFu, v = c & 0xFFFu;
        r++;
        if (type < 8u)
            apply_param((int)type, (int)a, (int)b, (int)v);
        else if (type == C_DRUM)
            s_drum(0, (int)a, (int)b, (float)v / 4095.0f);
        else if (type == C_BON && a < NBASS)
            bass303_note_on(&b303[a], (int)b, (int)(v & 1u), (int)((v >> 1) & 1u));
        else if (type == C_BOFF && a < NBASS)
            bass303_note_off(&b303[a]);
        else if (type == C_BRK && !brk_hold)
            breaks_live(&brk, (int)a, (int)b);
        else if (type == C_PERF)
            perf_key(&perf, (int)a, (int)b);
        else if (type == C_SYN) {
            uint32_t w = a & 15u;
            int L = (int)(a >> 4);
            if (L >= SYN_NPART)
                L = 0;
            if (w >= SY_ARP)
                arp_cmd(a, b, v);
            else if (w == SY_ON)
                synth_note_on(L, (int)b, (int)v);
            else if (w == SY_OFF)
                synth_note_off(L, (int)b);
            else if (w == SY_SET)
                synth_set(L, (int)b, (int)v - 2048);
            else if (w == SY_ENG)
                synth_engine(L, (int)b);
            else {
                synth_all_off(L);
                arp_cmd(SY_ARPCLR | (uint32_t)L << 4, 0, 0);
            }
        }
    }
    cq_r = r;
    while (guard-- && plat_midi_in(&pkt))
        midi_in(pkt);
}

static float part_peak[NPARTS];
__attribute__((noinline)) static void meter(int p, const float *x, float g, uint32_t n)
{
    uint32_t i;
    float pk = part_peak[p];
    for (i = 0; i < n; i++) {
        float a = fm_fabsf(x[i]) * g;
        if (a > pk)
            pk = a;
    }
    part_peak[p] = pk;
    if (p == eng_pscope_part) {                         /* the part on the screen: every fourth sample (a bass's cycle fits) */
        uint32_t w = eng_scope_w;                       /* (in the master's scope, which then waits) */
        for (i = 0; i < n; i += 4u) {
            float v = x[i] * g;
            v = v > 1.9f ? 1.9f : v < -1.9f ? -1.9f : v;
            eng_scope[w++ & (SCOPE_N - 1u)] = (int16_t)(v * 16383.5f);
        }
        eng_scope_w = w;
    }
}

/* dry into L and R by the part's pan; the sends stay mono (the reverb and delay make the width) */
/* a mix gain that glides to its target (one pole, ~10 ms) instead of stepping each block, which
 * zippered on quick turns of LEVEL, PAN or a send. cur < 0: never used, takes the target at once
 * (no fade-in at boot); settled, cur IS the target, so the product is the unsmoothed one exactly */
typedef struct { float cur, tgt; } glide_t;
#define GLIDE_A 0.0022651f                                /* 1 - exp(-1 / (10 ms * 44.1 kHz)) */
static void glide_set(glide_t *g, float t)
{
    g->tgt = t;
    if (g->cur < 0.0f)
        g->cur = t;
}
__attribute__((noinline)) static void add_glide(float *dst, const float *src, glide_t *g, uint32_t n)
{
    uint32_t i;
    float c = g->cur, t = g->tgt;
    if (c == t) {
        if (c != 0.0f)
            for (i = 0; i < n; i++)
                dst[i] += src[i] * c;
        return;
    }
    for (i = 0; i < n; i++) {
        c += (t - c) * GLIDE_A;
        dst[i] += src[i] * c;
    }
    if (fm_fabsf(t - c) < 1e-5f)
        c = t;
    g->cur = c;
}
/* each part's gains: dry left and right, its reverb and delay sends, and (drums) the voices' own sends */
enum { GL_L, GL_R, GL_REV, GL_DLY, GL_VREV, GL_VDLY, GL_N };
static glide_t mix_glide[NPARTS][GL_N] = {
    {{-1, 0}, {-1, 0}, {-1, 0}, {-1, 0}, {-1, 0}, {-1, 0}}, {{-1, 0}, {-1, 0}, {-1, 0}, {-1, 0}, {-1, 0}, {-1, 0}},
    {{-1, 0}, {-1, 0}, {-1, 0}, {-1, 0}, {-1, 0}, {-1, 0}}, {{-1, 0}, {-1, 0}, {-1, 0}, {-1, 0}, {-1, 0}, {-1, 0}},
    {{-1, 0}, {-1, 0}, {-1, 0}, {-1, 0}, {-1, 0}, {-1, 0}}};
static void mix_targets(int p, float g)                     /* g: the part level */
{
    glide_set(&mix_glide[p][GL_L], g * mix_pl[p]);
    glide_set(&mix_glide[p][GL_R], g * mix_pr[p]);
    glide_set(&mix_glide[p][GL_REV], g * mix_rev[p]);
    glide_set(&mix_glide[p][GL_DLY], g * mix_dly[p]);
    glide_set(&mix_glide[p][GL_VREV], g);
    glide_set(&mix_glide[p][GL_VDLY], g);
}

#if X0X_DEBUG
/* development: what one block cost, for the worst-block record (main_fm1.c render_block) */
volatile uint32_t eng_dbg_wait, eng_dbg_nsub;  /* 24 MHz ticks waiting for core 1, stretches */
#endif

/* the mix of one stretch between two events: dry left and right, the reverb and delay sends;
 * t0..tr the 808's scratch, kbuf the break's, mono the 909's kit send */
static float dry_l[256], dry_r[256], rev[256], dly[256], t0[256], t1[256], t2[256], tr[256], kbuf[256], mono[256];

/* a glide applied in place to a buffer that started at zero: buf * c is 0 + buf * c exactly, so this
 * is add_glide(zeros, buf) to the bit (the same steps of c) */
__attribute__((noinline)) static void scale_glide(float *buf, glide_t *g, uint32_t n)
{
    uint32_t i;
    float c = g->cur, t = g->tgt;
    if (c == t) {
        for (i = 0; i < n; i++)
            buf[i] *= c;
        return;
    }
    for (i = 0; i < n; i++) {
        c += (t - c) * GLIDE_A;
        buf[i] *= c;
    }
    if (fm_fabsf(t - c) < 1e-5f)
        c = t;
    g->cur = c;
}

/* the second core's job (or the first's, after its own part, with one core): the 808 into t0..tr
 * and the break into kbuf; arg bit 8: not timed (the cycle counter is the first core's). Nothing
 * here is mixed: the first core does that afterwards, in one core's order */
static int brk_silent_now = 1;
/* 1.7: the synth's tracks, each into its own mixer part: BASS with the 303 A (ACID is a bass too), CHORDS the
 * break's old slot, LEAD the second 303's (unused in AMEN-1) */
static float syn_bass[256] POOL, syn_lead[256] POOL;
static int syn_mask;
/* 1.7: the MIXER's track mutes (a bit per part); a muted part glides to silence */
static volatile uint8_t part_mute;
void engine_part_mute(uint32_t mask) { part_mute = (uint8_t)mask; }
static float plevel(int p) { return part_mute >> p & 1u ? 0.0f : mix_level[p]; }
/* the 303 under the synth's BASS track's level: its old -5 dB part level (74) against the synth's 120 */
#define ACID_TRIM 0.38f
static uint8_t d808_was_active;
static void core2_job(uint32_t arg)
{
    uint32_t n = arg & 0xFFu ? arg & 0xFFu : 256u, i, timed = !(arg & 0x100u), pt = timed ? plat_cycles() : 0;
    d808_was_active = (uint8_t)drum808_active(&d808);
    if (d808_was_active) {                                /* silent, it does nothing (and is not mixed) */
        for (i = 0; i < n; i++)
            t0[i] = t1[i] = t2[i] = tr[i] = 0.0f;
        drum808_render_st(&d808, t0, tr, t1, t2, (int)n);
    } else
        drum808_pan_settle(&d808);
    if (timed) {
        PROF_ADD(PR_808, pt);
        pt = plat_cycles();
    }
    /* AMEN-1: the SYNTH part plays here, in the retired break player's place (and its mix slot) */
    {
        float *const o[SYN_NPART] = {syn_bass, kbuf, syn_lead};
        static float beats;                           /* 1.9: the beat clock for a synced LFO: from the play's start */
        static uint8_t was_playing;
        float bps = seq_tempo_steady(&seq) / 60.0f;
        if (seq.playing && !was_playing)
            beats = 0.0f;
        was_playing = seq.playing;
        synth_beats = beats;
        synth_bps = bps;
        beats += (float)n * bps * (1.0f / 44100.0f);
        if (beats >= 96.0f)                           /* (24 bars: every length's cycles fit it) */
            beats -= 96.0f;
        syn_mask = synth_render(o, (int)n);
        brk_silent_now = !(syn_mask & 2);
    }
    if (timed)
        PROF_ADD(PR_BRK, pt);
}

/* a drum machine's mix, from its render (L, R, voice sends; mono, its kit send) */
__attribute__((noinline)) static void kit_sends(int b, const float *m, uint32_t n)
{
    add_glide(rev, m, &mix_glide[b][GL_REV], n);
    add_glide(dly, m, &mix_glide[b][GL_DLY], n);
    meter(b, m, mix_level[b], n);
}

/* one stretch: the 909 (into the mix, in place) and the 303s here while the second core renders the
 * 808 and the break; then those are mixed in, in the order one core always used (909, 808, 303 A,
 * 303 B, break): the same sums either way */
static float pump_g[256] POOL;
/* 1.8.4: PERFORM's DRUMS (the synth tracks out) and DROP (the drums out): a gain each, ramped (~10 ms) */
static float ramp_to(float *g, float tgt, uint32_t n, float *g0)
{
    float st = (float)n / 441.0f;
    *g0 = *g;
    *g = tgt > *g ? fm_minf(*g + st, tgt) : fm_maxf(*g - st, tgt);
    return *g;
}
static void gain_ramp(float *x, uint32_t n, float a, float b)
{
    uint32_t i;
    for (i = 0; i < n; i++)
        x[i] *= a + (b - a) * (float)(i + 1) / (float)n;
}
static void render_sub(float *out_l, float *out_r, uint32_t n)
{
    float *bb[NBASS] = {out_l, out_r};
    int idle[NBASS], b, pump_on;
    uint32_t arg = n & 0xFFu, i, pt;
    int on2 = plat_cpu2_run(core2_job, arg | 0x100u);
    for (i = 0; i < n; i++)
        dry_l[i] = dry_r[i] = rev[i] = dly[i] = 0.0f;
    {   /* the 909, straight into the mix: L, R and its voices' sends, then scaled in place */
        PROF_T(p9);
        if (!drum909_active(&d909)) {
            drum909_render(&d909, mono, mono, mono, (int)n);   /* writes nothing; advances the noise */
            drum909_pan_settle(&d909);                    /* silent: pans move at once, no glide */
        } else {
            drum909_render_st(&d909, dry_l, dry_r, rev, dly, (int)n);
            {   /* AMEN-1: its insert (the 909 is alone in the mix so far) */
                float *const ch[4] = {dry_l, dry_r, rev, dly};
                trk_process(PART_909, ch, 4, n);
            }
            mix_targets(PART_909, plevel(PART_909));
            for (i = 0; i < n; i++)                       /* the kit send: the whole machine, both sides */
                mono[i] = (dry_l[i] + dry_r[i]) * 0.5f;   /* (centred: L exactly) */
            scale_glide(dry_l, &mix_glide[PART_909][GL_L], n);   /* then the part's PAN over the kit */
            scale_glide(dry_r, &mix_glide[PART_909][GL_R], n);
            scale_glide(rev, &mix_glide[PART_909][GL_VREV], n);
            scale_glide(dly, &mix_glide[PART_909][GL_VDLY], n);
            kit_sends(PART_909, mono, n);
        }
        PROF_ADD(PR_909, p9);
    }
    for (b = 0; b < NBASS; b++) {
        PROF_T(pb);
        idle[b] = b303[b].idle;                           /* idle: the render writes zeros */
        bass303_render(&b303[b], bb[b], (int)n);
        PROF_ADD(2 + b, pb);
    }
    pt = plat_cycles();
#if X0X_DEBUG
    eng_dbg_nsub++;
    {
        uint32_t w0 = plat_ticks24();
        int failed = on2 && plat_cpu2_wait();
        eng_dbg_wait += plat_ticks24() - w0;
        if (failed)
            on2 = 0;
    }
    if (!on2)
#else
    if (!on2 || plat_cpu2_wait())
#endif
        core2_job(arg);                                   /* one core (or the second failed): here */
    else
        PROF_ADD(PR_808, pt);                             /* what the first core waited for the second */
    if (d808_was_active) {
        float *const ch[4] = {t0, tr, t1, t2};
        trk_process(PART_808, ch, 4, n);              /* AMEN-1: its insert */
        mix_targets(PART_808, plevel(PART_808));
        add_glide(dry_l, t0, &mix_glide[PART_808][GL_L], n);
        add_glide(dry_r, tr, &mix_glide[PART_808][GL_R], n);
        add_glide(rev, t1, &mix_glide[PART_808][GL_VREV], n);
        add_glide(dly, t2, &mix_glide[PART_808][GL_VDLY], n);
        for (i = 0; i < n; i++)
            t0[i] = (t0[i] + tr[i]) * 0.5f;
        kit_sends(PART_808, t0, n);
    }
    {   /* 1.8.4: PERFORM's DROP: the drums so far in the mix (dry and sends) */
        float g0, g1 = ramp_to(&perf_gd, perf.held[PF_DROP] ? 0.0f : 1.0f, n, &g0);
        if (g0 < 1.0f || g1 < 1.0f) {
            gain_ramp(dry_l, n, g0, g1);
            gain_ramp(dry_r, n, g0, g1);
            gain_ramp(rev, n, g0, g1);
            gain_ramp(dly, n, g0, g1);
        }
    }
    pump_on = master_pump_curve(&mst, pump_g, (int)n);   /* 1.8.4: PUMP ducks the synth tracks, not the kick */
    {   /* ... and PERFORM's DRUMS takes the synth tracks out: folded into the same gain */
        float g0, g1 = ramp_to(&perf_gs, perf.held[PF_DRUMS] ? 0.0f : 1.0f, n, &g0);
        if (g0 < 1.0f || g1 < 1.0f) {
            if (!pump_on)
                for (i = 0; i < n; i++)
                    pump_g[i] = 1.0f;
            pump_on = 1;
            gain_ramp(pump_g, n, g0, g1);
        }
    }
    for (b = 0; b < NBASS; b++) {
        int p = PART_303A + b, sp = b ? 4 : 1;
        if (!idle[b])
            for (i = 0; i < n; i++)
                bb[b][i] *= ACID_TRIM;
        if (syn_mask & sp) {                           /* 1.7: the synth's BASS (A) or LEAD (B) track */
            const float *s = b ? syn_lead : syn_bass;
            if (idle[b])
                for (i = 0; i < n; i++)
                    bb[b][i] = s[i];
            else
                for (i = 0; i < n; i++)
                    bb[b][i] += s[i];
            idle[b] = 0;
        }
        if (idle[b])
            continue;
        trk_process(p, &bb[b], 1, n);                  /* AMEN-1: its insert */
        if (pump_on)
            for (i = 0; i < n; i++)
                bb[b][i] *= pump_g[i];
        mix_targets(p, plevel(p));
        add_glide(dry_l, bb[b], &mix_glide[p][GL_L], n);
        add_glide(dry_r, bb[b], &mix_glide[p][GL_R], n);
        add_glide(rev, bb[b], &mix_glide[p][GL_REV], n);
        add_glide(dly, bb[b], &mix_glide[p][GL_DLY], n);
        meter(p, bb[b], mix_level[p], n);
    }
    if (!brk_silent_now) {
        float g = plevel(PART_BRK);
        {
            float *const ch[1] = {kbuf};
            trk_process(PART_BRK, ch, 1, n);          /* AMEN-1: its insert (the synth) */
        }
        if (pump_on)
            for (i = 0; i < n; i++)
                kbuf[i] *= pump_g[i];
        mix_targets(PART_BRK, g);
        add_glide(dry_l, kbuf, &mix_glide[PART_BRK][GL_L], n);
        add_glide(dry_r, kbuf, &mix_glide[PART_BRK][GL_R], n);
        add_glide(rev, kbuf, &mix_glide[PART_BRK][GL_REV], n);
        add_glide(dly, kbuf, &mix_glide[PART_BRK][GL_DLY], n);
        meter(PART_BRK, kbuf, g, n);
    }
    {
        PROF_T(pf);
        fxbus_process_st(&fx, dry_l, dry_r, rev, dly, out_l, out_r, (int)n);
        PROF_ADD(5, pf);
    }
}

void engine_render(int32_t *out_lr, uint32_t n)
{
    static float out_l[256], out_r[256];
    uint32_t done = 0, i;
    float vol = usb_full ? 1.0f : (float)plat_master() / 4096.0f;   /* (FULL: engine_volume) */
    int p;
    if (n > 256u)
        n = 256u;
    eng_prof_frames += n;
    cc_lanes_sent = 0;
    if (!seq.playing && (snts[0].n || snts[1].n || snts[2].n || snts[0].skip || snts[1].skip || snts[2].skip)) {
        trk_all_off();                                 /* stopped: the synth tracks' notes let go */
        snts[0].skip = snts[1].skip = snts[2].skip = 0;
    }
    if (!seq.playing)                                  /* stopped: nothing nudged is left to come */
        nq_clear();
    if ((mot_was_on && !mot_on) || mot_release_req) {   /* motion off, or its lanes replaced: knobs back */
        mot_release_req = 0;
        motion_release(&mot);
    }
    mot_was_on = mot_on;
    guard_apply();
    {
        PROF_T(pt);
        drain();
        if (mot_on)
            motion_tick(&mot, n);
        fxbus_set_bpm(&fx, seq_tempo_steady(&seq));   /* (an external clock's, held steady: #51) */
        seq_advance(&seq, 0, &SINK);
        PROF_ADD(7, pt);
    }
    while (done < n) {
        uint32_t k = nq_until(arp_until(seq_until_event(&seq, n - done)));
        render_sub(out_l + done, out_r + done, k);
        {
            PROF_T(pt);
            arp.just = 0;
            arp_advance(k);
            nq_advance(k);
            seq_advance(&seq, k, &SINK);
            PROF_ADD(7, pt);
        }
        done += k;
    }
    if (mot_playing && !seq.playing)                     /* stopped: every knob back to its own value */
        motion_release(&mot);
    mot_playing = seq.playing;
    {
        PROF_T(pt);
        perf_process(&perf, &fx, out_l, out_r, (int)n, seq_tempo_steady(&seq));
        master_process_st(&mst, out_l, out_r, (int)n, vol);
        PROF_ADD(6, pt);
    }
    for (i = 0; i < n; i++) {
        float l = out_l[i], r = out_r[i];            /* (out_scale: NORMAL 2^22, Felucca's; LOUD 2^23) */
        l = l > out_lim ? out_lim : l < -out_lim ? -out_lim : l;
        r = r > out_lim ? out_lim : r < -out_lim ? -out_lim : r;
        out_lr[2u * i] = (int32_t)(l * out_scale);
        out_lr[2u * i + 1u] = (int32_t)(r * out_scale);
        if ((i & 1u) && eng_pscope_part < 0)
            eng_scope[eng_scope_w++ & (SCOPE_N - 1u)] = (int16_t)((out_l[i] + out_r[i]) * 16383.5f);
    }
    for (p = 0; p < NPARTS; p++) {                      /* meters: peak hold, ~300 ms decay at the UI */
        uint32_t q = (uint32_t)(fm_minf(part_peak[p], 1.0f) * 32767.0f);
        if (q > eng_peak[p])
            eng_peak[p] = (uint16_t)q;
        part_peak[p] = 0.0f;
    }
}

/* -------------------------------------------------------------- loops --- */
/* a user loop's length in bars: 1, 2, 4 or 8, whichever puts its tempo nearest 120 BPM
 * inside 80..180 (breaks are recorded at their own tempo; the player stretches to ours) */
static uint8_t loop_bars(uint32_t ns, uint32_t rate)
{
    float sec = (float)ns / (float)(rate ? rate : 22050u), best = 1e9f;
    uint8_t bars = 1, b;
    for (b = 1; b <= 8; b = (uint8_t)(b * 2)) {
        float bpm = (float)b * 240.0f / sec, d = bpm > 120.0f ? bpm - 120.0f : 120.0f - bpm;
        if (bpm >= 80.0f && bpm <= 180.0f && d < best) {
            best = d;
            bars = b;
        }
    }
    return bars;
}

#include "x0x_break_bank.h"              /* tools/gen_break_bank.py: the built-in loops */

static const brk_loop_t *brk_builtin(int k)
{
    static brk_loop_t L[2];
    static int which;
    brk_loop_t *l = &L[which ^= 1];      /* two: A and B are set one after the other */
    if (k < 0 || k >= X0X_NBREAKS)
        return 0;
    l->adpcm = X0X_BREAKS[k].adpcm;
    l->nsamples = X0X_BREAKS[k].n;
    l->rate = X0X_BREAK_RATE;
    l->bars = X0X_BREAKS[k].bars;
    return l;
}

/* the LOOP choices: the built-in bank, then every loop (zone) of the user slots, in order.
 * The list follows uploads: engine_brk_loops() rescans it. */
#define NLOOPS_MAX (X0X_NBREAKS + PLAT_NSLOTS * PLAT_SLOT_ZONES)
static const char *loop_names[NLOOPS_MAX];
static char user_names[PLAT_NSLOTS * PLAT_SLOT_ZONES][8];
static uint8_t loop_slot[NLOOPS_MAX], loop_zone[NLOOPS_MAX];
static int nloops;

static void scan_loops(void)
{
    int i, k, z, u = 0;
    nloops = 0;
    for (i = 0; i < X0X_NBREAKS; i++)
        loop_names[nloops++] = X0X_BREAKS[i].name;
    for (k = 0; k < PLAT_NSLOTS; k++) {                 /* yours: BR1, BR2 ... in order, whatever slot */
        int nz = plat_slot_zones(k);                    /* holds them (the break page packs the list) */
        for (z = 0; z < nz && z < PLAT_SLOT_ZONES; z++) {
            char *n = user_names[k * PLAT_SLOT_ZONES + z];
            int j = 2;
            u++;
            n[0] = 'B';
            n[1] = 'R';
            if (u >= 10)
                n[j++] = (char)('0' + u / 10);
            n[j++] = (char)('0' + u % 10);
            n[j] = 0;
            loop_slot[nloops] = (uint8_t)k;
            loop_zone[nloops] = (uint8_t)z;
            loop_names[nloops++] = n;
        }
    }
}

int engine_brk_nslots(void)
{
    if (!nloops)
        scan_loops();
    return nloops;
}
const char *const *engine_brk_slot_names(void)
{
    if (!nloops)
        scan_loops();
    return loop_names;
}

int engine_brk_slice(void) { return brk.running ? brk.st_slice : -1; }

void engine_brk_state(int *slice, int *bank, int *div, int *running)
{
    *slice = brk.st_slice;
    *bank = brk.st_bank;
    *div = brk.st_div;
    *running = brk.running;
}

/* the loop's outline for the screen: n columns of peak level 0..255 (main loop: decodes the
 * whole loop once, ~20k IMA steps; called when the loop changes, never per frame) */
static const int16_t ISTEP[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
    107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
    876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428,
    4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
    22385, 24623, 27086, 29794, 32767};
static const int8_t IIDX[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
int engine_brk_outline(int which, uint8_t *peaks, int n)
{
    const brk_bank_t *bk = &brk.bank[which & 1];
    uint32_t i, ns = bk->n;
    int32_t pred = 0, idx = 0, col = 0, pk = 0;
    uint32_t per;
    if (!bk->adpcm || !ns || n <= 0)
        return 0;
    per = (ns + (uint32_t)n - 1u) / (uint32_t)n;       /* samples per column (32-bit: no __udivdi3) */
    for (i = 0; i < ns; i++) {
        uint32_t code = (bk->adpcm[i >> 1] >> ((i & 1u) * 4u)) & 15u;
        int32_t st = ISTEP[idx], vd = st >> 3, c;
        if (code & 4u) vd += st;
        if (code & 2u) vd += st >> 1;
        if (code & 1u) vd += st >> 2;
        pred += (code & 8u) ? -vd : vd;
        pred = pred < -32768 ? -32768 : pred > 32767 ? 32767 : pred;
        idx += IIDX[code & 7u];
        idx = idx < 0 ? 0 : idx > 88 ? 88 : idx;
        c = (int32_t)(i / per);
        if (c != col) {
            peaks[col] = (uint8_t)(pk >> 7);
            col = c;
            pk = 0;
        }
        if ((pred < 0 ? -pred : pred) > pk)
            pk = pred < 0 ? -pred : pred;
    }
    peaks[col] = (uint8_t)(pk >> 7);
    for (col++; col < n; col++)
        peaks[col] = 0;
    return 1;
}
float engine_gr_db(void) { return mst.gr_view; }
void engine_master_format(int i, char *buf) { master_format(&mst, i, buf); }

void engine_brk_loops(void)
{
    const brkpart_t *bp = &seq.pat[seq.ppat[TRK_BRK]].brk;
    brk_loop_t L[2];
    int w;
    scan_loops();                                       /* an upload may have changed the user loops */
    brk_hold = 1;                                       /* the ISR skips the break while we rewrite it */
    for (w = 0; w < 2; w++) {
        int slot = w ? bp->slot_b : bp->slot_a;
        uint32_t ns = 0, rate = 0;
        char name[9];
        const uint8_t *d = (slot >= X0X_NBREAKS && slot < nloops)
                               ? plat_slot(loop_slot[slot], loop_zone[slot], &ns, &rate, name) : 0;
        if (d) {
            L[w].adpcm = d;
            L[w].nsamples = ns;
            L[w].rate = rate;
            L[w].bars = loop_bars(ns, rate);
            breaks_set_loop(&brk, w, &L[w]);
        } else {
            breaks_set_loop(&brk, w, brk_builtin(slot < X0X_NBREAKS ? slot : 0));   /* built-in (or an empty user slot: the first) */
        }
    }
    brk_hold = 0;
}

void engine_init(pattern_t *patterns, song_t *song, lane_t *lanes, const sound_t *base)
{
    int p;
    for (p = 0; p < NPARTS * NDRUM; p++)
        prob[p / NDRUM][p % NDRUM] = 100;             /* every step plays, until a lane says */
    drum909_init(&d909);
    drum808_init(&d808);
    bass303_init(&b303[0]);
    bass303_init(&b303[1]);
    breaks_init(&brk);
    synth_init();
    fxbus_init(&fx, dly_buf, DLY_LEN);
    perf_init(&perf);
    for (int p = 0; p < NPARTS; p++) {                /* the inserts: filters off until a sound says */
        int k;
        trk[p].fp = 64;
        trk[p].pos = 64.0f;
        for (k = 0; k < 4; k++)
            trk[p].eq[k] = 64, trk[p].eqg[k] = 64.0f;
        trk[p].cg = 1.0f;
        trk[p].rng = 0x9E3779B9u * (uint32_t)(p + 1);
    }
    master_init(&mst);
    seq_init(&seq, patterns);
    seq.song = song;
    motion_init(&mot, lanes);
    mot.base = mot_base;
    mot.apply = mot_apply;
    mot_base_snd = base;
    for (p = 0; p < NPARTS; p++) {
        mix_level[p] = 1.0f;
        mix_rev[p] = mix_dly[p] = 0.0f;
    }
}
