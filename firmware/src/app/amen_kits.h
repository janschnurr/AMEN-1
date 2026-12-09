/* SPDX-License-Identifier: GPL-3.0-only */
/* AMEN-1 drum instruments and their flavors (SPEC.md 6).
 *
 * There are two drum engines, X0X's: the 909 (9W9, circuit models plus sampled hats and cymbals)
 * and the 808 (8W8, circuit models). Every instrument is a voicing of one of them, so a new kit
 * costs no RAM and no CPU: the 707 and the SP-12 sit on the 909 engine (the 707 sampled and clean,
 * the SP-12 12-bit and gritty through each voice's CRUSH stage), the 606 on the 808 engine (small,
 * tight, bright).
 *
 * A flavor is a finished sound to start from: the engine's own defaults with a few pots moved. It
 * sets every sound pot of the instrument's engine; the mix stays the player's (PAN, REV, DLY).
 * Pots are named, not numbered, so a table keeps its meaning when an engine's list grows.
 *
 * The values were set by reading the engines and the machines' manuals, not by ear yet: M2 tunes
 * them with A/B comparisons on the device. */

/* the roles, one per black key (ROLE_ENG maps them to each engine's voices) */
enum { R_BD, R_SD, R_CP, R_CH, R_OH, R_LT, R_MT, R_HT, R_RS, R_X1, R_X2 };   /* X1: CR / CY, X2: RD / CB */

typedef struct {
    uint8_t role;
    const char *pot;                   /* the engine's name for it (case does not matter) */
    uint8_t v;
} kpot_t;
#define KEND {0xFF, 0, 0}

/* a voice's drive stage: CRUSH quantises and decimates (12-bit-ish at a moderate drive), SAT
 * rounds the peaks */
enum { DIST_SAT = 2, DIST_CRUSH = 6, DIST_SP12 = 7 };
#define CRUSH(r, d) {r, "Dist", DIST_CRUSH}, {r, "Drive", d}
#define SP12(r, d) {r, "Dist", DIST_SP12}, {r, "Drive", d}   /* 12 bit, 26.04 kHz, a soft clip into it */
#define SAT(r, d) {r, "Dist", DIST_SAT}, {r, "Drive", d}

typedef struct {
    const char *name;                  /* <= 9 characters (the header) */
    const kpot_t *pots;
} flavor_t;

typedef struct {
    const char *name;                  /* <= 5 characters */
    uint8_t kit;                       /* the engine: 0 = 909, 1 = 808 (X0X's kit numbers) */
    uint8_t nflav;
    flavor_t flav[5];
} instrument_t;

/* ---- 808: the long boom, the hand claps, the cowbell ------------------------------------------ */
static const kpot_t F808_CLASSIC[] = {KEND};
static const kpot_t F808_BOOMBAP[] = {
    {R_BD, "Decay", 56}, {R_BD, "Tune", 56}, {R_BD, "Tone", 30}, {R_BD, "Attack", 70}, {R_BD, "Level", 72}, SAT(R_BD, 40),
    {R_SD, "Tune", 56}, {R_SD, "Tone", 40}, {R_SD, "Snappy", 70}, {R_SD, "Decay", 127}, SAT(R_SD, 36),
    {R_CH, "Tune", 44}, {R_CH, "Decay", 44}, {R_CH, "Level", 34}, SP12(R_CH, 12),
    {R_OH, "Tune", 44}, {R_OH, "Decay", 66}, {R_OH, "Level", 44}, SP12(R_OH, 12), {R_RS, "Level", 64}, KEND};
static const kpot_t F808_DNB[] = {
    {R_BD, "Decay", 46}, {R_BD, "Tune", 80}, {R_BD, "Attack", 74}, {R_BD, "Tone", 56},
    {R_SD, "Tune", 92}, {R_SD, "Snappy", 112}, {R_SD, "Tone", 86}, {R_SD, "Decay", 82}, {R_SD, "Level", 74},
    {R_CH, "Decay", 30}, {R_CH, "Level", 56}, {R_CH, "Tune", 74}, {R_RS, "Level", 58}, KEND};
static const kpot_t F808_HOUSE[] = {
    {R_BD, "Decay", 98}, {R_BD, "Tune", 58}, {R_BD, "Attack", 40}, {R_BD, "Level", 70},
    {R_CP, "Level", 74}, {R_CP, "Decay", 72}, {R_CH, "Level", 60}, {R_OH, "Decay", 62},
    {R_X2, "Level", 44}, KEND};
