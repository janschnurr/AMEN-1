/* SPDX-License-Identifier: GPL-3.0-only */
/* AMEN-1 user interface (SPEC.md 5): two modes, three layers, every button what its label says.
 *
 *   SELECT     the mode: DRUM | SYNTH
 *   PRESETS    the instrument (DRUM: 808, 909 ...; SYNTH: BASS ...)
 *   ALGORITHM  the flavor of the instrument (a ready start point)
 *   KNOB 1-4   the four values of the page, each in its own colour everywhere
 *
 *   HOME back to the home view (tapped there: tap tempo)   EDIT the sound   SEQ the steps, again MUTE
 *   ENV / LFO / ARP / SEL the synth's pages                FX the chain, again the next slot
 *   GLO settings   SAVE save now   PLAY start / stop   REC record the pads   OCT- / OCT+ octave
 *
 * DRUM: black keys = pads (play and pick the voice), white keys = the 16 steps (on/off).
 * SYNTH: all keys a keyboard.
 *
 * Built on X0X's engine, sequencer and project (one beat: pattern 1; the drum instrument is one of
 * X0X's two drum machines, the other muted). Drawing helpers, the save, the PERF screen and test,
 * the knob acceleration and the tap tempo are X0X's (from its ui.c), kept as they were.
 *
 * The screen is three bands (header, main, knob strip), each drawn into Felucca's canvas and sent
 * only when its pixels changed: SPI time is the scarce thing. */
#include "x0x.h"
#include "../dsp/fastmath.h"
#include "../dsp/master.h"
#include "../dsp/bass303.h"

/* ================================================================ model === */
static const int8_t KEY_WHITE[NKEYS] = {0, -1, 1, -1, 2, -1, 3, 4, -1, 5, -1, 6, 7, -1, 8, -1, 9, -1, 10, 11, -1, 12, -1, 13, 14, -1, 15};
static const int8_t KEY_BLACK[NKEYS] = {-1, 0, -1, 1, -1, 2, -1, -1, 3, -1, 4, -1, -1, 5, -1, 6, -1, 7, -1, -1, 8, -1, 9, -1, -1, 10, -1};
static uint8_t WHITE_KEY[16], BLACK_KEY[11];

enum { M_DRUM, M_SYNTH };
static const char *const MODE_N[2] = {"DRUM", "SYNTH"};

/* pages; the knob strip shows each one's four values */
enum { P_HOME, P_EDIT, P_SEQ, P_MUTE, P_ENV, P_LFO, P_ARP, P_SCALE, P_FX, P_GLO, P_PERF, NPAGES };
static const char *const PAGE_N[NPAGES] = {"HOME", "EDIT", "SEQ", "MUTE", "ENVELOPE", "LFO", "ARP", "KEY + SCALE",
                                           "FX", "SETTINGS", "PERFORMANCE"};
enum { FX_TRACK, FX_FILTER, FX_COLOR, FX_DELAY, FX_SPACE, FX_PUMP, FX_PERFORM, NFXSLOTS };
static const char *const FXSLOT_N[NFXSLOTS] = {"TRACK", "FILTER", "COLOR", "DELAY", "SPACE", "PUMP", "PERFORM"};
static uint8_t perf_keys;                             /* FX > PERFORM: the pads held (bit: PF_*) */

/* instruments and their flavors (SPEC.md 6, 7): the drums' in amen_kits.h; the synth's come in M3 */
#include "amen_kits.h"
#include "amen_synths.h"
#include "amen_harmony.h"

/* the drum voices by role, one per black key, left to right: the hand finds kick, snare and clap
 * together, the hats beside them, then the toms, then rim, cymbal, ride / cowbell */
#define NROLE 11
static const uint8_t ROLE_ENG[NKIT][NROLE] = {
    {0, 1, 6, 7, 8, 2, 3, 4, 5, 9, 10},        /* 909: BD SD CP CH OH LT MT HT RS CR RD */
    {0, 1, 6, 10, 9, 2, 3, 4, 5, 8, 7},        /* 808: BD SD CP CH OH LT MT HT RS CY CB */
};
static const char *const ROLE_N[NKIT][NROLE] = {
    {"KICK", "SNARE", "CLAP", "CLOSED HAT", "OPEN HAT", "LOW TOM", "MID TOM", "HIGH TOM", "RIM", "CRASH", "RIDE"},
    {"KICK", "SNARE", "CLAP", "CLOSED HAT", "OPEN HAT", "LOW TOM", "MID TOM", "HIGH TOM", "RIM", "CYMBAL", "COWBELL"},
};
static const char *const ROLE_S[NKIT][NROLE] = {
    {"BD", "SD", "CP", "CH", "OH", "LT", "MT", "HT", "RS", "CR", "RD"},
    {"BD", "SD", "CP", "CH", "OH", "LT", "MT", "HT", "RS", "CY", "CB"},
};

typedef struct {
    uint8_t mode, page, prev_page;
    uint8_t inst[2], flav[2];          /* each mode's instrument and flavor (DRUM's are saved: proj.set.amen) */
    int16_t syn[SP_NUM];               /* the SYNTH part's parameters, as set (the engine has its own copy) */
    uint8_t key_note[NKEYS];           /* SYNTH: the note each held key plays (its note off, whatever OCT did since);
                                        * in chord mode the chord's root */
    char chord_n[16];                  /* SYNTH: the chord last played, by name ("" = none) */
    uint8_t voice;                     /* the drum voice (role) the knobs and the steps are */
    uint8_t fx;                        /* the FX slot */
    uint8_t glo_sel, glo_top;          /* GLO: the row */
    uint32_t arm_t;                    /* GLO: an action row armed by a first turn, until then */
    int8_t oct;                        /* SYNTH's octave */
    uint8_t rec;
    uint8_t note, note_key;            /* SYNTH: the note sounding (0 none) and its key */
    uint8_t last_note;                 /* SYNTH: the last note played (the screen) */
    uint32_t note_t;
    uint32_t btn, keys, btn_used;
    uint32_t enc_t[NE];
    uint8_t enc_run[NE];               /* quick detents in a row (acceleration waits for a spin) */
    char msg[28];
    uint32_t msg_until;
    int8_t touched;                    /* knob cell being turned, -1 none */
    uint32_t touch_until;
    uint32_t frame;
    uint32_t dirty;
    uint32_t act_t;                    /* the last time anything was touched (autosave waits for quiet) */
    uint32_t saved_t;                  /* the last autosave */
    uint32_t trans_t;                  /* when the last mode change began (its wipe), 0 none */
    uint32_t page_t;                   /* when the page last changed (its slide) */
} ui_t;
static ui_t ui;
#define TRANS_MS 220u                  /* the mode change's wipe (SPEC.md 9.3: under 250 ms) */
#define PAGE_MS 140u                   /* a page's slide-in */

/* something the project keeps changed: SAVE (or the autosave) has work to do */
static void mark_dirty(void) { ui.dirty = 1; }

/* the encoders, read for the UI: a turn counts as being touched (the autosave waits for quiet) */
static int32_t enc(int role)
{
    int32_t v = plat_enc(role);
    if (v)
        ui.act_t = plat_ms();
    return v;
}

/* PERF (the performance screen and its test, X0X's) */
enum { PT_IDLE = -1, PT_DONE = 3 };
static struct {
    uint32_t t_ms, ticks, cyc, frames, prof[ENG_PROF_N], st[3];
    uint16_t mhz10;                    /* the CPU clock x 10; 0 = not known (no cycle counter) */
    uint8_t load, peak, stalls_on, have;
    uint16_t stage[ENG_PROF_N];        /* each stage's share of the CPU, x 10 (%) */
    uint16_t cps;                      /* the render's cycles per sample (cycle counter only) */
    uint8_t stall[3];                  /* fetch / read / write stall cycles, % */
    int8_t test, phase;                /* test: PT_IDLE, a scenario 0..2, PT_DONE (when phase is 4);
                                        * phase: 0 stop, 1 settle, 2 measure, 3 put back, 4 done */
    uint32_t test_t0;
    uint16_t res_load[3], res_cps[3];  /* per scenario: the render's share x 10, cycles per sample */
    uint8_t res_peak[3];
    pattern_t *pat;                    /* what the test changes, to put back */
    uint8_t ppat[NPARTS], song_on, ca, cb;
    uint32_t mute;
    float bpm;
} perf = {.test = PT_IDLE};

static int kit(void) { return DINST[ui.inst[M_DRUM]].kit; }   /* the drum engine: 0 = 909, 1 = 808 */
static int inst_num(int m) { return m == M_DRUM ? NDINST : NSINST; }
static int flav_num(int m) { return m == M_DRUM ? DINST[ui.inst[M_DRUM]].nflav : SINST[ui.inst[M_SYNTH]].nflav; }
static const char *inst_name(int m) { return m == M_DRUM ? DINST[ui.inst[M_DRUM]].name : SINST[ui.inst[M_SYNTH]].name; }
static const sflavor_t *sflav(void) { return &SINST[ui.inst[M_SYNTH]].flav[ui.flav[M_SYNTH]]; }
static int syn_acid(void) { return sflav()->eng == SYN_ACID; }
static const char *flav_name(int m) { return m == M_DRUM ? DINST[ui.inst[M_DRUM]].flav[ui.flav[M_DRUM]].name : sflav()->name; }
static int kit_target(void) { return kit() ? T_808 : T_909; }
static int veng(int role) { return ROLE_ENG[kit()][role]; }    /* a role's voice in the engine */
static pattern_t *beat(void) { return &proj.pat[0]; }          /* one beat per project */
static dpart_t *drums(void) { return &beat()->drum[kit()]; }


/* ======================================================= X0X's helpers === */
/* (from X0X's ui.c, as they were) */
/* ============================================================ text helpers === */
static char *put_s(char *b, const char *s)
{
    while (*s)
        *b++ = *s++;
    *b = 0;
    return b;
}
static char *put_i(char *b, int v)
{
    char t[12];
    int n = 0, neg = v < 0;
    uint32_t u = (uint32_t)(neg ? -v : v);
    do {
        t[n++] = (char)('0' + u % 10u);
        u /= 10u;
    } while (u);
    if (neg)
        *b++ = '-';
    while (n)
        *b++ = t[--n];
    *b = 0;
    return b;
}
static const char *const NOTE_N[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static char *put_note(char *b, int n)            /* AMEN-1: Ableton's names, C3 = MIDI 60 */
{
    b = put_s(b, NOTE_N[(n % 12 + 12) % 12]);
    return put_i(b, n / 12 - 2);
}
static char *put_hex(char *b, uint32_t v, int digits)
{
    int i;
    for (i = digits - 1; i >= 0; i--)
        *b++ = "0123456789ABCDEF"[(v >> (4 * i)) & 15u];
    *b = 0;
    return b;
}

static void say_as(const char *a, const char *b, uint32_t flags)
{
    char *q = put_s(ui.msg, a);
    if (b)
        put_s(q, b);
    ui.msg_until = plat_ms() + 1300u;
    ann_say(a, b, flags);                         /* and to a screen reader (announce.c) */
}
static void say(const char *a, const char *b) { say_as(a, b, ANN_NOW); }
/* something did not happen: a screen reader says it whole (what follows does not cut it off) */
static void warn(const char *a, const char *b) { say_as(a, b, ANN_NOW | ANN_KEEP); }

/* SAVE while playing waits for the stop: writing the flash stops the audio (the code and the samples
 * are read from it, and a 4 KB erase takes tens of ms) */
static uint8_t save_wait;
static uint8_t save_hold;              /* a backup over USB is reading the flash (backup.c): saves wait */
static void save_project(void)
{
    int rc;
    if (seq.playing || seq.req_stop || save_hold) {
        save_wait = 1;
        say(save_hold ? "SAVES AFTER THE BACKUP" : "SAVES WHEN STOPPED", 0);
        return;
    }
    save_wait = 0;
    rc = project_save();
    if (rc)
        warn(rc == -7 ? "MEMORY FULL: NOT SAVED" : "SAVE FAILED", 0);
    else
        say("SAVED", 0);
    if (!rc)
        ui.dirty = 0;
}

/* ============================================================ performance === */
/* PERF: what the FM-1 measures of itself, a window a second: the clock (the core's cycle counter
 * against the 24 MHz timer), the audio load and its peak, dropouts, stall cycles (when switched on),
 * and each stage's share of the CPU (the engine times them: engine.h ENG_PROF_N). PERF TEST plays
 * three patterns of its own (the factory loop, all five parts, a dense worst case) on the factory
 * sound, 1 s to settle and 3 s measured each, and keeps the table; then it puts back the project's
 * patterns, sound, tempo, mutes, chain and song mode. The project itself is never written. */
static const char *const PT_N[3] = {"FACTORY LOOP", "ALL FIVE", "WORST CASE"};
static pattern_t perf_bench[3];
static sound_t perf_snd;

static void perf_window(int force)
{
    uint32_t now = plat_ms(), t = plat_ticks24(), c = plat_cycles(), f = eng_prof_frames, st[3];
    uint32_t dt = t - perf.ticks, dc = c - perf.cyc, df = f - perf.frames, sum = 0;
    float ups;
    int k;
    if (!force && now - perf.t_ms < 1000u)
        return;
    perf.t_ms = now;
    if (perf.have && df) {
        if (plat_cycles_cpu() && dt >= 240u)
            perf.mhz10 = (uint16_t)(dc / (dt / 240u));          /* cycles per (dt / 24) us, x 10 */
        ups = plat_cycles_cpu() ? (float)perf.mhz10 * (100000.0f / 44100.0f) : (float)plat_cycles_hz() / 44100.0f;
        for (k = 0; k < ENG_PROF_N; k++) {
            uint32_t d = eng_prof[k] - perf.prof[k];
            sum += d;
            perf.stage[k] = (uint16_t)((float)d * 1000.0f / ((float)df * ups) + 0.5f);
        }
        perf.cps = plat_cycles_cpu() ? (uint16_t)(sum / df) : 0;
        perf.load = (uint8_t)plat_cpu_pct();
        perf.peak = (uint8_t)plat_cpu_peak_pct();
        if (plat_stalls(st) == 0 && dc)
            for (k = 0; k < 3; k++)
                perf.stall[k] = (uint8_t)((float)(st[k] - perf.st[k]) * 100.0f / (float)dc + 0.5f);
    } else {
        plat_cpu_peak_pct();
    }
    perf.ticks = t;
    perf.cyc = c;
    perf.frames = f;
    for (k = 0; k < ENG_PROF_N; k++)
        perf.prof[k] = eng_prof[k];
    if (plat_stalls(st) == 0)
        for (k = 0; k < 3; k++)
            perf.st[k] = st[k];
    perf.have = 1;
}

/* the test's patterns: 0 the factory loop (909 kick, clap, open hats; 303 A; the break), 1 all five,
 * 2 everything dense */
static void perf_build(void)
{
    /* the tracks in key order (pattern.h): 909 BD SD LT MT HT RS CP CH OH CR RD, 808 ... CB CY OH CH */
    enum { DR_BD, DR_SD, DR_LT, DR_MT, DR_HT, DR_RS, DR_CP, DR_CH, DR_OH, DR_CR, DR_RD };
    enum { D8_BD, D8_SD, D8_LT, D8_MT, D8_HT, D8_RS, D8_CP, D8_CB, D8_CY, D8_OH, D8_CH };
    int i;
    for (i = 0; i < 3; i++) {
        pattern_t *p = &perf_bench[i];
        dpart_t *a = &p->drum[0], *b = &p->drum[1];
        pattern_init(p, 0x3B0u + 977u * (uint32_t)i, 0x5A1u + 613u * (uint32_t)i);
        tb3po_generate(&p->bass[0]);
        if (i)
            tb3po_generate(&p->bass[1]);
        p->brk.steps = 0xFFFFu;
        a->hit[DR_BD][0] = 0x1111u;
        a->hit[DR_CP][0] = 0x1010u;
        a->hit[DR_OH][0] = 0x4444u;
        if (i >= 1) {
            b->hit[D8_BD][0] = 0x1111u;
            b->hit[D8_CP][0] = 0x1010u;
            b->hit[D8_CH][0] = 0x1111u;
            b->hit[D8_OH][0] = 0x4444u;
            b->hit[D8_CB][0] = 0x0808u;
        }
        if (i == 2) {
            a->hit[DR_SD][0] = 0x1010u;
            a->hit[DR_CH][0] = 0xFFFFu;
            a->hit[DR_CR][0] = 0x0001u;
            a->hit[DR_RD][0] = 0x1111u;
            a->hit[DR_LT][0] = 0x4000u;
            b->hit[D8_SD][0] = 0x1010u;
            b->hit[D8_CH][0] = 0xFFFFu;
            b->hit[D8_CY][0] = 0x0101u;
            b->hit[D8_LT][0] = 0x8080u;
        }
    }
}

static void perf_restore(void)
{
    int p;
    seq.pat = perf.pat;
    for (p = 0; p < NPARTS; p++) {
        seq.ppat[p] = perf.ppat[p];
        seq.pcue[p] = 0xFF;
    }
    seq.mute = perf.mute;
    seq.song_on = perf.song_on;
    seq_chain(&seq, perf.ca, perf.cb);
    seq.bpm = perf.bpm;
    engine_apply_sound(&proj.sound);
    engine_motion_enable(1);
    engine_guard_enable(1);
    engine_brk_loops();
}

static void perf_test_start(void)
{
    int p;
    if (perf.test >= 0 && perf.phase != 4)
        return;
    perf.pat = seq.pat;
    for (p = 0; p < NPARTS; p++)
        perf.ppat[p] = seq.ppat[p];
    perf.mute = seq.mute;
    perf.song_on = seq.song_on;
    perf.ca = seq.chain_a;
    perf.cb = seq.chain_b;
    perf.bpm = seq.bpm;
    perf_build();
    if (seq.playing)
        seq_stop(&seq);
    perf.test = 0;
    perf.phase = 0;
    for (p = 0; p < 3; p++)
        perf.res_load[p] = perf.res_cps[p] = perf.res_peak[p] = 0;
}

static void perf_test_abort(void)
{
    seq_stop(&seq);
    perf.phase = 3;
    perf.test = 0;
    say("PERF TEST STOPPED", 0);
}

/* the test, one step a frame (the main loop): the transport changes take a block to land */
static void perf_test_tick(void)
{
    uint32_t now = plat_ms();
    int p;
    if (perf.test < 0 || perf.phase == 4)
        return;
    switch (perf.phase) {
    case 0:                                           /* stopped: swap in the test's patterns and sound */
        if (seq.playing || seq.req_stop)              /* (a pending stop would cancel the start below) */
            return;
        for (p = 0; p < NPARTS; p++) {
            seq.ppat[p] = 0;
            seq.pcue[p] = 0xFF;
        }
        seq.pat = perf_bench;
        seq.mute = 0;
        seq.song_on = 0;
        seq_chain(&seq, 0, 0);
        seq.bpm = 125.0f;
        engine_sound_defaults(&perf_snd);
        engine_apply_sound(&perf_snd);
        engine_motion_enable(0);
        engine_guard_enable(0);
        engine_brk_loops();
        seq_start(&seq);
        perf.phase = 1;
        perf.test_t0 = now;
        break;
    case 1:                                           /* settle on the scenario's pattern */
        if (!seq.playing && now - perf.test_t0 > 200u) {
            perf_test_abort();
            return;
        }
        if (now - perf.test_t0 >= 1000u && seq.ppat[PART_909] == perf.test) {
            perf_window(1);
            perf.phase = 2;
            perf.test_t0 = now;
        }
        break;
    case 2:                                           /* measure 3 s */
        if (!seq.playing) {
            perf_test_abort();
            return;
        }
        if (now - perf.test_t0 >= 3000u) {
            int k;
            uint32_t sum = 0;
            perf_window(1);
            for (k = 0; k < ENG_PROF_N; k++)
                sum += perf.stage[k];
            perf.res_load[perf.test] = (uint16_t)sum;
            perf.res_peak[perf.test] = perf.peak;
            perf.res_cps[perf.test] = perf.cps;
            if (++perf.test < 3) {
                seq_cue(&seq, perf.test);
                perf.phase = 1;
                perf.test_t0 = now;
            } else {
                seq_stop(&seq);
                perf.phase = 3;
            }
        }
        break;
    default:                                          /* put everything back once stopped */
        if (seq.playing || seq.req_stop)
            return;
        perf_restore();
        perf.phase = 4;
        if (perf.test == 3) {
            perf.test = PT_DONE;
            say("PERF TEST DONE", 0);
        } else {
            perf.test = PT_IDLE;
        }
        break;
    }
}

/* knob acceleration by speed: a slow turn is one step a detent (fine detail), a quick one up to 8,
 * so a fast half turn sweeps 0-127. Several detents in one read are a fast turn too. Small ranges
 * stay gentler; switches and lists never get here (turn_ref steps them one at a time). */
static uint8_t accel_off;              /* the host simulator's "spin": exact steps */
static int32_t accel(int role, int32_t s, int range)
{
    uint32_t now = plat_ms(), dt = now - ui.enc_t[role], a = (uint32_t)(s < 0 ? -s : s), m;
    ui.enc_t[role] = now;
    if (!a)
        return s;
    if (a > 1)
        dt /= a;                                      /* per detent */
    ui.enc_run[role] = (uint8_t)(dt < 60u ? (ui.enc_run[role] + a > 255u ? 255u : ui.enc_run[role] + a) : a);
    if (range <= 24 || accel_off || ui.enc_run[role] < 4u)
        return s;                                     /* a few clicks, however quick: one each */
    m = dt < 12u ? 8u : dt < 25u ? 5u : dt < 45u ? 3u : 1u;
    if (range < 100 && m > 3u)
        m = 3u;
    if (range > 150 && m > 1u)
        m *= 2u;                                      /* tempo and the other wide ones, when quick */
    return s * (int32_t)m;
}

/* HOME tapped in time on the home view (X0X: HOME + SEQ): from the third tap in a row, the tempo, from the last four gaps; a pause
 * of two seconds starts over. Playing, each of those taps also takes every part to the nearest
 * quarter (seq_sync), so the beat lands on the tap. One or two taps change nothing: a stray press, or
 * the first two of a count-in, leave the tempo and the beat alone. Acts on the press, for timing. */
#define TAP_MIN 3
#define TAP_RESET 2000u
#define TAP_N 5
static void tap_tempo(void)
{
    static uint32_t t[TAP_N];
    static uint8_t n;
    uint32_t now = plat_ms();
    int i;
    if (seq.ext) {
        warn("TEMPO: FOLLOWING MIDI CLOCK", 0);
        return;
    }
    if (n && now - t[n - 1] > TAP_RESET)
        n = 0;
    if (n == TAP_N) {
        for (i = 1; i < TAP_N; i++)
            t[i - 1] = t[i];
        n--;
    }
    t[n++] = now;
    ui.touched = 4;                                   /* the TEMPO readout */
    ui.touch_until = now + 900u;
    if (n < TAP_MIN)
        return;
    if (seq.playing)
        seq_sync(&seq);
    if (now > t[0]) {
        float bpm = 60000.0f * (float)(n - 1) / (float)(now - t[0]);
        bpm = bpm < 60.0f ? 60.0f : bpm > 200.0f ? 200.0f : bpm;   /* AMEN-1: 60-200 (SPEC.md 6) */
        seq.bpm = (float)(int)(bpm + 0.5f);
        mark_dirty();
    }
}

/* ================================================================== drawing === */
#define HDR_H 20
#define MAIN_Y 20
#define BAND_H 69                     /* the main area: two bands of 69 (the knob row takes the 6 below) */
#define KNOB_Y 158
#define KNOB_H 82

static uint32_t blit_hash[4];
static uint32_t cv_hash(void)
{
    uint32_t i, h = 2166136261u, n = cv_w * cv_h;
    for (i = 0; i < n; i++)
        h = (h ^ cv_px[i]) * 16777619u;
    return h ^ (cv_w << 16) ^ cv_h;
}
static void cv_commit(int region, uint32_t x, uint32_t y)
{
    uint32_t h = cv_hash();
    if (h != blit_hash[region]) {
        blit_hash[region] = h;
        cv_blit(x, y);
    }
}

/* the main area sends only the rectangle that changed: the panel has no tearing-effect line the
 * FM-1 can see, so a transfer the panel's refresh overtakes shows half old, half new. The whole
 * area is 69 KB, 18 ms at 30 MHz, longer than a refresh, so every playhead step sheared; the two
 * columns a step changes are ~3 ms. Rows and 8-pixel column blocks are hashed against the last
 * frame sent; the changed rectangle is packed to the front of the canvas (it is rebuilt every
 * frame) and sent as one transfer. blit_hash[region] == 0 (a reset) sends it all. */
#define MAIN_ROWS (2 * BAND_H)
#define MAIN_COLB (240 / 8)
static uint32_t main_rowh[MAIN_ROWS], main_colh[MAIN_COLB];
static void cv_commit_rect(int region, uint32_t x, uint32_t y)
{
    uint32_t rowh[MAIN_ROWS], colh[MAIN_COLB], r, c, r0 = MAIN_ROWS, r1 = 0, c0 = MAIN_COLB, c1 = 0, w, h, k;
    for (c = 0; c < MAIN_COLB; c++)
        colh[c] = 2166136261u;
    for (r = 0; r < MAIN_ROWS; r++) {
        const uint16_t *q = cv_px + r * 240u;
        uint32_t hr = 2166136261u;
        for (c = 0; c < MAIN_COLB; c++) {
            uint32_t hc = colh[c];
            for (k = 0; k < 8u; k++) {
                hr = (hr ^ q[k]) * 16777619u;
                hc = (hc ^ q[k]) * 16777619u;
            }
            colh[c] = hc;
            q += 8;
        }
        rowh[r] = hr;
    }
    if (!blit_hash[region]) {                         /* after a reset: all of it */
        r0 = c0 = 0;
        r1 = MAIN_ROWS - 1;
        c1 = MAIN_COLB - 1;
    } else {
        for (r = 0; r < MAIN_ROWS; r++)
            if (rowh[r] != main_rowh[r]) {
                if (r0 == MAIN_ROWS)
                    r0 = r;
                r1 = r;
            }
        for (c = 0; c < MAIN_COLB; c++)
            if (colh[c] != main_colh[c]) {
                if (c0 == MAIN_COLB)
                    c0 = c;
                c1 = c;
            }
        if (r0 == MAIN_ROWS || c0 == MAIN_COLB)
            return;                                     /* nothing changed */
    }
    blit_hash[region] = 1;
    for (r = 0; r < MAIN_ROWS; r++)
        main_rowh[r] = rowh[r];
    for (c = 0; c < MAIN_COLB; c++)
        main_colh[c] = colh[c];
    w = (c1 - c0 + 1u) * 8u;
    h = r1 - r0 + 1u;
    for (r = 0; r < h; r++) {                         /* pack: the destination never passes the source */
        const uint16_t *src = cv_px + (r0 + r) * 240u + c0 * 8u;
        uint16_t *dst = cv_px + r * w;
        for (k = 0; k < w; k++)
            dst[k] = src[k];
    }
    lcd_blit(x + c0 * 8u, y + r0, w, h, cv_px);
}

static uint16_t blend(uint16_t a, uint16_t b, int t)  /* a..b, t of 16 */
{
    int r = ((a >> 11) * (16 - t) + (b >> 11) * t) >> 4, g = (((a >> 5) & 63) * (16 - t) + ((b >> 5) & 63) * t) >> 4,
        bl = ((a & 31) * (16 - t) + (b & 31) * t) >> 4;
    return (uint16_t)((r << 11) | (g << 5) | bl);
}
static uint16_t dim(uint16_t c, int t) { return blend(C_BG, c, t); }

static int32_t tw(const felucca_font_t *f, const char *s) { return text_w(f, s); }

/* a font's capital line: the first and last rows of 'H' (rounded half coverage), measured
 * once from the glyph bitmap, so text is centred on what the eye sees rather than on the
 * font's cell (which differs per face and size) */
typedef struct { const felucca_font_t *f; int8_t top, bot; } capm_t;
static capm_t capm[6];
static const capm_t *caps(const felucca_font_t *f)
{
    int i;
    for (i = 0; i < 6 && capm[i].f; i++)
        if (capm[i].f == f)
            return &capm[i];
    if (i == 6)
        i = 5;
    {
        uint32_t gi = ((uint32_t)'H' <= f->last ? 'H' : '0') - f->first, w = f->bw[gi], bpr = (w + 1u) / 2u, x, y;
        const uint8_t *gd = f->data + f->off[gi];
        int top = -1, bot = 0;
        for (y = 0; y < f->h; y++)
            for (x = 0; x < w; x++) {
                uint32_t a = gd[y * bpr + x / 2u];
                a = (x & 1u) ? (a & 15u) : (a >> 4);
                if (a >= 8u) {
                    if (top < 0)
                        top = (int)y;
                    bot = (int)y;
                }
            }
        capm[i].f = f;
        capm[i].top = (int8_t)(top < 0 ? 0 : top);
        capm[i].bot = (int8_t)bot;
    }
    return &capm[i];
}
/* parts of a line ("A 909 GR", "B 909 FL") with a real gap between them: a proportional face's
 * space is too narrow to separate them. A NULL ends the list. */
static int32_t segs(int32_t x, int32_t y, const felucca_font_t *f, uint16_t c, int32_t gap, const char *a,
                    const char *b, const char *d, const char *e)
{
    const char *p[4] = {a, b, d, e};
    int i;
    for (i = 0; i < 4 && p[i]; i++)
        x = cv_text(x, y, f, p[i], c) + gap;
    return x;
}

/* the y to draw f at so its capitals sit centred in [y0, y0 + h) */
static int32_t vc(const felucca_font_t *f, int32_t y0, int32_t h)
{
    const capm_t *m = caps(f);
    int32_t ch = m->bot - m->top + 1;
    return y0 + (h - ch + 1) / 2 - m->top;
}
/* the y to draw g at so its baseline matches f drawn at y */
static int32_t base_y(const felucca_font_t *f, int32_t y, const felucca_font_t *g)
{
    return y + caps(f)->bot - caps(g)->bot;
}
static void text_c(int32_t cx, int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    cv_text(cx - tw(f, s) / 2, y, f, s, c);
}
static void text_r(int32_t rx, int32_t y, const felucca_font_t *f, const char *s, uint16_t c)
{
    cv_text(rx - tw(f, s), y, f, s, c);
}

/* ---- anti-aliased shapes. Coverage is 0..16; a pixel is blended over what is there. ---- */
static void px_blend(int32_t x, int32_t y, uint16_t c, uint32_t a)
{
    uint16_t *q;
    uint32_t bg;
    y += cv_oy;
    if ((uint32_t)x >= cv_w || y < cv_y0 || y >= cv_y1 || !a)
        return;
    q = &cv_px[(uint32_t)y * cv_w + (uint32_t)x];
    if (a >= 16u) {
        *q = swap16(c);
        return;
    }
    bg = swap16(*q);
    *q = swap16((uint32_t)(((((c >> 11) * a + (bg >> 11) * (16u - a)) >> 4) << 11) |
                           (((((c >> 5) & 63u) * a + ((bg >> 5) & 63u) * (16u - a)) >> 4) << 5) |
                           (((c & 31u) * a + (bg & 31u) * (16u - a)) >> 4)));
}

/* corner coverage of a radius-r quarter circle, pixel (x, y) of the r x r corner square,
 * 4 x 4 supersampled; and of its 1-px ring (for outlines). Built once. */
#define RMAX 8
static uint8_t corner_fill[RMAX + 1][RMAX][RMAX], corner_ring[RMAX + 1][RMAX][RMAX];
static void corners_init(void)
{
    int r, x, y, sx, sy;
    for (r = 1; r <= RMAX; r++)
        for (y = 0; y < r; y++)
            for (x = 0; x < r; x++) {
                int in = 0, ring = 0;
                for (sy = 0; sy < 4; sy++)
                    for (sx = 0; sx < 4; sx++) {
                        float dx = (float)r - ((float)x + (sx + 0.5f) / 4.0f);
                        float dy = (float)r - ((float)y + (sy + 0.5f) / 4.0f);
                        float d2 = dx * dx + dy * dy;
                        if (d2 <= (float)(r * r)) {
                            in++;
                            if (d2 >= (float)((r - 1) * (r - 1)))
                                ring++;
                        }
                    }
                corner_fill[r][y][x] = (uint8_t)in;
                corner_ring[r][y][x] = (uint8_t)ring;
            }
}

/* a filled rounded rectangle; r is clamped to fit */
static void rbox(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint16_t c)
{
    int32_t i, j;
    if (w <= 0 || h <= 0)
        return;
    if (r > w / 2)
        r = w / 2;
    if (r > h / 2)
        r = h / 2;
    if (r > RMAX)
        r = RMAX;
    if (r < 1) {
        cv_rect(x, y, w, h, c);
        return;
    }
    cv_rect(x + r, y, w - 2 * r, h, c);
    cv_rect(x, y + r, r, h - 2 * r, c);
    cv_rect(x + w - r, y + r, r, h - 2 * r, c);
    for (j = 0; j < r; j++)
        for (i = 0; i < r; i++) {
            uint32_t a = corner_fill[r][j][i];
            px_blend(x + i, y + j, c, a);
            px_blend(x + w - 1 - i, y + j, c, a);
            px_blend(x + i, y + h - 1 - j, c, a);
            px_blend(x + w - 1 - i, y + h - 1 - j, c, a);
        }
}

/* a 1-px rounded outline */
static void rframe(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint16_t c)
{
    int32_t i, j;
    if (r > w / 2)
        r = w / 2;
    if (r > h / 2)
        r = h / 2;
    if (r > RMAX)
        r = RMAX;
    if (r < 1)
        r = 1;
    cv_rect(x + r, y, w - 2 * r, 1, c);
    cv_rect(x + r, y + h - 1, w - 2 * r, 1, c);
    cv_rect(x, y + r, 1, h - 2 * r, c);
    cv_rect(x + w - 1, y + r, 1, h - 2 * r, c);
    for (j = 0; j < r; j++)
        for (i = 0; i < r; i++) {
            uint32_t a = corner_ring[r][j][i];
            px_blend(x + i, y + j, c, a);
            px_blend(x + w - 1 - i, y + j, c, a);
            px_blend(x + i, y + h - 1 - j, c, a);
            px_blend(x + w - 1 - i, y + h - 1 - j, c, a);
        }
}

/* the radius that suits a box of height h: soft, never round */
static int32_t rad_of(int32_t h) { return h >= 30 ? 6 : h >= 18 ? 4 : h >= 9 ? 3 : 2; }
static void box(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) { rbox(x, y, w, h, rad_of(h < w ? h : w), c); }
static void frame(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) { rframe(x, y, w, h, rad_of(h < w ? h : w), c); }

/* an anti-aliased disc of radius r (float) at (cx, cy) */
static void disc(float cx, float cy, float r, uint16_t c)
{
    /* row by row: inside (r - 0.5) a pixel is covered, outside (r + 0.5) it is not, so only the rim
     * needs its distance (the same pixels as measuring every one, at a fraction of the square roots) */
    int32_t y0 = (int32_t)fm_floorf(cy - r - 1.0f), y1 = (int32_t)(cy + r + 1.0f), x, y;
    float ri = r - 0.5f, ro = r + 0.5f, ri2 = ri > 0.0f ? ri * ri : -1.0f, ro2 = ro * ro;
    for (y = y0; y <= y1; y++) {
        float dy = (float)y + 0.5f - cy, dy2 = dy * dy, xo, xi;
        int32_t x0, x1;
        if (dy2 >= ro2)
            continue;
        xo = fm_sqrtf(ro2 - dy2);
        xi = ri2 > dy2 ? fm_sqrtf(ri2 - dy2) : -1.0f;
        x0 = (int32_t)fm_floorf(cx - xo);
        x1 = (int32_t)fm_floorf(cx + xo);
        for (x = x0; x <= x1; x++) {
            float dx = (float)x + 0.5f - cx;
            if (dx < xi && dx > -xi)
                px_blend(x, y, c, 16u);
            else {
                float a = fm_clampf(r - fm_sqrtf(dx * dx + dy2) + 0.5f, 0.0f, 1.0f);
                px_blend(x, y, c, (uint32_t)(a * 16.0f + 0.5f));
            }
        }
    }
}
static void dot(int32_t x, int32_t y, int32_t r, uint16_t c) { disc((float)x + 0.5f, (float)y + 0.5f, (float)r + 0.3f, c); }

/* atan2 in turns, 0..1 from +x going clockwise on screen (y down) */
static float turns(float y, float x)
{
    float ax = fm_fabsf(x), ay = fm_fabsf(y), a = ax < ay ? ax / (ay + 1e-9f) : ay / (ax + 1e-9f), s = a * a, r;
    r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;   /* atan on [0, 1] */
    if (ay > ax)
        r = 1.57079637f - r;
    if (x < 0.0f)
        r = FM_PI - r;
    if (y < 0.0f)
        r = FM_TWO_PI - r;
    return r * (1.0f / FM_TWO_PI);
}

/* a knob: a 270-degree track from 7:30 to 4:30, thickness th, anti-aliased, round ends; the
 * value filled from the start (or from the top, for a bipolar value) and a round handle */
static void arc(int32_t cx, int32_t cy, int32_t r, float v, uint16_t track, uint16_t fill, int bipolar)
{
    const float th = 3.4f, a0 = 0.375f, sweep = 0.75f;  /* start at 135 degrees, in turns */
    float ro = (float)r, ri = ro - th, rm = ro - th * 0.5f, fx = (float)cx + 0.5f, fy = (float)cy + 0.5f;
    float lo = bipolar ? (v < 0.5f ? v : 0.5f) : 0.0f, hi = bipolar ? (v < 0.5f ? 0.5f : v) : v;
    int32_t x, y;
    v = fm_clampf(v, 0.0f, 1.0f);
    for (y = -r - 1; y <= r + 1; y++)
        for (x = -r - 1; x <= r + 1; x++) {
            float dx = (float)x + 0.5f - 0.5f, dy = (float)y + 0.5f - 0.5f, d = fm_sqrtf(dx * dx + dy * dy), t, a;
            a = fm_clampf(ro + 0.5f - d, 0.0f, 1.0f) * fm_clampf(d - ri + 0.5f, 0.0f, 1.0f);
            if (a <= 0.0f)
                continue;
            t = turns(dy, dx) - a0;
            if (t < 0.0f)
                t += 1.0f;
            t /= sweep;
            if (t > 1.0f)
                continue;                              /* the gap at the bottom; the caps close it */
            px_blend(cx + x, cy + y, (t >= lo && t <= hi) ? fill : track, (uint32_t)(a * 16.0f + 0.5f));
        }
    {   /* round ends: the track's, then the fill's, then the handle */
        float e0 = (a0) * FM_TWO_PI, e1 = (a0 + sweep) * FM_TWO_PI, ev = (a0 + sweep * v) * FM_TWO_PI;
        float el = (a0 + sweep * lo) * FM_TWO_PI;
        disc(fx + fm_cosf(e0) * rm - 0.5f, fy + fm_sinf(e0) * rm - 0.5f, th * 0.5f, lo <= 0.0f && hi > 0.0f ? fill : track);
        disc(fx + fm_cosf(e1) * rm - 0.5f, fy + fm_sinf(e1) * rm - 0.5f, th * 0.5f, hi >= 1.0f ? fill : track);
        if (hi > lo)
            disc(fx + fm_cosf(el) * rm - 0.5f, fy + fm_sinf(el) * rm - 0.5f, th * 0.5f, fill);
        disc(fx + fm_cosf(ev) * rm - 0.5f, fy + fm_sinf(ev) * rm - 0.5f, th * 0.5f + 1.3f, C_BG);
        disc(fx + fm_cosf(ev) * rm - 0.5f, fy + fm_sinf(ev) * rm - 0.5f, th * 0.5f + 0.6f, C_INK);
    }
}

static void play_icon(int32_t x, int32_t y, uint16_t c)
{
    int32_t i, j;
    for (j = 0; j < 11; j++)                           /* a triangle, edges anti-aliased */
        for (i = 0; i < 9; i++) {
            float fy = (float)j + 0.5f - 5.5f, fx = (float)i + 0.5f;
            float edge = 8.0f - fx - fm_fabsf(fy) * 1.3f;
            float a = fm_clampf(edge * 0.7f + 0.5f, 0.0f, 1.0f) * fm_clampf(fx + 0.5f, 0.0f, 1.0f);
            px_blend(x + i, y + j, c, (uint32_t)(a * 16.0f + 0.5f));
        }
}

/* PERF: the live window, or the test's progress and table */
static char *put_pct10(char *q, int v)                /* 123 -> "12.3%" */
{
    q = put_i(q, v / 10);
    *q++ = '.';
    q = put_i(q, v % 10);
    return put_s(q, "%");
}
static void draw_perf(int band)
{
    static const char *const SN[ENG_PROF_N] = {"909", "808", "303A", "303B", "BREAK", "FX", "MASTER", "SEQ"};
    char t[40], *q;
    int k;
    if (band == 0) {
        q = put_s(t, "CLOCK ");
        if (perf.mhz10) {
            q = put_i(q, perf.mhz10 / 10);
            put_s(q, " MHz");
        } else
            put_s(q, plat_cycles_cpu() ? "..." : "? (NO CYCLE COUNTER)");
        cv_text(4, 2, &FONT_B, t, C_INK);
        q = put_i(t, plat_sysvdd_mv() / 1000);        /* SYSVDD / VDC14 as X0X set them (fm1_sys.h), under the cores */
        *q++ = '.';
        q = put_i(q, plat_sysvdd_mv() / 10 % 100);
        q = put_i(put_s(q, " / "), plat_vdc14_mv() / 1000);
        *q++ = '.';
        q = put_i(q, plat_vdc14_mv() / 10 % 100);
        put_s(q, "V");
        text_r(236, 14, &FONT_XS, t, C_DIM);
        if (plat_cpu2_on())                           /* the cores: one after the second gave up (fm1-x0x#10) */
            text_r(236, 4, &FONT_XS, "2 CORES", C_GRAY);
        else {
            q = put_s(t, "1 CORE");
            if (plat_cpu2_gave_up() == 1)
                put_i(put_s(q, ": BAD READS "), (int)plat_cpu2_bad());
            else if (plat_cpu2_gave_up() == 2)
                put_s(q, ": 2ND TIMED OUT");
            else if (plat_cpu2_gave_up() == 3)
                put_s(q, " TILL POWER-OFF");
            else if (proj.set.one_core)
                put_s(q, " (GLO)");
            text_r(236, 4, &FONT_XS, t, plat_cpu2_gave_up() ? C_WARN : C_GRAY);
        }
        if (perf.test >= 0) {
            int done = perf.phase == 4;
            q = put_s(t, done ? "PERF TEST DONE" : "PERF TEST ");
            if (!done) {
                q = put_i(q, perf.test + 1);
                q = put_s(q, "/3  ");
                put_s(q, PT_N[perf.test < 3 ? perf.test : 2]);
            }
            cv_text(4, 24, &FONT_S, t, done ? C_HI : C_AMB);
            if (!done)
                cv_text(4, 46, &FONT_XS, "HOME OR PLAY: STOP", C_DIM);
            else
                cv_text(4, 46, &FONT_XS, "SHARE OF THE CPU (PEAK)  CYCLES / SAMPLE", C_DIM);
            return;
        }
        q = put_s(t, "LOAD ");
        q = put_i(q, perf.load);
        q = put_s(q, "%  PEAK ");
        q = put_i(q, perf.peak);
        q = put_s(q, "%  DROPOUTS ");
        put_i(q, (int)plat_xruns());
        cv_text(4, 24, &FONT_S, t, C_HI);
        if (perf.stalls_on) {
            q = put_s(t, "STALLS  FETCH ");
            q = put_i(q, perf.stall[0]);
            q = put_s(q, "%  READ ");
            q = put_i(q, perf.stall[1]);
            q = put_s(q, "%  WRITE ");
            put_s(put_i(q, perf.stall[2]), "%");
        } else
            put_s(t, "STALLS OFF (KNOB 1)");
        cv_text(4, 46, &FONT_XS, t, perf.stalls_on ? C_GRAY : C_DIM);
        if (!perf.stalls_on && plat_irq_stack_size()) {   /* the interrupts' 8 KiB: the deepest so far */
            q = put_s(t, "IRQ STACK ");
            q = put_i(q, (int)plat_irq_stack_used());
            q = put_s(q, " / ");
            put_s(put_i(q, (int)plat_irq_stack_size()), " B");
            text_r(236, 46, &FONT_XS, t, plat_irq_stack_used() * 4u > plat_irq_stack_size() * 3u ? C_WARN : C_GRAY);
        }
        return;
    }
    if (perf.test >= 0) {                             /* the table, so far */
        for (k = 0; k < 3; k++) {
            int y = k * 14 + 2;
            cv_text(4, y, &FONT_S, PT_N[k], perf.test == k && perf.phase != 4 ? C_AMB : C_GRAY);
            if (!perf.res_load[k])
                continue;
            q = put_pct10(t, perf.res_load[k]);
            q = put_s(q, " (");
            q = put_i(q, perf.res_peak[k]);
            put_s(q, "%)");
            cv_text(112, y, &FONT_S, t, C_INK);
            if (perf.res_cps[k]) {
                put_i(t, perf.res_cps[k]);
                text_r(236, y, &FONT_S, t, C_HI);
            }
        }
        if (perf.phase == 4)
            cv_text(4, 50, &FONT_XS, "GLO > PERF TEST: AGAIN", C_DIM);
        if (plat_irq_stack_size()) {                 /* the interrupts' stack, the deepest so far (after the test too) */
            q = put_s(t, "IRQ STACK ");
            q = put_i(q, (int)plat_irq_stack_used());
            q = put_s(q, " / ");
            put_s(put_i(q, (int)plat_irq_stack_size()), " B");
            text_r(236, 50, &FONT_XS, t, plat_irq_stack_used() * 4u > plat_irq_stack_size() * 3u ? C_WARN : C_GRAY);
        }
        return;
    }
    for (k = 0; k < ENG_PROF_N; k++) {                /* each stage's share of the CPU */
        int x = (k & 1) * 118 + 4, y = (k >> 1) * 12;
        cv_text(x, y, &FONT_XS, SN[k], C_GRAY);
        put_pct10(t, perf.stage[k]);
        text_r(x + 108, y, &FONT_XS, t, C_INK);
    }
    {
        uint32_t c[5];
        if (plat_last_crash(c)) {                     /* a crash since power-on: its red screen's numbers, to photograph */
            q = put_hex(put_s(t, "CRASH  PC "), c[1], 8);
            put_hex(put_s(q, "  RA "), c[4], 8);
            cv_text(4, 46, &FONT_XS, t, C_WARN);
            q = put_hex(put_s(t, "EMU "), c[2], 8);
            put_hex(put_s(q, "  DBG "), c[3], 8);
            cv_text(4, 56, &FONT_XS, t, C_WARN);
        } else {
            if (perf.cps) {
                q = put_s(t, "RENDER ");
                q = put_i(q, perf.cps);
                put_s(q, " CYCLES / SAMPLE");
                cv_text(4, 44, &FONT_XS, t, C_GRAY);
            }
            cv_text(4, 55, &FONT_XS, "GLO > PERF TEST", C_DIM);
        }
    }
    q = put_s(t, engine_guard_active() ? "GUARD ON  " : "GUARD ");   /* the overload guard: engaged, times */
    put_s(put_i(q, (int)eng_guard_count), "x");
    text_r(236, 55, &FONT_XS, t, engine_guard_active() ? C_AMB : C_DIM);
}


/* ================================================================ AMEN-1 === */
static uint16_t mode_col(void) { return ui.mode == M_SYNTH ? C_SYNTH : C_DRUM; }
static int perf_testing(void) { return perf.test >= 0 && perf.phase != 4; }

/* a name in capitals (the engines' own are mixed case) */
static const char *caps_of(const char *n)
{
    static char t[2][16];
    static int w;
    char *q = t[w ^= 1];
    int i;
    for (i = 0; n[i] && i < 15; i++)
        q[i] = (char)(n[i] >= 'a' && n[i] <= 'z' ? n[i] - 32 : n[i]);
    q[i] = 0;
    return q;
}
static int same_ci(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) {
        char x = (char)(*a >= 'a' && *a <= 'z' ? *a - 32 : *a), y = (char)(*b >= 'a' && *b <= 'z' ? *b - 32 : *b);
        if (x != y)
            return 0;
    }
    return *a == *b;
}

