/* SPDX-License-Identifier: GPL-3.0-only */
/* X0X audio engine: the five parts, the mixer, the send FX and the master, driven by
 * the sequencer. engine_render() runs in the audio ISR; everything else is called
 * from the main loop and reaches the ISR only through the command queue, so the
 * engines' state is only ever touched by one context.
 *
 * Parameters are addressed as (target, voice, index) -> pot value, the same triple
 * the UI pages, the project file and the command queue use:
 *   T_909 / T_808   voice = track 0..10, or DR_KIT / D8_KIT (= 11) for the kit
 *   T_303           voice = 0 / 1 (303 A / B)
 *   T_BRK           voice 0: breaks.h params (the per-pattern ones live in the pattern)
 *   T_FX            fxbus.h params (reverb, delay, master drive / comp), 16 a voice: param k is voice
 *                   k / 16, index k % 16 (voice 0: the first 16; voice 1: TAPE, and those added since)
 *   T_MIX           voice = part 0..4: Level, Rev send, Dly send (drums: on top of the per-voice sends)
 *   T_MST           voice 0: master filter + limiter
 */
#pragma once
#include <stdint.h>
#include "../dsp/x0x_param.h"
#include "../seq/sequencer.h"
#include "../seq/motion.h"

enum { T_909, T_808, T_303, T_BRK, T_FX, T_MIX, T_MST, NTARGETS };
#define T_PROB NTARGETS                /* a lane's pseudo-target: a step's chance, 5..100 % (not in sound_t);
                                        * voice = part << 4 | drum track (0 on the 303s and the break) */
enum { PART_909, PART_808, PART_303A, PART_303B, PART_BRK, NPARTS };
/* T_MIX, per part: level, reverb send, delay send, pan (64 = centre) */
enum { MX_LEVEL, MX_REV, MX_DLY, MX_PAN,
       MX_FILT, MX_RESO, MX_DRIVE,         /* AMEN-1: the track's own insert (FX > TRACK): DJ filter (64 off), its
                                            * resonance, drive; before its sends */
       MX_EQLO, MX_EQMID, MX_EQFRQ, MX_EQHI,   /* 1.9: its EQ (64 flat; 0 a band killed), the mid's frequency */
       MX_BITS, MX_RATE, MX_WOB, MX_NOISE,    /* 1.9: DUSTY (0 off): bits, sample rate, wow, crackle */
       MX_COMP,                            /* 1.9: COMP (0 off), one knob */
       MX_NPARAMS };
#define NVOICES_MAX 12                 /* a drum machine: 11 tracks + the kit */
#define NPARAMS_MAX 16                 /* params per (target, voice) */
#define FX_VOICE(k) ((k) / NPARAMS_MAX)   /* T_FX's voice and index of fxbus.h's parameter k */
#define FX_INDEX(k) ((k) % NPARAMS_MAX)

/* the sound of a project: every pot of every engine, mirrored here by the main loop */
typedef struct {
    uint8_t v[NTARGETS][NVOICES_MAX][NPARAMS_MAX];
} sound_t;

extern seq_t seq;                      /* the sequencer (its pattern pointer is the project's) */
/* render stages (the PERF screen): 909, 808, 303 A, 303 B, BREAK, FX, MASTER, SEQ */
enum { PR_909, PR_808, PR_303A, PR_303B, PR_BRK, PR_FX, PR_MST, PR_SEQ, ENG_PROF_N };
extern volatile uint32_t eng_prof[ENG_PROF_N], eng_prof_frames;
void engine_motion_enable(int on);                          /* off: lanes do not play (the PERF test) */
void engine_motion_reset(void);                             /* lanes replaced (undo): knobs to their own values */
/* overload guard (engine.c): the platform reports each block's load after rendering it */
void engine_load(uint32_t pct, uint32_t frames);           /* ISR, after engine_render */
void engine_guard_enable(int on);                           /* off: full quality always (the PERF test) */
int engine_guard_active(void);
float engine_fx_dl_wb(void);                                /* ping-pong: an echo's share on the other side */
int engine_fx_dl_ping(void);                                /* ping-pong on (PING WIDTH above 0) */
extern volatile uint32_t eng_guard_count;                   /* times it engaged (PERF screen) */
extern volatile uint8_t eng_step[NTRACKS];   /* playheads for the UI */
/* AMEN-1 live record: a hit recorded onto the NEXT step (played just before it) has already sounded,
 * so the sequencer skips that voice's next hit once. The UI sets a flag (a byte: no read-modify-write
 * against the audio ISR), the ISR clears it */
