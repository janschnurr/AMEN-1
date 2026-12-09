/* SPDX-License-Identifier: GPL-3.0-only */
/* AMEN-1 SYNTH instruments and their flavors (SPEC.md 7).
 *
 * A flavor is a finished sound on one engine: the SYNTH part's (dsp/synth.c: Felucca's ANALOG or
 * WHEEL, or the FM engine on msfa) or X0X's 303 (ACID). It sets every parameter of the part (SP_*); its four
 * macros are the play page's knobs, four more are EDIT's. Values were set by reading the engines,
 * not by ear yet: tuned with the user's A/B feedback. */
#include "../dsp/synth.h"

#define SYN_ACID 0xFE                  /* the flavor plays X0X's 303, not the SYNTH part */

typedef struct {
    int8_t lo;
    uint8_t hi;
    const char *const *names;
    const char *label;
} sparam_t;

static const char *const SN_WAVE[] = {"SAW", "SQR", "TRI", "SIN", "PWM", "SYNC", "SUB"};
static const char *const SN_REG[] = {"8'", "16'+8'", "4'", "JAZZ", "PERC", "GOSP", "ROCK", "FLUTE",
                                     "SOFT", "BRIGHT", "HOLLOW", "REED", "STRING", "BASS", "SMITH", "FULL"};
static const char *const SN_PERC[] = {"OFF", "2ND", "2ND S", "3RD", "3RD S", "2+3", "2+3 S"};
static const char *const SN_ROTR[] = {"STOP", "SLOW", "FAST"};
static const char *const SN_DEST[] = {"PITCH", "CUTOFF", "AMP", "SHAPE"};
static const char *const SN_ONOFF[] = {"POLY", "MONO"};
static const char *const SN_FMPAT[] = {"RHODES", "WURLI", "PIANO", "BELL", "BASS", "PAD", "MARIMBA", "NYLON"};   /* gen_amen_fm6.py's order */

/* each parameter's range and name, per engine (E0..E7 differ; the rest are the host's) */
static const sparam_t SP_ANALOG[8] = {
    {0, 6, SN_WAVE, "WAVE"}, {0, 127, 0, "DETUNE"}, {0, 127, 0, "MIX"}, {0, 127, 0, "NOISE"},
    {0, 127, 0, "CUTOFF"}, {0, 127, 0, "RESO"}, {0, 127, 0, "DRIVE"}, {0, 127, 0, "KEYTRK"}};
static const sparam_t SP_WHEEL[8] = {
    {0, 15, SN_REG, "BARS"}, {-8, 8, 0, "SUB"}, {-8, 8, 0, "BODY"}, {-8, 8, 0, "TOP"},
    {0, 6, SN_PERC, "PERC"}, {0, 127, 0, "CLICK"}, {0, 127, 0, "DRIVE"}, {0, 2, SN_ROTR, "ROTOR"}};
static const sparam_t SP_FM[8] = {
    {0, 7, SN_FMPAT, "PATCH"}, {0, 127, 0, "FEEDBK"}, {0, 127, 0, "BRIGHT"}, {0, 127, 0, "DETUNE"},
    {0, 127, 0, "VIBRATO"}, {0, 0, 0, "-"}, {0, 0, 0, "-"}, {0, 0, 0, "-"}};
static const sparam_t SP_HOST[SP_NUM - 8] = {
    {0, 127, 0, "ATTACK"}, {0, 127, 0, "DECAY"}, {0, 127, 0, "SUSTAIN"}, {0, 127, 0, "RELEASE"},
    {0, 2, 0, "FILTER"}, {0, 1, SN_ONOFF, "VOICES"}, {0, 127, 0, "GLIDE"}, {-64, 63, 0, "ENV AMT"},
    {0, 127, 0, "RATE"}, {0, 127, 0, "DEPTH"}, {0, 3, SN_DEST, "TARGET"}, {0, 127, 0, "LEVEL"}};
static const sparam_t *sparam(int eng, int i)
{
    if (i >= 8)
        return &SP_HOST[i - 8];
    return eng == SYN_WHEEL ? &SP_WHEEL[i] : eng == SYN_FM ? &SP_FM[i] : &SP_ANALOG[i];
}