/* ------------------------------------------------------------- the sound --- */
static int pget(int t, int v, int i) { return proj.sound.v[t][v][i]; }
static void pset(int t, int v, int i, int val)
{
    const x0x_param_t *d = engine_param(t, v, i);
    if (!d)
        return;
    val = val < 0 ? 0 : val > d->max ? d->max : val;
    if (proj.sound.v[t][v][i] == val)
        return;
    proj.sound.v[t][v][i] = (uint8_t)val;
    engine_set(t, v, i, val);
    if (t == T_MST && i == MST_COMP1)                 /* the one-knob macros: the details they set */
        master_comp1_pots(val, &proj.sound.v[T_MST][0][MST_THRESH], &proj.sound.v[T_MST][0][MST_RATIO],
                          &proj.sound.v[T_MST][0][MST_MAKEUP]);
    else if (t == T_MST && i == MST_DJF && !proj.sound.v[T_MST][0][MST_FTYPE])
        master_djf_pots(val, &proj.sound.v[T_MST][0][MST_MODE], &proj.sound.v[T_MST][0][MST_CUTOFF]);
    if (t == T_MIX && (i == MX_LEVEL || i >= MX_FILT) && (v == PART_909 || v == PART_808 || v == PART_303A || v == PART_BRK)) {
        int twin = v == PART_909 ? PART_808 : v == PART_808 ? PART_909 : v == PART_303A ? PART_BRK : PART_303A;
        if (proj.sound.v[T_MIX][twin][i] != val) {    /* AMEN-1: a track is both its machines (909 and 808;
                                                       * ACID and the synth): the one not playing follows */
            proj.sound.v[T_MIX][twin][i] = (uint8_t)val;
            engine_set(T_MIX, twin, i, val);
        }
    }
    if (t == T_MST && i == MST_FTYPE) {               /* AMEN-1: as master_set */
        if (!val)
            master_djf_pots(proj.sound.v[T_MST][0][MST_DJF], &proj.sound.v[T_MST][0][MST_MODE], &proj.sound.v[T_MST][0][MST_CUTOFF]);
        else
            proj.sound.v[T_MST][0][MST_MODE] = (uint8_t)val;
    }
    mark_dirty();
}
/* the first of names (a NULL ends them) the voice has and the mask does not hold yet, -1 none */
static int find_param(int t, int v, const char *const *names, uint32_t *used)
{
    int n = engine_nparams(t, v), i;
    for (; *names; names++)
        for (i = 0; i < n && i < 32; i++)
            if (!(*used & (1u << i)) && same_ci(engine_param(t, v, i)->name, *names)) {
                *used |= 1u << i;
                return i;
            }
    return -1;
}

/* ------------------------------------------------------------- the knobs --- */
enum { K_NONE, K_PARAM, K_SEND, K_TEMPO, K_SWING, K_SOON, K_GLO, K_STALLS, K_SYN, K_HARM };
typedef struct {
    uint8_t kind, t, v, i, i2;         /* K_SEND: i the reverb send, i2 the delay send */
    const char *label;                 /* 0: the parameter's own name */
} knob_t;
#define KN(k, t, v, i, i2, l) ((knob_t){(k), (t), (v), (i), (i2), (l)})
#define KNONE KN(K_NONE, 0, 0, 0, 0, 0)

static void voice_knob(knob_t *k, int t, int v, const char *const *names, uint32_t *used, const char *label)
{
    int i = find_param(t, v, names, used);
    *k = i < 0 ? KNONE : KN(K_PARAM, t, v, i, 0, label);
}

static void page_knobs(knob_t k[4])
{
    static const char *const LEVEL[] = {"Level", 0}, *const PAN[] = {"Pan", 0}, *const REV[] = {"Rev", 0},
                             *const DLY[] = {"Dly", 0}, *const TUNE[] = {"Tune", 0},
                             *const DECAY[] = {"Decay", "Tail", 0}, *const TONE[] = {"Tone", "Attack", "Tail", "Drive", 0},
                             *const CHAR[] = {"Snappy", "P.Dpth", "Sound", "Drive", 0};
    int t = kit_target(), v = veng(ui.voice), i;
    uint32_t used = 0;
    for (i = 0; i < 4; i++)
        k[i] = KNONE;
    switch (ui.page) {
    case P_HOME:
        if (ui.mode == M_DRUM) {
            int r, d;
            voice_knob(&k[0], t, v, LEVEL, &used, "LEVEL");
            voice_knob(&k[1], t, v, PAN, &used, "PAN");
            r = find_param(t, v, REV, &used);
            d = find_param(t, v, DLY, &used);
            if (r >= 0 && d >= 0)
                k[2] = KN(K_SEND, t, v, r, d, "SEND");
            k[3] = KN(K_TEMPO, 0, 0, 0, 0, "TEMPO");
        } else if (!syn_acid()) {
            for (i = 0; i < 4; i++)
                k[i] = KN(K_SYN, 0, 0, sflav()->macro[i], 0, 0);
        } else {
            k[0] = KN(K_PARAM, T_303, 0, 0, 0, "CUTOFF");
            k[1] = KN(K_PARAM, T_303, 0, 1, 0, "RESO");
            k[2] = KN(K_PARAM, T_303, 0, 2, 0, "ENV MOD");
            k[3] = KN(K_PARAM, T_303, 0, 3, 0, "DECAY");
        }
        break;
    case P_EDIT:
        if (ui.mode == M_DRUM) {
            voice_knob(&k[0], t, v, TUNE, &used, 0);
            voice_knob(&k[1], t, v, DECAY, &used, 0);
            voice_knob(&k[2], t, v, TONE, &used, 0);
            voice_knob(&k[3], t, v, CHAR, &used, 0);
        } else if (!syn_acid()) {
            for (i = 0; i < 3; i++)
                k[i] = KN(K_SYN, 0, 0, sflav()->edit[i], 0, 0);
            k[3] = KN(K_SEND, T_MIX, PART_BRK, MX_REV, MX_DLY, "SEND");
        } else {
            k[0] = KN(K_PARAM, T_303, 0, 4, 0, "ACCENT");
            k[1] = KN(K_PARAM, T_303, 0, 8, 0, "DRIVE");
            k[2] = KN(K_PARAM, T_303, 0, 10, 0, "SLIDE");
            k[3] = KN(K_SEND, T_MIX, PART_303A, MX_REV, MX_DLY, "SEND");
        }
        break;
    case P_SEQ:
    case P_MUTE:
        k[0] = KN(K_SWING, 0, 0, 0, 0, "SWING");
        k[3] = KN(K_TEMPO, 0, 0, 0, 0, "TEMPO");
        break;
    case P_ENV:
        for (i = 0; i < 4; i++)
            k[i] = syn_acid() ? KN(K_SOON, 0, 0, 0, 0, SP_HOST[i].label) : KN(K_SYN, 0, 0, SP_ATK + i, 0, 0);
        break;
    case P_LFO:
        k[0] = syn_acid() ? KN(K_SOON, 0, 0, 0, 0, "RATE") : KN(K_SYN, 0, 0, SP_LRATE, 0, 0);
        k[1] = syn_acid() ? KN(K_SOON, 0, 0, 0, 0, "DEPTH") : KN(K_SYN, 0, 0, SP_LDEPTH, 0, 0);
        k[2] = syn_acid() ? KN(K_SOON, 0, 0, 0, 0, "TARGET") : KN(K_SYN, 0, 0, SP_LDEST, 0, 0);
        k[3] = syn_acid() ? KN(K_SOON, 0, 0, 0, 0, "VOICES") : KN(K_SYN, 0, 0, SP_MONO, 0, 0);
        break;
    case P_ARP:
        k[0] = syn_acid() ? KN(K_SOON, 0, 0, 0, 0, "ARP") : KN(K_HARM, 0, 0, 4, 0, "ARP");
        k[1] = syn_acid() ? KN(K_SOON, 0, 0, 0, 0, "RATE") : KN(K_HARM, 0, 0, 5, 0, "RATE");
        k[2] = syn_acid() ? KN(K_SOON, 0, 0, 0, 0, "CHORD") : KN(K_HARM, 0, 0, 3, 0, "CHORD");
        k[3] = syn_acid() ? KN(K_SOON, 0, 0, 0, 0, "HOLD") : KN(K_HARM, 0, 0, 6, 0, "HOLD");
        break;
    case P_SCALE:
        k[0] = KN(K_HARM, 0, 0, 0, 0, "KEY");
        k[1] = KN(K_HARM, 0, 0, 1, 0, "SCALE");
        k[2] = KN(K_HARM, 0, 0, 2, 0, "MODE");
        break;
    case P_FX:
        switch (ui.fx) {
        case FX_TRACK: {                              /* the mode's track: its own insert, and its level */
            int p = ui.mode == M_DRUM ? kit() : syn_acid() ? PART_303A : PART_BRK;
            k[0] = KN(K_PARAM, T_MIX, p, MX_FILT, 0, "FILTER");
            k[1] = KN(K_PARAM, T_MIX, p, MX_RESO, 0, "RESO");
            k[2] = KN(K_PARAM, T_MIX, p, MX_DRIVE, 0, "DRIVE");
            k[3] = KN(K_PARAM, T_MIX, p, MX_LEVEL, 0, "LEVEL");
            break;
        }
        case FX_FILTER:                               /* TYPE DJ: one knob, low-pass left, high-pass right */
            k[0] = pget(T_MST, 0, MST_FTYPE) ? KN(K_PARAM, T_MST, 0, MST_CUTOFF, 0, "CUTOFF")
                                             : KN(K_PARAM, T_MST, 0, MST_DJF, 0, "FILTER");
            k[1] = KN(K_PARAM, T_MST, 0, MST_RESO, 0, "RESO");
            k[2] = KN(K_PARAM, T_MST, 0, MST_FTYPE, 0, "TYPE");
            break;
        case FX_COLOR:
            k[0] = KN(K_PARAM, T_FX, 0, FX_DRIVE, 0, "DRIVE");
            k[1] = KN(K_PARAM, T_FX, FX_VOICE(FX_DIST), FX_INDEX(FX_DIST), 0, "TYPE");
            k[2] = KN(K_PARAM, T_FX, FX_VOICE(FX_WOBBLE), FX_INDEX(FX_WOBBLE), 0, "WOBBLE");
            k[3] = KN(K_PARAM, T_MST, 0, MST_COMP1, 0, "COMP");
            break;
        case FX_DELAY:
            k[0] = KN(K_PARAM, T_FX, 0, FX_DL_TIME, 0, "TIME");
            k[1] = KN(K_PARAM, T_FX, 0, FX_DL_FDBK, 0, "FEEDBK");
            k[2] = KN(K_PARAM, T_FX, 0, FX_DL_TONE, 0, "TONE");
            k[3] = KN(K_PARAM, T_FX, FX_VOICE(FX_DL_WIDTH), FX_INDEX(FX_DL_WIDTH), 0, "PING");
            break;
        case FX_SPACE:
            k[0] = KN(K_PARAM, T_FX, FX_VOICE(FX_RV_TYPE), FX_INDEX(FX_RV_TYPE), 0, "TYPE");
            k[1] = KN(K_PARAM, T_FX, 0, FX_RV_DECAY, 0, "SIZE");
            k[2] = KN(K_PARAM, T_FX, 0, FX_RV_TONE, 0, "TONE");
            k[3] = KN(K_PARAM, T_FX, 0, FX_RV_LEVEL, 0, "MIX");
            break;
        case FX_PERFORM: break;                       /* the white keys play it: no knobs */
        default:
            k[0] = KN(K_PARAM, T_MST, 0, MST_PUMP, 0, "AMOUNT");
            k[1] = KN(K_PARAM, T_MST, 0, MST_RELEASE, 0, "RELEASE");
            break;
        }
        break;
    case P_GLO: k[0] = KN(K_GLO, 0, 0, 0, 0, "VALUE"); break;
    case P_PERF: k[0] = KN(K_STALLS, 0, 0, 0, 0, "STALLS"); break;
    default: break;
    }
}

/* ------------------------------------------------------------ settings --- */
enum { G_CLEAR, G_DCH, G_SCH, G_CLK, G_NOTES, G_LIGHTS, G_VEL, G_OUT, G_USB, G_CORE, G_PERF, G_TEST, G_WARM, G_HOME, G_SPK, G_RESET, G_ABOUT, NG };
static const char *const GLO_N[NG] = {"CLEAR BEAT", "DRUM MIDI CH", "SYNTH MIDI CH", "CLOCK OUT", "NOTES OUT",
                                      "KEY LIGHTS", "KEY VELOCITY",
                                      "OUTPUT", "USB AUDIO", "2ND CORE", "PERFORMANCE", "PERF TEST",
                                      "WARM MASTER", "HOME VIEW", "SPEAKER", "FACTORY RESET", "ABOUT"};
static const char *const ONOFF_N[] = {"OFF", "ON"};
static const char *const LIGHTS_N[] = {"OFF", "ON", "KEYS"};
static const char *const OUT_N[] = {"NORMAL", "LOUD"};
/* KEY VELOCITY: the FM-1's keys are plain switches (hal/fm1_input.h: a diode matrix), so how hard a key is
 * struck is not known; this is the velocity every played note gets (the FM sounds brighten with it) */
static const char *const VEL_N[] = {"SOFT", "MEDIUM", "HARD"};
static const uint8_t VEL_V[] = {64, 100, 127};
static int key_vel(void) { return VEL_V[(proj.set.harm[7] ^ 1) % 3]; }   /* stored so that 0 is MEDIUM */
static void arp_send(void);
static const char *const USBA_N[] = {"FOLLOWS KNOB", "FULL"};
static const char *const CORES_N[] = {"ON", "OFF"};
static int glo_action(int g) { return g == G_CLEAR || g == G_PERF || g == G_TEST || g == G_RESET || g == G_ABOUT; }
static int glo_max(int g)
{
    switch (g) {
    case G_DCH: case G_SCH: return 16;
    case G_LIGHTS: case G_VEL: return 2;
    case G_HOME: return 4;
    default: return 1;
    }
}
static int ch_get(int part) { return seq.ch[part] == SEQ_CH_OFF ? 0 : seq.ch[part] + 1; }
static int glo_get(int g)
{
    switch (g) {
    case G_DCH: return ch_get(PART_909);
    case G_SCH: return ch_get(PART_303A);
    case G_CLK: return seq.send_clock;
    case G_NOTES: return seq.send_notes;
    case G_LIGHTS: return proj.set.keyled;
    case G_VEL: return (proj.set.harm[7] ^ 1) % 3;
    case G_OUT: return proj.set.out_loud;
    case G_USB: return proj.set.usb_full;
    case G_CORE: return proj.set.one_core;
    case G_WARM: return !proj.set.warm_off;
    case G_HOME: return proj.set.home_view;
    case G_SPK: return !proj.set.spk_off;
    default: return 0;
    }
}
static void glo_value(int g, char *t)
{
    int v = glo_get(g);
    switch (g) {
    case G_DCH:
    case G_SCH:
        if (v)
            put_i(t, v);
        else
            put_s(t, "OFF");
        break;
    case G_CLK:
    case G_NOTES: put_s(t, ONOFF_N[v & 1]); break;
    case G_LIGHTS: put_s(t, LIGHTS_N[v % 3]); break;
    case G_VEL: put_s(t, VEL_N[v % 3]); break;
    case G_OUT: put_s(t, OUT_N[v & 1]); break;
    case G_USB: put_s(t, USBA_N[v & 1]); break;
    case G_CORE: put_s(t, CORES_N[v & 1]); break;
    case G_WARM: put_s(t, ONOFF_N[v & 1]); break;
    case G_SPK: put_s(t, v ? "ON" : "OFF: JACK ONLY"); break;
    case G_HOME: {
        static const char *const N[5] = {"STAGE", "KIT", "ORBIT", "BAUHAUS", "MACHINE"};
        put_s(t, N[v % 5]);
        break;
    }
    case G_ABOUT: put_s(t, X0X_VERSION); break;
    default: put_s(t, ""); break;
    }
}
static void glo_set(int g, int v)
{
    v = v < 0 ? 0 : v > glo_max(g) ? glo_max(g) : v;
    if (v == glo_get(g))
        return;
    switch (g) {
    case G_DCH:
        seq.ch[PART_909] = seq.ch[PART_808] = (uint8_t)(v ? v - 1 : (int)SEQ_CH_OFF);
        break;
    case G_SCH: seq.ch[PART_303A] = (uint8_t)(v ? v - 1 : (int)SEQ_CH_OFF); break;
    case G_CLK: seq.send_clock = (uint8_t)v; break;
    case G_NOTES: seq.send_notes = (uint8_t)v; break;
    case G_LIGHTS: proj.set.keyled = (uint8_t)v; break;
    case G_VEL: proj.set.harm[7] = (uint8_t)(v ^ 1); arp_send(); break;
    case G_OUT: proj.set.out_loud = (uint8_t)v; engine_out_loud(v); break;
    case G_USB: proj.set.usb_full = (uint8_t)v; engine_usb_full(v); break;
    case G_WARM: proj.set.warm_off = (uint8_t)!v; engine_warm(v); break;
    case G_HOME: proj.set.home_view = (uint8_t)v; break;
    case G_SPK: proj.set.spk_off = (uint8_t)!v; engine_speaker(v); break;
    case G_CORE:
        proj.set.one_core = (uint8_t)v;
        say("AT THE NEXT POWER-ON", 0);
        break;
    default: return;
    }
    mark_dirty();
}

/* ------------------------------------------------------------ the state --- */
/* what AMEN-1 asks of X0X's sequencer: one beat (pattern 1), 16 steps of 16ths, the drum instrument's
 * machine playing and the other one, the second 303 and the break silent; the pump keyed by the kick
 * that plays */
static void amen_apply(void)
{
    int p, k;
    {
        int in = proj.set.amen & 7u, fl = proj.set.amen >> 3 & 7u;
        ui.inst[M_DRUM] = (uint8_t)(in < NDINST ? in : 0);
        ui.flav[M_DRUM] = (uint8_t)(fl < DINST[ui.inst[M_DRUM]].nflav ? fl : 0);
    }
    for (p = 0; p < NPARTS; p++) {
        seq.ppat[p] = 0;
        seq.pcue[p] = 0xFF;
    }
    seq.song_on = 0;
    seq.song_rec = 0;
    seq_chain(&seq, 0, 0);
    for (k = 0; k < NKIT; k++) {
        beat()->drum[k].len = 16;
        beat()->drum[k].rate = RATE_16;
    }
    for (k = 0; k < NKIT; k++)                         /* accents are gone: none left over from an older beat */
        memset(beat()->drum[k].accent, 0, sizeof beat()->drum[k].accent);
    seq.mute = seq_part_mask(!kit()) | (1u << (MUTE_BASS0 + 1)) | (1u << MUTE_BRK);
    seq.ch[PART_808] = seq.ch[PART_909];               /* one drum channel, whichever machine plays */
    proj.sound.v[T_MST][0][MST_PUMPSRC] = (uint8_t)(kit() ? PUMP_808 : PUMP_909);
    engine_set(T_MST, 0, MST_PUMPSRC, proj.sound.v[T_MST][0][MST_PUMPSRC]);
}

static void say_mode_inst(void)
{
    char t[24];
    put_s(put_s(put_s(t, inst_name(ui.mode)), " "), flav_name(ui.mode));
    say(t, 0);
}

/* the drum instrument: the beat moves over to the new machine, voice by voice (its roles), with its
 * accents and mutes, so a groove stays when the kit changes */
/* the flavor: the engine's defaults with the flavor's pots moved; the mix (pan, sends) stays */
static void flavor_apply(void)
{
    static const char *const keep[] = {"Pan", "Rev", "Dly", 0};
    const kpot_t *k = DINST[ui.inst[M_DRUM]].flav[ui.flav[M_DRUM]].pots;
    int t = kit_target(), v, i;
    for (v = 0; v < NDRUM; v++) {
        uint32_t kept = 0;
        while (find_param(t, v, keep, &kept) >= 0)
            ;
        for (i = 0; i < engine_nparams(t, v) && i < 32; i++)
            if (!(kept >> i & 1u))
                pset(t, v, i, engine_param(t, v, i)->def);
    }
    for (; k->role != 0xFF; k++) {
        const char *nm[2] = {k->pot, 0};
        uint32_t used = 0;
        v = ROLE_ENG[kit()][k->role];
        if ((i = find_param(t, v, nm, &used)) >= 0)
            pset(t, v, i, k->v);
    }
}

static void amen_store(void)
{
    proj.set.amen = (uint8_t)((proj.set.amen & 0xC0u) | ui.inst[M_DRUM] | ui.flav[M_DRUM] << 3);
}

static void drum_flavor(int f)
{
    ui.flav[M_DRUM] = (uint8_t)f;
    amen_store();
    flavor_apply();
    mark_dirty();
}

static void drum_inst(int to)
{
    int from = kit(), r;
    ui.inst[M_DRUM] = (uint8_t)to;
    ui.flav[M_DRUM] = 0;
    amen_store();
    if (kit() != from) {
        dpart_t *a = &beat()->drum[from], *b = &beat()->drum[kit()], n = *b;
        uint32_t vm = seq.vmute & ~(((1u << NDRUM) - 1u) << (kit() * NDRUM));
        int w;
        for (r = 0; r < NDRUM; r++)
            for (w = 0; w < NSW; w++)
                n.hit[r][w] = 0;
        for (r = 0; r < NROLE; r++) {
            for (w = 0; w < NSW; w++)
                n.hit[ROLE_ENG[kit()][r]][w] = a->hit[ROLE_ENG[from][r]][w];
            if (seq.vmute >> (from * NDRUM + ROLE_ENG[from][r]) & 1u)
                vm |= 1u << (kit() * NDRUM + ROLE_ENG[kit()][r]);
        }
        for (w = 0; w < NSW; w++) {
            n.accent[w] = a->accent[w];
            a->accent[w] = 0;
            for (r = 0; r < NDRUM; r++)
                a->hit[r][w] = 0;
        }
        *b = n;
        seq.vmute = vm & ~(((1u << NDRUM) - 1u) << (from * NDRUM));
    }
    amen_apply();
    flavor_apply();
    mark_dirty();
}