static const kpot_t F808_LOFI[] = {
    {R_BD, "Tone", 24}, {R_BD, "Decay", 80}, CRUSH(R_BD, 40),
    {R_SD, "Tone", 40}, {R_SD, "Snappy", 64}, CRUSH(R_SD, 46),
    {R_CP, "Level", 56}, CRUSH(R_CP, 46), {R_CH, "Tune", 48}, CRUSH(R_CH, 50),
    {R_OH, "Tune", 48}, CRUSH(R_OH, 50), KEND};

/* ---- 909: the punch, the snappy snare, the sampled hats --------------------------------------- */
static const kpot_t F909_CLASSIC[] = {KEND};
static const kpot_t F909_HOUSE[] = {
    {R_BD, "Decay", 104}, {R_BD, "Attack", 24}, {R_BD, "Tune", 30},
    {R_CP, "Level", 116}, {R_CP, "Tail", 76}, {R_OH, "Decay", 104}, {R_CH, "Decay", 76},
    {R_X2, "Level", 56}, KEND};
static const kpot_t F909_DNB[] = {
    {R_BD, "Tune", 46}, {R_BD, "Decay", 56}, {R_BD, "Attack", 52}, SAT(R_BD, 40),
    {R_SD, "Tune", 94}, {R_SD, "Tone", 90}, {R_SD, "Snappy", 96}, {R_SD, "Decay", 30}, {R_SD, "Drive", 60},
    {R_CH, "Decay", 60}, {R_CH, "Tune", 74}, KEND};
static const kpot_t F909_GARAGE[] = {
    {R_BD, "Decay", 70}, {R_BD, "Tune", 38}, {R_SD, "Tune", 80}, {R_SD, "Snappy", 50}, {R_SD, "Decay", 30},
    {R_RS, "Level", 116}, {R_RS, "Tune", 70}, {R_CH, "Decay", 70}, {R_CH, "Tune", 72}, {R_CP, "Tail", 50}, KEND};

/* ---- 707: clean, short, a little thin; no drive anywhere -------------------------------------- */
#define K707_BASE \
    {R_BD, "Decay", 60}, {R_BD, "Attack", 30}, {R_BD, "Tune", 40}, {R_BD, "Pitch", 30}, \
    {R_SD, "Snappy", 50}, {R_SD, "Tone", 80}, {R_SD, "Decay", 26}, {R_SD, "Drive", 0}, \
    {R_CP, "Drive", 0}, {R_CP, "Tail", 46}, {R_RS, "Drive", 0}, \
    {R_LT, "Drive", 0}, {R_MT, "Drive", 0}, {R_HT, "Drive", 0}, \
    {R_LT, "Decay", 80}, {R_MT, "Decay", 76}, {R_HT, "Decay", 76}
static const kpot_t F707_CLASSIC[] = {K707_BASE, {R_CH, "Decay", 60}, {R_CH, "Tune", 70},
                                      {R_OH, "Decay", 80}, {R_OH, "Tune", 70}, KEND};
static const kpot_t F707_HOUSE[] = {K707_BASE, {R_BD, "Decay", 86}, {R_CP, "Level", 120},
                                    {R_CH, "Decay", 62}, {R_CH, "Tune", 76}, {R_OH, "Decay", 96}, {R_OH, "Tune", 76}, KEND};

/* ---- 606: a small kick, a sharp snare, bright hats -------------------------------------------- */
#define K606_BASE \
    {R_BD, "Decay", 44}, {R_BD, "Tune", 80}, {R_BD, "Tone", 60}, {R_BD, "Attack", 42}, {R_BD, "Level", 58}, \
    {R_SD, "Tune", 86}, {R_SD, "Snappy", 110}, {R_SD, "Decay", 70}, \
    {R_LT, "Tune", 84}, {R_MT, "Tune", 86}, {R_HT, "Tune", 88}, \
    {R_LT, "Decay", 40}, {R_MT, "Decay", 38}, {R_HT, "Decay", 36}, {R_CP, "Level", 40}
static const kpot_t F606_CLASSIC[] = {K606_BASE, {R_SD, "Tone", 80}, {R_CH, "Tune", 86}, {R_CH, "Decay", 38},
                                      {R_OH, "Tune", 86}, {R_OH, "Decay", 56}, {R_X1, "Tune", 80}, KEND};
