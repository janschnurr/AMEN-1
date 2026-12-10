# AMEN-1 – Product Specification

> Custom firmware for the M-VAVE FM-1 (pink/purple edition).
> A pocket box for **programming drums** and **playing synths and bass**, made for **Liquid DnB, Boom Bap and Fred-again-style house**.
> Ideas start on the device; finishing happens in Ableton. AMEN-1 is an instrument, not a DAW.
> **Less is more:** every button does what its label says, no menu diving, no double mappings.
> **The look is a core feature, not an extra.**

Revision 2 (2026-12-08): reworked in a Q&A with the user. Where this file and older notes disagree, this file wins.

---

## 1. Vision in one sentence

An OP-1-like instrument in pocket size: pick DRUM or SYNTH, pick an instrument and a flavor, shape it with four color-coded knobs, put effects on it, all beautifully animated. Warm and vintage, never sterile.

## 2. Target user

- Hobby producer (Ableton Live 12 Suite + Push 2, Serum, Keyscape, SP-404 MKII with DOOM OS).
- Genres: Liquid DnB, Hip-Hop/Boom Bap, house in the style of Fred again... Wants **warm/vintage**, dislikes a "lab" sound.
- Plays guitar and bass, barely piano, wants to learn. So: **subtle** piano help (note and chord names, key & scale like Push), **no generators**.
- Needs concrete defaults and few A/B choices. Not a firmware developer; the project is built with Claude Code.

## 3. Hardware (verified in the upstream code)

- M-VAVE FM-1, **old flash chip (0x856014, Puya P25Q80)**. The new chip (0xB36014, UC25HQ80) is detected and supported.
- JieLi AC79 (WL82), 2 cores at 360 MHz; core 1 helps the audio interrupt, with a 1-core fallback. RAM is nearly full (.data+.bss ≈ 98 KB of 98 KB); new data goes into the pool or flash.
- ST7789 display 240×240. Audio 44.1 kHz.
- **27 note keys** F3–G5: **16 white** (= 16 steps) and **11 black** (= 11 drum pads).
- **14 buttons:** FX, SEL, ENV, LFO, EDIT, GLO, HOME, SAVE, ARP, SEQ, PLAY, REC, OCT−, OCT+.
- **7 encoders:** SELECT, ALGORITHM, PRESETS, KNOB 1–4.
- USB-C (MIDI, audio), TRS MIDI in, line/headphone out, internal speaker.
- The device currently runs **JIANT**, not the stock firmware (see §11).

## 4. Base

- **Fork of X0X** (`github.com/charlesvestal/fm1-x0x`, GPL-3.0), itself a Felucca fork: 808/909/303 engines, sequencer, web installer, Safe Mode, dual-core detection.
- Engines and effects may come from **Felucca** (`github.com/hugelton/Felucca`, GPL-3.0) and other GPL firmwares (SLOOP, Hortator, h1 …) with credits.
- **Visual inspiration only, no code or assets:** Teenage Engineering OP-1 (main reference), OP-Z/OP-XY, Baud Girl FM-1+VA (closed source). No TE graphics, data or sounds.
- **Removed from X0X** (also frees RAM): second 303 (303B), TB-3PO, song mode, break player and user break slots, pattern banks, probability, ratchets, parameter locks, 32/64 steps.

## 5. Controls

### 5.1 The three layers (top-left encoders)

| Encoder | Chooses | Values |
|---|---|---|
| **PRESETS** | Instrument in the track (1.7) | DRUM: 808 · 909 · 707 · 606 · SP-12; BASS: SUB … FM; CHORDS: the KEYS and PADS; LEAD: BELL … NYLON. An instrument is anything with its own scene. Changes when the knob rests |
| **ALGORITHM** | Preset | The instrument's factory presets (the kits' flavors; 3 per synth), then USER 1–4 |
| **SELECT** | What the page holds | HOME: the track (DRUM · BASS · CHORDS · LEAD, 1.7) · EDIT/SEQ: the drum voice · FX: the slot · GLO: the row |

There is no mode switch (decided 2026-12-09): a kit makes the keys pads and steps, a synth makes them a keyboard; DRUM and SYNTH are just the two kinds of instrument.

A preset is a finished sound to start from. You turn through presets until one fits, then tweak with the 4 knobs. No generators.

