# Changelog

Versions are `0.MILESTONE.PATCH` (0.2.3 = milestone M2). 1.0.0 follows M5.

## 1.9.0 – 2026-12-11

- **Each track has more effects now:** tap FX, then KNOB 1 picks FILTER, EQ, DUSTY, COMP or SENDS
  (the effects of old: FILTER with its RESO now on a knob, DELAY and REVERB are SENDS).
  - **EQ:** LOW, MID (with its FREQ) and HIGH. All the way left a band is gone (as a DJ isolator),
    right up to +12 dB.
  - **DUSTY:** BITS, RATE, WOBBLE and NOISE, a track sounding as if sampled from an old record.
  - **COMP:** one knob, the hits come through and the rest is held down: punch for the drums.
  - Each has its own picture.
- **The LFO can run in time:** RATE turned left past its slowest goes to 8 BAR … 1/32, with the beat.
- SPACE is called **REVERB** now, everywhere (the global effect, the send, PERFORM key 11).
- Old projects open as they were: the new effects start flat and off.

## 1.8.4 – 2026-12-11

- **Fixed: PERFORM's REPEAT and TAPE STOP stopped working when the keys were hit fast.** A key pressed
  while the delay's memory was still being cleared from the last one was lost, and the effect waited for
  it forever (the filters and ECHO went on, they need no memory). Now it is lent again at once.
- **PUMP no longer ducks the kick itself.** It used to press down the whole mix, the kick too: turned up,
  the kick nearly vanished. Now the kick ducks the synth tracks (bass, chords, lead) and their sends; the
  drums stay as they are.
- **Eight more PERFORM effects, on white keys 9–16:** GATE (the mix cut in 16ths), CRUSH (bits and rate),
  REVERB (everything into the reverb, it rings out), DRUMS (only the drums), DROP (no drums), REVERSE (the
  last beat backwards), VINYL (an old record, crackling) and RISE (noise building over a bar). Each has
  its own picture.
- **The four tracks wear the four knobs' colours:** DRUM pink, BASS mint, CHORDS lemon, LEAD pumpkin, in
  the top line, its little meters, the PRESETS row and the synth SEQ, as on the MIXER.

## 1.8.3 – 2026-12-11