/* the arp's mode and rate to the engine (ARP's knobs, the flavor: none on ACID) */
static void arp_send(void);
static int arp_on(void);
static void note_out(int part, int on, int note, int vel);
static void synth_release(void)
{
    if (ui.note) {
        engine_bass_off(0);
        note_out(PART_303A, 0, ui.note, 0);
        ui.note = 0;
    }
    engine_syn_all_off();
    memset(ui.key_note, 0, sizeof ui.key_note);
}

/* the SYNTH flavor: its engine and every parameter of the part */
_Static_assert(sizeof proj.set.syn == SP_NUM, "settings_t.syn holds every SYNTH parameter");

/* the SYNTH choice and its sound as played, into the settings (saved with them) */
static void synth_store(void)
{
    int i;
    proj.set.syn_sel = (uint8_t)(0x80u | ui.inst[M_SYNTH] | ui.flav[M_SYNTH] << 3);
    for (i = 0; i < SP_NUM; i++)
        proj.set.syn[i] = (int8_t)ui.syn[i];
}

static void synth_flavor_apply(void)
{
    const sflavor_t *f = sflav();
    int i;
    synth_release();
    if (f->eng == SYN_ACID)
        return;
    engine_syn_engine(f->eng);
    for (i = 0; i < SP_NUM; i++) {
        ui.syn[i] = f->p[i];
        engine_syn_set(i, f->p[i]);
    }
}

static void arp_send(void) { engine_arp(arp_on() ? proj.set.harm[4] : 0, (proj.set.harm[5] ^ 3) | key_vel() << 3); }

/* the saved SYNTH choice and sound (proj.set.syn_sel, syn[]), or BASS SUB as it comes */
static void synth_restore(void)
{
    int in = proj.set.syn_sel & 7u, fl = proj.set.syn_sel >> 3 & 7u, i;
    ui.inst[M_SYNTH] = (uint8_t)(in < NSINST ? in : 0);
    ui.flav[M_SYNTH] = (uint8_t)(fl < SINST[ui.inst[M_SYNTH]].nflav ? fl : 0);
    synth_flavor_apply();
    arp_send();
    if (!(proj.set.syn_sel & 0x80u) || syn_acid())
        return;
    for (i = 0; i < SP_NUM; i++) {
        const sparam_t *sp = sparam(sflav()->eng, i);
        int v = proj.set.syn[i];
        if (v < sp->lo || v > sp->hi)
            continue;                                  /* not this engine's: the flavor's value stays */
        ui.syn[i] = (int16_t)v;
        engine_syn_set(i, v);
    }
}

static void page_set(int p)
{
    if (p != ui.page && ui.page != P_GLO && ui.page != P_PERF)
        ui.prev_page = ui.page;
    ui.page = (uint8_t)p;
    ui.touched = -1;
    ui.arm_t = 0;
}
#define V_PERF P_PERF                                  /* editor.c opens the PERF screen and runs its test */
static void set_view(int v) { page_set(v); }

static void mode_set(int m)
{
    if (m == ui.mode)
        return;
    synth_release();
    ui.mode = (uint8_t)m;
    ui.page = P_HOME;
    ui.prev_page = P_HOME;
    ui.touched = -1;
    ui.trans_t = plat_ms() | 1u;
    ann_say(MODE_N[m], 0, ANN_NOW);                    /* to a screen reader: the wipe and the tab show it */
}

static void clear_beat(void)
{
    int k, r, w;
    for (k = 0; k < NKIT; k++) {
        dpart_t *d = &beat()->drum[k];
        for (w = 0; w < NSW; w++) {
            d->accent[w] = 0;
            for (r = 0; r < NDRUM; r++)
                d->hit[r][w] = 0;
        }
    }
    mark_dirty();
    say("BEAT CLEARED", 0);
}

static void glo_turn(int e)
{
    int g = ui.glo_sel;
    uint32_t now = plat_ms();
    if (!glo_action(g)) {
        glo_set(g, glo_get(g) + (e > 0 ? 1 : -1));
        return;
    }
    if (g == G_PERF) {
        page_set(P_PERF);
        return;
    }
    if (g == G_ABOUT) {
        char t[28], *q = put_s(t, "AMEN-1 " X0X_VERSION "  MEM ");
        put_s(put_i(q, project_mem_pct()), "%");
        say(t, 0);
        return;
    }
    if (g == G_TEST) {
        page_set(P_PERF);
        perf_test_start();
        say("PERF TEST: 15 SECONDS", 0);
        return;
    }
    if (!ui.arm_t || now - ui.arm_t > 2500u) {        /* the first turn arms it, a second one runs it */
        ui.arm_t = now | 1u;
        return;
    }
    ui.arm_t = 0;
    if (g == G_CLEAR)
        clear_beat();
    else {
        project_defaults();
        engine_apply_sound(&proj.sound);
        seq.bpm = (float)proj.set.bpm_x10 / 10.0f;
        seq.accent_q7 = proj.set.accent_q7;
        project_apply_io();
        amen_apply();
        synth_restore();
        mark_dirty();
        say("FACTORY SOUND + BEAT", 0);
    }
}

/* ------------------------------------------------------- knob values --- */
static int kmax(const knob_t *k)
{
    const x0x_param_t *d;
    switch (k->kind) {
    case K_PARAM:
    case K_SEND: d = engine_param(k->t, k->v, k->i); return d ? d->max : 0;
    case K_TEMPO: return 200;
    case K_SWING: return 100;
    case K_GLO: return glo_max(ui.glo_sel);
    case K_STALLS: return 1;
    case K_SYN: {
        const sparam_t *sp = sparam(sflav()->eng, k->i);
        return sp->hi - sp->lo;
    }
    case K_HARM: {
        static const uint8_t HMAX[8] = {11, NSCALE - 1, 1, NCHORD - 1, 4, ENGINE_NARPRATE - 1, 1, 0};
        return HMAX[k->i & 7];
    }
    default: return 0;
    }
}
static int kget(const knob_t *k)
{
    switch (k->kind) {
    case K_PARAM:
    case K_SEND: return pget(k->t, k->v, k->i);
    case K_TEMPO: return (int)(seq.bpm + 0.5f);
    case K_SWING: return beat()->swing;
    case K_GLO: return glo_get(ui.glo_sel);
    case K_STALLS: return perf.stalls_on;
    case K_SYN: return ui.syn[k->i] - sparam(sflav()->eng, k->i)->lo;
    case K_HARM: return k->i == 5 ? proj.set.harm[5] ^ 3 : proj.set.harm[k->i & 7];
    default: return 0;
    }
}
static int is_pan(const knob_t *k)
{
    const x0x_param_t *d = k->kind == K_PARAM ? engine_param(k->t, k->v, k->i) : 0;
    return d && same_ci(d->name, "Pan");
}
static int bipolar(const knob_t *k)
{
    return is_pan(k) || (k->kind == K_PARAM && ((k->t == T_MST && k->i == MST_DJF) || (k->t == T_MIX && k->i == MX_FILT)));
}
static void kset(const knob_t *k, int v)
{
    int m = kmax(k);
    v = v < 0 ? 0 : v > m ? m : v;
    switch (k->kind) {
    case K_PARAM: pset(k->t, k->v, k->i, v); break;
    case K_SEND:
        pset(k->t, k->v, k->i, v);
        pset(k->t, k->v, k->i2, v);
        break;
    case K_TEMPO:
        seq.bpm = (float)(v < 60 ? 60 : v);
        mark_dirty();
        break;
    case K_SWING: beat()->swing = (uint8_t)v; mark_dirty(); break;
    case K_STALLS:
        perf.stalls_on = (uint8_t)v;
        plat_stalls_enable(v);
        perf.have = 0;
        break;
    case K_SYN:
        ui.syn[k->i] = (int16_t)(v + sparam(sflav()->eng, k->i)->lo);
        engine_syn_set(k->i, ui.syn[k->i]);
        synth_store();
        mark_dirty();
        break;
    case K_HARM:
        if (k->i == 5)
            v ^= 3;                                    /* RATE: stored so that 0 is 1/16 */
        if (proj.set.harm[k->i & 7] != v) {
            if (k->i != 5)
                synth_release();                       /* the held notes were built in the old key */
            proj.set.harm[k->i & 7] = (uint8_t)v;
            arp_send();
            mark_dirty();
        }
        break;
    default: break;
    }
}
static const char *klabel(const knob_t *k)
{
    const x0x_param_t *d;
    if (k->label)
        return k->label;
    if (k->kind == K_SYN)
        return sparam(sflav()->eng, k->i)->label;
    d = engine_param(k->t, k->v, k->i);
    return d ? caps_of(d->name) : "";
}
static void kvalue(const knob_t *k, int v, char *num, char *unit)
{
    const x0x_param_t *d = (k->kind == K_PARAM || k->kind == K_SEND) ? engine_param(k->t, k->v, k->i) : 0;
    unit[0] = 0;
    switch (k->kind) {
    case K_TEMPO: put_i(num, v); put_s(unit, "BPM"); return;
    case K_SWING: put_i(num, 50 + v / 4); put_s(unit, "%"); return;
    case K_GLO: glo_value(ui.glo_sel, num); return;
    case K_STALLS: put_s(num, ONOFF_N[v & 1]); return;
    case K_SOON: put_s(num, "-"); return;
    case K_HARM: {
        static const char *const HMODE_N[2] = {"HINT", "LOCK"};
        static const char *const ARP_N[5] = {"OFF", "UP", "DOWN", "UP/DN", "RANDOM"};
        static const char *const RATE_N[ENGINE_NARPRATE] = {"1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"};
        static const char *const HOLD_N[2] = {"OFF", "ON"};
        put_s(num, k->i == 0 ? HNOTE_N[v % 12] : k->i == 1 ? SCALE_N[v % NSCALE] : k->i == 2 ? HMODE_N[v & 1]
                   : k->i == 3 ? CHORD_N[v % NCHORD] : k->i == 4 ? ARP_N[v % 5] : k->i == 5 ? RATE_N[v % ENGINE_NARPRATE]
                   : HOLD_N[v & 1]);
        return;
    }
    case K_SYN: {
        const sparam_t *sp = sparam(sflav()->eng, k->i);
        if (sp->names)
            put_s(num, sp->names[v]);
        else
            put_i(num, v + sp->lo);
        return;
    }
    default: break;
    }
    if (!d) {
        num[0] = 0;
        return;
    }
    if (d->names) {
        put_s(num, caps_of(d->names[v <= d->max ? v : 0]));
    } else if (k->t == T_MST) {
        engine_master_format(k->i, num);
    } else if (k->t == T_MIX && k->i == MX_FILT) {    /* AMEN-1: as the master's FILTER reads */
        if (v < 60) {
            put_i(put_s(num, "LP "), v * 100 / 60);
            put_s(unit, "%");
        } else if (v > 68) {
            put_i(put_s(num, "HP "), (v - 69) * 100 / 58);
            put_s(unit, "%");
        } else
            put_s(num, "OFF");
    } else if (is_pan(k)) {
        if (v == 64)
            put_s(num, "C");
        else
            put_i(put_s(num, v < 64 ? "L" : "R"), v < 64 ? (64 - v) * 50 / 64 : (v - 64) * 50 / 63);
    } else {
        put_i(num, v);
    }
}
static void kturn(const knob_t *k, int e, int role)
{
    int m = kmax(k);
    if (k->kind == K_NONE || k->kind == K_SOON)
        return;
    if (k->kind == K_GLO) {
        glo_turn(e);
        return;
    }
    if (m < 24)
        e = e > 0 ? 1 : -1;                           /* a switch: one detent, one position */
    else
        e = accel(role, e, m);
    kset(k, kget(k) + e);
}

/* ================================================================= input === */
/* AMEN-1: what is played by hand goes out as MIDI notes on its part's channel (GLO), as the steps do */
static void note_out(int part, int on, int note, int vel)
{
    uint8_t ch = seq.ch[part];
    if (ch >= 16 || !seq.send_notes)
        return;
    plat_midi_out_main((on ? 0x09u : 0x08u) | (uint32_t)((on ? 0x90 : 0x80) | ch) << 8 | (uint32_t)(note & 127) << 16 |
                       (uint32_t)(on ? vel & 127 : 0) << 24);
}
static void live_hit(int role)
{
    const seq_track_t *t = &seq.t[TRK_DRUM + kit()];
    int s, v = veng(role);
    engine_drum(kit(), v, 0.8f);
    note_out(TRK_DRUM + kit(), 1, seq_gm_drum(kit(), v), 100);
    note_out(TRK_DRUM + kit(), 0, seq_gm_drum(kit(), v), 0);
    if (!ui.rec || !seq.playing)
        return;
    /* quantised to the nearest 16th: in the second half of a step the hit belongs to the next one */
    s = eng_step[TRK_DRUM + kit()] & 15;
    if (t->started && t->to_next < t->step_len / 2u) {
        s = (s + 1) & 15;
        if (!sm_get(drums()->hit[v], s))
            eng_rec_skip[kit()][v] = 1;
    }
    sm_set(drums()->hit[v], s);
    mark_dirty();
}

/* a white key, a step of the voice: on or off (no accents: every hit plays at the same level) */
static void step_key(int s)
{
    sm_flip(drums()->hit[veng(ui.voice)], s);
    mark_dirty();
}

static int knote(int k) { return 41 + k + 12 * ui.oct; }   /* F2 on the lowest key, at octave 0 */
/* SEL's key and scale: whether the note plays (LOCK: scale tones only) */
static int in_key(int n) { return proj.set.harm[2] != 1 || scale_degree(n, proj.set.harm[0], proj.set.harm[1]) >= 0; }
static int chord_mode(void) { return proj.set.harm[3] != 0 && !syn_acid(); }
static int arp_on(void) { return proj.set.harm[4] != 0 && !syn_acid(); }
/* the notes a key plays: its note, or in chord mode the chord on the scale tone at or below it */
static int key_notes(int root, uint8_t *out)
{
    if (!chord_mode()) {
        out[0] = (uint8_t)root;
        return 1;
    }
    return chord_build(root, proj.set.harm[0], proj.set.harm[1], proj.set.harm[3], out);
}
/* every note the held keys play (the chord's name) */
static int held_notes(uint8_t *out)
{
    int n = 0, i, j, c;
    uint8_t t[6];
    for (i = 0; i < NKEYS; i++) {
        if (!ui.key_note[i])
            continue;
        c = key_notes(ui.key_note[i], t);
        for (j = 0; j < c && n < 24; j++)
            out[n++] = t[j];
    }
    return n;
}
static void strike_note(int n);
static void synth_key(int k, int down)
{
    if (!syn_acid()) {                                 /* the SYNTH part: every key its own note (or chord) */
        uint8_t t[6], h[24];
        int c, i;
        if (down) {
            int n = knote(k);
            if (!in_key(n))
                return;
            if (chord_mode())
                n = scale_floor(n, proj.set.harm[0], proj.set.harm[1]);
            if (arp_on() && proj.set.harm[6] && !(ui.keys & ~(1u << k)))
                engine_arp_clear();                    /* HOLD: a new press after letting go starts afresh */
            ui.key_note[k] = (uint8_t)n;
            c = key_notes(n, t);
            for (i = 0; i < c; i++)
                if (arp_on())
                    engine_arp_add(t[i]);
                else {
                    engine_syn_on(t[i], key_vel());
                    note_out(PART_303A, 1, t[i], key_vel());
                }
            ui.last_note = (uint8_t)n;
            ui.note_t = plat_ms();
            for (i = 0; i < c; i++)
                strike_note(t[i]);
            c = held_notes(h);
            if (c >= 2)
                chord_name(ui.chord_n, h, c);
            else
                ui.chord_n[0] = 0;
        } else if (ui.key_note[k]) {
            c = key_notes(ui.key_note[k], t);
            ui.key_note[k] = 0;
            if (arp_on() && proj.set.harm[6])
                return;                                /* HOLD: the arp keeps the notes */
            for (i = 0; i < c; i++) {                  /* a note another held key plays too keeps sounding */
                int j, other = 0;
                uint8_t o[6];
                for (j = 0; j < NKEYS && !other; j++) {
                    int oc, x;
                    if (!ui.key_note[j])
                        continue;
                    oc = key_notes(ui.key_note[j], o);
                    for (x = 0; x < oc; x++)
                        other |= o[x] == t[i];
                }
                if (other)
                    continue;
                if (arp_on())
                    engine_arp_del(t[i]);
                else {
                    engine_syn_off(t[i]);
                    note_out(PART_303A, 0, t[i], 0);
                }
            }
        }
        return;
    }
    if (down) {
        int n = knote(k);
        if (!in_key(n))
            return;
        engine_bass_on(0, n, 0, ui.note != 0);        /* a key held: glide into this one */
        note_out(PART_303A, 1, n, 100);
        if (ui.note)
            note_out(PART_303A, 0, ui.note, 0);
        ui.note = (uint8_t)n;
        ui.note_key = (uint8_t)k;
        ui.last_note = (uint8_t)n;
        ui.note_t = plat_ms();
        return;
    }
    if (k != ui.note_key || !ui.note)
        return;
    if (ui.keys) {                                    /* another key still down: back to it */
        int j;
        for (j = NKEYS - 1; j >= 0 && !(ui.keys >> j & 1u); j--)
            ;
        engine_bass_on(0, knote(j), 0, 1);
        note_out(PART_303A, 1, knote(j), 100);
        note_out(PART_303A, 0, ui.note, 0);
        ui.note = (uint8_t)knote(j);
        ui.note_key = (uint8_t)j;
        ui.last_note = ui.note;
        ui.note_t = plat_ms();
    } else
        synth_release();
}

static void key_event(int k, int down)
{
    int w = KEY_WHITE[k], bl = KEY_BLACK[k];
    if (perf_testing())
        return;
    if (w >= 0 && w < PF_N && !down && (perf_keys >> w & 1u)) {   /* PERFORM: let go (on any page) */
        perf_keys &= (uint8_t)~(1u << w);
        engine_perf(w, 0);
        return;
    }
    if (w >= 0 && w < PF_N && down && ui.page == P_FX && ui.fx == FX_PERFORM) {   /* the white keys 1..8 */
        perf_keys |= (uint8_t)(1u << w);
        engine_perf(w, 1);
        return;
    }
    if (ui.mode == M_SYNTH) {
        synth_key(k, down);
        return;
    }
    if (!down)
        return;
    if (bl >= 0) {
        if (ui.page == P_MUTE) {                       /* MUTE: the black keys mute their voices */
            seq.vmute ^= 1u << (kit() * NDRUM + veng(bl));
            say(seq.vmute >> (kit() * NDRUM + veng(bl)) & 1u ? "MUTED " : "ON ", ROLE_N[kit()][bl]);
        } else {
            ui.voice = (uint8_t)bl;
            live_hit(bl);
        }
    } else if (w >= 0)
        step_key(w);
}

static void button_press(int b)
{
    if (perf_testing()) {                             /* the test owns the transport: HOME or PLAY stop it */
        if ((b == B_HOME || b == B_PLAY) && perf.phase != 3)
            perf_test_abort();
        return;
    }
    switch (b) {
    case B_PLAY:
        memset((void *)eng_rec_skip, 0, sizeof eng_rec_skip);
        if (seq.playing)
            seq_stop(&seq);
        else
            seq_start(&seq);
        break;
    case B_REC:
        ui.rec = !ui.rec;
        say(ui.rec ? "RECORD: PLAY THE PADS" : "RECORD OFF", 0);
        break;
    case B_HOME:
        if (ui.page == P_HOME)
            tap_tempo();
        else
            page_set(P_HOME);
        break;
    case B_EDIT: page_set(P_EDIT); break;
    case B_SEQ:
        mode_set(M_DRUM);
        page_set(ui.page == P_SEQ ? P_MUTE : P_SEQ);
        break;
    case B_ENV:
    case B_LFO:
    case B_ARP:
    case B_SEL:
        mode_set(M_SYNTH);
        page_set(b == B_ENV ? P_ENV : b == B_LFO ? P_LFO : b == B_ARP ? P_ARP : P_SCALE);
        break;
    case B_FX:
        if (ui.page == P_FX)
            ui.fx = (uint8_t)((ui.fx + 1) % NFXSLOTS);
        page_set(P_FX);
        break;
    case B_GLO:
        if (ui.page == P_GLO || ui.page == P_PERF)
            page_set(ui.prev_page);
        else
            page_set(P_GLO);
        break;
    case B_SAVE: save_project(); break;
    case B_OCTDN:
    case B_OCTUP:
        if (ui.mode == M_SYNTH) {
            char t[12];
            int o = ui.oct + (b == B_OCTUP ? 1 : -1);
            ui.oct = (int8_t)(o < -2 ? -2 : o > 3 ? 3 : o);
            put_i(put_s(t, "OCTAVE "), ui.oct);
            say(t, 0);
        }
        break;
    default: break;
    }
}

static void input(void)
{
    uint32_t btn = plat_buttons(), keys = plat_keys(), ch, i;
    int e;
    knob_t k[4];
    ch = btn ^ ui.btn;
    for (i = 0; i < NB; i++)
        if ((ch >> i & 1u) && (btn >> i & 1u))        /* every button acts on its press */
            button_press((int)i);
    if (btn || keys || btn != ui.btn || keys != ui.keys)
        ui.act_t = plat_ms();
    ui.btn = btn;
    ch = keys ^ ui.keys;
    ui.keys = keys;
    for (i = 0; i < NKEYS; i++)
        if (ch >> i & 1u)
            key_event((int)i, (int)(keys >> i & 1u));
    if (perf_testing()) {                              /* the test owns the knobs too */
        for (i = 0; i < NE; i++)
            enc((int)i);
        return;
    }
    if ((e = enc(EN_SELECT)) != 0) {                   /* SELECT: the mode (GLO: the row) */
        if (ui.page == P_GLO) {
            int s = ui.glo_sel + (e > 0 ? 1 : -1);
            ui.glo_sel = (uint8_t)(s < 0 ? 0 : s >= NG ? NG - 1 : s);
            ui.arm_t = 0;
        } else
            mode_set(e > 0 ? M_SYNTH : M_DRUM);
    }
    if ((e = enc(EN_PRESET)) != 0) {                   /* PRESETS: the instrument */
        int n = ui.inst[ui.mode] + (e > 0 ? 1 : -1);
        n = n < 0 ? 0 : n >= inst_num(ui.mode) ? inst_num(ui.mode) - 1 : n;
        if (n != ui.inst[ui.mode]) {
            if (ui.mode == M_DRUM)
                drum_inst(n);
            else {
                ui.inst[M_SYNTH] = (uint8_t)n;
                ui.flav[M_SYNTH] = 0;
                synth_flavor_apply();
                arp_send();
                synth_store();
                mark_dirty();
            }
            say_mode_inst();
        }
    }
    if ((e = enc(EN_ALGO)) != 0) {                     /* ALGORITHM: the flavor */
        int n = ui.flav[ui.mode] + (e > 0 ? 1 : -1);
        n = n < 0 ? 0 : n >= flav_num(ui.mode) ? flav_num(ui.mode) - 1 : n;
        if (n != ui.flav[ui.mode]) {
            if (ui.mode == M_DRUM)
                drum_flavor(n);
            else {
                ui.flav[M_SYNTH] = (uint8_t)n;
                synth_flavor_apply();
                arp_send();
                synth_store();
                mark_dirty();
            }
            say_mode_inst();
        }
    }
    page_knobs(k);
    for (i = 0; i < 4; i++) {
        if ((e = enc(EN_K1 + (int)i)) == 0)
            continue;
        kturn(&k[i], e, EN_K1 + (int)i);
        ui.touched = (int8_t)i;
        ui.touch_until = plat_ms() + 900u;
    }
}

/* ============================================================== drawing === */
#define MAIN_H (2 * BAND_H)

/* a 1.2 px anti-aliased circle */
static void circle_px(int32_t x, int32_t y, float cx, float dy2, float r, uint16_t c)
{
    float dx = (float)x + 0.5f - cx, a = fm_clampf(1.1f - fm_fabsf(fm_sqrtf(dx * dx + dy2) - r), 0.0f, 1.0f);
    if (a > 0.0f)
        px_blend(x, y, c, (uint32_t)(a * 16.0f + 0.5f));
}
static void circle(float cx, float cy, float r, uint16_t c)
{
    /* only the ring's pixels (within 1.1 of r), found row by row: the same as testing the whole square */
    int32_t y0 = (int32_t)(cy - r - 2.0f), y1 = (int32_t)(cy + r + 2.0f), x, y;
    float ro = r + 1.1f, ri = r - 1.1f, ro2 = ro * ro, ri2 = ri > 0.0f ? ri * ri : 0.0f;
    for (y = y0; y <= y1; y++) {
        float dy = (float)y + 0.5f - cy, dy2 = dy * dy, xo, xi;
        int32_t l0, l1, r0, r1;
        if (dy2 >= ro2)
            continue;
        xo = fm_sqrtf(ro2 - dy2) + 1.0f;
        xi = ri2 > dy2 ? fm_sqrtf(ri2 - dy2) - 1.0f : 0.0f;
        l0 = (int32_t)fm_floorf(cx - xo);
        r1 = (int32_t)fm_floorf(cx + xo);
        l1 = (int32_t)fm_floorf(cx - xi);
        r0 = (int32_t)fm_floorf(cx + xi);
        if (r0 <= l1)
            r0 = l1 + 1;                                 /* the spans meet: no pixel twice */
        for (x = l0; x <= l1; x++)
            circle_px(x, y, cx, dy2, r, c);
        for (x = r0; x <= r1; x++)
            circle_px(x, y, cx, dy2, r, c);
    }
}

/* a voice's shape (the same everywhere it is drawn): the kick a disc, the snare a square, the clap a
 * ring, the hats flat and tall bars, the toms discs with a hole, the rim a line, the cymbal a circle,
 * the ride / cowbell a circle round a dot */
static void voice_shape(int role, float cx, float cy, float r, uint16_t c)
{
    int32_t x = (int32_t)(cx - r + 0.5f), y = (int32_t)(cy - r + 0.5f), d = (int32_t)(2.0f * r + 0.5f);
    switch (role) {
    case 0: disc(cx, cy, r, c); break;
    case 1: rbox(x, y, d, d, d / 6, c); break;
    case 2:
        disc(cx, cy, r, c);
        disc(cx, cy, r * 0.5f, C_BG);
        break;
    case 3: rbox(x, (int32_t)(cy - r * 0.45f), d, (int32_t)(r * 0.9f + 1.0f), 2, c); break;
    case 4: rbox((int32_t)(cx - r * 0.45f), y, (int32_t)(r * 0.9f + 1.0f), d, 2, c); break;
    case 5:
    case 6:
    case 7:
        disc(cx, cy, r, c);
        disc(cx, cy, r * 0.3f, C_BG);
        break;
    case 8: rbox(x, (int32_t)(cy - 1.5f), d, 3, 1, c); break;
    case 9: circle(cx, cy, r - 0.5f, c); break;
    default:
        circle(cx, cy, r - 0.5f, c);
        disc(cx, cy, r * 0.3f, c);
        break;
    }
}

static int muted(int role) { return (int)(seq.vmute >> (kit() * NDRUM + veng(role)) & 1u); }
static float hit_of(int role) { return (float)eng_hit[kit()][veng(role)] * (1.0f / 255.0f); }
static float pot01(int t, int v, const char *name)
{
    const char *const n[2] = {name, 0};
    uint32_t used = 0;
    int i = find_param(t, v, n, &used);
    const x0x_param_t *d = i >= 0 ? engine_param(t, v, i) : 0;
    return d && d->max ? (float)pget(t, v, i) / (float)d->max : 0.5f;
}

/* the x of black key bl's centre: on the line between the white keys either side (16 x 15 px) */
static int32_t black_x(int bl)
{
    int kk = BLACK_KEY[bl], w = 0, j;
    for (j = 0; j < kk; j++)
        if (KEY_WHITE[j] >= 0)
            w++;
    return w * 15;
}

/* the 16 steps of a voice in a row (x0..x0+232), its accents taller, the playhead mint */
static void step_lane(int32_t y, int role, uint16_t col)
{
    const dpart_t *d = drums();
    int c, ph = seq.playing ? eng_step[TRK_DRUM + kit()] : -1;
    for (c = 0; c < 16; c++) {
        int32_t x = 6 + c * 14 + (c >> 2) * 2;
        int on = sm_get(d->hit[veng(role)], c), ac = on && sm_get(d->accent, c);
        uint16_t f = c == ph ? C_ACT : col;
        if (on)
            box(x, ac ? y - 4 : y, 12, ac ? 14 : 10, ac ? blend(f, C_INK, 5) : f);
        else
            box(x, y + 4, 12, 2, c == ph ? C_ACT : (c & 3) ? C_LINE : C_DIM);
    }
}

/* DRUM home: every voice stands over its black key, a stem as tall as its level, its shape on top,
 * leaning with its pan; a hit lights it and makes it jump */
/* ------------------------------------------------------ the instruments' stages --- */
/* Every drum instrument has its own stage over the black keys (SPEC.md 9.3): the same facts in each
 * (a voice per key, size = level, lean = pan, a hit moves it, muted ones grey with a peach bar), told
 * in the instrument's own picture. The band is y 0..64; the keys' edge is at 66. */
#define STAGE_H 64
static uint32_t hit_t[NKIT][NDRUM];          /* when each voice last fired (plat_ms), 0 never */
static uint32_t hit_age(int role)
{
    uint32_t t = hit_t[kit()][veng(role)];
    return t ? plat_ms() - t : 1000000u;
}
static float lvl(int role) { return pot01(kit_target(), veng(role), "Level"); }
static float pan(int role) { return pot01(kit_target(), veng(role), "Pan") - 0.5f; }
static float vx(int role) { return (float)black_x(role) + pan(role) * 8.0f + 0.5f; }
static float decay_ms(int role)              /* how long a hit's picture lasts: the voice's DECAY */
{
    return 140.0f + pot01(kit_target(), veng(role), "Decay") * 700.0f;
}
static float fade(uint32_t age, float len)   /* 1 at the hit, falling to 0 at len ms (ease-out) */
{
    float u = 1.0f - (float)age / len;
    return u > 0.0f ? u * u : 0.0f;
}
static uint16_t vcol(int role, float h)      /* a voice's colour: selected pink, others lilac, mint on a hit */
{
    if (muted(role))
        return C_DIM;
    return blend(role == ui.voice ? C_DRUM : C_AMB, C_ACT, (int)(h * 12.0f));
}
static void mute_bar(int role, int32_t y)
{
    if (muted(role))
        cv_rect(black_x(role) - 5, y, 11, 2, C_WARN);
}

/* concentric anti-aliased rings, n of them from r0 every gap, in one pass over their box; nothing
 * below ymax */
static void rings(float cx, float cy, float r0, float gap, int n, uint16_t c, uint32_t a16, int32_t ymax)
{
    float rmax = r0 + gap * (float)(n - 1);
    int32_t x0 = (int32_t)(cx - rmax - 2.0f), x1 = (int32_t)(cx + rmax + 2.0f);
    int32_t y0 = (int32_t)(cy - rmax - 2.0f), y1 = (int32_t)(cy + rmax + 2.0f), x, y;
    if (y1 > ymax)
        y1 = ymax;
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++) {
            float dx = (float)x + 0.5f - cx, dy = (float)y + 0.5f - cy, d = fm_sqrtf(dx * dx + dy * dy), k, a;
            if (d < r0 - 1.5f || d > rmax + 1.5f)
                continue;
            k = fm_floorf((d - r0) / gap + 0.5f);
            k = fm_clampf(k, 0.0f, (float)(n - 1));
            a = 1.1f - fm_fabsf(d - (r0 + k * gap));
            if (a > 0.0f)
                px_blend(x, y, c, (uint32_t)(fm_minf(a, 1.0f) * (float)a16 + 0.5f));
        }
}

/* 808: every voice a speaker cone, as wide as its level; a hit pushes the dust cap out and sends a
 * ring off the cone that lasts as long as the voice's decay. The kick's cone is the big one */
static void stage_808(void)
{
    int bl;
    for (bl = 0; bl < NROLE; bl++) {
        float cx = vx(bl), cy = bl == 0 ? 32.5f : 36.5f, lv = lvl(bl), len = decay_ms(bl);
        uint32_t age = hit_age(bl);
        float h = fade(age, 160.0f), ring = fade(age, len);
        float R = (bl == 0 ? 6.0f + lv * 8.0f : 2.5f + lv * 5.0f) * (1.0f + h * 0.12f);
        uint16_t c = vcol(bl, h);
        cv_line(black_x(bl), 65, black_x(bl), (int32_t)(cy + R + 2.0f), bl == ui.voice ? dim(C_DRUM, 7) : C_LINE);
        if (ring > 0.0f && !muted(bl))
            circle(cx, cy, R + 2.0f + (1.0f - ring) * (bl == 0 ? 22.0f : 12.0f), dim(C_ACT, (int)(ring * 12.0f)));
        circle(cx, cy, R, c);
        if (R > 5.0f)
            circle(cx, cy, R * 0.68f, dim(c, 8));
        disc(cx, cy, R * (0.36f + h * 0.18f), c);
        if (bl == ui.voice)
            circle(cx, cy, R + 3.5f, C_INK);
        mute_bar(bl, (int32_t)(cy + R + 4.0f));
    }
}

/* 909: the panel's running lights along the top (the selected voice's steps glow), every voice an
 * LED meter: its scale as tall as its level, lit by a hit */
static void stage_909(void)
{
    const dpart_t *d = drums();
    int bl, c, ph = seq.playing ? eng_step[TRK_DRUM + kit()] : -1;
    for (c = 0; c < 16; c++) {
        int32_t x = 6 + c * 14 + (c >> 2) * 2;
        int on = sm_get(d->hit[veng(ui.voice)], c);
        box(x + 2, 2, 8, 4, c == ph ? C_ACT : on ? dim(C_DRUM, 9) : (c & 3) ? C_LINE : dim(C_AMB, 5));
        if (c == ph)
            box(x, 1, 12, 6, dim(C_ACT, 5));
    }
    for (bl = 0; bl < NROLE; bl++) {
        int32_t x = black_x(bl) + (int32_t)(pan(bl) * 6.0f) - 3, sg;
        int n = 2 + (int)(lvl(bl) * 8.0f + 0.5f);
        float h = fade(hit_age(bl), decay_ms(bl) * 0.7f);
        int lit = muted(bl) ? 0 : (int)(h * (float)n + 0.99f);
        for (sg = 0; sg < n; sg++) {
            int32_t y = 61 - sg * 5;
            uint16_t col = sg < lit ? (sg >= n - 2 ? C_INK : vcol(bl, 1.0f)) : dim(vcol(bl, 0.0f), bl == ui.voice ? 7 : 4);
            cv_rect(x, y, 7, 3, col);
        }
        if (bl == ui.voice)
            rframe(x - 2, 61 - (n - 1) * 5 - 2, 11, (n - 1) * 5 + 7, 2, C_INK);
        mute_bar(bl, 64);
    }
}