extern volatile uint8_t eng_rec_skip[NKIT][NDRUM];
extern volatile uint16_t eng_peak[NPARTS];   /* part meters, Q15, decaying (UI) */
extern volatile uint8_t eng_hit[NKIT][NDRUM]; /* each drum track's last hit, 255 = full velocity (the UI lets it fall) */
#define SCOPE_N 256u
extern int16_t eng_scope[SCOPE_N];     /* the last output samples, for the screen */
extern volatile uint32_t eng_scope_w;
extern volatile float eng_trk_gr[5];        /* 1.9: each part's COMP: its gain now (1 none) */
extern volatile int eng_pscope_part;   /* >= 0: the scope holds that part alone (every 4th sample), for synth EDIT */

void engine_init(pattern_t *patterns, song_t *song, lane_t *lanes, const sound_t *base);
void engine_render(int32_t *out_lr, uint32_t n);   /* ISR: n stereo frames, 24-bit in int32 */

/* parameter descriptors (UI) */
int engine_nvoices(int target);
int engine_nparams(int target, int voice);
const x0x_param_t *engine_param(int target, int voice, int i);
const char *engine_voice_name(int target, int voice);

/* main loop -> ISR */
void engine_set(int target, int voice, int i, int value);   /* queued; the sound_t mirror is the caller's */
void engine_speaker(int on);           /* AMEN-1: GLO SPEAKER (off: silent unless the jack has a plug) */
void engine_warm(int on);              /* AMEN-1: the warm master (dsp/amen_fx.h) */
float engine_pump_db(void);            /* AMEN-1: PUMP's duck now, dB (>= 0) */
float engine_comp_gr_db(void);         /* AMEN-1: the master compressor's reduction, dB, peak-held */
float engine_delay_ms(void);           /* AMEN-1: the delay's time now (the division at the tempo), ms */
void engine_out_loud(int on);          /* 1: the output at the codec's full scale (6 dB hotter than Felucca's) */
void engine_usb_full(int on);          /* 1: engine_render at full level, engine_volume the MASTER knob after */
void engine_volume(int32_t *out_lr, uint32_t n);   /* ISR, after engine_render (and the USB tap) */
void engine_apply_sound(const sound_t *s);                  /* queue every value (load, init) */
void engine_sound_defaults(sound_t *s);                     /* each engine's power-on values */
void engine_sound_centre_drum_pans(sound_t *s);             /* every drum voice's PAN (its last pot) to centre */
void engine_drum(int kit, int voice, float vel);            /* play now (keys) */
void engine_bass_on(int part, int note, int accent, int slide);
void engine_bass_off(int part);
void engine_brk_live(int key, int down);
/* AMEN-1 SYNTH part (dsp/synth.h: SP_* parameters, SYN_* engines) */
void engine_perf(int fx, int on);       /* AMEN-1: a PERFORM effect held (PF_*, dsp/amen_perf.h) or let go */
float engine_perf_vis(int *fx);         /* AMEN-1: the effect sounding (-1 none) and its progress 0..1 */
void engine_syn_midi(int poly);         /* AMEN-1: SYNTH MIDI CH's notes play the synth (1) or the 303 (0, ACID) */
void engine_syn_layer(int layer, int acid_mask);   /* AMEN-1 1.7: the layer the keys play (0 BASS 1 CHORDS
                                                    * 2 LEAD, its commands go there) and the layers on the 303 */