- **Synth EDIT is a detail view** of its own, no longer the play page again. The track's own waveform
  runs across the screen (the drums left out; a short sound's last wave stays, paler). Each knob draws
  what it does over it: DETUNE doubles the wave and the copies drift apart, DRIVE brings in clip lines,
  CUTOFF the filter curve, NOISE grit, WAVE the ideal shape, MIX the second oscillator, the envelope
  knobs a hull, RATE and DEPTH the LFO's sine, VIBRATO a sway, the organ's SUB, BODY and TOP its partials,
  ACID's ACCENT spikes and SLIDE a gliding line. Name, track, preset and the notes held on top.

## 1.8.2 – 2026-12-11

- **The header names the instrument alone** after switching: "606", not "606 CLASSIC". The preset's name
  joins it once you turn ALGORITHM, or when a preset other than the first is loaded. Same for the synths.

## 1.8.1 – 2026-12-11

- **The drum machines look like the originals.** HOME draws each kit's machine with the original's layout:
  the 808 with its columns of knobs, labels and the red, orange, yellow and white keys; the 909 with its
  sections, red tempo display and cream keys; the 707 with cartridge, LCD (the beat as a grid) and
  faders; the 606 with its six pots, the instrument selector pointing at the selected voice and the black
  key strip; the SP-12 with its panels, eight faders over eight pads and the LCD showing the tempo. No
  logos. The selected voice is pink, hits light up, the keys run with the playhead.
- Synth track SEQ: the help line now says what the keys do (they play; step edit when stopped in REC).

## 1.8.0 – 2026-12-10

- **Fixed: the FM-1 froze on the MIXER while synth tracks played.** The mixer drew a synth track's meter
  from its raw level instead of 0–1, a bar millions of pixels tall; drawing it took seconds per frame
  and everything hung. Now the meter is right, and no box is ever drawn larger than the screen.
- **Recording keeps your timing.** Live recording (drums and synth) no longer snaps to the 16ths: each hit
  goes on its nearest step with that step's nudge set to how early or late you played it. GLO > **REC
  QUANTIZE** ON brings back the tight grid.
- **SELECT is always the track** (DRUM · BASS · CHORDS · LEAD), on every page, and the page stays (on the
  drums ENV, LFO and ARP go to HOME). The drum voice is picked with its black key.
- **Global FX on KNOB 1:** hold FX, then KNOB 1 (EFFECT) scrolls through FILTER, COLOR, DELAY, SPACE, PUMP
  and PERFORM; KNOBS 2–4 turn three settings at a time. COLOR, DELAY and SPACE have two stops each
  (COLOR+ and so on for the fourth setting), so nothing was dropped.
- **GLO on the knobs:** KNOB 1 the row, KNOB 2 its value.
- **Step edit, not blind any more:** the step is chosen on KNOB 1 only; the screen names its notes and
  their keys light up, so a note is found to take it off. KNOB 3 is the step's velocity, KNOB 4 its nudge.
  On the synth track's SEQ the keys now play the track (they no longer choose steps).

## 1.7.0 – 2026-12-10

- **Three synth layers: bass, chords and lead over the drums.** The beat now holds three lines of synth
  notes: **BASS** (the BASS synths), **CHORDS** (KEYS and PAD) and **LEAD**, each a track of its own
  you play and record into. Each layer keeps its own synth, preset and knobs, and the others go
  on playing, so switching to RHODES no longer turns your recorded bass into a piano.
- **Tracks on SELECT:** on HOME, SELECT picks the track, **DRUM · BASS · CHORDS · LEAD**, at once and
  each as you left it. PRESETS then picks the instrument in that track, ALGORITHM its preset, as before.
  On HOME a drum voice is picked with its pad; on EDIT and SEQ SELECT still picks it.
- **Velocity and nudge per step:** on SEQ, hold a white key and turn KNOB 1 for the step's velocity and
  KNOB 2 to nudge it up to 7/16 of a step early or late. Drums and synth notes alike, drawn as tall as
  they are loud and moved as far as they are nudged. A tap still turns a step on or off.
- **Step edit for the synth:** on the synth track's SEQ, tap a white key to choose its step; stopped, REC
  edits it: each key you press adds its note, again takes it off. KNOB 1 moves to another step, KNOB 2
  sets the length (of the step's notes too, so a chord rings over several steps). A chord on step 13
  without playing in time. Notes only go off in step edit; a tap on SEQ never clears.
- **Six notes a step** (was four), for 9th and 11th chords.
- **BAR on KNOB 3** in SEQ pages the bars of a longer beat. **OCT− / OCT+ are only the octave** (synth);
  on the drums they do nothing.
- **Every track its own mix:** BASS, CHORDS and LEAD are now separate channels, like DRUM. **Tap FX** for
  the track's own effects: FILTER, DRIVE, and how much goes into the DELAY and the SPACE. **Hold FX** for
  the global effects (FILTER, COLOR, DELAY, SPACE, PUMP, PERFORM; SELECT picks). The SEND knobs are gone.
- **MIXER:** SEQ again opens it: KNOB 1–4 are the four tracks' volumes, white keys 1–4 mute them, black
  keys mute drum voices. SEQ no longer jumps to the drums: the track is chosen with SELECT on HOME.
- **TEMPO lives on SEQ** (KNOB 4; tap tempo on HOME stays). The drums' HOME knobs are now LEVEL, PAN,
  TUNE, DECAY.
- **ENV, LFO and ARP stay on your track:** on DRUM they say they are for synths instead of jumping to one.
  SEL (key and scale) works from every track. On ACID, ENV now has the 303's ENV MOD, DECAY, ACCENT and
  SLIDE; LFO and ARP say they do not work there.
- **Key and scale off by default:** SEL's MODE now has OFF (every key free, no scale lights), then HINT
  and LOCK. Older projects on HINT start with OFF.
- **PRESETS and ALGORITHM change at once,** with every click.
- **PERFORM says PLAY FIRST** when the beat is stopped (its effects work on what plays).
- **GLO tidied up:** seven rows (CLEAR BEAT, SPEAKER, OUTPUT, KEY VELOCITY, MIDI, SYSTEM, FACTORY
  RESET). MIDI and SYSTEM open their own lists. KEY LIGHTS and WARM MASTER are no longer settings:
  always on.
- **Three little layer meters** left of the tempo: each rises with its layer's sound; the one you
  play is lilac, a layer with notes gray.
- **SEQ in SYNTH** shows the other layers' notes as faint outlines behind the layer you are on.
- **Eight synth voices** (was six), shared by the three layers: a bass and a lead keep one each, a
  chord gets the rest. Silent layers cost nothing.
- **PERF TEST now holds all eight synth voices** (on FM, the dearest engine) on top of its beats, so it
  shows the real worst case.
- Each synth scene follows its own layer's sound, not the others'.
- **Knobs and meters follow the sound closely:** levels and drum hits fall by the clock, so they die
  away with the sound at any frame rate, and the pictures follow a turned knob within ~30 ms.
- Older projects load as they were: their synth and its notes become that synth's layer; the other
  layers start empty with their first synth.
- **The speaker is off by default** (GLO > SPEAKER: OFF / ON); headphones and cables in the jack always
  play. Every project starts with it off once, also older ones.

## 1.6.2 – 2026-12-10

- **Instruments switch at once:** PRESETS changes the sound 0.1 s after the knob rests (was 0.3 s), and
  the wave that opens the new instrument takes 0.16 s instead of 0.42 s, starting a third open. The
  name is in the header, so the wave no longer carries it.
- **The pictures show what you hear:** what looks like sound (a vibrating wave, a string, the 808's
  cone) only moves while it sounds; calm motion (the FM orbit, the organ's rotor, a vibrato line) may
  keep going. Turning a knob shows its effect without playing.
- **Time knobs as echoes:** DECAY, RELEASE and GLIDE are soft see-through rings or lines, more of them
  the longer it lasts: round the 808, as ripples under ACID, behind the FM planet, under PLUCK, FM PAD,
  out of NYLON's sound hole, in MARIMBA's tubes.
- **Knobs that match the sound:** REESE DETUNE at 0 is one wave; WARM and AIR show CUTOFF as hazy
  (dark) to crisp (bright) instead of size; BELL BRIGHT makes the mallet spark; FM FEEDBK roughens the
  moons; ACID ENV MOD sizes its ring. Pads and strings no longer go blank when nothing plays.
- **Drum EDIT in the knob colours:** TUNE is the drum's size (bigger = lower), DECAY its echoes, TONE
  hazy or crisp, DRIVE a frayed edge, SNAPPY the snare's wires, ATTACK the clap's spikes.

## 1.6.1 – 2026-12-10

- **New knob colours, made to match printed knob caps:** KNOB 1 soft pink, KNOB 2 mint, KNOB 3 lemon,
  KNOB 4 pumpkin. Four tones that stay easy to tell apart and go with the pink/lilac case. Every value
  on the screen still takes its knob's colour; warnings are pumpkin too.

## 1.6.0 – 2026-12-10

- **Record the synth into the beat:** in SYNTH, REC and PLAY record the keys you play (chords too, up
  to four notes a step) on the nearest 16th, each note as long as you held it. The beat plays them
  back on the chosen synth instrument as if the keys were pressed again: through the arp when it is
  on, on the 303 for ACID. Saved with the beat, it follows BARS, CLEAR BEAT clears it.
- **SEQ in SYNTH** shows the recorded notes as a roll; a white key clears a step, OCT−/OCT+ page the
  bars; SEQ again goes to the drums.
- No extra RAM: the notes live in a pattern place AMEN-1 never played.

## 1.5.2 – not released on its own (in 1.6.0)

Quality pass after the first test on the FM-1.

- **Knobs show at once:** a turn (or a key, a button) draws the next frame right away instead of
  waiting for the frame rate's turn, which under load was up to 66 ms. The scenes follow the knobs
  about twice as fast.
- **Live record lands where you play:** the key scan's own time of each press is used, so a hit the
  screen kept waiting no longer slips onto the next step. A tap quicker than a frame is no longer
  lost, and the pads are read between the parts of a frame too, so they sound sooner. REC says what
  it needs (PLAY first, or a kit's pads).
- **No more overlapping text:** ENV's level and its hint, the keys' name over their tines, SCALE's
  lowest note under the key, DELAY's L/R under the first echo, a drum voice's rings under its name,
  CLOSED HAT running off the screen, and long values in the knob strip (USB AUDIO now reads BY KNOB).
- The simulator checks every screen for this now: two tours through all instruments and pages fail
  the tests if any text touches another, is cut off or drawn over.

## 1.5.1 – 2026-12-09

- **Every instrument change has an entrance:** the new instrument opens from a line, and the line is
  its sound (a kit's hits, a bass's swell, keys dying away, a pad's slow waves, a lead's saw), in the
  pink and lilac of the first two knobs. Before, kit to kit and synth to synth just cut over.

## 1.5.0

- **Longer beats:** SEQ's new **BARS** knob makes the beat 1, 2 or 4 bars long (16, 32, 64 steps).
  A new bar starts as a copy, so variations and fills are a few steps changed. **OCT− / OCT+** page
  the white keys through the bars; a strip over the SEQ grid shows the bar on the keys (pink) and the
  one playing (mint). Fewer bars keep the others: more again, and they come back. Older projects load
  as one bar.

## 1.4.0

- **Every sound is its own instrument.** PRESETS now turns through all 24 instruments in one row:
  the five kits, then every synth (SUB, REESE, 808 BASS, ACID, FM, RHODES, WURLI … NYLON). The top
  line's tab shows the group (DRUM, BASS, KEYS, PAD, LEAD).
- **Presets per instrument.** ALGORITHM turns through the instrument's factory presets (the kits'
  flavors as before; three per synth, for example RHODES CLASSIC, SOFT, DIRTY) and then **USER 1–4**.
- **Your own presets:** turn onto a USER place, shape the sound, press SAVE: it is kept there (and
  survives a new project or FACTORY RESET). Factory presets never change.
- **Boom bap drums retuned:** the 808 BOOM BAP kick shorter and rounder, the hats quieter and
  dusted; the SP-12's BOOM BAP and DUSTY on a new drive type, **SP12** (a 12-bit converter at
  26 kHz with a soft clip, as the late-80s samplers had), instead of the coarse CRUSH that cut the
  hats short. SP12 is a DIST choice on every voice of both drum engines.
- Older projects load as they were (the synth they had, its first preset).

## 1.3.1 – unreleased

- **New start animation:** an old sampler records a drum break, chops it into four slices and plays
  them; each slice strikes a pad and leaves a letter of AMEN, and the steps light the break's
  rhythm. Drawn from the rhythm, no recording.
- **SAVE winds a tape:** a cassette with your instrument on its label rises, winds, and drops away.
- **At rest:** after 30 s untouched and silent, the screen dims to four breathing circles at your
  tempo; any touch wakes it.
- **A new website and manual:** animations of every part of AMEN-1 (recorded from the simulator),
  "Your first beat in a minute", a contents bar that follows you on wide screens, in AMEN-1's
  colours. The README shows it too.
- Audit: the simulator page and README describe the controls without a mode (arrow keys turn
  PRESETS and ALGORITHM); manual screenshots renewed; X0X's unused sample upload removed (512 B of
  RAM back).

## 1.3.0 – unreleased

- **No more mode switch.** PRESETS turns through all nine instruments in one row: the kits 808,
  909, 707, 606, SP-12, then the synths BASS, KEYS, PAD, LEAD. The instrument changes when the knob
  rests, so turning past the kits leaves your beat's kit alone. **SELECT** now picks what the page
  holds: the drum voice (without playing it), the FX slot, the settings row.
- **ENV, LFO, ARP and SEL come alive:** the envelope as a hill with a light riding it as you play,
  the LFO's wave and what it moves, the arp's notes stepping, the note ring turning to the key.
- **Page turns:** a new page is uncovered behind a lit edge instead of a hard cut.
- **Less on the screen:** the hint line at the bottom shows for three seconds after a page opens;
  "TAP HOME: TEMPO" is gone (tap tempo still works).
- **Smaller firmware:** the unused break loops are out (110 KB less).

## 1.2.0 – unreleased

- **Three new sounds** from Felucca's FM patches: **FM PAD** (a soft, slowly moving pad) under PAD,
  **MARIMBA** (wooden bars) and **NYLON** (a nylon-string guitar, picked) under LEAD. Each has its own
  picture: ribbons of light, a row of bars with resonator tubes, a guitar's sound hole with its strings.
- **One look everywhere:** DRUM home always shows the machine's panel (MACHINE), MUTE the LED meters,
  SYNTH the sound's own picture. The GLO setting HOME VIEW and the other pictures are gone.

## 1.1.0 – unreleased

- **Effects per track:** a new first FX slot, TRACK. The drums and the synth each get their own
  drive, DJ filter with resonance, and level; the knobs work on the track of the mode you are in.
  The delay and the space hear each track as it is filtered.
- Older projects open with the track filters off.

## 1.0.2 – unreleased

- **SPEAKER** (GLO): OFF keeps the FM-1 silent unless headphones or a cable are in the jack, so it
  can't blare out by accident. The speaker amplifier itself has no known switch, so this listens to
  the jack's plug switch instead (as the community documented it). USB audio always plays.
- **BRIGHTNESS from 1.0.1 removed again:** the backlight's pin also enables the key matrix, so
  dimming it would have made keys and knobs miss. Please don't use 1.0.1.

## 1.0.1 – withdrawn

- BRIGHTNESS (GLO). Withdrawn in 1.0.2: dimming would disturb the keys.

## 1.0.0 (M5, polish and Ableton) – unreleased

- **PERFORM**, a sixth FX slot: hold the white keys 1–8 for REPEAT 1/4, 1/8, 1/16, 1/32 (go from a
  longer to a shorter one for a stutter that speeds up), a LOW or HIGH filter throw over a bar, an
  ECHO throw that rings out when you let go, and a TAPE STOP. The keys light up as pads. No clicks
  going in, at the loop's seams or coming out (checked in the tests).
- **MIDI notes:** the SYNTH channel now plays every synth flavor from Ableton (before only ACID),
  chords included. **NOTES OUT** (GLO) sends what you play on the keys and the beat's steps, so you
  can record them as MIDI.
- **HOME VIEW** (GLO): choose the picture on DRUM home: STAGE, KIT, ORBIT, BAUHAUS or MACHINE.
- The release workflow builds AMEN-1's packages (amen1-VERSION.fwsc).
- Still to be confirmed on the device: everything since 0.0.1 (the combined device test).

## 0.4.0 (M4, effects) – unreleased

- **New effects:** TAPE as a COLOR type (warm, rounded drive, the top end softens as you push it),
  WOBBLE (wow and flutter like a worn tape), a HALL and a SPRING reverb next to the ROOM.
- **Filter TYPE:** besides the one-knob DJ filter, a plain low-pass, band-pass or high-pass with
  CUTOFF and RESO.
- **DELAY PING:** throws the echoes left and right.
- **WARM MASTER** (GLO, on by default): gentle saturation and a soft top on the whole mix.
- **Every FX slot has its own moving picture:** the filter's curve with your sound through it, the
  wave through the drive's character (tape reels for TAPE), echoes pulsing in the delay's rhythm, a
  room, a hall or a spring with your hits rippling through, and the kick's pump over time. Each
  knob's part is drawn in its colour and lights up while you turn it.
- Older projects open unchanged: the new knobs start at DJ, ROOM and no wobble. The delay LEVEL moved off the FX page (the SEND knobs set how much reaches it).

## 0.3.1 (M3, synth pictures) – unreleased

- **Every synth sound has its own moving picture** on the play page, like the OP-1's: the RHODES
  opened up with a tine over each key, WURLI's reeds, the HOUSE PNO's strings and hammers, the
  BELL's tubes, the ORGAN's drawbars, valve and Leslie, the REESE's two drifting saws, the 808's
  woofer, SUB's sphere, ACID's squelching drop, FM's planet and moons, WARM's clouds, AIR's wind,
  STRINGS' standing waves, the PLUCK's strings and the SOFT LEAD's comet.
- **You see what a knob does:** the parts a knob changes are drawn in its colour; while you turn
  it they light up and the rest steps back.
- **Keys coupled one to one:** on RHODES, WURLI and HOUSE PNO each key strikes its own tine, reed
  or string; on BELL each note name rings its own tube.
- **Smooth at any frame rate:** the screen draws fewer frames when the audio is busy, and the
  pictures now move by the clock, glide, fade and blur instead of jumping, so they look the same
  at 15 or 60 frames a second.
- **Fixed:** the FM bass could not be picked (BASS stopped at ACID).
- Drawing circles is quicker (same picture), which helps the drum pictures too.

## 0.3.0 (M3, synth) – unreleased

- **SYNTH plays its own synth now:** six voices on the FM-1's second core, every key its own
  note. PRESETS picks the instrument, ALGORITHM the flavor:
  BASS: SUB, REESE, 808 BASS, ACID (the 303), FM ·
  KEYS: RHODES, WURLI, ORGAN, HOUSE ORG, HOUSE PNO ·
  PAD: WARM, AIR, STRINGS ·
  LEAD: BELL, PLUCK, SOFT LEAD.
- **Three engines:** ANALOG (bass, pads, leads), FM (Rhodes, Wurli, piano, bell, FM bass) and
  WHEEL (the organs), from Felucca. ACID stays the 303.
- **The knobs:** on the play page the flavor's four macros (e.g. REESE: DETUNE, CUTOFF, RESO,
  GLIDE). EDIT has four more and SEND, ENV the envelope, LFO the wobble and POLY/MONO. Basses
  play mono and glide.
