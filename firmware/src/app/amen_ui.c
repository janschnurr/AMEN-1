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
/* 1.7: FX tapped: TRACK, the track played's own; held (FX_HOLD_MS): the global slots, the one used last */
#define FX_HOLD_MS 400u
static uint8_t fx_glob = FX_FILTER;
/* 1.8: the global slots on KNOB 1, as a list: a slot with four knobs has two stops (KNOBS 2-4 its first three,
 * then its last three) */
static const uint8_t FXSTOP_SLOT[] = {FX_FILTER, FX_COLOR, FX_COLOR, FX_DELAY, FX_DELAY, FX_SPACE, FX_SPACE, FX_PUMP, FX_PERFORM};
static const uint8_t FXSTOP_OFF[] = {0, 0, 1, 0, 1, 0, 1, 0, 0};
#define NFXSTOP ((int)sizeof FXSTOP_SLOT)
enum { TF_FILTER, TF_EQ, TF_DUSTY, TF_COMP, TF_SENDS, NTFX };   /* 1.9: the track's effects, KNOB 1, in the order they play */
static const char *const TFX_N[NTFX] = {"FILTER", "EQ", "DUSTY", "COMP", "SENDS"};
/* KNOB 1's stops: a slot with four knobs has two (its first three, then "+" its fourth) */
#define NTFXSTOP 7
static const uint8_t TFXSTOP_SLOT[NTFXSTOP] = {TF_FILTER, TF_EQ, TF_EQ, TF_DUSTY, TF_DUSTY, TF_COMP, TF_SENDS};
static const uint8_t TFXSTOP_OFF[NTFXSTOP] = {0, 0, 1, 0, 1, 0, 0};
static uint8_t tfx, tfx_off;                          /* its slot, and the window into its knobs */
static uint8_t fx_off;                                 /* the stop's window into its slot's knobs: 0 or 1 */
static int fx_stop(void);
static uint16_t perf_keys;                            /* FX > PERFORM: the pads held (bit: PF_*) */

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
    uint8_t bar;                       /* the bar of the beat the white keys and the steps show (SEQ's KNOB 3) */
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
    uint32_t page_t;                   /* when the page last changed (its slide) */
} ui_t;
static ui_t ui;
#define PAGE_MS 180u                   /* a page turn (SPEC.md 9.3: under 250 ms) */

/* something the project keeps changed: SAVE (or the autosave) has work to do */
static void mark_dirty(void) { ui.dirty = 1; }

