/* SPDX-License-Identifier: GPL-3.0-only */
/* AMEN-1 SYNTH part: a six-voice synth hosting Felucca's engines (SPEC.md 7).
 *
 * The engines (firmware/src/felucca/: ANALOG, WHEEL; Felucca-Engines, MIT, by Leo Kuroshita /
 * Hügelton Instruments) are fixed point and expect a host with voices, an ADSR, glide and a
 * per-block modulation (vmod_t). This is that host, cut down from Felucca's voice.c (GPL-3.0):
 * one part, POLY or MONO (legato glide), an ADSR, one LFO. Its own unit, so the engines' short
 * names (clamp, FS, SINE, ...) never meet X0X's.
 *
 * Threading: everything runs in the audio ISR (engine.c's command queue calls the setters between
 * blocks), like the drum engines. synth_render adds nothing: it writes n samples (mono, float). */
#pragma once
#include <stdint.h>

enum { SYN_ANALOG, SYN_WHEEL, SYN_FM, SYN_NENG };

/* the part's parameters (synth_set): the engine's eight (E0..E7, each 0..127 or its own range), then
 * the host's */
enum {
    SP_E0, SP_E1, SP_E2, SP_E3, SP_E4, SP_E5, SP_E6, SP_E7,
    SP_ATK, SP_DEC, SP_SUS, SP_REL,           /* 0..127: ~1 ms .. 10 s (SUS: level) */
    SP_FTYPE,                                 /* ANALOG's filter: 0 LP, 1 BP, 2 HP */
    SP_MONO,                                  /* 0 POLY, 1 MONO (legato: a held key glides) */
    SP_GLIDE,                                 /* 0..127: the glide's time */
    SP_FENV,                                  /* -64..63: the envelope on the cutoff */
    SP_LRATE, SP_LDEPTH, SP_LDEST,            /* LFO: rate 0..127 (0.05 .. 20 Hz), depth, dest 0 pitch 1 cutoff 2 amp 3 shape */
    SP_LEVEL,                                 /* 0..127, 100 = unity */
    SP_NUM
};

void synth_init(void);
void synth_engine(int e);                     /* switches at once (the voices end) */
int synth_engine_now(void);
void synth_set(int i, int v);
int synth_get(int i);
void synth_note_on(int note, int vel);        /* note: MIDI, vel 1..127 */
void synth_note_off(int note);
void synth_all_off(void);
/* writes n (<= 256) samples into out; returns 0 when nothing sounds (out is zeros) */
int synth_render(float *out, int n);
int synth_voices(void);                       /* voices sounding (the screen) */