static const kpot_t F606_LOFI[] = {K606_BASE, {R_SD, "Tone", 56}, {R_CH, "Tune", 66}, {R_CH, "Decay", 40},
                                   {R_OH, "Tune", 66}, {R_OH, "Decay", 60}, CRUSH(R_BD, 40), CRUSH(R_SD, 44),
                                   CRUSH(R_CH, 50), CRUSH(R_OH, 50), KEND};

/* ---- SP-12: everything through a 12-bit converter at 26.04 kHz (SP12); the snare fat, the kick round;
 * LOFI keeps the coarse CRUSH ------------------------------------------------------------------ */
static const kpot_t FSP_BOOMBAP[] = {
    {R_BD, "Decay", 72}, {R_BD, "Tune", 40}, {R_BD, "Attack", 60}, SP12(R_BD, 34),
    {R_SD, "Tune", 60}, {R_SD, "Tone", 52}, {R_SD, "Snappy", 80}, {R_SD, "Decay", 60}, SP12(R_SD, 38),
    {R_CP, "Tail", 54}, SP12(R_CP, 30), {R_CH, "Decay", 92}, {R_CH, "Tune", 54}, {R_CH, "Level", 72}, SP12(R_CH, 20),
    {R_OH, "Tune", 54}, {R_OH, "Decay", 110}, {R_OH, "Level", 66}, SP12(R_OH, 20), {R_RS, "Level", 100}, SP12(R_RS, 30),
    {R_X2, "Level", 50}, SP12(R_X2, 20), KEND};
static const kpot_t FSP_DUSTY[] = {
    {R_BD, "Decay", 76}, {R_BD, "Tune", 36}, {R_BD, "Attack", 44}, SP12(R_BD, 60),
    {R_SD, "Tune", 54}, {R_SD, "Tone", 40}, {R_SD, "Snappy", 72}, {R_SD, "Decay", 70}, SP12(R_SD, 64),
    {R_CP, "Tail", 60}, SP12(R_CP, 56), {R_CH, "Decay", 94}, {R_CH, "Tune", 46}, {R_CH, "Level", 66}, SP12(R_CH, 44),
    {R_OH, "Tune", 46}, {R_OH, "Decay", 112}, {R_OH, "Level", 60}, SP12(R_OH, 44), {R_RS, "Level", 100}, SP12(R_RS, 50),
    {R_X2, "Level", 50}, {R_X2, "Tune", 52}, SP12(R_X2, 44), KEND};
static const kpot_t FSP_LOFI[] = {
    {R_BD, "Decay", 62}, {R_BD, "Tune", 32}, {R_BD, "Level", 86}, CRUSH(R_BD, 86),
    {R_SD, "Tune", 48}, {R_SD, "Tone", 40}, {R_SD, "Snappy", 60}, {R_SD, "Level", 52}, CRUSH(R_SD, 88),
    {R_CH, "Tune", 46}, {R_CH, "Level", 74}, CRUSH(R_CH, 90), {R_OH, "Tune", 46}, {R_OH, "Level", 66},
    CRUSH(R_OH, 90), {R_X2, "Tune", 46}, CRUSH(R_X2, 90), KEND};

/* PRESETS turns through these, left to right; the order of the first two keeps older projects
 * (proj.set.amen's low bits were 0 = 808, 1 = 909) */
#define NDINST 5
static const instrument_t DINST[NDINST] = {
    {"808", 1, 5, {{"CLASSIC", F808_CLASSIC}, {"BOOM BAP", F808_BOOMBAP}, {"DNB", F808_DNB},
                   {"HOUSE", F808_HOUSE}, {"LOFI", F808_LOFI}}},
    {"909", 0, 4, {{"CLASSIC", F909_CLASSIC}, {"HOUSE", F909_HOUSE}, {"DNB", F909_DNB}, {"GARAGE", F909_GARAGE}}},
    {"707", 0, 2, {{"CLASSIC", F707_CLASSIC}, {"HOUSE", F707_HOUSE}}},
    {"606", 1, 2, {{"CLASSIC", F606_CLASSIC}, {"LOFI", F606_LOFI}}},
    {"SP-12", 0, 3, {{"BOOM BAP", FSP_BOOMBAP}, {"DUSTY", FSP_DUSTY}, {"LOFI", FSP_LOFI}}},
};
