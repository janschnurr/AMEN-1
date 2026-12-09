/* SPDX-License-Identifier: GPL-3.0-only */
/* AMEN-1's effects (dsp/amen_fx.c, through fxbus): each one stays bounded (no blow-up, no NaN) at its
 * extremes, rings out to silence and then idles, does nothing when off, and what it costs on the host. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define X0X_DRUM_TABLES_DEFINE              /* no drum909.c in this link: the tables are defined here */
#include "../../firmware/src/dsp/fxbus.c"

static fxbus_t F;
static int16_t DL[88200];
static int fails;
#define N 256

static void check(int ok, const char *what)
{
    printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
    fails += !ok;
}

/* run blocks: a 30 ms burst of noise into the reverb send (and dry), then silence; peak and the last
 * block's peak */
static void run(int blocks, int burst, float *peak, float *tail, int send_rev)
{
    static float dry[N], rev[N], dly[N], ol[N], orr[N];
    uint32_t seed = 12345;
    *peak = 0.0f;
    for (int b = 0; b < blocks; ++b) {
        float bp = 0.0f;
        for (int i = 0; i < N; ++i) {
            float x = 0.0f;
            if (b * N + i < burst) {
                seed = seed * 1664525u + 1013904223u;
                x = ((float)(seed >> 8) / 8388608.0f - 1.0f) * 0.8f;
            }
            dry[i] = x;
            rev[i] = send_rev ? x : 0.0f;
            dly[i] = 0.0f;
        }
        fxbus_process_st(&F, dry, dry, rev, dly, ol, orr, N);
        for (int i = 0; i < N; ++i) {
            float m = fmaxf(fabsf(ol[i]), fabsf(orr[i]));
            if (!(m == m))
                m = 1e9f;                                     /* NaN */
            bp = fmaxf(bp, m);
        }
        *peak = fmaxf(*peak, bp);
        *tail = bp;
    }
}

static double ns_per_sample(int blocks)
{
    struct timespec a, b;
    float p, t;
    clock_gettime(CLOCK_MONOTONIC, &a);
    run(blocks, blocks * N, &p, &t, 1);
    clock_gettime(CLOCK_MONOTONIC, &b);
    return ((double)(b.tv_sec - a.tv_sec) * 1e9 + (double)(b.tv_nsec - a.tv_nsec)) / (blocks * N);
}

