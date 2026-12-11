/* SPDX-License-Identifier: GPL-3.0-only */
/* AMEN-1 SYNTH part (synth.h): the host of Felucca's engines. The voice handling, the envelope
 * and the per-block modulation follow Felucca's voice.c (GPL-3.0-only, Leo Kuroshita / Hügelton
 * Instruments), cut down to one part. */
#include "synth.h"
#include "fastmath.h"

#define NVOICE 8                 /* voices in all: the parts share them (one budget, the CPU's; 1.7: 8, was 6) */
#define NPART SYN_NPART
_Static_assert(NVOICE == 8, "engine.h PERF_SYN_VOICES: PERF TEST holds them all");

/* the part's state lives in the .pool RAM region on the device (the .data/.bss RAM is full) */
#ifdef X0X_HOST
#define FE_POOL
#else
#define FE_POOL __attribute__((section(".pool")))
#endif

/* the host's names for the engines (felucca_engine.h, "what the host provides") */
#define P_E0 SP_E0
#define P_E1 SP_E1
#define P_E2 SP_E2
#define P_E3 SP_E3
#define P_E4 SP_E4
#define P_E5 SP_E5
#define P_E6 SP_E6
#define P_E7 SP_E7
#define P_ATK SP_ATK
#define P_REL SP_REL
#define P_FTYPE SP_FTYPE

#include "../felucca/fe_tables.h"
#include "../felucca/felucca_engine.h"

typedef struct track {
    int16_t p[SP_NUM];
    voice_t v[NVOICE];
} track_t;
static track_t trk[NPART] FE_POOL;
static int P;                            /* the part the API call or the render is at */
static volatile float pk[NPART];         /* each part's peak since the screen last took it */

#include "../felucca/dsp.c"
#include "../felucca/eng_analog.c"
#include "../felucca/eng_wheel.c"
#include "../felucca/fm6_patches.h"        /* tools/gen_amen_fm6.py: the patches and the core's tables */
#include "../felucca/fm6_core.c"           /* msfa ported (Apache-2.0): the 6-operator FM core */

/* FM: AMEN-1's engine around the FM core (Felucca's eng_fm6.c is the model, cut down): the flavor's
 * patch, its operator envelopes the voice's amplitude (they end it: ownenv). E0 the patch, E1 the
 * feedback (+-), E2 the brightness (the modulators' level, 64 = the patch's), E3 the carriers'
 * detune (cents apart), E4 the patch's own LFO (vibrato / tremolo depth, 0 off) */