**USER presets (decided 2026-12-09):** 4 per instrument after its factory presets. SAVE on one stores the sound (a kit: every voice's pots except pan and sends; a synth: every SYNTH parameter, ACID the 303's pots) in two flash objects of their own (OBJ_UDRUM, OBJ_USYN at 0xA0000, where X0X's first sample slot was), apart from the project, so a new project or FACTORY RESET keeps them. Factory presets stay fixed; nothing is stored without SAVE.

### 5.2 Buttons

| Button | DRUM | SYNTH |
|---|---|---|
| **HOME** | Back to the home view (all voices). Tapping HOME repeatedly on the home view = **tap tempo** | Back to the play view. Tapping repeatedly there = tap tempo |
| **EDIT** | Sound of the selected voice | Second sound page of the flavor |
| **SEQ** | Step sequencer; **press again = MUTE page** | Jumps to the DRUM step sequencer |
| **ENV** | Jumps to SYNTH → envelope | Envelope (ADSR) |
| **LFO** | Jumps to SYNTH → LFO | LFO |
| **ARP** | Jumps to SYNTH → arp | Arpeggiator + chord mode |
| **SEL** | Jumps to SYNTH → key & scale | Key & scale |
| **FX** | FX chain; press again = next slot | same (one shared chain) |
| **GLO** | Settings | same |
| **SAVE** | Save the project now (autosave also runs) | same |
| **PLAY** | Start/stop | same |
| **REC** | Live-record pads into the beat (quantized) | — (until a synth track exists) |
| **OCT− / OCT+** | — | Keyboard octave |

**Keys:** DRUM: black keys = pads (play + select voice), white keys = the 16 steps. SYNTH: all 27 keys = keyboard.

### 5.3 Knobs per page (4 knobs = 4 fixed colors)

| Page | K1 pink | K2 mint | K3 lemon | K4 pumpkin |
|---|---|---|---|---|
| DRUM home | LEVEL | PAN | SEND | TEMPO |
| DRUM edit | TUNE | DECAY | TONE | CHARACTER (snappy / noise / drive, per voice) |
| DRUM seq / mute | SWING (50–75 %) | — | — | TEMPO |
| SYNTH play | Macro 1 | Macro 2 | Macro 3 | Macro 4 (per instrument, e.g. REESE: DETUNE · CUTOFF · RESO · GLIDE) |
| SYNTH edit | 4 more sound parameters per engine (incl. SEND) | | | |
| ENV | ATTACK | DECAY | SUSTAIN | RELEASE |
| LFO | RATE | DEPTH | TARGET | SHAPE |
| ARP | ARP (off · up · down · up/down · random) | RATE (tempo-synced) | CHORD (off · triad · 7th · 9th, in key) | HOLD |
| SEL | KEY | SCALE | MODE (HINT = LEDs only · LOCK = only scale tones) | — |
| FX slot | 4 parameters of the slot | | | |

Knob 4 is TEMPO on every DRUM page, so tempo is always in the same place.

## 6. DRUM mode

**Instruments and their factory presets** (synthesized, so tunable and light on RAM; final list trimmed by ear in M2). Every instrument is a voicing of one of X0X's two drum engines (808 and 606 on the 808 engine; 909, 707 and SP-12 on the 909 engine, the SP-12 through each voice's SP12 drive: a 12-bit converter at 26.04 kHz), so a kit costs no RAM or CPU. Tables: `firmware/src/app/amen_kits.h`:

| Instrument | Flavors |
|---|---|
| 808 | CLASSIC · BOOM BAP · DNB · HOUSE · LOFI |
| 909 | CLASSIC · HOUSE · DNB · GARAGE |
| 707 | CLASSIC · HOUSE |
| 606 | CLASSIC · LOFI |
| SP-12 | BOOM BAP · DUSTY · LOFI (12-bit, gritty, punchy snare) |

**Voices:** up to 11 (one per black key): kick, snare, clap, rim, closed hat, open hat, ride/cymbal, low/mid/high tom or perc, shaker/cowbell. Values should feel like the real machines (808 kick with long decay and pitch sweep, 909 snare with tone and snappy).

**Sequencer (one beat per project):**

- One pattern of 1, 2 or 4 bars (16/32/64 steps; SEQ: BARS; decided 2026-12-09). The white keys show one bar, OCT−/OCT+ page through them; a new empty bar copies the ones before. No pattern switching, no song mode.
- Step on a white key: on / off. No accents (user decision: no double-tap layers).
- Swing global, tempo 60–200 BPM, **tap tempo** via HOME.
- **Live record:** REC + PLAY, play pads, quantized to 16ths.
- **Mute** per voice on the MUTE page (SEQ again): black keys toggle mutes.
- Clear the beat in GLO (with confirmation).
- The beat keeps running in SYNTH mode, so you can jam bass over it.
- **Synth layers (1.7, decided 2026-12-10):** three lines of synth notes in the beat, BASS (BASS group), CHORDS (KEYS, PAD) and LEAD, each with its own synth, preset and knobs. The synth chosen says the layer the keys play and record; the others play on. They share the eight synth voices (bass and lead mono, a chord the rest). SELECT on HOME picks the track (decided 2026-12-10), PRESETS the instrument in it. On SEQ a held white key: KNOB 1 the step's velocity, KNOB 2 its nudge (±7/16 step); KNOB 3 is BAR; OCT± only the synth's octave. GLO: 7 rows, MIDI and SYSTEM as sub-lists; KEY LIGHTS and WARM always on; speaker off by default.