typedef struct {
    const char *name;                  /* <= 9 characters */
    uint8_t eng;                       /* SYN_ANALOG, SYN_WHEEL, SYN_FM or SYN_ACID */
    uint8_t p[SP_NUM];                 /* (all 0..127) E0..E7, ATK DEC SUS REL, FTYPE MONO GLIDE FENV, LRATE LDEPTH LDEST, LEVEL */
    uint8_t macro[4], edit[4];         /* the play page's knobs, EDIT's (SP_* indices) */
} sflavor_t;

typedef struct {
    const char *name;
    uint8_t nflav;
    sflavor_t flav[5];
} sinstrument_t;

#define SM_PAD {SP_E4, SP_E5, SP_E1, SP_LDEPTH}, {SP_E0, SP_E2, SP_E3, SP_LRATE}
/* FM: E0 the patch, E1 feedback and E2 brightness (64 = the patch's), E3 detune, E4 the patch's vibrato;
 * the ADSR only shortens the patch's own envelopes (SUS 127 and a long REL leave them as they are) */
#define SM_FMKEYS {SP_E2, SP_E1, SP_REL, SP_E4}, {SP_E3, SP_DEC, SP_SUS, SP_LDEPTH}
#define NSINST 4
static const sinstrument_t SINST[NSINST] = {
    {"BASS", 5, {
        {"SUB", SYN_ANALOG, {3, 0, 0, 0, 40, 0, 10, 0, 1, 60, 110, 25, 0, 1, 20, 0, 40, 0, 0, 110},
         {SP_E6, SP_GLIDE, SP_ATK, SP_REL}, {SP_E0, SP_E4, SP_DEC, SP_SUS}},
        {"REESE", SYN_ANALOG, {0, 22, 64, 0, 58, 25, 30, 40, 1, 60, 120, 30, 0, 1, 25, 10, 30, 25, 1, 100},
         {SP_E1, SP_E4, SP_E5, SP_GLIDE}, {SP_E6, SP_LRATE, SP_LDEPTH, SP_REL}},
        {"808 BASS", SYN_ANALOG, {3, 0, 0, 0, 80, 0, 60, 0, 0, 80, 0, 55, 0, 1, 50, 0, 40, 0, 0, 110},
         {SP_E6, SP_DEC, SP_GLIDE, SP_REL}, {SP_E0, SP_E4, SP_ATK, SP_FENV}},
        {"ACID", SYN_ACID, {0}, {0}, {0}},
        {"FM", SYN_FM, {4, 64, 64, 0, 0, 0, 0, 0, 0, 64, 127, 40, 0, 1, 20, 0, 40, 0, 1, 110},
         {SP_E2, SP_E1, SP_GLIDE, SP_REL}, {SP_E3, SP_DEC, SP_SUS, SP_LDEPTH}},
    }},
    {"KEYS", 5, {
        {"RHODES", SYN_FM, {0, 64, 64, 6, 25, 0, 0, 0, 0, 64, 127, 100, 0, 0, 0, 0, 30, 0, 2, 100}, SM_FMKEYS},
        {"WURLI", SYN_FM, {1, 64, 70, 4, 15, 0, 0, 0, 0, 64, 127, 95, 0, 0, 0, 0, 30, 0, 2, 100}, SM_FMKEYS},
        {"ORGAN", SYN_WHEEL, {15, 0, 0, 0, 0, 30, 20, 1, 0, 64, 127, 45, 0, 0, 0, 0, 40, 0, 0, 90},
         {SP_E0, SP_E4, SP_E6, SP_E7}, {SP_E1, SP_E2, SP_E3, SP_E5}},
        {"HOUSE ORG", SYN_WHEEL, {4, 0, 0, 2, 2, 50, 30, 0, 0, 40, 90, 20, 0, 0, 0, 0, 40, 0, 0, 95},
         {SP_E0, SP_E4, SP_E6, SP_REL}, {SP_E1, SP_E2, SP_E3, SP_E5}},
        {"HOUSE PNO", SYN_FM, {2, 64, 72, 8, 0, 0, 0, 0, 0, 64, 127, 85, 0, 0, 0, 0, 30, 0, 2, 100}, SM_FMKEYS},
    }},
    {"PAD", 4, {
        {"WARM", SYN_ANALOG, {0, 20, 64, 4, 60, 10, 0, 32, 80, 90, 110, 95, 0, 0, 0, 10, 20, 10, 1, 90}, SM_PAD},
        {"AIR", SYN_ANALOG, {4, 8, 40, 30, 85, 20, 0, 48, 70, 90, 100, 100, 0, 0, 0, 0, 25, 20, 3, 85}, SM_PAD},
        {"STRINGS", SYN_ANALOG, {0, 25, 64, 0, 70, 10, 0, 32, 70, 90, 115, 90, 0, 0, 0, 5, 40, 8, 0, 90}, SM_PAD},
        {"FM PAD", SYN_FM, {5, 64, 64, 8, 20, 0, 0, 0, 0, 64, 127, 115, 0, 0, 0, 0, 30, 0, 2, 95}, SM_FMKEYS},   /* Felucca's SOFT PAD */
    }},
    {"LEAD", 5, {
        {"BELL", SYN_FM, {3, 64, 64, 10, 0, 0, 0, 0, 0, 64, 127, 115, 0, 0, 0, 0, 30, 0, 2, 95}, SM_FMKEYS},
        {"PLUCK", SYN_ANALOG, {0, 8, 50, 0, 30, 40, 0, 64, 0, 60, 0, 60, 0, 0, 0, 55, 0, 0, 0, 100},
         {SP_E4, SP_FENV, SP_DEC, SP_E5}, {SP_E0, SP_E1, SP_E2, SP_REL}},
        {"SOFT LEAD", SYN_ANALOG, {2, 10, 64, 0, 70, 20, 0, 64, 20, 70, 100, 50, 0, 1, 30, 10, 60, 10, 0, 95},
         {SP_E4, SP_GLIDE, SP_LDEPTH, SP_E6}, {SP_E0, SP_E1, SP_LRATE, SP_REL}},
        {"MARIMBA", SYN_FM, {6, 64, 64, 4, 0, 0, 0, 0, 0, 90, 127, 80, 0, 0, 0, 0, 30, 0, 2, 100},   /* Felucca's WOOD BARS */
         {SP_E2, SP_E1, SP_DEC, SP_E3}, {SP_REL, SP_SUS, SP_E4, SP_LDEPTH}},
        {"NYLON", SYN_FM, {7, 64, 64, 6, 0, 0, 0, 0, 0, 90, 127, 90, 0, 0, 0, 0, 30, 0, 2, 100},     /* Felucca's NYLON PICK */
         {SP_E2, SP_E1, SP_DEC, SP_E3}, {SP_REL, SP_SUS, SP_E4, SP_LDEPTH}},
    }},
};