static fm6_note_t fm_notes[NPART][NVOICE] FE_POOL;
static uint8_t fm_ps[NPART][FP_SIZE] FE_POOL;   /* each part's patch playing */
static int16_t fm_patch_nows[NPART] = {-1, -1, -1};
static fm6_lfo_t fm_lfos[NPART] FE_POOL;
#define fm_p (fm_ps[P])
#define fm_patch_now (fm_patch_nows[P])
#define fm_lfo (fm_lfos[P])
static void fm_patch(void)
{
    int k = clamp(trk[P].p[SP_E0], 0, FM_NPATCH - 1);
    if (k == fm_patch_now)
        return;
    {
        uint32_t i;
        for (i = 0; i < FP_SIZE; i++)
            fm_p[i] = FM_PATCH[k][i];
    }
    fm6_lfo_reset(&fm_lfo, fm_p);
    fm_patch_now = (int16_t)k;
}
static fm6_note_t *fm_note_of(track_t *t, voice_t *v) { return &fm_notes[t - trk][v - t->v]; }
static void fm_note_on(track_t *t, voice_t *v)
{
    fm6_note_t *n = fm_note_of(t, v);
    fm_patch();
    fm6_note_init(n, fm_p, v->note + (fm_p[FP_TRNSP] - 24), v->vel, !n->live || !v->active || v->stage == 0);
    fm6_lfo_key(&fm_lfo);
}
static int fm_done(track_t *t, voice_t *v)
{
    fm6_note_t *n = fm_note_of(t, v);
    if (!n->live)
        return 1;
    if (fm6_note_done(n, fm_p, fm_p[FP_ALG] & 31u)) {
        n->live = 0;
        return 1;
    }
    return 0;
}
static int32_t fm_lfo_v, fm_lfo_d;
static void fm_block(track_t *t)
{
    (void)t;
    fm_patch();
    fm_lfo_v = fm6_lfo_sample(&fm_lfo);
    fm_lfo_d = mulq15(fm6_lfo_delay(&fm_lfo) >> 9, trk[P].p[SP_E4] * 258) << 9;
}
static void fm_render(track_t *t, voice_t *v, int32_t *out, uint32_t len, const vmod_t *m)
{
    fm6_note_t *n = fm_note_of(t, v);
    const int16_t *p = t->p;
    int32_t bus[FM6_N], dt[6], lf, fb, lvl, a, da, k;
    uint32_t i, car, alg;
    if (!n->live || len != FM6_N)
        return;
    if (!v->gate && n->down)
        fm6_note_key(n, fm_p, 0);
    alg = fm_p[FP_ALG] & 31u;
    car = fm6_carriers(alg);
    for (i = 0, k = 0; i < 6u; i++) {                  /* E3: the carriers spread apart */
        dt[i] = 0;
        if ((car >> i) & 1u)
            dt[i] = ((k++ & 1) ? 1 : -1) * p[SP_E3] * 1100;
    }
    lf = fm6_note_logfreq(m->pitch16 + (fm_p[FP_TRNSP] - 24) * 16, m->fine);
    fb = clamp(fm_p[FP_FB] + (p[SP_E1] - 64) / 16 + ((m->shape - (64 << 8)) >> 11), 0, 7);
    lvl = clamp(p[SP_E2] - 64, -64, 63) * 24 + clamp(m->cutoff >> 8, -150, 150) * 16;
    if (!fm6_note_compute(n, fm_p, bus, fm_lfo_v, fm_lfo_d, lf, alg, fb, dt, lvl << 16))
        return;
    a = mulq15(m->amp0, VOICE_FS);
    da = (mulq15(m->amp1, VOICE_FS) - a) >> FM6_LG_N;
    for (i = 0; i < FM6_N; i++) {
        int32_t x = bus[i] - n->dc;
        n->dc += x >> 10;                              /* ~7 Hz high-pass: FM leaves sidebands at 0 Hz */
        a += da;
        out[i] += (int32_t)(((int64_t)x * a) >> 26);
    }
}
static const engine_t ENG_FMX = {
    .name = "FM",
    .note_on = fm_note_on,
    .render = fm_render,
    .block = fm_block,
    .ownenv = 1,
    .done = fm_done,
};

static const engine_t *const SYN_ENG[SYN_NENG] = {&ENG_ANALOG, &ENG_WHEEL, &ENG_FMX};

static struct {
    uint8_t eng;
    uint8_t held[8], nheld;                   /* MONO: the keys held, oldest first */
    uint32_t age;
    uint32_t lfo_ph;
    int32_t acc[CTL];
    int32_t pos;                              /* samples of acc[] not yet handed out */
    float level;
    uint8_t idle;                             /* its last block had no voice and none sounds: it is skipped */
} sys[NPART] FE_POOL;

#define T (&trk[P])
#define sy (sys[P])

/* 0..127 -> seconds, ~1 ms .. 10 s, exponential */
static float ktime(int x) { return 0.001f * fm_exp2f((float)x * (13.3f / 127.0f)); }
static const float BLOCKS_PER_S = (float)FS / (float)CTL;

void synth_init(void)
{
    static const int16_t def[SP_NUM] = {0, 12, 64, 0, 90, 30, 10, 64, 2, 70, 100, 50, 0, 0, 30, 20, 40, 0, 0, 100};
    int i;
    for (P = 0; P < NPART; P++) {
        for (i = 0; i < SP_NUM; i++)
            T->p[i] = def[i];
        for (i = 0; i < NVOICE; i++)
            T->v[i] = (voice_t){0};
        sy.eng = SYN_ANALOG;
        sy.nheld = 0;
        sy.pos = 0;
        sy.level = 100.0f / 100.0f;
        fm_patch_nows[P] = -1;
    }
    P = 0;
}
static int part_ok(int part)
{
    if (part < 0 || part >= NPART)
        return 0;
    P = part;
    return 1;
}

void synth_engine(int part, int e)
{
    if (!part_ok(part) || e < 0 || e >= SYN_NENG || e == sy.eng)
        return;
    synth_all_off(part);
    {
        int i;
        for (i = 0; i < NVOICE; i++)
            T->v[i] = (voice_t){0};
    }
    sy.eng = (uint8_t)e;
}
int synth_engine_now(int part) { return part_ok(part) ? sy.eng : 0; }

