/* SPDX-License-Identifier: GPL-3.0-only */
/* X0X app: the project (everything that is saved) and the app-level entry points.
 * Included by the unity build after gfx.c, so drawing helpers are in scope. */
#pragma once
#include <stdint.h>
#include "plat.h"
#include "engine.h"
#include "../seq/pattern.h"
#include "../seq/sequencer.h"
#include "../seq/tb3po.h"
#include "../seq/motion.h"
#include "../dsp/breaks.h"
#include "../dsp/fxbus.h"            /* FX_* param indices (the send pages) */

#ifndef X0X_VERSION                     /* a release build passes its own (tools/build.py --release) */
#define X0X_VERSION "DEV"
#endif
#define PROJ_MAGIC 0x50305830u           /* "0X0P" */
#define PROJ_FORMAT 1u
#define PROJ_STEREO 2u
#define PROJ_SND_REV 9u                  /* 1: the 909 SD has a DECAY pot (index 3; LEVEL.. moved up one);
                                          * 2: the master's one-knob COMP and FILTER, the delay's TAPE;
                                          * 3: the 909 BD has sends (REV, DLY at 8, 9; PAN moved to 10);
                                          * 4: the 808 BD too (REV, DLY at 7, 8; PAN moved to 9);
                                          * 5: the break's FILTER (pot 2, 64 = off; was unused, 0);
                                          * 6: PING WIDTH (FX_DL_WIDTH; was unused, 0) replaces
                                          *    PING-PONG's switch (FX_DL_PING): on = 127, off = 0;
                                          * 7: the 303's drive rescaled (its DRIVE and VOLUME pots);
                                          * 8: AMEN-1, the tracks' inserts (T_MIX FILT 64 = off);
                                          * 9: 1.9, the tracks' EQ (64 flat), DUSTY and COMP (0 off) */

typedef struct {
    uint32_t magic, format;
    uint8_t palette, keyled, clk_out, notes_out;   /* keyled: 0 off, 1 keys and the buttons' glow, 2 keys only */
    uint16_t bpm_x10;
    uint8_t accent_q7, keysound;         /* black drum keys sound: 0 = only when stopped or recording, 1 = always */
    uint8_t autosave_off;                /* 0: save by itself while stopped and idle (ui.c autosave) */
    uint8_t amen;                        /* AMEN-1: bit 0 the drum instrument (0 = 808, 1 = 909); X0X: its old brightness, unused */
    uint8_t stereo;                      /* the pans the sound has: 0 none (saved mono), 1 the parts', 2 the
                                          * drum voices' too (PROJ_STEREO); a load centres what is missing */
    uint8_t snd_rev;                     /* the sound's layout (PROJ_SND_REV): 0 = before the 909 SD's DECAY */
    uint8_t midi_ch[5];                  /* each part's MIDI channel (in and out): 0 = its default (an older
                                          * project), 1-16, 17 = OFF */
    uint8_t out_loud;                    /* 1: the output 6 dB hotter (the codec's full scale) */
    uint8_t usb_full;                    /* 1: USB audio at full level, the MASTER knob for the FM-1's own outputs */
    uint8_t one_core;                    /* 1: the second core stays off (GLO > 2ND CORE, or after it crashed
                                          * beside it); applies at the next power-on. Older projects: 0, two */
    uint8_t cc_out;                      /* CC OUT: 0 OFF, 1 KNOBS, 2 ALL (CC_OUT_*). Older projects: 0, off */
    uint8_t mix_ch;                      /* MIX MIDI CH: 0 = its default (1), 1-16, 17 = OFF */
    uint8_t syn_sel;                     /* AMEN-1: the SYNTH instrument (bits 0-2) and flavor (3-5); bit 7: syn[]
                                          * holds the sound as played. Older projects: 0, BASS SUB as it comes */
    int8_t syn[20];                      /* AMEN-1: the SYNTH part's parameters (dsp/synth.h SP_*, SP_NUM of them) */
    uint8_t harm[8];                     /* AMEN-1: SEL's KEY (0 = C), SCALE (amen_harmony.h SCALE_N), MODE (0 HINT, 1
                                          * LOCK); ARP's CHORD (0 OFF .. 4 11TH), ARP (0 OFF, UP, DOWN, UP/DN, RANDOM),
                                          * RATE ^ 3 (engine.h: 0 = 1/16), HOLD; GLO's KEY VELOCITY ^ 1 (0 MEDIUM). Older projects: C MINOR,
                                          * HINT, no chord, no arp, 1/16 */
    uint8_t warm_off;                    /* AMEN-1: GLO's WARM MASTER, 1 = switched off. Older projects: 0, on */
    uint8_t home_view;                   /* AMEN-1: unused since 1.2.0 (was GLO HOME VIEW); kept: append-only */
    uint8_t spk_off;                     /* AMEN-1: unused since 1.7 (was GLO's SPEAKER, 1 = OFF); kept: append-only */
    uint8_t pre[2];                      /* AMEN-1 1.4: DRUM's and SYNTH's preset on ALGORITHM (the factory ones, then
                                          * USER 1-4), bit 7 set = saved. Older projects: 0, taken from amen / syn_sel */
    uint8_t syn_inst;                    /* AMEN-1 1.4: the SYNTH instrument, its place in PRESETS' row of synths, bit 7
                                          * set = saved. Older projects: 0, taken from syn_sel */
    uint8_t spk_on;                      /* AMEN-1 1.7: GLO's SPEAKER, 1 = ON. Off unless switched on (spk_off before
                                          * it is no longer read: every project starts with the speaker off) */
    uint8_t rec_quant;                   /* AMEN-1 1.8: GLO's REC QUANTIZE, 1 = ON (REC puts a press on the nearest
                                          * 16th). Older projects: 0, OFF: a press goes where it was played (its
                                          * step and that step's nudge) */
} settings_t;

