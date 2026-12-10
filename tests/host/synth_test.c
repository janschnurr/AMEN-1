/* SPDX-License-Identifier: GPL-3.0-only */
/* The SYNTH part (dsp/synth.c): a note sounds and ends, MONO glides, every engine renders finite,
 * bounded samples; writes build/host/synth_*.wav to listen to. Prints the render cost a sample. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include "synth.h"

static float buf[44100 * 4];
static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL " __VA_ARGS__); printf("\n"); fails++; } } while (0)

static void wav(const char *name, const float *x, int n)
{
    FILE *f = fopen(name, "wb");
    int i, d = n * 2, r = d + 36;
    if (!f)
        return;
    fwrite("RIFF", 1, 4, f); fwrite(&r, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
    { int v16 = 16; short pcm = 1, ch = 1, ba = 2, bits = 16; int sr = 44100, br = 88200;
      fwrite(&v16, 4, 1, f); fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&sr, 4, 1, f);
      fwrite(&br, 4, 1, f); fwrite(&ba, 2, 1, f); fwrite(&bits, 2, 1, f); }
    fwrite("data", 1, 4, f); fwrite(&d, 4, 1, f);
    for (i = 0; i < n; i++) { float v = x[i] * 32767.0f; short s = (short)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); fwrite(&s, 2, 1, f); }
    fclose(f);
}

static float peak(int a, int b) { float p = 0; int i; for (i = a; i < b; i++) { if (!isfinite(buf[i])) return 1e9f; if (fabsf(buf[i]) > p) p = fabsf(buf[i]); } return p; }

static float pb_[3][128];
static void render_mix(float *o, int n)
{
    float *const ob[3] = {pb_[0], pb_[1], pb_[2]};
    int m = synth_render(ob, n), i, p;
    for (i = 0; i < n; i++) {
        o[i] = 0.0f;
        for (p = 0; p < 3; p++)
            if (m >> p & 1)
                o[i] += pb_[p][i];
    }
}
static void run(int n) { int i; for (i = 0; i < n; i += 128) render_mix(buf + i, 128); }

int main(void)
{
    int e;
    synth_init();
    /* ANALOG: a chord, held then released */
    synth_note_on(0, 48, 100); synth_note_on(0, 55, 100); synth_note_on(0, 60, 100); synth_note_on(0, 63, 100);
    run(44100);
    CHECK(synth_voices(0) == 4, "four voices, got %d", synth_voices(0));
    synth_note_off(0, 48); synth_note_off(0, 55); synth_note_off(0, 60); synth_note_off(0, 63);
    {
        int i;
        for (i = 44100; i < 44100 * 3; i += 128) render_mix(buf + i, 128);
    }
    printf("analog chord peak %.3f, tail peak %.5f\n", peak(0, 44100), peak(44100 * 2, 44100 * 3));
    CHECK(peak(0, 44100) > 0.05f && peak(0, 44100) < 2.0f, "chord level %.3f", peak(0, 44100));
    CHECK(peak(44100 * 2, 44100 * 3) < 0.001f, "release ends");
    CHECK(synth_voices(0) == 0, "voices end, %d left", synth_voices(0));
    wav("build/host/synth_analog_chord.wav", buf, 44100 * 3);
    /* MONO: a glide from C2 to C3 */
    synth_set(0, SP_MONO, 1); synth_set(0, SP_GLIDE, 70); synth_set(0, SP_E0, 0); synth_set(0, SP_E1, 18);
    synth_note_on(0, 36, 100); run(22050);
    synth_note_on(0, 48, 100); run(22050);
    CHECK(synth_voices(0) == 1, "mono: one voice, got %d", synth_voices(0));
    synth_note_off(0, 48); synth_note_off(0, 36);
    wav("build/host/synth_mono_glide.wav", buf, 44100);
    synth_set(0, SP_MONO, 0);
    /* every engine: a note, finite and bounded */
    for (e = 0; e < SYN_NENG; e++) {
        synth_engine(0, e);
        synth_note_on(0, 60, 100); synth_note_on(0, 64, 100); synth_note_on(0, 67, 100);
        run(44100);
        CHECK(peak(0, 44100) > 0.01f && peak(0, 44100) < 2.0f, "engine %d level %.3f", e, peak(0, 44100));
        synth_all_off(0);
        run(44100 * 2);
    }
    synth_engine(0, SYN_FM);                              /* RHODES: a chord, held, let go; it rings out by itself */
    synth_set(0, SP_E0, 0); synth_set(0, SP_E1, 64); synth_set(0, SP_E2, 64); synth_set(0, SP_E4, 30);
    synth_set(0, SP_ATK, 0); synth_set(0, SP_SUS, 127); synth_set(0, SP_REL, 110); synth_set(0, SP_LDEPTH, 0);
    synth_note_on(0, 51, 90); synth_note_on(0, 55, 90); synth_note_on(0, 58, 90); synth_note_on(0, 62, 90);
    run(44100);
    synth_all_off(0);
    { int i; for (i = 44100; i < 44100 * 3; i += 128) render_mix(buf + i, 128); }
    printf("fm rhodes peak %.3f\n", peak(0, 44100));
    CHECK(peak(0, 44100) > 0.05f && peak(0, 44100) < 2.0f, "rhodes level %.3f", peak(0, 44100));
    CHECK(synth_voices(0) == 0, "fm voices end by themselves, %d left", synth_voices(0));
    wav("build/host/synth_fm_rhodes.wav", buf, 44100 * 3);
    synth_engine(0, SYN_WHEEL);
    synth_note_on(0, 48, 100); synth_note_on(0, 55, 100); synth_note_on(0, 60, 100); synth_note_on(0, 64, 100);
    run(44100 * 2);
    wav("build/host/synth_wheel.wav", buf, 44100 * 2);
    synth_all_off(0);
    /* the cost: six voices of ANALOG, host CPU (a hint only; the device's is PERF TEST's) */
    synth_engine(0, SYN_ANALOG);
    { int i; clock_t c0; for (i = 0; i < 6; i++) synth_note_on(0, 48 + i * 3, 100);
      c0 = clock(); for (i = 0; i < 20; i++) run(44100);
      printf("six ANALOG voices: %.1f ns a sample (host)\n", (double)(clock() - c0) / CLOCKS_PER_SEC * 1e9 / (20.0 * 44100)); }
    synth_all_off(0); run(44100 * 3);
    synth_engine(0, SYN_FM);
    { int i; clock_t c0; for (i = 0; i < 6; i++) synth_note_on(0, 48 + i * 3, 100);
      c0 = clock(); for (i = 0; i < 10; i++) run(44100);
      printf("six FM voices: %.1f ns a sample (host)\n", (double)(clock() - c0) / CLOCKS_PER_SEC * 1e9 / (10.0 * 44100)); }
    synth_all_off(0); run(44100 * 3);
    {   /* 1.7: three parts share the eight voices: a bass and a lead keep theirs while a big chord plays */
        int i;
        synth_engine(0, SYN_ANALOG); synth_engine(1, SYN_FM); synth_engine(2, SYN_ANALOG);
        synth_set(0, SP_MONO, 1); synth_set(2, SP_MONO, 1); synth_set(1, SP_MONO, 0);
        synth_set(0, SP_SUS, 100); synth_set(0, SP_REL, 50);   /* (the RHODES test above left a long release) */
        synth_note_on(0, 36, 100);
        synth_note_on(2, 72, 100);
        for (i = 0; i < 6; i++) synth_note_on(1, 48 + i * 3, 100);
        run(4410);
        CHECK(synth_voices(-1) <= 8, "the parts share eight voices, %d sound", synth_voices(-1));
        CHECK(synth_voices(0) == 1 && synth_voices(2) == 1, "bass %d and lead %d keep a voice each", synth_voices(0), synth_voices(2));
        CHECK(synth_voices(1) == 6, "the chord has the six left, got %d", synth_voices(1));
        synth_note_on(0, 38, 100);                     /* the bass again (legato) and a new lead note: still one each */
        synth_note_off(2, 72); run(44100); synth_note_on(2, 74, 100); run(4410);
        CHECK(synth_voices(0) == 1 && synth_voices(2) == 1 && synth_voices(-1) <= 8, "mono parts again: %d %d of %d",
              synth_voices(0), synth_voices(2), synth_voices(-1));
        { float pb = synth_peak_take(0), pc = synth_peak_take(1);
          CHECK(pb > 0.0f && pc > 0.0f && synth_peak_take(1) == 0.0f, "each part its peak: %f %f", (double)pb, (double)pc); }
        synth_all_off(0); synth_all_off(1); synth_all_off(2);
        for (i = 0; i < 44100 * 3; i += 128) render_mix(buf, 128);
        CHECK(synth_voices(-1) == 0, "all parts end, %d left (%d %d %d)", synth_voices(-1), synth_voices(0), synth_voices(1), synth_voices(2));
        synth_engine(1, SYN_ANALOG);                   /* the worst case: eight voices across the parts */
        synth_note_on(0, 36, 100); synth_note_on(2, 72, 100);
        for (i = 0; i < 6; i++) synth_note_on(1, 48 + i * 3, 100);
        { clock_t c0 = clock(); for (i = 0; i < 20; i++) run(44100);
          printf("eight ANALOG voices over three parts: %.1f ns a sample (host)\n", (double)(clock() - c0) / CLOCKS_PER_SEC * 1e9 / (20.0 * 44100)); }
    }
    printf(fails ? "synth: FAILED\n" : "synth: ok\n");
    return fails != 0;
}