- **Key & scale (SEL):** KEY, SCALE (seven: MINOR, MAJOR, DORIAN, PHRYGIAN, LYDIAN, MIXOLYD,
  HARM MIN) and MODE. HINT lights the scale on the keys, the key's own notes bright. LOCK plays
  only the lit keys.
- **Chords (ARP > CHORD):** one key plays the chord on that scale tone: TRIAD, 7TH, 9TH, 11TH.
  In D# minor with 9TH: D# gives D#m9, B Bmaj9, F# F#maj9; with 11TH A# gives A#m11.
- **Chord names:** the screen names the note or chord you play in Ableton's spelling (D#m9,
  A#m11), also when you hold the notes yourself.
- **Arpeggiator (ARP):** UP, DOWN, UP/DN, RANDOM at 1/4 to 1/32 (also triplets), on the beat
  while the drums play; HOLD keeps it going.
- **KEY VELOCITY in GLO:** SOFT, MEDIUM, HARD. The FM-1's keys can't feel how hard you strike
  them, so this sets it for every note (the FM sounds get brighter with HARD).
- The synth's instrument, flavor, knobs, key & scale, chord and arp settings are saved.
- The sounds are first versions, set by reading the engines. Tuning by ear follows from your
  feedback. Pictures per sound follow once everything works.

