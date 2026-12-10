/* SPDX-License-Identifier: GPL-3.0-only */
/* AMEN-1 SYNTH part: an eight-voice synth hosting Felucca's engines (SPEC.md 7).
 *
 * The engines (firmware/src/felucca/: ANALOG, WHEEL; Felucca-Engines, MIT, by Leo Kuroshita /
 * Hügelton Instruments) are fixed point and expect a host with voices, an ADSR, glide and a
 * per-block modulation (vmod_t). This is that host, cut down from Felucca's voice.c (GPL-3.0):
 * parts, each POLY or MONO (legato glide), an ADSR, one LFO. Its own unit, so the engines' short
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

/* SYN_NPART parts (AMEN-1 1.7: the beat's BASS, CHORDS and LEAD layers), each its own engine, sound
 * and voices; together they share NVOICE (8) voices, so three parts cost what one did */
#define SYN_NPART 3
void synth_init(void);
void synth_engine(int part, int e);           /* switches at once (the part's voices end) */
int synth_engine_now(int part);
void synth_set(int part, int i, int v);
int synth_get(int part, int i);
void synth_note_on(int part, int note, int vel);   /* note: MIDI, vel 1..127 */
void synth_note_off(int part, int note);
void synth_all_off(int part);
/* writes n (<= 256) samples into out, every part mixed; returns 0 when nothing sounds (out is zeros) */
int synth_render(float *const *out, int n);   /* out[part], n each; returns the parts written (bits) */
int synth_voices(int part);                   /* voices sounding (the screen); part < 0: all */
float synth_peak_take(int part);              /* the part's peak (1 = full scale) since the last call (the screen) */
