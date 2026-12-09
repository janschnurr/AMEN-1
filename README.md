# AMEN-1 for the M-VAVE FM-1

AMEN-1 is custom firmware for the M-VAVE FM-1 (made for the pink/purple edition): a pocket box for
**liquid drum & bass, boom bap and house**. You start ideas on it and finish them in Ableton. It is
an instrument, not a DAW. Less is more: every button does what its label says, no menu diving.

- **PRESETS** picks the instrument (the kits 808, 909, 707, 606, SP-12, then the synths BASS, KEYS, PAD, LEAD), **ALGORITHM** its flavor, **SELECT** what the page holds (the voice, the FX slot, the settings row).
- **DRUM**: synthesized, tunable kits, one 16-step beat (swing, mute, live record, tap tempo);
  black keys are pads, white keys are steps.
- **SYNTH**: curated basses, keys, pads and leads over the running beat, with subtle piano help
  (note and chord names, key and scale like Push), chord mode and arpeggiator.
- One shared FX chain (filter, color, delay, space, pump) with a send per voice, a warm master.
- A look inspired by the OP-1, professional but playful, in pink and lilac, with four colour-coded
  knobs and an animated scene for every sound and effect.

The full plan is in [SPEC.md](SPEC.md), the manual in [docs/MANUAL.md](docs/MANUAL.md).

> **Status: 0.3.x (milestone M3).** Drums: five instruments (808, 909, 707, 606, SP-12) with their
> flavors. Synth: bass, keys, pads and leads on Felucca's ANALOG, FM and WHEEL engines, with key &
> scale, chords, chord names and an arpeggiator. The final effects (M4) follow; see
> [CHANGELOG.md](CHANGELOG.md).

## Try, install, go back

- **Try it in the browser** (no FM-1 needed): <https://janschnurr.github.io/AMEN-1/emu/>
- **Install** (Chrome or Edge, FM-1 connected by USB): <https://janschnurr.github.io/AMEN-1/install/>
- **Back to the official firmware**: the same page, "Back to the stock firmware" at the bottom
  (M-VAVE's V15 or V16), or M-VAVE's M-UPGRADE.
- Step by step, with a backup and what to do in an emergency: [docs/FIRST-FLASH.md](docs/FIRST-FLASH.md)

An FM-1 that crashes twice while starting comes up in **safe mode** (no sound, USB on), where the
installer can reach it again. The bootloader and the device's own data are never written.
Installing firmware is at your own risk.

## Building

See [docs/DEV.md](docs/DEV.md) (setup on Linux/WSL, build, tests, simulator, release). In short:

```
./build.sh                 # build/x0x.fwsc (development build)
tests/run_tests.sh         # all host tests, including the whole app in the simulator
tools/release.sh 1.3.0     # release package, tests and the GitHub Pages site in build/pages
```

## Licence and credits

AMEN-1 is free software under the GNU General Public License, version 3 only (`LICENSE`). It is a
fork of **X0X** by Charles Vestal, itself a fork of **Felucca** by Leo Kuroshita (Hügelton
Instruments). The SYNTH part plays Felucca's engines ANALOG and WHEEL (Felucca-Engines, MIT) and an FM
engine on msfa (Dexed's core by Google Inc. and Pascal Gauthier, Apache-2.0). Everything AMEN-1 takes from other projects, and under which licence, is listed in
[CREDITS.md](CREDITS.md) and [LICENSING.md](LICENSING.md).

M-VAVE and FM-1 are trademarks of their owners. TR-808, TR-909, TR-707, TR-606 and TB-303 are
Roland trademarks, used only to describe what sounds are modelled on. OP-1 is a trademark of
Teenage Engineering, named only as a design inspiration: AMEN-1 contains no Teenage Engineering
code, graphics, data or sounds. AMEN-1 is not affiliated with or endorsed by M-VAVE, Roland,
Teenage Engineering or Hügelton Instruments. AMEN-1 ships no recorded samples.