#define PERF_SYN_VOICES 8
void engine_part_mute(uint32_t mask);   /* 1.7: MIXER: a bit per part (PART_*) muted */                 /* dsp/synth.c NVOICE: the synth voices PERF TEST holds */
void engine_syn_to(int layer);           /* the next commands to that layer only (the keys stay where they are) */
float engine_syn_peak(int layer);        /* the layer's peak since the last call, 1 = full scale (the screen) */
void engine_syn_on(int note, int vel);
void engine_syn_off(int note);
void engine_syn_all_off(void);
void engine_syn_engine(int e);
void engine_syn_set(int i, int v);
#define ENGINE_NARPRATE 6                /* 1/4 1/8 1/8T 1/16 1/16T 1/32 */
void engine_arp(int mode, int rate);     /* AMEN-1: 0 off, 1 up, 2 down, 3 up/down, 4 random; rate | velocity << 3 */
void engine_arp_add(int note);           /* a held note joins the arp (in place of engine_syn_on) */
void engine_arp_del(int note);
void engine_arp_clear(void);
extern volatile uint32_t eng_arp_notes;
/* AMEN-1 1.6: the SYNTH's notes in the beat, played on the drums' steps as if their keys were pressed (into the
 * arp when it is on, the 303 for ACID) */
void engine_synpart(int layer, const synpart_t *p);   /* 1.7: one per layer (BASS, CHORDS, LEAD) */
void engine_syn_skip(int layer, int step, uint32_t mask);    /* those notes of that step not once: they were just recorded
                                                   * there and are sounding already */
extern volatile uint32_t eng_trk_notes;
/* AMEN-1 1.7: each step's velocity and nudge (engine.c: bits 0-3 velocity, 0 = full, n = n/16; bits 4-7 nudge,
 * -7..7 sixteenths of a step): the drums' [NKIT][NDRUM][NSTEPS], the synth layers' [3][NSTEPS] */
void engine_stepx(const uint8_t *drum, const uint8_t *syn);
extern volatile uint32_t eng_nudged;              /* played off the grid so far (the tests) */           /* notes the track played (the simulator's tests) */
void engine_brk_loops(void);                                /* (re)read the A / B loops of the current pattern */
int engine_brk_slice(void);                                 /* slice sounding now, -1 none (UI) */
void engine_brk_state(int *slice, int *bank, int *div, int *running);
int engine_brk_outline(int which, uint8_t *peaks, int n);   /* the loop's peaks for the screen (main loop) */
/* motion (seq/motion.h): lanes play into the engine, never into the sound_t mirror */
int engine_motion_part(int target, int voice);              /* the part a parameter's lane follows */
int engine_motion_value(int lane);                          /* what the lane plays now, -1 none */
void engine_motion_rec(int lane);                           /* record a pass from the next step */
void engine_motion_hold(int lane);                          /* the knob wins for a pass */
float engine_gr_db(void);                                   /* master compressor gain reduction (UI meter) */
void engine_master_format(int i, char *buf);                /* a master pot in its unit */
/* MIDI CC (the fixed map: docs/MANUAL.md section 16). A role is a part (PART_*), its CCs on its own channel,
 * or CC_ROLE_MIX: the mixer, the FX and the master, on MIX MIDI CH */
enum { CC_OUT_OFF, CC_OUT_KNOBS, CC_OUT_ALL };
#define CC_ROLE_MIX NPARTS
void engine_cc_config(int mode, int mix_ch);               /* CC OUT; MIX MIDI CH 0-15, SEQ_CH_OFF = none */
int engine_cc_chan(int role);                               /* the role's channel 0-15, SEQ_CH_OFF = none */
int engine_cc_param(int role, int cc, int *t, int *v, int *i);   /* what the CC sets: 1, its pot; 0 nothing */
int engine_cc_of(int t, int v, int i, int *role);           /* the CC a pot sends (never an alias), -1 none */
int engine_cc_send(int t, int v, int i, int val);           /* main loop: the pot's CC out (CC OUT on, room
                                                             * left for the notes): packets sent */
int engine_cc_take(uint32_t *pkt);                          /* main loop: a CC that came in (USB-MIDI), 0 none */
int engine_cc_echo(uint32_t pkt);                           /* 1: a CC the lanes just sent (ALL), come back */
int engine_brk_nslots(void);                                /* built-in loops + user slots */
const char *const *engine_brk_slot_names(void);
