# AMEN-1

![The start screen: a drum break runs into a sampler's display, is chopped into four slices, and each slice strikes a pad that spells AMEN.](img/amen-boot.gif "AMEN-1 starting")

AMEN-1 turns your M-VAVE FM-1 into a pocket box for drum & bass, hip-hop and house. Pick a kit
(**808, 909, 707, 606, SP-12**) and program a beat, then pick a synth (**BASS, KEYS, PAD, LEAD**) and
play over it. Every button does what its label says, and the four knobs keep their colours
everywhere.

To try it first, open the [AMEN-1 simulator](https://janschnurr.github.io/AMEN-1/emu/). It runs the
same code in your browser, with sound.

---

## Contents

1. Install and go back
2. The idea: instruments and presets
3. Controls
4. Drums
5. Synths
6. Effects
7. Settings and saving
8. MIDI and USB audio
9. Troubleshooting
10. Credits

---

## Your first beat in a minute

1. Press **black key 1** (kick), then **white keys 1, 7 and 11**.
2. Press **black key 2** (snare), then **white keys 5 and 13**.
3. Press **black key 4** (closed hat), then **white keys 3, 9 and 15**.
4. Press **PLAY**. Turn **ALGORITHM** to hear the kit's presets, **PRESETS** for another kit.
5. Turn **SELECT** two steps to **CHORDS** (RHODES) and play the keys over your beat.

---

## 1. Install and go back

Open the [web installer](https://janschnurr.github.io/AMEN-1/install/) in Chrome or Edge, connect
your FM-1 with a USB data cable and press Install. Don't unplug it while it's writing. When it
finishes, the FM-1 restarts into AMEN-1. To update, do the same; an update keeps your beat and
sound.

To go back to M-VAVE's firmware, use "Back to the stock firmware" at the bottom of the same page,
or M-VAVE's own updater, M-UPGRADE. A step-by-step guide for the first install, the backup and
the way back is in [FIRST-FLASH.md](https://github.com/janschnurr/AMEN-1/blob/main/docs/FIRST-FLASH.md).

> Installing other firmware is at your own risk. If your FM-1 ever won't start, see
> [Troubleshooting](#9-troubleshooting).

---

## 2. The idea: instruments and presets

The three encoders at the top left:

| Encoder | Does |
|---|---|
| **SELECT** | the **track**: **DRUM · BASS · CHORDS · LEAD**, at once, on every page (the page stays; ENV, LFO and ARP go to HOME on the drums). Each track keeps its instrument, preset, knobs and notes; the others play on. The drum voice is picked with its black key. |
| **PRESETS** | the instrument in the track: DRUM the kits **808 · 909 · 707 · 606 · SP-12**; BASS SUB, REESE, 808 BASS, ACID, FM; CHORDS the KEYS and PADS (RHODES … FM PAD); LEAD BELL … NYLON. It changes at once, each click; the top line shows the instrument and a dot for each in the track. |
| **ALGORITHM** | the instrument's preset: its factory presets (lists in sections 4 and 5), then **USER 1–4**, your own |

There is no mode switch: a kit makes the keys pads and steps (DRUM), a synth makes them a keyboard
(SYNTH). The beat keeps playing with the last kit whatever you pick. A preset is a finished sound to
start from. Turn through the presets until one fits, then shape it with the four knobs.

**Your own presets (USER 1–4).** After its factory presets, every instrument has four places of your
own. Turn ALGORITHM onto one: an empty place shows dimmed (USER 1: EMPTY) and leaves the sound as it is.
Turn the knobs until you like it and press **SAVE**: the sound goes into that place (the cassette is
labelled with it, say 808 USER 1) and the project is saved too. Next time you turn onto USER 1, the
sound comes back. Factory presets never change; your places stay through a new project and FACTORY
RESET. For a kit a place holds every voice's sound (but not the pans and sends), for a synth every
knob of every page. Like every save, it waits until the beat is stopped.

The new instrument opens from a line, and the line is its sound: a kit's hits, a
bass's slow swell, keys struck and dying away, a pad's soft waves, a lead's saw. It flattens as the page
opens, the instrument's name on it at first.

![Turning PRESETS through the instruments: a row of dots points while you turn; when the knob rests, the new instrument opens from a line drawn as its sound.](img/amen-presets.gif "PRESETS")

The top line of the screen always shows where you are: a coloured tab (each track wears a knob's colour:
DRUM pink, BASS mint, CHORDS lemon, LEAD pumpkin, as on the MIXER), the instrument and its preset (a USER one in the tab's colour), the tempo, a mint play sign while it plays and a red
dot while it records. A small gray dot means there are unsaved changes. Left of the tempo, three little
bars are the synth layers **BASS, CHORDS, LEAD**: each rises with its sound, the one you play is lilac, a
layer with notes gray, an empty one a stub.

The four knobs always have the same colours: **KNOB 1 pink, KNOB 2 mint, KNOB 3 lemon, KNOB 4
pumpkin.** Every value on the screen is drawn in the colour of the knob that changes it.

---

## 3. Controls

| Control | DRUM | SYNTH |
|---|---|---|
| **HOME** | Back to the home page. Tapped there in time: **tap tempo** | Back to the play page (tap tempo too) |
| **EDIT** | The sound of the selected voice | More sound of the instrument |
| **SEQ** | The track's steps; **again: the MIXER**; again: the steps | same, for the synth track's notes |
| **ENV** | Nothing (it says so) | Envelope (ACID: the 303's ENV MOD, DECAY, ACCENT, SLIDE) |
| **LFO** | Nothing (it says so) | LFO (not on ACID) |
| **ARP** | Nothing (it says so) | Arpeggiator and chords (not on ACID) |
| **SEL** | Key and scale (for every track) | same |
| **FX** | **Tapped:** this track's effects. **Held:** the global effects (KNOB 1 scrolls through them) | same |
| **GLO** | Settings; again: back | same |
| **SAVE** | Save now | same |
| **PLAY** | Start and stop | same |
| **REC** | Record the pads into the beat | Playing: record the keys into the beat. Stopped: **step edit** (notes on a chosen step) |
| **OCT− / OCT+** | Nothing | Keyboard octave |
| **MASTER** | Volume | Volume |

**Keys.** In DRUM, the 11 black keys are pads (each plays a voice and selects it), and the 16
white keys are the steps of the selected voice. In SYNTH, all 27 keys are a keyboard.

For three seconds after a page opens, the last line of the knob strip says what the keys and
buttons do there.

---

## 4. Drums

### The voices

Each black key is one voice, grouped the way your hand finds them:

| Black key | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| Voice | Kick | Snare | Clap | Closed hat | Open hat | Low tom | Mid tom | High tom | Rim | Cymbal (808, 606) / Crash (909, 707, SP-12) | Cowbell (808, 606) / Ride (909, 707, SP-12) |

### Instruments and presets

Turn **PRESETS** for the instrument and **ALGORITHM** for its preset. A preset is a finished kit
sound to start from; the knobs shape it from there. After the factory presets come USER 1–4.
The header names the instrument ("606"); the preset's name joins it once you turn ALGORITHM or a
preset other than the first is loaded.

| Instrument | Factory presets | Character |
|---|---|---|
| **808** | CLASSIC · BOOM BAP · DNB · HOUSE · LOFI | the long boom, hand claps, cowbell |
| **909** | CLASSIC · HOUSE · DNB · GARAGE | punch, a snappy snare, bright sampled hats |
| **707** | CLASSIC · HOUSE | clean and short, a little thin, no drive |
| **606** | CLASSIC · LOFI | a small kick, a sharp snare, bright hats |
| **SP-12** | BOOM BAP · DUSTY · LOFI | 12-bit grit on every voice, a fat snare |

All five are synthesized: the 808 and 606 on the 808 engine, the 909, 707 and SP-12 on the 909
engine. The SP-12's grit is each voice's drive set to **SP12**: a 12-bit converter at 26 kHz with a
soft clip, the sound of the late-80s samplers (its LOFI preset uses the coarser CRUSH). A new preset
sets every sound knob of the kit, but keeps your pans and sends. Your own tweaks are saved with the
project, until you choose another preset; to keep them for good, save them to a USER place.

The kits are modelled on the machines, not sampled from them (only the 909's hats and cymbals
are samples, from the open-source ER-99).

### Home

![A beat on the 808: the machine's panel plays along, then the SEQ grid with the playhead running and steps being added.](img/amen-beat.gif "A beat")

HOME shows the instrument as its machine: every kit (808, 909, 707, 606, SP-12) has its own panel,
laid out like the original machine (the 808's coloured keys, the 909's sections, the 707's LCD and
faders, the 606's selectors, the SP-12's faders over pads) and drawn flat. The selected voice is pink. The knobs show the voices' settings and turn with them, the pads and step
keys light up as the beat runs and the voices hit. Muted voices go dark. Below are the selected
voice's name and its 16 steps (of the bar on the keys).

| Knob | 1 | 2 | 3 | 4 |
|---|---|---|---|---|
| Home | LEVEL | PAN | TUNE | DECAY (or TAIL) |

TEMPO is on SEQ (KNOB 4), or tap HOME in time. How much of the drums goes to the delay and the reverb:
FX (tapped), SENDS: DELAY and REVERB.

### Edit

![EDIT on the kick: turning DECAY, TUNE and DRIVE, the rings grow, tighten and glow with the knobs.](img/amen-edit.gif "Shaping a voice")

EDIT shows the selected voice large. Its rings reach further the longer it decays, sit closer
together the higher it is tuned, and its colour brightens with the tone. Press another black key
to edit another voice.

| Knob | 1 | 2 | 3 | 4 |
|---|---|---|---|---|
| Edit | TUNE | DECAY | TONE | CHARACTER |

The names under the knobs are the voice's own: CHARACTER is SNAPPY on a snare, SOUND on the 808's
toms (tom or conga), DRIVE where a voice has nothing else. On voices without a TONE, knob 3 is
the next thing that shapes their colour (ATTACK, TAIL or DRIVE).

### The beat


A project has **one beat of 1, 2 or 4 bars** (16, 32 or 64 steps). Pick a voice with its black key,
then press white keys to set its steps. Each press turns a step **on or off.**

**Velocity and nudge.** On SEQ, **hold** a white key and turn: **KNOB 1** is that step's **velocity**
(how loud, 6–100 %), **KNOB 2** its **nudge** (up to 7/16 of a step early or late, for a laid-back or
pushed feel). The step is drawn as tall as it is loud and moved as far as it is nudged. Let go after
turning and the step stays; a quick tap still turns it on or off. A step turned on is always full and
on the grid.

SEQ shows the whole beat as a grid: a row per voice, a column per step. The playhead is the mint
column; the white keys light the selected voice's steps.

| Knob | 1 | 2 | 3 | 4 |
|---|---|---|---|---|
| SEQ | SWING (50–75 %) | BARS (1, 2, 4) | BAR (the bar on the keys) | TEMPO |
| SEQ, a step held | VELOCITY | NUDGE | | |

**Longer beats.** Turn **BARS** on SEQ to make the beat 2 or 4 bars long. A new bar starts as a copy
of the ones before, so a variation is just a few steps changed: a kick moved in bar 2, a snare fill
at the end of bar 4. The white keys always show one bar: **BAR** (KNOB 3 on SEQ) pages through them. Over the SEQ grid a strip shows
the bars: pink the one on the keys, mint the one playing. Turn BARS back down and the extra bars
are kept: turn it up again and they come back as they were. Live recording records into every bar.

![BARS: the beat made two bars long, OCT+ to bar 2, a snare fill added there; the strip over the grid shows the bar playing.](img/amen-bars.gif "Two bars")

**Live record:** press REC, then PLAY, and play the pads (in DRUM). Each hit is kept **as you played
it**: on its nearest step, with that step's nudge set to how early or late it came (up to 7/16 of a step,
so the feel stays). Want it tight on the grid instead? Set GLO > **REC QUANTIZE** to ON. Press REC
again to stop recording.

**Tap tempo:** on the home page, tap HOME in time. From the third tap the tempo follows (60–200
BPM). The first HOME from another page only takes you home.

### Mixer

![MIXER: a fader per track in its knob's colour; the drums muted and back, then the snare.](img/amen-mute.gif "Mixer")

Press SEQ again for the **MIXER**: a fader per track, **KNOB 1–4 = DRUM, BASS, CHORDS, LEAD** (each knob in
its own colour), with each track's sound as a meter beside it. **White keys 1–4 mute** the tracks (a
muted track is crossed out); the **black keys mute** the drum voices, as chips under the faders. The lit
keys are what plays. SEQ goes back to the steps.

### Changing the kit

Turn PRESETS to change the drum instrument. The beat moves over voice by voice, with its mutes,
so your groove keeps playing on the new kit. Instrument and preset are saved with the project.

---

## 5. Synths

![KEYS RHODES played: a tine over every key strikes, the chord name appears (Fmaj7), the small keyboard lights the held keys.](img/amen-synth.gif "Playing KEYS")

Every synth instrument has its own moving picture: the RHODES opened up with a tine over each key, the bells
on their rail, the organ's drawbars and Leslie, the REESE's two drifting saws, and so on. The parts
a knob changes are drawn in that knob's colour, and while you turn a knob its part lights up and the
rest steps back. On RHODES, WURLI and HOUSE PNO each key strikes its own tine, reed or string; on
BELL each note name rings its own tube.

Turn SELECT on HOME to a synth track: BASS, CHORDS or LEAD. All 27 keys play its instrument, every key
its own voice (up to eight at once, shared by the three tracks). PRESETS picks the instrument in the
track, ALGORITHM its preset: three factory presets each, then USER 1–4.

| Group | Instrument | Factory presets | Engine |
|---|---|---|---|
| BASS | SUB | DEEP · PUNCH · GLIDE | ANALOG |
| | REESE | CLASSIC · WIDE · GROWL | ANALOG |
| | 808 BASS | LONG · SHORT · DIRTY | ANALOG |
| | ACID | CLASSIC · SQUELCH · DEEP | X0X's 303 |
| | FM | CLASSIC · SOFT · HARD | FM |
| KEYS | RHODES | CLASSIC · SOFT · DIRTY | FM |
| | WURLI | CLASSIC · MELLOW · BARK | FM |
| | ORGAN | FULL · JAZZ · ROCK | WHEEL (tonewheel organ) |
| | HOUSE ORG | CLASSIC · STAB · BRIGHT | WHEEL |
| | HOUSE PNO | CLASSIC · BRIGHT · MELLOW | FM |
| PAD | WARM | CLASSIC · DARK · SLOW | ANALOG |
| | AIR | CLASSIC · BRIGHT · SOFT | ANALOG |
| | STRINGS | CLASSIC · WIDE · STACC | ANALOG |
| | FM PAD | CLASSIC · GLASS · WARM | FM |
| LEAD | BELL | CLASSIC · SOFT · CHIME | FM |
| | PLUCK | CLASSIC · SHORT · SQUARE | ANALOG |
| | SOFT LEAD | CLASSIC · BRIGHT · VIBRATO | ANALOG |
| | MARIMBA | CLASSIC · SOFT · HARD | FM |
| | NYLON | CLASSIC · SOFT · BRIGHT | FM |

The basses and SOFT LEAD play one note at a time: hold a key and press another to glide into it.
OCT− and OCT+ move the keyboard by octaves; the lowest key plays F1 at octave 0. The beat keeps
playing while you jam.

**Knobs.** On the play page the four knobs are the instrument's macros: the four things that change it
most (for example DETUNE, CUTOFF, RESO and GLIDE on REESE; BRIGHT, FEEDBK, RELEASE and VIBRATO on the
FM keys). EDIT has three more of the instrument's own, and goes in close: the track's own waveform
across the screen (the drums left out; a short sound's last wave stays, paler), and each knob draws
what it does over it, in its colour. DETUNE doubles the wave and lets the copies drift apart, DRIVE
brings clip lines in from top and bottom, CUTOFF draws the filter's curve with the highs in shadow,
NOISE scatters grit round the line, WAVE shows the ideal shape behind the real one, MIX the second
oscillator, the envelope knobs a hull round the wave, RATE and DEPTH the LFO's sine the wave rides on,
VIBRATO a sideways sway, the organ's SUB, BODY and TOP its three partials, ACID's ACCENT spikes on the
beats and SLIDE a gliding pitch line.

![Synth EDIT: REESE's drive and depth, RHODES detuned, WARM's noise, ACID's slide.](img/amen-synthedit.gif "Synth EDIT")

ENV is
the envelope (ATTACK, DECAY, SUSTAIN, RELEASE), LFO the wobble (RATE, DEPTH, TARGET: pitch, cutoff,
volume or shape) and VOICES (POLY or MONO). RATE turned left past its slowest free rate goes **in time**:
8 BAR, 4 BAR, 2 BAR, 1 BAR, 1/2, 1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32, starting with the beat when you press
PLAY. Ideas: AMP at 1/8T or 1/16 is a Rhodes tremolo, CUTOFF at 2 BAR a filter breathing over the
chords, PITCH at 1/16 with a little DEPTH a worn record's warble. The FM sounds bring their own envelopes: ENV can only
make them shorter.

Each of these pages draws what its knobs do. **ENV** is a hill in the knobs' colours (the climb is
ATTACK, the fall DECAY, the plateau SUSTAIN, the slope RELEASE), each part's time under it, and a
light rides it in real time when you play. **LFO** shows the wave at its rate, its depth, and the
target moving with it. **ARP** shows the held notes as steps, the one playing lit. **SEL** turns the
ring of twelve notes to the key and lights the scale.

![ENV on PAD WARM: the envelope as a hill in the knobs' colours; a light rides it while a key is held, and the climb gets shorter as ATTACK turns down.](img/amen-env.gif "ENV")

ACID keeps the 303's knobs (CUTOFF, RESO, ENV MOD, DECAY; EDIT: ACCENT, DRIVE, SLIDE; ENV: ENV MOD,
DECAY, ACCENT, SLIDE). LFO and ARP do not work on ACID and say so.

**Saved.** The instrument, the preset and every knob as you left it are saved with the settings
(autosave) and come back after power-off. A new preset starts from its own sound again; to keep a
sound for good, SAVE it to a USER place.

![SEL: the ring of twelve notes turns to the key, the scale's notes light up.](img/amen-scale.gif "Key and scale")

**Key and scale (SEL).** KEY (C to B), SCALE (MINOR, MAJOR, DORIAN, PHRYGIAN, LYDIAN, MIXOLYD,
HARM MIN) and MODE: **OFF** (the default) leaves every key free and unlit; **HINT** lights the scale on
the keys (the key's own notes bright, the others dim) and every key still plays; **LOCK** plays only the
lit keys. The page shows the twelve notes
round, the scale's lit, the key largest. Saved with the settings.

**Chords (ARP > CHORD).** OFF, TRIAD, 7TH, 9TH, 11TH: one key plays the chord on that scale tone,
stacked in thirds from SEL's scale (a key between scale tones takes the one below). In D# MINOR with
9TH, D# plays D#m9, B Bmaj9, F# F#maj9; with 11TH, A# plays A#m11 (11TH leaves out a minor ninth, it
only clashes). The screen names what you play in Ableton's spelling, chords too (D#m9, A#m11), also
when you hold several keys yourself. Not on ACID (the 303 plays one note).

![ARP: four held notes as steps, the playing one lit in turn.](img/amen-arp.gif "Arpeggiator")

**Arpeggiator (ARP).** ARP (OFF, UP, DOWN, UP/DN, RANDOM) plays the held notes one after another,
RATE sets how fast (1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32 of the tempo). While the beat plays, the arp
starts again on every beat, so it sits on the drums; stopped, it runs at the tempo by itself. With
CHORD on, one key arpeggiates the whole chord. HOLD ON keeps the notes going after you let go; the
next key you press starts a new set. Not on ACID.

### Recording the synth

![The synth's SEQ: the recorded notes as a roll, chords stacked, each as long as it was held; the step playing lit mint.](img/amen-synthrec.gif "Synth notes")

The beat holds three tracks of synth notes next to the drums: **BASS**, **CHORDS** and **LEAD**. You
play and record the track SELECT is on; each keeps its own synth, preset and knobs, and the others play
on. Record a bass on REESE, turn SELECT to CHORDS and record RHODES chords over it, then a lead. The three share eight voices: a bass and a lead
keep one each, a chord gets the rest.

Press **REC**, then **PLAY**, and play the keys: each key's notes (its whole chord with CHORD on) are kept as you played them, as the pads are
(GLO > REC QUANTIZE ON: on the grid), and each note keeps as long as you held it. Up to six notes per step. Press REC again to stop.

The beat plays each layer back on its synth, also while you are on a kit, as if the keys were pressed
again: with the arp on, the arp plays the layer you are on; on ACID, the 303 plays the bass. Change the
synth within a layer and its notes play on the new one. They are saved with the
beat, follow BARS like the drums, and CLEAR BEAT (GLO) clears them too.

**Step edit: notes without playing in time.** On the synth track's SEQ, stop the beat and press
**REC**: the roll marks a step in red. **KNOB 1 (STEP)** chooses the step; the screen names its notes and
**their keys light up**. Now **each key you press adds its note** to the step (with CHORD on, its
chord); press a lit key again and its note goes off. Up to six notes. **KNOB 2 (LENGTH)** says how many
steps the notes last, and turns the step's notes longer or shorter too, so a chord can ring over a bar.
**KNOB 3** is the step's **velocity**, **KNOB 4** its **nudge**. REC again ends it; PLAY instead starts
live recording. Notes only go off in step edit.

**SEQ** in SYNTH shows the layer you are on as a roll, the other layers' notes as faint outlines behind: a column per step of the bar, higher notes higher, the lowest
and highest named on the left. The keys play the track as on HOME (steps are chosen in step edit, on KNOB 1).
**BAR** (KNOB 3) pages the bars.
SEQ again goes to the MIXER.

---

## 6. Effects

![FX DELAY under a beat: the echoes pulse in time and spread further as FEEDBACK turns up and TIME changes.](img/amen-fx.gif "FX, the DELAY slot")

**Tap FX** for the effects of the track you are on (DRUM, BASS, CHORDS or LEAD): FILTER, EQ, DUSTY,
COMP and SENDS, each track its own. **Hold FX** for the global effects, which
work on the whole mix. There, **KNOB 1 (EFFECT)** scrolls through them as a list (FILTER, COLOR, DELAY,
REVERB, PUMP, PERFORM) and KNOBS 2–4 turn the effect's settings. COLOR, DELAY and REVERB have four
settings: KNOB 1 stops twice on them, first on the first three, then (shown as COLOR+, DELAY+, VERB+) on
the last three. SELECT stays the track.

The track's effects (FX tapped) work like the global ones: **KNOB 1 (EFFECT)** picks one, in the order
they play, KNOBS 2–4 turn it (EQ and DUSTY have four settings: KNOB 1 stops twice, the second shown as
EQ+, DUSTY+). The tabs on top show where you are.

| Effect | 1st | 2nd | 3rd | 4th | Picture |
|---|---|---|---|---|---|
| FILTER | FILTER (DJ: left low-pass, right high-pass, middle off) | RESO | DRIVE | | the track as a tone, the filter's curve over it, the other three small below |
| EQ | LOW | MID | FREQ (where the mid sits, 150 Hz–6 kHz) | HIGH | the track's sound as bars, the EQ's curve bending them |
| DUSTY | BITS (fewer: grittier) | RATE (lower: as an old sampler) | WOBBLE (a worn record's wow) | NOISE (crackle and hiss, only while the track plays) | a record turning, the track's wave in steps, dust |
| COMP | COMP (one knob: the hit comes through, then it is held down) | LEVEL | | | the track's loudness going by, what goes in and what comes out, how much is taken in dB |
| SENDS | DELAY | REVERB | | | how much of the track goes into the delay and the reverb |

EQ is an isolator: the sound split into three bands, LOW, MID and HIGH, at the middle (64) the sound
as it is, up to +12 dB to the right, all the way left **gone** (KILL): turn LOW off for a sample-style
thin loop, HIGH off for dark, dusty drums. EQ and DUSTY work on the track's dry sound; its sends hear it
before them.

![Track FX: the drums' LOW killed on the EQ, then DUSTY, COMP and the SENDS.](img/amen-trackfx.gif "FX, the track's effects")

The global effects, setting by setting (KNOBS 2–4 show three of them at a time):

| Effect | 1st | 2nd | 3rd | 4th | Picture |
|---|---|---|---|---|---|
| FILTER | FILTER (TYPE DJ: left low-pass, right high-pass, middle off) or CUTOFF (LP, BP, HP) | RESO | TYPE: DJ, LP, BP, HP | | the filter's curve over the spectrum, and your sound through it |
| COLOR | DRIVE | TYPE: OFF, DIODE, SOFT, SAT, FUZZ, PDIST, FOLD, CRUSH, TAPE | WOBBLE (wow and flutter, as a worn tape) | COMP | your sound's wave through the character; tape reels for TAPE and WOBBLE |
| DELAY | TIME | FEEDBACK | TONE | PING (the echoes left and right) | the echoes, spaced by the time, pulsing in its rhythm |
| REVERB | TYPE: ROOM, HALL, SPRING | SIZE | TONE | MIX | a room, a hall's arches or a spring, with your hits rippling through |
| PUMP | AMOUNT | RELEASE | | | the synth tracks (and their sends) ducking on the kick, over time; the drums stay as they are |
| PERFORM | | | | | the white keys 1–8 play effects on the whole mix (below) |

### Track effects

Each of the four tracks has its own drive and DJ filter, before its sends, so the delay and the reverb
hear it as it sounds. Filter only the drums while the bass stays open, or drown the lead in reverb and
keep the bass dry. The delay and the reverb themselves (their time, size, type) are shared: there is
memory for one of each. Each track's volume is on the MIXER (SEQ twice).

### PERFORM

![FX PERFORM: REPEAT 1/8, then GATE, DRUMS and REVERSE held over the beat.](img/amen-perform.gif "FX, the PERFORM slot")

On the PERFORM slot (hold FX, then KNOB 1 to PERFORM) the white keys 1–16 are effects for the whole
mix, over every track. They work on what plays: with the beat stopped they say PLAY FIRST. **Hold** a key: the effect
plays; let go: it stops (even if you have left the page in between).

| Key | Effect | What it does |
|---|---|---|
| 1–4 | REPEAT 1/4 · 1/8 · 1/16 · 1/32 | Catches what plays and loops it at that length, in time. Go from a longer to a shorter one while holding for a stutter that gets faster |
| 5 | LOW FILTER | A low-pass closes over one bar; let go and it is open again |
| 6 | HIGH FILTER | A high-pass opens over one bar, the bass fades away |
| 7 | ECHO THROW | Everything into the delay with more feedback; let go and the echoes ring out |
| 8 | TAPE STOP | The mix slows to a stop over one beat, like a tape machine switched off |
| 9 | GATE | The mix cut in 16ths: open, shut, open, from the moment you press |
| 10 | CRUSH | Fewer bits, a lower rate: the mix gone gritty and digital |
| 11 | REVERB | Everything into the reverb; let go and it rings out |
| 12 | DRUMS | Only the drums: the synth tracks out while held |
| 13 | DROP | No drums: the drums out while held, the synths go on |
| 14 | REVERSE | The last beat caught and played backwards, over and over |
| 15 | VINYL | An old record: thin, warm, crackling |
| 16 | RISE | Noise swelling up over one bar, brighter and louder: a build before the drop |

REPEAT, REVERSE and TAPE STOP borrow the delay's memory while they play: the delay fades out and starts
fresh afterwards.

The master limiter is always on, and a gentle tape-like saturation with a soft top-end roll-off
warms the whole mix.

---

## 7. Settings and saving

![GLO: the settings as a list, the selected row lit.](img/amen-glo.png "Settings")

GLO opens the settings. **KNOB 1** moves through the rows, **KNOB 2** changes the value. Rows
that do something (CLEAR BEAT, FACTORY RESET) ask for a second turn within two seconds, so
nothing happens by accident. **MIDI** and **SYSTEM** open a list of their own (turn KNOB 2; BACK
on top goes back). GLO again leaves.

| Row | What it does |
|---|---|
| CLEAR BEAT | Every step off (turn twice) |
| REC QUANTIZE | OFF (default): live recording keeps your timing (the step and its nudge). ON: every hit and note on the nearest 16th |
| SPEAKER | OFF (default): silent unless headphones or a cable are in the jack; or ON (the FM-1 cannot switch its speaker off on its own; USB audio always plays) |
| OUTPUT | NORMAL, or LOUD (6 dB hotter) |
| KEY VELOCITY | How hard every played note sounds: SOFT, MEDIUM, HARD. The FM-1's keys are plain switches and cannot tell how hard they are struck; the FM sounds get brighter with HARD |
| MIDI > | DRUM MIDI CH, SYNTH MIDI CH (the channels, or OFF), CLOCK OUT (send MIDI clock and start/stop), NOTES OUT (send what plays as MIDI notes) |
| SYSTEM > | ABOUT (the version, how full the memory is), PERF TEST (a 15-second load test that puts your project back), PERFORMANCE (how hard the FM-1 works), 2ND CORE (the second processor core, from the next power-on), USB AUDIO (BY KNOB, or always FULL) |
| FACTORY RESET | The factory sound and an empty beat (turn twice) |

The key lights are always on.

### Saving

AMEN-1 keeps **one project**: the beat, the sound, the tempo and the settings. It saves by itself
when the beat is stopped and nothing has been touched for four seconds (AUTOSAVED). SAVE saves at
once, and a cassette labelled with your instrument winds its tape across the screen. On a USER
preset, SAVE also stores the sound there (section 2).

![SAVE: a cassette labelled 808 rises, its reels turn, the tape winds over, and it drops away.](img/amen-save.gif "Saving")

![At rest: four dim circles in the knob colours drift and breathe in tempo, the instrument's name and BPM below.](img/amen-idle.gif "At rest")

**At rest:** after 30 seconds untouched, with nothing playing, the screen dims to four slow
circles in the knob colours that breathe once a bar at your tempo, under the instrument's name.
Any key, button or knob brings everything back (and does what it does).

> **AMEN-1 never saves while playing.** Saving pauses the sound for a moment, because the FM-1
> plays from the same memory it saves to. SAVE while playing says SAVES WHEN STOPPED and saves
> when you stop.

What you want to keep, record into Ableton (see USB audio below), or save the project to a file
on the [backup page](https://janschnurr.github.io/AMEN-1/backup/).

### Performance

GLO > SYSTEM > PERFORMANCE shows the audio load, its peak, dropouts and each engine's share of the
processor. GLO > SYSTEM > PERF TEST plays three patterns of its own (and holds all eight synth voices) for 15 seconds and shows the results,
then puts your project back. HOME or PLAY stops it early. When the FM-1 gets close to its limit,
it lightens the sound by itself instead of dropping out (GUARD lights up in amber). The graphics
always give way first: the screen draws fewer frames when the audio is busy.

---

## 8. MIDI and USB audio

Over USB the FM-1 is a MIDI device and a two-channel audio input at 44.1 kHz; there's no driver
to install.

- **USB audio** carries what the headphones hear, in stereo. Record it in Ableton or any audio
  app.
- **MIDI clock:** AMEN-1 follows an incoming MIDI clock by itself (start, stop, continue), and
  goes back to its own tempo half a second after the clock stops. With CLOCK OUT on, it sends
  clock and start/stop.
- **Notes in** (USB and the TRS MIDI IN jack): the drums on their channel (default 10: General
  MIDI drum notes, 36 kick, 38 snare, 39 clap, 42 closed hat, 46 open hat …), the synth on its
  channel (default 2). The synth plays the instrument that is chosen, chords included; on ACID,
  overlapping notes glide and velocity 100 or more plays an accent.
- **Notes out** (GLO > MIDI > NOTES OUT): the beat's steps and what you play on the keys go out on the
  same channels, so you can record them as MIDI in Ableton.

---

## 9. Troubleshooting

To put the FM-1 in update mode, hold OCT− and OCT+ together for five seconds. A countdown appears;
let go before it ends to cancel.

If a button or knob does the wrong thing, calibrate the FM-1: hold OCT− and OCT+ while you switch
it on, and the screen asks you to press each button and turn each knob in turn.

If AMEN-1 crashes, it shows a red CRASH screen and restarts by itself. If it crashes twice in a
row while starting, it starts in **SAFE MODE**: no sound, but USB works, so the web installer can
reach it. Reinstall AMEN-1, or put the stock firmware back from the same page. If even safe mode
fails, the FM-1 drops into the chip's own update mode; X0X's
[rescue script](https://github.com/charlesvestal/fm1-x0x/blob/main/tools/fm1_rescue.sh) (macOS) or
Felucca's [FM-1-transporter](https://github.com/kurogedelic/FM-1-transporter) can still reach it.
FIRST-FLASH.md walks through all of this.

---

## 10. Credits

AMEN-1 is free software under the GNU General Public License, version 3. If you share the
firmware, you must also share its source code.

- AMEN-1 is a fork of **X0X** by Charles Vestal.
- The platform (hardware layer, USB, update loader, installer and storage) comes from **Felucca**
  by Leo Kuroshita, Hügelton Instruments.
- The 909 comes from **9W9** by athousanddetails, based on **ER-99** by Matthew Cieplak; its hat
  and cymbal samples are ER-99's.
- The 808 comes from **8W8** by athousanddetails.
- The reverb is by **luchak**.
- The 303 comes from **schwung-303**, built on Open303 by Robin Schmidt (MIT license), with
  extensions based on jc303 and dm-Rat.
- The fonts are Barlow Semi Condensed and Terminus (SIL Open Font License).

M-VAVE and FM-1 are trademarks of their owners; TR-808, TR-909 and TB-303 are Roland trademarks.
AMEN-1 is not affiliated with M-VAVE, Roland, Teenage Engineering or Hügelton Instruments.