/* ---- each synth instrument's factory presets (ALGORITHM), in PRESETS' order (BASS, KEYS, PAD, LEAD) ----
 * The first is the instrument as above; the other two change a few of its parameters (SP_* indices, raw values
 * as in p[]). ACID's change X0X's 303 (T_303 voice 0: 0 CUTOFF 1 RESO 2 ENVMOD 3 DECAY 4 ACCENT 8 DRIVE),
 * its first the 303's own defaults. Set by reading the engines: tuned with the user's feedback. */
typedef struct {
    const char *name;                  /* <= 7 characters */
    uint8_t n;
    uint8_t i[5];
    int8_t v[5];
} svar_t;
typedef struct {
    const char *base;                  /* the first preset's name */
    svar_t var[2];
} spreset_t;
#define NSFAC 3                        /* factory presets per synth instrument */
#define NSYN 19                        /* synth instruments: every flavor above, one row */
#define ACID_N 6
static const uint8_t ACID_P[ACID_N] = {0, 1, 2, 3, 4, 8};
static const spreset_t SPRE[NSYN] = {
    /* BASS */
    {"DEEP", {{"PUNCH", 5, {SP_E6, SP_E4, SP_DEC, SP_SUS, SP_FENV}, {55, 70, 35, 80, 20}},
              {"GLIDE", 2, {SP_GLIDE, SP_REL}, {80, 40}}}},                                   /* SUB */
    {"CLASSIC", {{"WIDE", 3, {SP_E1, SP_LDEPTH, SP_LRATE}, {50, 45, 20}},
                 {"GROWL", 4, {SP_E6, SP_E5, SP_E4, SP_FENV}, {90, 60, 70, 30}}}},           /* REESE */
    {"LONG", {{"SHORT", 2, {SP_DEC, SP_REL}, {40, 25}},
              {"DIRTY", 2, {SP_E6, SP_E4}, {110, 100}}}},                                    /* 808 BASS */
    {"CLASSIC", {{"SQUELCH", 4, {1, 2, 0, 4}, {110, 110, 50, 100}},
                 {"DEEP", 4, {0, 1, 3, 8}, {34, 70, 100, 30}}}},                             /* ACID: 303 pots */
    {"CLASSIC", {{"SOFT", 2, {SP_E2, SP_E1}, {40, 40}},
                 {"HARD", 2, {SP_E2, SP_E1}, {95, 90}}}},                                    /* FM */
    /* KEYS */
    {"CLASSIC", {{"SOFT", 3, {SP_E2, SP_E1, SP_E4}, {44, 52, 15}},
                 {"DIRTY", 3, {SP_E2, SP_E1, SP_E4}, {90, 84, 35}}}},                        /* RHODES */
    {"CLASSIC", {{"MELLOW", 2, {SP_E2, SP_E1}, {48, 54}},
                 {"BARK", 2, {SP_E2, SP_E1}, {96, 88}}}},                                    /* WURLI */
    {"FULL", {{"JAZZ", 4, {SP_E0, SP_E4, SP_E6, SP_E7}, {3, 3, 10, 1}},
              {"ROCK", 3, {SP_E0, SP_E6, SP_E7}, {6, 80, 2}}}},                              /* ORGAN */
    {"CLASSIC", {{"STAB", 3, {SP_DEC, SP_SUS, SP_REL}, {25, 20, 10}},
                 {"BRIGHT", 3, {SP_E3, SP_E5, SP_E6}, {6, 80, 50}}}},                        /* HOUSE ORG */
    {"CLASSIC", {{"BRIGHT", 2, {SP_E2, SP_E1}, {100, 72}},
                 {"MELLOW", 2, {SP_E2, SP_REL}, {44, 50}}}},                                 /* HOUSE PNO */
    /* PAD */
    {"CLASSIC", {{"DARK", 2, {SP_E4, SP_E1}, {35, 14}},
                 {"SLOW", 3, {SP_ATK, SP_REL, SP_LDEPTH}, {115, 120, 25}}}},                 /* WARM */
    {"CLASSIC", {{"BRIGHT", 2, {SP_E4, SP_E3}, {110, 50}},
                 {"SOFT", 3, {SP_E4, SP_E3, SP_ATK}, {60, 15, 100}}}},                       /* AIR */
    {"CLASSIC", {{"WIDE", 2, {SP_E1, SP_LDEPTH}, {45, 20}},
                 {"STACC", 4, {SP_ATK, SP_DEC, SP_SUS, SP_REL}, {10, 50, 40, 30}}}},         /* STRINGS */
    {"CLASSIC", {{"GLASS", 2, {SP_E2, SP_E3}, {95, 14}},
                 {"WARM", 2, {SP_E2, SP_E1}, {40, 50}}}},                                    /* FM PAD */
    /* LEAD */
    {"CLASSIC", {{"SOFT", 1, {SP_E2}, {44}},
                 {"CHIME", 2, {SP_E2, SP_E3}, {100, 18}}}},                                  /* BELL */
    {"CLASSIC", {{"SHORT", 2, {SP_DEC, SP_REL}, {35, 30}},
                 {"SQUARE", 3, {SP_E0, SP_E5, SP_FENV}, {1, 20, 40}}}},                      /* PLUCK */
    {"CLASSIC", {{"BRIGHT", 2, {SP_E4, SP_E6}, {100, 40}},
                 {"VIBRATO", 2, {SP_LDEPTH, SP_LRATE}, {30, 70}}}},                          /* SOFT LEAD */
    {"CLASSIC", {{"SOFT", 1, {SP_E2}, {44}},
                 {"HARD", 2, {SP_E2, SP_E1}, {96, 80}}}},                                    /* MARIMBA */
    {"CLASSIC", {{"SOFT", 1, {SP_E2}, {44}},
                 {"BRIGHT", 1, {SP_E2}, {96}}}},                                             /* NYLON */
};