void synth_set(int part, int i, int v)
{
    if (!part_ok(part) || i < 0 || i >= SP_NUM)
        return;
    T->p[i] = (int16_t)v;
    if (i == SP_LEVEL)
        sy.level = (float)v / 100.0f;
}
int synth_get(int part, int i) { return part_ok(part) && i >= 0 && i < SP_NUM ? T->p[i] : 0; }

/* ---------------------------------------------------------------- voices --- */
static void voice_start(voice_t *v, int note, int vel, int glide)
{
    const engine_t *e = SYN_ENG[sy.eng];
    int sounding = v->active && v->stage != 0;
    uint32_t ph0 = v->ph[0], ph1 = v->ph[1], ph2 = v->ph[2];
    int32_t s0 = v->s[0], s1 = v->s[1];
    v->note = (uint8_t)note;
    v->vel = (uint8_t)vel;
    v->gate = 1;
    v->active = 1;
    v->stage = 1;
    v->age = ++sy.age;
    v->pitch16 = note * 16;
    if (!glide || !v->pitch_cur)
        v->pitch_cur = v->pitch16;
    v->gstep = 0;
    if (!sounding)
        v->env = v->env_out = 0;
    e->note_on(T, v);
    if (sounding) {                                    /* retrigger: keep phases and the filter (no click) */
        v->ph[0] = ph0;
        v->ph[1] = ph1;
        v->ph[2] = ph2;
        if (e->keep & 0x01u)
            v->s[0] = s0;
        if (e->keep & 0x02u)
            v->s[1] = s1;
    }
}

static int n_active(void)
{
    int q, i, n = 0;
    for (q = 0; q < NPART; q++)
        for (i = 0; i < NVOICE; i++)
            n += trk[q].v[i].active;
    return n;
}
static int better_steal(const voice_t *v, const voice_t *best)   /* the oldest released, else the oldest */
{
    return !best || (v->stage == 3 && best->stage != 3) || ((v->stage == 3) == (best->stage == 3) && v->age < best->age);
}
/* a voice for the note in part P. The parts share NVOICE voices: while some are free, a free one; when
 * all sound, the part steals its own oldest, or, if it has none sounding, the oldest of another part
 * (that voice ended there, at once, then started here) */
static void steal_other(void);
static voice_t *voice_alloc(int note)
{
    voice_t *best = 0;
    int i;
    for (i = 0; i < NVOICE; i++)                       /* the same note again: its own voice */
        if (T->v[i].active && T->v[i].note == note)
            return &T->v[i];
    if (n_active() < NVOICE)
        for (i = 0; i < NVOICE; i++)
            if (!T->v[i].active)
                return &T->v[i];
    for (i = 0; i < NVOICE; i++)
        if (T->v[i].active && better_steal(&T->v[i], best))
            best = &T->v[i];
    if (best)
        return best;
    steal_other();                                     /* none of ours sounds: another part gives one up */
    for (i = 0; i < NVOICE; i++)
        if (!T->v[i].active)
            return &T->v[i];
    return &T->v[0];
}

/* another part gives up a voice: the part with the most sounding (a held chord before a lone bass or
 * lead), its oldest released, else its oldest */
static void steal_other(void)
{
    voice_t *best = 0;
    int i, q, bq = -1, most = 0;
    for (q = 0; q < NPART; q++)
        if (q != P) {
            int c = 0;
            for (i = 0; i < NVOICE; i++)
                c += trk[q].v[i].active;
            if (c > most) {
                most = c;
                bq = q;
            }
        }
    if (bq < 0)
        return;
    for (i = 0; i < NVOICE; i++)
        if (trk[bq].v[i].active && better_steal(&trk[bq].v[i], best))
            best = &trk[bq].v[i];
    if (best) {
        if (sys[bq].eng == SYN_FM)
            fm_notes[bq][best - trk[bq].v].live = 0;
        *best = (voice_t){0};
    }
}
void synth_note_on(int part, int note, int vel)
{
    if (!part_ok(part) || note < 0 || note > 127)
        return;
    vel = vel < 1 ? 1 : vel > 127 ? 127 : vel;
    if (T->p[SP_MONO]) {
        int i, j;
        for (i = j = 0; i < sy.nheld; i++)             /* the stack: this key on top */
            if (sy.held[i] != note)
                sy.held[j++] = sy.held[i];
        sy.nheld = (uint8_t)j;
        if (sy.nheld == sizeof sy.held)
            for (i = 1; i < sy.nheld; i++)
                sy.held[i - 1] = sy.held[i];
        sy.held[sy.nheld < sizeof sy.held ? sy.nheld++ : sizeof sy.held - 1] = (uint8_t)note;
        {
            voice_t *v = &T->v[0];
            int legato = v->active && v->gate;
            if (legato) {                              /* glide to it, the envelope runs on */
                v->note = (uint8_t)note;
                v->pitch16 = note * 16;
            } else {
                if (!v->active && n_active() >= NVOICE)  /* the budget is spent: another part gives one up */
                    steal_other();
                voice_start(v, note, vel, 0);
            }
        }
        return;
    }
    voice_start(voice_alloc(note), note, vel, 0);
}