## 0.2.0 (M2, drums) – unreleased

- **Five drum instruments:** 808, 909, 707, 606 and SP-12. Turn PRESETS to pick one.
- **Flavors:** ALGORITHM turns through each instrument's ready sounds: 808 CLASSIC, BOOM BAP, DNB,
  HOUSE, LOFI · 909 CLASSIC, HOUSE, DNB, GARAGE · 707 CLASSIC, HOUSE · 606 CLASSIC, LOFI ·
  SP-12 BOOM BAP, DUSTY, LOFI. A flavor keeps your pans and sends.
- Instrument and flavor are saved with the project.
- **A stage per instrument** on the home view: speaker cones (808), running lights and LED
  meters (909), a dot-matrix display (707), balls on a wire (606), a turning record with dust
  (SP-12). Every one shows each voice's level, pan and hits.
- **Live record lands on the nearest 16th:** a hit a little early counts for the next step, and
  it doesn't play twice.
- **No more accents:** a white key turns a step on or off. The ACCENT knob is gone.
- The sounds are first versions, tuned by reading the machines. Tuning by ear follows from your
  A/B feedback.

## 0.1.0 (M1, design and controls) – unreleased

- **New controls, all on the labels** (SPEC.md §5): SELECT picks DRUM or SYNTH, PRESETS the
  instrument, ALGORITHM the flavor. HOME goes home (tap it there for tap tempo), EDIT is the sound,
  SEQ the steps and again MUTE, FX the effects and again the next slot, GLO the settings.
  ENV, LFO, ARP and SEL open the synth's pages (their engines arrive in M3).