/* 707: its dot-matrix LCD. A pale panel of dots; every voice a column lit as high as its level, the
 * whole column flashing on a hit; the step scans along the top row */
static void stage_707(void)
{
    int bl, row, col, ph = seq.playing ? eng_step[TRK_DRUM + kit()] : -1;
    uint16_t pane = dim(C_SYNTH, 2), off = dim(C_SYNTH, 4);
    box(3, 1, 234, 62, pane);
    rframe(3, 1, 234, 62, 4, dim(C_SYNTH, 6));
    for (col = 0; col < 56; col++)
        for (row = 0; row < 13; row++)
            cv_rect(8 + col * 4, 6 + row * 4, 2, 2, off);
    if (ph >= 0)                                       /* the scan: a lit bar of dots over the step */
        for (col = ph * 56 / 16; col < (ph + 1) * 56 / 16; col++)
            cv_rect(8 + col * 4, 6, 2, 2, C_ACT);
    for (bl = 0; bl < NROLE; bl++) {
        int cc = (black_x(bl) + (int32_t)(pan(bl) * 6.0f) - 8) / 4, n = 1 + (int)(lvl(bl) * 10.0f + 0.5f), k;
        float h = fade(hit_age(bl), decay_ms(bl) * 0.6f);
        uint16_t on = muted(bl) ? dim(C_SYNTH, 6) : blend(bl == ui.voice ? C_DRUM : C_SYNTH, C_INK, (int)(h * 14.0f));
        for (k = 0; k < 2; k++)
            for (row = 0; row < n; row++)
                cv_rect(8 + (cc + k) * 4, 6 + (12 - row) * 4, 2, 2, on);
        if (h > 0.3f && !muted(bl))                     /* a hit: the column reaches to the top */
            for (k = 0; k < 2; k++)
                for (row = n; row < 12; row++)
                    cv_rect(8 + (cc + k) * 4, 6 + (12 - row) * 4, 2, 2, dim(C_INK, (int)(h * 10.0f)));
        if (bl == ui.voice)
            cv_rect(8 + cc * 4 - 1, 58, 10, 1, C_INK);
        mute_bar(bl, 64);
    }
}

/* 606: small, quick, bright. Every voice a ball on a wire, as big as its level; a hit throws it up
 * (higher the louder) and it lands with a squash; its shadow stays on the wire */
static void stage_606(void)
{
    int bl;
    float kick = fade(hit_age(0), 220.0f);
    cv_line(4, 56, 236, 56, C_GRAY);
    for (bl = 0; bl < NROLE; bl++) {
        float cx = vx(bl), lv = lvl(bl), r = 2.5f + lv * 3.5f, T = 300.0f;
        float u = (float)hit_age(bl) / T, up = 0.0f, sq = 0.0f, cy;
        uint16_t c;
        if (!muted(bl) && u < 1.0f)
            up = (10.0f + lv * 34.0f) * 4.0f * u * (1.0f - u);
        else if (!muted(bl) && u < 1.25f)
            sq = 1.0f - (u - 1.0f) * 4.0f;
        cy = 55.5f - r - up + kick * 1.5f;
        c = vcol(bl, up > 0.0f ? 1.0f - u : 0.0f);
        cv_rect((int32_t)(cx - r * (1.0f - up / 50.0f)), 57, (int32_t)(2.0f * r * (1.0f - up / 50.0f)) + 1, 1, dim(C_INK, 4));
        if (sq > 0.0f)
            rbox((int32_t)(cx - r - sq * 2.0f), (int32_t)(55.5f - r * 2.0f + sq * 2.0f), (int32_t)(2.0f * r + sq * 4.0f),
                 (int32_t)(2.0f * r - sq * 2.0f), (int32_t)r, c);
        else
            disc(cx, cy, r, c);
        if (bl == ui.voice)
            circle(cx, cy, r + 2.5f, C_INK);
        mute_bar(bl, 60);
    }
}

/* SP-12: a record turning at the tempo, its grooves catching the light, a kick thumps it; dust drifts
 * through, as much as the kit is crushed (the kick's and the snare's DRIVE). The voices are its pads */
static void stage_sp12(void)
{
    int bl, i;
    uint32_t now = plat_ms();
    float kick = fade(hit_age(0), 200.0f), R = 25.0f + kick * 1.5f, cx = 120.5f, cy = 25.5f;
    float spin = seq.playing ? (float)(now % 60000u) * seq.bpm * (1.0f / 120.0f) * (0.555f / 1000.0f) : 0.0f;
    float a = spin * 6.2831853f;
    float dust = (pot01(kit_target(), veng(0), "Drive") + pot01(kit_target(), veng(1), "Drive")) * 0.5f;
    disc(cx, cy, R, dim(C_LINE, 12));
    rings(cx, cy, 10.0f, 2.5f, 6, dim(C_AMB, 6), 10u, STAGE_H);
    circle(cx, cy, R, dim(C_AMB, 8));
    disc(cx, cy, 7.5f, dim(C_DRUM, 11 + (int)(kick * 5.0f)));
    disc(cx + fm_cosf(a) * 4.5f, cy + fm_sinf(a) * 4.5f, 1.2f, C_INK);
    disc(cx, cy, 1.2f, C_BG);
    cv_line((int32_t)(cx + fm_cosf(a + 2.2f) * 14.0f), (int32_t)(cy + fm_sinf(a + 2.2f) * 14.0f),
            (int32_t)(cx + fm_cosf(a + 2.2f) * 22.0f), (int32_t)(cy + fm_sinf(a + 2.2f) * 22.0f), dim(C_INK, 6));
    cv_line(166, 4, 150, 30, C_GRAY);                  /* the tone arm */
    cv_line(150, 30, 143, 33, C_INK);
    dot(166, 4, 2, C_GRAY);
    for (i = 0; i < 6 + (int)(dust * 30.0f); i++) {   /* dust: a speck drifting up, each on its own path */
        uint32_t hsh = (uint32_t)i * 2654435761u;
        int32_t x = (int32_t)((hsh >> 8) % 236u) + 2, sp = 6 + (int32_t)(hsh >> 26);
        int32_t y = STAGE_H - 4 - (int32_t)(((now / 40u) * (uint32_t)sp / 8u + (hsh >> 3)) % (STAGE_H - 6));
        cv_rect(x, y, 1, 1, dim(C_INK, 4 + (int)(hsh >> 29)));
    }
    for (bl = 0; bl < NROLE; bl++) {
        int32_t x = black_x(bl) + (int32_t)(pan(bl) * 6.0f), sz = 4 + (int32_t)(lvl(bl) * 6.0f);
        float h = fade(hit_age(bl), 180.0f);
        uint16_t c = vcol(bl, h);
        if (x > 92 && x < 150)                         /* under the record: the pads sit lower */
            sz = sz > 7 ? 7 : sz;
        box(x - sz / 2, 62 - sz - (int32_t)(h * 3.0f), sz, sz, h > 0.05f ? c : dim(c, 10));
        if (bl == ui.voice)
            rframe(x - sz / 2 - 2, 60 - sz - (int32_t)(h * 3.0f), sz + 4, sz + 4, 2, C_INK);
        mute_bar(bl, 64);
    }
}

/* ---------------------------------------------- design variants (under review) --- */
/* HOME's view (GLO HOME VIEW, proj.set.home_view): 0 the M2 stages, 1 KIT, 2 ORBIT, 3 BAUHAUS, 4 MACHINE
 * (the user wanted the choice in the settings, 2026-12-09); dev_mix: 0 the grid, 1 LED meters, 2 dot
 * matrix (on MUTE). The simulator's "variant H M" sets them; the one the user picks stays */
static uint8_t dev_mix = 1, dev_syn = 1;     /* MIX: the LED meters (the user's pick, 2026-12-09); dev_syn: SYNTH play, 1 the sounds' scenes (the user's pick, 2026-12-09), 0 the scope */
#define PORT_H 86                              /* a portrait's band: y 0..85 */

typedef struct { float cx, h, ring, lv, tune, dec, tone; uint32_t age; int mu; } vstate_t;
static void vstate(int role, vstate_t *v)
{
    int t = kit_target(), e = veng(role);
    v->age = hit_age(role);
    v->h = fade(v->age, 150.0f);
    v->ring = fade(v->age, decay_ms(role));
    v->lv = lvl(role);
    v->tune = pot01(t, e, "Tune");
    v->dec = pot01(t, e, "Decay");
    v->tone = pot01(t, e, "Tone");
    v->mu = muted(role);
    if (v->mu)
        v->h = v->ring = 0.0f;
}
static uint16_t pcol(int role, const vstate_t *v, uint16_t base)
{
    if (v->mu)
        return C_DIM;
    return blend(dim(base, 9 + (int)(v->lv * 7.0f)), role == ui.voice ? C_INK : C_ACT, (int)(v->h * 13.0f));
}

/* SP-12: the picture sampled and held in blocks, as the crusher does to the sound */
static void crush_band(int32_t y0, int32_t y1, int b)
{
    int32_t x, y, i, j;
    if (b < 2)
        return;
    for (y = y0; y < y1; y += b)
        for (x = 0; x < (int32_t)cv_w; x += b) {
            uint16_t c;
            if (y + cv_oy < cv_y0 || y + cv_oy >= cv_y1)
                continue;
            c = cv_px[(uint32_t)(y + cv_oy) * cv_w + (uint32_t)x];
            for (j = 0; j < b && y + j < y1 && y + j + cv_oy < cv_y1; j++)
                for (i = 0; i < b && x + i < (int32_t)cv_w; i++)
                    cv_px[(uint32_t)(y + j + cv_oy) * cv_w + (uint32_t)(x + i)] = c;
        }
}
static void fill_tri(float ax, float ay, float bx, float by, float cx, float cy, uint16_t c, uint32_t a16)
{
    int32_t y, y0 = (int32_t)fm_minf(ay, fm_minf(by, cy)), y1 = (int32_t)fm_maxf(ay, fm_maxf(by, cy)), x;
    for (y = y0; y <= y1; y++) {
        float py = (float)y + 0.5f, lo = 1e9f, hi = -1e9f;
        const float P[3][2] = {{ax, ay}, {bx, by}, {cx, cy}};
        int k;
        for (k = 0; k < 3; k++) {
            float x0 = P[k][0], y0f = P[k][1], x1 = P[(k + 1) % 3][0], y1f = P[(k + 1) % 3][1];
            if ((py >= y0f && py < y1f) || (py >= y1f && py < y0f)) {
                float xi = x0 + (py - y0f) * (x1 - x0) / (y1f - y0f);
                lo = fm_minf(lo, xi);
                hi = fm_maxf(hi, xi);
            }
        }
        for (x = (int32_t)(lo + 0.5f); x < (int32_t)(hi + 0.5f); x++)
            px_blend(x, y, c, a16);
    }
}
static void thick(float x0, float y0, float x1, float y1, float w, uint16_t c)   /* a round-capped bar */
{
    float dx = x1 - x0, dy = y1 - y0, L = fm_sqrtf(dx * dx + dy * dy), t;
    int n = (int)(L / (w * 0.5f)) + 1, k;
    for (k = 0; k <= n; k++) {
        t = (float)k / (float)n;
        disc(x0 + dx * t, y0 + dy * t, w * 0.5f, c);
    }
}

/* A: KIT. The instrument drawn as a drum kit, flat and geometric: kick in front with the
 * instrument's badge, toms on it, the floor tom, snare, hats, the cymbals. A hit flashes its piece
 * and rings it as long as it decays; TUNE sizes a drum (lower = bigger), the hats open on the open
 * hat. Each instrument draws it its own way: 808 solid, 909 outlined with an LED, 707 in dots,
 * 606 small, SP-12 crushed */
static void kit_drum(float cx, float cy, float r, int role, const vstate_t *v, uint16_t base, int style)
{
    uint16_t c = pcol(role, v, base);
    r *= 1.0f + v->h * 0.08f;
    if (v->ring > 0.0f)
        circle(cx, cy, r + 2.0f + (1.0f - v->ring) * (6.0f + v->dec * 10.0f), dim(C_ACT, (int)(v->ring * 10.0f)));
    if (style == 1) {                                  /* outlined, with a red-eye LED */
        circle(cx, cy, r, c);
        circle(cx, cy, r - 2.5f, dim(c, 8));
        disc(cx + r * 0.62f, cy - r * 0.62f, 1.6f, v->h > 0.1f ? C_ACT : dim(C_DRUM, 8));
    } else if (style == 2) {                           /* 707: dots on a grid inside the shell */
        int32_t x, y;
        circle(cx, cy, r, dim(c, 10));
        for (y = (int32_t)(cy - r); y <= (int32_t)(cy + r); y += 3)
            for (x = (int32_t)(cx - r); x <= (int32_t)(cx + r); x += 3) {
                float dx = (float)x - cx, dy = (float)y - cy;
                if (dx * dx + dy * dy < (r - 2.0f) * (r - 2.0f))
                    cv_rect(x, y, 2, 2, (x / 3 + y / 3) & 1 ? c : dim(c, 7));
            }
    } else {
        disc(cx, cy, r, dim(c, 6 + (int)(v->tone * 4.0f)));
        circle(cx, cy, r, c);
        disc(cx, cy, r * 0.42f, c);
    }
    if (role == ui.voice)
        circle(cx, cy, r + 3.0f, C_INK);
}
static void port_kit(void)
{
    static const uint8_t style_of[NDINST] = {0, 1, 2, 0, 0};
    int in = ui.inst[M_DRUM], st = style_of[in], r;
    float S = in == 3 ? 0.82f : 1.0f, ox = 120.0f, oy = 50.0f;
    vstate_t v[NROLE];
    for (r = 0; r < NROLE; r++)
        vstate(r, &v[r]);
#define PX(x) (ox + ((x) - 120.0f) * S)
#define PY(y) (oy + ((y) - 50.0f) * S)
    /* hats, left: the top one lifts on the open hat, shuts on the closed */
    {
        float gap = 1.0f + v[R_OH].ring * 7.0f * (1.0f - v[R_CH].h);
        uint16_t c = pcol(R_CH, &v[R_CH], C_AMB), co = pcol(R_OH, &v[R_OH], C_AMB);
        cv_line((int32_t)PX(24), (int32_t)PY(30), (int32_t)PX(24), (int32_t)PY(84), C_LINE);
        thick(PX(6), PY(32), PX(42), PY(32), 3.0f * S, c);
        thick(PX(6), PY(30 - gap), PX(42), PY(30 - gap), 3.0f * S, co);
        if (ui.voice == R_CH || ui.voice == R_OH)
            rframe((int32_t)PX(2), (int32_t)PY(20), (int32_t)(44 * S), (int32_t)(18 * S), 3, C_INK);
    }
    /* ride / cowbell and the crash: tilted bars that rock while they ring */
    {
        float t1 = fm_sinf((float)v[R_X1].age * 0.03f) * v[R_X1].ring * 6.0f;
        float t2 = fm_sinf((float)v[R_X2].age * 0.04f) * v[R_X2].ring * 4.0f;
        cv_line((int32_t)PX(206), (int32_t)PY(18), (int32_t)PX(206), (int32_t)PY(84), C_LINE);
        thick(PX(184), PY(14 + t1), PX(228), PY(8 - t1), 3.0f * S, pcol(R_X1, &v[R_X1], C_AMB));
        disc(PX(206), PY(11), 2.5f * S, pcol(R_X1, &v[R_X1], C_INK));
        if (kit())                                     /* 808 engine: a cowbell on the kick */
            fill_tri(PX(114), PY(14 - v[R_X2].h * 2), PX(126), PY(14 - v[R_X2].h * 2), PX(120), PY(26), pcol(R_X2, &v[R_X2], C_WARN), 16u);
        else
            thick(PX(56 - t2), PY(8 + t2), PX(92), PY(10 - t2), 2.5f * S, pcol(R_X2, &v[R_X2], C_AMB));
        if (ui.voice == R_X1)
            rframe((int32_t)PX(180), (int32_t)PY(2), (int32_t)(52 * S), (int32_t)(18 * S), 3, C_INK);
        if (ui.voice == R_X2)
            rframe((int32_t)(kit() ? PX(110) : PX(52)), (int32_t)PY(2), (int32_t)((kit() ? 20 : 44) * S), (int32_t)(26 * S), 3, C_INK);
    }
    /* snare: a flat drum on its stand, the wires rattling under it as long as it rings */
    {
        const vstate_t *q = &v[R_SD];
        uint16_t c = pcol(R_SD, q, C_DRUM);
        int32_t x0 = (int32_t)PX(40), y0 = (int32_t)PY(46 - q->h * 2), w = (int32_t)(40 * S), k;
        cv_line((int32_t)PX(60), y0 + 12, (int32_t)PX(60), (int32_t)PY(84), C_LINE);
        if (q->ring > 0.0f)
            rframe(x0 - 3, y0 - 3, w + 6, (int32_t)(16 * S) + 6, 4, dim(C_ACT, (int)(q->ring * 9.0f)));
        box(x0, y0, w, (int32_t)(5 * S), st == 1 ? dim(c, 6) : c);
        box(x0, y0 + (int32_t)(5 * S), w, (int32_t)(9 * S), dim(c, st == 1 ? 4 : 9));
        if (st == 1)
            rframe(x0, y0, w, (int32_t)(14 * S), 2, c);
        for (k = 0; k < 9; k++) {                      /* the wires */
            int32_t wx = x0 + 3 + k * (w - 6) / 9, j = (int32_t)(q->ring * 2.0f * ((k + (int32_t)(q->age / 30u)) & 1 ? 1 : -1));
            cv_line(wx, y0 + (int32_t)(15 * S) + j, wx + (w - 6) / 9, y0 + (int32_t)(15 * S) - j, dim(C_INK, 4 + (int)(q->ring * 8.0f)));
        }
        disc((float)(x0 + w - 2), (float)y0 + 1.0f, 2.0f, pcol(R_RS, &v[R_RS], C_INK));   /* the rim */
        if (ui.voice == R_SD || ui.voice == R_RS)
            rframe(x0 - 3, y0 - 3, w + 6, (int32_t)(20 * S) + 6, 4, C_INK);
    }
    /* clap: a burst over the snare */
    {
        const vstate_t *q = &v[R_CP];
        float cx = PX(88), cy = PY(28), L = 3.0f + q->ring * 8.0f;
        int k;
        for (k = 0; k < 8; k++) {
            float a = (float)k * 0.785398f;
            cv_line((int32_t)(cx + fm_cosf(a) * 3.0f), (int32_t)(cy + fm_sinf(a) * 3.0f), (int32_t)(cx + fm_cosf(a) * (3.0f + L)),
                    (int32_t)(cy + fm_sinf(a) * (3.0f + L)), pcol(R_CP, q, C_WARN));
        }
        if (ui.voice == R_CP)
            circle(cx, cy, 14.0f, C_INK);
    }
    /* the drums */
    kit_drum(PX(196), PY(58), (13.0f + (1.0f - v[R_LT].tune) * 4.0f) * S, R_LT, &v[R_LT], C_AMB, st);
    kit_drum(PX(120), PY(56), (20.0f + (1.0f - v[R_BD].tune) * 8.0f) * S, R_BD, &v[R_BD], C_DRUM, st);
    kit_drum(PX(98), PY(22), (8.0f + (1.0f - v[R_MT].tune) * 3.0f) * S, R_MT, &v[R_MT], C_AMB, st);
    kit_drum(PX(144), PY(22), (7.0f + (1.0f - v[R_HT].tune) * 3.0f) * S, R_HT, &v[R_HT], C_AMB, st);
    {                                                  /* the badge on the kick */
        int32_t w = tw(&FONT_T, DINST[in].name) + 8;
        box((int32_t)PX(120) - w / 2, (int32_t)PY(52), w, 10, C_BG);
        text_c((int32_t)PX(120), vc(&FONT_T, (int32_t)PY(52), 10), &FONT_T, DINST[in].name, C_INK);
    }
#undef PX
#undef PY
    if (in == 4)                                       /* SP-12: crushed, as hard as the kit */
        crush_band(0, PORT_H, 1 + (int)((pot01(kit_target(), veng(0), "Drive") + pot01(kit_target(), veng(1), "Drive")) * 2.0f));
}

/* B: ORBIT. The kick a planet at the centre, as big as it is low; the other voices moons on tilted
 * orbits (hats outermost and quickest), one turn per bar at the tempo; a hit flares a moon and
 * leaves a trail as long as its decay. Moons behind the planet are drawn first */
static void port_orbit(void)
{
    static const uint8_t ring_of[NROLE] = {0, 2, 3, 6, 6, 4, 4, 5, 3, 5, 1};
    static const uint8_t speed_of[NROLE] = {0, 1, 1, 2, 2, 1, 1, 1, 2, 1, 1};
    uint32_t now = plat_ms();
    float bar = (float)(now % 1000000u) * seq.bpm * (1.0f / 240000.0f), cx = 120.5f, cy = 43.5f;
    int r, pass, i;
    vstate_t v[NROLE];
    for (i = 0; i < 40; i++) {                         /* stars */
        uint32_t hsh = (uint32_t)(i + 1) * 2654435761u;
        cv_rect((int32_t)(hsh % 240u), (int32_t)((hsh >> 12) % PORT_H), 1, 1, dim(C_INK, 2 + (int)((hsh >> 20) % 4u) + (((now >> 9) + hsh) % 7u == 0 ? 4 : 0)));
    }
    for (r = 0; r < NROLE; r++)
        vstate(r, &v[r]);
    for (r = 1; r < NROLE; r++) {                      /* the orbits */
        float rx = 26.0f + (float)ring_of[r] * 15.0f;
        if (r == 3 || r == 5 || r == 2 || r == 7 || r == 9 || r == 10 || r == 1)
            rings(cx, cy, rx, 1.0f, 1, dim(C_LINE, 10), 6u, PORT_H);
    }
    for (pass = 0; pass < 2; pass++) {
        if (pass == 1) {                               /* the planet */
            const vstate_t *q = &v[R_BD];
            float R = (9.0f + (1.0f - q->tune) * 9.0f) * (1.0f + q->h * 0.15f);
            uint16_t c = pcol(R_BD, q, C_DRUM);
            if (q->ring > 0.0f)
                rings(cx, cy, R + 3.0f + (1.0f - q->ring) * 20.0f, 4.0f, 2, C_ACT, (uint32_t)(q->ring * 12.0f), PORT_H);
            disc(cx, cy, R, dim(c, 10));
            disc(cx - R * 0.25f, cy - R * 0.25f, R * 0.55f, c);
            thick(cx - R * 1.7f, cy + R * 0.25f, cx + R * 1.7f, cy - R * 0.25f, 1.5f, dim(C_INK, 8));
            if (ui.voice == R_BD)
                circle(cx, cy, R + 4.0f, C_INK);
        }
        for (r = 1; r < NROLE; r++) {
            const vstate_t *q = &v[r];
            float rx = 26.0f + (float)ring_of[r] * 15.0f, ry = rx * 0.32f, a = (bar * (float)speed_of[r] + (float)r * 0.37f) * 6.2831853f;
            float mx = cx + fm_cosf(a) * rx, my = cy + fm_sinf(a) * ry, m = 1.8f + q->lv * 2.8f + q->h * 2.5f, k;
            int front = fm_sinf(a) > 0.0f;
            uint16_t c = pcol(r, q, r == R_SD ? C_DRUM : r == R_CP ? C_WARN : C_AMB);
            if (front != pass)
                continue;
            for (k = 1; k <= 6; k++)                   /* the trail */
                if (q->ring > 0.0f) {
                    float b = a - k * 0.09f * (0.5f + q->dec);
                    disc(cx + fm_cosf(b) * rx, cy + fm_sinf(b) * ry, m * (1.0f - k / 7.0f), dim(C_ACT, (int)(q->ring * (12.0f - k * 1.6f))));
                }
            disc(mx, my, m, c);
            if (r == ui.voice)
                circle(mx, my, m + 2.5f, C_INK);
        }
    }
    text_c(120, 76, &FONT_T, DINST[ui.inst[M_DRUM]].name, dim(C_INK, 7));
}

/* C: BAUHAUS. A poster of flat shapes that dances: kick a big circle, snare a square, hats two
 * bars, toms half circles, clap a triangle, cymbals long thin lines, the rim a dot. A hit makes its
 * shape jump and flash; TUNE scales it, its decay is how long it wobbles. Shapes overlap, see-through */
static void port_bauhaus(void)
{
    int r;
    vstate_t v[NROLE];
    for (r = 0; r < NROLE; r++)
        vstate(r, &v[r]);
    {
        const vstate_t *q = &v[R_BD];
        float R = (22.0f + (1.0f - q->tune) * 10.0f) * (1.0f + q->h * 0.1f);
        disc(78.0f, 54.0f, R, pcol(R_BD, q, C_DRUM));
        if (ui.voice == R_BD)
            circle(78.0f, 54.0f, R + 3.0f, C_INK);
    }
    {
        const vstate_t *q = &v[R_SD];
        float w = 30.0f + (1.0f - q->tune) * 8.0f, wob = fm_sinf((float)q->age * 0.05f) * q->ring * 4.0f;
        uint16_t c = pcol(R_SD, q, C_SYNTH);
        int32_t x = (int32_t)(112.0f + wob), y = (int32_t)(20.0f - q->h * 4.0f), y2;
        for (y2 = 0; y2 < (int32_t)w; y2++)
            for (int32_t x2 = 0; x2 < (int32_t)w; x2++)
                px_blend(x + x2, y + y2, c, 11u);
        if (ui.voice == R_SD)
            frame(x - 3, y - 3, (int32_t)w + 6, (int32_t)w + 6, C_INK);
    }
    {                                                  /* hats: two bars, apart while the open one rings */
        float gap = 3.0f + v[R_OH].ring * 10.0f;
        box(172, (int32_t)(14.0f - gap * 0.5f), 56, 4, pcol(R_OH, &v[R_OH], C_AMB));
        box(172, (int32_t)(18.0f + gap * 0.5f), 56, 4, pcol(R_CH, &v[R_CH], C_AMB));
        if (ui.voice == R_CH || ui.voice == R_OH)
            frame(168, 2, 64, 30, C_INK);
    }
    {                                                  /* clap: a triangle */
        const vstate_t *q = &v[R_CP];
        float s2 = 14.0f + q->h * 5.0f, cx = 164.0f, cy = 58.0f;
        fill_tri(cx - s2, cy + s2 * 0.8f, cx + s2, cy + s2 * 0.8f, cx, cy - s2 * 0.9f, pcol(R_CP, q, C_WARN), 12u);
        if (ui.voice == R_CP)
            circle(cx, cy + 2.0f, s2 + 5.0f, C_INK);
    }
    {                                                  /* toms: half circles, rising in pitch */
        static const float tx[3] = {200.0f, 220.0f, 234.0f};
        for (r = 0; r < 3; r++) {
            const vstate_t *q = &v[R_LT + r];
            float R = (9.0f - r * 2.0f + (1.0f - q->tune) * 3.0f) * (1.0f + q->h * 0.2f);
            int32_t x, y;
            uint16_t c = pcol(R_LT + r, q, C_AMB);
            for (y = (int32_t)(84.0f - R); y < 84; y++)
                for (x = (int32_t)(tx[r] - R); x <= (int32_t)(tx[r] + R); x++) {
                    float dx = (float)x + 0.5f - tx[r], dy = (float)y + 0.5f - 84.0f;
                    if (dx * dx + dy * dy < R * R)
                        px_blend(x, y, c, 12u);
                }
            if (ui.voice == R_LT + r)
                circle(tx[r], 84.0f, R + 3.0f, C_INK);
        }
    }
    {                                                  /* cymbals: long lines across, swinging */
        float s1 = fm_sinf((float)v[R_X1].age * 0.02f) * v[R_X1].ring * 8.0f, s2 = fm_sinf((float)v[R_X2].age * 0.03f) * v[R_X2].ring * 6.0f;
        thick(8.0f, 10.0f + s1, 150.0f, 2.0f - s1, 1.6f, pcol(R_X1, &v[R_X1], C_INK));
        thick(100.0f, 80.0f - s2, 236.0f, 70.0f + s2, 1.6f, pcol(R_X2, &v[R_X2], C_INK));
        if (ui.voice == R_X1)
            frame(4, 0, 150, 16, C_INK);
        if (ui.voice == R_X2)
            frame(98, 62, 140, 22, C_INK);
    }
    disc(150.0f, 36.0f, 3.0f + v[R_RS].h * 3.0f, pcol(R_RS, &v[R_RS], C_INK));
    if (ui.voice == R_RS)
        circle(150.0f, 36.0f, 8.0f, C_INK);
    cv_text(6, 76, &FONT_T, DINST[ui.inst[M_DRUM]].name, dim(C_INK, 7));
    if (ui.inst[M_DRUM] == 4)
        crush_band(0, PORT_H, 1 + (int)((pot01(kit_target(), veng(0), "Drive") + pot01(kit_target(), veng(1), "Drive")) * 2.0f));
}

/* D: MACHINE. The instrument's own machine, abstracted: its layout in a few flat shapes, alive. The
 * knobs point where the voices' pots are, the faders sit at their levels, a hit lights its column,
 * the step buttons run with the playhead and glow on the selected voice's steps */
static void mknob(float cx, float cy, float r, float v, uint16_t ring, uint16_t ind)
{
    float a = 2.356f + v * 4.712f;                     /* 7 o'clock .. 5 o'clock */
    disc(cx, cy, r, ring);
    cv_line((int32_t)cx, (int32_t)cy, (int32_t)(cx + fm_cosf(a) * (r - 0.5f)), (int32_t)(cy + fm_sinf(a) * (r - 0.5f)), ind);
}
static void msteps(int32_t x0, int32_t y, int32_t w, int32_t h, int32_t gap, const uint16_t grp[4], int led)
{
    const dpart_t *d = drums();
    int c, ph = seq.playing ? eng_step[TRK_DRUM + kit()] : -1;
    for (c = 0; c < 16; c++) {
        int32_t x = x0 + c * (w + gap) + (c >> 2) * gap;
        int on = sm_get(d->hit[veng(ui.voice)], c);
        if (led) {                                     /* a key with its LED over it (909) */
            box(x, y + 4, w, h - 4, grp[c >> 2]);
            box(x + w / 2 - 1, y, 3, 2, c == ph ? C_ACT : on ? C_REC : dim(C_REC, 4));
        } else
            box(x, y, w, h, c == ph ? C_ACT : on ? blend(grp[c >> 2], C_INK, 8) : grp[c >> 2]);
    }
}
static float hitv(int role) { return muted(role) ? 0.0f : fade(hit_age(role), 160.0f); }

static void mach_808(void)
{
    uint16_t grp[4] = {dim(C_DRUM, 12), dim(C_WARN, 12), dim(C_WARN, 8), dim(C_INK, 10)};
    int r;
    box(4, 2, 232, 82, dim(C_LINE, 14));                 /* the body */
    cv_rect(4, 48, 232, 1, C_BG);
    text_c(30, vc(&FONT_B, 54, 16), &FONT_B, "808", C_INK);
    for (r = 0; r < NROLE; r++) {                        /* a column of pots per voice: level, tune, decay */
        float cx = 21.5f + (float)r * 21.0f, h = hitv(r);
        int t = kit_target(), e = veng(r);
        uint16_t ring = r == ui.voice ? C_DRUM : dim(C_INK, 6), ind = C_BG;
        if (h > 0.05f)
            box((int32_t)cx - 9, 5, 18, 40, dim(C_ACT, (int)(h * 8.0f)));
        mknob(cx, 13.5f, 5.5f, pot01(t, e, "Level"), muted(r) ? C_DIM : blend(ring, C_ACT, (int)(h * 12.0f)), ind);
        mknob(cx, 28.5f, 4.0f, pot01(t, e, "Tune"), dim(C_INK, 5), ind);
        mknob(cx, 40.5f, 4.0f, pot01(t, e, "Decay"), dim(C_INK, 5), ind);
    }
    msteps(54, 58, 9, 18, 2, grp, 0);
}

static void mach_909(void)
{
    uint16_t grp[4] = {dim(C_INK, 8), dim(C_INK, 8), dim(C_INK, 8), dim(C_INK, 8)};
    int r;
    box(4, 2, 232, 82, dim(C_AMB, 4));                   /* silver-grey body, a dark band for the voices */
    box(8, 6, 224, 40, dim(C_LINE, 12));
    for (r = 0; r < NROLE; r++) {
        float cx = 20.5f + (float)r * 20.0f, h = hitv(r);
        int t = kit_target(), e = veng(r);
        mknob(cx, 15.5f, 5.0f, pot01(t, e, "Tune"), dim(C_INK, 9), C_BG);
        mknob(cx, 31.5f, 5.0f, pot01(t, e, "Level"), r == ui.voice ? C_DRUM : dim(C_INK, 9), C_BG);
        box((int32_t)cx - 4, 40, 9, 3, h > 0.05f ? blend(C_REC, C_INK, (int)(h * 8.0f)) : dim(C_REC, 4));
    }
    text_r(230, vc(&FONT_T, 50, 10), &FONT_T, "909", dim(C_INK, 8));
    msteps(10, 62, 10, 18, 3, grp, 1);
}

static void mach_707(void)
{
    const dpart_t *d = drums();
    int r, c, ph = seq.playing ? eng_step[TRK_DRUM + kit()] : -1;
    box(4, 2, 232, 82, dim(C_LINE, 13));
    for (r = 0; r < 10; r++) {                           /* ten level faders */
        int32_t x = 12 + r * 9, y0 = 10, hgt = 52;
        float lv = lvl(r), h = hitv(r);
        cv_rect(x + 2, y0, 1, hgt, C_BG);
        box(x, y0 + (int32_t)((1.0f - lv) * (float)(hgt - 6)), 5, 6,
            muted(r) ? C_DIM : blend(r == ui.voice ? C_DRUM : dim(C_INK, 10), C_ACT, (int)(h * 12.0f)));
    }
    box(108, 8, 124, 58, dim(C_SYNTH, 3));               /* the LCD: the beat as dots, a row per voice */
    rframe(108, 8, 124, 58, 3, dim(C_SYNTH, 7));
    for (r = 0; r < NROLE; r++)
        for (c = 0; c < 16; c++) {
            int on = sm_get(d->hit[veng(r)], c);
            uint16_t col = on ? (c == ph ? C_INK : r == ui.voice ? C_DRUM : C_SYNTH) : c == ph ? dim(C_ACT, 7) : dim(C_SYNTH, 5);
            cv_rect(113 + c * 7 + (c >> 2), 12 + r * 5, 4, 3, col);
        }
    text_c(170, vc(&FONT_T, 70, 10), &FONT_T, "707", dim(C_INK, 9));
}