void synth_note_off(int part, int note)
{
    int i;
    if (!part_ok(part))
        return;
    if (T->p[SP_MONO]) {
        int j;
        voice_t *v = &T->v[0];
        for (i = j = 0; i < sy.nheld; i++)
            if (sy.held[i] != note)
                sy.held[j++] = sy.held[i];
        sy.nheld = (uint8_t)j;
        if (!v->active || !v->gate)
            return;
        if (sy.nheld) {                                /* back to the key still held */
            v->note = sy.held[sy.nheld - 1];
            v->pitch16 = v->note * 16;
        } else if (v->note == note || 1) {
            v->gate = 0;
            v->stage = 3;
        }
        return;
    }
    for (i = 0; i < NVOICE; i++) {
        voice_t *v = &T->v[i];
        if (v->active && v->gate && v->note == note) {
            v->gate = 0;
            v->stage = 3;
        }
    }
}

void synth_all_off(int part)
{
    int i;
    if (!part_ok(part))
        return;
    sy.nheld = 0;
    for (i = 0; i < NVOICE; i++)
        if (T->v[i].active) {
            T->v[i].gate = 0;
            T->v[i].stage = 3;
        }
}

int synth_voices(int part)
{
    int i, n = 0;
    if (part < 0)
        return n_active();
    if (!part_ok(part))
        return 0;
    for (i = 0; i < NVOICE; i++)
        n += T->v[i].active;
    return n;
}

/* ------------------------------------------------------------- envelope --- */
static int32_t env_tick(voice_t *v, int32_t atk_step, uint32_t dec_k, uint32_t rel_k)
{
    int32_t sus = (int32_t)T->p[SP_SUS] << 17;
    switch (v->stage) {
    case 1:
        v->env += atk_step;
        if (v->env >= (1 << 24)) {
            v->env = 1 << 24;
            v->stage = 2;
        }
        break;
    case 2:
        v->env += mulq16(sus - v->env, dec_k);
        break;
    case 3:
        v->env -= mulq16(v->env, rel_k);
        if (v->env < (1 << 12)) {
            v->env = 0;
            v->stage = 0;
            v->active = 0;
        }
        break;
    default:
        v->env = 0;
        break;
    }
    return v->env >> 9;                                /* Q15 */
}

static uint32_t coef_q16(float sec)                  /* a one-pole step a block reaching ~-60 dB in sec */
{
    float k = 1.0f - fm_expf(-6.9f / (sec * BLOCKS_PER_S));
    return (uint32_t)(fm_clampf(k, 0.00002f, 1.0f) * 65535.0f);
}