- **One beat per project**, 16 steps: black keys are pads, white keys steps. A tap turns a step
  on or off. REC + PLAY records the pads.
- **Change the kit and keep the groove:** the beat moves from the 808 to the 909 voice by voice.
- **New screens:** the voices standing over their keys (stem = level, lean = pan, a hit makes
  them jump), a large voice picture on EDIT (rings = decay), the beat as a grid, mute chips, the
  synth's wave with a little keyboard, a picture per effect, the settings as a list.
- **Four knobs, four colours** everywhere: pink, lilac, mint, peach. One palette (pink/lilac).
- **Animated start screen** and a quick colour wipe when you change mode (under 250 ms).
- **The screen gives way to the sound:** fewer frames when the audio is busy, never the other way.
- Note names in Ableton's format (A#, C3 = MIDI 60).
- **Removed** (less is more): the second 303, TB-3PO, song mode, the break player and its upload
  page, pattern banks, probability, p-locks, knob motion recording, undo, help cards, MIDI CC,
  extra colour themes. Projects saved by X0X still load (their pattern 1 plays).
- New manual, in English, with the controls per mode.

## 0.0.1 (M0, foundation) – unreleased

- AMEN-1 is born: a fork of X0X (upstream commit `37dbb02`), playing exactly like X0X.
- New name everywhere you see it: start screen, crash and safe-mode screens, the ABOUT entry,
  the screen reader, the web pages.
- Own start screen: a pink disc and a lavender bar (the monogram), the AMEN-1 word mark and the four
  knob colours (pink, lavender, mint, peach).
- Own website: landing page, installer, browser emulator (a pink/purple FM-1), backup and breaks
  pages, in AMEN-1's palette.
- One command builds a release: `tools/release.sh 0.0.1` makes `amen1-0.0.1.fwsc`, runs all tests
  and builds the site.
- The package identity, the update mechanism and the way back to M-VAVE's firmware are X0X's,
  unchanged. A project saved in X0X carries over.