static void mach_606(void)
{
    uint16_t grp[4] = {dim(C_INK, 10), dim(C_INK, 10), dim(C_INK, 10), dim(C_INK, 10)};
    int r;
    box(36, 4, 168, 80, dim(C_AMB, 5));                  /* small, silver, striped sides */
    for (r = 0; r < 5; r++) {
        cv_rect(38 + r * 3, 6, 1, 76, dim(C_INK, 7));
        cv_rect(200 - r * 3, 6, 1, 76, dim(C_INK, 7));
    }
    for (r = 0; r < 7; r++) {                            /* its seven voices: a pot each */
        static const uint8_t role[7] = {R_BD, R_SD, R_LT, R_HT, R_X1, R_OH, R_CH};
        float cx = 66.5f + (float)r * 18.0f, h = hitv(role[r]);
        mknob(cx, 18.5f, 5.5f, lvl(role[r]), muted(role[r]) ? C_DIM : blend(role[r] == ui.voice ? C_DRUM : dim(C_INK, 10), C_ACT, (int)(h * 12.0f)), C_BG);
        disc(cx, 30.5f, 1.5f, h > 0.05f ? C_REC : dim(C_REC, 4));
    }
    text_c(120, vc(&FONT_T, 38, 10), &FONT_T, "606", dim(C_INK, 9));
    msteps(62, 56, 6, 12, 2, grp, 0);
}

static void mach_sp12(void)
{
    int r;
    char t[8];
    box(4, 2, 232, 82, dim(C_LINE, 14));
    for (r = 0; r < 8; r++) {                            /* eight faders over eight pads */
        int32_t x = 92 + r * 18;
        float lv = lvl(r), h = hitv(r);
        uint16_t c = muted(r) ? C_DIM : blend(r == ui.voice ? C_DRUM : dim(C_INK, 9), C_ACT, (int)(h * 12.0f));
        cv_rect(x + 6, 6, 1, 30, C_BG);
        box(x + 3, 6 + (int32_t)((1.0f - lv) * 24.0f), 7, 6, c);
        box(x, 46 - (int32_t)(h * 2.0f), 14, 14, h > 0.05f ? c : dim(c, 7));
    }
    for (r = 8; r < NROLE; r++) {                        /* the rest: small pads on the left */
        float h = hitv(r);
        box(12 + (r - 8) * 22, 48, 16, 12, h > 0.05f ? C_ACT : dim(r == ui.voice ? C_DRUM : C_INK, 6));
    }
    crush_band(0, PORT_H, 1 + (int)((pot01(kit_target(), veng(0), "Drive") + pot01(kit_target(), veng(1), "Drive")) * 2.0f));
    box(10, 7, 70, 22, dim(C_REC, 3));                   /* the red display: the tempo, readable over the grit */
    put_i(t, (int32_t)(seq.bpm + 0.5f));
    text_c(45, vc(&FONT_B, 8, 20), &FONT_B, t, C_REC);
    text_c(45, vc(&FONT_T, 32, 10), &FONT_T, "SP-12", dim(C_INK, 8));
}

static void port_machine(void)
{
    switch (ui.inst[M_DRUM]) {
    case 1: mach_909(); break;
    case 2: mach_707(); break;
    case 3: mach_606(); break;
    case 4: mach_sp12(); break;
    default: mach_808(); break;
    }
}

static void draw_drum_home(void)
{
    int sel = ui.voice;
    char t[24];
    if (proj.set.home_view) {                          /* a portrait: the instrument itself */
        switch (proj.set.home_view) {
        case 1: port_kit(); break;
        case 2: port_orbit(); break;
        case 4: port_machine(); break;
        default: port_bauhaus(); break;
        }
        cv_rect(0, PORT_H + 1, 240, 1, C_LINE);
        cv_text(6, vc(&FONT_B, PORT_H + 4, 20), &FONT_B, ROLE_N[kit()][sel], C_INK);
        text_r(234, vc(&FONT_XS, PORT_H + 4, 20), &FONT_XS, muted(sel) ? "MUTED" : ui.rec ? "REC" : "TAP HOME: TEMPO",
               muted(sel) ? C_WARN : ui.rec ? C_REC : C_DIM);
        step_lane(124, sel, C_DRUM);
        return;
    }
    cv_rect(0, 66, 240, 1, C_LINE);                    /* the keys' edge */
    switch (ui.inst[M_DRUM]) {
    case 1: stage_909(); break;
    case 2: stage_707(); break;
    case 3: stage_606(); break;
    case 4: stage_sp12(); break;
    default: stage_808(); break;
    }
    put_s(put_s(t, ui.rec ? "REC  " : ""), "TAP HOME: TEMPO");
    if (ui.rec || ui.inst[M_DRUM] == 0 || ui.inst[M_DRUM] == 3)
        text_r(234, 2, &FONT_XS, t, ui.rec ? C_REC : C_DIM);
    cv_text(6, vc(&FONT_M, 72, 26), &FONT_M, ROLE_N[kit()][sel], C_INK);
    text_r(234, vc(&FONT_XS, 74, 22), &FONT_XS, muted(sel) ? "MUTED" : ROLE_S[kit()][sel],
           muted(sel) ? C_WARN : C_GRAY);
    step_lane(114, sel, C_DRUM);
}

/* MIX variants: every voice a meter, one look for every instrument; black keys mute */
static void draw_mix(void)
{
    int bl;
    for (bl = 0; bl < NROLE; bl++) {
        int32_t cx = 12 + bl * 21, sg;
        vstate_t q;
        int n, lit;
        vstate(bl, &q);
        n = 3 + (int)(q.lv * 15.0f + 0.5f);
        lit = q.mu ? 0 : (int)(fade(q.age, decay_ms(bl) * 0.7f) * (float)n + 0.99f);
        if (dev_mix == 1) {                            /* LED meters */
            for (sg = 0; sg < 18; sg++) {
                int32_t y = 104 - sg * 5;
                uint16_t c = sg >= n ? (sg & 1 ? C_BG : dim(C_LINE, 8)) : sg < lit ? (sg >= n - 2 ? C_INK : bl == ui.voice ? C_DRUM : C_ACT)
                                                                                  : dim(q.mu ? C_DIM : bl == ui.voice ? C_DRUM : C_AMB, 5);
                cv_rect(cx - 7, y, 15, 3, c);
            }
        } else {                                       /* dot matrix */
            int32_t row, k;
            if (bl == 0)
                box(1, 6, 238, 104, dim(C_SYNTH, 2));
            for (row = 0; row < 24; row++)
                for (k = 0; k < 4; k++) {
                    int on = row < n * 24 / 18, hot = row < lit * 24 / 18;
                    uint16_t c = hot ? (row >= n * 24 / 18 - 2 ? C_INK : bl == ui.voice ? C_DRUM : C_SYNTH)
                                     : on ? dim(q.mu ? C_DIM : bl == ui.voice ? C_DRUM : C_SYNTH, 7) : dim(C_SYNTH, 4);
                    cv_rect(cx - 7 + k * 4, 104 - row * 4, 2, 2, c);
                }
        }
        {                                              /* pan: a tick under the meter */
            int32_t px = cx + (int32_t)(pan(bl) * 14.0f);
            cv_rect(cx - 7, 112, 15, 1, C_LINE);
            cv_rect(px - 1, 111, 3, 3, q.mu ? C_DIM : C_SYNTH);
        }
        text_c(cx, vc(&FONT_T, 118, 12), &FONT_T, ROLE_S[kit()][bl], q.mu ? C_WARN : bl == ui.voice ? C_INK : C_GRAY);
        if (q.mu)
            cv_rect(cx - 7, 132, 15, 2, C_WARN);
        if (bl == ui.voice)
            rframe(cx - 10, 2, 21, 134, 3, dim(C_DRUM, 9));
    }
}

static void draw_drum_edit(void)
{
    int sel = ui.voice, k, n;
    int t = kit_target(), v = veng(sel);
    float h = hit_of(sel), tune = pot01(t, v, "Tune"), dec = pot01(t, v, "Decay"), r = 15.0f + h * 7.0f;
    float gap = 9.0f - tune * 4.0f;
    uint16_t c = blend(C_SYNTH, C_DRUM, 4 + (int)(pot01(t, v, "Tone") * 12.0f));
    n = 1 + (int)(dec * 6.0f);                         /* decay: how far the rings reach */
    for (k = n; k >= 1; k--)
        circle(66.5f, 69.5f, r + 4.0f + (float)k * gap, dim(c, 12 - k * 10 / (n + 1) - (int)((1.0f - h) * 3.0f)));
    voice_shape(sel, 66.5f, 69.5f, r, blend(c, C_ACT, (int)(h * 10.0f)));
    cv_text(132, vc(&FONT_M, 34, 26), &FONT_M, ROLE_N[kit()][sel], C_INK);
    {
        char s[24];
        put_s(put_s(put_s(s, inst_name(M_DRUM)), "  "), flav_name(M_DRUM));
        cv_text(132, vc(&FONT_XS, 62, 14), &FONT_XS, s, C_GRAY);
    }
    cv_text(132, vc(&FONT_XS, 96, 14), &FONT_XS, "BLACK KEYS: VOICE", C_DIM);
}

/* the beat as a grid: a row per voice (in key order), a column per step */
static void draw_drum_seq(void)
{
    if (ui.page == P_MUTE && dev_mix) {
        draw_mix();
        return;
    }
    const dpart_t *d = drums();
    int r, c, ph = seq.playing ? eng_step[TRK_DRUM + kit()] : -1, mute_pg = ui.page == P_MUTE;
    if (ph >= 0)
        box(27 + ph * 13 + (ph >> 2) - 1, 2, 13, MAIN_H - 4, dim(C_ACT, 3));
    for (r = 0; r < NROLE; r++) {
        int32_t y = 4 + r * 12;
        int sel = r == ui.voice, mu = muted(r);
        uint16_t rc = mu ? C_DIM : sel ? C_DRUM : C_AMB;
        if (mute_pg) {                                 /* MUTE: each voice a chip, lit while it plays */
            box(1, y, 23, 11, mu ? C_LINE : dim(C_ACT, 12));
            text_c(12, vc(&FONT_T, y, 11), &FONT_T, ROLE_S[kit()][r], mu ? C_DIM : C_ONFILL);
        } else
            cv_text(4, vc(&FONT_T, y, 11), &FONT_T, ROLE_S[kit()][r], sel ? C_INK : mu ? C_DIM : C_GRAY);
        for (c = 0; c < 16; c++) {
            int32_t x = 27 + c * 13 + (c >> 2);
            int on = sm_get(d->hit[veng(r)], c);
            if (on) {
                uint16_t f = c == ph && !mu ? C_ACT : rc;
                box(x, y + 1, 11, 9, sm_get(d->accent, c) ? blend(f, C_INK, mu ? 0 : 6) : dim(f, sel ? 16 : 11));
            } else
                cv_rect(x + 4, y + 5, 3, 1, (c & 3) ? C_LINE : C_DIM);
        }
        if (sel && !mute_pg)
            rframe(25, y - 1, 214, 13, 3, dim(C_DRUM, 9));
    }
}


/* a little keyboard of the 27 keys, the ones held lit, the Cs marked */
static void mini_keys(int32_t y, int32_t h)
{
    int i;
    for (i = 0; i < NKEYS; i++)
        if (KEY_WHITE[i] >= 0) {
            int32_t x = KEY_WHITE[i] * 15;
            rbox(x + 1, y, 13, h, 2, (ui.keys >> i & 1u) ? C_ACT : C_DIM);
            if (i % 12 == 7)
                dot(x + 7, y + h - 5, 1, C_BG);
        }
    for (i = 0; i < NKEYS; i++)
        if (KEY_BLACK[i] >= 0) {
            int32_t x = black_x(KEY_BLACK[i]);
            rbox(x - 5, y - 1, 11, h * 3 / 5 + 1, 2, C_BG);
            rbox(x - 4, y, 9, h * 3 / 5, 2, (ui.keys >> i & 1u) ? C_ACT : C_LINE);
        }
}

/* ---- SYNTH scene helpers. The OP-1 rule: what a knob turns is in the picture,
 * in that knob's colour; the sound's level moves it; the held notes are there by pitch ---- */