/* something was touched: the next frame comes at once, not when the frame rate's turn comes (ui_frame_ms) */
static uint8_t ui_kick;
/* the encoders, read for the UI: a turn counts as being touched (the autosave waits for quiet) */
static int32_t enc(int role)
{
    int32_t v = plat_enc(role);
    if (v) {
        ui.act_t = plat_ms();
        ui_kick = 1;
    }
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
/* the instruments (PRESETS): the kits, then every synth in one row (ui.inst[M_SYNTH] its place there, 0..NSYN-1,
 * BASS's first); each has its presets (ALGORITHM, ui.flav): the factory ones, then NUSER of the user's */
#define NUSER 4
static const sflavor_t *syn_at(int n, int *grp)       /* the synth instrument at n of the row, and its group */
{
    int g;
    for (g = 0; g < NSINST - 1 && n >= SINST[g].nflav; g++)
        n -= SINST[g].nflav;
    if (grp)
        *grp = g;
    return &SINST[g].flav[n < SINST[g].nflav ? n : 0];
}
_Static_assert(NSYN == 19, "SPRE: one entry per synth instrument (5 + 5 + 4 + 5)");
static int pre_fac(int m) { return m == M_DRUM ? DINST[ui.inst[M_DRUM]].nflav : NSFAC; }
static int flav_num(int m) { return pre_fac(m) + NUSER; }
static int pre_user(int m) { return ui.flav[m] >= pre_fac(m) ? ui.flav[m] - pre_fac(m) : -1; }   /* USER n-1, or -1 */
static const sflavor_t *sflav(void) { return syn_at(ui.inst[M_SYNTH], 0); }
static const char *inst_name(int m) { return m == M_DRUM ? DINST[ui.inst[M_DRUM]].name : sflav()->name; }
static const char *syn_group(void) { int g; syn_at(ui.inst[M_SYNTH], &g); return SINST[g].name; }
static int syn_acid(void) { return sflav()->eng == SYN_ACID; }
static const char *flav_name(int m)                   /* the preset's name */
{
    static char u[2][8];
    int k = pre_user(m);
    if (k >= 0) {
        u[m][0] = 'U', u[m][1] = 'S', u[m][2] = 'E', u[m][3] = 'R', u[m][4] = ' ', u[m][5] = (char)('1' + k), u[m][6] = 0;
        return u[m];
    }
    if (m == M_DRUM)
        return DINST[ui.inst[M_DRUM]].flav[ui.flav[M_DRUM]].name;
    return ui.flav[M_SYNTH] ? SPRE[ui.inst[M_SYNTH]].var[ui.flav[M_SYNTH] - 1].name : SPRE[ui.inst[M_SYNTH]].base;
}
static int kit_target(void) { return kit() ? T_808 : T_909; }
static int veng(int role) { return ROLE_ENG[kit()][role]; }    /* a role's voice in the engine */
static pattern_t *beat(void) { return &proj.pat[0]; }          /* one beat per project */
/* the beat's bars: 1, 2 or 4 of 16 steps (both machines alike); the white keys show one of them, ui.bar */
static int bars(void) { int n = beat()->drum[0].len / 16; return n >= 4 ? 4 : n >= 2 ? 2 : 1; }
static int bar0(void) { return (ui.bar < bars() ? ui.bar : 0) * 16; }   /* the first step the keys show */
static int syn_seq(void) { return ui.mode == M_SYNTH && ui.page == P_SEQ; }   /* SEQ of the synth's notes */
static int view_ph(void)                               /* the playhead among the 16 shown, -1 elsewhere */
{
    int p = seq.playing ? eng_step[TRK_DRUM + (DINST[ui.inst[M_DRUM]].kit)] - bar0() : -1;
    return p >= 0 && p < 16 ? p : -1;
}
static dpart_t *drums(void) { return &beat()->drum[kit()]; }
/* AMEN-1 1.7: three synth layers in the beat: BASS (the BASS synths), CHORDS (KEYS and PAD) and LEAD. Each has
 * its notes (pattern.h synpart_t, in pattern places 1..3: places AMEN-1 never plays) and its sound (place 4,
 * synlayers_t), and plays on its own synth part (dsp/synth.h). The synth chosen says the layer the keys play and
 * record; the others go on as they were. */
enum { LY_BASS, LY_CHORDS, LY_LEAD, NLAYER };
_Static_assert(NLAYER == SYN_NPART, "a synth part per layer");
static const char *const LAYER_N[NLAYER] = {"BASS", "CHORDS", "LEAD"};
static const uint8_t LAYER_DEF[NLAYER] = {0, 5, 14};  /* each its first: SUB, RHODES, BELL */
#define SYNL_MAGIC 0x53594E4Cu                         /* "SYNL" */
typedef struct {
    uint8_t inst, pre;                                 /* the synth (its place in PRESETS' row), its preset; bit 7: set */
    int8_t syn[SP_NUM];                                /* its parameters as played (SP_*) */
} synlayer_t;
typedef struct {
    uint32_t magic;
    synlayer_t l[NLAYER];
    uint8_t mixv;                                      /* MIX17: the tracks' mixer parts set up (below) */
    uint8_t mute;                                      /* MIXER: a bit per track (0 DRUM, 1 BASS, 2 CHORDS, 3 LEAD) */
} synlayers_t;
#define MIX17 0xA7u
/* 1.7: a track per mixer part (engine.c): DRUM the kit's, BASS the 303 A's (ACID is a bass), CHORDS the break's
 * old one, LEAD the 303 B's */
enum { TR_DRUM, TR_BASS, TR_CHORDS, TR_LEAD, NTRACK };
static const char *const TRACK_N[NTRACK] = {"DRUM", "BASS", "CHORDS", "LEAD"};
static int track(void);
static int track_part(int t);
_Static_assert(sizeof(synlayers_t) <= sizeof(pattern_t), "the layers' sounds fit a pattern place");
static synlayers_t *synl(void) { return (synlayers_t *)(void *)&proj.pat[4]; }
static int layer_of(int inst)
{
    int g;
    syn_at(inst, &g);
    return g == 0 ? LY_BASS : g == NSINST - 1 ? LY_LEAD : LY_CHORDS;
}
static int layer(void) { return layer_of(ui.inst[M_SYNTH]); }
/* 1.7: six notes a step take two places each: 9-10, 11-12, 13-14 (places 1..3 held 1.6's and the first 1.7's four) */
static synpart_t *synp_of(int L) { return (synpart_t *)(void *)&proj.pat[9 + 2 * L]; }
static synpart_t *synp(void) { return synp_of(layer()); }   /* the layer played's notes */
static void stx_check(void);
static void synp_check(void)                           /* a place without the magic: empty first */
{
    int L;
    for (L = 0; L < NLAYER; L++) {
        synpart_t *sp = synp_of(L);
        if (sp->magic != SYNP_MAGIC) {
            const synpart1_t *o = (const synpart1_t *)(const void *)&proj.pat[1 + L];
            memset(sp, 0, sizeof(synpart_t));
            sp->magic = SYNP_MAGIC;
            if (o->magic == SYNP_MAGIC1) {             /* four notes a step: moved over as they were */
                int st;
                for (st = 0; st < NSTEPS; st++) {
                    memcpy(sp->note[st], o->note[st], 4);
                    memcpy(sp->len[st], o->len[st], 4);
                }
            }
        }
        engine_synpart(L, sp);
    }
    stx_check();
}
static int syn_seq(void);
static int synp_any_of(int L, int s)                   /* step s of layer L holds a note */
{
    int j;
    for (j = 0; j < SYNP_N; j++)
        if (synp_of(L)->note[s][j])
            return 1;
    return 0;
}
static int synp_any(int s) { return synp_any_of(layer(), s); }
/* 1.7: each step's velocity and nudge, one byte (engine.h engine_stepx): the drums' in pattern places 5..7, the
 * synth layers' in place 8 behind a magic (a project without it: all as they were, zeros) */
#define STX_MAGIC 0x53545058u                          /* "STPX" */
typedef struct {
    uint32_t magic;
    uint8_t syn[NLAYER][NSTEPS];
} stx_syn_t;
_Static_assert(NKIT * NDRUM * NSTEPS <= 3 * sizeof(pattern_t) && sizeof(stx_syn_t) <= sizeof(pattern_t), "step bytes fit");
static uint8_t *dx(int k, int v, int st) { return (uint8_t *)(void *)&proj.pat[5] + (k * NDRUM + v) * NSTEPS + st; }
static uint8_t *sx(int L, int st) { return &((stx_syn_t *)(void *)&proj.pat[8])->syn[L][st]; }
static void stx_check(void)
{
    stx_syn_t *x = (stx_syn_t *)(void *)&proj.pat[8];
    if (x->magic != STX_MAGIC) {
        memset(&proj.pat[5], 0, 4 * sizeof(pattern_t));
        x->magic = STX_MAGIC;
    }
    engine_stepx(dx(0, 0, 0), sx(0, 0));
}
/* 1.7: STEP EDIT (REC while stopped, on a synth track): the keys put their notes on a step, no playing needed */
static uint8_t sedit, sedit_pos, sedit_len = 4;        /* on, the step chosen (SEQ tap / KNOB 1), new notes' length */
/* a white key held on SEQ (step_hold) */
static int8_t hold_st = -1;                            /* the step held (of the whole beat), -1 none */
static uint8_t hold_w, hold_was, hold_edit;
/* a step held on the drums' SEQ, or (1.8) STEP EDIT's step: the one whose velocity and nudge the knobs turn */
static int step_held(void) { return (hold_st >= 0 || (sedit && ui.mode == M_SYNTH)) && ui.page == P_SEQ; }
static uint8_t *held_x(void)
{
    return ui.mode == M_DRUM ? dx(kit(), veng(ui.voice), hold_st) : sx(layer(), sedit ? sedit_pos : hold_st);
}

static float syn_lv[NLAYER];                           /* each layer's level (16-bit scale), falling by the clock */
static float syn_lv01(int L) { return fm_minf(syn_lv[L] / 20000.0f, 1.0f); }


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
static uint32_t tape_t;                /* when SAVE wrote the project: the tape winds (draw_tape), 0 none */
static uint32_t inst_t;                /* when PRESETS changed the instrument: its entrance (draw_inst_in), 0 none */
static char tape_lbl[24];              /* its label: the instrument (and the USER preset SAVE stored) */
static uint8_t user_req;               /* SAVE pressed on a USER preset: stored with the next save */
static int user_store(void);
static int inst_pos(void);
static const char *inst_name_at(int p);
static uint8_t save_hold;              /* a backup over USB is reading the flash (backup.c): saves wait */
static void save_project(void)
{
    int rc, u = 0;
    if (seq.playing || seq.req_stop || save_hold) {
        save_wait = 1;
        say(save_hold ? "SAVES AFTER THE BACKUP" : "SAVES WHEN STOPPED", 0);
        return;
    }
    save_wait = 0;
    put_s(tape_lbl, inst_name_at(inst_pos()));
    if (user_req) {                                    /* SAVE on a USER preset: the sound into it as well */
        user_req = 0;
        if (user_store()) {
            warn("USER PRESET NOT SAVED", 0);
            return;
        }
        put_s(put_s(put_s(tape_lbl, inst_name_at(inst_pos())), " "), flav_name(ui.mode));
        u = 1;
    }
    rc = project_save();
    if (rc)
        warn(rc == -7 ? "MEMORY FULL: NOT SAVED" : "SAVE FAILED", 0);
    else {
        say(u ? "SAVED + USER PRESET" : "SAVED", 0);
        tape_t = plat_ms() | 1u;
    }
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

/* 1.7: PERF TEST holds every synth voice the whole time, on all three layers and on FM (the dearest engine):
 * a bass and a lead note and the rest a chord, on FM PAD (it sustains); the beat's own synth notes rest. Off:
 * the layers' notes and sounds back */
static void synth_restore(void);
static void perf_syn(int on)
{
    int L, i;
    for (L = 0; L < NLAYER; L++) {
        engine_synpart(L, on ? 0 : synp_of(L));
        engine_syn_to(L);
        engine_syn_all_off();
        if (!on)
            continue;
        engine_syn_engine(SYN_FM);
        engine_syn_set(SP_E0, 5);                      /* FM PAD */
        engine_syn_set(SP_ATK, 0);
        engine_syn_set(SP_SUS, 127);
        engine_syn_set(SP_REL, 40);
        engine_syn_set(SP_MONO, L != LY_CHORDS);
        for (i = 0; i < (L == LY_CHORDS ? PERF_SYN_VOICES - 2 : 1); i++)
            engine_syn_on(36 + L * 12 + i * 4, 100);
    }
    engine_syn_to(layer());
    if (!on)
        synth_restore();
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
    perf_syn(0);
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
        perf_syn(1);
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
#ifdef X0X_HOST
    qa_px = cv_px;
    qa_w = cv_w;
    qa_canvas_end();
#endif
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
/* 1.8.4 (the user's idea): the four tracks wear the four knobs' colours, the OP-1's way: DRUM pink,
 * BASS mint, CHORDS lemon, LEAD pumpkin (the tab, the header's meters, the PRESETS row, the synth SEQ) */
static int layer(void);
static uint16_t trk_col(int tr) { return C_KNOB(tr); }
static uint16_t syn_col(void) { return trk_col(1 + layer()); }
static uint16_t mode_col(void) { return ui.mode == M_SYNTH ? syn_col() : trk_col(0); }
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
    if (t == T_MIX && (v == PART_909 || v == PART_808)) {
        int twin = v == PART_909 ? PART_808 : PART_909;
        if (proj.sound.v[T_MIX][twin][i] != val) {    /* AMEN-1: the DRUM track is both its machines (909 and 808): the
                                                       * one not playing follows (1.7: the synth's tracks are each
                                                       * their own part, ACID the BASS track's with its synths) */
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
enum { K_NONE, K_PARAM, K_SEND, K_TEMPO, K_SWING, K_SOON, K_GLO, K_STALLS, K_SYN, K_HARM, K_BARS, K_BAR, K_STEPV, K_STEPN, K_SPOS, K_SLEN, K_GLOROW, K_FXPOS, K_TFXPOS };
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
    static const char *const LEVEL[] = {"Level", 0}, *const PAN[] = {"Pan", 0},
                             *const TUNE[] = {"Tune", 0},
                             *const DECAY[] = {"Decay", "Tail", 0}, *const TONE[] = {"Tone", "Attack", "Tail", "Drive", 0},
                             *const CHAR[] = {"Snappy", "P.Dpth", "Sound", "Drive", 0};
    int t = kit_target(), v = veng(ui.voice), i;
    uint32_t used = 0;
    for (i = 0; i < 4; i++)
        k[i] = KNONE;
    switch (ui.page) {
    case P_HOME:
        if (ui.mode == M_DRUM) {
            voice_knob(&k[0], t, v, LEVEL, &used, "LEVEL");   /* 1.7: the voice's essentials (TEMPO: SEQ; sends: FX) */
            voice_knob(&k[1], t, v, PAN, &used, "PAN");
            voice_knob(&k[2], t, v, TUNE, &used, 0);
            voice_knob(&k[3], t, v, DECAY, &used, 0);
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
                k[i] = KN(K_SYN, 0, 0, sflav()->edit[i], 0, 0);   /* (1.7: the sends: FX) */
        } else {
            k[0] = KN(K_PARAM, T_303, 0, 4, 0, "ACCENT");
            k[1] = KN(K_PARAM, T_303, 0, 8, 0, "DRIVE");
            k[2] = KN(K_PARAM, T_303, 0, 10, 0, "SLIDE");
        }
        break;
    case P_SEQ:
        if (sedit) {                                   /* STEP EDIT: where the notes go, how long */
            k[0] = KN(K_SPOS, 0, 0, 0, 0, "STEP");
            k[1] = KN(K_SLEN, 0, 0, 0, 0, "LENGTH");
            k[2] = KN(K_STEPV, 0, 0, 0, 0, "VELOCITY");
            k[3] = KN(K_STEPN, 0, 0, 0, 0, "NUDGE");
            break;
        }
        if (step_held()) {                             /* 1.7: a step held: its velocity and nudge */
            k[0] = KN(K_STEPV, 0, 0, 0, 0, "VELOCITY");
            k[1] = KN(K_STEPN, 0, 0, 0, 0, "NUDGE");
            break;
        }
        k[0] = KN(K_SWING, 0, 0, 0, 0, "SWING");
        k[1] = KN(K_BARS, 0, 0, 0, 0, "BARS");
        k[2] = KN(K_BAR, 0, 0, 0, 0, "BAR");           /* 1.7: the bar the white keys show */
        k[3] = KN(K_TEMPO, 0, 0, 0, 0, "TEMPO");
        break;
    case P_MUTE:                                       /* 1.7: the MIXER: a knob per track, in its colour */
        for (i = 0; i < NTRACK; i++)
            k[i] = KN(K_PARAM, T_MIX, track_part(i), MX_LEVEL, 0, TRACK_N[i]);
        break;
    case P_ENV:
        if (syn_acid()) {                              /* 1.7: the 303's own envelope */
            k[0] = KN(K_PARAM, T_303, 0, 2, 0, "ENV MOD");
            k[1] = KN(K_PARAM, T_303, 0, 3, 0, "DECAY");
            k[2] = KN(K_PARAM, T_303, 0, 4, 0, "ACCENT");
            k[3] = KN(K_PARAM, T_303, 0, 10, 0, "SLIDE");
            break;
        }
        for (i = 0; i < 4; i++)
            k[i] = KN(K_SYN, 0, 0, SP_ATK + i, 0, 0);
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
        case FX_TRACK: {                              /* 1.7: the track's own; 1.9: KNOB 1 its effect, KNOBS 2-4 three knobs */
            int p = track_part(track());
            knob_t g[4];
            static const uint8_t TI[NTFX][4] = {{MX_FILT, MX_RESO, MX_DRIVE, 255}, {MX_EQLO, MX_EQMID, MX_EQFRQ, MX_EQHI},
                                                {MX_BITS, MX_RATE, MX_WOB, MX_NOISE}, {MX_COMP, MX_LEVEL, 255, 255},
                                                {MX_DLY, MX_REV, 255, 255}};
            static const char *const TN[NTFX][4] = {{"FILTER", "RESO", "DRIVE", 0}, {"LOW", "MID", "FREQ", "HIGH"},
                                                    {"BITS", "RATE", "WOBBLE", "NOISE"}, {"COMP", "LEVEL", 0, 0},
                                                    {"DELAY", "SPACE", 0, 0}};
            for (i = 0; i < 4; i++)
                g[i] = TI[tfx][i] == 255 ? KN(K_NONE, 0, 0, 0, 0, 0) : KN(K_PARAM, T_MIX, p, TI[tfx][i], 0, TN[tfx][i]);
            k[0] = KN(K_TFXPOS, 0, 0, 0, 0, "EFFECT");
            for (i = 0; i < 3; i++)
                k[1 + i] = g[(tfx_off + i) & 3];
            break;
        }
        default: {                                    /* 1.8: global: KNOB 1 the slot, KNOBS 2-4 three of its knobs */
            knob_t g[4] = {KN(K_NONE, 0, 0, 0, 0, 0), KN(K_NONE, 0, 0, 0, 0, 0), KN(K_NONE, 0, 0, 0, 0, 0),
                           KN(K_NONE, 0, 0, 0, 0, 0)};
            switch (ui.fx) {
        case FX_FILTER:                               /* TYPE DJ: one knob, low-pass left, high-pass right */
            g[0] = pget(T_MST, 0, MST_FTYPE) ? KN(K_PARAM, T_MST, 0, MST_CUTOFF, 0, "CUTOFF")
                                             : KN(K_PARAM, T_MST, 0, MST_DJF, 0, "FILTER");
            g[1] = KN(K_PARAM, T_MST, 0, MST_RESO, 0, "RESO");
            g[2] = KN(K_PARAM, T_MST, 0, MST_FTYPE, 0, "TYPE");
            break;
        case FX_COLOR:
            g[0] = KN(K_PARAM, T_FX, 0, FX_DRIVE, 0, "DRIVE");
            g[1] = KN(K_PARAM, T_FX, FX_VOICE(FX_DIST), FX_INDEX(FX_DIST), 0, "TYPE");
            g[2] = KN(K_PARAM, T_FX, FX_VOICE(FX_WOBBLE), FX_INDEX(FX_WOBBLE), 0, "WOBBLE");
            g[3] = KN(K_PARAM, T_MST, 0, MST_COMP1, 0, "COMP");
            break;
        case FX_DELAY:
            g[0] = KN(K_PARAM, T_FX, 0, FX_DL_TIME, 0, "TIME");
            g[1] = KN(K_PARAM, T_FX, 0, FX_DL_FDBK, 0, "FEEDBK");
            g[2] = KN(K_PARAM, T_FX, 0, FX_DL_TONE, 0, "TONE");
            g[3] = KN(K_PARAM, T_FX, FX_VOICE(FX_DL_WIDTH), FX_INDEX(FX_DL_WIDTH), 0, "PING");
            break;
        case FX_SPACE:
            g[0] = KN(K_PARAM, T_FX, FX_VOICE(FX_RV_TYPE), FX_INDEX(FX_RV_TYPE), 0, "TYPE");
            g[1] = KN(K_PARAM, T_FX, 0, FX_RV_DECAY, 0, "SIZE");
            g[2] = KN(K_PARAM, T_FX, 0, FX_RV_TONE, 0, "TONE");
            g[3] = KN(K_PARAM, T_FX, 0, FX_RV_LEVEL, 0, "MIX");
            break;
        case FX_PERFORM: break;                       /* the white keys play it: no knobs */
        default:
            g[0] = KN(K_PARAM, T_MST, 0, MST_PUMP, 0, "AMOUNT");
            g[1] = KN(K_PARAM, T_MST, 0, MST_RELEASE, 0, "RELEASE");
            break;
        }
            k[0] = KN(K_FXPOS, 0, 0, 0, 0, "EFFECT");
            for (i = 0; i < 3; i++)
                k[1 + i] = g[(fx_off + i) & 3];
            if (fx_off && g[3].kind == K_NONE)         /* (a stop past a slot's knobs: its first three) */
                for (i = 0; i < 3; i++)
                    k[1 + i] = g[i];
            break;
        }
        }
        break;
    case P_GLO:                                       /* 1.8: KNOB 1 the row, KNOB 2 its value */
        k[0] = KN(K_GLOROW, 0, 0, 0, 0, "SETTING");
        k[1] = KN(K_GLO, 0, 0, 0, 0, "VALUE");
        break;
    case P_PERF: k[0] = KN(K_STALLS, 0, 0, 0, 0, "STALLS"); break;
    default: break;
    }
}

/* ------------------------------------------------------------ settings --- */
enum { G_CLEAR, G_DCH, G_SCH, G_CLK, G_NOTES, G_LIGHTS, G_VEL, G_OUT, G_USB, G_CORE, G_PERF, G_TEST, G_WARM, G_SPK, G_RESET, G_ABOUT,
       G_MIDI, G_SYS, G_BACK, G_RECQ, NG };
/* 1.7: GLO shows only what is needed; MIDI and SYSTEM open a list of their own (BACK on top). KEY LIGHTS and
 * WARM MASTER are no rows any more: always on */
static const uint8_t GLO_MAIN[] = {G_CLEAR, G_RECQ, G_SPK, G_OUT, G_VEL, G_MIDI, G_SYS, G_RESET};
static const uint8_t GLO_MIDI[] = {G_BACK, G_DCH, G_SCH, G_CLK, G_NOTES};
static const uint8_t GLO_SYSL[] = {G_BACK, G_ABOUT, G_TEST, G_PERF, G_CORE, G_USB};
static uint8_t glo_sub;                                /* 0 the main list, 1 MIDI, 2 SYSTEM */
static const uint8_t *glo_list(int *n)
{
    *n = glo_sub == 1 ? (int)sizeof GLO_MIDI : glo_sub == 2 ? (int)sizeof GLO_SYSL : (int)sizeof GLO_MAIN;
    return glo_sub == 1 ? GLO_MIDI : glo_sub == 2 ? GLO_SYSL : GLO_MAIN;
}
static int glo_row(void)                               /* the place of the row chosen in its list */
{
    int n, i;
    const uint8_t *l = glo_list(&n);
    for (i = 0; i < n && l[i] != ui.glo_sel; i++)
        ;
    return i < n ? i : 0;
}
static const char *const GLO_N[NG] = {"CLEAR BEAT", "DRUM MIDI CH", "SYNTH MIDI CH", "CLOCK OUT", "NOTES OUT",
                                      "KEY LIGHTS", "KEY VELOCITY",
                                      "OUTPUT", "USB AUDIO", "2ND CORE", "PERFORMANCE", "PERF TEST",
                                      "WARM MASTER", "SPEAKER", "FACTORY RESET", "ABOUT", "MIDI", "SYSTEM", "BACK",
                                      "REC QUANTIZE"};
static const char *const ONOFF_N[] = {"OFF", "ON"};
static const char *const LIGHTS_N[] = {"OFF", "ON", "KEYS"};
static const char *const OUT_N[] = {"NORMAL", "LOUD"};
/* KEY VELOCITY: the FM-1's keys are plain switches (hal/fm1_input.h: a diode matrix), so how hard a key is
 * struck is not known; this is the velocity every played note gets (the FM sounds brighten with it) */
static const char *const VEL_N[] = {"SOFT", "MEDIUM", "HARD"};
static const uint8_t VEL_V[] = {64, 100, 127};
static int key_vel(void) { return VEL_V[(proj.set.harm[7] ^ 1) % 3]; }   /* stored so that 0 is MEDIUM */
static void arp_send(void);
static const char *const USBA_N[] = {"BY KNOB", "FULL"};
static const char *const CORES_N[] = {"ON", "OFF"};
static int glo_action(int g)
{
    return g == G_CLEAR || g == G_PERF || g == G_TEST || g == G_RESET || g == G_ABOUT || g == G_MIDI || g == G_SYS || g == G_BACK;
}
static int glo_max(int g)
{
    switch (g) {
    case G_DCH: case G_SCH: return 16;
    case G_LIGHTS: case G_VEL: return 2;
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
    case G_SPK: return proj.set.spk_on;
    case G_RECQ: return proj.set.rec_quant;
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
    case G_SPK:
    case G_RECQ: put_s(t, v ? "ON" : "OFF"); break;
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
    case G_SPK: proj.set.spk_on = (uint8_t)(v != 0); engine_speaker(v); break;
    case G_RECQ: proj.set.rec_quant = (uint8_t)(v != 0); break;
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
    proj.set.keyled = 1;                               /* 1.7: KEY LIGHTS and WARM MASTER no longer rows: on */
    proj.set.warm_off = 0;
    engine_warm(1);
    {
        int in = proj.set.amen & 7u, fl = proj.set.amen >> 3 & 7u;
        ui.inst[M_DRUM] = (uint8_t)(in < NDINST ? in : 0);
        if (proj.set.pre[0] & 0x80u)                   /* 1.4 on: the preset, USER ones too */
            fl = proj.set.pre[0] & 0x7Fu;
        ui.flav[M_DRUM] = (uint8_t)(fl < flav_num(M_DRUM) ? fl : 0);
    }
    for (p = 0; p < NPARTS; p++) {
        seq.ppat[p] = 0;
        seq.pcue[p] = 0xFF;
    }
    seq.song_on = 0;
    seq.song_rec = 0;
    seq_chain(&seq, 0, 0);
    for (k = 0; k < NKIT; k++) {                       /* 1, 2 or 4 bars (1.5 on; before, always one) */
        int n = beat()->drum[0].len;
        beat()->drum[k].len = (uint8_t)(n == 32 || n == 64 ? n : 16);
        beat()->drum[k].rate = RATE_16;
    }
    if (ui.bar >= bars())
        ui.bar = 0;
    for (k = 0; k < NKIT; k++)                         /* accents are gone: none left over from an older beat */
        memset(beat()->drum[k].accent, 0, sizeof beat()->drum[k].accent);
    synp_check();
    seq.mute = seq_part_mask(!kit()) | (1u << (MUTE_BASS0 + 1)) | (1u << MUTE_BRK);
    seq.ch[PART_808] = seq.ch[PART_909];               /* one drum channel, whichever machine plays */
    proj.sound.v[T_MST][0][MST_PUMPSRC] = (uint8_t)(kit() ? PUMP_808 : PUMP_909);
    engine_set(T_MST, 0, MST_PUMPSRC, proj.sound.v[T_MST][0][MST_PUMPSRC]);
}

/* PRESETS: one row of instruments, the kits then the synths (no mode switch: the instrument's kind is
 * the mode). Turning only points; the instrument changes when the knob has rested INST_REST_MS, so
 * turning past the kits to a synth does not change the beat's kit on the way */
#define NINST (NDINST + NSYN)

static int8_t inst_pend = -1;          /* where PRESETS points while it turns, -1 at rest */
static uint32_t inst_pend_t;
static int inst_pos(void) { return ui.mode == M_DRUM ? ui.inst[M_DRUM] : NDINST + ui.inst[M_SYNTH]; }
static const char *inst_name_at(int p) { return p < NDINST ? DINST[p].name : syn_at(p - NDINST, 0)->name; }
static void say_mode_inst(void);
static void drum_inst(int to);
static void mode_set(int m);
static void synth_flavor_apply(void);
static void synth_preset_apply(void);
static void arp_send(void);
static void synth_store(void);
static void synth_keys_off(void);
static void layer_enter(int L);
static int layer_inst(int L);
static int inst_region(int p);
/* the header names the preset only once it is not the instrument's first, or was just turned to
 * (the user, 2026-12-11: switching to a machine shows "606", not "606 CLASSIC") */
static uint8_t flav_shown[2];
static void inst_apply(void)
{
    int p = inst_pend;
    inst_pend = -1;
    if (p < 0 || p == inst_pos())
        return;
    flav_shown[0] = flav_shown[1] = 0;
    inst_t = plat_ms() | 1u;                           /* the new instrument comes in (draw_inst_in) */
    if (p < NDINST) {
        mode_set(M_DRUM);
        if (p != ui.inst[M_DRUM])
            drum_inst(p);
    } else {
        int n = p - NDINST, L = layer_of(n);
        mode_set(M_SYNTH);
        if (n != ui.inst[M_SYNTH]) {
            if (L != layer()) {                        /* another layer: its sound as it was, the one left plays on */
                synth_keys_off();
                layer_enter(L);
            }
            if (n != ui.inst[M_SYNTH]) {               /* another synth in the layer: its sound fresh */
                ui.inst[M_SYNTH] = (uint8_t)n;
                ui.flav[M_SYNTH] = 0;
                synth_preset_apply();
            }
            arp_send();
            synth_store();
            mark_dirty();
        }
    }
    ui.page_t = 0;                                     /* the entrance, not a page turn */
    say_mode_inst();
}

static int user_used(int m, int k);
static void say_mode_inst(void)
{
    char t[28];
    char *e = put_s(t, inst_name(ui.mode));
    if (ui.flav[ui.mode] || flav_shown[ui.mode == M_SYNTH])      /* the first preset unnamed, as in the header */
        e = put_s(put_s(e, " "), flav_name(ui.mode));
    if (pre_user(ui.mode) >= 0 && !user_used(ui.mode, pre_user(ui.mode)))
        put_s(e, ": EMPTY");
    say(t, 0);
}

/* the drum instrument: the beat moves over to the new machine, voice by voice (its roles), with its
 * accents and mutes, so a groove stays when the kit changes */
/* the flavor: the engine's defaults with the flavor's pots moved; the mix (pan, sends) stays */
static uint32_t keep_mask(int t, int v)               /* a voice's pots a preset leaves: its place in the mix */
{
    static const char *const keep[] = {"Pan", "Rev", "Dly", 0};
    uint32_t kept = 0;
    while (find_param(t, v, keep, &kept) >= 0)
        ;
    return kept;
}

static void flavor_apply(void)
{
    const kpot_t *k;
    int t = kit_target(), v, i;
    if (pre_user(M_DRUM) >= 0)
        return;                                        /* a USER preset: user_load's */
    k = DINST[ui.inst[M_DRUM]].flav[ui.flav[M_DRUM]].pots;
    for (v = 0; v < NDRUM; v++) {
        uint32_t kept = keep_mask(t, v);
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
    int f = pre_user(M_DRUM) >= 0 ? 0 : ui.flav[M_DRUM];   /* amen keeps a factory one (older firmware reads it) */
    proj.set.amen = (uint8_t)((proj.set.amen & 0xC0u) | ui.inst[M_DRUM] | f << 3);
    proj.set.pre[0] = (uint8_t)(0x80u | ui.flav[M_DRUM]);
}

/* ---- the USER presets: NUSER per instrument, in two objects of their own (project_user_get / put), so a
 * new project or FACTORY RESET leaves them. Which are saved is kept in RAM (16 bytes); the sounds are not */
#define UD_SLOT (NDRUM * NPARAMS_MAX)                  /* a kit's: every pot of its 11 voices */
#define UD_LEN (4u + NDINST * NUSER * UD_SLOT)
#define US_SLOT SP_NUM                                 /* a synth's: its parameters (ACID's: the 303's pots) */
#define US_LEN (12u + NSYN * NUSER * US_SLOT)
_Static_assert(UD_LEN + 4u <= PLAT_STORE_MAX && NPARAMS_MAX <= US_SLOT && NSYN * NUSER <= 96, "USER presets fit");
static uint32_t ud_used;                               /* bit kit * NUSER + k */
static uint8_t us_used[12];                            /* bit synth * NUSER + k */
static int user_bit(int m, int k) { return (m == M_DRUM ? ui.inst[M_DRUM] : ui.inst[M_SYNTH]) * NUSER + k; }
static int user_used(int m, int k)
{
    int b = user_bit(m, k);
    return m == M_DRUM ? (int)(ud_used >> b & 1u) : us_used[b >> 3] >> (b & 7) & 1;
}
static void user_scan(void)
{
    uint8_t b[4];
    project_user_get(OBJ_UDRUM, UD_LEN, 0, b, 4);
    ud_used = (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
    project_user_get(OBJ_USYN, US_LEN, 0, us_used, sizeof us_used);
}

/* the USER preset ALGORITHM is on: its sound, when one is saved (an empty one leaves the sound as it is) */
static void user_load(void)
{
    int m = ui.mode, k = pre_user(m), i, v;
    uint8_t b[UD_SLOT];
    if (k < 0 || !user_used(m, k))
        return;
    if (m == M_DRUM) {
        int t = kit_target();
        if (project_user_get(OBJ_UDRUM, UD_LEN, 4u + (uint32_t)user_bit(m, k) * UD_SLOT, b, UD_SLOT))
            return;
        for (v = 0; v < NDRUM; v++) {
            uint32_t kept = keep_mask(t, v);
            for (i = 0; i < engine_nparams(t, v) && i < NPARAMS_MAX; i++)
                if (!(kept >> i & 1u))
                    pset(t, v, i, b[v * NPARAMS_MAX + i]);
        }
        return;
    }
    if (project_user_get(OBJ_USYN, US_LEN, 12u + (uint32_t)user_bit(m, k) * US_SLOT, b, US_SLOT))
        return;
    if (syn_acid()) {
        for (i = 0; i < engine_nparams(T_303, 0) && i < NPARAMS_MAX; i++)
            pset(T_303, 0, i, b[i]);
        return;
    }
    synth_flavor_apply();
    for (i = 0; i < SP_NUM; i++) {
        const sparam_t *sp = sparam(sflav()->eng, i);
        int x = (int8_t)b[i];
        if (x < sp->lo || x > sp->hi)
            continue;
        ui.syn[i] = (int16_t)x;
        engine_syn_set(i, x);
    }
}

/* SAVE on a USER preset: the sound as it is now, into it; 0 = stored */
static int user_store(void)
{
    int m = ui.mode, k = pre_user(m), i, v, bit, rc;
    uint8_t b[UD_SLOT];
    if (k < 0)
        return -1;
    bit = user_bit(m, k);
    if (m == M_DRUM) {
        int t = kit_target();
        for (v = 0; v < NDRUM; v++)
            for (i = 0; i < NPARAMS_MAX; i++)
                b[v * NPARAMS_MAX + i] = proj.sound.v[t][v][i];
        if ((rc = project_user_put(OBJ_UDRUM, UD_LEN, 4u + (uint32_t)bit * UD_SLOT, b, UD_SLOT)) != 0)
            return rc;
        ud_used |= 1u << bit;
        b[0] = (uint8_t)ud_used, b[1] = (uint8_t)(ud_used >> 8), b[2] = (uint8_t)(ud_used >> 16), b[3] = (uint8_t)(ud_used >> 24);
        return project_user_put(OBJ_UDRUM, UD_LEN, 0, b, 4);
    }
    for (i = 0; i < US_SLOT; i++)
        b[i] = syn_acid() ? (i < NPARAMS_MAX ? proj.sound.v[T_303][0][i] : 0) : (uint8_t)(int8_t)ui.syn[i];
    if ((rc = project_user_put(OBJ_USYN, US_LEN, 12u + (uint32_t)bit * US_SLOT, b, US_SLOT)) != 0)
        return rc;
    us_used[bit >> 3] |= (uint8_t)(1u << (bit & 7));
    return project_user_put(OBJ_USYN, US_LEN, 0, us_used, sizeof us_used);
}

static void drum_flavor(int f)
{
    ui.flav[M_DRUM] = (uint8_t)f;
    amen_store();
    if (pre_user(M_DRUM) >= 0)
        user_load();
    else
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
static int acid_mask(void);
static int layer(void);
/* PRESETS' row in regions: the kits (-1), then each layer's synths */
static int inst_region(int p) { return p < NDINST ? -1 : layer_of(p - NDINST); }
/* layer L's synth, preset and sound (the knobs' now) into its saved place */
static void synth_store_layer(int L)
{
    synlayer_t *l = &synl()->l[L];
    int i;
    l->inst = (uint8_t)(0x80u | ui.inst[M_SYNTH]);
    l->pre = (uint8_t)(0x80u | ui.flav[M_SYNTH]);
    for (i = 0; i < SP_NUM; i++)
        l->syn[i] = (int8_t)ui.syn[i];
}
static void synth_store(void)
{
    int i, g, n = ui.inst[M_SYNTH];
    for (g = 0; g < NSINST - 1 && n >= SINST[g].nflav; g++)   /* syn_sel as before 1.4: group and flavor */
        n -= SINST[g].nflav;
    proj.set.syn_sel = (uint8_t)(0x80u | g | n << 3);
    proj.set.syn_inst = (uint8_t)(0x80u | ui.inst[M_SYNTH]);
    proj.set.pre[1] = (uint8_t)(0x80u | ui.flav[M_SYNTH]);
    for (i = 0; i < SP_NUM; i++)
        proj.set.syn[i] = (int8_t)ui.syn[i];
    synth_store_layer(layer());                        /* 1.7: and the layer's (proj.set keeps the one played) */
    engine_syn_layer(layer(), acid_mask());
}

/* the layers on X0X's 303 (ACID): bit L */
static int acid_mask(void)
{
    int L, m = 0;
    for (L = 0; L < NLAYER; L++)
        if ((synl()->l[L].inst & 0x80u) && (synl()->l[L].inst & 0x7F) < NSYN && syn_at(synl()->l[L].inst & 0x7F, 0)->eng == SYN_ACID)
            m |= 1 << L;
    return m;
}

/* the layer's synth as saved (or its first, as it comes): its place, preset and sound */
static int layer_inst(int L)
{
    int n = synl()->l[L].inst & 0x7F;
    return (synl()->l[L].inst & 0x80u) && n < NSYN && layer_of(n) == L ? n : LAYER_DEF[L];
}
/* the keys move to layer L: its synth, preset and sound into the knobs; the engine has it already */
static void layer_enter(int L)
{
    const synlayer_t *l = &synl()->l[L];
    int i, n = layer_inst(L);
    ui.inst[M_SYNTH] = (uint8_t)n;
    ui.flav[M_SYNTH] = (uint8_t)((l->pre & 0x80u) && (l->pre & 0x7F) < flav_num(M_SYNTH) ? l->pre & 0x7F : 0);
    if (n == (l->inst & 0x7F) && (l->inst & 0x80u))
        for (i = 0; i < SP_NUM; i++)
            ui.syn[i] = l->syn[i];
    engine_syn_layer(L, acid_mask());
}
/* layer L's sound to its part: the synth's as it comes, then the saved parameters this engine has */
static void layer_load(int L)
{
    const synlayer_t *l = &synl()->l[L];
    int i, n = layer_inst(L), saved = (l->inst & 0x80u) && n == (l->inst & 0x7F);
    ui.inst[M_SYNTH] = (uint8_t)n;
    ui.flav[M_SYNTH] = (uint8_t)(saved && (l->pre & 0x80u) && (l->pre & 0x7F) < flav_num(M_SYNTH) ? l->pre & 0x7F : 0);
    engine_syn_to(L);
    if (!saved) {
        synth_preset_apply();
        return;
    }
    synth_flavor_apply();
    if (syn_acid())
        return;
    for (i = 0; i < SP_NUM; i++) {
        const sparam_t *sp = sparam(sflav()->eng, i);
        int v = l->syn[i];
        if (v < sp->lo || v > sp->hi)
            continue;                                  /* not this engine's: the synth's value stays */
        ui.syn[i] = (int16_t)v;
        engine_syn_set(i, v);
    }
}

/* the held keys let go of the layer they play (it goes on with its notes) */
static void synth_key(int k, int down);
static void synth_keys_off(void)
{
    int k;
    for (k = 0; k < NKEYS; k++)
        if (ui.key_note[k])
            synth_key(k, 0);
    if (arp_on())
        engine_arp_clear();
    if (ui.note) {
        engine_bass_off(0);
        note_out(PART_303A, 0, ui.note, 0);
        ui.note = 0;
    }
    memset(ui.key_note, 0, sizeof ui.key_note);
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

/* ALGORITHM's preset on the synth: a factory one (the instrument, then a few of its parameters changed),
 * or a USER one */
static void synth_preset_apply(void)
{
    int f = ui.flav[M_SYNTH], j;
    const svar_t *var;
    if (pre_user(M_SYNTH) >= 0) {
        user_load();
        return;
    }
    var = f ? &SPRE[ui.inst[M_SYNTH]].var[f - 1] : 0;
    if (syn_acid()) {
        synth_release();
        for (j = 0; j < ACID_N; j++)
            pset(T_303, 0, ACID_P[j], engine_param(T_303, 0, ACID_P[j])->def);
        for (j = 0; var && j < var->n; j++)
            pset(T_303, 0, var->i[j], var->v[j]);
        return;
    }
    synth_flavor_apply();
    for (j = 0; var && j < var->n; j++) {
        const sparam_t *sp = sparam(sflav()->eng, var->i[j]);
        int x = var->v[j] < sp->lo ? sp->lo : var->v[j] > sp->hi ? sp->hi : var->v[j];
        ui.syn[var->i[j]] = (int16_t)x;
        engine_syn_set(var->i[j], x);
    }
}

static void arp_send(void) { engine_arp(arp_on() ? proj.set.harm[4] : 0, (proj.set.harm[5] ^ 3) | key_vel() << 3); }

/* the saved synths: the three layers' sounds (synlayers_t), the one played last on the keys. A project from
 * before 1.7 has one synth (proj.set.syn_sel / syn_inst, syn[]): it and its notes become its layer's, the other
 * layers start with their first synth as it comes */
static int track(void) { return ui.mode == M_DRUM ? TR_DRUM : 1 + layer(); }   /* the track played */
static int track_part(int t)
{
    return t == TR_DRUM ? kit() : t == TR_BASS ? PART_303A : t == TR_CHORDS ? PART_BRK : PART_303B;
}
static void mute_send(void)
{
    uint32_t m = synl()->mute, b = 0;
    if (m & 1u)
        b |= 1u << PART_909 | 1u << PART_808;
    if (m & 2u)
        b |= 1u << PART_303A;
    if (m & 4u)
        b |= 1u << PART_BRK;
    if (m & 8u)
        b |= 1u << PART_303B;
    engine_part_mute(b);
}
static void synth_restore(void)
{
    int in = proj.set.syn_sel & 7u, fl = proj.set.syn_sel >> 3 & 7u, n = 0, pr = 0, i, L, live;
    if (proj.set.syn_inst & 0x80u) {                   /* 1.4 on: the place in the row and the preset */
        n = proj.set.syn_inst & 0x7F;
        pr = proj.set.pre[1] & 0x80u ? proj.set.pre[1] & 0x7F : 0;
    } else if (in < NSINST) {                          /* before: the group and its flavor, the factory sound */
        for (i = 0; i < (int)in; i++)
            n += SINST[i].nflav;
        n += fl < SINST[in].nflav ? fl : 0;
    }
    n = n < NSYN ? n : 0;
    live = layer_of(n);
    if (synl()->magic != SYNL_MAGIC) {                 /* before 1.7 */
        synlayer_t *l = &synl()->l[live];
        memset(synl(), 0, sizeof(synlayers_t));
        synl()->magic = SYNL_MAGIC;
        l->inst = (uint8_t)(0x80u | n);
        l->pre = (uint8_t)(0x80u | (pr < flav_num(M_SYNTH) ? pr : 0));
        for (i = 0; i < SP_NUM; i++)                   /* (an engine's own range sorts out what is not its) */
            l->syn[i] = (proj.set.syn_sel & 0x80u) ? proj.set.syn[i] : (int8_t)-128;
        if (live != LY_BASS) {                         /* the notes were the synth's: now its layer's */
            memcpy(synp_of(live), synp_of(LY_BASS), sizeof(synpart_t));
            memset(synp_of(LY_BASS), 0, sizeof(synpart_t));
            synp_of(LY_BASS)->magic = SYNP_MAGIC;
        }
    }
    if (synl()->mixv != MIX17) {                       /* the tracks' parts: as the synth's one part was */
        int p, k;
        for (p = PART_303A; p <= PART_303B; p++)
            for (k = 0; k < MX_NPARAMS; k++)
                pset(T_MIX, p, k, pget(T_MIX, PART_BRK, k));
        synl()->mixv = MIX17;
        synl()->mute = 0;
    }
    mute_send();
    for (L = 0; L < NLAYER; L++) {                     /* each layer's part; the one played last, last */
        int q = (live + 1 + L) % NLAYER;
        layer_load(q);
        synth_store_layer(q);
    }
    synth_store();
    arp_send();
}

static int8_t page_dir = 1;            /* the page turn's direction: +1 forward (from the left), -1 back */
static uint32_t footer_t;              /* when the page last showed (its footer's few seconds) */
static void page_set(int p)
{
    if (p != ui.page) {                                /* a page turn: the new page uncovered behind a lit edge */
        page_dir = (int8_t)(p > ui.page ? 1 : -1);
        ui.page_t = plat_ms() | 1u;
        footer_t = plat_ms();
    }
    if (p != ui.page && ui.page != P_GLO && ui.page != P_PERF)
        ui.prev_page = ui.page;
    ui.page = (uint8_t)p;
    ui.touched = -1;
    ui.arm_t = 0;
    hold_st = -1;
    if (p != P_SEQ)
        sedit = 0;
}
#define V_PERF P_PERF                                  /* editor.c opens the PERF screen and runs its test */

static void mode_set(int m)
{
    if (m == ui.mode)
        return;
    synth_keys_off();                                  /* (the layer plays on) */
    sedit = 0;
    ui.mode = (uint8_t)m;
    ui.page = P_HOME;
    ui.prev_page = P_HOME;
    ui.touched = -1;
    page_dir = (int8_t)(m == M_SYNTH ? 1 : -1);        /* a page turn: the synths come after the kits */
    ui.page_t = plat_ms() | 1u;
    footer_t = plat_ms();
    ann_say(MODE_N[m], 0, ANN_NOW);                    /* to a screen reader: the turn and the tab show it */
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
    for (k = 0; k < NLAYER; k++) {                     /* the synth layers' notes too */
        memset(synp_of(k)->note, 0, sizeof synp_of(k)->note);
        memset(synp_of(k)->len, 0, sizeof synp_of(k)->len);
        memset(sx(k, 0), 0, NSTEPS);
    }
    memset(dx(0, 0, 0), 0, NKIT * NDRUM * NSTEPS);     /* and every step's velocity and nudge */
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
    if (g == G_MIDI || g == G_SYS || g == G_BACK) {    /* a list opens, or the main one again */
        int from = glo_sub;
        glo_sub = (uint8_t)(g == G_MIDI ? 1 : g == G_SYS ? 2 : 0);
        ui.glo_sel = (uint8_t)(g == G_MIDI ? G_DCH : g == G_SYS ? G_ABOUT : from == 1 ? G_MIDI : G_SYS);
        ui.glo_top = 0;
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
/* BARS: the beat 1, 2 or 4 bars long. A new bar that is empty repeats the ones there were (a variation is then
 * a few steps changed); fewer keep what is past the end, so a bar that had steps comes back as it was */
static void set_bars(int n)
{
    int old = bars(), k, r, st, br;
    if (n == old)
        return;
    for (k = 0; k < NKIT && n > old; k++)
        for (br = old; br < n; br++) {
            int any = 0;
            for (r = 0; r < NDRUM && !any; r++)
                for (st = br * 16; st < br * 16 + 16 && !any; st++)
                    any = sm_get(beat()->drum[k].hit[r], st);
            if (any)
                continue;
            for (r = 0; r <= NDRUM; r++) {
                uint32_t *m = r < NDRUM ? beat()->drum[k].hit[r] : beat()->drum[k].accent;
                for (st = br * 16; st < br * 16 + 16; st++) {
                    if (sm_get(m, st) != sm_get(m, st % (old * 16)))
                        sm_flip(m, st);
                    if (r < NDRUM)
                        *dx(k, r, st) = *dx(k, r, st % (old * 16));
                }
            }
        }
    for (k = 0; k < NLAYER; k++)                       /* each synth layer: an empty bar repeats the ones there were */
        for (br = old; br < n; br++) {
            synpart_t *sp = synp_of(k);
            int any = 0;
            for (st = br * 16; st < br * 16 + 16 && !any; st++)
                any = synp_any_of(k, st);
            if (any)
                continue;
            for (st = br * 16; st < br * 16 + 16; st++) {
                memcpy(sp->note[st], sp->note[st % (old * 16)], SYNP_N);
                memcpy(sp->len[st], sp->len[st % (old * 16)], SYNP_N);
                *sx(k, st) = *sx(k, st % (old * 16));
            }
        }
    for (k = 0; k < NKIT; k++) {
        beat()->drum[k].len = (uint8_t)(n * 16);
        seq.t[TRK_DRUM + k].pos = (uint8_t)(seq.t[TRK_DRUM + k].pos % (n * 16));   /* the same place in a bar */
    }
    if (ui.bar >= n)
        ui.bar = (uint8_t)(n - 1);
    mark_dirty();
}

static int fx_stop(void)
{
    int i;
    for (i = 0; i < NFXSTOP; i++)
        if (FXSTOP_SLOT[i] == ui.fx && FXSTOP_OFF[i] == fx_off)
            return i;
    return 0;
}
static int kmax(const knob_t *k)
{
    const x0x_param_t *d;
    switch (k->kind) {
    case K_PARAM:
    case K_SEND: d = engine_param(k->t, k->v, k->i); return d ? d->max : 0;
    case K_TEMPO: return 200;
    case K_SWING: return 100;
    case K_BARS: return 2;
    case K_BAR: return bars() - 1;
    case K_STEPV: return 15;                           /* 1/16 .. 16/16 */
    case K_SPOS: return bars() * 16 - 1;
    case K_SLEN: return 15;
    case K_STEPN: return 14;                           /* -7 .. +7 sixteenths of a step */
    case K_GLO: return glo_max(ui.glo_sel);
    case K_GLOROW: {
        int n;
        glo_list(&n);
        return n - 1;
    }
    case K_FXPOS: return NFXSTOP - 1;
    case K_TFXPOS: return NTFXSTOP - 1;
    case K_STALLS: return 1;
    case K_SYN: {
        const sparam_t *sp = sparam(sflav()->eng, k->i);
        if (k->i == SP_LRATE)                          /* 1.9: the lengths in time first, then free (Hz) */
            return SYN_NLDIV + 127;
        return sp->hi - sp->lo;
    }
    case K_HARM: {
        static const uint8_t HMAX[8] = {11, NSCALE - 1, 2, NCHORD - 1, 4, ENGINE_NARPRATE - 1, 1, 0};
        return HMAX[k->i & 7];
    }
    default: return 0;
    }
}
/* 1.7: SEL's MODE: OFF (stored 0, the default: older projects' HINT becomes it), LOCK (1, as ever), HINT (2); the
 * knob turns OFF, HINT, LOCK */
static int hmode_swap(int x) { return x == 1 ? 2 : x == 2 ? 1 : x; }
static int kget(const knob_t *k)
{
    switch (k->kind) {
    case K_PARAM:
    case K_SEND: return pget(k->t, k->v, k->i);
    case K_TEMPO: return (int)(seq.bpm + 0.5f);
    case K_SWING: return beat()->swing;
    case K_BARS: return bars() >> 1;                   /* 1, 2, 4 bars: 0, 1, 2 */
    case K_BAR: return ui.bar < bars() ? ui.bar : 0;
    case K_SPOS: return sedit_pos < bars() * 16 ? sedit_pos : 0;
    case K_SLEN: return sedit_len - 1;
    case K_STEPV: return step_held() ? ((*held_x() & 15u) ? (int)(*held_x() & 15u) - 1 : 15) : 15;
    case K_STEPN: {
        int n = step_held() ? (int)(*held_x() >> 4) : 0;
        return (n >= 8 ? n - 16 : n) + 7;
    }
    case K_GLO: return glo_get(ui.glo_sel);
    case K_GLOROW: return glo_row();
    case K_FXPOS: return fx_stop();
    case K_TFXPOS: {
        int j;
        for (j = 0; j < NTFXSTOP; j++)
            if (TFXSTOP_SLOT[j] == tfx && TFXSTOP_OFF[j] == tfx_off)
                return j;
        return 0;
    }
    case K_STALLS: return perf.stalls_on;
    case K_SYN:
        if (k->i == SP_LRATE)
            return ui.syn[SP_LDEST] & SYN_LSYNC ? (ui.syn[SP_LRATE] < 0 ? 0 : ui.syn[SP_LRATE] >= SYN_NLDIV ? SYN_NLDIV - 1 : ui.syn[SP_LRATE]) : SYN_NLDIV + ui.syn[SP_LRATE];
        if (k->i == SP_LDEST)
            return ui.syn[SP_LDEST] & 3;
        return ui.syn[k->i] - sparam(sflav()->eng, k->i)->lo;
    case K_HARM: return k->i == 5 ? proj.set.harm[5] ^ 3 : k->i == 2 ? hmode_swap(proj.set.harm[2]) : proj.set.harm[k->i & 7];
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
    case K_BARS: set_bars(1 << v); break;
    case K_BAR: ui.bar = (uint8_t)v; break;
    case K_SPOS: {                                     /* a step: LENGTH shows its notes'; 1.8: its notes said */
        int j, any = 0;
        char t[32], *q;
        sedit_pos = (uint8_t)v;
        ui.bar = (uint8_t)(v / 16);
        for (j = 0; j < SYNP_N; j++)
            if (synp()->note[v][j]) {
                sedit_len = synp()->len[v][j];
                break;
            }
        q = put_s(put_i(put_s(t, "STEP "), v + 1), ":");   /* (ui.msg holds 27: the rest as +) */
        for (j = 0; j < SYNP_N; j++)
            if (synp()->note[v][j]) {
                if (q - t > 22) {
                    q = put_s(q, " +");
                    break;
                }
                q = put_note(put_s(q, " "), synp()->note[v][j]);
                any = 1;
            }
        if (!any)
            put_s(q, " EMPTY");
        say(t, 0);
        break;
    }
    case K_SLEN: {                                     /* new notes' length, and the step's own notes with it */
        int j;
        sedit_len = (uint8_t)(v + 1);
        for (j = 0; j < SYNP_N; j++)
            if (synp()->note[sedit_pos][j])
                synp()->len[sedit_pos][j] = sedit_len;
        mark_dirty();
        break;
    }
    case K_STEPV:
    case K_STEPN:
        if (step_held()) {
            uint8_t *x = held_x();
            if (k->kind == K_STEPV)
                *x = (uint8_t)((*x & 0xF0u) | (v >= 15 ? 0u : (uint32_t)v + 1u));
            else
                *x = (uint8_t)((*x & 0x0Fu) | ((uint32_t)(v - 7) & 15u) << 4);
            hold_edit = 1;
            mark_dirty();
        }
        break;
    case K_GLOROW: {
        int n;
        const uint8_t *l = glo_list(&n);
        ui.glo_sel = l[v < n ? v : n - 1];
        ui.arm_t = 0;
        break;
    }
    case K_FXPOS:
        ui.fx = fx_glob = FXSTOP_SLOT[v];
        fx_off = FXSTOP_OFF[v];
        break;
    case K_TFXPOS:
        tfx = TFXSTOP_SLOT[v];
        tfx_off = TFXSTOP_OFF[v];
        break;
    case K_STALLS:
        perf.stalls_on = (uint8_t)v;
        plat_stalls_enable(v);
        perf.have = 0;
        break;
    case K_SYN:
        if (k->i == SP_LRATE) {                        /* 1.9: in time (a length, the flag on TARGET) or free */
            int sync = v < SYN_NLDIV;
            ui.syn[SP_LDEST] = (int16_t)((ui.syn[SP_LDEST] & 3) | (sync ? SYN_LSYNC : 0));
            ui.syn[SP_LRATE] = (int16_t)(sync ? v : v - SYN_NLDIV);
            engine_syn_set(SP_LDEST, ui.syn[SP_LDEST]);
            engine_syn_set(SP_LRATE, ui.syn[SP_LRATE]);
            synth_store();
            mark_dirty();
            break;
        }
        if (k->i == SP_LDEST)
            v |= ui.syn[SP_LDEST] & SYN_LSYNC;
        ui.syn[k->i] = (int16_t)(v + sparam(sflav()->eng, k->i)->lo);
        engine_syn_set(k->i, ui.syn[k->i]);
        synth_store();
        mark_dirty();
        break;
    case K_HARM:
        if (k->i == 5)
            v ^= 3;                                    /* RATE: stored so that 0 is 1/16 */
        if (k->i == 2)
            v = hmode_swap(v);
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
    case K_BARS: put_i(num, 1 << v); put_s(unit, v ? "BARS" : "BAR"); return;
    case K_BAR: put_i(num, v + 1); put_s(put_i(put_s(unit, "OF "), bars()), ""); return;
    case K_STEPV: put_i(num, (v + 1) * 100 / 16); put_s(unit, "%"); return;
    case K_SPOS: put_i(num, v + 1); return;
    case K_SLEN: put_i(num, v + 1); put_s(unit, v ? "STEPS" : "STEP"); return;
    case K_STEPN:
        if (v == 7) {
            put_s(num, "0");
            put_s(unit, "ON GRID");
        } else {
            put_i(put_s(num, v > 7 ? "+" : ""), v - 7);
            put_s(unit, v > 7 ? "LATE" : "EARLY");
        }
        return;
    case K_GLO: glo_value(ui.glo_sel, num); return;
    case K_STALLS: put_s(num, ONOFF_N[v & 1]); return;
    case K_GLOROW: put_i(num, v + 1); return;
    case K_TFXPOS:
        put_s(num, TFX_N[TFXSTOP_SLOT[v]]);
        put_s(unit, TFXSTOP_OFF[v] ? "+" : "");
        return;
    case K_FXPOS: {
        static const char *const SH[NFXSLOTS] = {"TRK", "FILT", "COLOR", "DELAY", "SPACE", "PUMP", "PERF"};
        put_s(num, SH[FXSTOP_SLOT[v]]);
        put_s(unit, FXSTOP_OFF[v] ? "+" : "");
        return;
    }
    case K_SOON: put_s(num, "-"); return;
    case K_HARM: {
        static const char *const HMODE_N[3] = {"OFF", "HINT", "LOCK"};
        static const char *const ARP_N[5] = {"OFF", "UP", "DOWN", "UP/DN", "RANDOM"};
        static const char *const RATE_N[ENGINE_NARPRATE] = {"1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"};
        static const char *const HOLD_N[2] = {"OFF", "ON"};
        put_s(num, k->i == 0 ? HNOTE_N[v % 12] : k->i == 1 ? SCALE_N[v % NSCALE] : k->i == 2 ? HMODE_N[v % 3]
                   : k->i == 3 ? CHORD_N[v % NCHORD] : k->i == 4 ? ARP_N[v % 5] : k->i == 5 ? RATE_N[v % ENGINE_NARPRATE]
                   : HOLD_N[v & 1]);
        return;
    }
    case K_SYN: {
        const sparam_t *sp = sparam(sflav()->eng, k->i);
        if (k->i == SP_LRATE) {
            static const char *const LD[SYN_NLDIV] = {"8 BAR", "4 BAR", "2 BAR", "1 BAR", "1/2", "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"};
            if (v < SYN_NLDIV) {
                put_s(num, LD[v]);
            } else {
                float hz = 0.05f * fm_exp2f((float)(v - SYN_NLDIV) * (8.64f / 127.0f));
                char *q = put_i(num, (int)hz);
                if (hz < 10.0f)
                    *q++ = '.', q = put_i(q, (int)(hz * 10.0f) % 10);
                *q = 0;
                put_s(unit, "HZ");
            }
            return;
        }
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
/* REC: the step a press belongs to, the nearest 16th where it was played: the key scan stamped the
 * press, so the time a slow frame kept it waiting is taken off first (it can reach back into the step before).
 * In the second half of a step it belongs to the next one; *ahead is then set: that step has not played yet.
 * 1.8: *nx, the step-x byte's nudge bits for where it was played off that 16th (-7..7 sixteenths of a step,
 * early or late); 0 with GLO's REC QUANTIZE on */
static int rec_step(int key, int *ahead, uint8_t *nx)
{
    const seq_track_t *t = &seq.t[TRK_DRUM + kit()];
    int s, n = bars() * 16, back = 0, nu = 0;
    int32_t len, p;
    uint32_t lag;
    *ahead = 0;
    *nx = 0;
    s = eng_step[TRK_DRUM + kit()] % n;
    if (t->started && t->step_len) {
        len = (int32_t)(t->step_len >> 8);
        lag = plat_key_age_ms(key);
        lag = (lag > 250u ? 250u : lag) * FS / 1000u;
        p = len - (int32_t)(t->to_next >> 8) - (int32_t)lag;
        while (p < 0 && back < 4) {
            s = (s + n - 1) % n;
            p += len;
            back++;
        }
        if (p >= len / 2) {
            s = (s + 1) % n;
            *ahead = !back;
            p -= len;                                  /* (early: before that step) */
        }
        if (len > 0)                                   /* (in floats: the chip has no 64-bit divide) */
            nu = (int)fm_floorf((float)p * 16.0f / (float)len + 0.5f);
        nu = nu < -7 ? -7 : nu > 7 ? 7 : nu;
        if (!proj.set.rec_quant)
            *nx = (uint8_t)(((uint32_t)nu & 15u) << 4);
    }
    return s;
}
static void live_hit(int role, int key)
{
    int s, v = veng(role), ahead;
    uint8_t nx;
    engine_drum(kit(), v, 0.8f);
    note_out(TRK_DRUM + kit(), 1, seq_gm_drum(kit(), v), 100);
    note_out(TRK_DRUM + kit(), 0, seq_gm_drum(kit(), v), 0);
    if (!ui.rec || !seq.playing)
        return;
    s = rec_step(key, &ahead, &nx);
    if (ahead && !sm_get(drums()->hit[v], s))          /* the step still to come: it would play it again */
        eng_rec_skip[kit()][v] = 1;
    if (!sm_get(drums()->hit[v], s))                   /* a new hit: full, where it was played */
        *dx(kit(), v, s) = nx;
    sm_set(drums()->hit[v], s);
    mark_dirty();
}

/* REC in SYNTH: a key's notes (its chord) go into the step it was played on; its length when it is let go */
static uint8_t rec_at[NKEYS] X0X_POOL;                 /* step + 1 a held key was recorded on (0: none) */
static uint8_t rec_m[NKEYS] X0X_POOL;                  /* and the places there it took */
static void rec_notes(int key, const uint8_t *t, int c)
{
    int s, ahead, i, j;
    uint32_t m = 0;
    uint8_t nx;
    if (!ui.rec || !seq.playing)
        return;
    s = rec_step(key, &ahead, &nx);
    if (!synp_any(s))                                  /* a new step: full, where it was played */
        *sx(layer(), s) = nx;
    for (i = 0; i < c; i++) {
        int free = -1;
        for (j = 0; j < SYNP_N && synp()->note[s][j] != t[i]; j++)
            if (free < 0 && !synp()->note[s][j])
                free = j;
        if (j == SYNP_N) {                             /* not there yet: a free place (a full step keeps what it has) */
            if (free < 0)
                continue;
            j = free;
            synp()->note[s][j] = t[i];
        }
        synp()->len[s][j] = 1;
        m |= 1u << j;
    }
    if (ahead)                                         /* sounding now: the step to come would strike it again */
        engine_syn_skip(layer(), s, m);
    rec_at[key] = (uint8_t)(s + 1);
    rec_m[key] = (uint8_t)m;
    mark_dirty();
}
static void rec_release(int key)
{
    int s = rec_at[key] - 1, j, l;
    float step_ms;
    if (!rec_at[key])
        return;
    rec_at[key] = 0;
    step_ms = 15000.0f / fm_maxf(seq_tempo(&seq), 30.0f);
    l = (int)((float)plat_key_tap_ms(key) / step_ms + 0.5f);
    l = l < 1 ? 1 : l > bars() * 16 ? bars() * 16 : l;
    for (j = 0; j < SYNP_N; j++)
        if (rec_m[key] >> j & 1u)
            synp()->len[s][j] = (uint8_t)l;
}

/* 1.7: a white key held on SEQ: KNOB 1 its step's velocity, KNOB 2 its nudge. Down: an empty drum step is on at
 * once; up, untouched by the knobs: a step that was there goes (drums: off; synth: its notes cleared) */
static void step_key(int s);
static void synth_key(int k, int down);
static int key_notes(int root, uint8_t *out);
/* STEP EDIT: a key sounds as ever and its notes (its chord) are gathered; when the last key is let go they
 * go on the step, as long as LENGTH, and the step moves on by that much */
static void sedit_key(int k, int down)
{
    synpart_t *sp = synp();
    int st = sedit_pos, n, c, i, j, all = 1, add;
    uint8_t t[6];
    char m[24];
    synth_key(k, down);
    if (!down)
        return;
    n = syn_acid() ? ui.note : ui.key_note[k];
    if (!n)
        return;                                        /* (out of the key: LOCK) */
    if (syn_acid()) {
        t[0] = (uint8_t)n;
        c = 1;
    } else
        c = key_notes(n, t);
    for (i = 0; i < c; i++) {                          /* all there already: the key takes them off */
        for (j = 0; j < SYNP_N && sp->note[st][j] != t[i]; j++)
            ;
        all &= j < SYNP_N;
    }
    add = !all;
    for (i = 0; i < c; i++) {
        for (j = 0; j < SYNP_N && sp->note[st][j] != t[i]; j++)
            ;
        if (!add && j < SYNP_N) {                      /* off: the rest close up */
            for (; j + 1 < SYNP_N; j++) {
                sp->note[st][j] = sp->note[st][j + 1];
                sp->len[st][j] = sp->len[st][j + 1];
            }
            sp->note[st][SYNP_N - 1] = sp->len[st][SYNP_N - 1] = 0;
        } else if (add && j == SYNP_N) {               /* on: into the first free place */
            for (j = 0; j < SYNP_N && sp->note[st][j]; j++)
                ;
            if (j < SYNP_N) {
                sp->note[st][j] = t[i];
                sp->len[st][j] = sedit_len;
            } else {
                warn("SIX NOTES A STEP: FULL", 0);
                break;
            }
        }
    }
    mark_dirty();
    put_s(put_i(put_s(m, add ? "ADDED TO STEP " : "OFF STEP "), st + 1), "");
    say(m, 0);
}
static void step_hold(int w, int down)
{
    int st = bar0() + w;
    char t[20];
    if (down) {
        hold_w = (uint8_t)w;
        hold_edit = 0;
        if (ui.mode == M_DRUM) {
            hold_was = (uint8_t)sm_get(drums()->hit[veng(ui.voice)], st);
            if (!hold_was)
                step_key(w);
            hold_st = (int8_t)st;
        } else {                                       /* 1.7: the synth: the step is chosen (REC edits it there) */
            sedit_pos = (uint8_t)st;
            hold_was = 1;
            hold_st = synp_any(st) ? (int8_t)st : -1;  /* (an empty one: nothing to turn) */
            put_s(put_i(put_s(t, "STEP "), st + 1), synp_any(st) ? "" : "  REC: NOTES");
            say(t, 0);
        }
        ui.touched = -1;
        return;
    }
    if (hold_st < 0 || w != hold_w)
        return;
    hold_st = -1;
    ui.touched = -1;
    if (hold_edit || !hold_was)
        return;
    if (ui.mode == M_DRUM)
        step_key(w);                                   /* (the synth's: only chosen; notes go in STEP EDIT) */
}

/* a white key, a step of the voice: on or off (no accents: every hit plays at the same level) */
static void step_key(int s)
{
    s += bar0();
    sm_flip(drums()->hit[veng(ui.voice)], s);
    if (sm_get(drums()->hit[veng(ui.voice)], s))       /* a new hit: full and on the grid */
        *dx(kit(), veng(ui.voice), s) = 0;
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
            rec_notes(k, t, c);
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
            rec_release(k);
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
        {
            uint8_t one = (uint8_t)n;
            rec_notes(k, &one, 1);
        }
        note_out(PART_303A, 1, n, 100);
        if (ui.note)
            note_out(PART_303A, 0, ui.note, 0);
        ui.note = (uint8_t)n;
        ui.note_key = (uint8_t)k;
        ui.last_note = (uint8_t)n;
        ui.note_t = plat_ms();
        return;
    }
    rec_release(k);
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
        perf_keys &= (uint16_t)~(1u << w);
        engine_perf(w, 0);
        return;
    }
    if (w >= 0 && w < PF_N && down && ui.page == P_FX && ui.fx == FX_PERFORM) {   /* the white keys 1..16 */
        if (!seq.playing) {                            /* 1.7: they work on what plays: nothing yet */
            warn("PERFORM: PRESS PLAY FIRST", 0);
            return;
        }
        perf_keys |= (uint16_t)(1u << w);
        engine_perf(w, 1);
        return;
    }
    if (ui.page == P_MUTE) {                           /* 1.7: MIXER: white 1-4 mute the tracks, black the drum voices */
        if (!down)
            return;
        if (w >= 0 && w < NTRACK) {
            synl()->mute ^= (uint8_t)(1u << w);
            mute_send();
            mark_dirty();
            say(synl()->mute >> w & 1u ? "MUTED " : "ON ", TRACK_N[w]);
        } else if (bl >= 0) {
            seq.vmute ^= 1u << (kit() * NDRUM + veng(bl));
            say(seq.vmute >> (kit() * NDRUM + veng(bl)) & 1u ? "MUTED " : "ON ", ROLE_N[kit()][bl]);
        }
        return;
    }
    if (sedit && ui.mode == M_SYNTH) {                 /* STEP EDIT: the keys put notes on the step */
        sedit_key(k, down);
        return;
    }
    /* 1.8: the synth's SEQ: the keys play (STEP EDIT's step is chosen on KNOB 1 only) */
    if (ui.mode == M_DRUM && ui.page == P_SEQ && w >= 0) {   /* the drums' SEQ: tapped on / off, held: the knobs */
        step_hold(w, down);
        return;
    }
    if (ui.mode == M_SYNTH) {
        synth_key(k, down);
        return;
    }
    if (!down)
        return;
    if (bl >= 0) {
        ui.voice = (uint8_t)bl;
        live_hit(bl, k);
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
        if (sedit) {                                   /* PLAY from STEP EDIT: live recording (REC, PLAY, the keys:
                                                        * as ever) */
            sedit = 0;
            ui.rec = 1;
            ui.touched = -1;
            page_set(P_HOME);
            say("RECORD: PLAY THE KEYS", 0);
        }
        memset((void *)eng_rec_skip, 0, sizeof eng_rec_skip);
        if (seq.playing)
            seq_stop(&seq);
        else
            seq_start(&seq);
        break;
    case B_REC:
        if (sedit || (ui.mode == M_SYNTH && !seq.playing && !ui.rec)) {   /* stopped on a synth track: STEP EDIT */
            int on = !sedit;
            if (on) {
                if (sedit_pos >= bars() * 16)
                    sedit_pos = (uint8_t)bar0();
                ui.bar = (uint8_t)(sedit_pos / 16);
                page_set(P_SEQ);                       /* (it ends STEP EDIT: on after it) */
                sedit = 1;
                say("STEP EDIT", 0);
            } else {
                sedit = 0;
                say("STEP EDIT OFF", 0);
            }
            ui.touched = -1;
            break;
        }
        ui.rec = !ui.rec;                              /* what it takes to record, said plainly */
        say(!ui.rec ? "RECORD OFF" : !seq.playing ? (ui.mode == M_SYNTH ? "RECORD: PLAY, THEN THE KEYS" : "RECORD: PLAY, THEN THE PADS")
                                       : (ui.mode == M_SYNTH ? "RECORD: PLAY THE KEYS" : "RECORD: PLAY THE PADS"),
            0);
        break;
    case B_HOME:
        if (ui.page == P_HOME)
            tap_tempo();
        else
            page_set(P_HOME);
        break;
    case B_EDIT: page_set(P_EDIT); break;
    case B_SEQ:                                        /* 1.7: the track's steps; again, the MIXER; again, the steps */
        page_set(ui.page == P_SEQ ? P_MUTE : P_SEQ);
        break;
    case B_ENV:                                        /* 1.7: on the track played; where they do nothing, said so */
    case B_LFO:
    case B_ARP:
        if (ui.mode == M_DRUM) {
            warn(b == B_ENV ? "ENV: SYNTH TRACKS ONLY" : b == B_LFO ? "LFO: SYNTH TRACKS ONLY" : "ARP: SYNTH TRACKS ONLY", 0);
            break;
        }
        if (syn_acid() && b != B_ENV) {
            warn(b == B_LFO ? "LFO: NOT ON ACID" : "ARP: NOT ON ACID", 0);
            break;
        }
        page_set(b == B_ENV ? P_ENV : b == B_LFO ? P_LFO : P_ARP);
        break;
    case B_SEL:                                        /* the key and scale: every track's */
        page_set(P_SCALE);
        break;
    case B_FX:                                         /* 1.7: tapped, the track's effects (held: input, the global) */
        ui.fx = FX_TRACK;
        page_set(P_FX);
        ui.touched = -1;
        break;
    case B_GLO:
        if (ui.page == P_GLO || ui.page == P_PERF)
            page_set(ui.prev_page);
        else
            page_set(P_GLO);
        break;
    case B_SAVE:
        user_req = pre_user(ui.mode) >= 0;
        save_project();
        break;
    case B_OCTDN:
    case B_OCTUP:
        if (ui.mode == M_SYNTH) {                      /* 1.7: the octave, always (SEQ's bar: KNOB 3) */
            char t[12];
            int o = ui.oct + (b == B_OCTUP ? 1 : -1);
            ui.oct = (int8_t)(o < -2 ? -2 : o > 3 ? 3 : o);
            put_i(put_s(t, "OCTAVE "), ui.oct);
            say(t, 0);
        }                                              /* DRUM: none (the bar: SEQ's KNOB 3) */
        break;
    default: break;
    }
}

/* the keys alone: also looked at between the parts of a frame, so a pad plays (and records) without waiting
 * for the whole frame to be drawn */
static void input_keys(void)
{
    uint32_t keys = plat_keys(), ch = keys ^ ui.keys, i;
    if (keys || ch)
        ui.act_t = plat_ms();
    if (ch)
        ui_kick = 1;
    ui.keys = keys;
    for (i = 0; i < NKEYS; i++)
        if (ch >> i & 1u)
            key_event((int)i, (int)(keys >> i & 1u));
}
static void input(void)
{
    uint32_t btn = plat_buttons(), ch, i;
    int e;
    knob_t k[4];
    ch = btn ^ ui.btn;
    for (i = 0; i < NB; i++)
        if ((ch >> i & 1u) && (btn >> i & 1u) && i != B_FX)   /* every button acts on its press (FX: below) */
            button_press((int)i);
    {   /* FX: tapped, the track's effects; held, the global ones (FILTER .. PERFORM) */
        static uint32_t fx_t;
        static uint8_t fx_held;
        if ((ch >> B_FX & 1u) && (btn >> B_FX & 1u)) {
            fx_t = plat_ms();
            fx_held = 1;
        } else if (fx_held && (btn >> B_FX & 1u) && plat_ms() - fx_t >= FX_HOLD_MS) {
            fx_held = 0;
            if (!perf_testing()) {
                ui.fx = fx_glob;
                page_set(P_FX);
                ui.touched = -1;
                say("GLOBAL FX", 0);
            }
        } else if (fx_held && !(btn >> B_FX & 1u)) {
            fx_held = 0;
            button_press(B_FX);
        }
    }
    if (btn || ch)
        ui.act_t = plat_ms();
    if (ch)
        ui_kick = 1;
    ui.btn = btn;
    input_keys();
    if (perf_testing()) {                              /* the test owns the knobs too */
        for (i = 0; i < NE; i++)
            enc((int)i);
        return;
    }
    if ((e = enc(EN_SELECT)) != 0) {                   /* 1.8: SELECT: always the track, on every page */
        int d = e > 0 ? 1 : -1, s, t = ui.mode == M_DRUM ? 0 : 1 + layer(), pg = ui.page, pv = ui.prev_page;
        s = t + d;
        s = s < 0 ? 0 : s > NLAYER ? NLAYER : s;
        if (s != t) {
            inst_pend = (int8_t)(s ? NDINST + layer_inst(s - 1) : ui.inst[M_DRUM]);
            inst_apply();
            if (ui.page != pg && !(ui.mode == M_DRUM && (pg == P_ENV || pg == P_LFO || pg == P_ARP))) {
                ui.page = (uint8_t)pg;                 /* the page stays (the drums have no ENV, LFO, ARP: HOME) */
                ui.prev_page = (uint8_t)pv;
                ui.page_t = 0;
            }
            ui.touched = -1;
        }
    }
    if ((e = enc(EN_PRESET)) != 0) {                   /* PRESETS: the instrument, the kits then the synths; */
        int c = inst_pend >= 0 ? inst_pend : inst_pos(), n = c + (e > 0 ? 1 : -1);   /* it changes when the knob rests */
        n = n < 0 ? 0 : n >= NINST ? NINST - 1 : n;
        if (inst_region(n) != inst_region(c))          /* 1.7: within the track (SELECT on HOME picks it) */
            n = c;
        inst_pend = (int8_t)n;
        inst_pend_t = plat_ms();
    }
    if (inst_pend >= 0)                                /* 1.7: at once */
        inst_apply();
    if ((e = enc(EN_ALGO)) != 0) {                     /* ALGORITHM: the flavor */
        int n = ui.flav[ui.mode] + (e > 0 ? 1 : -1);
        n = n < 0 ? 0 : n >= flav_num(ui.mode) ? flav_num(ui.mode) - 1 : n;
        if (n != ui.flav[ui.mode]) {
            user_req = 0;
            flav_shown[ui.mode == M_SYNTH] = 1;
            if (ui.mode == M_DRUM)
                drum_flavor(n);
            else {
                ui.flav[M_SYNTH] = (uint8_t)n;
                synth_preset_apply();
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
    int c, ph = view_ph(), b0 = bar0();
    for (c = 0; c < 16; c++) {
        int32_t x = 6 + c * 14 + (c >> 2) * 2;
        int on = sm_get(d->hit[veng(role)], b0 + c), ac = on && sm_get(d->accent, b0 + c);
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
static float decay_ms(int role)              /* how long a hit's picture lasts: the voice's DECAY */
{
    return 140.0f + pot01(kit_target(), veng(role), "Decay") * 700.0f;
}
static float fade(uint32_t age, float len)   /* 1 at the hit, falling to 0 at len ms (ease-out) */
{
    float u = 1.0f - (float)age / len;
    return u > 0.0f ? u * u : 0.0f;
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

/* ------------------------------------------------------------- the portraits --- */
/* One look for every screen, the user's picks (2026-12-09): HOME the instrument's machine (port_machine),
 * MUTE the LED meters (draw_mix), SYNTH the sounds' scenes (syn_scene) */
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

/* D: MACHINE. The instrument's own machine, abstracted: its layout in a few flat shapes, alive. The
 * knobs point where the voices' pots are, the faders sit at their levels, a hit lights its column,
 * the step buttons run with the playhead and glow on the selected voice's steps */
static void mknob(float cx, float cy, float r, float v, uint16_t ring, uint16_t ind)
{
    float a = 2.356f + v * 4.712f;                     /* 7 o'clock .. 5 o'clock */
    disc(cx, cy, r, ring);
    cv_line((int32_t)cx, (int32_t)cy, (int32_t)(cx + fm_cosf(a) * (r - 0.5f)), (int32_t)(cy + fm_sinf(a) * (r - 0.5f)), ind);
}
static float hitv(int role) { return muted(role) ? 0.0f : fade(hit_age(role), 160.0f); }

/* The machines keep the originals' layouts one to one (the user's call, 2026-12-11: recognised at a
 * glance), drawn flat in our own shapes: no logos, no photos. Knobs follow the voices' pots, faders
 * their levels, a hit lights its voice, the selected voice is pink, the keys run with the playhead */
static float bpm01(void) { return fm_clampf((seq.bpm - 60.0f) / 140.0f, 0.0f, 1.0f); }
static void cknob(float cx, float cy, float r, float v, uint16_t body, uint16_t cap, uint16_t ind)
{
    float a = 2.356f + v * 4.712f;
    disc(cx, cy, r, body);
    if (cap != body)
        disc(cx, cy, r - 1.4f, cap);
    cv_line((int32_t)cx, (int32_t)cy, (int32_t)(cx + fm_cosf(a) * (r - 0.3f)), (int32_t)(cy + fm_sinf(a) * (r - 0.3f)), ind);
}
static uint16_t vtint(int role, uint16_t base)          /* a voice's colour: selected pink, lit by a hit */
{
    if (role < 0)
        return base;
    if (muted(role))
        return blend(base, C_DIM, 10);
    return blend(role == ui.voice ? C_DRUM : base, C_ACT, (int)(hitv(role) * 12.0f));
}
static float vpot(int role, const char *p) { return role < 0 ? 0.7f : pot01(kit_target(), veng(role), p); }
static int kstep(int c) { return sm_get(drums()->hit[veng(ui.voice)], bar0() + c); }
/* 16 step keys: base colour per group of four, a LED over each (lit: the selected voice's steps) */
static void keys16(int32_t x0, float pitch, int32_t y, int32_t w, int32_t h, const uint16_t grp[4], uint16_t led_off, int ledh)
{
    int c, ph = view_ph();
    for (c = 0; c < 16; c++) {
        int32_t x = x0 + (int32_t)((float)c * pitch);
        int on = kstep(c);
        uint16_t k = grp[c >> 2];
        box(x, y, w, h, c == ph ? blend(k, C_ACT, 9) : k);
        cv_rect(x + w / 2 - 1, y + 2, 3, ledh, c == ph ? C_ACT : on ? RGB(255, 46, 36) : led_off);
    }
}

static void mach_808(void)
{
    /* columns as on the panel: AC BD SD LT MT HT RS CP CB CY OH CH; rows level, tone/tune, decay */
    static const int8_t role[12] = {-1, R_BD, R_SD, R_LT, R_MT, R_HT, R_RS, R_CP, R_X2, R_X1, R_OH, R_CH};
    static const uint8_t row2[12] = {0, 1, 1, 2, 2, 2, 0, 0, 0, 1, 0, 0};   /* 1 tone, 2 tune */
    static const uint8_t row3[12] = {0, 1, 1, 0, 0, 0, 0, 0, 0, 1, 1, 0};   /* decay / snappy */
    const uint16_t body = RGB(40, 36, 38), knob = RGB(14, 12, 14), cap = RGB(240, 176, 60), cream = RGB(232, 222, 192),
                   org = RGB(240, 104, 40), rule = RGB(78, 70, 72);
    const uint16_t grp[4] = {RGB(232, 62, 44), RGB(246, 138, 46), RGB(244, 214, 64), RGB(236, 234, 222)};
    int i;
    box(4, 2, 232, 82, body);
    rframe(7, 5, 46, 30, 2, org);                                   /* the write / select block, tempo below */
    cknob(19.5f, 15.5f, 5.0f, 0.3f, knob, knob, org);
    cknob(40.5f, 15.5f, 5.0f, (float)ui.voice / 10.0f, knob, knob, org);
    disc(22.0f, 46.0f, 9.0f, rule);
    cknob(22.0f, 46.0f, 7.5f, bpm01(), knob, knob, org);
    cknob(43.5f, 47.5f, 3.5f, 0.5f, knob, knob, cream);
    for (i = 0; i < 12; i++) {
        float cx = 62.5f + (float)i * 14.6f;
        int r = role[i];
        if (i)
            cv_rect((int32_t)(cx - 7.3f), 5, 1, 30, rule);
        if (r >= 0 && hitv(r) > 0.05f)
            box((int32_t)cx - 6, 5, 13, 30, dim(C_ACT, (int)(hitv(r) * 6.0f)));
        cknob(cx, 10.5f, 4.0f, vpot(r, "Level"), knob, vtint(r, cap), C_INK);
        if (row2[i])
            cknob(cx, 20.5f, 3.4f, vpot(r, row2[i] == 1 ? "Tone" : "Tune"), knob, C_INK, knob);
        else if (i >= 3 && i <= 7)
            cv_rect((int32_t)cx - 1, 25, 3, 5, knob);                /* the conga / clave switches */
        if (row3[i])
            cknob(cx, 29.5f, 3.4f, vpot(r, "Decay"), knob, C_INK, knob);
        box((int32_t)cx - 6, 36, 13, 5, vtint(r, cream));           /* the voice's label */
    }
    text_r(214, vc(&FONT_T, 42, 9), &FONT_T, "808", org);
    cv_rect(56, 51, 160, 1, org);
    cknob(226.5f, 46.5f, 5.0f, 0.75f, knob, knob, org);
    box(6, 55, 228, 28, RGB(116, 110, 106));                         /* the grey key strip */
    box(10, 62, 20, 15, cream);                                       /* start / stop */
    for (i = 0; i < 16; i += 2)                                       /* the scale bars */
        cv_rect(37 + (int32_t)((float)i * 11.0f), 57, 20, 2, RGB(150, 144, 140));
    for (i = 0; i < 16; i += 4)
        cv_rect(37 + (int32_t)((float)i * 11.0f), 60, 42, 1, RGB(150, 144, 140));
    keys16(37, 11.0f, 64, 9, 14, grp, RGB(90, 30, 26), 2);
    box(219, 62, 12, 15, cream);                                      /* tap */
}

static void mach_909(void)
{
    /* sections as on the panel (units of 13 px): accent 1, then two each: BD SD LT MT HT RS/CP HH CY */
    static const int8_t sec_role[9] = {-1, R_BD, R_SD, R_LT, R_MT, R_HT, R_CP, R_CH, R_X1};
    typedef struct { int8_t sec, col, row, role; const char *pot; } k9_t;
    static const k9_t K[] = {
        {0, 0, 1, -1, "Level"},
        {1, 0, 0, R_BD, "Tune"}, {1, 1, 0, R_BD, "Level"}, {1, 0, 1, R_BD, "Attack"}, {1, 1, 1, R_BD, "Decay"},
        {2, 0, 0, R_SD, "Tune"}, {2, 1, 0, R_SD, "Level"}, {2, 0, 1, R_SD, "Tone"}, {2, 1, 1, R_SD, "Snappy"},
        {3, 0, 0, R_LT, "Tune"}, {3, 1, 0, R_LT, "Level"}, {3, 0, 1, R_LT, "Decay"},
        {4, 0, 0, R_MT, "Tune"}, {4, 1, 0, R_MT, "Level"}, {4, 0, 1, R_MT, "Decay"},
        {5, 0, 0, R_HT, "Tune"}, {5, 1, 0, R_HT, "Level"}, {5, 0, 1, R_HT, "Decay"},
        {6, 0, 0, R_RS, "Level"}, {6, 1, 0, R_CP, "Level"},
        {7, 1, 0, R_CH, "Level"}, {7, 0, 1, R_CH, "Decay"}, {7, 1, 1, R_OH, "Decay"},
        {8, 0, 0, R_X1, "Level"}, {8, 1, 0, R_X2, "Level"}, {8, 0, 1, R_X1, "Tune"}, {8, 1, 1, R_X2, "Tune"},
    };
    const uint16_t body = RGB(204, 202, 194), navy = RGB(64, 72, 92), knob = RGB(36, 40, 56), org = RGB(250, 128, 40),
                   cream = RGB(238, 232, 210), line = RGB(160, 158, 150), key = RGB(228, 224, 210);
    const uint16_t grp[4] = {key, key, key, key};
    const float u = 13.1f, x0 = 9.0f;
    char t[8];
    int i;
    box(4, 2, 232, 82, body);
    for (i = 0; i < 9; i++) {                                         /* the section headers */
        float a = x0 + (i ? (float)(2 * i - 1) : 0.0f) * u, w = (i ? 2.0f : 1.0f) * u;
        int r = sec_role[i], hit = r >= 0 && (hitv(r) > 0.05f || (i == 6 && hitv(R_RS) > 0.05f) || (i == 7 && hitv(R_OH) > 0.05f) ||
                                             (i == 8 && hitv(R_X2) > 0.05f));
        int sel = r >= 0 && (r == ui.voice || (i == 6 && ui.voice == R_RS) || (i == 7 && ui.voice == R_OH) || (i == 8 && ui.voice == R_X2));
        cv_rect((int32_t)a, 4, (int32_t)w - 1, 3, hit ? C_ACT : sel ? C_DRUM : navy);
        cv_rect((int32_t)(a + w) - 1, 4, 1, 30, line);
    }
    for (i = 0; i < (int)(sizeof K / sizeof K[0]); i++) {
        float a = x0 + (K[i].sec ? (float)(2 * K[i].sec - 1) : 0.0f) * u;
        float cx = a + ((float)K[i].col + 0.5f) * u - 0.5f, cy = K[i].row ? 26.5f : 15.5f;
        int r = K[i].role;
        cknob(cx, cy, 4.0f, vpot(r, K[i].pot), r == ui.voice ? C_DRUM : knob, r == ui.voice ? C_DRUM : knob,
              hitv(r < 0 ? 0 : r) > 0.05f && r >= 0 ? C_ACT : org);
    }
    box(10, 39, 12, 11, cream);                                       /* start, stop, the tempo LEDs */
    box(25, 39, 12, 11, cream);
    box(41, 39, 26, 11, RGB(96, 14, 14));
    put_i(t, (int32_t)(seq.bpm + 0.5f));
    text_c(54, vc(&FONT_T, 39, 11), &FONT_T, t, RGB(255, 70, 50));
    cknob(80.5f, 44.5f, 6.0f, bpm01(), knob, knob, org);
    for (i = 0; i < 15; i++) {                                        /* track / pattern / mode keys */
        int32_t x = 94 + i * 7 + (i >= 4) * 4 + (i >= 8) * 4;
        box(x, 40, 5, 5, RGB(214, 196, 190));
        cv_rect(x + 2, 41, 1, 1, RGB(200, 60, 50));
    }
    cv_rect(94, 48, 26, 2, org);
    cv_rect(126, 48, 26, 2, org);
    cv_rect(158, 48, 40, 2, org);
    box(203, 39, 11, 11, cream);                                      /* enter / total accent */
    cknob(226.5f, 44.5f, 5.5f, 0.8f, knob, knob, org);
    rframe(8, 54, 22, 28, 2, line);                                   /* the left key block */
    for (i = 0; i < 6; i++)
        box(11 + (i & 1) * 9, 57 + (i >> 1) * 8, 6, 5, RGB(214, 210, 198));
    cv_rect(33, 55, 199, 2, navy);                                    /* the scale bars */
    cv_rect(33, 58, 199, 2, navy);
    cv_rect(33, 61, 199, 2, navy);
    keys16(34, 12.4f, 65, 10, 13, grp, RGB(70, 76, 96), 1);
    cv_rect(33, 80, 199, 2, navy);
}

static void mach_707(void)
{
    /* top: cartridge, the LCD with the beat as a grid, eleven faders and the volume; below: the keys */
    static const int8_t fad[11] = {-1, R_BD, R_SD, R_LT, R_MT, R_HT, R_RS, R_CP, R_CH, R_X1, R_X2};
    const dpart_t *d = drums();
    const uint16_t body = RGB(206, 204, 198), panel = RGB(190, 188, 182), dark = RGB(70, 70, 74), lcd = RGB(176, 184, 170),
                   org = RGB(242, 112, 44), line = RGB(150, 148, 142);
    const uint16_t grp[4] = {dark, dark, dark, dark};
    int r, c, ph = view_ph(), b0 = bar0();
    box(4, 2, 232, 82, body);
    cv_rect(6, 37, 228, 1, line);
    box(7, 5, 24, 30, panel);                                         /* the cartridge */
    box(12, 7, 9, 26, RGB(156, 158, 166));
    cv_rect(12, 30, 9, 3, RGB(40, 40, 44));
    box(34, 5, 72, 30, panel);                                        /* the LCD */
    box(37, 7, 66, 26, lcd);
    for (r = 0; r < NROLE; r++) {
        int on_r = r == ui.voice;
        cv_rect(39, 8 + r * 2, 7, 1, on_r ? C_DRUM : RGB(120, 128, 116));
        for (c = 0; c < 16; c++) {
            int on = sm_get(d->hit[veng(r)], b0 + c);
            cv_rect(48 + c * 3 + (c >> 2), 8 + r * 2, 2, 1,
                    on ? (on_r ? RGB(220, 40, 120) : RGB(34, 38, 34)) : c == ph ? RGB(120, 130, 116) : RGB(156, 164, 150));
        }
    }
    box(110, 5, 122, 30, RGB(214, 212, 206));                         /* the faders */
    rframe(110, 5, 122, 30, 2, line);
    for (r = 0; r < 12; r++) {
        int32_t x = 115 + r * 9 + (r == 11) * 3;
        int ro = r < 11 ? fad[r] : -1;
        float lv = r == 11 ? 0.8f : ro < 0 ? 0.7f : lvl(ro);
        cv_rect(x + 2, 8, 1, 23, RGB(60, 60, 64));
        box(x, 8 + (int32_t)((1.0f - lv) * 19.0f), 5, 4, r == 11 ? org : vtint(ro, RGB(64, 64, 70)));
    }
    box(9, 42, 11, 10, dark);                                         /* stop / start / shift */
    box(9, 56, 11, 10, dark);
    box(9, 70, 11, 9, dark);
    cv_rect(8, 80, 13, 2, org);
    for (c = 0; c < 12; c++) {                                        /* pattern, shuffle, tempo, play, group */
        static const uint8_t X[12] = {32, 39, 46, 53, 63, 72, 84, 91, 104, 111, 118, 125};
        box(X[c], 44, 5, 5, dark);
        if (c >= 8)
            cv_rect(X[c] + 1, 41, 3, 1, RGB(110, 110, 110));
    }
    cv_rect(63, 51, 14, 2, org);
    cv_rect(84, 51, 12, 2, org);
    cv_rect(104, 51, 26, 2, org);
    cv_rect(141, 41, 11, 2, org);                                     /* enter */
    box(141, 44, 11, 12, dark);
    disc(196.0f, 48.0f, 9.0f, line);
    cknob(196.0f, 48.0f, 7.5f, bpm01(), RGB(36, 36, 40), RGB(36, 36, 40), org);
    cv_rect(30, 58, 202, 2, RGB(90, 90, 94));                         /* the scale bars */
    cv_rect(30, 61, 202, 2, RGB(90, 90, 94));
    keys16(31, 12.6f, 65, 10, 14, grp, RGB(110, 110, 112), 1);
    cv_rect(30, 80, 202, 2, org);
}

static void mach_606(void)
{
    /* a small silver box: six level pots on top, tempo / instrument / mode / volume, the black key strip */
    static const int8_t pot[6] = {-1, R_BD, R_SD, R_LT, R_X1, R_CH};
    static const int8_t inst[8] = {-1, R_BD, R_SD, R_LT, R_HT, R_X1, R_OH, R_CH};   /* the selector's stops */
    const uint16_t body = RGB(198, 198, 200), knob = RGB(226, 226, 230), rim = RGB(84, 84, 90), blk = RGB(30, 30, 32),
                   key = RGB(150, 150, 154), line = RGB(150, 150, 154);
    const uint16_t grp[4] = {key, key, key, key};
    int i, stop = 0;
    box(30, 2, 180, 82, body);
    cv_rect(32, 22, 176, 1, line);
    cv_rect(72, 5, 1, 15, line);
    cv_rect(168, 5, 1, 15, line);
    for (i = 0; i < 3; i++)                                           /* the jacks */
        cv_rect(38 + i * 10, 8, 4, 1, rim);
    for (i = 0; i < 4; i++)
        cv_rect(174 + i * 9, 8, 4, 1, rim);
    for (i = 0; i < 6; i++) {
        float cx = 82.5f + (float)i * 15.6f;
        int r = pot[i];
        disc(cx, 13.5f, 5.6f, vtint(r, rim));
        cknob(cx, 13.5f, 4.4f, r < 0 ? 0.7f : lvl(r), knob, knob, rim);
    }
    for (i = 1; i < 8; i++)
        if (inst[i] == ui.voice)
            stop = i;
    disc(52.0f, 34.0f, 7.5f, rim);                                    /* tempo, instrument, mode, volume */
    cknob(52.0f, 34.0f, 6.3f, bpm01(), knob, knob, rim);
    for (i = 0; i < 8; i++) {
        float a = 2.356f + (float)i * 4.712f / 7.0f;
        disc(88.0f + fm_cosf(a) * 10.0f, 34.0f + fm_sinf(a) * 10.0f, 0.9f, i == stop ? C_DRUM : rim);
    }
    disc(88.0f, 34.0f, 7.5f, rim);
    cknob(88.0f, 34.0f, 6.3f, (float)stop / 7.0f, knob, knob, C_DRUM);
    disc(122.0f, 34.0f, 7.5f, rim);
    cknob(122.0f, 34.0f, 6.3f, ui.rec ? 0.0f : 0.25f, knob, knob, rim);
    text_c(160, vc(&FONT_T, 29, 10), &FONT_T, "606", rim);
    disc(194.0f, 34.0f, 7.0f, rim);
    cknob(194.0f, 34.0f, 5.8f, 0.8f, knob, knob, rim);
    box(32, 46, 176, 36, blk);                                        /* the black strip */
    rframe(34, 48, 24, 10, 2, line);
    box(39, 51, 14, 5, key);
    rframe(34, 60, 24, 20, 2, line);
    box(38, 64, 16, 12, key);
    rframe(182, 48, 24, 10, 2, line);
    box(187, 51, 14, 5, key);
    rframe(182, 60, 24, 20, 2, line);
    box(186, 64, 16, 12, key);
    for (i = 0; i < 16; i += 2)                                       /* the scale */
        cv_rect(62 + (int32_t)((float)i * 7.4f), 50, 12, 1, line);
    for (i = 0; i < 16; i += 4)
        cv_rect(62 + (int32_t)((float)i * 7.4f), 54, 26, 1, line);
    box(61, 58, 119, 20, body);
    keys16(62, 7.4f, 59, 6, 18, grp, RGB(90, 24, 22), 2);
}

static void mach_sp12(void)
{
    /* the light frame of navy panels: set-up, cassette, sync, sample; programming; performance with
     * eight faders over eight pads; master control with the LCD and the keypad */
    const uint16_t frame = RGB(52, 58, 70), face = RGB(220, 224, 234), navy = RGB(44, 56, 96), head = RGB(190, 196, 210),
                   blue = RGB(64, 124, 224), led = RGB(150, 30, 30), silver = RGB(206, 206, 212), padc = RGB(34, 38, 52);
    static const uint8_t TX[4] = {10, 54, 101, 122}, TW[4] = {41, 44, 18, 46};
    char t[8];
    int i;
    box(4, 2, 232, 82, frame);
    box(7, 4, 226, 78, face);
    for (i = 0; i < 4; i++) {                                         /* the top panels */
        box(TX[i], 14, TW[i], 17, navy);
        cv_rect(TX[i] + 1, 14, TW[i] - 2, 3, head);
        box(TX[i] + 3, 21, 5, 5, blue);
        disc((float)TX[i] + 5.5f, 19.5f, 0.9f, led);
        if (TW[i] > 30) {
            int j;
            for (j = 0; j < 4; j++)
                cv_rect(TX[i] + 12, 20 + j * 2, TW[i] - 16, 1, RGB(110, 120, 160));
        }
    }
    box(10, 33, 158, 11, navy);                                       /* programming */
    cv_rect(11, 33, 156, 2, head);
    for (i = 0; i < 9; i++)
        box(14 + (i ? 14 + i * 16 : 0), 37, 5, 5, i >= 1 && i <= 3 && hitv(7 + i) > 0.05f ? C_ACT : blue);
    box(10, 46, 158, 34, navy);                                       /* performance */
    cv_rect(11, 46, 156, 2, head);
    box(14, 52, 5, 5, blue);
    for (i = 0; i < 4; i++)
        disc(24.5f, 66.5f + (float)i * 3.0f, 0.9f, led);
    for (i = 0; i < 8; i++) {
        int32_t cx = 40 + i * 16;
        float lv = lvl(i), h = hitv(i);
        cv_rect(cx, 50, 1, 14, RGB(150, 156, 180));
        box(cx - 4, 50 + (int32_t)((1.0f - lv) * 11.0f), 9, 3, vtint(i, silver));
        box(cx - 5, 68 - (int32_t)(h * 1.5f), 11, 10, h > 0.05f ? blend(padc, C_ACT, (int)(h * 14.0f)) : padc);
        if (i == ui.voice)
            rframe(cx - 6, 67, 13, 12, 2, C_DRUM);
    }
    box(172, 14, 58, 52, navy);                                       /* master control */
    cv_rect(173, 14, 56, 3, head);
    for (i = 0; i < 4; i++)
        box(176 + i * 13, 32, 5, 4, blue);
    cknob(186.0f, 41.5f, 3.5f, 0.6f, RGB(20, 20, 24), RGB(20, 20, 24), C_INK);
    cknob(212.0f, 41.5f, 3.5f, 0.7f, RGB(20, 20, 24), RGB(20, 20, 24), C_INK);
    for (i = 0; i < 10; i++)
        box(190 + (i < 9 ? (i % 3) * 8 : 8), 47 + (i < 9 ? (i / 3) * 4 : 12), 5, 3, blue);
    box(172, 68, 58, 12, navy);                                       /* tap, run / stop, record */
    box(180, 71, 8, 7, padc);
    box(196, 71, 8, 7, padc);
    box(214, 71, 8, 7, RGB(200, 40, 40));
    crush_band(0, PORT_H, 1 + (int)((pot01(kit_target(), veng(0), "Drive") + pot01(kit_target(), veng(1), "Drive")) * 2.0f));
    box(9, 5, 52, 8, face);
    text_r(60, vc(&FONT_T, 5, 8), &FONT_T, "SP-12", navy);
    box(178, 19, 46, 11, RGB(30, 30, 34));                            /* the LCD: the tempo, readable over the grit */
    box(179, 20, 44, 9, RGB(170, 190, 120));
    put_i(t, (int32_t)(seq.bpm + 0.5f));
    text_c(201, vc(&FONT_T, 20, 9), &FONT_T, t, RGB(30, 40, 20));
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
    port_machine();                                    /* the instrument's machine */
    cv_rect(0, PORT_H + 1, 240, 1, C_LINE);
    cv_text(6, vc(&FONT_B, PORT_H + 4, 20), &FONT_B, ROLE_N[kit()][sel], C_INK);
    if (muted(sel) || ui.rec)
        text_r(234, vc(&FONT_XS, PORT_H + 4, 20), &FONT_XS, muted(sel) ? "MUTED" : "REC", muted(sel) ? C_WARN : C_REC);
    step_lane(124, sel, C_DRUM);
}

/* MUTE: every voice an LED meter, one look for every instrument; black keys mute */
/* 1.7: the MIXER: a strip per track (its level a fader in its knob's colour, its sound a meter beside it; muted: crossed
 * out), the drum voices under them as chips the black keys mute */
static uint16_t kc(int j);
static float ease(float x, float to, float rate);
static float sat(float x);
static void fbox(float x, float y, float w, float h, float r, uint16_t c, float a);
static void aline(float x0, float y0, float x1, float y1, uint16_t c, float a);
static void draw_mixer(void)
{
    static float pk[NTRACK];
    int i, bl;
    for (i = 0; i < NTRACK; i++) {
        int part = track_part(i), mu = synl()->mute >> i & 1u, me = i == track();
        float lv = (float)pget(T_MIX, part, MX_LEVEL) / 127.0f;
        float x = 8.0f + (float)i * 58.0f, h = 70.0f, y1 = 86.0f;
        float a = i == TR_DRUM ? fm_minf((float)eng_peak[part] / 16000.0f, 1.0f) : syn_lv01(i - 1);   /* 0..1 (1.8: the
                                                       * layers' raw level, up to 20000, drew a fader a million rows tall) */
        pk[i] = sat(ease(pk[i], mu ? 0.0f : sat(a), 10.0f));
        fbox(x, 10.0f, 50.0f, 92.0f, 6.0f, me ? dim(mode_col(), 4) : C_LINE, me ? 1.0f : 0.45f);
        fbox(x + 8.0f, y1 - h, 12.0f, h, 3.0f, C_BG, 1.0f);                     /* the fader's slot */
        fbox(x + 8.0f, y1 - h * lv, 12.0f, h * lv, 3.0f, mu ? C_DIM : kc(i), 1.0f);   /* its level */
        fbox(x + 26.0f, y1 - h * pk[i], 6.0f, h * pk[i], 2.0f, C_ACT, 1.0f);    /* its sound */
        text_c((int32_t)x + 25, 90, &FONT_T, TRACK_N[i], mu ? C_WARN : me ? C_INK : C_GRAY);
        if (mu) {
            text_c((int32_t)x + 25, vc(&FONT_XS, 40, 14), &FONT_XS, "MUTED", C_WARN);
            aline(x + 4.0f, 14.0f, x + 46.0f, 84.0f, C_WARN, 0.6f);
        }
        {   /* the white key that mutes it */
            char t[2] = {(char)('1' + i), 0};
            text_c((int32_t)x + 42, 12, &FONT_T, t, C_DIM);
        }
    }
    for (bl = 0; bl < NROLE; bl++) {                   /* the drum voices: black keys */
        int32_t cx = 12 + bl * 21;
        int mu = muted(bl);
        box(cx - 9, 112, 19, 13, mu ? C_LINE : dim(C_ACT, 10));
        text_c(cx, vc(&FONT_T, 112, 13), &FONT_T, ROLE_S[kit()][bl], mu ? C_WARN : C_ONFILL);
    }
}

/* EDIT on a drum: the voice as its shape, each knob a part of the picture in the knob's colour, so what a
 * turn changes is plain. TUNE its size (a bigger drum sounds lower), DECAY the echoes round it (more and
 * slower to fade, the longer it rings), and the third and fourth by what they are: TONE soft and hazy
 * (dark) to crisp and lit (bright), ATTACK the spikes of its click, DRIVE a frayed edge, SNAPPY the
 * snare's wires rattling across it, P.DPTH the pitch's drop (arrows), TAIL a far, faint ring */
static void sc_clock(void);
static void focus_run(void);
static uint16_t kc(int j);
static float kz(int j);
static float kvis(int j, float v);
static float sat(float x);
static uint16_t sfade(uint16_t c, float a);
static uint16_t mixc(uint16_t a, uint16_t b, float t);
static void echoes(float cx, float cy, float r0, float gap, float len, float sy, uint16_t c, float a);
static void aline(float x0, float y0, float x1, float y1, uint16_t c, float a);
static float sc_dt, sc_lt;
static void draw_drum_edit(void)
{
    int sel = ui.voice, j;
    knob_t k[4];
    float val[4] = {0.5f, 0.5f, 0.5f, 0.5f}, h = hit_of(sel), r;
    const char *nm[4] = {0, 0, 0, 0};
    const float cx = 66.5f, cy = 69.5f;
    sc_clock();
    focus_run();
    sc_lt += sc_dt * sat(h * 3.0f);                    /* the echoes drift out while it sounds */
    page_knobs(k);
    for (j = 0; j < 4; j++)
        if (k[j].kind == K_PARAM) {
            const x0x_param_t *d = engine_param(k[j].t, k[j].v, k[j].i);
            nm[j] = d->name;
            val[j] = d->max ? (float)pget(k[j].t, k[j].v, k[j].i) / (float)d->max : 0.5f;
        }
    r = (24.0f - val[0] * 12.0f) * kz(0) * 0.85f + h * 5.0f;   /* TUNE: low is big */
    echoes(cx, cy, r + 5.0f, (54.0f - r - 5.0f) / 7.0f, val[1], 1.0f, kc(1), 0.8f);   /* DECAY */
    for (j = 2; j < 4; j++) {
        float x = val[j], vis = kvis(j, x);
        uint16_t c = kc(j);
        int q;
        if (!nm[j])
            continue;
        if (same_ci(nm[j], "Tone")) {
            float soft = 1.0f - x;
            if (soft > 0.05f) {
                disc(cx, cy, r + soft * 9.0f * kz(j), sfade(c, soft * 0.16f));
                disc(cx, cy, r + soft * 4.5f * kz(j), sfade(c, soft * 0.24f));
            }
        } else if (same_ci(nm[j], "Attack")) {
            for (q = 0; q < 12; q++) {
                float a = (float)q * 0.5236f, l = r + 3.0f + x * 14.0f * kz(j) * (q & 1 ? 0.6f : 1.0f);
                aline(cx + fm_cosf(a) * (r + 3.0f), cy + fm_sinf(a) * (r + 3.0f), cx + fm_cosf(a) * l, cy + fm_sinf(a) * l, c, vis);
            }
        } else if (same_ci(nm[j], "Drive")) {
            float px = 0.0f, py = 0.0f;
            for (q = 0; q <= 60; q++) {
                float a = (float)q / 60.0f * FM_TWO_PI, fr = x * 4.5f * kz(j) * fm_sinf(a * 11.0f + sc_lt * 4.0f) * (0.6f + h);
                float px1 = cx + fm_cosf(a) * (r + 4.0f + fr), py1 = cy + fm_sinf(a) * (r + 4.0f + fr);
                if (q)
                    aline(px, py, px1, py1, c, vis);
                px = px1;
                py = py1;
            }
        } else if (same_ci(nm[j], "Snappy")) {
            int n = 1 + (int)(x * 6.0f);
            for (q = 0; q < n; q++) {
                float yy = cy - r * 0.6f + (float)q * (r * 1.2f / (float)(n > 1 ? n - 1 : 1)), xx;
                for (xx = cx - r - 6.0f; xx < cx + r + 6.0f; xx += 3.0f)
                    disc(xx, yy + h * 1.5f * fm_sinf(xx * 1.3f + sc_lt * 30.0f), 0.9f * kz(j), sfade(c, vis * 0.9f));
            }
        } else if (same_ci(nm[j], "P.Dpth")) {
            int n = 1 + (int)(x * 4.0f);
            for (q = 0; q < n; q++) {
                float yy = cy - 12.0f + (float)q * 7.0f, qa = 1.0f - (float)q / (float)(n + 1);
                fill_tri(cx + r + 6.0f, yy, cx + r + 16.0f, yy, cx + r + 11.0f, yy + 5.0f, c, (uint32_t)(16.0f * vis * qa));
            }
        } else if (same_ci(nm[j], "Tail")) {
            circle(cx, cy, fm_minf(r + 8.0f + x * 40.0f, 56.0f), sfade(c, vis * 0.7f));
        }
    }
    voice_shape(sel, cx, cy, r, mixc(kc(0), C_ACT, h));
    for (j = 2; j < 4; j++)                            /* TONE: a bright one is crisp and lit on top */
        if (nm[j] && same_ci(nm[j], "Tone") && val[j] > 0.05f)
            disc(cx - r * 0.3f, cy - r * 0.35f, r * 0.3f, sfade(mixc(kc(j), C_INK, 0.5f), val[j] * 0.7f));
    {                                                 /* a long name (CLOSED HAT) a size down, so it fits */
        const felucca_font_t *f = tw(&FONT_M, ROLE_N[kit()][sel]) <= 104 ? &FONT_M : &FONT_B;
        cv_text(132, vc(f, 34, 26), f, ROLE_N[kit()][sel], C_INK);
    }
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
    const dpart_t *d = drums();
    int r, c, ph = view_ph(), b0 = bar0(), mute_pg = ui.page == P_MUTE;
    if (ph >= 0)
        box(27 + ph * 13 + (ph >> 2) - 1, 2, 13, MAIN_H - 4, dim(C_ACT, 3));
    if (bars() > 1) {                                  /* the bars over the grid: the one shown lit, the one playing mint */
        int n = bars(), w = 214 / n, i, pb = seq.playing ? eng_step[TRK_DRUM + kit()] / 16 : -1;
        for (i = 0; i < n; i++)
            box(26 + i * w + 1, 0, w - 3, 3, i == pb ? C_ACT : i == ui.bar ? C_DRUM : C_LINE);
    }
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
            int on = sm_get(d->hit[veng(r)], b0 + c);
            if (on) {                                  /* 1.7: as loud as it is tall, nudged as far as it is moved */
                uint16_t f = c == ph && !mu ? C_ACT : rc;
                uint32_t sxv = *dx(kit(), veng(r), b0 + c);
                int vh = (sxv & 15u) ? 2 + (int)(sxv & 15u) * 7 / 16 : 9, nu = (int)(sxv >> 4 & 15u);
                nu = nu >= 8 ? nu - 16 : nu;
                box(x + nu * 13 / 16, y + 10 - vh, 11, vh, dim(f, sel ? 16 : 11));
                if (nu)                                /* the grid's place, faint, where it would be */
                    cv_rect(x + 4, y + 10, 3, 1, f);
            } else
                cv_rect(x + 4, y + 5, 3, 1, (c & 3) ? C_LINE : C_DIM);
        }
        if (sel && !mute_pg)
            rframe(25, y - 1, 214, 13, 3, dim(C_DRUM, 9));
        if (sel && !mute_pg && step_held() && hold_st >= b0 && hold_st < b0 + 16) {   /* the step held */
            int hc = hold_st - b0;
            rframe(27 + hc * 13 + (hc >> 2) - 3, y - 2, 17, 15, 3, C_INK);
        }
    }
}


/* the synth's SEQ: its notes as a roll, a column per step of the bar shown, higher notes higher, each as long as it
 * sounds; the range follows the notes (at least an octave); the playhead's column lit, its notes mint */
static void draw_syn_seq(void)
{
    const synpart_t *sp = synp();
    int c, j, st, ph = view_ph(), b0 = bar0(), n = bars() * 16, lo = 127, hi = 0;
    char t[8];
    int L, olo = 127, ohi = 0;
    for (st = 0; st < n; st++)
        for (j = 0; j < SYNP_N; j++)
            if (sp->note[st][j]) {
                lo = sp->note[st][j] < lo ? sp->note[st][j] : lo;
                hi = sp->note[st][j] > hi ? sp->note[st][j] : hi;
            }
    for (L = 0; L < NLAYER; L++)                       /* 1.7: the range takes in the other layers' notes too */
        for (st = 0; st < n && L != layer(); st++)
            for (j = 0; j < SYNP_N; j++)
                if (synp_of(L)->note[st][j]) {
                    olo = synp_of(L)->note[st][j] < olo ? synp_of(L)->note[st][j] : olo;
                    ohi = synp_of(L)->note[st][j] > ohi ? synp_of(L)->note[st][j] : ohi;
                }
    if (hi >= lo && ohi >= olo) {
        lo = olo < lo ? olo : lo;
        hi = ohi > hi ? ohi : hi;
    }
    if (ph >= 0)
        box(27 + ph * 13 + (ph >> 2) - 1, 6, 13, MAIN_H - 8, dim(C_ACT, 3));
    if (bars() > 1) {
        int nb = bars(), w = 214 / nb, i, pb = seq.playing ? eng_step[TRK_DRUM + kit()] / 16 : -1;
        for (i = 0; i < nb; i++)
            box(26 + i * w + 1, 0, w - 3, 3, i == pb ? C_ACT : i == ui.bar ? syn_col() : C_LINE);
    }
    for (c = 0; c < 16; c++)                           /* the steps' feet */
        cv_rect(27 + c * 13 + (c >> 2) + 4, MAIN_H - 6, 3, 1, (c & 3) ? C_LINE : C_DIM);
    if (step_held() && hold_st >= b0 && hold_st < b0 + 16)   /* 1.7: the step held */
        rframe(27 + (hold_st - b0) * 13 + ((hold_st - b0) >> 2) - 2, 4, 15, MAIN_H - 8, 3, C_INK);
    if (!sedit && sedit_pos >= b0 && sedit_pos < b0 + 16) {   /* the step chosen (REC edits it) */
        int c0 = sedit_pos - b0;
        rframe(27 + c0 * 13 + (c0 >> 2) - 2, 4, 15, MAIN_H - 8, 3, dim(C_REC, 8));
    }
    if (sedit && sedit_pos >= b0 && sedit_pos < b0 + 16) {   /* STEP EDIT: where the notes go, as long as LENGTH */
        int c0 = sedit_pos - b0, c1 = c0 + sedit_len > 16 ? 16 : c0 + sedit_len;
        int32_t x0 = 27 + c0 * 13 + (c0 >> 2) - 2, x1 = 27 + (c1 - 1) * 13 + ((c1 - 1) >> 2) + 13;
        box(x0, 4, x1 - x0, MAIN_H - 8, dim(C_REC, 3));
        rframe(x0, 4, x1 - x0, MAIN_H - 8, 3, C_REC);
    }
    if (hi < lo) {
        text_c(132, vc(&FONT_XS, 50, 14), &FONT_XS, sedit ? "PRESS KEYS: THEY ADD UP" : "NO NOTES YET", C_GRAY);
        text_c(132, vc(&FONT_XS, 68, 14), &FONT_XS, sedit ? "ON THE STEP MARKED" : "REC: PLAYING RECORD, STOPPED EDIT", C_DIM);
        return;
    }
    if (hi - lo < 12) {                                /* at least an octave, the notes in its middle */
        int pad = 12 - (hi - lo);
        lo -= pad / 2;
        hi = lo + 12;
    }
    {
        const int32_t top = 10, bot = MAIN_H - 12;
        float row = (float)(bot - top) / (float)(hi - lo + 1);
        int32_t rh = (int32_t)row < 3 ? 3 : (int32_t)row > 9 ? 9 : (int32_t)row;
        put_note(t, hi);
        cv_text(2, vc(&FONT_T, top - 2, 10), &FONT_T, t, C_GRAY);
        put_note(t, lo);
        cv_text(2, vc(&FONT_T, bot - 9, 10), &FONT_T, t, C_GRAY);
        {                                              /* 1.7: the other layers' notes faintly behind, as
                                                        * thin lines */
            for (L = 0; L < NLAYER; L++) {
                const synpart_t *op = synp_of(L);
                if (L == layer())
                    continue;
                for (st = 0; st < n; st++)
                    for (j = 0; j < SYNP_N; j++) {
                        int nt = op->note[st][j], l = op->len[st][j] < 1 ? 1 : op->len[st][j], c0 = st - b0, c1 = c0 + l;
                        int32_t x0, x1, y;
                        if (!nt || nt < lo || nt > hi || c1 <= 0 || c0 >= 16)
                            continue;
                        c0 = c0 < 0 ? 0 : c0;
                        c1 = c1 > 16 ? 16 : c1;
                        x0 = 27 + c0 * 13 + (c0 >> 2);
                        x1 = 27 + (c1 - 1) * 13 + ((c1 - 1) >> 2) + 11;
                        y = bot - (int32_t)((float)(nt - lo + 1) * row + 0.5f) + (int32_t)row / 2;
                        rframe(x0, y - rh / 2, x1 - x0, rh, 2, C_DIM);
                    }
            }
        }
        for (st = 0; st < n; st++)                     /* notes from earlier bars reach into this one too */
            for (j = 0; j < SYNP_N; j++) {
                int nt = sp->note[st][j], l = sp->len[st][j] < 1 ? 1 : sp->len[st][j], c0 = st - b0, c1 = c0 + l;
                int32_t x0, x1, y;
                uint16_t col;
                if (!nt || c1 <= 0 || c0 >= 16)
                    continue;
                c0 = c0 < 0 ? 0 : c0;
                c1 = c1 > 16 ? 16 : c1;
                x0 = 27 + c0 * 13 + (c0 >> 2);
                x1 = 27 + (c1 - 1) * 13 + ((c1 - 1) >> 2) + 11;
                y = bot - (int32_t)((float)(nt - lo + 1) * row + 0.5f) + (int32_t)(row - (float)rh) / 2;
                col = ph >= 0 && ph >= c0 && ph < c1 ? C_ACT : st - b0 == c0 ? syn_col() : dim(syn_col(), 10);
                {                                      /* 1.7: nudged as far as it is moved, as bright as loud */
                    uint32_t sxv = *sx(layer(), st);
                    int nu = (int)(sxv >> 4 & 15u);
                    nu = nu >= 8 ? nu - 16 : nu;
                    if (st - b0 == c0) {
                        x0 += nu * 13 / 16;
                        x1 += nu * 13 / 16;
                    }
                    if (sxv & 15u)
                        col = dim(col, 4 + (int)(sxv & 15u) * 12 / 16);
                }
                box(x0, y, x1 - x0, rh, col);
            }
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
static float syn_p01(int sp)
{
    const sparam_t *q = sparam(sflav()->eng, sp);
    int m = q->hi - q->lo;
    return m ? (float)(ui.syn[sp] - q->lo) / (float)m : 0.0f;
}
static float syn_level(void) { return syn_lv01(layer()); }   /* the layer played's own, not the others' */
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
        box(4, 4, tw(&FONT_M, t) + 12, 28, ui.note || ui.keys ? syn_col() : dim(syn_col(), 6));
        cv_text(10, vc(&FONT_M, 4, 28), &FONT_M, t, C_ONFILL);
    } else {                                          /* on a patch of ground: a scene's lines stop short of it */
        rbox(2, 3, tw(&FONT_XS, inst_name(M_SYNTH)) + 8, 17, 4, C_BG);
        cv_text(6, 6, &FONT_XS, inst_name(M_SYNTH), C_GRAY);
    }
    put_i(put_s(t, "OCT "), ui.oct);
    rbox(234 - tw(&FONT_XS, t) - 4, 3, tw(&FONT_XS, t) + 8, 17, 4, C_BG);
    text_r(234, 6, &FONT_XS, t, ui.oct ? C_HI : C_DIM);
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
/* ---- SYNTH scenes: every sound its own picture, as the OP-1's engines have (the user's picks,
 * 2026-12-09: REESE and STRINGS pictured as what they do, RHODES, ORGAN and BELL as the instrument).
 * The knobs are in the picture: each knob's part is drawn in its colour, and while a knob turns its part
 * lights up and grows and the rest steps back, so what it changes is plain. Keyed instruments are coupled
 * one to one: a key always moves its own tine, a note always its own bell.
 * Smoothness rules (the frame rate falls from 60 to 15 a second as the audio gets busy): everything moves
 * by the clock, not by the frame (sc_dt, ease); nothing snaps to whole pixels (antialiased, subpixel
 * primitives); nothing pops in or out (parts fade); knob values and the level glide; and nothing moves
 * faster than a few times a second, so no frame rate can alias it: a vibration is drawn as its blur.
 * ---- */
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
/* how alive a scene is (0..1): it moves with the sound (as loud as it plays, while a key is held) and
 * shows a knob's effect while the knob turns; with nothing playing it rests (eased, so it slows down
 * and wakes up rather than stopping dead). sc_ldt is the frame's time at that pace. A scene's calm motion
 * (an orbit, a rotor, a slow drift) may run on the wall clock; what looks like sound (a vibrating wave,
 * a string, a cone) runs on sc_lt, so a scene never looks as if it should be heard when it is silent */
static float sc_live, sc_ldt, sc_lt;   /* sc_lt: a clock that runs only while the scene lives */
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
#ifdef X0X_HOST
uint32_t ui_fbox_px;
#endif
static void fbox(float x, float y, float w, float h, float r, uint16_t c, float a)
{
    int32_t px, py, x0 = (int32_t)fm_floorf(x), x1 = (int32_t)fm_floorf(x + w), y0 = (int32_t)fm_floorf(y), y1 = (int32_t)fm_floorf(y + h);
    float hx = w * 0.5f, hy = h * 0.5f, cx = x + hx, cy = y + hy;
    r = fm_minf(r, fm_minf(hx, hy));
    if (a <= 0.0f || !(w > 0.0f) || !(h > 0.0f) || x > 240.0f || y > 240.0f || x + w < 0.0f || y + h < 0.0f)
        return;
    x0 = x0 < 0 ? 0 : x0;                              /* 1.8: only what is on the screen (a wild size cost seconds) */
    y0 = y0 < 0 ? 0 : y0;
    x1 = x1 > 239 ? 239 : x1;
    y1 = y1 > 239 ? 239 : y1;
#ifdef X0X_HOST
    ui_fbox_px += (uint32_t)((y1 - y0 + 1) * (x1 - x0 + 1));   /* (the tests: what a frame's boxes cost) */
#endif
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
/* a time knob (DECAY, RELEASE, GLIDE) as echoes, the way a delay is often drawn: soft see-through rings
 * round (cx, cy), more of them and fading slower the longer it is (len 0..1); sy squashes them (1 round,
 * small: ripples on a floor). They drift outward only while the scene lives, so at rest they stand */
static void echoes(float cx, float cy, float r0, float gap, float len, float sy, uint16_t c, float a)
{
    float n = 1.0f + len * 6.0f, mv = fm_fmodf_pos(sc_lt * 0.5f, 1.0f);
    int k;
    for (k = (int)sc_ceil(n); k >= 0; k--) {
        float f = (float)k + mv, r = r0 + f * gap, q = 1.0f - f / (n + 1.0f), al;
        if (q <= 0.0f)
            continue;
        al = a * q * q * (k ? 1.0f : mv);                /* the newest fades in as it leaves */
        ellipse(cx, cy, r, r * sy, c, al);
        ellipse(cx, cy, r + 1.2f, (r + 1.2f) * sy, c, al * 0.35f);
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
                shown[j].a = ease(shown[j].a, shown[j].n == (ui.last_note ? ui.last_note : 60) && !c ? 0.5f : 0.0f, rel);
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
    if (!c) {                                            /* rest: the last note (or middle C), faint */
        int f = -1, rn = ui.last_note ? ui.last_note : 60;
        for (j = 0; j < NSHOW; j++)
            if (shown[j].n == rn && shown[j].a > 0.0f)
                f = j;
        if (f < 0) {
            int low = 0;
            for (j = 1; j < NSHOW; j++)
                if (shown[j].a < shown[low].a)
                    low = j;
            shown[low].n = (uint8_t)rn;
            shown[low].a = 0.02f;
            f = low;
        }
        shown[f].a = ease(shown[f].a, 0.5f, 4.0f);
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
    float p1 = 0.0f, p2 = 0.0f, ga, sep;
    int32_t x;
    int k, harm = (int)sc_ceil(hf);
    cy = ease(cy, target, 18.0f / (1.0f + v[3] * 14.0f));
    gy = ease(gy, cy, 5.0f);
    dph = fm_fmodf_pos(dph + sc_ldt * v[0] * 4.5f, FM_TWO_PI);   /* DETUNE: how fast they drift apart... */
    sep = sat(v[0] * 6.0f);                              /* ...and none at 0: one strand */
    ga = sat(fm_maxf(fm_fabsf(gy - cy) / 6.0f, kfoc[3]));
    if (ga > 0.01f)                                      /* GLIDE: the ghost behind */
        for (x = 12; x < 228; x += 3)
            disc((float)x, gy + 9.0f * fm_sinf((float)x * 0.045f - sc_lt * 3.0f), 1.2f * kz(3), sfade(kc(3), ga));
    for (x = 12; x < 228; x++) {
        float th = (float)x * 0.045f - sc_lt * 3.0f, y1 = 0.0f, y2 = 0.0f;
        for (k = 1; k <= harm; k++) {
            float wk = fm_minf(1.0f, hf - (float)(k - 1)) / (float)k;   /* the top partial fades in */
            y1 += fm_sinf(th * (float)k) * wk;
            y2 += fm_sinf((th + dph * sep) * (float)k) * wk;
        }
        y1 = cy - y1 * amp * 0.7f;
        y2 = cy - y2 * amp * 0.7f;
        if (x > 12) {
            wcol(x, p2, y2, w, mixc(kc(1), C_BG, 0.4f), 1.0f);
            wcol(x, p1, y1, w, kc(1), 1.0f);
            if (sep > 0.05f && (p1 - p2) * (y1 - y2) <= 0.0f) {   /* DETUNE: where the strands cross */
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
        sway = amp * 0.35f * fm_sinf(sc_lt * 3.0f + (float)k * 1.7f);   /* slow, so it never strobes */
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
        amp = (5.0f + lv * 16.0f) * a * fm_sinf(sc_lt * 5.0f + (float)j);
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
 * BRIGHT the mallet's sparks (a hard mallet: bright; it travels to the tube it strikes), FEEDBK the shimmer on the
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
        sw = v[3] * 0.05f * kz(3) * fm_sinf(t * 2.2f + (float)k * 0.7f) + ring * 0.06f * fm_sinf(sc_lt * 6.0f + (float)k);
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
        if (kvis(0, v[0]) > 0.01f) {                     /* BRIGHT: the hard mallet sparks, more the brighter */
            int q;
            for (q = 0; q < 6; q++) {
                float sa = (float)q * 1.047f + 0.4f, sl = 6.0f + v[0] * 9.0f * kz(0) * (0.7f + 0.3f * mhit);
                aline(mx + fm_cosf(sa) * 6.0f, my + fm_sinf(sa) * 6.0f, mx + fm_cosf(sa) * sl, my + fm_sinf(sa) * sl, kc(0), kvis(0, v[0]) * 0.85f);
            }
        }
        disc(mx, my, 4.5f * kz(0), mixc(kc(0), C_INK, v[0] * 0.5f));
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
        float ph = sc_lt * 0.6f + (float)k * 0.25f, f = ph - fm_floorf(ph), rr = 20.0f + f * 70.0f;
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
            float a = (float)q / 90.0f * FM_TWO_PI, fr = drv * 3.0f * fm_sinf(a * 13.0f + sc_lt * 3.0f) * (0.3f + lv);
            float x = cx + fm_cosf(a) * (40.0f + fr), y = cy + fm_sinf(a) * (40.0f + fr);
            if (q)
                thick(px, py, x, y, 3.0f * kzp(SP_E6), kcp(SP_E6, C_GRAY));
            px = x;
            py = y;
        }
    }
    echoes(cx, cy, 50.0f, 5.0f, dec, 0.8f, kcp(SP_DEC, C_SYNTH), 0.55f);   /* DECAY: echoes round the woofer */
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
    echoes(cx, cy, 14.0f + ex, 3.0f, rel, 1.0f, kcp(SP_REL, C_SYNTH), 0.6f);   /* RELEASE: echoes round the cap */
    disc(cx, cy, 11.0f + ex, mixc(sfade(C_INK, 0.25f), kcp(SP_REL, C_SYNTH), glow));
    if (kidx(SP_GLIDE) >= 0) {                           /* GLIDE: an arrow, the pitch bending */
        float gl = svp(SP_GLIDE), d = fm_minf(age / (40.0f + gl * 400.0f), 1.0f);
        uint16_t c = kcp(SP_GLIDE, C_GRAY);
        d = 1.0f - (1.0f - d) * (1.0f - d);
        int k;
        for (k = (int)sc_ceil(1.0f + gl * 5.0f); k >= 1; k--) {   /* GLIDE: the bend's echoes, longer the slower */
            float q = 1.0f - (float)k / (2.0f + gl * 5.0f), yy = 40.0f + 40.0f * d - (float)k * 7.0f;
            if (q > 0.0f && yy > 34.0f)
                fill_tri(191.0f, yy, 201.0f, yy, 196.0f, yy + 6.0f, c, (uint32_t)(16.0f * q * q * 0.7f));
        }
        thick(196.0f, 40.0f, 196.0f, 40.0f + 40.0f * d, 2.0f * kzp(SP_GLIDE), c);
        fill_tri(190.0f, 40.0f + 40.0f * d, 202.0f, 40.0f + 40.0f * d, 196.0f, 48.0f + 40.0f * d, c, 16);
    }
}

/* ACID: a drop of liquid that squelches. CUTOFF its size, RESO the spikes on its skin, ENV MOD how hard
 * it pops on each note, DECAY how fast it settles again */
static void sc_acid(const float *v, float lv, float t)
{
    float age = (float)(plat_ms() - ui.note_t), pop = fm_expf(-age / (40.0f + v[3] * 600.0f)) * v[2];
    float r0 = 14.0f + v[0] * 26.0f + pop * 18.0f + lv * 4.0f, pa = sat(fm_maxf(fm_maxf(kfoc[2], pop * 3.0f), kvis(2, v[2]) * 0.5f));
    const float cx = 120.0f, cy = 64.0f;
    float px = 0.0f, py = 0.0f;
    int q;
    if (pa > 0.01f)
        circle(cx, cy, r0 + 4.0f + v[2] * 12.0f + pop * 8.0f, sfade(kc(2), pa));   /* ENV MOD: how far it pops */
    echoes(cx, 104.0f, 26.0f, 9.0f, v[3], 0.16f, kc(3), 0.75f);                   /* DECAY: ripples on the floor */
    kglow(cx, cy, r0, 0);
    disc(cx, cy, r0, mixc(C_BG, kc(0), 0.42f));
    for (q = 0; q <= 120; q++) {
        float a = (float)q / 120.0f * FM_TWO_PI, wob = 2.0f * fm_sinf(a * 3.0f + sc_lt * 2.5f) + 1.5f * fm_sinf(a * 5.0f - sc_lt * 2.0f);
        float sp = v[1] * (6.0f + pop * 8.0f) * fm_maxf(0.0f, fm_sinf(a * 9.0f + sc_lt * 1.5f));
        float rr = r0 + wob, x = cx + fm_cosf(a) * rr, y = cy + fm_sinf(a) * rr;
        if (q)
            thick(px, py, x, y, 2.4f * kz(0), kc(0));
        if (sp > 0.3f && (q & 1))                                                 /* RESO: the spikes */
            aline(x, y, cx + fm_cosf(a) * (rr + sp), cy + fm_sinf(a) * (rr + sp), kc(1), sat(sp / 2.0f));
        px = x;
        py = y;
    }
    if (pop > 0.02f) {                                                            /* DECAY: the ripple settling, under it */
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
    {                                                    /* GLIDE: the planet's echoes, the slide it leaves */
        int k;
        float n = 1.0f + v[2] * 5.0f;
        for (k = (int)sc_ceil(n); k >= 1; k--) {
            float q = 1.0f - (float)k / (n + 1.0f);
            ellipse(cx, gy + (float)k * 5.0f, 11.0f - (float)k * 0.5f, 11.0f - (float)k * 0.5f, kc(2), q * q * 0.8f * kvis(2, v[2]));
        }
    }
    ellipse(cx, gy, orb, orb * 0.5f, kc(0), 0.5f);
    for (m = 0; m < 3; m++) {
        float a = t * (1.2f + (float)m * 0.4f) + (float)m * 2.094f, rr = orb + v[1] * 6.0f * fm_sinf(t * 4.0f + (float)m);
        float mx = cx + fm_cosf(a) * rr, my = gy + fm_sinf(a) * rr * 0.5f;
        int k;
        for (k = (int)sc_ceil(tl); k >= 1; k--) {       /* RELEASE: the trail */
            float aa = a - (float)k * 0.22f, fa = fm_minf(1.0f, tl + 1.0f - (float)k) * (1.0f - (float)k / (tl + 1.0f)) * 0.7f;
            disc(cx + fm_cosf(aa) * rr, gy + fm_sinf(aa) * rr * 0.5f, 2.6f - (float)k * 0.15f, sfade(kc(3), fa));
        }
        kglow(mx, my, 5.0f, 1);
        disc(mx, my, 4.0f * kz(0), kc(0));
        disc(mx, my, 1.6f * kz(1), sfade(kc(1), kvis(1, v[1])));
        if (kvis(1, v[1]) > 0.01f) {                     /* FEEDBK: the moon gets rough, spikes round it */
            int q;
            for (q = 0; q < 8; q++) {
                float sa = (float)q * 0.785f + a, sl = 5.0f + v[1] * 6.0f * (0.6f + 0.4f * fm_sinf(sc_lt * 7.0f + (float)q * 2.1f));
                aline(mx + fm_cosf(sa) * 5.0f, my + fm_sinf(sa) * 5.0f, mx + fm_cosf(sa) * sl, my + fm_sinf(sa) * sl, kc(1), kvis(1, v[1]) * 0.8f);
            }
        }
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
                    float r = 12.0f * (1.0f + lv * 0.3f) * (c ? 0.7f : 1.0f), yy = y0 + off * 0.5f + breath;
                    float soft = 1.0f - v[0];                    /* CUTOFF: dull is soft and hazy, bright crisp and lit */
                    if (!c && soft > 0.05f) {
                        disc(x, yy, r + soft * 7.0f * kz(0), sfade(col, la * soft * 0.12f));
                        disc(x, yy, r + soft * 3.5f * kz(0), sfade(col, la * soft * 0.18f));
                    }
                    disc(x, yy, r, sfade(col, la * (c ? 0.22f : 0.42f - soft * 0.12f)));
                    if (!c) {
                        disc(x - r * 0.25f, yy - r * 0.3f, r * 0.55f, sfade(mixc(col, C_INK, v[0] * 0.5f), la * (0.12f + v[0] * 0.4f)));   /* its lit top */
                        circle(x, yy, r, sfade(kc(1), la * kvis(1, v[1]) * (0.25f + v[1] * 0.6f)));
                    }
                }
            } else {                                     /* streaks, wrapping out of sight */
                for (b = 0; b < 12; b++) {
                    float x = fm_fmodf_pos((float)b * 28.0f + drift * 4.0f + (float)j * 23.0f, 336.0f) - 60.0f;
                    float len = 22.0f, yy = y0 + off * 0.4f + breath * fm_sinf(x * 0.03f);
                    {                                    /* CUTOFF: bright a thin, sharp streak, dull a wide haze */
                        float hgt = (1.6f + (1.0f - v[0]) * 4.5f) * (c ? 1.0f : kz(0));
                        fbox(x, yy - hgt * 0.5f, len, hgt, hgt * 0.5f, col, la * (c ? 0.4f : 0.35f + v[0] * 0.65f));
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
    {                                                    /* at rest: the string, its bends (CUTOFF) and pull (ENV
                                                          * AMT) drawn faint; DECAY its echoes under it */
        float y0 = 100.0f - note_pos(ui.last_note ? ui.last_note : 60) * 72.0f, pull = 2.0f + v[1] * 10.0f * kz(1);
        float n = 1.0f + v[2] * 6.0f;
        int k;
        for (k = (int)sc_ceil(n); k >= 0; k--) {
            float q = 1.0f - (float)k / (n + 1.0f), py = 0.0f;
            int32_t x;
            if (q <= 0.0f)
                continue;
            for (x = 14; x < 226; x++) {
                float u = (float)(x - 14) / 212.0f;
                float sv0 = fm_sinf(u * FM_PI * m0) * (1.0f - mf) + fm_sinf(u * FM_PI * (m0 + 1.0f)) * mf;
                float y = y0 + (float)k * 5.0f - sv0 * pull * q;
                if (x > 14)
                    wcol(x, py, y, k ? 0.8f : 1.2f * kz(0), k ? kc(2) : kc(0), k ? q * q * 0.6f : 0.45f);
                py = y;
            }
        }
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
        {                                                /* RELEASE: echoes of the ribbon under it, longer: more */
            float n = 1.0f + v[2] * 3.0f;                /* (few and coarse: up to six notes draw them) */
            int k;
            for (k = 1; k <= (int)sc_ceil(n); k++) {
                float q = 1.0f - (float)k / (n + 1.0f), px = 12.0f, py = fmpad_y(j, y0, 12.0f, v, t) + (float)k * 6.0f;
                for (x = 18; x < 228; x += 6) {
                    float yy = fmpad_y(j, y0, (float)x, v, t) + (float)k * 6.0f;
                    aline(px, py, (float)x, yy, kc(2), al * q * q * 0.5f);
                    px = (float)x;
                    py = yy;
                }
            }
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
        fbox(x + 2.5f, ty + tl * (1.0f - v[2] * 0.8f), 4.5f, tl * v[2] * 0.8f, 2.2f, kc(2), 0.16f + kfoc[2] * 0.2f);   /* DECAY: how long it hums */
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
    echoes(120.0f, 64.0f, 38.0f, 4.5f, v[2], 1.0f, kc(2), 0.45f);                                          /* DECAY: echoes out of the hole */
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
        vs[j] = ease(vs[j], syn_kv(j), 90.0f);
        v[j] = vs[j];
    }
    if (!syn_acid())
        for (j = 0; j < SP_NUM; j++)
            sv[j] = ease(sv[j], syn_p01(j), 90.0f);
    lvs = ease(lvs, lv, lv > lvs ? 60.0f : 25.0f);        /* the level: at once up, down as the sound */
    lv = lvs;
    {                                                    /* the live clock runs only while it sounds */
        uint8_t h[24];
        float live = fm_maxf(sat(lv * 4.0f), kany());
        if (held_notes(h) > 0)
            live = 1.0f;
        sc_live = ease(sc_live, live, live > sc_live ? 30.0f : 9.0f);
        sc_ldt = sc_dt * sc_live;
        sc_lt += sc_ldt;
        if (sc_lt > 3600.0f)
            sc_lt -= 3600.0f;
    }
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
    syn_scene(1);
    mini_keys(112, 24);
}

/* synth EDIT, the detail view (the user, 2026-12-11: EDIT goes in close, as the drums' does; the sound's
 * own waveform, and each setting shown by what it does, made for it, never one look for all). The
 * track's own output runs across the stage, one sample a pixel from a rising zero crossing so it
 * stands still; each of the three knobs draws its own picture over it, in its colour:
 *   WAVE the ideal shape behind the real one; DETUNE the wave doubled, drifting apart and back;
 *   MIX the second oscillator (an octave up) fading in; NOISE grit scattered round the line;
 *   CUTOFF the filter's curve, the highs past it in shadow; DRIVE the clip lines closing in;
 *   ATTACK DECAY SUSTAIN RELEASE the note's envelope as a hull round the wave, the knob's part lit;
 *   RATE DEPTH the LFO's sine, the wave riding on it; VIBRATO the wave swaying sideways;
 *   SUB BODY TOP (the organ) the three partials, an octave down, the note, two octaves up;
 *   ACCENT spikes on the beats; SLIDE the pitch gliding up, as long as the slide */
#define PSC(i) ((float)eng_scope[(w0 + (uint32_t)(i)) & (SCOPE_N - 1u)] * (1.0f / 16384.0f))
static float lfo_hz(void);
static float sv01(int i)
{
    const sparam_t *p = sparam(sflav()->eng, i);
    return p->hi > p->lo ? (float)(ui.syn[i] - p->lo) / (float)(p->hi - p->lo) : 0.0f;
}
static float wshape(int w, float ph)                   /* SN_WAVE's shapes, one cycle, -1..1 */
{
    ph -= fm_floorf(ph);
    switch (w) {
    case 0: return 1.0f - 2.0f * ph;
    case 1: return ph < 0.5f ? 1.0f : -1.0f;
    case 2: return ph < 0.5f ? 4.0f * ph - 1.0f : 3.0f - 4.0f * ph;
    case 3: return fm_sinf(ph * FM_TWO_PI);
    case 4: return ph < 0.28f ? 1.0f : -1.0f;
    case 5: return 1.0f - 2.0f * (ph * 2.6f - fm_floorf(ph * 2.6f));
    default: return 0.6f * (ph < 0.5f ? 1.0f : -1.0f) + 0.4f * fm_sinf(ph * FM_TWO_PI * 0.5f);
    }
}
#define same_s same_ci
#define WSN(i) (pk > 0.03f ? fm_clampf(PSC(z + (i)) * gain, -1.0f, 1.0f) : have ? (float)snap[(i)] / 127.0f : 0.0f)
static void draw_synth_edit(void)
{
    static float gain = 4.0f, lv, t_l, t_v, t_d;
    static int8_t snap[228];                           /* the last wave heard, held when the note has gone */
    static uint8_t have;
    static int was = -1;
    knob_t k[4];
    const char *nm[3] = {0, 0, 0};
    float val[3] = {0, 0, 0};
    const float X0 = 6.0f, cy = 84.0f, A = 34.0f;
    const int n = 228;
    uint32_t w0 = eng_scope_w - SCOPE_N, seed = plat_ms() / 90u;
    float pk = 0.0f, px = 0.0f, py = 0.0f, lfo_d = 0.0f, lfo_r = 0.0f, vib = 0.0f, period = 40.0f;
    int i, j, z = 0, z2 = 0, eng = sflav()->eng, acid = syn_acid();
    sc_clock();
    focus_run();
    eng_pscope_part = track_part(TR_BASS + layer());
    if (was != (int)ui.inst[M_SYNTH])                  /* another instrument: its own wave, not the last one's */
        have = 0;
    was = ui.inst[M_SYNTH];
    page_knobs(k);
    for (j = 0; j < 3; j++) {
        int m;
        if (!k[j].kind || (m = kmax(&k[j])) <= 0)
            continue;
        nm[j] = k[j].label ? k[j].label : k[j].kind == K_SYN ? sparam(eng, k[j].i)->label : 0;
        val[j] = (float)kget(&k[j]) / (float)m;
    }
    for (i = 1; i < (int)SCOPE_N - n; i++)             /* a rising zero crossing, and the next: the cycle */
        if (PSC(i - 1) < 0.0f && PSC(i) >= 0.0f) {
            if (!z)
                z = i;
            else if (i - z > 6) {
                z2 = i;
                break;
            }
        }
    if (z2)
        period = (float)(z2 - z);
    for (i = 0; i < n; i++)
        pk = fm_maxf(pk, fm_fabsf(PSC(z + i)));
    if (pk > 0.004f)
        gain = ease(gain, fm_clampf(0.9f / pk, 1.0f, 60.0f), 4.0f);
    lv = ease(lv, sat(pk * 10.0f), pk * 10.0f > lv ? 30.0f : 4.0f);
    if (!acid) {                                      /* the LFO and vibrato as set, whichever knobs show */
        lfo_d = sv01(SP_LDEPTH);
        lfo_r = sat(fm_log2f(fm_maxf(lfo_hz(), 0.05f) / 0.05f) / 8.64f);
        if (eng == SYN_FM)
            vib = sv01(SP_E4);
    }
    t_l += sc_dt * (0.3f + lfo_r * 3.0f);
    t_v += sc_dt * 5.0f;
    t_d += sc_dt * 1.3f;
    {                                                 /* the name, the layer and preset, the notes */
        char s[32], *e = s;
        uint8_t h[24];
        int c = held_notes(h);
        cv_text(6, vc(&FONT_B, 2, 22), &FONT_B, inst_name(M_SYNTH), C_INK);
        put_s(put_s(put_s(s, LAYER_N[layer()]), "  "), flav_name(M_SYNTH));
        text_r(234, vc(&FONT_XS, 2, 12), &FONT_XS, s, C_GRAY);
        *e = 0;
        for (i = 0; i < c && i < 4; i++) {
            if (i)
                e = put_s(e, " ");
            e = put_note(e, h[i]);
        }
        if (!c)
            put_i(put_s(s, "OCT "), ui.oct);
        text_r(234, vc(&FONT_XS, 14, 12), &FONT_XS, s, c ? syn_col() : C_DIM);
    }
    cv_rect(6, (int32_t)cy, 228, 1, C_LINE);
    for (j = 0; j < 3; j++) {                          /* what goes behind the wave */
        float x = val[j], vis = kvis(j, x);
        uint16_t c = kc(j);
        if (!nm[j])
            continue;
        if (same_s(nm[j], "WAVE") && !acid) {
            int wv = ui.syn[SP_E0];
            for (i = 1; i < n; i++)
                aline(X0 + (float)(i - 1), cy - wshape(wv, (float)(i - 1) / period) * A * 0.8f, X0 + (float)i,
                      cy - wshape(wv, (float)i / period) * A * 0.8f, c, 0.45f);
            text_r(234, vc(&FONT_XS, 122, 12), &FONT_XS, SN_WAVE[wv < 7 ? wv : 0], c);
        } else if (same_s(nm[j], "CUTOFF")) {         /* the filter's curve: open, then falling */
            float xc = X0 + 20.0f + x * 200.0f, yt = cy - A - 8.0f;
            if (xc < 230.0f)
                cv_rect((int32_t)xc, (int32_t)(cy - A - 4.0f), 234 - (int32_t)xc, (int32_t)(2.0f * A + 8.0f), sfade(c, 0.09f));
            aline(X0, yt, xc, yt, c, 1.0f);
            for (i = 0; i < 24; i++) {
                float a0 = (float)i / 24.0f, a1 = (float)(i + 1) / 24.0f;
                aline(xc + a0 * 40.0f, yt + a0 * a0 * 60.0f, xc + a1 * 40.0f, yt + a1 * a1 * 60.0f, c, 1.0f);
            }
        } else if (same_s(nm[j], "DRIVE")) {          /* the clip lines closing in, the cut-off beyond them */
            float lim = A * (1.0f - x * 0.6f) + 2.0f;
            for (i = 6; i < 234; i += 6) {
                cv_rect(i, (int32_t)(cy - lim), 3, 1, c);
                cv_rect(i, (int32_t)(cy + lim), 3, 1, c);
            }
            if (x > 0.05f) {
                box(6, (int32_t)(cy - A - 6.0f), 228, (int32_t)(A + 6.0f - lim), sfade(c, 0.12f * vis));
                box(6, (int32_t)(cy + lim + 1.0f), 228, (int32_t)(A + 6.0f - lim), sfade(c, 0.12f * vis));
            }
        } else if (same_s(nm[j], "ATTACK") || same_s(nm[j], "DECAY") || same_s(nm[j], "SUSTAIN") ||
                   same_s(nm[j], "RELEASE")) {
            static const char *const P[4] = {"ATTACK", "DECAY", "SUSTAIN", "RELEASE"};
            float a, d, s, r, wa, wd, ws, wr, tot, xs[5], ys[5];
            int q, lit[4] = {0, 0, 0, 0}, jj;
            if (j && nm[j - 1] && (same_s(nm[j - 1], "ATTACK") || same_s(nm[j - 1], "DECAY") ||
                                    same_s(nm[j - 1], "SUSTAIN") || same_s(nm[j - 1], "RELEASE")))
                continue;                             /* drawn once, for all its knobs */
            for (jj = 0; jj < 3; jj++)
                for (q = 0; q < 4; q++)
                    if (nm[jj] && same_s(nm[jj], P[q]))
                        lit[q] = jj + 1;
            a = sv01(SP_ATK);
            d = sv01(SP_DEC);
            s = sv01(SP_SUS);
            r = sv01(SP_REL);
            wa = 4.0f + a * 50.0f;
            wd = 4.0f + d * 50.0f;
            ws = 50.0f;
            wr = 4.0f + r * 60.0f;
            tot = 224.0f / (wa + wd + ws + wr);
            xs[0] = X0;
            xs[1] = xs[0] + wa * tot;
            xs[2] = xs[1] + wd * tot;
            xs[3] = xs[2] + ws * tot;
            xs[4] = xs[3] + wr * tot;
            ys[0] = 0.0f;
            ys[1] = 1.0f;
            ys[2] = ys[3] = s;
            ys[4] = 0.0f;
            for (q = 0; q < 4; q++) {
                uint16_t cc = lit[q] ? kc(lit[q] - 1) : C_DIM;
                float h0 = (A + 6.0f) * ys[q], h1 = (A + 6.0f) * ys[q + 1];
                aline(xs[q], cy - h0, xs[q + 1], cy - h1, cc, 1.0f);
                aline(xs[q], cy + h0, xs[q + 1], cy + h1, cc, 1.0f);
                if (lit[q])
                    aline(xs[q], cy - h0 - 1.0f, xs[q + 1], cy - h1 - 1.0f, cc, 0.6f);
            }
        } else if (same_s(nm[j], "SUB") || same_s(nm[j], "BODY") || same_s(nm[j], "TOP")) {
            float mul = same_s(nm[j], "SUB") ? 0.5f : same_s(nm[j], "BODY") ? 1.0f : 4.0f;
            float amp = x * A * (mul > 2.0f ? 0.35f : 0.8f);
            for (i = 1; i < n; i++)
                aline(X0 + (float)(i - 1), cy - fm_sinf((float)(i - 1) / period * mul * FM_TWO_PI) * amp, X0 + (float)i,
                      cy - fm_sinf((float)i / period * mul * FM_TWO_PI) * amp, c, 0.5f);
        } else if (same_s(nm[j], "RATE") || same_s(nm[j], "DEPTH")) {
            float cyc = 1.0f + lfo_r * 5.0f, am = 3.0f + lfo_d * 22.0f;
            if (j && nm[j - 1] && (same_s(nm[j - 1], "RATE") || same_s(nm[j - 1], "DEPTH")))
                continue;
            for (i = 0; i < n; i += 3)
                disc(X0 + (float)i, cy - fm_sinf((float)i / (float)n * cyc * FM_TWO_PI - t_l * FM_TWO_PI) * am, 0.9f, c);
        } else if (same_s(nm[j], "ACCENT")) {
            for (i = 0; i < 4; i++) {                 /* a spike on each beat, as tall as the accent */
                float xx = X0 + 28.0f + (float)i * 57.0f, base = cy - A * 0.4f, hh = 6.0f + x * 30.0f;
                fill_tri(xx - 4.0f, base, xx + 4.0f, base, xx, base - hh, c, 16u);
            }
        } else if (same_s(nm[j], "SLIDE")) {
            float wsl = 10.0f + x * 190.0f, xa = 117.0f - wsl * 0.5f;
            for (i = 0; i < 40; i++) {
                float a0 = (float)i / 40.0f, a1 = (float)(i + 1) / 40.0f;
                float s0 = a0 * a0 * (3.0f - 2.0f * a0), s1 = a1 * a1 * (3.0f - 2.0f * a1);
                aline(xa + a0 * wsl, cy + 26.0f - s0 * 52.0f, xa + a1 * wsl, cy + 26.0f - s1 * 52.0f, c, 1.0f);
            }
            aline(X0, cy + 26.0f, xa, cy + 26.0f, c, 1.0f);
            aline(xa + wsl, cy - 26.0f, 234.0f, cy - 26.0f, c, 1.0f);
        }
    }
    for (j = 0; j < 3; j++) {                          /* doubles of the wave */
        float x = val[j];
        if (!nm[j])
            continue;
        if (same_s(nm[j], "DETUNE") && x > 0.01f) {   /* two copies drifting apart and back */
            float off = x * 13.0f * (0.45f + 0.55f * fm_sinf(t_d * FM_TWO_PI)), dy = x * 5.0f * fm_sinf(t_d * 4.1f);
            int sgn;
            for (sgn = -1; sgn <= 1; sgn += 2)
                for (i = 1; i < n - 8; i++) {
                    float s0 = WSN(i - 1);
                    float s1 = WSN(i);
                    aline(X0 + (float)(i - 1) + off * (float)sgn, cy - s0 * A + dy * (float)sgn, X0 + (float)i + off * (float)sgn,
                          cy - s1 * A + dy * (float)sgn, kc(j), 0.55f);
                }
        } else if (same_s(nm[j], "MIX") && x > 0.01f) {   /* the second oscillator, an octave up */
            int wv = acid ? 0 : ui.syn[SP_E0];
            for (i = 1; i < n; i++)
                aline(X0 + (float)(i - 1), cy - wshape(wv, (float)(i - 1) * 2.0f / period) * A * 0.5f * x, X0 + (float)i,
                      cy - wshape(wv, (float)i * 2.0f / period) * A * 0.5f * x, kc(j), 0.6f);
        }
    }
    for (i = 0; i < n; i++) {                          /* the wave itself: riding the LFO, swaying with vibrato */
        float sx = (float)i, s, x1, y1;
        int si;
        if (vib > 0.01f)
            sx += vib * 6.0f * fm_sinf(t_v + (float)i * 0.05f);
        si = (int)sx;
        si = si < 0 ? 0 : si > n - 1 ? n - 1 : si;
        s = fm_clampf(PSC(z + si) * gain, -1.0f, 1.0f);
        if (pk > 0.03f)                                /* sounding: the wave, and keep it */
            snap[i] = (int8_t)(s * 127.0f);
        else if (have)                                 /* quiet: the held wave, fading to a line only if never heard */
            s = (float)snap[i] / 127.0f;
        else
            s *= sat(lv * 4.0f);
        x1 = X0 + (float)i;
        y1 = cy - s * A;
        if (lfo_d > 0.01f)
            for (j = 0; j < 3; j++)
                if (nm[j] && (same_s(nm[j], "RATE") || same_s(nm[j], "DEPTH"))) {
                    y1 -= fm_sinf((float)i / (float)n * (1.0f + lfo_r * 5.0f) * FM_TWO_PI - t_l * FM_TWO_PI) *
                          (3.0f + lfo_d * 22.0f) * 0.5f;
                    break;
                }
        if (i) {
            float al = pk > 0.03f || !have ? 1.0f : 0.55f;
            aline(px, py, x1, y1, mixc(C_SYNTH, C_INK, lv * 0.5f), al);
            aline(px, py + 0.7f, x1, y1 + 0.7f, C_SYNTH, 0.6f * al);
        }
        px = x1;
        py = y1;
    }
    for (j = 0; j < 3; j++) {                          /* over the wave */
        float x = val[j];
        if (!nm[j])
            continue;
        if (same_s(nm[j], "NOISE") && x > 0.01f) {    /* grit round the line */
            int cnt = 4 + (int)(x * 90.0f);
            for (i = 0; i < cnt; i++) {
                uint32_t hsh = ((uint32_t)i * 2654435761u) ^ (seed * 40503u + (uint32_t)i * 977u);
                int xi = (int)(hsh % (uint32_t)n);
                float s = WSN(xi);
                float dy = ((float)((hsh >> 12) & 255u) / 127.5f - 1.0f) * (4.0f + x * 18.0f);
                disc(X0 + (float)xi, cy - s * A + dy, 0.8f, kc(j));
            }
        } else if (same_s(nm[j], "VIBRATO") && x > 0.01f) {   /* the sway, as wide as it goes */
            float sw = (2.0f + x * 26.0f) * fm_fabsf(fm_sinf(t_v * 0.5f)), yy = cy + A + 3.0f;
            aline(117.0f - sw, yy, 117.0f + sw, yy, kc(j), 1.0f);
            aline(117.0f - sw, yy, 117.0f - sw + 3.0f, yy - 2.0f, kc(j), 1.0f);
            aline(117.0f + sw, yy, 117.0f + sw - 3.0f, yy - 2.0f, kc(j), 1.0f);
        }
    }
    if (pk > 0.03f)
        have = 1;
    if (lv < 0.05f && !have)
        text_c(120, vc(&FONT_XS, cy + A + 6.0f, 12), &FONT_XS, "PLAY A KEY", C_DIM);
}
#undef PSC
#undef same_s
#undef WSN

/* ENV, LFO, ARP on ACID: X0X's 303 has its own; the page says so */
static void draw_soon(void)
{
    text_c(120, vc(&FONT_M, 40, 26), &FONT_M, PAGE_N[ui.page], C_INK);
    text_c(120, vc(&FONT_XS, 74, 14), &FONT_XS, "NOT ON ACID: THE 303 HAS ITS OWN", C_GRAY);
}

/* ------------------------------------------------- ENV, LFO, ARP, SEL: their scenes --- */
/* The synth's pages, each a picture of what its knobs do, in the knobs' colours (SP_HOST order: the
 * page's knob j is colour j), live with what plays. Smooth like the scenes: by the clock, subpixel */
static float ktime_s(float x) { return 0.001f * fm_exp2f(x * 13.3f); }   /* synth.c ktime, x 0..1 */
static void fmt_time(char *t, float s)
{
    if (s < 1.0f)
        put_s(put_i(t, (int)(s * 1000.0f + 0.5f)), "ms");
    else {
        char *p = put_i(t, (int)s);
        *p++ = '.';
        put_s(put_i(p, (int)(s * 10.0f) % 10), "s");
    }
}
static int syn_held(void) { return ui.keys || ui.note; }

/* ENV: the envelope as a hill. ATTACK the climb (pink), DECAY the fall (lavender), SUSTAIN the plateau's
 * height (mint), RELEASE the slope down when you let go (peach); each part as wide as it lasts (on a
 * log scale), its time under it. A note runs a light along it in real time: up, down, waiting on the
 * plateau while held, down when let go; the bar on the right is the level now */
static void page_env(void)
{
    static float vs[4], pos, lvl;
    static int was;
    static uint32_t on_t, off_t;
    float a, d, s, r, wa, wd, ws = 46.0f, wr, x0 = 18.0f, top = 18.0f, base = 104.0f, xs, ys, now_s, lv;
    int j, held = syn_held();
    uint32_t now = plat_ms();
    char t[12];
    for (j = 0; j < 4; j++)
        vs[j] = ease(vs[j], syn_p01(SP_ATK + j), 90.0f);
    a = vs[0]; d = vs[1]; s = vs[2]; r = vs[3];
    wa = 8.0f + a * 46.0f; wd = 8.0f + d * 46.0f; wr = 8.0f + r * 56.0f;
    xs = x0 + wa + wd;
    ys = base - (base - top) * s;
    if (held && !was)
        on_t = ui.note_t ? ui.note_t : now;
    if (!held && was)
        off_t = now;
    was = held;
    /* where the note is: the playhead's x and its level */
    if (held || now - off_t < 12000u) {
        float ta = ktime_s(a), td = ktime_s(d), tr = ktime_s(r);
        if (held) {
            now_s = (float)(now - on_t) / 1000.0f;
            if (now_s < ta) {
                lv = now_s / ta;
                pos = x0 + wa * lv;
            } else {
                float k = fm_expf(-(now_s - ta) / td);
                lv = s + (1.0f - s) * k;
                pos = now_s - ta < td * 4.0f ? x0 + wa + wd * (1.0f - k) : xs + fm_fmodf_pos((now_s - ta - td * 4.0f) * 18.0f, ws);
            }
            lvl = lv;
        } else {
            float k = fm_expf(-(float)(now - off_t) / 1000.0f / tr);
            lv = lvl * k;
            pos = xs + ws + wr * (1.0f - k);
        }
    } else {
        lv = 0.0f;
        pos = -1.0f;
    }
    /* the hill, filled faintly, each part in its colour */
    {
        float px[5] = {x0, x0 + wa, xs, xs + ws, xs + ws + wr}, py[5] = {base, top, ys, ys, base};
        int32_t x;
        for (x = (int32_t)x0; x < (int32_t)px[4]; x++) {
            float fx = (float)x + 0.5f, y;
            int seg = fx < px[1] ? 0 : fx < px[2] ? 1 : fx < px[3] ? 2 : 3;
            float u = (fx - px[seg]) / fm_maxf(px[seg + 1] - px[seg], 1.0f);
            if (seg == 1 || seg == 3)                  /* the falls are exponential */
                u = (1.0f - fm_expf(-u * 4.0f)) / (1.0f - fm_expf(-4.0f));
            y = py[seg] + (py[seg + 1] - py[seg]) * u;
            wcol(x, y, base, 1.0f, kc(seg), 0.10f + (pos >= 0.0f && fx <= pos ? 0.22f : 0.0f));
        }
        for (j = 0; j < 4; j++) {
            int c, n = 24;
            float lx = px[j], ly = py[j];
            for (c = 1; c <= n; c++) {
                float u = (float)c / (float)n, uu = (j == 1 || j == 3) ? (1.0f - fm_expf(-u * 4.0f)) / (1.0f - fm_expf(-4.0f)) : u;
                float nx = px[j] + (px[j + 1] - px[j]) * u, ny = py[j] + (py[j + 1] - py[j]) * uu;
                thick(lx, ly, nx, ny, 1.4f * kz(j), kc(j));
                lx = nx;
                ly = ny;
            }
        }
        cv_rect(14, (int32_t)base + 1, 212, 1, C_LINE);
        /* the times under the parts; SUSTAIN's level on its plateau */
        fmt_time(t, ktime_s(a));
        text_c((int32_t)(x0 + wa * 0.5f), (int32_t)base + 6, &FONT_T, t, kc(0));
        fmt_time(t, ktime_s(d));
        text_c((int32_t)(x0 + wa + wd * 0.5f), (int32_t)base + 16, &FONT_T, t, kc(1));
        put_s(put_i(t, (int)(s * 100.0f + 0.5f)), "%");
        /* above the plateau, or under it when it is high and the hint would be in the way */
        text_c((int32_t)(xs + ws * 0.5f), pos < 0.0f && ys - 15.0f < top + 10.0f ? (int32_t)ys + 5 : (int32_t)ys - 15, &FONT_T, t,
               kc(2));
        fmt_time(t, ktime_s(r));
        text_c((int32_t)(xs + ws + wr * 0.5f), (int32_t)base + 6, &FONT_T, t, kc(3));
    }
    if (pos >= 0.0f) {                                 /* the note's light, riding the hill */
        float py = base - (base - top) * lv;
        disc(pos, py, 6.0f, sfade(C_ACT, 0.35f));
        disc(pos, py, 3.0f, C_INK);
    }
    /* the level now: a bar at the right edge */
    fbox(228.0f, top, 6.0f, base - top, 3.0f, C_LINE, 0.8f);
    if (lv > 0.01f)
        fbox(228.0f, base - (base - top) * lv, 6.0f, (base - top) * lv, 3.0f, C_ACT, 1.0f);
    if (pos < 0.0f) {                                  /* on a patch of ground: the hill's lines stop short of it */
        rbox(120 - tw(&FONT_T, "PLAY A KEY") / 2 - 4, (int32_t)top - 6, tw(&FONT_T, "PLAY A KEY") + 8, 12, 3, C_BG);
        text_c(120, (int32_t)top - 4, &FONT_T, "PLAY A KEY", C_DIM);
    }
}

/* LFO: the wave it moves things with, travelling at its RATE (pink; above a few Hz drawn as the blur
 * of its swing), as tall as its DEPTH (lavender brackets), and on the right what it moves, moving:
 * TARGET (mint) PITCH a note going up and down, CUTOFF a filter's slope, AMP a pulsing disc, SHAPE a
 * wave between round and square. VOICES (peach): one dot (MONO) or four (POLY) */
static float lfo_hz(void)                              /* 1.9: the LFO's rate now, in time or free */
{
    if (ui.syn[SP_LDEST] & SYN_LSYNC)
        return (float)seq.bpm / 60.0f / SYN_LDIV[clampi(ui.syn[SP_LRATE], 0, SYN_NLDIV - 1)];
    return 0.05f * fm_exp2f((float)ui.syn[SP_LRATE] * (8.64f / 127.0f));
}
static void page_lfo(void)
{
    static float ph, vr, vd;
    float hz, depth, mid = 60.0f, amp, l, seen, py = 0.0f;
    int32_t x;
    int dest = ui.syn[SP_LDEST] & 3, mono = ui.syn[SP_MONO] & 1, k;
    vr = ease(vr, lfo_hz(), 90.0f);
    vd = ease(vd, syn_p01(SP_LDEPTH), 90.0f);
    hz = vr;
    depth = vd;
    ph = fm_fmodf_pos(ph + hz * sc_dt, 1.0f);
    l = fm_sinf(ph * FM_TWO_PI) * depth;               /* the LFO's value now, -1..1 */
    amp = 6.0f + depth * 34.0f;
    seen = fm_minf(hz, 3.0f);                          /* what the eye can follow */
    for (x = 14; x < 160; x++) {
        float u = (float)(x - 14) / 146.0f, y;
        float cyc = 2.0f;                              /* two cycles across */
        y = mid - fm_sinf((u * cyc - ph * seen / fm_maxf(hz, 0.001f)) * FM_TWO_PI) * amp;
        if (hz > 3.0f)                                 /* fast: its swing as a blur */
            wcol(x, mid - amp, mid + amp, 1.0f, kc(0), 0.12f + 0.1f * sat(hz / 20.0f));
        if (x > 14)
            wcol(x, py, y, 1.4f * kz(0), kc(0), hz > 3.0f ? 0.55f : 1.0f);
        py = y;
    }
    cv_rect(14, (int32_t)mid, 146, 1, C_LINE);
    fbox(10.0f, mid - amp, 2.0f * kz(1), amp * 2.0f, 1.0f, kc(1), 0.9f);   /* DEPTH */
    fbox(10.0f, mid - amp, 6.0f, 1.5f, 0.5f, kc(1), 0.9f);
    fbox(10.0f, mid + amp - 1.5f, 6.0f, 1.5f, 0.5f, kc(1), 0.9f);
    {
        char t[16], u[4] = "";
        knob_t kr = KN(K_SYN, 0, 0, SP_LRATE, 0, 0);
        kvalue(&kr, kget(&kr), t, u);                   /* as the knob says it: a length in time, or Hz */
        if (u[0]) {
            char *e = t;
            while (*e)
                e++;
            put_s(put_s(e, " "), u);
        }
        text_c(87, 104, &FONT_T, t, kc(0));
        if (ui.syn[SP_LDEST] & SYN_LSYNC)             /* in time: the beats ticking under the wave */
            for (k = 0; k < 4; k++)
                disc(14.0f + 146.0f * ((float)k + 0.5f) / 4.0f, mid + amp + 6.0f, 1.5f, (seq.playing && (int)(seq.t[TRK_DRUM].pos / 4) % 4 == k) ? kc(0) : C_LINE);
    }
    /* what it moves */
    fbox(170.0f, 20.0f, 60.0f, 80.0f, 8.0f, C_LINE, 0.45f);
    if (kfoc[2] > 0.01f)
        fbox(170.0f, 20.0f, 60.0f, 80.0f, 8.0f, C_KNOB(2), kfoc[2] * 0.18f);
    switch (dest) {
    case 0:                                            /* PITCH: a note, up and down */
        cv_rect(176, 60, 48, 1, dim(C_LINE, 12));
        disc(200.0f, 60.0f - l * 24.0f, 6.0f * kz(2), kc(2));
        thick(205.0f, 60.0f - l * 24.0f, 205.0f, 44.0f - l * 24.0f, 1.5f, kc(2));
        break;
    case 1: {                                          /* CUTOFF: the slope slides */
        float fc = 196.0f + l * 18.0f, lx = 176.0f, ly = 50.0f;
        int32_t c;
        for (c = 177; c <= 224; c++) {
            float y = (float)c < fc ? 50.0f : 50.0f + ((float)c - fc) * 1.6f;
            thick(lx, ly, (float)c, fm_minf(y, 92.0f), 1.3f * kz(2), kc(2));
            lx = (float)c;
            ly = fm_minf(y, 92.0f);
        }
        break;
    }
    case 2:                                            /* AMP: a disc, breathing */
        disc(200.0f, 60.0f, (10.0f + 12.0f * (0.5f + 0.5f * l)) * kz(2), sfade(kc(2), 0.4f + 0.6f * (0.5f + 0.5f * l)));
        break;
    default: {                                         /* SHAPE: round to square */
        float sq = 0.5f + 0.5f * l, lx = 176.0f, ly = 60.0f;
        int32_t c;
        for (c = 177; c <= 224; c++) {
            float s = fm_sinf((float)(c - 176) / 48.0f * FM_TWO_PI * 1.5f), y;
            y = 60.0f - 18.0f * (s * (1.0f - sq) + (s > 0.0f ? 1.0f : -1.0f) * sq * fm_minf(fm_fabsf(s) * 6.0f, 1.0f));
            thick(lx, ly, (float)c, y, 1.3f * kz(2), kc(2));
            lx = (float)c;
            ly = y;
        }
        break;
    }
    }
    text_c(200, 104, &FONT_T, SN_DEST[dest], kc(2));
    for (k = 0; k < (mono ? 1 : 4); k++)               /* VOICES */
        disc(200.0f - (mono ? 0.0f : 13.5f) + (float)k * 9.0f, 116.0f, 2.6f * kz(3), kc(3));
    text_c(200, 124, &FONT_T, mono ? "MONO" : "POLY", kc(3));
}

/* ARP: the held notes as steps, low to high, in the order the arp takes them; a light jumps to the one
 * it plays (at its RATE, lavender ticks along the floor: one per note). ARP off: the notes as a chord,
 * stacked. CHORD (mint) shows its notes on each key; HOLD (peach) a latch over them */
static void page_arp(void)
{
    static float glow[24] X0X_POOL;
    static uint32_t last_cnt;
    uint8_t h[24];
    int n = held_notes(h), i, j, mode = proj.set.harm[4], rate = proj.set.harm[5] % ENGINE_NARPRATE, cur;
    float w, x0 = 16.0f, base = 100.0f;
    static const uint8_t TICKS[ENGINE_NARPRATE] = {4, 8, 12, 16, 24, 32};   /* the arp's notes per bar */
    for (i = 1; i < n; i++)                            /* low to high */
        for (j = i; j > 0 && h[j - 1] > h[j]; j--) {
            uint8_t s = h[j]; h[j] = h[j - 1]; h[j - 1] = s;
        }
    if (mode == 2)                                     /* DOWN: high to low */
        for (i = 0; i < n / 2; i++) {
            uint8_t s = h[i]; h[i] = h[n - 1 - i]; h[n - 1 - i] = s;
        }
    cur = n ? (int)(eng_arp_notes % (uint32_t)n) : -1;
    if (mode == 3 && n > 1) {                          /* UP/DOWN: there and back */
        int p = (int)(eng_arp_notes % (uint32_t)(2 * n - 2));
        cur = p < n ? p : 2 * n - 2 - p;
    }
    if (eng_arp_notes != last_cnt && cur >= 0) {
        glow[cur] = 1.0f;
        last_cnt = eng_arp_notes;
    }
    for (i = 0; i < 24; i++)
        glow[i] = ease(glow[i], 0.0f, 9.0f);
    w = n ? fm_minf(34.0f, 200.0f / (float)n) : 34.0f;
    for (i = 0; i < TICKS[rate]; i++) {                /* RATE: the floor's ticks, one per note in a bar */
        float tx = 16.0f + (float)i * 208.0f / (float)TICKS[rate], beat = (float)(i * 4 % TICKS[rate] == 0);
        fbox(tx, base + 5.0f, 1.6f * kz(1), 3.0f + beat * 3.0f, 0.8f, kc(1), 0.75f + 0.25f * beat);
    }
    for (i = 0; i < n; i++) {
        float y = base - 8.0f - note_pos(h[i]) * 70.0f, x = mode ? x0 + (float)i * w : 104.0f;
        float g = mode ? glow[i] : 0.6f;
        fbox(x, y, w - 4.0f, base - y, 4.0f, mixc(C_LINE, kc(0), 0.35f + 0.65f * g), 0.5f + 0.5f * g);
        fbox(x, y, w - 4.0f, 4.0f, 2.0f, mixc(kc(0), C_INK, g), 1.0f);
        if (proj.set.harm[3])                          /* CHORD: its notes, dots in the bar */
            for (j = 0; j < 3; j++)
                disc(x + (w - 4.0f) * 0.5f, y + 10.0f + (float)j * 7.0f, 1.8f * kz(2), sfade(kc(2), 0.6f + 0.4f * g));
    }
    if (proj.set.harm[6])                              /* HOLD: the latch over them */
        thick(14.0f, 16.0f, 226.0f, 16.0f, 2.0f * kz(3), kc(3));
    if (!n)
        text_c(120, 50, &FONT_XS, mode ? "HOLD KEYS: THEY PLAY IN TURN" : "ARP OFF: KEYS PLAY AS THEY ARE", C_DIM);
}

/* SEL: the twelve notes round (C on top), turning smoothly to a new KEY (pink) so the key note stays on
 * top; the SCALE's notes lit (lavender), the ones you play flash; MODE (mint) LOCK closes the ring
 * (only its notes play), HINT leaves it open */
static void page_scale(void)
{
    static float rot;
    static float flash[12] X0X_POOL;
    int key = proj.set.harm[0] % 12, i, lock = proj.set.harm[2] == 1;
    uint32_t pcs = syn_held_pcs();
    float target = -(float)key * 0.5236f, d = target - rot;
    char t[24];
    while (d > FM_PI) d -= FM_TWO_PI;
    while (d < -FM_PI) d += FM_TWO_PI;
    rot = ease(rot, rot + d, 9.0f);
    if (lock)
        circle(120.0f, 48.0f, 26.0f, sfade(kc(2), 0.7f));
    for (i = 0; i < 12; i++) {
        float a = (float)i * 0.5236f + rot - 1.5708f, x = 120.0f + fm_cosf(a) * 26.0f, y = 48.0f + fm_sinf(a) * 26.0f;
        int dg = scale_degree(i, proj.set.harm[0], proj.set.harm[1]);
        flash[i] = ease(flash[i], (pcs >> i & 1u) ? 1.0f : 0.0f, 14.0f);
        if (flash[i] > 0.02f)
            disc(x, y, 8.0f + flash[i] * 2.0f, sfade(C_ACT, flash[i] * 0.45f));
        disc(x, y, dg == 0 ? 7.0f * kz(0) : dg > 0 ? 5.0f * kz(1) : 2.5f, dg == 0 ? kc(0) : dg > 0 ? kc(1) : C_LINE);
        if (dg >= 0) {
            text_c((int32_t)(120.0f + fm_cosf(a) * 44.0f), (int32_t)(48.0f + fm_sinf(a) * 44.0f) - 4, &FONT_T, HNOTE_N[i],
                   dg == 0 ? kc(0) : sfade(kc(1), 0.8f));
        }
    }
    put_s(put_s(put_s(t, HNOTE_N[key]), " "), SCALE_N[proj.set.harm[1] % NSCALE]);
    text_c(120, vc(&FONT_M, 100, 22), &FONT_M, t, C_INK);
    text_c(120, vc(&FONT_XS, 122, 12), &FONT_XS, lock ? "LOCK: ONLY THE LIT NOTES PLAY" : proj.set.harm[2] ? "HINT: THE KEYS LIGHT THE SCALE" : "OFF: EVERY NOTE, NO LIGHTS", kc(2));
}

static void syn_scene(int edit);
static void draw_synpage(void)
{
    sc_clock();
    focus_run();
    if (syn_acid() && ui.page == P_ENV) {              /* 1.7: the 303's envelope: its own scene */
        syn_scene(1);
        return;
    }
    if (syn_acid() && ui.page != P_SCALE) {
        draw_soon();
        return;
    }
    switch (ui.page) {
    case P_ENV: page_env(); break;
    case P_LFO: page_lfo(); break;
    case P_ARP: page_arp(); break;
    default: page_scale(); break;
    }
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
        fx_k[j] = ease(fx_k[j], m ? (float)kget(&k[j]) / (float)m : 0.0f, 90.0f);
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
        text_c(120, 124, &FONT_XS, N[ty % 9], kc(1));   /* clear of COMP's bars at 116 */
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
    if (ping > 0.01f || kfoc[3] > 0.01f) {            /* the lanes named at their right ends, over the echoes:
                                                         * L above its lane, R below its own */
        float sp = 4.0f + ping * 26.0f;
        int32_t yl = (int32_t)(72.0f - sp) - 13, yr = (int32_t)(72.0f + sp) + 4;
        rbox(222, yl - 2, 14, 12, 3, C_BG);
        rbox(222, yr - 2, 14, 12, 3, C_BG);
        text_c(229, yl, &FONT_XS, "L", sfade(kc(3), kvis(3, ping)));
        text_c(229, yr, &FONT_XS, "R", sfade(kc(3), kvis(3, ping)));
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
static const char *const PF_NAME[PF_N] = {"REP 1/4", "REP 1/8", "REP 1/16", "REP 1/32", "LOW", "HIGH", "ECHO", "STOP",
                                         "GATE", "CRUSH", "SPACE", "DRUMS", "DROP", "REVERSE", "VINYL", "RISE"};
static float pf_lit[PF_N];
#define PWY 37.0f                                       /* PERFORM: the wave's line */
static void fx_perform(float t)
{
    int which = -1, i, j;
    float pr = engine_perf_vis(&which), px = 0.0f, py = 0.0f;
    static float act, reel, rate = 1.0f, a = 0.0f, b = 0.0f;
    static int last = -1;
    static float gofs;
    if (which >= 0)
        last = which;
    act = ease(act, which >= 0 ? 1.0f : 0.0f, 14.0f);
    rate = ease(rate, last == PF_STOP && which == PF_STOP ? 1.0f - pr : 1.0f, 30.0f);
    a = b = 0.0f;
    gofs += last == PF_GATE ? sc_dt * (float)(seq.bpm / 15.0) : 0.0f;   /* GATE: the 16ths going by */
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
            if (last == PF_REV && act > 0.01f)        /* REVERSE: the wave the other way round */
                u = u + (227.0f - 2.0f * u) * act;
            if (last == PF_CRUSH && act > 0.01f)      /* CRUSH: held in steps */
                u = fm_floorf(u / 6.0f) * 6.0f;
            si = clampi((int)u, 0, 227);
            s = fx_wave(si, 228) * 1.5f;
            if (last == PF_CRUSH && act > 0.01f)
                s = s + (fm_floorf(s * 4.0f + 0.5f) * 0.25f - s) * act;
            if (last == PF_GATE && act > 0.01f && ((int)((float)i / 14.25f + gofs) & 1))   /* GATE: every other 16th shut */
                s *= 1.0f - act;
            if ((last == PF_DROP || last == PF_DRUMS) && act > 0.01f)
                s *= 1.0f - 0.45f * act;              /* (the part that is left: smaller) */
            if (last == PF_VINYL && act > 0.01f)      /* VINYL: the highs gone, smoothed */
                s = s + (b * 2.5f - s) * act * 0.7f;
            a += (s - a) * k;                         /* FILTER DOWN */
            b += (s - b) * 0.08f;
            if (last == PF_FDOWN)
                s = s + (a - s) * act;
            else if (last == PF_FUP)
                s = s + ((s - b) * (1.0f + pr * 2.0f) - s) * act * pr;
            if (last == PF_STOP)
                s *= 0.2f + 0.8f * fm_minf(rate * 4.0f, 1.0f);
            y = PWY - fm_clampf(s, -1.2f, 1.2f) * 11.0f;
            if (i) {
                uint16_t c = mixc(kneutral(C_GRAY), mode_col(), act);
                if (last >= PF_GATE && last != PF_VINYL && last != PF_RISE)
                    c = mixc(c, C_LINE, act * 0.7f);   /* (behind the effect's own picture) */
                if (tiles > 1 && act > 0.01f) {       /* the tile playing, lit */
                    int tile = (int)((float)i * (float)tiles / 228.0f), now = (int)(pr * (float)tiles) % tiles;
                    (void)now;
                    c = tile == (int)(pr * (float)tiles) ? mixc(c, C_INK, act * 0.6f) : c;
                }
                if (last == PF_DRUMS && act > 0.01f)
                    c = mixc(c, trk_col(0), act);   /* only the drums: in the drums' colour */
                if (last == PF_SPACE && act > 0.01f)  /* SPACE: the wave blooming into a cloud */
                    for (j = 1; j <= 3; j++)
                        wcol(6 + i, py, y, 1.0f + (float)j * 2.5f * pr, mode_col(), act * (0.22f - 0.05f * (float)j));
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
                aline(6.0f + (float)j * 228.0f / (float)tiles, PWY - 13.0f, 6.0f + (float)j * 228.0f / (float)tiles, PWY + 13.0f, C_LINE, act);
        if ((last == PF_FDOWN || last == PF_FUP) && act > 0.01f) {   /* the cutoff, travelling */
            float x = last == PF_FDOWN ? 228.0f - pr * 210.0f : 12.0f + pr * 200.0f;
            aline(x, PWY - 13.0f, x, PWY + 13.0f, mode_col(), act);
            disc(x, PWY - 13.0f, 2.5f, mode_col());
        }
        if (last == PF_RISE && act > 0.01f)           /* RISE: noise, taller and denser as it builds */
            for (j = 0; j < 20 + (int)(pr * 80.0f); j++) {
                uint32_t h = (uint32_t)j * 2654435761u ^ (plat_ms() / 40u) * 40503u;
                float x = 6.0f + (float)(h % 228u), hh = 2.0f + pr * 12.0f * (float)((h >> 9) & 15u) / 15.0f;
                aline(x, PWY - hh, x, PWY + hh, mode_col(), act * 0.6f);
            }
        if (last == PF_VINYL && act > 0.01f) {        /* VINYL: a record turning, crackle on the line */
            reel += sc_dt * 3.5f;
            circle(20.0f, PWY, 10.0f, sfade(mode_col(), act));
            circle(20.0f, PWY, 4.0f, sfade(mode_col(), act));
            aline(20.0f, PWY, 20.0f + fm_cosf(reel) * 9.0f, PWY + fm_sinf(reel) * 9.0f, sfade(mode_col(), act), 1.0f);
            for (j = 0; j < 6; j++) {
                uint32_t h = (uint32_t)j * 2246822519u ^ (plat_ms() / 70u) * 3266489917u;
                disc(36.0f + (float)(h % 196u), PWY - 10.0f + (float)((h >> 11) % 20u), 0.9f, sfade(C_INK, act));
            }
        }
        if ((last == PF_DRUMS || last == PF_DROP) && act > 0.01f) {   /* the four tracks: who is left */
            static const char *const TN[4] = {"DRUM", "BASS", "CHORDS", "LEAD"};
            for (j = 0; j < 4; j++) {
                int on = last == PF_DRUMS ? j == 0 : j != 0;
                float x = 18.0f + (float)j * 54.0f;
                uint16_t c = on ? trk_col(j) : C_LINE;
                fbox(x, PWY - 8.0f, 46.0f, 16.0f, 4.0f, sfade(c, act * (on ? 1.0f : 0.6f)), 1.0f);
                text_c((int32_t)(x + 23.0f), vc(&FONT_XS, (int32_t)PWY - 8, 16), &FONT_XS, TN[j], on ? C_ONFILL : C_DIM);
                if (!on)
                    aline(x + 4.0f, PWY + 5.0f, x + 42.0f, PWY - 5.0f, sfade(C_INK, act), 1.0f);
            }
        }
        if (last == PF_GATE && act > 0.01f)           /* GATE: the 16ths, open and shut, going by */
            for (j = 0; j < 16; j++) {
                int open = !(((int)((float)j + gofs)) & 1);
                fbox(8.0f + (float)j * 14.25f, PWY - 7.0f, 11.0f, 14.0f, 2.5f, open ? sfade(mode_col(), act) : sfade(C_LINE, act), 1.0f);
            }
        if (last == PF_CRUSH && act > 0.01f) {        /* CRUSH: a curve gone to steps */
            float ox = 0.0f, oy = 0.0f;
            for (j = 0; j <= 228; j += 12) {
                float y = PWY - fm_floorf(fm_sinf((float)j / 228.0f * FM_TWO_PI * 2.0f) * 2.5f + 0.5f) * 4.5f;
                if (j) {
                    aline(ox, oy, 6.0f + (float)j, oy, mode_col(), act);
                    aline(6.0f + (float)j, oy, 6.0f + (float)j, y, mode_col(), act);
                }
                ox = 6.0f + (float)j;
                oy = y;
            }
        }
        if (last == PF_SPACE && act > 0.01f)          /* SPACE: rings spreading out */
            for (j = 0; j < 4; j++) {
                float r = fm_fmodf_pos(sc_t * 18.0f + (float)j * 14.0f, 56.0f);
                ellipse(120.0f, PWY, r * 2.0f, r * 0.28f, mode_col(), act * (1.0f - r / 56.0f));
            }
        if (last == PF_REV && act > 0.01f)            /* REVERSE: arrows running back */
            for (j = 0; j < 6; j++) {
                float x = 234.0f - fm_fmodf_pos(sc_t * 60.0f + (float)j * 40.0f, 240.0f);
                aline(x, PWY, x + 7.0f, PWY - 7.0f, mode_col(), act);
                aline(x, PWY, x + 7.0f, PWY + 7.0f, mode_col(), act);
            }
        if (last == PF_STOP && act > 0.01f) {         /* the reels, slowing */
            reel += sc_dt * 6.0f * rate;
            fx_reel(20.0f, PWY, 8.0f, reel, sfade(mode_col(), act));
            fx_reel(220.0f, PWY, 8.0f, reel, sfade(mode_col(), act));
        }
    }
    for (i = 0; i < PF_N; i++) {                      /* the pads: as the white keys 1..16 */
        int r = i / 4, c = i % 4;
        float x = 6.0f + (float)c * 57.5f, y = 56.0f + (float)r * 20.5f, on;
        pf_lit[i] = ease(pf_lit[i], (perf_keys >> i & 1u) ? 1.0f : 0.0f, 24.0f);
        on = pf_lit[i];
        fbox(x, y - on * 1.5f, 54.0f, 18.0f, 4.0f, mixc(C_LINE, mode_col(), on), 1.0f);   /* (pressed: lifts a little) */
        text_c((int32_t)(x + 27.0f), vc(&FONT_T, (int32_t)(y - on * 1.5f), 18), &FONT_T, PF_NAME[i], mixc(C_INK, C_ONFILL, on));
    }
    (void)t;
}

#undef PWY

/* TRACK: each track's own insert (engine.c trk_process), the track of the mode you are in on the
 * knobs, the other one below, smaller. A track is drawn as a tone: its harmonics as the filter leaves
 * them (a low-pass takes the upper ones away, a high-pass the lower; RESO lifts the one at the cutoff),
 * squared off by DRIVE, as tall as LEVEL and moving with the track's own peak. The filter's curve over
 * it in FILTER's colour, the cutoff's resonance a dot in RESO's. */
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
    static float pkg[NTRACK];
    int part = track_part(mode), fp = pget(T_MIX, part, MX_FILT), c, hh;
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
    if (big > 0.5f)
        text_c(30, (int32_t)(y0 + 3.0f), &FONT_XS, TRACK_N[mode], mode_col());
    else
        cv_text(8, vc(&FONT_T, (int32_t)y0, (int32_t)h), &FONT_T, TRACK_N[mode], C_GRAY);
    fbox(8.0f, y0 + h - 4.0f - (h - 16.0f) * lv, 3.0f, (h - 16.0f) * lv, 1.5f, big > 0.5f ? kc(3) : kneutral(C_DIM), 1.0f);   /* LEVEL */
    for (c = big > 0.5f ? 0 : 40; c < 212; c++) {     /* the tone: two cycles, drifting (small: right of the name) */
        float u = (float)c / 212.0f * FM_TWO_PI * 2.0f + t * 1.3f, s = 0.0f, y;
        for (hh = 1; hh <= 6; hh++)
            s += a[hh] * fm_sinf(u * (float)hh);
        s = fm_tanhf(s * dg / fm_maxf(nrm, 0.3f)) / fm_tanhf(dg) * fm_maxf(nrm, 0.3f);
        y = mid - s * amp;
        if (c > (big > 0.5f ? 0 : 40))
            wcol(18 + c, py, y, (1.2f + dr * 1.6f * big) * (big > 0.5f ? kz(2) : 1.0f), wc, 1.0f);
        py = y;
    }
    if (fp < 60 || fp > 68) {                         /* the filter's curve across the lane */
        float px = 0.0f, pyc = 0.0f;
        for (c = 0; c <= 40; c++) {
            float x0 = big > 0.5f ? 18.0f : 58.0f, hx = 0.5f + (float)c / 40.0f * 9.5f, g = fm_minf(trk_gain(fp, rs, hx), 2.5f),
                  x = x0 + (float)c / 40.0f * (230.0f - x0);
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
    int me = track(), i, j = 0;
    m = ease(m, (float)me, 12.0f);
    trk_lane(me, 22.0f, 74.0f, 1.0f, t);
    for (i = 0; i < NTRACK; i++)                       /* the other three, small */
        if (i != me)
            trk_lane(i, 99.0f + (float)(j++) * 13.0f, 12.0f, 0.0f, t);
}

/* 1.9: the track's EQ, DUSTY, COMP. Each part in the colour of the knob that turns it now (tkc) */
static uint16_t tkc(int mx, uint16_t other)
{
    knob_t k[4];
    int j;
    page_knobs(k);
    for (j = 1; j < 4; j++)
        if (k[j].kind == K_PARAM && k[j].t == T_MIX && k[j].i == mx)
            return kc(j);
    return kneutral(other);
}
static float tkz(int mx)
{
    knob_t k[4];
    int j;
    page_knobs(k);
    for (j = 1; j < 4; j++)
        if (k[j].kind == K_PARAM && k[j].t == T_MIX && k[j].i == mx)
            return kz(j);
    return 1.0f;
}
static float teq_gain(int v) { return v < 64 ? ((float)v / 64.0f) * ((float)v / 64.0f) : 1.0f + (float)(v - 64) / 63.0f * 2.98f; }
static float teq_at(float f, const float *g)          /* the EQ's gain at f Hz (engine.c trk_more, a likeness) */
{
    float fc = 150.0f * fm_exp2f(g[2] / 127.0f * 5.32f), xl = f / (fc * 0.2f), xh = f / fm_minf(fc * 5.0f, 16000.0f);
    float ll = 1.0f / (1.0f + xl * xl), lh = 1.0f / (1.0f + xh * xh);
    return fm_maxf(teq_gain((int)g[0]) * ll + teq_gain((int)g[1]) * (lh - ll) + teq_gain((int)g[3]) * (1.0f - lh), 0.0f);
}
/* EQ: the track's sound as bars, low to high, the curve over them bending them; LOW, MID (at FREQ) and
 * HIGH a handle each, a band killed falls to the floor */
static void fx_teq(void)
{
    static float gg[4] = {64, 64, 64, 64};
    static float bars[28] X0X_POOL;
    static const uint8_t MX[4] = {MX_EQLO, MX_EQMID, MX_EQFRQ, MX_EQHI};
    int part = track_part(track()), i, tr = track();
    float pk = fm_minf((float)eng_peak[part] / 14000.0f, 1.0f), y0 = 104.0f, h = 70.0f, px = 0.0f, py = 0.0f;
    for (i = 0; i < 4; i++)
        gg[i] = ease(gg[i], (float)pget(T_MIX, part, MX[i]), 16.0f);
    aline(8.0f, y0 - h * 0.25f, 232.0f, y0 - h * 0.25f, C_LINE, 1.0f);   /* flat */
    for (i = 0; i < 28; i++) {                        /* the sound: its shape by track (drums wide, bass low, ...) */
        float u = ((float)i + 0.5f) / 28.0f, f = 20.0f * fm_exp2f(u * 10.0f), base, g, hh;
        float lc = tr == 1 ? 0.15f : tr == 2 ? 0.35f : tr == 3 ? 0.5f : 0.4f, wd = tr == 0 ? 0.55f : 0.22f;
        base = fm_expf(-(u - lc) * (u - lc) / (2.0f * wd * wd)) * (0.75f + 0.25f * fm_sin_turns((float)i * 0.37f + sc_t * 0.9f));
        g = teq_at(f, gg);
        hh = fm_minf(base * (0.3f + 0.7f * pk) * g * 0.45f, 1.0f) * h;
        bars[i] = ease(bars[i], hh, hh > bars[i] ? 30.0f : 6.0f);
        fbox(9.0f + (float)i * 8.0f, y0 - bars[i], 6.0f, bars[i] + 0.5f, 2.0f, mixc(C_LINE, mode_col(), 0.35f + 0.5f * pk), 1.0f);
    }
    {                                                 /* FREQ: where the mid sits */
        float fx = 8.0f + (fm_log2f(150.0f * fm_exp2f(gg[2] / 127.0f * 5.32f) / 20.0f) / 10.0f) * 224.0f;
        int y;
        for (y = (int)(y0 - h); y < (int)y0; y += 4)
            aline(fx, (float)y, fx, (float)y + 2.0f, tkc(MX_EQFRQ, C_DIM), 1.0f);
    }
    for (i = 0; i <= 112; i++) {                      /* the curve: 0 at the floor, flat a quarter up, +12 dB the top */
        float x = 8.0f + (float)i * 2.0f, f = 20.0f * fm_exp2f((float)i / 112.0f * 10.0f);
        float g = teq_at(f, gg), y = y0 - fm_minf(g, 4.0f) / 4.0f * h;
        uint16_t c = f < 400.0f ? tkc(MX_EQLO, C_INK) : f > 3000.0f ? tkc(MX_EQHI, C_INK) : tkc(MX_EQMID, C_INK);
        if (i)
            wcol((int32_t)x, py, y, 1.6f, c, 1.0f), wcol((int32_t)x - 1, py, y, 1.6f, c, 1.0f);
        px = x;
        py = y;
    }
    (void)px;
    {                                                 /* the handles */
        static const float HF[3] = {0.0f, 0.0f, 0.0f};
        static const uint8_t HM[3] = {MX_EQLO, MX_EQMID, MX_EQHI};
        static const char *const HN[3] = {"LOW", "MID", "HIGH"};
        for (i = 0; i < 3; i++) {
            float fc = 150.0f * fm_exp2f(gg[2] / 127.0f * 5.32f), f = i == 1 ? fc : i == 0 ? fc * 0.07f : fm_minf(fc * 12.0f, 16000.0f);
            (void)HF;
            float x = 8.0f + fm_log2f(f / 20.0f) / 10.0f * 224.0f, y = y0 - fm_minf(teq_at(f, gg), 4.0f) / 4.0f * h;
            int v = pget(T_MIX, part, HM[i]);
            disc(x, y, 4.5f * tkz(HM[i]), tkc(HM[i], C_GRAY));
            if (v == 0)                               /* killed */
                text_c((int32_t)x, (int32_t)y0 + 3, &FONT_XS, "KILL", tkc(HM[i], C_GRAY));
            else
                text_c((int32_t)x, (int32_t)y0 + 3, &FONT_XS, HN[i], tkc(HM[i], C_DIM));
        }
    }
}
/* DUSTY: a record turning (WOBBLE: off its centre, the track's wave stretching with it), the wave in
 * BITS' steps and RATE's held samples, NOISE as dust on the record and specks on the line */
static void fx_tdusty(float t)
{
    static float rot, gk[4];
    static const uint8_t MX[4] = {MX_BITS, MX_RATE, MX_WOB, MX_NOISE};
    int part = track_part(track()), i, z = 0;
    float bits, rate, wob, nz, cx = 40.0f, cy = 64.0f, wx, py = 0.0f, mid = 64.0f, amp = 30.0f, pk = 0.0f;
    for (i = 0; i < 4; i++)
        gk[i] = ease(gk[i], (float)pget(T_MIX, part, MX[i]) / 127.0f, 14.0f);
    bits = gk[0], rate = gk[1], wob = gk[2], nz = gk[3];
    eng_pscope_part = part;                          /* the track alone in the scope */
    rot += sc_dt * (3.5f + wob * 1.4f * fm_sinf(t * 3.46f));
    wx = wob * 4.0f * fm_sinf(t * 3.46f);
    for (i = 0; i < 4; i++)                           /* the record: grooves round a label */
        circle(cx + wx * 0.5f, cy, 30.0f - (float)i * 5.0f, i ? C_LINE : tkc(MX_WOB, C_GRAY));
    disc(cx + wx * 0.5f, cy, 9.0f, mode_col());
    disc(cx + wx * 0.5f + fm_cosf(rot) * 5.0f, cy + fm_sinf(rot) * 5.0f, 1.6f, C_BG);
    for (i = 0; i < (int)(nz * 14.0f); i++) {         /* dust */
        uint32_t hh = (uint32_t)i * 2654435761u;
        float a = rot + (float)(hh % 628u) / 100.0f, r = 12.0f + (float)((hh >> 10) % 17u);
        disc(cx + wx * 0.5f + fm_cosf(a) * r, cy + fm_sinf(a) * r, 0.9f, tkc(MX_NOISE, C_INK));
    }
    for (i = 0; i < 200; i++)                         /* the wave's height */
        pk = fm_maxf(pk, fm_fabsf(fx_wave(i, 200)));
    for (i = 0; i < 60 && z == 0; i++)                /* a rising zero crossing: the wave stands */
        if (fx_wave(i, 256) <= 0.0f && fx_wave(i + 1, 256) > 0.0f)
            z = i;
    {
        float g = pk > 0.01f ? 0.95f / pk : 0.0f, q = fm_exp2f(1.0f + (1.0f - bits) * 4.0f);
        int hold = 1 + (int)(rate * rate * 9.0f);
        for (i = 0; i < 160; i++) {
            float u = (float)i * (1.15f + 0.08f * wob * fm_sinf(t * 3.46f + (float)i * 0.02f)), v, y;
            int si = (int)u;
            if (rate > 0.01f)
                si -= si % hold;
            v = fx_wave(clampi(z + si, 0, 255), 256) * g;
            v = fm_clampf(v, -1.0f, 1.0f);
            if (bits > 0.01f)
                v = v + (fm_floorf(v * q + 0.5f) / q - v) * fm_minf(bits * 3.0f, 1.0f);
            y = mid - v * amp;
            if (i)
                wcol(76 + i, py, rate > 0.01f && (si % hold) ? py : y, 1.6f, rate > 0.01f ? tkc(MX_RATE, C_INK) : mode_col(), 1.0f);
            if (i && rate > 0.01f)
                wcol(76 + i, y, y, 1.6f, tkc(MX_RATE, C_INK), 1.0f);
            py = y;
        }
        if (bits > 0.01f) {                           /* the steps BITS leaves: lines across */
            int n = (int)q, j;
            for (j = -n; j <= n && n <= 8; j++)
                aline(76.0f, mid - (float)j / q * amp, 236.0f, mid - (float)j / q * amp, tkc(MX_BITS, C_DIM), 0.45f * fm_minf(bits * 3.0f, 1.0f));
        }
        if (pk <= 0.01f)
            text_c(156, vc(&FONT_XS, (int32_t)mid - 5, 10), &FONT_XS, "PLAY THE TRACK", C_DIM);
    }
    for (i = 0; i < (int)(nz * 30.0f); i++) {         /* specks on the line */
        uint32_t hh = (uint32_t)i * 2246822519u ^ (plat_ms() / 60u) * 3266489917u;
        disc(78.0f + (float)(hh % 156u), mid - amp + (float)((hh >> 9) % 60u), 0.9f, tkc(MX_NOISE, C_INK));
    }
    {                                                 /* the four, named, under it */
        static const char *const N[4] = {"BITS", "RATE", "WOBBLE", "NOISE"};
        for (i = 0; i < 4; i++)
            text_c(30 + i * 60, 108, &FONT_XS, N[i], gk[i] > 0.01f ? tkc(MX[i], C_INK) : C_DIM);
    }
}
/* COMP: the track's loudness going by, what comes in as an outline, what goes out filled in COMP's
 * colour, pressed under the line where it starts; how much it takes, on the right */
static void fx_tcomp(void)
{
    static float hin[56] X0X_POOL, hgr[56] X0X_POOL, acc;
    static float grs = 1.0f;
    int part = track_part(track()), i, cp = pget(T_MIX, part, MX_COMP);
    float amt = (float)cp / 127.0f, thr = fm_exp2f(-1.0f - amt * 4.5f), lv = (float)pget(T_MIX, part, MX_LEVEL) / 127.0f;
    float mid = 62.0f, hh = 40.0f, pk = fm_minf((float)eng_peak[part] / 16000.0f, 1.0f), db, ty;
    grs = ease(grs, eng_trk_gr[part], 20.0f);
    acc += sc_dt;
    if (acc > 0.03f) {                                /* the history: one column every 30 ms */
        acc = 0.0f;
        for (i = 0; i < 55; i++)
            hin[i] = hin[i + 1], hgr[i] = hgr[i + 1];
        hin[55] = pk;
        hgr[55] = eng_trk_gr[part];
    }
    ty = cp ? fm_minf(fm_sqrtf(thr * 2.0f), 1.0f) : 1.0f;   /* the threshold, as it is drawn (a square-root scale) */
    for (i = 0; i < 56; i++) {
        float x = 10.0f + (float)i * 3.4f, a = fm_sqrtf(hin[i]), o = fm_sqrtf(fm_minf(hin[i] * hgr[i] * (1.0f + amt * 1.4f), 1.0f));
        fbox(x, mid - o * hh, 2.4f, o * hh * 2.0f + 0.5f, 1.0f, cp ? tkc(MX_COMP, C_GRAY) : mixc(C_LINE, mode_col(), 0.6f), 1.0f);
        if (cp && a > o) {
            aline(x, mid - a * hh, x + 2.4f, mid - a * hh, C_GRAY, 0.8f);
            aline(x, mid + a * hh, x + 2.4f, mid + a * hh, C_GRAY, 0.8f);
        }
    }
    if (cp) {                                         /* the threshold: two plates pressing in */
        fbox(8.0f, mid - ty * hh - 3.0f, 194.0f, 2.5f * tkz(MX_COMP), 1.0f, tkc(MX_COMP, C_GRAY), 0.9f);
        fbox(8.0f, mid + ty * hh + 0.5f, 194.0f, 2.5f * tkz(MX_COMP), 1.0f, tkc(MX_COMP, C_GRAY), 0.9f);
    }
    db = grs < 0.999f ? -6.02f * fm_log2f(fm_maxf(grs, 0.01f)) : 0.0f;
    {                                                 /* how much: a meter from the top, and in dB */
        float m = fm_minf(db / 18.0f, 1.0f) * hh * 2.0f;
        char tx[8], *q = tx;
        fbox(212.0f, mid - hh, 8.0f, hh * 2.0f, 3.0f, C_LINE, 0.8f);
        if (m > 0.5f)
            fbox(212.0f, mid - hh, 8.0f, m, 3.0f, tkc(MX_COMP, C_GRAY), 1.0f);
        fbox(224.0f, mid + hh - hh * 2.0f * lv, 4.0f, hh * 2.0f * lv, 2.0f, tkc(MX_LEVEL, C_DIM), 1.0f);   /* LEVEL */
        if (db >= 0.5f) {
            *q++ = '-';
            q = put_i(q, (int)(db + 0.5f));
        } else {
            *q++ = '0';
        }
        put_s(q, " DB");
        text_c(120, 108, &FONT_XS, cp ? tx : "COMP OFF", cp ? tkc(MX_COMP, C_INK) : C_DIM);
    }
}

/* SENDS: the track on the left, how much of it goes into the shared DELAY (echoes, fading, going off to
 * the right) and the shared SPACE (a cloud swelling); the line to each as thick as its knob */
static void fx_tsends(float t)
{
    static float gd, gr;
    int part = track_part(track()), i;
    float pk = fm_minf((float)eng_peak[part] / 16000.0f, 1.0f), dl, rv;
    static float pkg;
    pkg = ease(pkg, pk, pk > pkg ? 30.0f : 5.0f);
    gd = ease(gd, (float)pget(T_MIX, part, MX_DLY) / 127.0f, 14.0f);
    gr = ease(gr, (float)pget(T_MIX, part, MX_REV) / 127.0f, 14.0f);
    dl = gd, rv = gr;
    fbox(8.0f, 46.0f, 52.0f, 36.0f, 6.0f, mode_col(), 0.35f + 0.5f * pkg);   /* the track */
    text_c(34, vc(&FONT_T, 46, 36), &FONT_T, TRACK_N[track()], C_INK);
    /* DELAY: up, echoes */
    if (dl > 0.005f || kfoc[1] > 0.01f)
        thick(60.0f, 54.0f, 98.0f, 42.0f, 0.8f + dl * 4.0f * tkz(MX_DLY), tkc(MX_DLY, C_GRAY));
    for (i = 0; i < 5; i++) {
        float x = 110.0f + (float)i * 25.0f, a = dl * fm_powf(0.62f, (float)i), r = 9.0f - (float)i * 0.8f;
        float ph = fm_fmodf_pos(t * 1.4f - (float)i * 0.18f, 1.0f);
        rframe((int32_t)(x - r), (int32_t)(42.0f - r), (int32_t)(r * 2.0f), (int32_t)(r * 2.0f), 3, sfade(tkc(MX_DLY, C_GRAY), fm_maxf(a, 0.12f)));
        if (a > 0.01f)
            disc(x, 42.0f, r * 0.5f * (1.0f - ph) * (0.4f + 0.6f * pkg), sfade(tkc(MX_DLY, C_GRAY), a));
    }
    text_r(232, 22, &FONT_XS, "DELAY", tkc(MX_DLY, C_DIM));
    /* SPACE: down, a cloud */
    if (rv > 0.005f || kfoc[2] > 0.01f)
        thick(60.0f, 74.0f, 100.0f, 92.0f, 0.8f + rv * 4.0f * tkz(MX_REV), tkc(MX_REV, C_GRAY));
    for (i = 0; i < 9; i++) {
        float x = 118.0f + (float)i * 13.0f, y = 92.0f + 4.0f * fm_sinf((float)i * 1.7f + t * 0.8f);
        float r = (4.0f + 7.0f * rv * (0.6f + 0.4f * fm_sinf((float)i * 2.3f + t * 1.1f))) * (0.7f + 0.3f * pkg);
        disc(x, y, r, sfade(tkc(MX_REV, C_GRAY), 0.12f + 0.45f * rv));
    }
    text_r(232, 108, &FONT_XS, "SPACE", tkc(MX_REV, C_DIM));
    text_c(34, 108, &FONT_XS, "INTO THE GLOBAL ONES", C_DIM);
}

static void draw_fx(void)
{
    static float tabx;
    int i;
    sc_clock();
    focus_run();
    fx_level_run();
    fx_knobs_run();
    if (ui.fx == FX_TRACK) {                           /* the track's: its name; the global ones held */
        char t[20];
        static float ttx;
        put_s(t, TRACK_N[track()]);
        fbox(1.0f, 2.0f, (float)tw(&FONT_T, t) + 10.0f, 15.0f, 4.0f, mode_col(), 1.0f);
        cv_text(6, vc(&FONT_T, 2, 15), &FONT_T, t, C_ONFILL);
        ttx = ease(ttx, (float)(tfx * 38), 18.0f);    /* 1.9: its effects, a tab sliding (KNOB 1's) */
        fbox(48.0f + ttx, 2.0f, 37.0f, 15.0f, 4.0f, mode_col(), 1.0f);   /* (as the global tabs) */
        for (i = 0; i < NTFX; i++) {
            float near = sat(1.0f - fm_fabsf(ttx - (float)(i * 38)) / 38.0f);
            text_c(48 + i * 38 + 18, vc(&FONT_T, 2, 15), &FONT_T, TFX_N[i], mixc(C_GRAY, C_ONFILL, near));
        }
    } else {
        tabx = ease(tabx, (float)((ui.fx - FX_FILTER) * 40), 18.0f);
        fbox(tabx + 1.0f, 2.0f, 38.0f, 15.0f, 4.0f, mode_col(), 1.0f);   /* the tab, sliding */
        for (i = FX_FILTER; i < NFXSLOTS; i++) {
            static const char *const S[NFXSLOTS] = {"TRK", "FILTER", "COLOR", "DELAY", "SPACE", "PUMP", "PERFORM"};
            float near = sat(1.0f - fm_fabsf(tabx - (float)((i - FX_FILTER) * 40)) / 40.0f);
            text_c((i - FX_FILTER) * 40 + 20, vc(&FONT_T, 2, 15), &FONT_T, S[i], mixc(C_GRAY, C_ONFILL, near));
        }
    }
    switch (ui.fx) {
    case FX_TRACK:
        if (tfx == TF_EQ)
            fx_teq();
        else if (tfx == TF_DUSTY)
            fx_tdusty(sc_t);
        else if (tfx == TF_COMP)
            fx_tcomp();
        else if (tfx == TF_SENDS)
            fx_tsends(sc_t);
        else
            fx_track(sc_t);
        break;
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
    int i, n, row = glo_row();
    const uint8_t *l = glo_list(&n);
    if (row < ui.glo_top)
        ui.glo_top = (uint8_t)row;
    if (row >= ui.glo_top + 6)
        ui.glo_top = (uint8_t)(row - 5);
    for (i = 0; i < 6 && ui.glo_top + i < n; i++) {
        int g = l[ui.glo_top + i], sel = g == ui.glo_sel;
        int32_t y = i * 23;
        char t[20];
        if (sel)
            box(2, y + 1, 230, 21, dim(C_KNOB(0), 3));
        cv_text(10, vc(sel ? &FONT_B : &FONT_S, y + 1, 21), sel ? &FONT_B : &FONT_S, GLO_N[g], sel ? C_INK : C_GRAY);
        if (g == G_MIDI || g == G_SYS || g == G_BACK) {   /* a list: an arrow */
            text_r(226, vc(&FONT_B, y + 1, 21), &FONT_B, g == G_BACK ? "<" : ">", sel ? C_KNOB(0) : C_AMB);
        } else if (glo_action(g) && g != G_ABOUT) {
            int armed = sel && ui.arm_t && plat_ms() - ui.arm_t <= 2500u;
            put_s(t, armed ? "TURN AGAIN" : g == G_PERF ? "OPEN" : "TURN TO RUN");
            if (sel)
                text_r(226, vc(&FONT_XS, y + 1, 21), &FONT_XS, t, armed ? C_WARN : C_KNOB(0));
        } else {
            glo_value(g, t);
            text_r(226, vc(&FONT_B, y + 1, 21), &FONT_B, t, sel ? C_KNOB(0) : C_AMB);
        }
    }
    if (n > 6) {   /* where in the list */
        int32_t h = MAIN_H * 6 / n, y = (MAIN_H - h) * ui.glo_top / (n - 6);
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
    if (inst_pend >= 0) {                              /* PRESETS turning: where it points, in a row of dots */
        /* the group (DRUM, or the synth's BASS KEYS PAD LEAD), the instrument, and a dot for each in the group */
        int pm = inst_pend < NDINST ? M_DRUM : M_SYNTH, i, g = 0, at = inst_pend, n = NDINST;
        uint16_t pc = pm == M_SYNTH ? trk_col(1 + layer_of(inst_pend - NDINST)) : trk_col(0);
        const char *gn = MODE_N[M_DRUM];
        if (pm == M_SYNTH) {                           /* 1.7: the layer, a dot for each of its synths */
            int L = layer_of(inst_pend - NDINST);
            gn = LAYER_N[L];
            for (n = 0, i = 0; i < NSYN; i++)
                if (layer_of(i) == L) {
                    if (i == inst_pend - NDINST)
                        at = n;
                    n++;
                }
            (void)g;
        }
        w = tw(&FONT_T, gn) + 8;
        box(0, 2, w, 15, pc);
        cv_text(4, vc(&FONT_T, 2, 15), &FONT_T, gn, C_ONFILL);
        x = cv_text(w + 5, vc(&FONT_B, 1, 17), &FONT_B, inst_name_at(inst_pend), C_INK) + 8;
        for (i = 0; i < n; i++)
            dot(x + i * 7, 10, i == at ? 2 : 1, i == at ? pc : C_LINE);
    } else {
        const char *gn = ui.mode == M_SYNTH ? LAYER_N[layer()] : MODE_N[M_DRUM];
        int k = pre_user(ui.mode);
        w = tw(&FONT_T, gn) + 8;
        box(0, 2, w, 15, mode_col());
        cv_text(4, vc(&FONT_T, 2, 15), &FONT_T, gn, C_ONFILL);
        x = cv_text(w + 5, vc(&FONT_B, 1, 17), &FONT_B, inst_name(ui.mode), C_INK) + 5;
        if (ui.flav[ui.mode] || flav_shown[ui.mode == M_SYNTH])
            cv_text(x, vc(&FONT_XS, 1, 17), &FONT_XS, flav_name(ui.mode),
                    k >= 0 && !user_used(ui.mode, k) ? C_DIM : k >= 0 ? mode_col() : C_GRAY);   /* USER: its colour, dim when empty */
    }
    if (inst_pend < 0) {                               /* 1.7: the synth layers, B C L, each a little meter:
                                                        * the one the keys play in the synth's colour, a layer
                                                        * with notes grey, an empty one a stub */
        int L;
        for (L = 0; L < NLAYER; L++) {
            int32_t h = 3 + (int32_t)(syn_lv01(L) * 9.0f + 0.5f), lx = 172 + L * 5;
            int any = 0, st;
            for (st = 0; st < bars() * 16 && !any; st++)
                any = synp_any_of(L, st);
            cv_rect(lx, 15 - h, 3, h, ui.mode == M_SYNTH && L == layer() ? trk_col(1 + L) : any ? dim(trk_col(1 + L), 9) : C_LINE);
        }
    }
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
    if (ui.rec || (sedit && (ui.frame & 16u)))         /* (STEP EDIT: blinking) */
        dot(232, 9, 4, C_REC);
    else if (ui.dirty)
        dot(233, 9, 1, C_GRAY);
    cv_commit(0, 0, 0);
}

/* -------------------------------------------------------------- the main area --- */
/* the mode change's wipe: a field in the new mode's colour sweeps in from the left and out to the
 * right (ease-out both ways), the mode's name on it as it passes the middle; under 250 ms */
/* a page turn: the new page uncovered behind an edge in the mode's colour, from the left going forward
 * (to a later page), from the right going back; what is not uncovered yet is plain background */
static void draw_flip(uint32_t el)
{
    float u = fm_minf((float)el / (float)PAGE_MS, 1.0f);
    int32_t e = (int32_t)(240.0f * u * u * (3.0f - 2.0f * u));   /* smoothstep: a turn, not a jump */
    uint16_t c = mode_col();
    if (page_dir > 0) {
        cv_rect(e, 0, 240 - e, MAIN_H, C_BG);
        cv_rect(e - 2, 0, 2, MAIN_H, c);
    } else {
        cv_rect(0, 0, 240 - e, MAIN_H, C_BG);
        cv_rect(240 - e, 0, 2, MAIN_H, c);
    }
}
/* PRESETS: the new instrument's entrance, over its own page (which already shows: the old one is not kept) */
#define INST_MS 160u                    /* short: the new instrument is there at once */
static int inst_family(void)                          /* 0 a kit, then the synth's group: 1 BASS 2 KEYS 3 PAD 4 LEAD */
{
    int g;
    if (ui.mode == M_DRUM)
        return 0;
    syn_at(ui.inst[M_SYNTH], &g);
    return 1 + g;
}
/* the family's sound as a line, -1..1 at x of 0..1: a kit's hits, a bass's slow swell, keys struck and dying,
 * a pad's two slow waves, a lead's saw */
static float fam_wave(int f, float x)
{
    float ph;
    switch (f) {
    case 0: ph = x * 4.0f - (float)(int)(x * 4.0f); return fm_expf(-ph * 9.0f) * (fm_sinf(ph * 60.0f) > 0.0f ? 1.0f : -1.0f);
    case 1: return fm_sinf(x * 6.2832f * 1.5f);
    case 2: ph = x * 2.0f - (float)(int)(x * 2.0f); return fm_expf(-ph * 3.5f) * fm_sinf(x * 6.2832f * 7.0f);
    case 3: return 0.6f * fm_sinf(x * 6.2832f * 1.0f) + 0.4f * fm_sinf(x * 6.2832f * 2.5f + 1.0f);
    default: ph = x * 5.0f - (float)(int)(x * 5.0f); return 1.0f - 2.0f * ph;
    }
}
/* the page opens from a line, and the line is the new instrument's sound (a kit's hits, a bass's swell, keys
 * dying away, a pad's slow waves, a lead's saw) in the first two knob colours; it flattens as the page opens
 * (the name is in the header already). Background only where the page is not open yet: no copy of the old page */
static void draw_inst_in(uint32_t el)
{
    float u = sat((float)el / (float)INST_MS), o = 1.0f - u;
    float e = 0.3f + 0.7f * (1.0f - o * o * o);           /* opens a third at once, then eases out */
    float h = (float)MAIN_H * e, amp = 18.0f * (1.0f - e) + 2.0f;
    float cy = (float)MAIN_H * 0.5f, py0 = 0.0f, py1 = 0.0f;
    int f = inst_family(), x;
    for (x = 0; x <= 240; x += 4) {
        float wv = fam_wave(f, (float)x / 240.0f) * amp;
        float t0 = cy - h * 0.5f - wv, b0 = cy + h * 0.5f + wv;
        if (t0 > 0.0f)
            cv_rect(x, 0, 4, (int32_t)t0, C_BG);
        if (b0 < (float)MAIN_H)
            cv_rect(x, (int32_t)b0, 4, MAIN_H - (int32_t)b0, C_BG);
        if (x) {
            aline((float)(x - 4), py0, (float)x, t0, C_KNOB(0), 1.0f);
            aline((float)(x - 4), py1, (float)x, b0, C_KNOB(1), 1.0f);
        }
        py0 = t0, py1 = b0;
    }
}
/* SAVE: a cassette rises over the page, its tape winds from one reel to the other, and it drops
 * away; the project is on the tape */
#define TAPE_MS 900u
static void draw_tape(uint32_t el)
{
    float u = (float)el / (float)TAPE_MS, ein = fm_minf((float)el / 140.0f, 1.0f), eout, dy, rl, rr, a;
    int32_t x = 54, y, k;
    eout = el > TAPE_MS - 180u ? (float)(el - (TAPE_MS - 180u)) / 180.0f : 0.0f;
    ein = ein * ein * (3.0f - 2.0f * ein);
    dy = 12.0f * (1.0f - ein) + 150.0f * eout * eout;
    y = 31 + (int32_t)dy;
    rbox(x, y, 132, 76, 8, C_LINE);
    rframe(x, y, 132, 76, 8, C_DIM);
    rbox(x + 8, y + 6, 116, 16, 3, C_KNOB(0));
    text_c(120, vc(&FONT_XS, y + 6, 16), &FONT_XS, tape_lbl, C_ONFILL);  /* its label */
    rbox(x + 16, y + 27, 100, 36, 7, C_BG);
    rl = 15.0f - 7.0f * u;                             /* the tape leaves the left reel ... */
    rr = 8.0f + 7.0f * u;                              /* ... for the right one */
    disc(92.0f, (float)y + 45.0f, rl, mixc(C_BG, C_KNOB(0), 0.55f));
    disc(148.0f, (float)y + 45.0f, rr, mixc(C_BG, C_KNOB(0), 0.55f));
    aline(92.0f, (float)y + 45.0f + rl, 120.0f, (float)y + 68.0f, C_KNOB(0), 1.0f);
    aline(120.0f, (float)y + 68.0f, 148.0f, (float)y + 45.0f + rr, C_KNOB(0), 1.0f);
    rbox(113, y + 66, 14, 5, 2, C_GRAY);              /* the head the tape runs over */
    for (k = 0; k < 2; k++) {                         /* the hubs turn */
        float cx = k ? 148.0f : 92.0f, cy = (float)y + 45.0f;
        int j;
        disc(cx, cy, 6.0f, C_INK);
        for (j = 0; j < 3; j++) {
            a = (float)el * 0.012f + (float)j * 2.0944f;
            aline(cx, cy, cx + 5.5f * fm_cosf(a), cy + 5.5f * fm_sinf(a), C_LINE, 1.0f);
        }
    }
}
int ui_animating(void) { return ui.page_t != 0 || tape_t != 0 || inst_t != 0; }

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
    eng_pscope_part = -1;                              /* synth EDIT asks for its track's samples */
    switch (ui.page) {
    case P_HOME: ui.mode == M_DRUM ? draw_drum_home() : draw_synth_play(); break;
    case P_EDIT: ui.mode == M_DRUM ? draw_drum_edit() : draw_synth_edit(); break;
    case P_SEQ: syn_seq() ? draw_syn_seq() : draw_drum_seq(); break;
    case P_MUTE: draw_mixer(); break;
    case P_ENV:
    case P_LFO:
    case P_ARP:
    case P_SCALE: draw_synpage(); break;
    case P_FX: draw_fx(); break;
    case P_GLO: draw_glo(); break;
    default: break;
    }
    if (ui.page_t) {
        uint32_t el = plat_ms() - ui.page_t;
        if (el >= PAGE_MS)
            ui.page_t = 0;
        else
            draw_flip(el);
    }
    if (inst_t) {
        uint32_t el = plat_ms() - inst_t;
        if (el >= INST_MS)
            inst_t = 0;
        else
            draw_inst_in(el);
    }
    if (tape_t) {
        uint32_t el = plat_ms() - tape_t;
        if (el >= TAPE_MS)
            tape_t = 0;
        else
            draw_tape(el);
    }
    cv_commit_rect(1, 0, MAIN_Y);
}

/* -------------------------------------------------------------- knob strip --- */
static void cell_value(int cx, int y, const char *num, const char *unit, uint16_t c)
{
    /* a word too wide for its cell (a long name) steps down a size or two, on the same baseline */
    static const felucca_font_t *const F[3] = {&FONT_B, &FONT_S, &FONT_XS};
    const felucca_font_t *f = F[0];
    int32_t w = 0, x, i;
    for (i = 0; i < 3; i++) {
        f = F[i];
        w = tw(f, num) + (unit[0] ? tw(&FONT_XS, unit) + 1 : 0);
        if (w <= 56)
            break;
    }
    x = cx - w / 2;
    x = cv_text(x, base_y(&FONT_B, y, f), f, num, c);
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
            put_s(put_s(put_s(t, inst_name(M_SYNTH)), "  "), ui.page == P_HOME ? "MACROS" : "SOUND");
        break;
    case P_SEQ: put_s(t, syn_seq() ? "SYNTH NOTES" : "BEAT"); break;
    case P_MUTE: put_s(t, "MIXER"); break;
    case P_FX:
        if (ui.fx == FX_TRACK)
            put_s(put_s(t, TRACK_N[track()]), "  FX");
        else
            put_s(put_s(t, "GLOBAL  "), FXSLOT_N[ui.fx]);
        break;
    default: put_s(t, PAGE_N[ui.page]); break;
    }
}

/* the strip's last line: what the keys and buttons do here, for a few seconds after the page shows,
 * then gone (less on the screen; the manual has it) */
#define FOOTER_MS 3000u
static const char *footer(void)
{
    if (perf_testing())
        return "HOME OR PLAY: STOP THE TEST";
    if (plat_ms() - footer_t >= FOOTER_MS)
        return "";
    switch (ui.page) {
    case P_HOME:
        return ui.mode == M_DRUM ? "SELECT: TRACK   BLACK KEYS PLAY" : "SELECT: TRACK   OCT- OCT+: OCTAVE";
    case P_EDIT: return ui.mode == M_DRUM ? "BLACK KEYS: VOICE   SEQ: STEPS" : "HOME: BACK   OCT- OCT+: OCTAVE";
    case P_SEQ:
        if (syn_seq())
            return sedit ? "KEYS: NOTE ON/OFF   REC: DONE" : "KEYS PLAY   STOPPED, REC: STEP EDIT";
        return "TAP: STEP ON/OFF   HOLD: VELOCITY, NUDGE";
    case P_MUTE: return "WHITE 1-4: MUTE TRACK   BLACK: VOICE";
    case P_FX: return ui.fx == FX_TRACK ? "THIS TRACK ONLY   HOLD FX: GLOBAL" : "KNOB 1: EFFECT   FX: TRACK";
    case P_GLO: return "KNOB 1: ROW   KNOB 2: VALUE   GLO: BACK";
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
    MIXIN(glo_sub);
    MIXIN(seq.playing);
    MIXIN(track());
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
        int dots = ui.page == P_FX && ui.fx != FX_TRACK;
        int32_t xd = 237 - (dots ? (NFXSLOTS - 1) * 5 : 0), xt;
        knob_tag(t);
        xt = xd - (dots ? 5 : 0) - tw(&FONT_XS, t);
        cv_rect(0, 5, xt - 5, 1, C_LINE);
        cv_text(xt, vc(&FONT_XS, 0, 11), &FONT_XS, t, C_HI);
        if (dots)
            for (i = FX_FILTER; i < NFXSLOTS; i++)
                cv_rect(xd + (i - FX_FILTER) * 5, 4, 3, 3, i == ui.fx ? C_HI : C_LINE);
    }
    cv_text(4, vc(&FONT_T, 70, 10), &FONT_T, footer(), C_DIM);
    if (ui.page == P_FX && ui.fx == FX_PERFORM) {     /* no knobs but KNOB 1: how it plays, in their place */
        text_c(150, vc(&FONT_B, 18, 22), &FONT_B, "HOLD A WHITE KEY", C_INK);
        text_c(150, vc(&FONT_XS, 42, 12), &FONT_XS, seq.playing ? "KEYS 1-16 . LET GO TO STOP" : "PLAY FIRST: IT WORKS ON THE MIX", seq.playing ? C_GRAY : C_WARN);
    }
    for (i = 0; i < 4; i++) {
        const knob_t *kn = &k[i];
        char num[20], unit[8];
        int cx = i * 60 + 30, val = kget(kn), m = kmax(kn), touched = ui.touched == i;
        uint16_t col = C_KNOB(i);                     /* each knob its own colour, everywhere */
        const x0x_param_t *d = kn->kind == K_PARAM || kn->kind == K_SEND ? engine_param(kn->t, kn->v, kn->i) : 0;
        if (i && !(ui.page == P_FX && ui.fx == FX_PERFORM && i > 1))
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
        if ((d && d->names && d->max < 12) || kn->kind == K_STALLS || kn->kind == K_FXPOS || kn->kind == K_TFXPOS || kn->kind == K_GLOROW) {   /* a switch: its positions as pips */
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
    if (ui.rec || (sedit && blink))
        b |= 1u << B_REC;
    if (ui.page != P_MUTE || blink)
        b |= 1u << PAGE_LED[ui.page];
    if (ui.mode == M_SYNTH && ui.oct > 0)
        b |= 1u << B_OCTUP;
    if (ui.mode == M_SYNTH && ui.oct < 0)
        b |= 1u << B_OCTDN;
    if (proj.set.keyled && ui.page == P_MUTE) {        /* MIXER: the tracks that play (white 1-4), the voices (black) */
        for (i = 0; i < NTRACK; i++)
            if (!(synl()->mute >> i & 1u))
                k |= 1u << WHITE_KEY[i];
        for (i = 0; i < NROLE; i++)
            if (!muted((int)i))
                k |= 1u << BLACK_KEY[i];
    } else if (proj.set.keyled) {                      /* bright: on / chosen; dim: there, not chosen */
        if (ui.mode == M_DRUM) {
            const dpart_t *dp = drums();
            int ph = view_ph(), b0 = bar0();
            for (i = 0; i < 16; i++) {                 /* the voice's steps, the playhead blinking through */
                int on = sm_get(dp->hit[veng(ui.voice)], b0 + (int)i);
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
        } else if (sedit && ui.page == P_SEQ) {        /* 1.8: STEP EDIT: the keys of the step's notes bright, the */
            for (i = 0; i < NKEYS; i++) {              /* scale (MODE on) dim: a note is found to take it off */
                int j, n = knote((int)i), on = 0;
                for (j = 0; j < SYNP_N; j++)
                    on |= synp()->note[sedit_pos][j] == n;
                if (on)
                    k |= 1u << i;
                else if (proj.set.harm[2] && scale_degree(n, proj.set.harm[0], proj.set.harm[1]) >= 0)
                    d |= 1u << i;
            }
        } else if (proj.set.harm[2]) {                 /* (MODE OFF: no scale on the keys) */
            for (i = 0; i < NKEYS; i++) {              /* the keyboard: SEL's scale dim, its key bright */
                int dg = scale_degree(knote((int)i), proj.set.harm[0], proj.set.harm[1]);
                if (dg == 0)
                    k |= 1u << i;
                else if (dg > 0)
                    d |= 1u << i;
            }
        }
    }
    if (proj.set.keyled && ui.page == P_FX && ui.fx == FX_PERFORM) {   /* PERFORM: the sixteen pads dim, held bright */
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
    palette_set(0);
    for (i = 0; i < 4; i++)
        blit_hash[i] = 0;
    user_scan();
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

/* the screen at rest: 30 s untouched, nothing playing or sounding. Four pads in the knobs'
 * colours, dimmed, drift on slow orbits and breathe once a bar at the tempo; the instrument's
 * name and the tempo stay. Drawn whole at a few frames a second; anything wakes it. */
#define IDLE_MS 30000u
static uint8_t idle_on;
static int idle_now(void)
{
    uint32_t i;
    if (seq.playing || seq.req_stop || ui.rec || ui.page_t || tape_t || inst_t || perf_testing() || ui.page == P_PERF ||
        plat_ms() - ui.act_t < IDLE_MS)
        return 0;
    for (i = 0; i < NPARTS; i++)
        if (eng_peak[i] > 300u)                        /* still sounding (a tail, MIDI from outside) */
            return 0;
    return 1;
}
static void draw_idle(void)
{
    float t = (float)(plat_ms() - ui.act_t - IDLE_MS) / 1000.0f;
    float bar = seq.bpm > 1.0f ? 240.0f / seq.bpm : 2.0f, ph = t / bar - (float)(int32_t)(t / bar);
    float br = 0.5f - 0.5f * fm_cosf(6.2832f * ph);    /* one breath a bar */
    float in = fm_minf(t / 1.5f, 1.0f);                /* it fades in */
    char b[12];
    int32_t y0, k;
    for (y0 = 0; y0 < 240; y0 += 120) {
        cv_begin(240, 120, C_BG);
        cv_oy = -y0;
        cv_y0 = 0;
        cv_y1 = 120;
        for (k = 0; k < 4; k++) {
            float a = t * (0.11f + 0.03f * (float)k) + (float)k * 1.5708f;
            float cx = 120.0f + 62.0f * fm_cosf(a), cy = 104.0f + 44.0f * fm_sinf(a * 1.3f);
            float r = 13.0f + 5.0f * br;
            circle(cx, cy, r + 8.0f + 10.0f * br, mixc(C_BG, C_KNOB(k), 0.18f * in));
            disc(cx, cy, r, mixc(C_BG, C_KNOB(k), (0.30f + 0.15f * br) * in));
        }
        text_c(120, 196, &FONT_M, inst_name_at(inst_pos()), mixc(C_BG, C_GRAY, in));
        put_s(put_i(b, (int)(seq.bpm + 0.5f)), " BPM");
        text_c(120, 222, &FONT_XS, b, mixc(C_BG, C_DIM, in));
        cv_oy = 0;
        cv_blit(0, (uint32_t)y0);
    }
}

static float fall_pk = 1.0f, fall_hit;
void ui_frame(void)
{
    uint32_t i;
    input();
    engine_syn_midi(!syn_acid());
    autosave();
    perf_test_tick();
    if (ui.page == P_PERF && !perf_testing())
        perf_window(0);
    {                                                  /* meters and hits fall by the clock, not the frame:
                                                        * at 15 frames a second as fast as at 60, so the
                                                        * pictures die away with the sound */
        static uint32_t fall_t;
        uint32_t now = plat_ms(), el = fall_t ? now - fall_t : 16u;
        fall_t = now;
        el = el > 200u ? 200u : el;
        fall_pk = fm_expf(-(float)el / 55.0f);
        fall_hit = fm_expf(-(float)el / 110.0f);
    }
    for (i = 0; i < NPARTS; i++)
        eng_peak[i] = (uint16_t)((float)eng_peak[i] * fall_pk);
    for (i = 0; i < NLAYER; i++) {                     /* each synth layer's own level (ACID's: the 303's) */
        float v = (acid_mask() >> i & 1) ? (float)eng_peak[PART_303A] : engine_syn_peak((int)i) * 32768.0f;
        syn_lv[i] = fm_maxf(syn_lv[i] * fall_pk, v);
    }
    for (i = 0; i < NKIT * NDRUM; i++) {               /* the drum voices' hits fall away */
        static uint8_t seen[NKIT * NDRUM];
        volatile uint8_t *h = &eng_hit[i / NDRUM][i % NDRUM];
        if (*h > seen[i])                              /* a new hit: its time, for the stages */
            hit_t[i / NDRUM][i % NDRUM] = plat_ms() | 1u;
        *h = (uint8_t)(*h ? (float)*h * fall_hit - 0.5f : 0.0f);
        seen[i] = *h;
    }
    if (idle_now()) {
        idle_on = 1;
        draw_idle();
    } else {
        if (idle_on) {                                 /* woken: everything again */
            idle_on = 0;
            ui_redraw();
        }
        ui_kick = 0;
        draw_header();
        input_keys();
        draw_main();
        input_keys();
        draw_knobs();
    }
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
    if (ui_kick)                                       /* touched: show it now (a knob's value, a pad's light) */
        return engine_guard_active() || load >= 85u ? 33u : 4u;
    if (idle_on)
        return 66u;                                    /* at rest: a slow drift needs few frames */
    if (engine_guard_active() || load >= 85u)
        return 66u;
    if (load >= 70u)
        return 50u;
    if (ui.page_t || tape_t || inst_t || load < 50u)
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