## 7. SYNTH mode

**Instruments** (on the X0X/Felucca engines; each its own scene, all in PRESETS' row, grouped; 3 factory presets each, `firmware/src/app/amen_synths.h` SPRE, then USER 1–4):

| Group | Instruments |
|---|---|
| BASS | SUB · REESE · 808 BASS · ACID (303) · FM |
| KEYS | RHODES · WURLI · ORGAN · HOUSE ORG · HOUSE PNO |
| PAD | WARM · AIR · STRINGS · FM PAD |
| LEAD | BELL · PLUCK · SOFT LEAD · MARIMBA · NYLON |

**Engine plan (M3, decided 2026-12-09):** one poly synth part (6 voices) hosted on the second core in the slot of X0X's retired break player, its state in the pool (~60 KB free; the .data/.bss RAM is nearly full). It hosts Felucca's engines: ANALOG (MIT; SUB, REESE, 808 BASS, the pads, PLUCK, SOFT LEAD), FM6 (msfa port, Apache-2.0; RHODES, WURLI, HOUSE PIANO, BELL, FM bass) and WHEEL (MIT; ORGAN), with a voice allocator, ADSR, LFO and glide ported from Felucca's voice.c (GPL-3.0). ACID stays X0X's 303. Steps: (1) synth host + ANALOG, host test and CPU measurement; (2) FM6; (3) WHEEL; (4) SYNTH UI: instruments, flavors, macros, ENV/LFO/ARP/SEL pages, key & scale with LED hints, chord mode, arp, note/chord names; (5) scenes; (6) release 0.3.0.

- Mono/poly and glide per flavor; octave with OCT−/OCT+; key velocity.
- **Piano help, subtle:** the screen shows the played note and chord name in Ableton format (`A#`, not `B♭`). Key & scale on SEL like Push; LEDs light the scale tones (HINT) or only scale tones play (LOCK).
- **Chord mode** (ARP page): one key plays a chord built from the chosen key & scale. This is a playing aid, not a generator.
- **Arpeggiator:** up, down, up/down, random; tempo-synced; hold.

## 8. Effects

**One shared master chain** for everything, plus a **SEND knob** per drum voice and for the synth (how much DELAY and SPACE it gets). FX steps through the slots:

1. **FILTER**: LP/HP/BP, cutoff, resonance (sweep animation)
2. **COLOR**: tape (saturation, wow/flutter), bitcrush/downsample, drive
3. **DELAY**: tempo-synced (1/8, 1/8., 1/4 …), feedback, ping-pong, filter in the feedback
4. **SPACE**: room/hall/spring, size, damp, mix
5. **PUMP**: sidechain-style ducking from the kick

Always on:

- **Warm master:** subtle tape/analog warmth by default, switchable off in GLO.
- Master limiter.

**Performance FX** (stutter/repeat, filter throw, tape stop): how they are triggered is decided in M5 together with the user, without adding double mappings.

## 9. Design system (focus!)

**Goal:** like the OP-1: **professional but playful**. Artistic and happily a bit "out there", but always meaningful. Every graphic helps understanding and playing. You should want to show the device around.

### 9.1 Principles

1. **Art with function:** every scene is an artistic, surprising metaphor, but every knob changes it visibly and understandably.
2. **Professional order:** strict grid, clear type, lots of space, few colors. Playfulness comes from shapes and motion, not chaos.
3. **Two layers:** an art layer (the scene) and an info layer (values, tempo, mode) that always stays readable.
4. **Courage for abstraction:** Bauhaus, Swiss design, OP-1. A filter as a landscape, a delay as stairs into nothing, as long as the meaning is clear.
5. **No mascots, no creatures, no kitsch.** No generic gamer or neon look.
6. **Consistency:** same motion language (easing, timing) and shape language everywhere.

### 9.2 Colors

- One palette: **AMEN** (pink/purple, matching the case). No palette switching.
- Background: very dark aubergine, not pure black. Primary: pink/magenta. Secondary: lavender. Active: mint. Warning: peach/amber.
- **Knob colors:** K1 sakura pink · K2 mint · K3 lemon · K4 pumpkin (matched to printed knob caps that suit the pink/lilac case). Every parameter is shown in its knob's color everywhere.

### 9.3 Style

- Flat vector shapes, clear geometry, crisp pixel fonts readable on 240×240.
- **Every instrument, flavor family and effect has its own animated, audio-reactive scene.** Starting points:
  - 808 kick: a speaker cone; decay = how long it swings
  - 909: a row of running lights
  - SP-12 / boom bap: a spinning record with dust
  - REESE: two detuned waves wrapping around each other
  - SUB: a breathing circle
  - RHODES: swinging tines and hammers
  - PAD: slowly drifting clouds
  - BELL: a bell with ring waves
  - DELAY: echo rings getting smaller; SPACE: a room that grows with size
  - TAPE/COLOR: two reels (own design); FILTER: a curve that bends live
- DRUM home: every voice as an abstract shape reacting to its triggers; size = level, position = pan.
- Sequencer: steps as colored blocks, a running light as playhead.
- Boot animation with the AMEN-1 logo (own design). Transitions < 250 ms.
- Key LEDs mirror state: steps, selected voice, mutes, scale tones.

### 9.4 Technical rules for graphics

- **Audio always wins.** At load the frame rate drops, never the audio.
- Target 30 fps (at least 20) with dirty rectangles.
- All graphics as code or small sprites; watch the RAM budget.
- Scenes are developed and accepted in the browser simulator before they go to hardware.

## 10. Connectivity and system

- **USB audio:** class-compliant, record the master out straight into Ableton (from Felucca).
- **MIDI clock** in/out with start/stop (sync with Ableton); USB MIDI and TRS MIDI notes in/out.
- **Browser simulator** (WebAssembly) and **web installer** including the way back to the official firmware.
- **Safe Mode** on crash loops; 1-core fallback (from X0X).
- **One project** on the device, autosaved; SAVE saves immediately. What you want to keep, you record in Ableton.
- **GLO settings:** warm master on/off, clear beat, MIDI channel, clock source, key velocity, speaker on/off, brightness, CPU display (PERF), about.

**Not planned** (ask the user before adding): MIDI CC / MIDI learn, program change, web editor, MIDI file export, stems, resampling, user samples, extra palettes, Launchkey support, the X0X backup page.

## 11. Open points

- **Device runs JIANT:** before the first flash, check that the X0X installer and the way back to V15/V16 work from JIANT (WL80UBOOT mode as fallback). Hardware test of M0 is deferred until the user is ready.
- Publishing (push to GitHub, GitHub Pages) only after the user's OK.
- `.github/workflows/release.yml` is still X0X's: adapt or remove.

## 12. Milestones and acceptance

Every milestone ends with a **tagged release (.fwsc)**, a changelog entry and a **short test guide**. Until the hardware test, the user tests in the browser simulator; device acceptance follows before 1.0.

**M0 – Foundation** (code done locally)

- Fork builds reproducibly, simulator runs, renamed to AMEN-1 (name, firmware identity, boot screen), credits and licenses complete, one-command release.
- ✅ Acceptance: user flashes AMEN-1, sees the new boot screen, everything runs like X0X, and the way back to V15/V16 works.

**M1 – Design system, controls and slimming**

- AMEN palette, fonts, knob color system, components (value display, lists, step grid, header).
- Boot animation, DRUM/SYNTH transition, adaptive frame rate (graphics throttle, audio never).
- New control layout from §5 as a skeleton (pages exist, buttons do what the label says).
- Remove 303B, TB-3PO, song mode, break player, pattern banks and the other features listed in §4.
- ✅ Acceptance: the simulator looks consistent and finished, every button matches its label, no audio dropouts with a running beat.

**M2 – DRUM mode**

- Instruments and flavors from §6, voice parameters, sequencer (swing, mute, live record, tap tempo), first scenes.
- ✅ Acceptance: user builds a DnB 2-step, a boom bap and a house beat, tunes the kick like an 808 and records it.

**M3 – SYNTH mode**

- Instruments and flavors from §7, macros, ENV, LFO, arp + chord mode, key & scale with LED hints, note/chord names; drums keep running.
- ✅ Acceptance: user plays a Reese bassline and Rhodes chords in D# minor (e.g. D#m9 – Bmaj9 – F#maj9 – A#m11) in chord mode over the running beat.

**M4 – FX**

- Shared chain with sends, PUMP, warm master, limiter, FX scenes.
- ✅ Acceptance: filter sweep and delay throw sound clean, the CPU stays in the green.

**M5 – Polish and Ableton**

- All scenes artistically finished, consistent motion, LED feedback.
- USB audio, MIDI clock in/out, performance FX.
- ✅ Acceptance: everything in §10 works; the user would proudly show the device around. → 1.0.0

**M6 (optional) – synth track**

- A second sequencer track for bass/melody. Only after asking the user.

## 13. Non-goals

- No DAW: no timeline, no song mode, no pattern chaining.
- No Bluetooth.
- No copyrighted samples or graphics (no Amen break recording).