/* the play page's knob j: its value 0..1 (the flavor's macro; ACID: the 303's knob) */
static float syn_kv(int j)
{
    if (!syn_acid()) {
        const sflavor_t *f = sflav();
        const sparam_t *sp = sparam(f->eng, f->macro[j & 3]);
        int m = sp->hi - sp->lo;
        return m ? (float)(ui.syn[f->macro[j & 3]] - sp->lo) / (float)m : 0.0f;
    } else {
        knob_t k[4];
        uint8_t pg = ui.page;
        int m;
        ui.page = P_HOME;
        page_knobs(k);
        ui.page = pg;
        m = kmax(&k[j & 3]);
        return m ? (float)kget(&k[j & 3]) / (float)m : 0.0f;
    }
}
/* the colour of a SYNTH parameter in the picture: its knob's, when a play-page knob turns it */
static uint16_t syn_pcol(int sp, uint16_t other)
{
    int j;
    if (syn_acid())
        return other;
    for (j = 0; j < 4; j++)
        if (sflav()->macro[j] == sp)
            return C_KNOB(j);
    return other;
}
static float syn_p01(int sp)
{
    const sparam_t *q = sparam(sflav()->eng, sp);
    int m = q->hi - q->lo;
    return m ? (float)(ui.syn[sp] - q->lo) / (float)m : 0.0f;
}
static float syn_level(void) { return fm_minf((float)eng_peak[syn_acid() ? PART_303A : PART_BRK] / 20000.0f, 1.0f); }
/* the pitch classes the held keys sound (bit i = C + i) */
static uint32_t syn_held_pcs(void)
{
    uint8_t h[24];
    uint32_t m = 0;
    int n = held_notes(h), i;
    for (i = 0; i < n; i++)
        m |= 1u << (h[i] % 12);
    if (syn_acid() && ui.note)
        m |= 1u << (ui.note % 12);
    return m;
}
static void syn_info(void)                            /* the info layer: note or chord, octave */
{
    char t[16];
    if (ui.last_note && (ui.keys || ui.note || plat_ms() - ui.note_t < 2500u)) {
        if (ui.chord_n[0])
            put_s(t, ui.chord_n);
        else
            put_note(t, ui.last_note);
        box(4, 4, tw(&FONT_M, t) + 12, 28, ui.note || ui.keys ? C_SYNTH : dim(C_SYNTH, 6));
        cv_text(10, vc(&FONT_M, 4, 28), &FONT_M, t, C_ONFILL);
    } else
        cv_text(6, 6, &FONT_XS, flav_name(M_SYNTH), C_GRAY);
    put_i(put_s(t, "OCT "), ui.oct);
    text_r(234, 6, &FONT_XS, t, ui.oct ? C_HI : C_DIM);
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static float syn_wave(int w, float ph)               /* -1..1, ph in cycles */
{
    float f = ph - fm_floorf(ph);
    switch (w) {
    case 1: return f < 0.5f ? 0.8f : -0.8f;
    case 2: return f < 0.5f ? 4.0f * f - 1.0f : 3.0f - 4.0f * f;
    case 3: return fm_sinf(f * FM_TWO_PI);
    case 4: return f < 0.3f ? 0.8f : -0.8f;
    default: return 1.0f - 2.0f * f;
    }
}
/* ---- SYNTH scenes: every sound its own picture, as the OP-1's engines have (the user's picks,
 * 2026-12-09: REESE and STRINGS pictured as what they do, RHODES, ORGAN and BELL as the instrument).
 * The knobs are in the picture: each knob's part is drawn in its colour, and while a knob turns its part
 * lights up and grows and the rest steps back, so what it changes is plain. Keyed instruments are coupled
 * one to one: a key always moves its own tine, a note always its own bell.
 * Smoothness rules (the frame rate falls from 60 to 15 a second as the audio gets busy): everything moves
 * by the clock, not by the frame (sc_dt, ease); nothing snaps to whole pixels (antialiased, subpixel
 * primitives); nothing pops in or out (parts fade); knob values and the level glide; and nothing moves
 * faster than a few times a second, so no frame rate can alias it: a vibration is drawn as its blur.
 * Dev: dev_syn 1 shows them ---- */
#define NSTRIKE 8
static struct { uint32_t t; uint8_t n; } strike[NSTRIKE];   /* the notes last struck: when (ms), which */
static uint8_t strike_w;
static void strike_note(int n)
{
    strike[strike_w % NSTRIKE].t = plat_ms() | 1u;
    strike[strike_w % NSTRIKE].n = (uint8_t)n;
    strike_w++;
}
static uint32_t strike_age(int i)
{
    uint32_t a = plat_ms() - strike[i].t;
    return strike[i].t && a < 60000u ? a : 60000u;
}
/* how much note n rings now (0..1): its strikes, each fading over tau ms; hit: the strike's first moment */
static float note_ring(int n, float tau, float *hit)
{
    float r = 0.0f, h = 0.0f;
    int i;
    for (i = 0; i < NSTRIKE; i++) {
        uint32_t age = strike_age(i);
        if (strike[i].n != n || age > 9000u)
            continue;
        r = fm_maxf(r, fm_expf(-(float)age / tau));
        h = fm_maxf(h, fm_expf(-(float)age / 90.0f));
    }
    if (hit)
        *hit = h;
    return r;
}
static int note_held(int n)
{
    uint8_t h[24];
    int c = held_notes(h), i;
    for (i = 0; i < c; i++)
        if (h[i] == n)
            return 1;
    return 0;
}

/* the clock: seconds since the last frame (capped), a continuous time (wraps once an hour), easing */
static float sc_dt = 0.016f, sc_t;
static void sc_clock(void)
{
    static uint32_t last;
    uint32_t now = plat_ms();
    sc_dt = last ? fm_clampf((float)(now - last) / 1000.0f, 0.0f, 0.1f) : 0.016f;
    last = now;
    sc_t = (float)(now % 3600000u) / 1000.0f;
}
static float ease(float x, float to, float rate) { return x + (to - x) * (1.0f - fm_expf(-rate * sc_dt)); }
static float fm_fmodf_pos(float x, float m) { return x - fm_floorf(x / m) * m; }
static float sc_ceil(float x) { return -fm_floorf(-x); }
static float sat(float x) { return fm_clampf(x, 0.0f, 1.0f); }
static uint16_t sfade(uint16_t c, float a) { return blend(C_BG, c, (int)(sat(a) * 16.0f + 0.5f)); }
static uint16_t mixc(uint16_t a, uint16_t b, float t) { return blend(a, b, (int)(sat(t) * 16.0f + 0.5f)); }

/* subpixel primitives. A rounded box at float coordinates (coverage from its distance field); a thin
 * antialiased line; one column of a wave (from ya to yb, w thick: cheap, for curves drawn x by x) */
static void fbox(float x, float y, float w, float h, float r, uint16_t c, float a)
{
    int32_t px, py, x0 = (int32_t)fm_floorf(x), x1 = (int32_t)fm_floorf(x + w), y0 = (int32_t)fm_floorf(y), y1 = (int32_t)fm_floorf(y + h);
    float hx = w * 0.5f, hy = h * 0.5f, cx = x + hx, cy = y + hy;
    r = fm_minf(r, fm_minf(hx, hy));
    if (a <= 0.0f || w <= 0.0f || h <= 0.0f)
        return;
    for (py = y0; py <= y1; py++)
        for (px = x0; px <= x1; px++) {
            float dx = fm_fabsf((float)px + 0.5f - cx) - (hx - r), dy = fm_fabsf((float)py + 0.5f - cy) - (hy - r), d;
            if (dx > 0.0f && dy > 0.0f)
                d = fm_sqrtf(dx * dx + dy * dy) - r;
            else
                d = fm_maxf(dx, dy) - r;
            px_blend(px, py, c, (uint32_t)(sat(0.5f - d) * a * 16.0f + 0.5f));
        }
}
static void aline(float x0, float y0, float x1, float y1, uint16_t c, float a)
{
    float dx = x1 - x0, dy = y1 - y0, L = fm_maxf(fm_fabsf(dx), fm_fabsf(dy));
    int n = (int)L + 1, k;
    if (a <= 0.0f)
        return;
    for (k = 0; k <= n; k++) {
        float t = (float)k / (float)n, x = x0 + dx * t, y = y0 + dy * t;
        if (fm_fabsf(dx) >= fm_fabsf(dy)) {
            float f = y - 0.5f - fm_floorf(y - 0.5f);
            int32_t iy = (int32_t)fm_floorf(y - 0.5f);
            px_blend((int32_t)x, iy, c, (uint32_t)((1.0f - f) * a * 16.0f + 0.5f));
            px_blend((int32_t)x, iy + 1, c, (uint32_t)(f * a * 16.0f + 0.5f));
        } else {
            float f = x - 0.5f - fm_floorf(x - 0.5f);
            int32_t ix = (int32_t)fm_floorf(x - 0.5f);
            px_blend(ix, (int32_t)y, c, (uint32_t)((1.0f - f) * a * 16.0f + 0.5f));
            px_blend(ix + 1, (int32_t)y, c, (uint32_t)(f * a * 16.0f + 0.5f));
        }
    }
}
static void wcol(int32_t x, float ya, float yb, float w, uint16_t c, float a)
{
    float lo = fm_minf(ya, yb) - w * 0.5f, hi = fm_maxf(ya, yb) + w * 0.5f;
    int32_t y;
    if (a <= 0.0f)
        return;
    for (y = (int32_t)fm_floorf(lo); (float)y < hi; y++) {
        float cov = fm_minf((float)y + 1.0f, hi) - fm_maxf((float)y, lo);
        px_blend(x, y, c, (uint32_t)(sat(cov) * a * 16.0f + 0.5f));
    }
}
/* a mostly upright bar w wide from (x0, y0) to (x1, y1): one antialiased span a row, round ends */
static void tube(float x0, float y0, float x1, float y1, float w, uint16_t c)
{
    int32_t y, x;
    float hw = w * 0.5f, k = (y1 > y0 + 0.5f) ? (x1 - x0) / (y1 - y0) : 0.0f;
    for (y = (int32_t)fm_floorf(y0); (float)y < y1; y++) {
        float xc = x0 + ((float)y + 0.5f - y0) * k, lo = xc - hw, hi = xc + hw;
        for (x = (int32_t)fm_floorf(lo); (float)x < hi; x++) {
            float cov = fm_minf((float)x + 1.0f, hi) - fm_maxf((float)x, lo);
            px_blend(x, y, c, (uint32_t)(sat(cov) * 16.0f + 0.5f));
        }
    }
    disc(x1, y1, hw, c);
}
static void ellipse(float cx, float cy, float rx, float ry, uint16_t c, float a)
{
    int k, n = 12 + (int)(rx * 1.2f);
    float px = cx + rx, py = cy;
    for (k = 1; k <= n; k++) {
        float an = (float)k / (float)n * FM_TWO_PI, x = cx + fm_cosf(an) * rx, y = cy + fm_sinf(an) * ry;
        aline(px, py, x, y, c, a);
        px = x;
        py = y;
    }
}
static float note_pos(int n) { return fm_clampf((float)(n - 29) / 60.0f, 0.0f, 1.0f); }   /* F1 .. F6 -> 0..1 */
/* a key's centre on the mini keyboard (x) */
static int32_t key_x(int k) { return KEY_WHITE[k] >= 0 ? KEY_WHITE[k] * 15 + 7 : black_x(KEY_BLACK[k]); }

/* the knob focus: 1 while knob j turns (easing in and out), the others step back */
static float kfoc[4];
static void focus_run(void)
{
    int j, on = ui.touched >= 0 && ui.touched < 4 && (int32_t)(ui.touch_until - plat_ms()) > 0;
    for (j = 0; j < 4; j++)
        kfoc[j] = ease(kfoc[j], on && ui.touched == j ? 1.0f : 0.0f, on && ui.touched == j ? 22.0f : 6.0f);
}
static float kany(void) { return fm_maxf(fm_maxf(kfoc[0], kfoc[1]), fm_maxf(kfoc[2], kfoc[3])); }
/* knob j's colour in the picture: full, brighter while it turns, dimmed while another turns */
static uint16_t kc(int j)
{
    float back = sat(kany() - kfoc[j]);
    return mixc(mixc(C_KNOB(j), C_INK, kfoc[j] * 0.35f), C_BG, back * 0.55f);
}
static float kz(int j) { return 1.0f + kfoc[j] * 0.5f; }   /* its size while it turns */
static uint16_t kneutral(uint16_t c) { return mixc(c, C_BG, kany() * 0.5f); }
static float kvis(int j, float v) { return sat(fm_maxf(v * 14.0f, kfoc[j])); }   /* a part that is gone at 0 */
static void kglow(float x, float y, float r, int j)        /* a halo round a part while its knob turns */
{
    if (kfoc[j] > 0.01f)
        disc(x, y, r * (1.0f + kfoc[j] * 0.6f), sfade(C_KNOB(j), kfoc[j] * 0.32f));
}

/* knob parts by parameter: the play-page knob that turns SYNTH parameter sp (-1: none), its colour and size */
static int kidx(int sp)
{
    int j;
    if (syn_acid())
        return -1;
    for (j = 0; j < 4; j++)
        if (sflav()->macro[j] == sp)
            return j;
    return -1;
}
static uint16_t kcp(int sp, uint16_t other) { int j = kidx(sp); return j >= 0 ? kc(j) : kneutral(other); }
static float kzp(int sp) { int j = kidx(sp); return j >= 0 ? kz(j) : 1.0f; }
static void kglowp(float x, float y, float r, int sp) { int j = kidx(sp); if (j >= 0) kglow(x, y, r, j); }
/* a parameter's value, gliding (by the parameter, for the scenes that draw parts of other knobs) */
static float sv[SP_NUM] X0X_POOL;
static float svp(int sp) { return sv[sp]; }

/* the notes on show, each with how much it shows: held ones at once, released ones fading as the sound
 * does (rel: how fast), the last note staying faintly when nothing sounds */
#define NSHOW 6
static struct { uint8_t n; float a; } shown[NSHOW];
static int show_run(float rel)
{
    uint8_t h[24];
    int c = held_notes(h), i, j, cnt = 0;
    for (j = 0; j < NSHOW; j++)
        if (shown[j].a > 0.0f) {
            int held = 0;
            for (i = 0; i < c; i++)
                held |= h[i] == shown[j].n;
            if (!held)
                shown[j].a = ease(shown[j].a, shown[j].n == ui.last_note && !c ? 0.35f : 0.0f, rel);
            if (shown[j].a < 0.02f)
                shown[j].a = 0.0f;
        }
    for (i = 0; i < c; i++) {
        int f = -1, low = 0;
        for (j = 0; j < NSHOW; j++)
            if (shown[j].a > 0.0f && shown[j].n == h[i])
                f = j;
        if (f < 0) {
            for (j = 1; j < NSHOW; j++)
                if (shown[j].a < shown[low].a)
                    low = j;
            f = low;
            shown[f].n = h[i];
        }
        shown[f].a = 1.0f;
    }
    if (!c && ui.last_note) {                            /* rest: the last note, faint */
        int f = -1;
        for (j = 0; j < NSHOW; j++)
            if (shown[j].n == ui.last_note && shown[j].a > 0.0f)
                f = j;
        if (f < 0) {
            int low = 0;
            for (j = 1; j < NSHOW; j++)
                if (shown[j].a < shown[low].a)
                    low = j;
            shown[low].n = ui.last_note;
            shown[low].a = 0.02f;
            f = low;
        }
        shown[f].a = ease(shown[f].a, 0.35f, 4.0f);
    }
    for (j = 0; j < NSHOW; j++)
        cnt += shown[j].a > 0.0f;
    return cnt;
}

enum { SC_NONE, SC_REESE, SC_RHODES, SC_ORGAN, SC_STRINGS, SC_BELL, SC_SUB, SC_808, SC_ACID, SC_FMB, SC_WURLI,
       SC_HORG, SC_HPNO, SC_WARM, SC_AIR, SC_PLUCK, SC_SLEAD, SC_FMPAD, SC_MARIMBA, SC_NYLON };
static int scene_of(void)                             /* the flavor's scene (by name: amen_synths.h) */
{
    static const char *const N[19] = {"REESE", "RHODES", "ORGAN", "STRINGS", "BELL", "SUB", "808 BASS", "ACID", "FM",
                                      "WURLI", "HOUSE ORG", "HOUSE PNO", "WARM", "AIR", "PLUCK", "SOFT LEAD",
                                      "FM PAD", "MARIMBA", "NYLON"};
    int i;
    for (i = 0; i < 19; i++)
        if (same_ci(sflav()->name, N[i]))
            return i + 1;
    return SC_NONE;
}
static float pitch_y(float top, float span, int dflt) { return top + span - note_pos(ui.last_note ? ui.last_note : dflt) * span; }

/* REESE: two strands, the detuned saws. Their shape is CUTOFF (more partials: sharper), where they cross
 * DETUNE (the faster they drift, the more crossings), RESO the sparks on their crests, GLIDE the ghost
 * they leave sliding to a new note */
static void sc_reese(const float *v, float lv, float t)
{
    static float cy = 64.0f, gy = 64.0f, dph;
    float target = pitch_y(32.0f, 66.0f, 48), amp = 9.0f + lv * 20.0f, hf = 1.0f + v[1] * 5.0f, w = 2.4f * kz(1);
    float p1 = 0.0f, p2 = 0.0f, ga;
    int32_t x;
    int k, harm = (int)sc_ceil(hf);
    cy = ease(cy, target, 18.0f / (1.0f + v[3] * 14.0f));
    gy = ease(gy, cy, 5.0f);
    dph += sc_dt * (0.25f + v[0] * 4.5f);
    ga = sat(fm_maxf(fm_fabsf(gy - cy) / 6.0f, kfoc[3]));
    if (ga > 0.01f)                                      /* GLIDE: the ghost behind */
        for (x = 12; x < 228; x += 3)
            disc((float)x, gy + 9.0f * fm_sinf((float)x * 0.045f - t * 3.0f), 1.2f * kz(3), sfade(kc(3), ga));
    for (x = 12; x < 228; x++) {
        float th = (float)x * 0.045f - t * 3.0f, y1 = 0.0f, y2 = 0.0f;
        for (k = 1; k <= harm; k++) {
            float wk = fm_minf(1.0f, hf - (float)(k - 1)) / (float)k;   /* the top partial fades in */
            y1 += fm_sinf(th * (float)k) * wk;
            y2 += fm_sinf((th + dph) * (float)k) * wk;
        }
        y1 = cy - y1 * amp * 0.7f;
        y2 = cy - y2 * amp * 0.7f;
        if (x > 12) {
            wcol(x, p2, y2, w, mixc(kc(1), C_BG, 0.4f), 1.0f);
            wcol(x, p1, y1, w, kc(1), 1.0f);
            if ((p1 - p2) * (y1 - y2) <= 0.0f) {         /* DETUNE: where the strands cross */
                float fx = (float)x - 0.5f, fy = (y1 + p1) * 0.5f;
                kglow(fx, fy, 6.0f, 0);
                disc(fx, fy, 3.6f * kz(0), kc(0));
            }
        }
        {
            float cr = fm_sinf(th);                      /* RESO: sparks on the crests */
            if (cr > 0.985f)
                disc((float)x, y1 - 2.0f, (1.5f + v[2] * 4.0f) * kz(2), sfade(kc(2), kvis(2, v[2]) * (cr - 0.985f) / 0.015f));
        }
        p1 = y1;
        p2 = y2;
    }
}

/* RHODES, WURLI, HOUSE PIANO: the instrument opened, one sounding part over each key (the black keys' set
 * higher), so a key always strikes its own: RHODES its tine (tonebar on top), WURLI its reed (a flat
 * tongue), the PIANO its string (the bass ones longer). A part rings as a blur, wide as it swings, never
 * a jitter. BRIGHT the pickups (or, on the piano, the hammers' hard felt), FEEDBK the tonebars / reed tips /
 * string shimmer barking, RELEASE the dampers (lifted away: it rings longer), VIBRATO the tremolo */
enum { KS_TINE, KS_REED, KS_STRING };
static float key_ring[NKEYS] X0X_POOL;
static void sc_keys(const float *v, float lv, float t, int style)
{
    int k;
    float vib = kvis(3, v[3]);
    if (vib > 0.01f) {                                   /* VIBRATO: the tremolo's wave over the top */
        int32_t x;
        float py = 0.0f;
        for (x = 6; x < 234; x++) {
            float y = 20.0f + v[3] * 4.0f * kz(3) * fm_sinf((float)x * 0.06f - t * 4.0f);
            if (x > 6)
                wcol(x, py, y, 1.6f * kz(3), kc(3), vib);
            py = y;
        }
    }
    for (k = 0; k < NKEYS; k++) {
        int n = knote(k), blk = KEY_BLACK[k] >= 0;
        float x = (float)key_x(k) + 0.5f, hit, want = note_ring(n, 220.0f + v[2] * 1600.0f, &hit);
        float top = blk ? 28.0f : 40.0f, len, ring, amp, end, sway, lift = v[2] * 7.0f * kz(2), bark;
        uint16_t body;
        len = style == KS_STRING ? (blk ? 44.0f : 56.0f) - (float)k * 0.5f : style == KS_REED ? (blk ? 26.0f : 32.0f) : (blk ? 40.0f : 46.0f);
        if (note_held(n))
            want = fm_maxf(want, 0.25f);
        key_ring[k] = want > key_ring[k] ? want : ease(key_ring[k], want, 12.0f);
        ring = key_ring[k];
        amp = ring * (0.6f + lv) * 3.2f;                 /* how wide it swings */
        sway = amp * 0.35f * fm_sinf(t * 3.0f + (float)k * 1.7f);   /* slow, so it never strobes */
        bark = v[1] * ring;
        end = top + len;
        body = mixc(kneutral(C_GRAY), C_INK, ring * 1.4f);
        fbox(x - 2.5f, top - 9.0f - lift, 5.0f, 4.0f, 1.5f, kc(2), 1.0f);                  /* the damper */
        if (style == KS_TINE) {
            fbox(x - 3.5f, top - 4.0f, 7.0f, 4.0f * kz(1), 1.0f, mixc(kc(1), C_INK, bark * 0.5f), 1.0f);
            if (amp > 0.2f)                              /* the blur of its swing */
                fill_tri(x, top, x - amp + sway, end, x + amp + sway, end, mixc(body, C_BG, 0.5f), (uint32_t)(4.0f + ring * 6.0f));
            aline(x, top, x + sway, end, body, 1.0f);
            disc(x + sway, end, 1.2f + ring * 0.8f, body);
            if (bark > 0.02f)                            /* FEEDBK: the bark, sparks at the tip */
                disc(x + sway, end, 1.2f + bark * 3.0f * kz(1), sfade(kc(1), bark * 1.5f));
        } else if (style == KS_REED) {                   /* a flat reed, its tip (FEEDBK) in colour */
            if (amp > 0.2f)
                fill_tri(x, top, x - amp * 1.2f + sway, end, x + amp * 1.2f + sway, end, mixc(body, C_BG, 0.5f), (uint32_t)(4.0f + ring * 6.0f));
            tube(x, top, x + sway, end, 3.6f, body);
            disc(x + sway, end, 2.2f * kz(1), mixc(kc(1), C_INK, bark));
        } else {                                         /* a string: shimmering (FEEDBK) while it rings */
            float mid = top + len * 0.5f;
            if (amp > 0.2f) {
                fill_tri(x, top, x - amp, mid, x + amp, mid, mixc(body, C_BG, 0.5f), (uint32_t)(4.0f + ring * 6.0f));
                fill_tri(x - amp, mid, x + amp, mid, x, end, mixc(body, C_BG, 0.5f), (uint32_t)(4.0f + ring * 6.0f));
            }
            aline(x, top, x, end, body, 1.0f);
            disc(x, mid, (1.0f + v[1] * 2.0f) * kz(1), sfade(kc(1), fm_maxf(ring * 1.5f, kfoc[1])));
        }
        if (style == KS_STRING) {                        /* the hammer: its felt hard (BRIGHT) */
            float hy = end + 10.0f - hit * 8.0f;
            kglow(x, hy + 2.0f, 4.0f, 0);
            fbox(x - 2.5f, hy, 5.0f, 4.0f * kz(0), 1.5f, mixc(kc(0), C_INK, hit * 0.5f), 1.0f);
        } else {
            float py = end + 4.0f + (1.0f - v[0]) * 6.0f;
            kglow(x, py, 3.0f, 0);
            disc(x, py, 1.8f * kz(0), kc(0));                                              /* the pickup */
            if (hit > 0.02f)                                                               /* the hammer */
                fbox(x - 2.5f, end + 14.0f - hit * 8.0f, 5.0f, 4.0f, 1.5f, C_SYNTH, sat(hit * 2.0f));
        }
    }
}

/* ORGAN, HOUSE ORG: the drawbars (BARS: the registration, pulled out), PERC's switch and lamp, DRIVE's
 * valve glowing, the Leslie's horn turning (ROTOR: STOP, SLOW, FAST, easing as a real one does; fast, it
 * is drawn as the blur it is), RELEASE (HOUSE ORG) the key contacts' lamp, fading as long as the notes
 * do. Each part in the colour of the knob that turns it on this flavor */
static const uint8_t ORG_REG[16][9] = {{8,8,8,0,0,0,0,0,0},{8,8,0,0,0,0,0,0,0},{0,0,8,8,0,0,0,0,0},{8,8,8,8,0,0,0,0,0},
    {8,8,6,0,0,0,0,0,0},{8,6,8,8,0,0,0,0,8},{8,8,8,8,8,8,8,8,8},{0,0,8,0,0,0,0,0,0},{6,6,4,0,0,0,0,0,0},
    {8,8,8,8,6,4,2,1,0},{8,0,8,0,4,0,2,0,0},{8,4,8,6,4,6,0,0,0},{8,8,8,6,6,6,4,4,4},{8,8,4,0,0,0,0,0,0},
    {8,8,8,0,0,0,0,0,8},{8,8,8,8,8,8,8,8,8}};
static float rotor_ph, rotor_sp, org_bar[9], org_perc, org_hit;
static void sc_organ(const float *v, float lv, float t)
{
    int b, reg = clampi(ui.syn[SP_E0], 0, 15);
    float drv = svp(SP_E6), want = ui.syn[SP_E7] == 0 ? 0.0f : ui.syn[SP_E7] == 1 ? 0.8f : 6.5f;
    (void)t;
    (void)v;
    rotor_sp = ease(rotor_sp, want, 1.2f);
    rotor_ph = fm_fmodf_pos(rotor_ph + rotor_sp * sc_dt, 1.0f);
    cv_rect(8, 24, 134, 3, kneutral(C_LINE));
    for (b = 0; b < 9; b++) {                            /* BARS: each bar slides to its new length */
        float x = 12.0f + (float)b * 14.0f, h;
        uint16_t c = kcp(SP_E0, C_GRAY);
        org_bar[b] = ease(org_bar[b], (float)ORG_REG[reg][b], 14.0f);
        h = 6.0f + org_bar[b] * 7.0f;
        fbox(x + 3.0f, 27.0f, 4.0f, h, 0.0f, mixc(c, C_BG, 0.45f), 1.0f);
        fbox(x, 27.0f + h, 10.0f, 12.0f * kzp(SP_E0), 3.0f, c, 1.0f);
        if (!(b == 2 || b == 3 || b == 5 || b == 8))
            fbox(x + 2.0f, 29.0f + h, 6.0f, 3.0f, 1.0f, mixc(c, C_INK, 0.4f), 1.0f);
    }
    org_hit = ease(org_hit, 0.0f, 7.0f);
    if (strike_age((strike_w + NSTRIKE - 1u) % NSTRIKE) < 40u)
        org_hit = 1.0f;
    {                                                    /* PERC: a rocker and its lamp, flashing on each note */
        int on = ui.syn[SP_E4] > 0;
        uint16_t c = kcp(SP_E4, C_GRAY);
        org_perc = ease(org_perc, on ? 1.0f : 0.0f, 16.0f);
        kglowp(156.0f, 40.0f, 9.0f, SP_E4);
        fbox(149.0f, 36.0f - org_perc * 6.0f, 14.0f, 14.0f, 3.0f, mixc(mixc(c, C_BG, 0.55f), c, org_perc), 1.0f);
        disc(156.0f, 55.0f, 2.5f * kzp(SP_E4), mixc(mixc(c, C_BG, 0.6f), mixc(c, C_INK, org_hit), org_perc));
    }
    {                                                    /* DRIVE: the valve, glowing hotter */
        float g = sat(drv * (0.4f + lv * 1.2f));
        uint16_t c = kcp(SP_E6, C_GRAY);
        kglowp(156.0f, 84.0f, 14.0f, SP_E6);
        rframe(148, 64, 17, 40, 8, kneutral(C_GRAY));
        fbox(152.0f, 74.0f - drv * 6.0f, 9.0f, 20.0f + drv * 6.0f, 4.0f, mixc(mixc(c, C_BG, 0.6f), c, g), 1.0f);
    }
    {                                                    /* ROTOR: the Leslie */
        float ca = fm_cosf(rotor_ph * FM_TWO_PI), hw = 23.0f * fm_fabsf(ca) + 2.0f, blur = sat((rotor_sp - 1.5f) / 4.0f);
        uint16_t c = kcp(SP_E7, C_GRAY);
        int k;
        rframe(174, 26, 56, 82, 6, kneutral(C_LINE));
        kglowp(202.0f, 42.0f, 22.0f, SP_E7);
        if (blur > 0.01f)                                /* fast: the sweep's blur */
            fbox(177.0f, 38.0f, 50.0f, 8.0f * kzp(SP_E7), 4.0f, c, blur * 0.6f);
        fbox(202.0f - hw, 38.0f, 2.0f * hw, 8.0f * kzp(SP_E7), 4.0f, mixc(c, C_BG, ca > 0.0f ? 0.0f : 0.4f), 1.0f - blur * 0.7f);
        disc(202.0f, 42.0f, 3.0f, C_INK);
        for (k = 0; k < 5; k++)
            cv_rect(182, 62 + k * 8, 40, 2, mixc(C_LINE, c, lv * 0.6f));
    }
    if (kidx(SP_REL) >= 0) {                             /* RELEASE: the contacts' lamp, fading with the notes */
        static float lamp;
        float rel = svp(SP_REL);
        lamp = ui.keys ? ease(lamp, 1.0f, 30.0f) : ease(lamp, 0.0f, 1000.0f / (60.0f + rel * 1500.0f));
        kglowp(156.0f, 22.0f, 5.0f, SP_REL);
        disc(156.0f, 22.0f, 3.0f * kzp(SP_REL), mixc(mixc(kcp(SP_REL, C_GRAY), C_BG, 0.6f), kcp(SP_REL, C_GRAY), lamp));
    }
}

/* STRINGS: each note a string's standing wave, high notes high, fading out as it is let go. CUTOFF its
 * partials (more loops, the next one growing in), RESO the nodes glowing, DETUNE the second section
 * drifting against it, DEPTH (the LFO) its breath: the wave bending, its middle in DEPTH's colour */
static void sc_strings(const float *v, float lv, float t)
{
    int j;
    float m0 = 1.0f + fm_floorf(v[0] * 4.99f), mf = v[0] * 4.99f - fm_floorf(v[0] * 4.99f);
    show_run(3.0f);
    for (j = 0; j < NSHOW; j++) {
        float a = shown[j].a, y0, amp, bend, py = 0.0f, pq = 0.0f, det = kvis(2, v[2]), dep = kvis(3, v[3]);
        int32_t x;
        if (a <= 0.0f)
            continue;
        y0 = 100.0f - note_pos(shown[j].n) * 70.0f;
        amp = (5.0f + lv * 16.0f) * a * fm_sinf(t * 5.0f + (float)j);
        bend = (2.0f + v[3] * 9.0f) * fm_sinf(t * 1.1f + (float)j) * v[3];
        for (x = 14; x < 226; x++) {
            float u = (float)(x - 14) / 212.0f;
            float s = fm_sinf(u * FM_PI * m0) * (1.0f - mf) + fm_sinf(u * FM_PI * (m0 + 1.0f)) * mf;   /* partials cross-fade */
            float y = y0 + bend * fm_sinf(u * FM_PI) - s * amp, q = y0 + s * amp * 0.8f * fm_cosf(t * (0.4f + v[2] * 2.0f));
            if (x > 14) {
                if (det > 0.01f)
                    wcol(x, pq, q, 1.4f * kz(2), kc(2), det * a * 0.6f);
                {
                    float mid = sat((0.15f - fm_fabsf(u - 0.5f)) * 20.0f) * dep;   /* the middle, in DEPTH's colour */
                    wcol(x, py, y, 1.8f * kz(0), mixc(kc(0), kc(3), mid), a);
                }
            }
            py = y;
            pq = q;
        }
        {
            int k, mk = (int)m0 + 1;
            for (k = 0; k <= mk; k++) {                  /* RESO: the nodes (the new ones fading in) */
                float m = m0 + mf, nx = 14.0f + 212.0f * (float)k / m, ny;
                if (nx > 226.5f)
                    continue;
                ny = y0 + bend * fm_sinf((float)k / m * FM_PI);
                kglow(nx, ny, 4.0f, 1);
                disc(nx, ny, (1.2f + v[1] * 3.5f) * kz(1), sfade(kc(1), a * (k > (int)m0 ? mf : 1.0f)));
            }
        }
    }
}

/* BELL: twelve tubes on a rail, one per note (C to B, long to short): a note always rings its own tube.
 * BRIGHT the mallet (small and hard: bright; it travels to the tube it strikes), FEEDBK the shimmer on the
 * metal, RELEASE the damper bar (lower: it rings longer), VIBRATO the cords swaying */
static float bell_ring[12], mallet_x = 120.0f;
static void sc_bell(const float *v, float lv, float t)
{
    int k, last = -1;
    uint32_t la = 60000u;
    float mhit = 0.0f, shim = 2.0f + v[1] * 4.0f;
    (void)lv;
    for (k = 0; k < NSTRIKE; k++)
        if (strike_age(k) < la) {
            la = strike_age(k);
            last = strike[k].n % 12;
        }
    cv_rect(10, 22, 220, 4, kneutral(C_GRAY));
    for (k = 0; k < 12; k++) {
        float px = 19.0f + (float)k * 18.5f, len = 62.0f - (float)k * 2.6f, hit = 0.0f, want = 0.0f, ring;
        float sw, cx, ex, ey;
        int o, st;
        for (o = 0; o < 11; o++) {                       /* this note in any octave */
            float h2, r2 = note_ring(o * 12 + k, 400.0f + v[2] * 2600.0f, &h2);
            want = fm_maxf(want, r2);
            hit = fm_maxf(hit, h2);
        }
        bell_ring[k] = want > bell_ring[k] ? want : ease(bell_ring[k], want, 10.0f);
        ring = bell_ring[k];
        sw = v[3] * 0.05f * kz(3) * fm_sinf(t * 2.2f + (float)k * 0.7f) + ring * 0.06f * fm_sinf(t * 6.0f + (float)k);
        cx = px + fm_sinf(sw) * 8.0f;
        ex = px + fm_sinf(sw) * (len + 8.0f);
        ey = 34.0f + fm_cosf(sw) * len;
        aline(px, 26.0f, cx, 34.0f, kc(3), 1.0f);                                    /* the cord */
        if (kfoc[3] > 0.01f)
            aline(px + 1.0f, 26.0f, cx + 1.0f, 34.0f, kc(3), kfoc[3]);
        tube(cx, 34.0f, ex, ey, 7.0f, mixc(kneutral(C_GRAY), C_INK, ring));
        for (st = 1; st <= (int)sc_ceil(shim); st++) {                              /* the shimmer */
            float f = (float)st / (shim + 1.0f), sh = 0.5f + 0.5f * fm_sinf(t * 4.0f + (float)(st * 3 + k));
            float a = (0.3f + 0.7f * fm_maxf(ring, kfoc[1])) * sh * fm_minf(1.0f, shim + 1.0f - (float)st);
            disc(cx + (ex - cx) * f, 34.0f + (ey - 34.0f) * f, (1.0f + ring * 1.2f) * kz(1), mixc(mixc(kc(1), C_BG, 0.5f), kc(1), a));
        }
        if (k == last)
            mhit = hit;
    }
    if (last >= 0) {                                     /* the mallet: it travels to the tube it strikes */
        float tx = 19.0f + (float)last * 18.5f + 10.0f, mx, my = 40.0f;
        mallet_x = fm_fabsf(tx - mallet_x) > 0.1f ? ease(mallet_x, tx, 28.0f) : tx;
        mx = mallet_x - mhit * 5.0f;
        kglow(mx, my, 6.0f, 0);
        thick(mx + 2.0f, my, mx + 16.0f, my - 10.0f, 1.6f, kneutral(C_GRAY));
        disc(mx, my, (6.0f - v[0] * 3.5f) * kz(0), kc(0));
    }
    {                                                    /* the damper bar: lower = it rings longer */
        float y = 106.0f - (1.0f - v[2]) * 12.0f;
        if (kfoc[2] > 0.01f)
            fbox(8.0f, y - 3.0f, 224.0f, 9.0f, 4.0f, C_KNOB(2), kfoc[2] * 0.3f);
        fbox(10.0f, y, 220.0f, 3.0f * kz(2), 1.5f, kc(2), 1.0f);
    }
}

/* SUB: the pressure of a sub, a sphere rising from the floor with each note and swelling with the sound.
 * DRIVE squares its edge (and heats it), GLIDE the ghost of the last pitch, ATTACK how slowly it rises,
 * RELEASE how long its rings linger */
static void sc_sub(const float *v, float lv, float t)
{
    static float rise, gy = 80.0f;
    float atk = svp(SP_ATK), rel = svp(SP_REL), drv = svp(SP_E6), gl = svp(SP_GLIDE);
    float y = pitch_y(56.0f, 40.0f, 36), r, ga;
    int k, q;
    (void)v;
    rise = ui.keys ? ease(rise, 1.0f, 30.0f / (1.0f + atk * 25.0f)) : ease(rise, 0.0f, 18.0f / (1.0f + rel * 25.0f));
    gy = ease(gy, y, 18.0f / (1.0f + gl * 14.0f));
    for (k = 0; k < 4; k++) {                            /* the rings, lingering with RELEASE */
        float ph = t * 0.6f + (float)k * 0.25f, f = ph - fm_floorf(ph), rr = 20.0f + f * 70.0f;
        float a = (1.0f - f) * fm_minf(1.0f, f * 6.0f) * 0.55f * rise;
        if (a > 0.01f)
            ellipse(120.0f, gy, rr, rr * 0.45f, kcp(SP_REL, C_SYNTH), a);
    }
    ga = sat(fm_maxf(fm_fabsf(gy - y) / 6.0f, kidx(SP_GLIDE) >= 0 ? kfoc[kidx(SP_GLIDE)] : 0.0f));
    if (ga > 0.01f)
        circle(120.0f, y, 10.0f * kzp(SP_GLIDE), sfade(kcp(SP_GLIDE, C_GRAY), ga));    /* GLIDE: where it is going */
    r = (8.0f + rise * 18.0f) * (1.0f + lv * 0.4f);
    kglowp(120.0f, gy, r + 6.0f, SP_E6);
    disc(120.0f, gy, r * 0.8f, mixc(C_BG, C_SYNTH, 0.25f + rise * 0.4f));
    {
        float px = 0.0f, py = 0.0f;
        for (q = 0; q <= 72; q++) {                      /* DRIVE: the edge squares and heats */
            float a = (float)q / 72.0f * FM_TWO_PI, ca = fm_cosf(a), sa = fm_sinf(a);
            float sq = 1.0f + drv * 0.35f * (fm_fabsf(ca) + fm_fabsf(sa) - 1.0f), x = 120.0f + ca * r * sq, yy = gy + sa * r * sq * 0.8f;
            if (q)
                thick(px, py, x, yy, 2.4f * kzp(SP_E6), kcp(SP_E6, C_SYNTH));
            px = x;
            py = yy;
        }
    }
    cv_rect(10, 104, 220, 1, kneutral(C_LINE));
    if (kidx(SP_ATK) >= 0) {                             /* ATTACK: the rise's slope, by the sphere */
        float x0 = 176.0f, w = 8.0f + atk * 40.0f;
        thick(x0, 104.0f, x0 + w, 72.0f, 2.0f * kzp(SP_ATK), kcp(SP_ATK, C_GRAY));
    }
}

/* 808 BASS: the woofer it lives in, the cone pumping with the sound. DRIVE glows its surround and frays
 * the edge, DECAY the ring round the cone running out (as long as the note), GLIDE the pitch's arrow as it
 * bends, RELEASE the dust cap's afterglow */
static void sc_808(const float *v, float lv, float t)
{
    static float glow;
    const float cx = 120.0f, cy = 64.0f;
    float drv = svp(SP_E6), dec = svp(SP_DEC), rel = svp(SP_REL), ex = lv * 7.0f, age = (float)(plat_ms() - ui.note_t);
    int q;
    (void)v;
    rframe(60, 18, 120, 92, 10, kneutral(C_LINE));
    kglowp(cx, cy, 44.0f, SP_E6);
    {
        float px = 0.0f, py = 0.0f;
        for (q = 0; q <= 90; q++) {                      /* the surround: DRIVE frays it */
            float a = (float)q / 90.0f * FM_TWO_PI, fr = drv * 3.0f * fm_sinf(a * 13.0f + t * 3.0f) * (0.3f + lv);
            float x = cx + fm_cosf(a) * (40.0f + fr), y = cy + fm_sinf(a) * (40.0f + fr);
            if (q)
                thick(px, py, x, y, 3.0f * kzp(SP_E6), kcp(SP_E6, C_GRAY));
            px = x;
            py = y;
        }
    }
    disc(cx, cy, 36.0f + ex * 0.4f, sfade(C_INK, 0.13f));
    disc(cx, cy, 30.0f + ex * 0.6f, sfade(C_INK, 0.19f));
    {                                                    /* DECAY: the arc round the cone, as long as the note sounds */
        float left = fm_expf(-age / (80.0f + dec * 2000.0f)), a, px = cx, py = cy - 47.0f;
        for (a = 0.01f; a < left; a += 0.01f) {
            float an = (a - 0.25f) * FM_TWO_PI, x = cx + fm_cosf(an) * 47.0f, y = cy + fm_sinf(an) * 47.0f;
            thick(px, py, x, y, 2.6f * kzp(SP_DEC), kcp(SP_DEC, C_SYNTH));
            px = x;
            py = y;
        }
    }
    glow = ui.keys ? ease(glow, 1.0f, 40.0f) : ease(glow, 0.0f, 1000.0f / (60.0f + rel * 1600.0f));
    kglowp(cx, cy, 14.0f, SP_REL);                       /* RELEASE: the dust cap's glow, fading after the key */
    disc(cx, cy, 11.0f + ex, mixc(sfade(C_INK, 0.25f), kcp(SP_REL, C_SYNTH), glow));
    if (kidx(SP_GLIDE) >= 0) {                           /* GLIDE: an arrow, the pitch bending */
        float gl = svp(SP_GLIDE), d = fm_minf(age / (40.0f + gl * 400.0f), 1.0f);
        uint16_t c = kcp(SP_GLIDE, C_GRAY);
        d = 1.0f - (1.0f - d) * (1.0f - d);
        thick(196.0f, 40.0f, 196.0f, 40.0f + 40.0f * d, 2.0f * kzp(SP_GLIDE), c);
        fill_tri(190.0f, 40.0f + 40.0f * d, 202.0f, 40.0f + 40.0f * d, 196.0f, 48.0f + 40.0f * d, c, 16);
    }
}

/* ACID: a drop of liquid that squelches. CUTOFF its size, RESO the spikes on its skin, ENV MOD how hard
 * it pops on each note, DECAY how fast it settles again */
static void sc_acid(const float *v, float lv, float t)
{
    float age = (float)(plat_ms() - ui.note_t), pop = fm_expf(-age / (40.0f + v[3] * 600.0f)) * v[2];
    float r0 = 14.0f + v[0] * 26.0f + pop * 18.0f + lv * 4.0f, pa = sat(fm_maxf(kfoc[2], pop * 3.0f));
    const float cx = 120.0f, cy = 64.0f;
    float px = 0.0f, py = 0.0f;
    int q;
    if (pa > 0.01f)
        circle(cx, cy, r0 + 6.0f + pop * 8.0f, sfade(kc(2), pa));                 /* ENV MOD: the pop's ring */
    kglow(cx, cy, r0, 0);
    disc(cx, cy, r0, mixc(C_BG, kc(0), 0.42f));
    for (q = 0; q <= 120; q++) {
        float a = (float)q / 120.0f * FM_TWO_PI, wob = 2.0f * fm_sinf(a * 3.0f + t * 2.5f) + 1.5f * fm_sinf(a * 5.0f - t * 2.0f);
        float sp = v[1] * (6.0f + pop * 8.0f) * fm_maxf(0.0f, fm_sinf(a * 9.0f + t * 1.5f));
        float rr = r0 + wob, x = cx + fm_cosf(a) * rr, y = cy + fm_sinf(a) * rr;
        if (q)
            thick(px, py, x, y, 2.4f * kz(0), kc(0));
        if (sp > 0.3f && (q & 1))                                                 /* RESO: the spikes */
            aline(x, y, cx + fm_cosf(a) * (rr + sp), cy + fm_sinf(a) * (rr + sp), kc(1), sat(sp / 2.0f));
        px = x;
        py = y;
    }
    {                                                                             /* DECAY: the ripple settling, under it */
        int32_t x;
        float ppy = 0.0f;
        for (x = 40; x < 200; x++) {
            float y = 104.0f - pop * 6.0f * fm_sinf((float)x * 0.2f - t * 8.0f) * fm_expf(-fm_fabsf((float)x - 120.0f) / (20.0f + v[3] * 60.0f));
            if (x > 40)
                wcol(x, ppy, y, 1.4f * kz(3), kc(3), 1.0f);
            ppy = y;
        }
    }
}

/* FM bass: the carrier a planet, its modulators moons: BRIGHT how far out they circle, FEEDBK how they
 * wobble, GLIDE the planet's ghost moving to the new pitch, RELEASE the moons' trails */
static void sc_fmb(const float *v, float lv, float t)
{
    static float gy = 64.0f;
    float y = pitch_y(42.0f, 50.0f, 36), orb = 16.0f + v[0] * 28.0f, ga, tl = 2.0f + v[3] * 8.0f;
    const float cx = 120.0f;
    int m;
    gy = ease(gy, y, 18.0f / (1.0f + v[2] * 14.0f));
    ga = sat(fm_maxf(fm_fabsf(gy - y) / 6.0f, kfoc[2]));
    if (ga > 0.01f)
        circle(cx, y, 10.0f * kz(2), sfade(kc(2), ga));
    ellipse(cx, gy, orb, orb * 0.5f, kc(0), 0.5f);
    for (m = 0; m < 3; m++) {
        float a = t * (1.2f + (float)m * 0.4f) + (float)m * 2.094f, rr = orb + v[1] * 6.0f * fm_sinf(t * 4.0f + (float)m);
        float mx = cx + fm_cosf(a) * rr, my = gy + fm_sinf(a) * rr * 0.5f;
        int k;
        for (k = (int)sc_ceil(tl); k >= 1; k--) {       /* RELEASE: the trail */
            float aa = a - (float)k * 0.1f, fa = fm_minf(1.0f, tl + 1.0f - (float)k) * (1.0f - (float)k / (tl + 1.0f)) * 0.7f;
            disc(cx + fm_cosf(aa) * rr, gy + fm_sinf(aa) * rr * 0.5f, 2.6f - (float)k * 0.15f, sfade(kc(3), fa));
        }
        kglow(mx, my, 5.0f, 1);
        disc(mx, my, 4.0f * kz(0), kc(0));
        disc(mx, my, 1.6f * kz(1), sfade(kc(1), kvis(1, v[1])));
    }
    disc(cx, gy, 11.0f + lv * 6.0f, C_SYNTH);
}

/* WARM, AIR (pads): each note a band at its pitch, fading out as it is let go. WARM: soft clouds, AIR:
 * wind streaks. CUTOFF how bright and large, RESO the bright rims (sparkles in the air), DETUNE more
 * layers drifting apart (each new one fading in), DEPTH (the LFO) their breathing */
static void sc_pad(const float *v, float lv, float t, int air)
{
    int j, c;
    float lf = 1.0f + v[2] * 2.99f;
    show_run(2.0f);
    for (j = 0; j < NSHOW; j++) {
        float al = shown[j].a, y0, breath;
        if (al <= 0.0f)
            continue;
        y0 = 98.0f - note_pos(shown[j].n) * 66.0f;
        breath = v[3] * 8.0f * kz(3) * fm_sinf(t * 1.3f + (float)j);
        for (c = (int)sc_ceil(lf) - 1; c >= 0; c--) {        /* the drifting layers behind, the note's own in front */
            float off = (float)c * (6.0f + v[2] * 6.0f), drift = t * (6.0f + (float)c * 3.0f), la = al * fm_minf(1.0f, lf - (float)c);
            uint16_t col = c ? kc(2) : kc(0);
            int b;
            if (!air) {                                  /* clouds, wrapping out of sight */
                for (b = 0; b < 6; b++) {
                    float x = fm_fmodf_pos((float)b * 50.0f + drift + (float)j * 17.0f, 300.0f) - 30.0f;
                    float r = (7.0f + v[0] * 12.0f) * (1.0f + lv * 0.3f) * (c ? 0.7f : 1.0f), yy = y0 + off * 0.5f + breath;
                    disc(x, yy, r, sfade(col, la * (c ? 0.22f : 0.42f)));
                    if (!c) {
                        disc(x - r * 0.25f, yy - r * 0.3f, r * 0.55f, sfade(col, la * 0.3f));   /* its lit top */
                        circle(x, yy, r, sfade(kc(1), la * kvis(1, v[1]) * (0.25f + v[1] * 0.6f)));
                    }
                }
            } else {                                     /* streaks, wrapping out of sight */
                for (b = 0; b < 12; b++) {
                    float x = fm_fmodf_pos((float)b * 28.0f + drift * 4.0f + (float)j * 23.0f, 336.0f) - 60.0f;
                    float len = 8.0f + v[0] * 30.0f, yy = y0 + off * 0.4f + breath * fm_sinf(x * 0.03f);
                    {
                        float hgt = 2.2f * (c ? 1.0f : kz(0));
                        fbox(x, yy - hgt * 0.5f, len, hgt, hgt * 0.5f, col, la * (c ? 0.55f : 1.0f));
                    }
                    if ((b + j) & 1)
                        disc(x + len + 3.0f, yy - 3.0f, (0.8f + v[1] * 1.6f) * kz(1), sfade(kc(1), la * kvis(1, v[1])));
                }
            }
        }
        disc(228.0f, y0 + breath, 2.0f * kz(3), sfade(kc(3), al * kvis(3, v[3])));   /* DEPTH: the breath's marker */
    }
}

/* PLUCK: a string per struck note at its pitch, plucked and ringing out: drawn as the blur of its swing
 * round a slow shimmer. CUTOFF how many bends it has (bright), ENV AMT how far the pick pulls it, DECAY
 * how long it rings (the bar under it shrinking), RESO the body's sound hole glowing behind */
static void sc_pluck(const float *v, float lv, float t)
{
    int i;
    float rv = kvis(3, v[3]), m0 = 1.0f + fm_floorf(v[0] * 3.99f), mf = v[0] * 3.99f - fm_floorf(v[0] * 3.99f);
    if (rv > 0.01f) {                                    /* RESO: the body's sound hole, glowing */
        float g = v[3] * (0.4f + lv);
        disc(120.0f, 66.0f, 22.0f + g * 10.0f, sfade(kc(3), rv * (0.12f + g * 0.35f)));
        circle(120.0f, 66.0f, (22.0f + g * 10.0f) * kz(3), sfade(kc(3), rv));
    }
    for (i = 0; i < NSTRIKE; i++) {
        uint32_t age = strike_age(i);
        float tau = 120.0f + v[2] * 1500.0f, ring, y0, pull, ph, py = 0.0f, pe = 0.0f;
        int32_t x;
        if ((float)age > tau * 5.0f)
            continue;
        ring = fm_expf(-(float)age / tau);
        y0 = 100.0f - note_pos(strike[i].n) * 72.0f;
        pull = (3.0f + v[1] * 14.0f * kz(1)) * ring;
        ph = fm_cosf(t * 9.0f + (float)i * 1.3f);
        for (x = 14; x < 226; x++) {
            float u = (float)(x - 14) / 212.0f;
            float s = fm_sinf(u * FM_PI * m0) * (1.0f - mf) + fm_sinf(u * FM_PI * (m0 + 1.0f)) * mf, e = pull * s, y = y0 - e * ph;
            if (x > 14) {
                if (ring > 0.08f) {                      /* the reach of its swing, both ways */
                    wcol(x, y0 - pe, y0 - e, 0.6f, kc(0), ring * 0.35f);
                    wcol(x, y0 + pe, y0 + e, 0.6f, kc(0), ring * 0.35f);
                }
                wcol(x, py, y, 1.4f * kz(0), mixc(mixc(C_BG, kc(0), 0.4f), kc(0), ring), 1.0f);
            }
            py = y;
            pe = e;
        }
        if (age < 200u)                                  /* the pick, lifting away */
            fill_tri(60.0f, y0 - pull - 6.0f - (float)age * 0.03f, 68.0f, y0 - pull - 6.0f - (float)age * 0.03f, 64.0f,
                     y0 - pull + 2.0f - (float)age * 0.03f, kc(1), (uint32_t)(16.0f * (1.0f - (float)age / 200.0f)));
        fbox(14.0f, y0 + 4.0f, 212.0f * ring, 2.0f * kz(2), 1.0f, kc(2), sat(ring * 4.0f));   /* DECAY */
    }
}

/* FM PAD: each held note a silk ribbon of light at its pitch, the patch's partials folding it. BRIGHT how
 * many folds (more partials), FEEDBK the glints running along it, RELEASE how long it lingers when let
 * go, VIBRATO its slow sway */
static float fmpad_y(int j, float y0, float x, const float *v, float t)
{
    float u = x * 0.02f, folds = 1.0f + v[0] * 3.0f;
    return y0 + v[3] * 7.0f * kz(3) * fm_sinf(t * 1.1f + u * 1.5f + (float)j) + 3.0f * fm_sinf(u * folds * 2.0f - t * 0.9f);
}
static void sc_fmpad(const float *v, float lv, float t)
{
    int j, g;
    int32_t x;
    float folds = 1.0f + v[0] * 3.0f;
    show_run(0.6f + (1.0f - v[2]) * 4.0f);
    for (j = 0; j < NSHOW; j++) {
        float al = shown[j].a, y0, pa = 0.0f, pb = 0.0f;
        if (al <= 0.0f)
            continue;
        y0 = 98.0f - note_pos(shown[j].n) * 66.0f;
        for (x = 12; x < 228; x++) {
            float u = (float)x * 0.02f, yc = fmpad_y(j, y0, (float)x, v, t);
            float w = (3.0f + lv * 5.0f + v[0] * 3.0f) * (0.55f + 0.45f * fm_sinf(u * folds + t * 0.7f + (float)j * 2.0f));
            float edge = fm_minf(1.0f, fm_minf((float)(x - 12), (float)(228 - x)) / 24.0f);   /* soft ends */
            if (x > 12) {
                wcol(x, yc - w, yc + w, 1.0f, kc(2), al * edge * 0.18f);          /* the silk */
                wcol(x, pa, yc - w, 1.3f * kz(0), kc(0), al * edge);               /* its lit edge */
                wcol(x, pb, yc + w, 0.9f, kc(2), al * edge * 0.55f);
            }
            pa = yc - w;
            pb = yc + w;
        }
        if (kvis(1, v[1]) > 0.01f)                       /* FEEDBK: glints running along it */
            for (g = 0; g < 1 + (int)(v[1] * 4.0f); g++) {
                float gx = 24.0f + fm_fmodf_pos(t * (30.0f + (float)g * 11.0f) + (float)j * 53.0f + (float)g * 71.0f, 192.0f);
                disc(gx, fmpad_y(j, y0, gx, v, t) - 3.0f, (1.0f + v[1] * 1.2f) * kz(1), sfade(kc(1), al * kvis(1, v[1])));
            }
    }
}

/* MARIMBA: a row of wooden bars, long and low on the left to short and high on the right, a resonator
 * tube under each. A struck note's bar dips and lights, its tube hums down. BRIGHT the mallet's spark
 * (a harder mallet), FEEDBK the wood's grain, DECAY how long the tube sounds, DETUNE the bar's twin
 * drifting beside it */
#define NBAR 15
static void sc_marimba(const float *v, float lv, float t)
{
    float hit[NBAR], dip[NBAR];
    int i, b;
    (void)t;
    for (b = 0; b < NBAR; b++)
        hit[b] = dip[b] = 0.0f;
    for (i = 0; i < NSTRIKE; i++) {
        uint32_t age = strike_age(i);
        float tau = 90.0f + v[2] * 900.0f, r;
        if ((float)age > tau * 5.0f)
            continue;
        b = (int)(note_pos(strike[i].n) * ((float)NBAR - 0.01f));
        r = fm_expf(-(float)age / tau);
        hit[b] = fm_maxf(hit[b], r);
        dip[b] = fm_maxf(dip[b], fm_expf(-(float)age / 60.0f));
    }
    for (b = 0; b < NBAR; b++) {
        float x = 46.0f + (float)b * 12.2f, h = 40.0f - (float)b * 1.6f, y = 26.0f + (float)b * 0.8f + dip[b] * 3.0f;
        float ty = y + h + 5.0f, tl = 106.0f - ty - (float)b * 0.9f, hm = hit[b];
        uint16_t wood = mixc(mixc(C_BG, kc(2), 0.28f), kc(0), hm);
        fbox(x + 2.5f, ty, 4.5f, tl, 2.2f, C_LINE, 0.9f);                       /* the tube */
        if (hm > 0.01f)                                                       /* DECAY: its hum, draining */
            fbox(x + 2.5f, ty + tl * (1.0f - hm), 4.5f, tl * hm, 2.2f, kc(2), 0.35f + 0.5f * hm);
        if (kvis(3, v[3]) > 0.01f)                                            /* DETUNE: the twin */
            fbox(x + v[3] * 3.5f * kz(3), y + 2.0f, 9.5f, h, 3.0f, kc(3), kvis(3, v[3]) * (0.18f + 0.3f * hm));
        fbox(x, y, 9.5f, h, 3.0f, wood, 1.0f);                                 /* the bar */
        if (kvis(1, v[1]) > 0.01f) {                                          /* FEEDBK: the grain */
            int g;
            for (g = 0; g < 1 + (int)(v[1] * 3.0f); g++) {
                float gx = x + 2.5f + (float)g * 2.2f;
                aline(gx, y + 5.0f, gx + 1.0f, y + h - 5.0f, kc(1), kvis(1, v[1]) * 0.45f);
            }
        }
        disc(x + 4.75f, y + 6.0f, 1.1f, C_BG);                                   /* the cord's holes */
        disc(x + 4.75f, y + h - 6.0f, 1.1f, C_BG);
        if (dip[b] > 0.05f) {                                                 /* BRIGHT: the mallet's spark */
            float s = dip[b] * (0.3f + v[0] * 0.7f) * (0.7f + lv * 0.3f);
            disc(x + 4.75f, y + h * 0.5f, (2.0f + s * 8.0f) * kz(0), sfade(kc(0), s * 0.5f));
            disc(x + 4.75f, y + h * 0.5f - 10.0f * (1.0f - dip[b]), 2.6f, sfade(C_INK, dip[b]));
        }
    }
}

/* NYLON: a guitar's sound hole seen from above, six strings over it. A struck note plucks its string,
 * which swings and sends rings out of the hole. BRIGHT how sharply it is picked (a kink in the swing,
 * more rosette rings), FEEDBK the string's buzz, DECAY how long it rings, DETUNE a chorus: a ghost string
 * swinging out of step */
static void sc_nylon(const float *v, float lv, float t)
{
    float sw[6], ph[6], rg = 0.0f;
    int i, s;
    for (s = 0; s < 6; s++)
        sw[s] = ph[s] = 0.0f;
    for (i = 0; i < NSTRIKE; i++) {
        uint32_t age = strike_age(i);
        float tau = 150.0f + v[2] * 1600.0f, r;
        if ((float)age > tau * 5.0f)
            continue;
        s = (int)(note_pos(strike[i].n) * 5.99f);
        r = fm_expf(-(float)age / tau);
        if (r > sw[s]) {
            sw[s] = r;
            ph[s] = (float)age;
        }
        if ((float)age < tau * 2.0f) {                                        /* the rings out of the hole */
            float rr = 36.0f + (float)age * 0.03f, a = r * (1.0f - (rr - 36.0f) / 8.0f);
            if (a > 0.0f)
                circle(120.0f, 64.0f, rr, sfade(kc(2), a * 0.7f));
        }
        rg = fm_maxf(rg, r);
    }
    rings(120.0f, 64.0f, 25.0f, 2.5f, 2 + (int)(v[0] * 3.0f), kc(0), (uint32_t)(5.0f + rg * 8.0f), 108);   /* the rosette */
    disc(120.0f, 64.0f, 22.0f, mixc(C_BG, C_LINE, 0.6f + lv * 0.2f));                                     /* the hole */
    for (s = 0; s < 6; s++) {
        float x0 = 96.0f + (float)s * 9.6f, amp = sw[s] * (4.0f + lv * 4.0f), osc = fm_cosf(ph[s] * 0.09f + (float)s), py = 0.0f;
        float buzz = v[1] * sw[s] * kvis(1, v[1]);
        int32_t y;
        uint16_t c = sw[s] > 0.02f ? mixc(mixc(C_BG, kc(0), 0.5f), C_INK, sw[s]) : mixc(C_BG, C_GRAY, 0.7f);
        for (y = 24; y <= 105; y += 3) {
            float u = (float)(y - 24) / 81.0f, sh = fm_sinf(u * FM_PI);
            float kink = v[0] * 0.6f * fm_sinf(u * FM_PI * 3.0f), x;
            x = x0 + amp * osc * (sh + kink * sw[s]) + buzz * 1.5f * fm_sinf((float)y * 1.7f + t * 40.0f);
            if (y > 24) {
                if (kvis(3, v[3]) > 0.01f && sw[s] > 0.02f)                    /* DETUNE: the chorus ghost */
                    aline(py + 2.0f * kz(3), (float)(y - 3), x - amp * osc * sh * 2.0f * v[3] + 2.0f * kz(3), (float)y,
                          kc(3), kvis(3, v[3]) * sw[s] * 0.6f);
                aline(py, (float)(y - 3), x, (float)y, c, 1.0f);
            }
            py = x;
        }
    }
    fbox(88.0f, 100.0f, 64.0f, 4.0f, 2.0f, mixc(C_BG, kc(2), 0.4f + rg * 0.4f), 1.0f);   /* the saddle; DECAY lights it */
}

/* SOFT LEAD: a comet following the melody (pitch high or low). CUTOFF its core (bigger, brighter), GLIDE
 * how softly it curves to a new note, DEPTH its vibrato, a wiggle along the tail, DRIVE the halo's fire */
#define NTRAIL 40
static void sc_slead(const float *v, float lv, float t)
{
    static float hy[NTRAIL], cy = 64.0f, acc, on;
    static uint8_t hw;
    float target = pitch_y(28.0f, 70.0f, 60), head, dv = kvis(3, v[3]);
    int i;
    on = ease(on, ui.keys ? 1.0f : 0.35f, ui.keys ? 30.0f : 4.0f);
    cy = ease(cy, target, 20.0f / (1.0f + v[1] * 14.0f));
    for (acc += sc_dt; acc >= 0.02f; acc -= 0.02f) {     /* the tail: sampled by the clock, 50 a second */
        hy[hw % NTRAIL] = cy;
        hw++;
    }
    head = cy;
    for (i = 0; i < NTRAIL - 1; i++) {                   /* GLIDE's curve, DEPTH's wiggle along it */
        float fi = (float)i + acc / 0.02f, x0 = 170.0f - fi * 3.2f, x1 = x0 - 3.2f;
        float y0 = (i ? hy[(hw - (unsigned)i) % NTRAIL] : head) + v[2] * 5.0f * kz(2) * fm_sinf(fi * 0.7f - t * 6.0f) * sat(fi / 4.0f);
        float y1 = hy[(hw - (unsigned)i - 1u) % NTRAIL] + v[2] * 5.0f * kz(2) * fm_sinf((fi + 1.0f) * 0.7f - t * 6.0f) * sat((fi + 1.0f) / 4.0f);
        float f = 1.0f - fi / (float)NTRAIL;
        uint16_t c = mixc(kc(1), kc(2), sat(kfoc[2] - kfoc[1] + 0.5f));
        thick(x0, y0, x1, y1, fm_maxf(0.6f, 4.0f * f) * on, sfade(c, f * on * 1.2f));
    }
    if (dv > 0.01f) {                                    /* DRIVE: the halo's fire */
        int q;
        for (q = 0; q < 14; q++) {
            float a = (float)q / 14.0f * FM_TWO_PI + t * 1.5f, rr = 10.0f + v[3] * 8.0f * (0.5f + 0.5f * fm_sinf(t * 4.0f + (float)q * 2.3f));
            disc(170.0f + fm_cosf(a) * rr, head + fm_sinf(a) * rr, 1.2f * kz(3), sfade(kc(3), dv));
        }
    }
    kglow(170.0f, head, 8.0f, 0);
    disc(170.0f, head, (3.0f + v[0] * 6.0f + lv * 3.0f) * kz(0) * on, kc(0));
    disc(170.0f, head, 2.0f, C_INK);
}

static void syn_scene(int variant)
{
    static float vs[4], lvs;
    float v[4], lv = syn_level(), t;
    int j;
    (void)variant;
    sc_clock();
    t = sc_t;
    focus_run();
    for (j = 0; j < 4; j++) {                            /* knob values glide, so a turn is a motion, not steps */
        vs[j] = ease(vs[j], syn_kv(j), 20.0f);
        v[j] = vs[j];
    }
    if (!syn_acid())
        for (j = 0; j < SP_NUM; j++)
            sv[j] = ease(sv[j], syn_p01(j), 20.0f);
    lvs = ease(lvs, lv, lv > lvs ? 40.0f : 7.0f);         /* the level: quick up, slow down */
    lv = lvs;
    switch (scene_of()) {
    case SC_REESE: sc_reese(v, lv, t); break;
    case SC_RHODES: sc_keys(v, lv, t, KS_TINE); break;
    case SC_WURLI: sc_keys(v, lv, t, KS_REED); break;
    case SC_HPNO: sc_keys(v, lv, t, KS_STRING); break;
    case SC_ORGAN:
    case SC_HORG: sc_organ(v, lv, t); break;
    case SC_STRINGS: sc_strings(v, lv, t); break;
    case SC_BELL: sc_bell(v, lv, t); break;
    case SC_SUB: sc_sub(v, lv, t); break;
    case SC_808: sc_808(v, lv, t); break;
    case SC_ACID: sc_acid(v, lv, t); break;
    case SC_FMB: sc_fmb(v, lv, t); break;
    case SC_WARM: sc_pad(v, lv, t, 0); break;
    case SC_AIR: sc_pad(v, lv, t, 1); break;
    case SC_PLUCK: sc_pluck(v, lv, t); break;
    case SC_SLEAD: sc_slead(v, lv, t); break;
    case SC_FMPAD: sc_fmpad(v, lv, t); break;
    case SC_MARIMBA: sc_marimba(v, lv, t); break;
    case SC_NYLON: sc_nylon(v, lv, t); break;
    default: break;
    }
    syn_info();
}

/* SYNTH: the sound's wave as it plays, the note, the keyboard */
static void draw_synth_play(void)
{
    int i;
    int32_t py = 0;
    uint32_t w = eng_scope_w;
    char t[16];
    if (dev_syn) {
        syn_scene(dev_syn);
        mini_keys(112, 24);
        return;
    }
    cv_rect(0, 50, 240, 1, C_LINE);
    for (i = 0; i < 240; i++) {
        int s = eng_scope[(w - 240u + (uint32_t)i) & (SCOPE_N - 1u)];
        int32_t y = 50 - s * 40 / 32768;
        y = y < 4 ? 4 : y > 96 ? 96 : y;
        if (i)
            cv_line(i - 1, py, i, y, C_SYNTH);
        cv_pset(i, y + 1, dim(C_SYNTH, 8));
        py = y;
    }
    if (ui.last_note && plat_ms() - ui.note_t < 2500u) {
        if (ui.chord_n[0])                             /* a chord: its name; one note: the note */
            put_s(t, ui.chord_n);
        else
            put_note(t, ui.last_note);
        box(4, 4, tw(&FONT_M, t) + 12, 28, ui.note || ui.keys ? C_SYNTH : dim(C_SYNTH, 6));
        cv_text(10, vc(&FONT_M, 4, 28), &FONT_M, t, C_ONFILL);
    } else
        cv_text(6, 6, &FONT_XS, flav_name(M_SYNTH), C_GRAY);
    put_i(put_s(t, "OCT "), ui.oct);
    text_r(234, 6, &FONT_XS, t, ui.oct ? C_HI : C_DIM);
    mini_keys(104, 32);
}

/* a page whose engine comes later: its picture, its name, when */
static void draw_soon(void)
{
    uint16_t c = dim(C_SYNTH, 9);
    int i;
    switch (ui.page) {
    case P_ENV:                                       /* attack, decay, sustain, release */
        cv_line(40, 70, 70, 14, c);
        cv_line(70, 14, 100, 40, c);
        cv_line(100, 40, 160, 40, c);
        cv_line(160, 40, 200, 70, c);
        cv_rect(40, 71, 160, 1, C_LINE);
        break;
    case P_LFO: {
        int32_t py = 42;
        for (i = 0; i <= 160; i++) {
            int32_t y = 42 - (int32_t)(fm_sinf((float)i * 0.0785f) * 26.0f);
            if (i)
                cv_line(40 + i - 1, py, 40 + i, y, c);
            py = y;
        }
        break;
    }
    case P_ARP:                                       /* notes stepping up */
        for (i = 0; i < 8; i++)
            box(44 + i * 20, 62 - (i % 4) * 14, 14, 8, c);
        break;
    default:                                          /* the twelve keys round, a scale's lit */
        for (i = 0; i < 12; i++) {                    /* SEL: the twelve notes round (C on top), the scale lit */
            float a = (float)i * 0.5236f - 1.5708f;
            int dg = scale_degree(i, proj.set.harm[0], proj.set.harm[1]);
            disc(120.5f + fm_cosf(a) * 28.0f, 42.5f + fm_sinf(a) * 28.0f, dg == 0 ? 6.5f : dg > 0 ? 5.0f : 3.0f,
                 dg == 0 ? C_SYNTH : dg > 0 ? c : C_LINE);
        }
        {
            char t[24];
            put_s(put_s(put_s(t, HNOTE_N[proj.set.harm[0] % 12]), " "), SCALE_N[proj.set.harm[1] % NSCALE]);
            text_c(120, vc(&FONT_M, 82, 26), &FONT_M, t, C_INK);
            text_c(120, vc(&FONT_XS, 112, 14), &FONT_XS, proj.set.harm[2] == 1 ? "LOCK: ONLY THE LIT KEYS PLAY"
                                                                                   : "HINT: THE SCALE LIGHTS THE KEYS", C_GRAY);
        }
        return;
    }
    text_c(120, vc(&FONT_M, 82, 26), &FONT_M, PAGE_N[ui.page], C_INK);
    if (syn_acid())
        text_c(120, vc(&FONT_XS, 112, 14), &FONT_XS, "NOT ON ACID: THE 303 HAS ITS OWN", C_GRAY);
    else if (ui.page == P_ARP)
        text_c(120, vc(&FONT_XS, 112, 14), &FONT_XS, proj.set.harm[4] ? (proj.set.harm[6] ? "HOLD: THE NOTES PLAY ON"
                                                                                           : "HOLD KEYS: THEIR NOTES IN TURN")
                                                    : proj.set.harm[3] ? "CHORD: ONE KEY, A CHORD IN KEY"
                                                                      : "ARP AND CHORDS: TURN ARP OR CHORD", C_GRAY);
}

/* FX: the slots as tabs, the slot's picture */
/* ---- FX: one picture per slot, in the SYNTH scenes' manner (the same smoothness rules and helpers):
 * each knob's part in its colour, lit while it turns; the pictures move with the master's sound.
 * FILTER: the filter's curve over the spectrum, and the sound's own wave losing its highs or lows as
 * the filter does. COLOR: the sound's wave through the chosen character (tape reels for TAPE, steps
 * for CRUSH), WOBBLE warping it, COMP pressing in from both sides. DELAY: the echoes, spaced by the
 * time, fading by the feedback, darkening by the tone, thrown left and right by PING, and a pulse
 * running through them at the delay's own rhythm. SPACE: a room, a hall's arches or a spring, and the
 * sound's waves spreading through it. PUMP: the kick's duck over time, its dips and its recoveries ---- */
static float fx_lvm, fx_lvs;                          /* the master's level: quick, and slow */
static float fx_wave(int i, int n)                    /* the master's output, sample i of the last n (-1..1) */
{
    uint32_t w = eng_scope_w;
    return (float)eng_scope[(w - (uint32_t)n + (uint32_t)i) & (SCOPE_N - 1u)] * (1.0f / 16384.0f);
}
static void fx_level_run(void)
{
    float e = 0.0f;
    int i;
    for (i = 0; i < 128; i += 2) {
        float x = fx_wave(i, 128);
        e += x * x;
    }
    e = fm_sqrtf(e / 64.0f) * 2.2f;
    fx_lvm = ease(fx_lvm, fm_minf(e, 1.0f), e > fx_lvm ? 40.0f : 8.0f);
    fx_lvs = ease(fx_lvs, fx_lvm, 2.0f);
}
static float fx_p01(int t, int v, int i)              /* a pot, 0..1 of its range */
{
    const x0x_param_t *d = engine_param(t, v, i);
    int m = d ? d->max : 127;
    return m ? (float)pget(t, v, i) / (float)m : 0.0f;
}
#define FXP(k) fx_p01(T_FX, FX_VOICE(k), FX_INDEX(k))
#define FXI(k) pget(T_FX, FX_VOICE(k), FX_INDEX(k))
static float fx_k[4];                                 /* the slot's knobs, gliding */
static void fx_knobs_run(void)
{
    knob_t k[4];
    int j;
    page_knobs(k);
    for (j = 0; j < 4; j++) {
        int m = kmax(&k[j]);
        fx_k[j] = ease(fx_k[j], m ? (float)kget(&k[j]) / (float)m : 0.0f, 20.0f);
    }
}

/* FILTER */
static float fx_fdb[220] X0X_POOL;                    /* the curve, dB, column by column (gliding) */
static float fx_fsm[240] X0X_POOL;
static void fx_filter(float t)
{
    int ty = pget(T_MST, 0, MST_FTYPE), dj = pget(T_MST, 0, MST_DJF), mode, x;
    float pos, q, res = fx_k[1];
    static float mode_w[4] = {1.0f, 0.0f, 0.0f, 0.0f}, posg = 0.5f;
    (void)t;
    if (!ty) {                                        /* DJ: the knob's left low-pass, right high-pass */
        mode = dj < 60 ? 1 : dj > 68 ? 3 : 0;
        pos = dj < 60 ? (float)dj / 60.0f : dj > 68 ? (float)(dj - 69) / 58.0f : 0.5f;
    } else {
        mode = ty;
        pos = (float)pget(T_MST, 0, MST_CUTOFF) / 127.0f;
    }
    posg = ease(posg, pos, 16.0f);
    q = 0.7f + res * 7.0f;
    for (x = 0; x < 4; x++)
        mode_w[x] = ease(mode_w[x], x == mode ? 1.0f : 0.0f, 12.0f);
    {                                                 /* the curve: 20 Hz .. 20 kHz across, gliding */
        float px = 0.0f, py = 0.0f, fcx = 10.0f + posg * 220.0f;
        int c;
        for (c = 0; c < 220; c++) {
            float w = fm_exp2f(((float)c - posg * 220.0f) / 22.0f), w2 = w * w;   /* f / fc: a decade a 73 px */
            float den = (1.0f - w2) * (1.0f - w2) + w2 / (q * q);
            float lp = 1.0f / den, hp = w2 * w2 / den, bp = w2 / (q * q) / den, db, y;
            db = 10.0f * fm_log2f(fm_maxf(mode_w[0] + mode_w[1] * lp + mode_w[2] * bp * q * q * 0.5f + mode_w[3] * hp, 1e-6f)) * 0.30103f;
            db = fm_clampf(db, -36.0f, 18.0f);
            fx_fdb[c] = db;
            y = 64.0f - db * 1.2f;
            if (c) {
                wcol(10 + c, y + 1.0f, 112.0f, 0.0f, kc(0), 0.18f);          /* under the curve */
                wcol(10 + c, py, y, 2.2f * kz(0), kc(0), 1.0f);
            }
            px = (float)c;
            py = y;
        }
        (void)px;
        if (mode) {                                   /* the cutoff, its resonance glowing */
            float py2 = 64.0f - fx_fdb[(int)fm_clampf(posg * 220.0f, 0.0f, 219.0f)] * 1.2f;
            kglow(fcx, py2, 6.0f + res * 8.0f, 1);
            disc(fcx, py2, (2.0f + res * 4.0f) * kz(1), kc(1));
            aline(fcx, py2 + 6.0f, fcx, 112.0f, kc(0), 0.5f);
        }
    }
    {                                                 /* the sound's own wave, filtered as it is */
        float a = 0.0f, b = 0.0f, ka = fm_clampf(0.05f + posg * 0.9f, 0.04f, 0.95f), kb = 0.5f, py = 0.0f;
        int i;
        for (i = 0; i < 240; i++) {
            float s = fx_wave(i, 240) * 1.6f, y;
            a += (s - a) * ka;                        /* low-passed, at the cutoff (on screen) */
            b += (s - b) * kb;
            fx_fsm[i] = mode_w[0] * s + mode_w[1] * a + mode_w[2] * (b - a) * 2.0f + mode_w[3] * (s - a);
            y = 122.0f - fm_clampf(fx_fsm[i], -1.0f, 1.0f) * 12.0f;
            if (i)
                wcol(i, py, y, 1.3f, mixc(kneutral(C_GRAY), C_INK, fx_lvm), 1.0f);
            py = y;
        }
    }
    {                                                 /* TYPE: the curve's name at its foot */
        static const char *const N[4] = {"DJ", "LP", "BP", "HP"};
        text_c(216, 28, &FONT_XS, N[ty & 3], kc(2));
    }
}

/* COLOR: a visual likeness of each character (fxbus's d9_shape and afx_tape) */
static float fx_shape(int ty, float x, float k)
{
    switch (ty) {
    case 0: return x;
    case 1: return fm_tanhf(k * x) / fm_tanhf(k);
    case 2: return (fm_tanhf(x * k + 0.35f) - 0.336f) * 0.958f / fm_maxf(1.0f, k * 0.6f);
    case 3: { float u = x * k; return (u / (1.0f + fm_fabsf(u))) * (1.0f + 1.0f / k); }
    case 4: { float u = x * k * 2.5f + 0.22f; return u / (1.0f + fm_fabsf(u)) - 0.18f; }
    case 5: { float u = fm_clampf(x * k + 0.12f, -1.0f, 1.0f); return (u - u * u * u / 3.0f) * 1.3f; }
    case 6: {
        float v = x * k;
        int i;
        for (i = 0; i < 3; i++) {
            if (v > 1.0f) v = 2.0f - v;
            if (v < -1.0f) v = -2.0f - v;
        }
        return v;
    }
    case 7: { float lv = 1.5f + 9.0f / k; return fm_floorf(x * lv + 0.5f) / lv; }
    default: return (fm_tanhf(x * k + 0.18f) - 0.178f) / (k * 0.97f) * fm_minf(k, 1.6f);
    }
}
static void fx_reel(float cx, float cy, float r, float ang, uint16_t c)
{
    int s;
    circle(cx, cy, r, c);
    disc(cx, cy, 2.5f, c);
    for (s = 0; s < 3; s++) {
        float a = ang + (float)s * 2.0944f;
        aline(cx + fm_cosf(a) * 3.0f, cy + fm_sinf(a) * 3.0f, cx + fm_cosf(a) * (r - 2.0f), cy + fm_sinf(a) * (r - 2.0f), c, 1.0f);
    }
}
static void fx_color(float t)
{
    int ty = FXI(FX_DIST), i;
    float k = 0.6f + fx_k[0] * 7.0f, wob = fx_k[2], comp = fx_k[3], gr = fm_minf(engine_comp_gr_db() / 12.0f, 1.0f);
    float sq = 1.0f - comp * 0.35f - gr * 0.25f, py = 0.0f, pq = 0.0f;
    static float reel;
    if (ty == FX_DIST_TAPE || wob > 0.01f) {          /* the reels: TAPE's, wavering with WOBBLE */
        float a = ty == FX_DIST_TAPE ? 1.0f : kvis(2, wob);
        reel += sc_dt * (2.2f + wob * 1.2f * fm_sinf(t * 3.4f) + wob * 0.4f * fm_sinf(t * 37.0f) * 0.2f);
        fx_reel(42.0f, 40.0f, 13.0f, reel, sfade(kc(ty == FX_DIST_TAPE ? 1 : 2), a));
        fx_reel(198.0f, 40.0f, 13.0f, reel * 1.07f, sfade(kc(ty == FX_DIST_TAPE ? 1 : 2), a));
        aline(42.0f, 27.0f, 198.0f, 27.0f + wob * 2.0f * fm_sinf(t * 2.0f), sfade(kc(2), a * 0.7f), 1.0f);
    }
    if (comp > 0.01f || kfoc[3] > 0.01f) {            /* COMP: pressing in from both sides */
        float yt = 78.0f - 40.0f * sq, yb = 78.0f + 40.0f * sq;
        fbox(10.0f, yt - 3.0f, 220.0f, 3.0f * kz(3), 1.5f, kc(3), kvis(3, comp));
        fbox(10.0f, yb, 220.0f, 3.0f * kz(3), 1.5f, kc(3), kvis(3, comp));
    }
    for (i = 0; i < 220; i++) {                       /* the sound in (faint) and out (in DRIVE's colour) */
        float u = (float)i + wob * 6.0f * fm_sinf((float)i * 0.03f + t * 2.5f), s, o, y, q;
        int si = clampi((int)u, 0, 219);
        s = fx_wave(si, 220) * 1.5f;
        if (ty == 7) {                                /* CRUSH: held in steps */
            int step = 1 + (int)(fx_k[0] * 7.0f);
            s = fx_wave(si - si % step, 220) * 1.5f;
        }
        o = fx_shape(ty, s, k);
        q = 78.0f - fm_clampf(s, -1.2f, 1.2f) * 30.0f * sq;
        y = 78.0f - fm_clampf(o, -1.2f, 1.2f) * 30.0f * sq;
        if (i) {
            wcol(10 + i, pq, q, 0.8f, kneutral(C_LINE), 1.0f);
            wcol(10 + i, py, y, 2.0f * kz(0), mixc(kc(0), C_INK, fx_lvm * 0.3f), 1.0f);
        }
        py = y;
        pq = q;
    }
    {
        static const char *const N[9] = {"OFF", "DIODE", "SOFT", "SAT", "FUZZ", "PDIST", "FOLD", "CRUSH", "TAPE"};
        text_c(120, 118, &FONT_XS, N[ty % 9], kc(1));
    }
}

/* DELAY */
static float fx_echo[12];
static void fx_delay(float t)
{
    float dl = engine_delay_ms(), fb = FXP(FX_DL_FDBK) * 0.85f, tone = fx_k[2], ping = fx_k[3];
    float gap = fm_clampf(14.0f + dl * 0.09f, 14.0f, 110.0f), a = 1.0f, x = 22.0f;
    float ph = (float)(plat_ms() % 600000u) / fm_maxf(dl, 20.0f);
    int i, n = 0, cur;
    static float gaps = 40.0f;
    (void)t;
    gaps = ease(gaps, gap, 10.0f);
    for (i = 0; i < 12 && x < 234.0f && a > 0.03f; i++, n++) {
        x += gaps;
        a *= fb > 0.05f ? fb : 0.0f;
    }
    cur = (int)fm_floorf(ph) % (n + 1);
    if (ping > 0.01f || kfoc[3] > 0.01f) {            /* PING: the left and right lanes */
        float sp = 4.0f + ping * 26.0f;
        aline(10.0f, 72.0f - sp, 230.0f, 72.0f - sp, kc(3), kvis(3, ping) * 0.5f);
        aline(10.0f, 72.0f + sp, 230.0f, 72.0f + sp, kc(3), kvis(3, ping) * 0.5f);
        text_c(8, (int32_t)(66.0f - sp), &FONT_XS, "L", sfade(kc(3), kvis(3, ping)));
        text_c(8, (int32_t)(66.0f + sp), &FONT_XS, "R", sfade(kc(3), kvis(3, ping)));
    }
    fbox(22.0f, 112.0f, gaps, 3.0f * kz(0), 1.5f, kc(0), 1.0f);   /* TIME: the gap, measured */
    a = 1.0f;
    x = 22.0f;
    for (i = 0; i <= n && i < 12; i++) {
        float y = 72.0f + (i ? (i & 1 ? -1.0f : 1.0f) * ping * 30.0f : 0.0f), r = 3.0f + 10.0f * a * (0.8f + fx_lvm * 0.4f);
        float dark = sat(1.0f - tone) * (float)i * 0.12f;
        fx_echo[i] = i == cur ? 1.0f : ease(fx_echo[i], 0.0f, 6.0f);
        if (i) {
            disc(x, y, r + 3.0f + dark * 10.0f, sfade(kc(2), (0.15f + kfoc[2] * 0.3f) * a));   /* TONE: the blur */
            disc(x, y, r * (1.0f + fx_echo[i] * 0.25f), mixc(mixc(kc(1), C_BG, sat(dark)), C_INK, fx_echo[i] * 0.5f));
        } else
            disc(x, y, r * (1.0f + fx_echo[0] * 0.25f), mixc(kc(0), C_INK, fx_echo[0] * 0.5f));
        x += gaps;
        a *= fb;
    }
}

/* SPACE */
#define FX_NRING 4
static float fx_ring_t[FX_NRING] = {-1.0f, -1.0f, -1.0f, -1.0f};   /* the waves' ages, s (< 0: none) */
static void fx_space(float t)
{
    static float w[3] = {1.0f, 0.0f, 0.0f}, cool;
    int ty = FXI(FX_RV_TYPE), j;
    float size = fx_k[1], tone = fx_k[2], mix = fx_k[3], life = 0.6f + size * 2.4f;
    for (j = 0; j < 3; j++)
        w[j] = ease(w[j], j == ty ? 1.0f : 0.0f, 10.0f);
    cool -= sc_dt;
    if (fx_lvm > fx_lvs * 1.35f + 0.03f && cool <= 0.0f) {   /* a hit: a new wave */
        int o = 0;
        for (j = 1; j < FX_NRING; j++)
            if (fx_ring_t[j] > fx_ring_t[o])
                o = j;
        fx_ring_t[o] = 0.0f;
        cool = 0.12f;
    }
    for (j = 0; j < FX_NRING; j++)
        if (fx_ring_t[j] >= 0.0f) {
            fx_ring_t[j] += sc_dt;
            if (fx_ring_t[j] > life)
                fx_ring_t[j] = -1.0f;
        }
    if (w[0] > 0.01f) {                               /* ROOM: a box seen from inside */
        float s = 0.55f + size * 0.4f, bw = 70.0f * s, bh = 34.0f * s, a = w[0];
        uint16_t c = sfade(kc(0), a);
        aline(120.0f - bw, 72.0f - bh, 120.0f + bw, 72.0f - bh, c, 1.0f);
        aline(120.0f - bw, 72.0f + bh, 120.0f + bw, 72.0f + bh, c, 1.0f);
        aline(120.0f - bw, 72.0f - bh, 120.0f - bw, 72.0f + bh, c, 1.0f);
        aline(120.0f + bw, 72.0f - bh, 120.0f + bw, 72.0f + bh, c, 1.0f);
        aline(120.0f - bw, 72.0f - bh, 12.0f, 26.0f, c, 0.6f);
        aline(120.0f + bw, 72.0f - bh, 228.0f, 26.0f, c, 0.6f);
        aline(120.0f - bw, 72.0f + bh, 12.0f, 118.0f, c, 0.6f);
        aline(120.0f + bw, 72.0f + bh, 228.0f, 118.0f, c, 0.6f);
    }
    if (w[1] > 0.01f) {                               /* HALL: arches receding */
        int k;
        for (k = 4; k >= 0; k--) {
            float d = (float)k / 4.0f, hw = 18.0f - d * 8.0f, hh = 80.0f - d * 34.0f, gx = 46.0f - d * 16.0f, y0 = 118.0f - d * 16.0f;
            uint16_t c = sfade(kc(0), w[1] * (1.0f - d * 0.6f));
            int s2;
            for (s2 = -1; s2 <= 1; s2 += 2) {
                float cx = 120.0f + (float)s2 * gx * (1.0f + size * 0.5f);
                aline(cx - hw, y0, cx - hw, y0 - hh + hw, c, 1.0f);
                aline(cx + hw, y0, cx + hw, y0 - hh + hw, c, 1.0f);
                {
                    float pa = 0.0f, ppx = cx - hw, ppy = y0 - hh + hw;
                    for (pa = 0.1f; pa <= 3.1416f; pa += 0.25f) {
                        float nx = cx - fm_cosf(pa) * hw, ny = y0 - hh + hw - fm_sinf(pa) * hw;
                        aline(ppx, ppy, nx, ny, c, 1.0f);
                        ppx = nx;
                        ppy = ny;
                    }
                }
            }
        }
    }
    if (w[2] > 0.01f) {                               /* SPRING: a coil, shaken by the sound */
        float px = 0.0f, py = 0.0f, len = 150.0f + size * 60.0f, x0 = 120.0f - len * 0.5f;
        int k;
        for (k = 0; k <= 160; k++) {
            float u = (float)k / 160.0f, x = x0 + u * len, wave = 0.0f, y;
            for (j = 0; j < FX_NRING; j++)
                if (fx_ring_t[j] >= 0.0f) {
                    float front = fx_ring_t[j] / life, dd = u - fm_fmodf_pos(front * 3.0f, 2.0f);
                    wave += (1.0f - front) * 9.0f * fm_expf(-dd * dd * 60.0f);
                }
            y = 72.0f + fm_sinf(u * 18.0f * FM_TWO_PI + t * 1.5f) * 10.0f - wave * fm_sinf(u * 40.0f);
            if (k)
                aline(px, py, x, y, sfade(kc(0), w[2]), 1.0f);
            px = x;
            py = y;
        }
        fbox(x0 - 8.0f, 60.0f, 6.0f, 24.0f, 2.0f, sfade(kneutral(C_GRAY), w[2]), 1.0f);
        fbox(x0 + len + 2.0f, 60.0f, 6.0f, 24.0f, 2.0f, sfade(kneutral(C_GRAY), w[2]), 1.0f);
    }
    if (mix > 0.01f)                                  /* MIX: the room's air, filled */
        fbox(16.0f, 30.0f, 208.0f, 86.0f, 10.0f, kc(3), mix * 0.06f + kfoc[3] * 0.05f);
    for (j = 0; j < FX_NRING; j++)                    /* the waves: as far as SIZE, as bright as TONE */
        if (fx_ring_t[j] >= 0.0f && w[2] < 0.99f) {
            float f = fx_ring_t[j] / life, r = 6.0f + f * (40.0f + size * 60.0f);
            uint16_t c = mixc(mixc(kc(1), C_BG, 0.5f - tone * 0.5f), kc(2), kfoc[2]);
            ellipse(120.0f, 72.0f, r, r * (0.45f + w[1] * 0.35f), c, (1.0f - f) * (0.4f + mix * 0.6f) * (1.0f - w[2]));
        }
}

/* PUMP */
#define FX_PH 110
static float fx_ph[FX_PH] X0X_POOL;
static void fx_pump(float t)
{
    static float acc;
    static uint8_t hw;
    float amt = fx_k[0], depth = 24.0f * (float)pget(T_MST, 0, MST_PUMP) / 127.0f;
    float px = 0.0f, py = 0.0f, prev = 0.0f;
    int i;
    (void)t;
    for (acc += sc_dt; acc >= 0.02f; acc -= 0.02f) {   /* the duck, 50 a second */
        fx_ph[hw % FX_PH] = engine_pump_db();
        hw++;
    }
    aline(10.0f, 34.0f, 230.0f, 34.0f, kneutral(C_LINE), 1.0f);
    aline(10.0f, 34.0f + 72.0f * depth / 24.0f, 230.0f, 34.0f + 72.0f * depth / 24.0f, kc(0), 0.4f + kfoc[0] * 0.6f);   /* AMOUNT: how deep */
    for (i = 0; i < FX_PH; i++) {                     /* oldest left; dips in AMOUNT's colour, recoveries RELEASE's */
        float v = fx_ph[(uint8_t)(hw + (unsigned)i) % FX_PH], x = 10.0f + (float)i * 2.0f + (acc / 0.02f) * -2.0f + 2.0f;
        float y = 34.0f + fm_minf(v, 24.0f) * 3.0f;
        if (i) {
            int down = v > prev + 0.05f;
            wcol((int32_t)x, 34.0f, y, 0.0f, down ? kc(0) : kc(1), 0.16f);
            aline(px, py, x, y, down ? kc(0) : kc(1), 1.0f);
            if (v > prev + 1.5f)
                disc(x, 30.0f, 2.0f, C_ACT);           /* a kick */
        }
        px = x;
        py = y;
        prev = v;
    }
    (void)amt;
    if (!seq.playing)
        text_c(120, 112, &FONT_XS, "PLAY: THE KICK PUMPS THE MIX", kneutral(C_GRAY));
}

/* PERFORM: the effects held on the white keys 1..8 (dsp/amen_perf.h). Above, the mix's wave as the
 * effect plays it: REPEAT tiles it (as many times as the repeat is short), the playhead on the tile
 * playing; FILTER DOWN smooths it, FILTER UP strips its lows; ECHO trails ghosts of it; TAPE STOP
 * stretches it and slows two reels to a halt. Below, the eight pads, lit while held. */
static const char *const PF_NAME[PF_N] = {"1/4", "1/8", "1/16", "1/32", "LOW", "HIGH", "ECHO", "STOP"};
static const char *const PF_KEY[PF_N] = {"1", "2", "3", "4", "5", "6", "7", "8"};
static const char *const PF_SUB[PF_N] = {"REPEAT", "REPEAT", "REPEAT", "REPEAT", "FILTER", "FILTER", "THROW", "TAPE"};
static float pf_lit[PF_N];
static void fx_perform(float t)
{
    int which = -1, i, j;
    float pr = engine_perf_vis(&which), px = 0.0f, py = 0.0f;
    static float act, reel, rate = 1.0f, a = 0.0f, b = 0.0f;
    static int last = -1;
    if (which >= 0)
        last = which;
    act = ease(act, which >= 0 ? 1.0f : 0.0f, 14.0f);
    rate = ease(rate, last == PF_STOP && which == PF_STOP ? 1.0f - pr : 1.0f, 30.0f);
    a = b = 0.0f;
    {                                                 /* the wave */
        int tiles = last >= PF_REP4 && last <= PF_REP32 ? 1 << (last - PF_REP4 + 1) : 1;
        float k = last == PF_FDOWN ? fm_clampf(1.0f - pr * act * 0.97f, 0.03f, 1.0f) : 1.0f;
        for (i = 0; i < 228; i++) {
            float u = (float)i, s, y;
            int si;
            if (tiles > 1 && act > 0.01f) {           /* REPEAT: the same stretch, tiled */
                float tw2 = 228.0f / (float)tiles;
                u = fm_fmodf_pos(u, tw2) * (float)tiles * act + u * (1.0f - act);
            }
            if (last == PF_STOP)                      /* TAPE STOP: stretched, slower and slower */
                u = 228.0f - (228.0f - u) * (0.15f + 0.85f * rate);
            si = clampi((int)u, 0, 227);
            s = fx_wave(si, 228) * 1.5f;
            a += (s - a) * k;                         /* FILTER DOWN */
            b += (s - b) * 0.08f;
            if (last == PF_FDOWN)
                s = s + (a - s) * act;
            else if (last == PF_FUP)
                s = s + ((s - b) * (1.0f + pr * 2.0f) - s) * act * pr;
            if (last == PF_STOP)
                s *= 0.2f + 0.8f * fm_minf(rate * 4.0f, 1.0f);
            y = 42.0f - fm_clampf(s, -1.2f, 1.2f) * 15.0f;
            if (i) {
                uint16_t c = mixc(kneutral(C_GRAY), mode_col(), act);
                if (tiles > 1 && act > 0.01f) {       /* the tile playing, lit */
                    int tile = (int)((float)i * (float)tiles / 228.0f), now = (int)(pr * (float)tiles) % tiles;
                    (void)now;
                    c = tile == (int)(pr * (float)tiles) ? mixc(c, C_INK, act * 0.6f) : c;
                }
                wcol(6 + i, py, y, 1.6f, c, 1.0f);
                if (last == PF_ECHO && act > 0.01f)   /* ECHO: ghosts trailing right */
                    for (j = 1; j <= 3; j++)
                        if (6 + i + j * 14 < 234)
                            wcol(6 + i + j * 14, py, y, 1.0f, mode_col(), act * pr * (0.45f - 0.12f * (float)j));
            }
            px = (float)i;
            py = y;
        }
        (void)px;
        if (tiles > 1 && act > 0.01f)                 /* REPEAT: the seams */
            for (j = 1; j < tiles; j++)
                aline(6.0f + (float)j * 228.0f / (float)tiles, 24.0f, 6.0f + (float)j * 228.0f / (float)tiles, 60.0f, C_LINE, act);
        if ((last == PF_FDOWN || last == PF_FUP) && act > 0.01f) {   /* the cutoff, travelling */
            float x = last == PF_FDOWN ? 228.0f - pr * 210.0f : 12.0f + pr * 200.0f;
            aline(x, 24.0f, x, 60.0f, mode_col(), act);
            disc(x, 24.0f, 3.0f, mode_col());
        }
        if (last == PF_STOP && act > 0.01f) {         /* the reels, slowing */
            reel += sc_dt * 6.0f * rate;
            fx_reel(22.0f, 42.0f, 9.0f, reel, sfade(mode_col(), act));
            fx_reel(218.0f, 42.0f, 9.0f, reel, sfade(mode_col(), act));
        }
    }
    for (i = 0; i < PF_N; i++) {                      /* the pads: as the white keys 1..8 */
        int r = i / 4, c = i % 4;
        float x = 6.0f + (float)c * 57.5f, y = 66.0f + (float)r * 36.0f, on;
        pf_lit[i] = ease(pf_lit[i], (perf_keys >> i & 1u) ? 1.0f : 0.0f, 24.0f);
        on = pf_lit[i];
        fbox(x, y - on * 1.5f, 54.0f, 32.0f, 5.0f, mixc(C_LINE, mode_col(), on), 1.0f);   /* (pressed: lifts a little) */
        text_c((int32_t)(x + 27.0f), vc(&FONT_T, (int32_t)(y - on * 1.5f) + 2, 16), &FONT_T, PF_NAME[i], mixc(C_INK, C_ONFILL, on));
        text_c((int32_t)(x + 27.0f), (int32_t)(y - on * 1.5f) + 19, &FONT_XS, PF_SUB[i], mixc(C_GRAY, C_ONFILL, on));
        text_c((int32_t)(x + 6.0f), (int32_t)(y - on * 1.5f) + 3, &FONT_XS, PF_KEY[i], mixc(C_DIM, C_ONFILL, on));
    }
    (void)t;
}

/* TRACK: each track's own insert (engine.c trk_process), the track of the mode you are in on the
 * knobs, the other one below, smaller. A track is drawn as a tone: its harmonics as the filter leaves
 * them (a low-pass takes the upper ones away, a high-pass the lower; RESO lifts the one at the cutoff),
 * squared off by DRIVE, as tall as LEVEL and moving with the track's own peak. The filter's curve over
 * it in FILTER's colour, the cutoff's resonance a dot in RESO's. */
static int trk_part(int mode) { return mode == M_DRUM ? kit() : syn_acid() ? PART_303A : PART_BRK; }
static float trk_gain(int fp, float rs, float h)     /* the filter's gain on harmonic h (a likeness) */
{
    float r, x;
    if (fp < 60) {
        r = 1.0f + (float)fp / 60.0f * 9.0f;           /* the cutoff, in harmonics */
        x = h / r;
        return 1.0f / (1.0f + x * x * x * x) * (1.0f + rs * 2.5f * fm_expf(-(x - 1.0f) * (x - 1.0f) * 6.0f));
    }
    if (fp > 68) {
        r = 1.0f + (float)(fp - 69) / 58.0f * 7.0f;
        x = h / r;
        return x * x * x * x / (1.0f + x * x * x * x) * (1.0f + rs * 2.5f * fm_expf(-(x - 1.0f) * (x - 1.0f) * 6.0f));
    }
    return 1.0f;
}
static void trk_lane(int mode, float y0, float h, float big, float t)
{
    static float pkg[2];
    int part = trk_part(mode), fp = pget(T_MIX, part, MX_FILT), c, hh;
    float rs = (float)pget(T_MIX, part, MX_RESO) / 127.0f, dr = (float)pget(T_MIX, part, MX_DRIVE) / 127.0f;
    float lv = (float)pget(T_MIX, part, MX_LEVEL) / 127.0f, a[7], py = 0.0f, mid = y0 + h * 0.5f;
    float dg = 1.0f + dr * 5.0f, nrm = 0.0f, amp;
    uint16_t wc = big > 0.5f ? kc(2) : kneutral(C_GRAY), fc = big > 0.5f ? kc(0) : kneutral(C_DIM);
    pkg[mode] = ease(pkg[mode], fm_minf((float)eng_peak[part] / 16000.0f, 1.0f), 10.0f);
    for (hh = 1; hh <= 6; hh++) {
        a[hh] = trk_gain(fp, rs, (float)hh) / (float)hh;
        nrm += a[hh];
    }
    amp = (h * 0.42f) * (0.25f + 0.75f * lv) * (0.35f + 0.65f * pkg[mode]) / fm_maxf(nrm, 0.3f) * fm_minf(nrm, 1.4f);
    fbox(4.0f, y0, 232.0f, h, 6.0f, C_LINE, 0.35f + 0.25f * big);
    text_c(30, (int32_t)(y0 + 3.0f), &FONT_XS, mode == M_DRUM ? "DRUM" : "SYNTH", big > 0.5f ? mode_col() : C_GRAY);
    fbox(8.0f, y0 + h - 4.0f - (h - 16.0f) * lv, 3.0f, (h - 16.0f) * lv, 1.5f, big > 0.5f ? kc(3) : kneutral(C_DIM), 1.0f);   /* LEVEL */
    for (c = 0; c < 212; c++) {                       /* the tone: two cycles, drifting */
        float u = (float)c / 212.0f * FM_TWO_PI * 2.0f + t * 1.3f, s = 0.0f, y;
        for (hh = 1; hh <= 6; hh++)
            s += a[hh] * fm_sinf(u * (float)hh);
        s = fm_tanhf(s * dg / fm_maxf(nrm, 0.3f)) / fm_tanhf(dg) * fm_maxf(nrm, 0.3f);
        y = mid - s * amp;
        if (c)
            wcol(18 + c, py, y, (1.2f + dr * 1.6f * big) * (big > 0.5f ? kz(2) : 1.0f), wc, 1.0f);
        py = y;
    }
    if (fp < 60 || fp > 68) {                         /* the filter's curve across the lane */
        float px = 0.0f, pyc = 0.0f;
        for (c = 0; c <= 40; c++) {
            float hx = 0.5f + (float)c / 40.0f * 9.5f, g = fm_minf(trk_gain(fp, rs, hx), 2.5f), x = 18.0f + (float)c / 40.0f * 212.0f;
            float y = y0 + h - 4.0f - g / 2.5f * (h - 10.0f);
            if (c)
                aline(px, pyc, x, y, fc, big > 0.5f ? 0.9f : 0.5f);
            px = x;
            pyc = y;
        }
    }
}
static void fx_track(float t)
{
    static float m = 0.0f;
    int other = ui.mode == M_DRUM ? M_SYNTH : M_DRUM;
    m = ease(m, (float)ui.mode, 12.0f);
    trk_lane(ui.mode, 22.0f, 74.0f, 1.0f, t);
    trk_lane(other, 100.0f, 36.0f, 0.0f, t);
}

static void draw_fx(void)
{
    static float tabx;
    int i;
    sc_clock();
    focus_run();
    fx_level_run();
    fx_knobs_run();
    tabx = ease(tabx, (float)(ui.fx * 34), 18.0f);
    fbox(tabx + 1.0f, 2.0f, 32.0f, 15.0f, 4.0f, mode_col(), 1.0f);   /* the tab, sliding */
    for (i = 0; i < NFXSLOTS; i++) {
        static const char *const S[NFXSLOTS] = {"TRK", "FILT", "COLR", "DLY", "SPC", "PUMP", "PERF"};
        float near = sat(1.0f - fm_fabsf(tabx - (float)(i * 34)) / 34.0f);
        text_c(i * 34 + 17, vc(&FONT_T, 2, 15), &FONT_T, S[i], mixc(C_GRAY, C_ONFILL, near));
    }
    switch (ui.fx) {
    case FX_TRACK: fx_track(sc_t); break;
    case FX_FILTER: fx_filter(sc_t); break;
    case FX_COLOR: fx_color(sc_t); break;
    case FX_DELAY: fx_delay(sc_t); break;
    case FX_SPACE: fx_space(sc_t); break;
    case FX_PERFORM: fx_perform(sc_t); break;
    default: fx_pump(sc_t); break;
    }
}

static void draw_glo(void)
{
    int i;
    if (ui.glo_sel < ui.glo_top)
        ui.glo_top = ui.glo_sel;
    if (ui.glo_sel >= ui.glo_top + 6)
        ui.glo_top = (uint8_t)(ui.glo_sel - 5);
    for (i = 0; i < 6 && ui.glo_top + i < NG; i++) {
        int g = ui.glo_top + i, sel = g == ui.glo_sel;
        int32_t y = i * 23;
        char t[20];
        if (sel)
            box(2, y + 1, 230, 21, dim(C_KNOB(0), 3));
        cv_text(10, vc(sel ? &FONT_B : &FONT_S, y + 1, 21), sel ? &FONT_B : &FONT_S, GLO_N[g], sel ? C_INK : C_GRAY);
        if (glo_action(g) && g != G_ABOUT) {
            int armed = sel && ui.arm_t && plat_ms() - ui.arm_t <= 2500u;
            put_s(t, armed ? "TURN AGAIN" : g == G_PERF ? "OPEN" : "TURN TO RUN");
            if (sel)
                text_r(226, vc(&FONT_XS, y + 1, 21), &FONT_XS, t, armed ? C_WARN : C_KNOB(0));
        } else {
            glo_value(g, t);
            text_r(226, vc(&FONT_B, y + 1, 21), &FONT_B, t, sel ? C_KNOB(0) : C_AMB);
        }
    }
    {   /* where in the list */
        int32_t h = MAIN_H * 6 / NG, y = (MAIN_H - h) * ui.glo_top / (NG - 6);
        cv_rect(237, 0, 2, MAIN_H, C_LINE);
        cv_rect(237, y, 2, h, C_GRAY);
    }
}


/* -------------------------------------------------------------- header --- */
/* the info layer, always readable: the mode as a tab in its colour, the instrument and its flavor;
 * the tempo, play (mint, on the beat) and record */
static void draw_header(void)
{
    char b[16];
    int32_t x, w;
    cv_begin(240, HDR_H, C_BG);
    cv_rect(0, HDR_H - 1, 240, 1, C_LINE);
    if (ui.msg_until && (int32_t)(ui.msg_until - plat_ms()) > 0) {   /* what a control just did */
        box(0, 0, 240, HDR_H - 1, mode_col());
        text_c(120, vc(&FONT_B, 0, HDR_H - 1), &FONT_B, ui.msg, C_ONFILL);
        cv_commit(0, 0, 0);
        return;
    }
    ui.msg_until = 0;
    w = tw(&FONT_T, MODE_N[ui.mode]) + 8;
    box(0, 2, w, 15, mode_col());
    cv_text(4, vc(&FONT_T, 2, 15), &FONT_T, MODE_N[ui.mode], C_ONFILL);
    x = cv_text(w + 5, vc(&FONT_B, 1, 17), &FONT_B, inst_name(ui.mode), C_INK) + 5;
    cv_text(x, vc(&FONT_XS, 1, 17), &FONT_XS, flav_name(ui.mode), C_GRAY);
    {   /* following an external clock, the measured tempo wanders a little from clock to clock: the
         * display averages it over about a second, and moves only when that is half a BPM away */
        static float avg;
        static int shown;
        float t = seq_tempo(&seq);
        if (!seq.ext || avg < 1.0f)
            avg = t;
        avg += (t - avg) * 0.03f;
        if (!seq.ext || fm_fabsf(avg - (float)shown) > 0.6f)
            shown = (int)(avg + 0.5f);
        put_i(b, shown);
    }
    text_r(210, vc(&FONT_S, 1, 17), &FONT_S, b, seq.ext ? C_AMB : C_GRAY);
    if (seq.playing)
        play_icon(215, 4, (eng_step[TRK_DRUM + kit()] & 3) == 0 ? C_ACT : dim(C_ACT, 9));
    else
        cv_rect(216, 5, 7, 9, C_LINE);
    if (ui.rec)
        dot(232, 9, 4, C_REC);
    else if (ui.dirty)
        dot(233, 9, 1, C_GRAY);
    cv_commit(0, 0, 0);
}

/* -------------------------------------------------------------- the main area --- */
/* the mode change's wipe: a field in the new mode's colour sweeps in from the left and out to the
 * right (ease-out both ways), the mode's name on it as it passes the middle; under 250 ms */
static int32_t ease_out(int32_t t, int32_t n)        /* 0..n -> 0..n, cubic ease-out */
{
    int32_t u = n - t;
    return n - (int32_t)((int64_t)u * u * u / ((int64_t)n * n));
}
static void draw_wipe(uint32_t el)
{
    int32_t t2 = (int32_t)(el * 2u), n = (int32_t)TRANS_MS;
    int32_t x1 = 240 * ease_out(t2 < n ? t2 : n, n) / n;
    int32_t x0 = 240 * ease_out(t2 > n ? t2 - n : 0, n) / n;
    uint16_t c = mode_col();
    if (x1 <= x0)
        return;
    cv_rect(x0, 0, x1 - x0, MAIN_H, c);
    if (x1 - 12 > x0)
        cv_rect(x1 - 6, 0, 6, MAIN_H, blend(c, C_INK, 6));   /* the leading edge, lit */
    if (x0 < 50 && x1 > 190)
        text_c(120, vc(&FONT_M, 0, MAIN_H), &FONT_M, MODE_N[ui.mode], C_ONFILL);
}
int ui_animating(void) { return ui.trans_t != 0; }

static void draw_main(void)
{
    cv_begin(240, MAIN_H, C_BG);
    if (ui.page == P_PERF) {                           /* X0X's PERF screen draws in two bands */
        cv_band(0, BAND_H);
        draw_perf(0);
        cv_band(BAND_H, BAND_H);
        draw_perf(1);
    }
    cv_band(0, MAIN_H);
    switch (ui.page) {
    case P_HOME: ui.mode == M_DRUM ? draw_drum_home() : draw_synth_play(); break;
    case P_EDIT: ui.mode == M_DRUM ? draw_drum_edit() : draw_synth_play(); break;
    case P_SEQ:
    case P_MUTE: draw_drum_seq(); break;
    case P_ENV:
    case P_LFO:
    case P_ARP:
    case P_SCALE: draw_soon(); break;
    case P_FX: draw_fx(); break;
    case P_GLO: draw_glo(); break;
    default: break;
    }
    if (ui.trans_t) {
        uint32_t el = plat_ms() - ui.trans_t;
        if (el >= TRANS_MS)
            ui.trans_t = 0;
        else
            draw_wipe(el);
    }
    cv_commit_rect(1, 0, MAIN_Y);
}

/* -------------------------------------------------------------- knob strip --- */
static void cell_value(int cx, int y, const char *num, const char *unit, uint16_t c)
{
    int32_t w = tw(&FONT_B, num) + (unit[0] ? tw(&FONT_XS, unit) + 1 : 0), x = cx - w / 2;
    x = cv_text(x, y, &FONT_B, num, c);
    if (unit[0])
        cv_text(x + 1, base_y(&FONT_B, y, &FONT_XS), &FONT_XS, unit, C_GRAY);
}

/* the strip's tag: whose knobs these are */
static void knob_tag(char *t)
{
    switch (ui.page) {
    case P_HOME:
    case P_EDIT:
        if (ui.mode == M_DRUM)
            put_s(put_s(put_s(t, ROLE_N[kit()][ui.voice]), "  "), ui.page == P_HOME ? "MIX" : "SOUND");
        else
            put_s(put_s(put_s(t, flav_name(M_SYNTH)), "  "), ui.page == P_HOME ? "MACROS" : "SOUND");
        break;
    case P_SEQ: put_s(t, "BEAT"); break;
    case P_MUTE: put_s(t, "BEAT  MUTE"); break;
    case P_FX: put_s(put_s(t, "FX  "), FXSLOT_N[ui.fx]); break;
    default: put_s(t, PAGE_N[ui.page]); break;
    }
}

/* the strip's last line: what the keys and buttons do here */
static const char *footer(void)
{
    if (perf_testing())
        return "HOME OR PLAY: STOP THE TEST";
    switch (ui.page) {
    case P_HOME:
        return ui.mode == M_DRUM ? "BLACK KEYS PLAY   WHITE KEYS STEP" : "PLAY THE KEYS   OCT- OCT+: OCTAVE";
    case P_EDIT: return ui.mode == M_DRUM ? "HOME: BACK   SEQ: STEPS" : "HOME: BACK   OCT- OCT+: OCTAVE";
    case P_SEQ: return "WHITE KEY: STEP ON/OFF   SEQ: MUTE";
    case P_MUTE: return "BLACK KEYS MUTE   SEQ: STEPS";
    case P_FX: return "FX AGAIN: NEXT SLOT";
    case P_GLO: return "SELECT: ROW   KNOB 1: VALUE   GLO: BACK";
    case P_PERF: return "GLO: BACK";
    default: return "HOME: BACK";
    }
}

static uint32_t knobs_sig(const knob_t *k)
{
    uint32_t h = 2166136261u, i;
#define MIXIN(v) (h = (h ^ (uint32_t)(v)) * 16777619u)
    MIXIN(ui.page);
    MIXIN(ui.mode);
    MIXIN(ui.voice);
    MIXIN(ui.fx);
    MIXIN(kit());
    MIXIN(ui.touched);
    MIXIN(ui.glo_sel);
    MIXIN(perf_testing());
    MIXIN((uintptr_t)footer());
    for (i = 0; i < 4; i++) {
        MIXIN(k[i].kind | k[i].t << 8 | k[i].v << 16 | (uint32_t)k[i].i << 24);
        MIXIN(kget(&k[i]));
    }
#undef MIXIN
    return h;
}

static void draw_knobs(void)
{
    static uint32_t last_sig;
    knob_t k[4];
    int i;
    uint32_t sig;
    page_knobs(k);
    sig = knobs_sig(k);
    if (sig == last_sig && blit_hash[3])
        return;
    last_sig = sig;
    cv_begin(240, KNOB_H, C_BG);
    {   /* the rule, and at its right end whose knobs these are; FX: the slot dots */
        char t[28];
        int dots = ui.page == P_FX;
        int32_t xd = 237 - (dots ? NFXSLOTS * 5 : 0), xt;
        knob_tag(t);
        xt = xd - (dots ? 5 : 0) - tw(&FONT_XS, t);
        cv_rect(0, 5, xt - 5, 1, C_LINE);
        cv_text(xt, vc(&FONT_XS, 0, 11), &FONT_XS, t, C_HI);
        if (dots)
            for (i = 0; i < NFXSLOTS; i++)
                cv_rect(xd + i * 5, 4, 3, 3, i == ui.fx ? C_HI : C_LINE);
    }
    cv_text(4, vc(&FONT_T, 70, 10), &FONT_T, footer(), C_DIM);
    if (ui.page == P_FX && ui.fx == FX_PERFORM) {     /* no knobs: how it plays, in their place */
        text_c(120, vc(&FONT_B, 18, 22), &FONT_B, "HOLD A WHITE KEY", C_INK);
        text_c(120, vc(&FONT_XS, 42, 12), &FONT_XS, "KEYS 1-8 . LET GO TO STOP", C_GRAY);
        cv_commit(3, 0, KNOB_Y);
        return;
    }
    for (i = 0; i < 4; i++) {
        const knob_t *kn = &k[i];
        char num[20], unit[8];
        int cx = i * 60 + 30, val = kget(kn), m = kmax(kn), touched = ui.touched == i;
        uint16_t col = C_KNOB(i);                     /* each knob its own colour, everywhere */
        const x0x_param_t *d = kn->kind == K_PARAM || kn->kind == K_SEND ? engine_param(kn->t, kn->v, kn->i) : 0;
        if (i)
            cv_rect(i * 60, 14, 1, 50, C_LINE);
        if (kn->kind == K_NONE)
            continue;
        if (kn->kind == K_SOON) {                      /* not yet: the name and an empty track */
            text_c(cx, vc(&FONT_XS, 13, 10), &FONT_XS, kn->label, C_DIM);
            arc(cx, 38, 12, 0.0f, C_LINE, C_LINE, 0);
            continue;
        }
        if (touched)
            box(i * 60 + 2, 11, 56, 56, dim(col, 3));
        text_c(cx, vc(&FONT_XS, 13, 10), &FONT_XS, klabel(kn), touched ? C_INK : C_GRAY);
        if (kn->kind == K_GLO) {                       /* the settings row's value, large */
            kvalue(kn, val, num, unit);
            if (glo_action(ui.glo_sel))
                put_s(num, ui.glo_sel == G_ABOUT ? "TURN" : "TURN");
            cell_value(cx, vc(&FONT_B, 32, 13), num, unit, col);
            continue;
        }
        if ((d && d->names && d->max < 12) || kn->kind == K_STALLS) {   /* a switch: its positions as pips */
            int n = m + 1, q, pw = n > 6 ? 3 : 6, gap = 2, w0 = n * (pw + gap) - gap;
            for (q = 0; q < n; q++)
                box(cx - w0 / 2 + q * (pw + gap), 33, pw, 9, q == val ? col : C_LINE);
        } else if (kn->kind == K_TEMPO) {
            arc(cx, 38, 12, (float)(val - 60) / 140.0f, C_LINE, col, 0);
        } else {
            arc(cx, 38, 12, m ? (float)val / (float)m : 0.0f, C_LINE, col, bipolar(kn));
        }
        kvalue(kn, val, num, unit);
        cell_value(cx, vc(&FONT_B, 53, 13), num, unit, touched ? C_INK : col);
    }
    cv_commit(3, 0, KNOB_Y);
}

/* ===================================================================== LEDs === */
static void leds(void)
{
    uint32_t b = 0, k = 0, d = 0, i;
    int blink = (ui.frame & 8u) != 0;
    static const uint8_t PAGE_LED[NPAGES] = {B_HOME, B_EDIT, B_SEQ, B_SEQ, B_ENV, B_LFO, B_ARP, B_SEL, B_FX, B_GLO, B_GLO};
    if (seq.playing && eng_step[TRK_DRUM + kit()] % 4 == 0)
        b |= 1u << B_PLAY;
    if (ui.rec)
        b |= 1u << B_REC;
    if (ui.page != P_MUTE || blink)
        b |= 1u << PAGE_LED[ui.page];
    if (ui.mode == M_SYNTH && ui.oct > 0)
        b |= 1u << B_OCTUP;
    if (ui.mode == M_SYNTH && ui.oct < 0)
        b |= 1u << B_OCTDN;
    if (proj.set.keyled) {                             /* bright: on / chosen; dim: there, not chosen */
        if (ui.mode == M_DRUM) {
            const dpart_t *dp = drums();
            int ph = seq.playing ? eng_step[TRK_DRUM + kit()] : -1;
            for (i = 0; i < 16; i++) {                 /* the voice's steps, the playhead blinking through */
                int on = sm_get(dp->hit[veng(ui.voice)], (int)i);
                if ((int)i == ph)
                    on = !on;
                if (on)
                    k |= 1u << WHITE_KEY[i];
            }
            for (i = 0; i < NROLE; i++) {
                int mu = muted((int)i);
                if (ui.page == P_MUTE) {               /* MUTE: the voices that play */
                    if (!mu)
                        k |= 1u << BLACK_KEY[i];
                } else if ((int)i == ui.voice ? !mu || blink : 0)
                    k |= 1u << BLACK_KEY[i];
                else if ((int)i != ui.voice && sm_any(dp->hit[veng((int)i)]) && !mu)
                    d |= 1u << BLACK_KEY[i];
            }
        } else {
            for (i = 0; i < NKEYS; i++) {              /* the keyboard: SEL's scale dim, its key bright */
                int dg = scale_degree(knote((int)i), proj.set.harm[0], proj.set.harm[1]);
                if (dg == 0)
                    k |= 1u << i;
                else if (dg > 0)
                    d |= 1u << i;
            }
        }
    }
    if (proj.set.keyled && ui.page == P_FX && ui.fx == FX_PERFORM) {   /* PERFORM: the eight pads dim, held bright */
        for (i = 0; i < 16; i++) {
            k &= ~(1u << WHITE_KEY[i]);
            d &= ~(1u << WHITE_KEY[i]);
        }
        for (i = 0; i < PF_N; i++)
            if (perf_keys >> i & 1u)
                k |= 1u << WHITE_KEY[i];
            else
                d |= 1u << WHITE_KEY[i];
    }
    k |= ui.keys;
    plat_keys_dim(d & ~k);
    plat_glow(proj.set.keyled == 1);
    plat_play_red(ui.rec);                             /* PLAY green; red while recording */
    plat_leds(b, k);
}

/* ===================================================================== frame === */
void ui_init(void)
{
    int i;
    for (i = 0; i < NKEYS; i++) {
        if (KEY_WHITE[i] >= 0)
            WHITE_KEY[KEY_WHITE[i]] = (uint8_t)i;
        if (KEY_BLACK[i] >= 0)
            BLACK_KEY[KEY_BLACK[i]] = (uint8_t)i;
    }
    corners_init();
    ui.mode = M_DRUM;
    ui.page = ui.prev_page = P_HOME;
    ui.touched = -1;
    ui.trans_t = 0;
    palette_set(0);
    for (i = 0; i < 4; i++)
        blit_hash[i] = 0;
    amen_apply();
    synth_restore();
}

/* AUTOSAVE: changes are saved by themselves while the beat is stopped and nothing has been touched
 * for AUTOSAVE_QUIET ms, at most every AUTOSAVE_GAP ms. Stopped only: a flash erase silences the
 * audio. Only the objects that changed are written (project.c), usually one or two sectors. */
#define AUTOSAVE_QUIET 4000u
#define AUTOSAVE_GAP 20000u
static void autosave(void)
{
    uint32_t now = plat_ms();
    if (save_hold)
        return;
    if (save_wait && !seq.playing && !seq.req_stop) {  /* SAVE pressed while playing: now */
        save_project();
        return;
    }
    if (!ui.dirty || seq.playing || seq.req_stop || ui.rec || perf_testing() || now - ui.act_t < AUTOSAVE_QUIET ||
        (ui.saved_t && now - ui.saved_t < AUTOSAVE_GAP))
        return;
    ui.saved_t = now;
    switch (project_save()) {
    case 0:
        ui.dirty = 0;
        say("AUTOSAVED", 0);
        break;
    case -7:
        warn("MEMORY FULL: NOT SAVED", 0);
        break;
    default:
        break;
    }
}

void ui_frame(void)
{
    uint32_t i;
    input();
    engine_syn_midi(!syn_acid());
    autosave();
    perf_test_tick();
    if (ui.page == P_PERF && !perf_testing())
        perf_window(0);
    for (i = 0; i < NPARTS; i++)
        eng_peak[i] = (uint16_t)(eng_peak[i] - (eng_peak[i] >> 3));
    for (i = 0; i < NKIT * NDRUM; i++) {               /* the drum voices' hits fall away */
        static uint8_t seen[NKIT * NDRUM];
        volatile uint8_t *h = &eng_hit[i / NDRUM][i % NDRUM];
        if (*h > seen[i])                              /* a new hit: its time, for the stages */
            hit_t[i / NDRUM][i % NDRUM] = plat_ms() | 1u;
        *h = (uint8_t)(*h - (*h >> 3) - (*h ? 1 : 0));
        seen[i] = *h;
    }
    draw_header();
    draw_main();
    draw_knobs();
    leds();
    ann_tick(plat_ms());
    ui.frame++;
}

void ui_input_only(void) { input(); }

/* AMEN-1's performance rule (SPEC.md 9.4): the audio always comes first. It renders in interrupts,
 * so drawing can never hold it up, but the screen still yields: the busier the audio, the fewer
 * frames (up to 60 a second when it is idle, down to 15 when it is near its limit or the overload
 * guard is in). Animations ask for the fast rate while they run. Returns ms between frames. */
uint32_t ui_frame_ms(void)
{
    uint32_t load = plat_cpu_pct();
    if (engine_guard_active() || load >= 85u)
        return 66u;
    if (load >= 70u)
        return 50u;
    if (ui.trans_t || load < 50u)
        return 16u;
    return 33u;
}
int ui_dirty(void) { return ui.dirty != 0; }
void ui_say(const char *a, const char *b) { say(a, b); }
void ui_warn(const char *a, const char *b) { warn(a, b); }

/* ---- backup and restore over USB (backup.c) ---- */
void ui_flush(void)
{
    if (!seq.playing && !seq.req_stop && ui.dirty && project_save() == 0) {
        ui.dirty = 0;
        save_wait = 0;
    }
}
void ui_hold_saves(int on) { save_hold = (uint8_t)(on != 0); }
void ui_redraw(void)
{
    int i;
    lcd_fill(0, 0, 240, 240, C_BG);
    for (i = 0; i < 4; i++)
        blit_hash[i] = 0;
}
/* a restore wrote the project: all of it from the flash again, as at power-on */
void app_restored(void)
{
    project_flash_changed();
    if (project_load() != 0)
        project_defaults();
    engine_apply_sound(&proj.sound);
    seq.bpm = (float)proj.set.bpm_x10 / 10.0f;
    seq.accent_q7 = proj.set.accent_q7;
    project_apply_io();
    engine_motion_reset();
    engine_brk_loops();
    save_wait = 0;
    ui.dirty = 0;
    ui_redraw();
    ui_init();
}
