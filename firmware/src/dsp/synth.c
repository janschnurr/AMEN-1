/* SPDX-License-Identifier: GPL-3.0-only */
/* AMEN-1 SYNTH part (synth.h): the host of Felucca's engines. The voice handling, the envelope
 * and the per-block modulation follow Felucca's voice.c (GPL-3.0-only, Leo Kuroshita / Hügelton
 * Instruments), cut down to one part. */
#include "synth.h"
#include "fastmath.h"

#define NVOICE 6
#define NPART 1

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

#include "../felucca/dsp.c"
#include "../felucca/eng_analog.c"
#include "../felucca/eng_wheel.c"

static const engine_t *const SYN_ENG[SYN_NENG] = {&ENG_ANALOG, &ENG_WHEEL};

static struct {
    uint8_t eng;
    uint8_t held[8], nheld;                   /* MONO: the keys held, oldest first */
    uint32_t age;
    uint32_t lfo_ph;
    int32_t acc[CTL];
    int32_t pos;                              /* samples of acc[] not yet handed out */
    float level;
} sy FE_POOL;

#define T (&trk[0])

/* 0..127 -> seconds, ~1 ms .. 10 s, exponential */
static float ktime(int x) { return 0.001f * fm_exp2f((float)x * (13.3f / 127.0f)); }
static const float BLOCKS_PER_S = (float)FS / (float)CTL;

void synth_init(void)
{
    static const int16_t def[SP_NUM] = {0, 12, 64, 0, 90, 30, 10, 64, 2, 70, 100, 50, 0, 0, 30, 20, 40, 0, 0, 100};
    int i;
    for (i = 0; i < SP_NUM; i++)
        T->p[i] = def[i];
    for (i = 0; i < NVOICE; i++)
        T->v[i] = (voice_t){0};
    sy.eng = SYN_ANALOG;
    sy.nheld = 0;
    sy.pos = 0;
    sy.level = 100.0f / 100.0f;
}

void synth_engine(int e)
{
    if (e < 0 || e >= SYN_NENG || e == sy.eng)
        return;
    synth_all_off();
    {
        int i;
        for (i = 0; i < NVOICE; i++)
            T->v[i] = (voice_t){0};
    }
    sy.eng = (uint8_t)e;
}
int synth_engine_now(void) { return sy.eng; }

void synth_set(int i, int v)
{
    if (i < 0 || i >= SP_NUM)
        return;
    T->p[i] = (int16_t)v;
    if (i == SP_LEVEL)
        sy.level = (float)v / 100.0f;
}
int synth_get(int i) { return i >= 0 && i < SP_NUM ? T->p[i] : 0; }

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

static voice_t *voice_alloc(int note)
{
    voice_t *best = 0;
    int i;
    for (i = 0; i < NVOICE; i++)                       /* the same note again: its own voice */
        if (T->v[i].active && T->v[i].note == note)
            return &T->v[i];
    for (i = 0; i < NVOICE; i++)
        if (!T->v[i].active)
            return &T->v[i];
    for (i = 0; i < NVOICE; i++) {                     /* steal: the oldest released, else the oldest */
        voice_t *v = &T->v[i];
        if (!best || (v->stage == 3 && best->stage != 3) || ((v->stage == 3) == (best->stage == 3) && v->age < best->age))
            best = v;
    }
    return best;
}

void synth_note_on(int note, int vel)
{
    if (note < 0 || note > 127)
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
            } else
                voice_start(v, note, vel, 0);
        }
        return;
    }
    voice_start(voice_alloc(note), note, vel, 0);
}

void synth_note_off(int note)
{
    int i;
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

void synth_all_off(void)
{
    int i;
    sy.nheld = 0;
    for (i = 0; i < NVOICE; i++)
        if (T->v[i].active) {
            T->v[i].gate = 0;
            T->v[i].stage = 3;
        }
}

int synth_voices(void)
{
    int i, n = 0;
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
static int block(void)
{
    const engine_t *e = SYN_ENG[sy.eng];
    const int16_t *p = T->p;
    float ta = ktime(p[SP_ATK]);
    int32_t atk_step = (int32_t)((float)(1 << 24) / fm_maxf(ta * BLOCKS_PER_S, 1.0f));
    uint32_t dec_k = coef_q16(ktime(p[SP_DEC])), rel_k = coef_q16(ktime(p[SP_REL]));
    int32_t lfo, glide_st = 1 + (127 - p[SP_GLIDE]) * (127 - p[SP_GLIDE]) / 256;
    int i, nr = 0;
    {   /* the LFO: a sine, 0.05 .. 20 Hz */
        float hz = 0.05f * fm_exp2f((float)p[SP_LRATE] * (8.64f / 127.0f));
        sy.lfo_ph += (uint32_t)(hz * (float)CTL * (4294967296.0f / (float)FS));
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
        env = env_tick(v, atk_step, dec_k, rel_k);
        m.envq15 = env;
        m.amp1 = mulq15(env, v->vel * 258);
        if (p[SP_LDEST] == 2)
            m.amp1 = mulq15(m.amp1, 32767 - ((lfo + p[SP_LDEPTH] * 258) >> 1));
        m.amp0 = v->env_out;
        v->env_out = m.amp1;
        if (v->pitch_cur != v->pitch16) {             /* glide */
            int32_t d = v->pitch16 - v->pitch_cur;
            v->pitch_cur += d > 0 ? (d < glide_st ? d : glide_st) : (-d < glide_st ? d : -glide_st);
        }
        if (!env && !m.amp0 && v->stage == 2)
            continue;
        pitch = v->pitch_cur + (p[SP_LDEST] == 0 ? (lfo * 3) >> 13 : 0);
        m.pitch16 = clamp(pitch, 0, 2047);
        m.inc = pitch_inc((uint32_t)m.pitch16);
        m.fine = 0;
        m.cutoff = ((env * p[SP_FENV]) >> 7) + (p[SP_LDEST] == 1 ? lfo >> 7 : 0);
        m.shape = (64 << 8) + (p[SP_LDEST] == 3 ? lfo >> 7 : 0);
        e->render(T, v, sy.acc, CTL, &m);
        nr++;
    }
    return nr;
}

int synth_render(float *out, int n)
{
    int i = 0, any = 0;
    float g = sy.level * (0.3f / 32768.0f);              /* one voice ~ -12 dBFS: a full chord has room */
    while (i < n) {
        int k;
        if (!sy.pos) {
            if (block())
                any = 1;
            sy.pos = CTL;
        }
        k = n - i < sy.pos ? n - i : sy.pos;
        {
            const int32_t *a = &sy.acc[CTL - sy.pos];
            int j;
            for (j = 0; j < k; j++)
                out[i + j] = (float)a[j] * g;
        }
        sy.pos -= k;
        i += k;
    }
    return any || synth_voices();
}
