/* AMEN-1 piano help: chords in key and their names (app/amen_harmony.h) */
#include <stdio.h>
#include <string.h>
#include "../../firmware/src/app/amen_harmony.h"

static int fails;
static void name_is(const uint8_t *n, int c, const char *want)
{
    char b[24];
    chord_name(b, n, c);
    if (strcmp(b, want)) {
        printf("FAIL chord name: got \"%s\", want \"%s\"\n", b, want);
        fails++;
    }
}
/* the chord on root in key/scale, and its name */
static void built_is(int root, int key, int scale, int chord, const char *want)
{
    uint8_t n[6];
    int c = chord_build(root, key, scale, chord, n);
    name_is(n, c, want);
}

int main(void)
{
    enum { C = 0, Cs, D, Ds, E, F, Fs, G, Gs, A, As, B };
    /* SPEC M3's acceptance: D#m9 - Bmaj9 - F#maj9 - A#m11 in D# minor */
    built_is(51, Ds, 0, 3, "D#m9");
    built_is(59, Ds, 0, 3, "Bmaj9");
    built_is(54, Ds, 0, 3, "F#maj9");
    built_is(58, Ds, 0, 4, "A#m11");
    built_is(51, Ds, 0, 4, "D#m11");
    /* triads and sevenths in C major */
    built_is(60, C, 1, 1, "C");
    built_is(62, C, 1, 1, "Dm");
    built_is(71, C, 1, 1, "Bdim");
    built_is(67, C, 1, 2, "G7");
    built_is(71, C, 1, 2, "Bm7b5");
    built_is(65, C, 1, 2, "Fmaj7");
    /* a note out of the scale plays alone */
    { uint8_t n[6]; if (chord_build(61, C, 1, 3, n) != 1) { printf("FAIL out of scale\n"); fails++; } }
    /* names of freely held notes */
    { const uint8_t n[] = {60, 64, 67}; name_is(n, 3, "C"); }
    { const uint8_t n[] = {64, 67, 72}; name_is(n, 3, "C"); }          /* an inversion: the root found */
    { const uint8_t n[] = {57, 60, 64, 67}; name_is(n, 4, "Am7"); }
    { const uint8_t n[] = {62, 67, 69}; name_is(n, 3, "Dsus4"); }
    { const uint8_t n[] = {60, 72}; name_is(n, 2, ""); }               /* octaves: no chord */
    { const uint8_t n[] = {60, 67}; name_is(n, 2, "C5"); }
    /* the scale */
    if (scale_degree(63, Ds, 0) != 0 || scale_degree(64, Ds, 0) != -1 || scale_floor(64, Ds, 0) != 63) {
        printf("FAIL scale degree\n");
        fails++;
    }
    printf(fails ? "harmony: %d FAILED\n" : "harmony: ok\n", fails);
    return fails != 0;
}