int main(void)
{
    float peak, tail;
    double base, t;
    printf("== AMEN-1 effects ==\n");

    fxbus_init(&F, DL, 88200);
    base = ns_per_sample(800);

    /* SPRING at full SIZE and darkest and brightest TONE */
    for (int tone = 0; tone <= 127; tone += 127) {
        char w[80];
        fxbus_init(&F, DL, 88200);
        fxbus_set(&F, FX_RV_TYPE, FX_RV_SPRING);
        fxbus_set(&F, FX_RV_DECAY, 127);
        fxbus_set(&F, FX_RV_TONE, tone);
        run(1400, 1323, &peak, &tail, 1);                  /* 8 s */
        snprintf(w, sizeof w, "SPRING size 127 tone %d: bounded (peak %.2f) and rings out (tail %.1e)", tone, peak, tail);
        check(peak < 8.0f && tail < 1e-4f, w);
        check(F.afx.sp_quiet > AFX_SP_R * 2, "SPRING idles once silent");
    }
    fxbus_init(&F, DL, 88200);
    fxbus_set(&F, FX_RV_TYPE, FX_RV_SPRING);
    t = ns_per_sample(800);
    printf("  info SPRING: %.1f ns per sample (the whole fxbus; ROOM's %.1f)\n", t, base);

    /* the three types about as loud (wet only, a 30 ms burst at the default knobs): energy over 2 s */
    {
        const char *nm[3] = {"ROOM", "HALL", "SPRING"};
        double e[3];
        for (int ty = 0; ty < 3; ++ty) {
            static float z[N], rv[N], ol[N], orr[N];
            uint32_t seed = 99;
            e[ty] = 0.0;
            fxbus_init(&F, DL, 88200);
            fxbus_set(&F, FX_RV_TYPE, ty);
            for (int b = 0; b < 344; ++b) {
                for (int i = 0; i < N; ++i) {
                    seed = seed * 1664525u + 1013904223u;
                    rv[i] = b * N + i < 1323 ? ((float)(seed >> 8) / 8388608.0f - 1.0f) * 0.5f : 0.0f;
                }
                fxbus_process_st(&F, z, z, rv, z, ol, orr, N);
                for (int i = 0; i < N; ++i)
                    e[ty] += (double)ol[i] * ol[i] + (double)orr[i] * orr[i];
            }
        }
        printf("  info loudness vs ROOM: HALL %+.1f dB, SPRING %+.1f dB\n", 10.0 * log10(e[1] / e[0]), 10.0 * log10(e[2] / e[0]));
        check(fabs(10.0 * log10(e[2] / e[0])) < 4.0 && fabs(10.0 * log10(e[1] / e[0])) < 6.0, "the types within a few dB of each other");
        (void)nm;
    }

    /* HALL at full SIZE: longer than ROOM, still dies away */
    {
        float room_tail, hall_tail, p2;
        fxbus_init(&F, DL, 88200);
        fxbus_set(&F, FX_RV_DECAY, 127);
        run(260, 1323, &peak, &room_tail, 1);              /* 1.5 s */
        fxbus_init(&F, DL, 88200);
        fxbus_set(&F, FX_RV_TYPE, FX_RV_HALL);
        fxbus_set(&F, FX_RV_DECAY, 127);
        run(260, 1323, &p2, &hall_tail, 1);
        printf("  info at 1.5 s: ROOM %.2e, HALL %.2e\n", room_tail, hall_tail);
        check(hall_tail > room_tail * 2.0f, "HALL rings longer than ROOM");
        run(4000, 0, &p2, &hall_tail, 1);                  /* 23 s more */
        check(p2 < 8.0f && hall_tail < 1e-4f, "HALL bounded and rings out");
    }

    /* TAPE at full drive: bounded, and quiet stays quiet */
    fxbus_init(&F, DL, 88200);
    fxbus_set(&F, FX_DIST, FX_DIST_TAPE);
    fxbus_set(&F, FX_DRIVE, 127);
    run(200, 200 * N, &peak, &tail, 0);
    check(peak < 4.0f, "TAPE full drive bounded");
    run(200, 0, &peak, &tail, 0);
    check(tail == 0.0f || tail < 1e-6f, "TAPE silent in, silent out");

    /* WOBBLE: off leaves the signal exactly alone; on, it fades in, bounded; off again, it sleeps */
    {
        static float a[N], b[N], z[N], ol[N], orr[N], ol2[N], orr2[N];
        int same = 1;
        for (int i = 0; i < N; ++i)
            a[i] = b[i] = sinf((float)i * 0.05f) * 0.5f;
        fxbus_init(&F, DL, 88200);
        fxbus_process_st(&F, a, b, z, z, ol, orr, N);
        fxbus_set(&F, FX_WOBBLE, 0);
        fxbus_process_st(&F, a, b, z, z, ol2, orr2, N);
        for (int i = 0; i < N; ++i)
            same &= ol2[i] == ol[i] && orr2[i] == orr[i];
        check(same, "WOBBLE 0: the signal untouched");
        fxbus_set(&F, FX_WOBBLE, 127);
        run(400, 400 * N, &peak, &tail, 0);
        check(peak < 2.0f, "WOBBLE full: bounded");
        fxbus_set(&F, FX_WOBBLE, 0);
        run(50, 0, &peak, &tail, 0);
        check(F.afx.tw_mix == 0.0f, "WOBBLE off again: faded out and asleep");
    }

    /* WARM: off by default in the DSP (the port as 9W9's); on, a quiet signal keeps its level */
    {
        static float a[N], z[N], ol[N], orr[N];
        float in = 0.0f, out = 0.0f;
        fxbus_init(&F, DL, 88200);
        check(F.warm == 0, "WARM off at init (the engine switches it on from GLO)");
        fxbus_set_warm(&F, 1);
        for (int i = 0; i < N; ++i)
            a[i] = sinf((float)i * 0.03f) * 0.05f;
        fxbus_process_st(&F, a, a, z, z, ol, orr, N);
        for (int i = 128; i < N; ++i) {
            in += a[i] * a[i];
            out += ol[i] * ol[i];
        }
        out /= F.volume * F.volume;
        printf("  info WARM at -26 dB: %.2f dB\n", 10.0 * log10(out / in));
        check(fabs(10.0 * log10(out / in)) < 0.5, "WARM keeps a quiet signal's level");
    }

    /* PERFORM (amen_perf.c) after the fxbus, as the engine runs it */
    {
        static amen_perf_t P;
        static float z[N], ol[N], orr[N], ref[N * 80];
        float bpm = 120.0f, pk;
        int32_t L = (int32_t)(60.0f / bpm * 0.25f * 44100.0f), cnt = 0, bad = 0, b, i;
        fxbus_init(&F, DL, 88200);
        perf_init(&P);
        fxbus_set(&F, FX_DL_LEVEL, 100);
        /* REPEAT 1/16: after the catch, the output repeats every L frames */
        perf_key(&P, PF_REP16, 1);
        for (b = 0; b < 80; ++b) {
            for (i = 0; i < N; ++i)
                ol[i] = orr[i] = sinf((float)(b * N + i) * 0.0123f) * 0.4f + sinf((float)(b * N + i) * 0.231f) * 0.2f;
            fxbus_process_st(&F, ol, orr, z, z, ol, orr, N);
            perf_process(&P, &F, ol, orr, N, bpm);
            for (i = 0; i < N; ++i)
                ref[b * N + i] = ol[i];
        }
        check(F.lend == 2 && P.buf_fx == PF_REP16, "REPEAT: the delay's line lent");
        for (i = N * 30; i + L < N * 80; ++i, ++cnt)          /* well past the catch: periodic (but at the seams) */
            if (fabsf(ref[i] - ref[i + L]) > 2e-3f)
                bad++;
        printf("  info REPEAT 1/16: %d of %d frames off the loop\n", bad, cnt);
        check(bad < cnt / 20, "REPEAT loops at a 16th");
        {
            float jmax = 0.0f;
            for (i = 1; i < N * 80; ++i)
                jmax = fmaxf(jmax, fabsf(ref[i] - ref[i - 1]));
            printf("  info REPEAT: the largest step between samples %.3f (the input's own: about 0.05)\n", jmax);
            check(jmax < 0.09f, "REPEAT: no click going in or at the seams");
        }
        perf_key(&P, PF_REP16, 0);
        {
            float prev = ref[N * 80 - 1], jmax = 0.0f;
            for (b = 80; b < 160; ++b) {
                for (i = 0; i < N; ++i)
                    ol[i] = orr[i] = sinf((float)(b * N + i) * 0.0123f) * 0.4f + sinf((float)(b * N + i) * 0.231f) * 0.2f;
                fxbus_process_st(&F, ol, orr, z, z, ol, orr, N);
                perf_process(&P, &F, ol, orr, N, bpm);
                for (i = 0; i < N; ++i) {
                    jmax = fmaxf(jmax, fabsf(ol[i] - prev));
                    prev = ol[i];
                }
            }
            printf("  info REPEAT let go: the largest step %.3f\n", jmax);
            check(jmax < 0.09f, "REPEAT let go: no click");
        }
        {
            int clean = 1;
            for (i = 0; i < 88200; ++i)
                clean &= DL[i] == 0;
            check(P.phase == 0 && F.lend == 0 && clean, "let go: the line handed back, cleared");
        }
        /* TAPE STOP: silent within a beat and a bit, then back to the live mix on release */
        perf_key(&P, PF_STOP, 1);
        pk = 0.0f;
        for (b = 0; b < 140; ++b) {
            for (i = 0; i < N; ++i)
                ol[i] = orr[i] = sinf((float)(b * N + i) * 0.05f) * 0.5f;
            fxbus_process_st(&F, ol, orr, z, z, ol, orr, N);
            perf_process(&P, &F, ol, orr, N, bpm);
            if (b > 120)
                for (i = 0; i < N; ++i)
                    pk = fmaxf(pk, fabsf(ol[i]));
        }
        check(pk < 1e-3f, "TAPE STOP: stopped");
        perf_key(&P, PF_STOP, 0);
        for (b = 0; b < 4; ++b) {
            for (i = 0; i < N; ++i)
                ol[i] = orr[i] = 0.3f;
            fxbus_process_st(&F, ol, orr, z, z, ol, orr, N);
            perf_process(&P, &F, ol, orr, N, bpm);
        }
        check(fabsf(ol[N - 1] - 0.3f * F.volume) < 0.05f, "TAPE STOP let go: the live mix again");
        /* FILTER DOWN: a bright tone loses most of its level over the bar; bounded */
        for (b = 0; b < 100; ++b) {
            fxbus_process_st(&F, z, z, z, z, ol, orr, N);
            perf_process(&P, &F, ol, orr, N, bpm);
        }
        perf_key(&P, PF_FDOWN, 1);
        pk = 0.0f;
        for (b = 0; b < 400; ++b) {
            for (i = 0; i < N; ++i)
                ol[i] = orr[i] = sinf((float)(b * N + i) * 0.6f) * 0.5f;
            perf_process(&P, &F, ol, orr, N, bpm);
            if (b > 360)
                for (i = 0; i < N; ++i)
                    pk = fmaxf(pk, fabsf(ol[i]));
        }
        printf("  info FILTER DOWN at the bar's end: a 4.2 kHz tone at %.3f\n", pk);
        check(pk < 0.05f, "FILTER DOWN closes");
        perf_key(&P, PF_FDOWN, 0);
        for (b = 0; b < 20; ++b)
            perf_process(&P, &F, ol, orr, N, bpm);
        check(P.fmode == 0, "FILTER let go: open again, off");
        /* ECHO: a burst thrown rings on after the key */
        fxbus_init(&F, DL, 88200);
        perf_init(&P);
        fxbus_set(&F, FX_DL_LEVEL, 0);
        perf_key(&P, PF_ECHO, 1);
        for (b = 0; b < 10; ++b) {
            for (i = 0; i < N; ++i)
                ol[i] = orr[i] = b < 2 ? sinf((float)i * 0.3f) * 0.5f : 0.0f;
            fxbus_process_st(&F, ol, orr, z, z, ol, orr, N);
            perf_process(&P, &F, ol, orr, N, bpm);
        }
        perf_key(&P, PF_ECHO, 0);
        pk = 0.0f;
        for (b = 0; b < 200; ++b) {
            fxbus_process_st(&F, z, z, z, z, ol, orr, N);
            perf_process(&P, &F, ol, orr, N, bpm);
            if (b > 40 && b < 130)
                for (i = 0; i < N; ++i)
                    pk = fmaxf(pk, fabsf(ol[i]));

        }
        printf("  info ECHO: the tail 0.23..0.75 s after, peak %.3f\n", pk);
        check(pk > 0.02f, "ECHO rings on (even at LEVEL 0)");
    }

    printf(fails ? "FAIL: %d\n" : "all ok\n", fails);
    return fails != 0;
}
