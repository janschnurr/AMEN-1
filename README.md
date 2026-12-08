# AMEN-1 for the M-VAVE FM-1

AMEN-1 is custom firmware for the M-VAVE FM-1 (made for the pink/purple edition): a pocket box for
**drum & bass and hip-hop**. You program drums, jam with basses and synths, and sample the results
into an SP-404 or Ableton. It is an instrument, not a DAW.

Planned (see [SPEC.md](SPEC.md)):

- **DRUM mode**: synthesized, tunable kits (808, 909, 707, 606, BOOM BAP, DNB, LOFI, your own breaks)
  with a 16-step sequencer: velocity, swing, tap tempo, live and step recording.
- **SYNTH mode**: curated bass, keys, pad and bell presets with scale lock, chord mode and arpeggiator.
- A 4-slot FX chain (filter, color, delay, space), PUMP and a master limiter.
- A look inspired by the OP-1, professional but playful, in a pink/purple palette, with four
  colour-coded knobs and an animated scene for every sound and effect.

> **Status: 0.0.x (milestone M0).** AMEN-1 is currently [X0X](https://github.com/charlesvestal/fm1-x0x)
> with a new name, its own start screen and its own install pages. Everything X0X does works the
> same. AMEN-1's own modes arrive milestone by milestone; see [CHANGELOG.md](CHANGELOG.md).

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
tools/release.sh 0.0.1     # release package, tests and the GitHub Pages site in build/pages
```

## Licence and credits

AMEN-1 is free software under the GNU General Public License, version 3 only (`LICENSE`). It is a
fork of **X0X** by Charles Vestal, itself a fork of **Felucca** by Leo Kuroshita (Hügelton
Instruments). Everything AMEN-1 takes from other projects, and under which licence, is listed in
[CREDITS.md](CREDITS.md) and [LICENSING.md](LICENSING.md).

M-VAVE and FM-1 are trademarks of their owners. TR-808, TR-909, TR-707, TR-606 and TB-303 are
Roland trademarks, used only to describe what sounds are modelled on. OP-1 is a trademark of
Teenage Engineering, named only as a design inspiration: AMEN-1 contains no Teenage Engineering
code, graphics, data or sounds. AMEN-1 is not affiliated with or endorsed by M-VAVE, Roland,
Teenage Engineering or Hügelton Instruments. AMEN-1 ships no recorded samples; breaks you load are
your own and keep their own copyright.