/* the song and the motion lanes: one blob, split across OBJ_SONG and OBJ_MOTION */
typedef struct {
    song_t song;
    lane_t lane[NLANE];
} arrange_t;

typedef struct {
    settings_t set;
    sound_t sound;
    pattern_t pat[NPAT];
    arrange_t arr;
} project_t;

extern project_t proj;

void project_defaults(void);
int project_load(void);                  /* 0 = loaded; else defaults are in place */
int project_save(void);                  /* 0 = saved and verified; -7 = too much to fit (nothing written) */
/* AMEN-1's USER presets: an object of len bytes (OBJ_UDRUM, OBJ_USYN) apart from the project; get copies n bytes at off
 * (0 = read; -1 none saved: dst zeroed), put writes them there (the rest as it was, zeros the first time) */
int project_user_get(uint32_t obj, uint32_t len, uint32_t off, void *dst, uint32_t n);
int project_user_put(uint32_t obj, uint32_t len, uint32_t off, const void *src, uint32_t n);
int project_save_settings(void);         /* the settings alone (proj.set as it is): 0 = saved */
void project_apply_io(void);             /* the settings into the sequencer and the engine: MIDI, the output */
void project_apply_cc(void);             /* CC OUT and MIX MIDI CH into the engine */
int project_mem_pct(void);
void project_flash_changed(void);        /* a restore wrote the flash: the next save writes every object */               /* how full the room for patterns, song and motion is, % */

void ui_init(void);
void ui_frame(void);
void ui_input_only(void);
uint32_t ui_frame_ms(void);             /* AMEN-1: ms between frames, by the audio's load (SPEC.md 7.3) */
int ui_animating(void);
int ui_dirty(void);
void ui_say(const char *a, const char *b);
void ui_warn(const char *a, const char *b);   /* ui_say for what did not happen: a screen reader says it whole */
/* backup and restore over USB (backup.c) */
void ui_flush(void);                     /* stopped: the unsaved changes saved now (a backup takes the flash's) */
void ui_hold_saves(int on);              /* 1: no save until 0 (a backup streams the flash) */
void ui_redraw(void);                    /* the whole screen drawn again at the next frame */
void app_restored(void);                 /* a restore wrote the project: loaded again, as at power-on */
