/* SPDX-License-Identifier: GPL-3.0-only */
/* AMEN-1 piano help (SPEC.md 7): key & scale, chords built in key, chord names in Ableton's spelling
 * (sharps only: A#, never Bb). Pure functions on MIDI notes: no state, host-tested (tests/host). */
#pragma once
#include <stdint.h>

#define NSCALE 7
static const char *const SCALE_N[NSCALE] = {"MINOR", "MAJOR", "DORIAN", "PHRYGIAN", "LYDIAN", "MIXOLYD", "HARM MIN"};
static const uint8_t SCALE_IV[NSCALE][7] = {      /* semitones over the key, seven tones each */
    {0, 2, 3, 5, 7, 8, 10}, {0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 9, 10}, {0, 1, 3, 5, 7, 8, 10},
    {0, 2, 4, 6, 7, 9, 11}, {0, 2, 4, 5, 7, 9, 10}, {0, 2, 3, 5, 7, 8, 11}};
static const char *const HNOTE_N[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

#define NCHORD 5
static const char *const CHORD_N[NCHORD] = {"OFF", "TRIAD", "7TH", "9TH", "11TH"};

static int pc_of(int n) { return (n % 12 + 12) % 12; }

/* the note's degree in the scale (0..6), or -1: not a scale tone */
static int scale_degree(int note, int key, int scale)
{
    int iv = pc_of(note - key), d;
    for (d = 0; d < 7; d++)
        if (SCALE_IV[scale][d] == iv)
            return d;
    return -1;
}

/* the scale tone at or below the note */
static int scale_floor(int note, int key, int scale)
{
    int i;
    for (i = 0; i < 12; i++)
        if (scale_degree(note - i, key, scale) >= 0)
            return note - i;
    return note;
}

/* the chord on a scale tone, stacked in thirds from the scale: TRIAD 1-3-5, 7TH +7, 9TH +9, 11TH 1-3-5-7-11
 * (+9 when it is a major ninth: a minor ninth over the root is left out, it only clashes). Writes up to six
 * notes, the root first; returns how many (1 when chord is OFF or the root is not a scale tone) */
static int chord_build(int root, int key, int scale, int chord, uint8_t *out)
{
    static const uint8_t STACK[NCHORD][6] = {{0}, {0, 2, 4}, {0, 2, 4, 6}, {0, 2, 4, 6, 8}, {0, 2, 4, 6, 8, 10}};
    static const uint8_t COUNT[NCHORD] = {1, 3, 4, 5, 6};
    int d = scale_degree(root, key, scale), n = 0, i;
    if (chord <= 0 || chord >= NCHORD || d < 0) {
        out[0] = (uint8_t)root;
        return 1;
    }
    for (i = 0; i < COUNT[chord]; i++) {
        int s = d + STACK[chord][i], note;
        note = root - SCALE_IV[scale][d] + SCALE_IV[scale][s % 7] + 12 * (s / 7);
        if (chord == 4 && STACK[chord][i] == 8 && note - root != 14)
            continue;                                  /* 11TH: a minor ninth left out */
        if (note > 127)
            break;
        out[n++] = (uint8_t)note;
    }
    return n;
}

/* the chord's name, in Ableton's spelling: "D#m9", "Bmaj9", "A#m11", "G7", "Bm7b5", "Csus4"; the root
 * is the lowest note, else (no name that way) the held note that gives one. Writes "" for fewer than
 * two different pitch classes or nothing it knows. Returns the end of the string */
/* pcs: bit i = the interval i over the root; strict: a fifth (or a seventh) must be there */
static char *chord_name_root(char *b, int root, uint32_t pcs, int strict)
{
    int m3 = pcs >> 3 & 1, M3 = pcs >> 4 & 1, p5 = pcs >> 7 & 1, d5 = pcs >> 6 & 1, a5 = pcs >> 8 & 1;
    int b7 = pcs >> 10 & 1, M7 = pcs >> 11 & 1, d7 = pcs >> 9 & 1, n9 = pcs >> 2 & 1, b9 = pcs >> 1 & 1;
    int n11 = pcs >> 5 & 1;
    const char *q, *ext = "";
    char *s = b;
    if (!(pcs & ~1u) || (strict && !p5 && !(d5 && m3) && !(a5 && M3) && !b7 && !M7))
        return (*b = 0, b);
    if (M3 && !m3) {
        if (a5 && !p5) q = M7 ? "maj7#5" : b7 ? "7#5" : "aug";
        else if (M7) q = n11 ? "maj11" : n9 ? "maj9" : "maj7";
        else if (b7) q = n11 ? "11" : n9 ? "9" : "7";
        else q = n9 ? "add9" : n11 ? "add11" : (d7 ? "6" : "");
        if (!M7 && !b7 && (n9 || n11) && d7)
            q = "6/9";
    } else if (m3 && !M3) {
        if (d5 && !p5) q = b7 ? "m7b5" : d7 ? "dim7" : "dim";
        else if (M7) q = n9 ? "mMaj9" : "mMaj7";
        else if (b7) q = n11 ? "m11" : n9 ? "m9" : "m7";
        else q = n9 ? "madd9" : n11 ? "madd11" : (d7 ? "m6" : "m");
    } else if (!m3 && !M3 && p5) {
        if (n11 && !n9) q = b7 ? "7sus4" : "sus4";
        else if (n9 && !n11) q = b7 ? "7sus2" : "sus2";
        else if (!n9 && !n11 && !b7 && !M7) q = "5";
        else return (*b = 0, b);
    } else
        return (*b = 0, b);
    if (b9 && (b7 || M7 || d7))
        ext = "(b9)";
    {
        const char *p = HNOTE_N[root];
        while (*p)
            *s++ = *p++;
    }
    while (*q)
        *s++ = *q++;
    while (*ext)
        *s++ = *ext++;
    *s = 0;
    return s;
}

static char *chord_name(char *b, const uint8_t *notes, int n)
{
    uint32_t all = 0;
    int lo = 127, i, r;
    for (i = 0; i < n; i++) {
        all |= 1u << pc_of(notes[i]);
        if (notes[i] < lo)
            lo = notes[i];
    }
    *b = 0;
    if (n < 2 || !(all & (all - 1u)))
        return b;
    for (r = 0; r < 26; r++) {                        /* the lowest note first, then each pitch class; with a
                                                       * fifth first, then without */
        int root = r % 13 == 0 ? pc_of(lo) : r % 13 - 1;
        uint32_t rel = 0;
        char *e;
        if (!(all >> root & 1u) || (r % 13 && root == pc_of(lo)))
            continue;
        for (i = 0; i < 12; i++)
            if (all >> i & 1u)
                rel |= 1u << pc_of(i - root);
        e = chord_name_root(b, root, rel, r < 13);
        if (e != b)
            return e;
    }
    return b;
}