/* one control block: CTL samples into sy.acc; returns voices rendered */
const float SYN_LDIV[SYN_NLDIV] = {32.0f, 16.0f, 8.0f, 4.0f, 2.0f, 1.0f, 0.5f, 1.0f / 3.0f, 0.25f, 1.0f / 6.0f, 0.125f};
volatile float synth_beats, synth_bps = 2.0f;
static float blk_beats;
static int block(void)
{
    const engine_t *e = SYN_ENG[sy.eng];
    const int16_t *p = T->p;
    float ta = ktime(p[SP_ATK]);
    int32_t atk_step = (int32_t)((float)(1 << 24) / fm_maxf(ta * BLOCKS_PER_S, 1.0f));
    uint32_t dec_k = coef_q16(ktime(p[SP_DEC])), rel_k = coef_q16(ktime(p[SP_REL]));
    int32_t lfo, glide_st = 1 + (127 - p[SP_GLIDE]) * (127 - p[SP_GLIDE]) / 256;
    int i, nr = 0;
    {   /* the LFO: a sine, 0.05 .. 20 Hz; 1.9: or in time, its phase the beat clock's (a bar's start, its start) */
        if (p[SP_LDEST] & SYN_LSYNC) {
            float c = blk_beats / SYN_LDIV[p[SP_LRATE] % SYN_NLDIV];
            sy.lfo_ph = (uint32_t)((c - fm_floorf(c)) * 4294967295.0f);
        } else {
            float hz = 0.05f * fm_exp2f((float)p[SP_LRATE] * (8.64f / 127.0f));
            sy.lfo_ph += (uint32_t)(hz * (float)CTL * (4294967296.0f / (float)FS));
        }
        lfo = mulq15(sine_i(sy.lfo_ph), p[SP_LDEPTH] * 258);
    }
    for (i = 0; i < CTL; i++)
        sy.acc[i] = 0;
    if (e->block)
        e->block(T);
    for (i = 0; i < NVOICE; i++) {
        voice_t *v = &T->v[i];
        vmod_t m;
        int32_t env, pitch;
        if (!v->active)
            continue;
        if (e->ownenv) {                               /* FM: the operators' envelopes shape the note (velocity
                                                        * too); the ADSR on top only shortens it (SUS 127, REL
                                                        * long: the patch as it is) */
            if (e->done(T, v)) {
                v->active = v->gate = 0;
                v->stage = 0;
                v->env = v->env_out = 0;
                continue;
            }
            env = env_tick(v, atk_step, dec_k, rel_k);
            m.envq15 = 0;
            m.amp1 = env;
        } else {
            env = env_tick(v, atk_step, dec_k, rel_k);
            m.envq15 = env;
            m.amp1 = mulq15(env, v->vel * 258);
        }
        if ((p[SP_LDEST] & 3) == 2)
            m.amp1 = mulq15(m.amp1, 32767 - ((lfo + p[SP_LDEPTH] * 258) >> 1));
        m.amp0 = v->env_out;
        v->env_out = m.amp1;
        if (v->pitch_cur != v->pitch16) {             /* glide */
            int32_t d = v->pitch16 - v->pitch_cur;
            v->pitch_cur += d > 0 ? (d < glide_st ? d : glide_st) : (-d < glide_st ? d : -glide_st);
        }
        if (!env && !m.amp0 && v->stage == 2)
            continue;
        pitch = v->pitch_cur + ((p[SP_LDEST] & 3) == 0 ? (lfo * 3) >> 13 : 0);
        m.pitch16 = clamp(pitch, 0, 2047);
        m.inc = pitch_inc((uint32_t)m.pitch16);
        m.fine = 0;
        m.cutoff = ((env * p[SP_FENV]) >> 7) + ((p[SP_LDEST] & 3) == 1 ? lfo >> 7 : 0);
        m.shape = (64 << 8) + ((p[SP_LDEST] & 3) == 3 ? lfo >> 7 : 0);
        e->render(T, v, sy.acc, CTL, &m);
        nr++;
    }
    return nr;
}

int synth_render(float *const *out, int n)
{
    int mask = 0;
    for (P = 0; P < NPART; P++) {                        /* 1.7: each part into its own buffer (its own mixer track) */
        int i = 0, v, live = 0, any = 0;
        float g = sy.level * (0.3f / 32768.0f);          /* one voice ~ -12 dBFS: a full chord has room */
        for (v = 0; v < NVOICE; v++)
            live |= T->v[v].active;
        if (!live && sy.idle)                            /* silent: no work, nothing written */
            continue;
        if (sy.idle) {                                   /* a note again: a fresh block */
            sy.idle = 0;
            sy.pos = 0;
        }
        while (i < n) {
            int k;
            if (!sy.pos) {
                blk_beats = synth_beats + (float)i * synth_bps * (1.0f / (float)FS);   /* this block's place in the beat */
                if (block())
                    any = 1;
                else if (!live)
                    sy.idle = 1;                         /* (this block's zeros are still handed out) */
                sy.pos = CTL;
            }
            k = n - i < sy.pos ? n - i : sy.pos;
            {
                const int32_t *a = &sy.acc[CTL - sy.pos];
                float *o = out[P];
                int j;
                int32_t m = 0;
                for (j = 0; j < k; j++) {
                    int32_t x = a[j] < 0 ? -a[j] : a[j];
                    m = x > m ? x : m;
                }
                if ((float)m * g > pk[P])
                    pk[P] = (float)m * g;
                for (j = 0; j < k; j++)
                    o[i + j] = (float)a[j] * g;
            }
            sy.pos -= k;
            i += k;
        }
        (void)any;
        mask |= 1 << P;                                  /* all n written */
    }
    P = 0;
    return mask;
}

float synth_peak_take(int part)
{
    float v;
    if (part < 0 || part >= NPART)
        return 0.0f;
    v = pk[part];
    pk[part] = 0.0f;
    return v;
}
