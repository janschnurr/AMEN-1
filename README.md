<p align="center">
  <img src="docs/img/amen-boot.gif" width="300" alt="The AMEN-1 start screen: a drum break runs into a sampler's display, is chopped into four slices, and each slice strikes a pad that spells AMEN.">
</p>

<h1 align="center">AMEN-1</h1>

<p align="center">
  <b>Drums and synths for drum &amp; bass, hip-hop and house, on the M-VAVE FM-1.</b><br>
  Custom firmware · free and open source (GPL-3.0) · installs from the browser, uninstalls the same way
</p>

<p align="center">
  <a href="https://janschnurr.github.io/AMEN-1/emu/"><b>Try it in the browser</b></a> ·
  <a href="https://janschnurr.github.io/AMEN-1/install/"><b>Install</b></a> ·
  <a href="docs/MANUAL.md"><b>Manual</b></a> ·
  <a href="CHANGELOG.md">Changelog</a>
</p>

---

AMEN-1 turns the FM-1 into a pocket box for starting ideas, then finishing them in Ableton. It is an
instrument, not a DAW: every button does what its label says, and there are no menus to dig through.

- **PRESETS** picks the instrument: the kits **808 · 909 · 707 · 606 · SP-12**, then every synth
  (SUB, REESE, RHODES, ORGAN, WARM, BELL … grouped BASS · KEYS · PAD · LEAD).
- **ALGORITHM** picks its preset, a finished sound to start from, or one of your own four
  (USER 1–4: SAVE keeps the sound there).
- **The four knobs** shape it. They are always pink, mint, lemon and pumpkin, and every value on
  screen is drawn in the colour of the knob that changes it.

| | |
|:---:|:---:|
| <img src="docs/img/amen-beat.gif" width="240" alt="A beat on the 808: the machine's panel plays along, then the step grid."> | <img src="docs/img/amen-synth.gif" width="240" alt="KEYS RHODES played: tines strike over the keys, the chord name appears."> |
| **Five drum machines**, synthesized and tunable, one beat of up to 4 bars with swing, mute and live record | **Four synths**: basses, keys, pads and leads, with note and chord names, key and scale, chords and arp |
| <img src="docs/img/amen-env.gif" width="240" alt="The envelope drawn as a hill in the knobs' colours, a light riding it."> | <img src="docs/img/amen-perform.gif" width="240" alt="The perform slot: white keys held, repeat and echo throw lighting up."> |
| **See what you shape**: the envelope is a hill, the LFO a wave, the arp its notes stepping | **Effects you play**: filter, color, delay, space, pump, and beat repeat or tape stop under your fingers |

Every sound and every effect has its own moving picture of what the knobs do to it, in a look
inspired by the OP-1: professional, playful, pink and lilac like the FM-1's case.

## Install and go back

1. Open the [web installer](https://janschnurr.github.io/AMEN-1/install/) in Chrome or Edge.
2. Connect the FM-1 with a USB data cable and press **Install**.
3. To go back to M-VAVE's firmware (V15 or V16), use **Back to the stock firmware** at the bottom of
   the same page, or M-VAVE's M-UPGRADE.

The first time, follow [docs/FIRST-FLASH.md](docs/FIRST-FLASH.md): the backup, the install and what
to do in an emergency, step by step. An FM-1 that crashes twice while starting comes up in **safe
mode** (no sound, USB on), where the installer can reach it again. The bootloader and the device's
own data are never written. Installing firmware is at your own risk.

## Documentation

| | |
|---|---|
| [Manual](docs/MANUAL.md) | Your first beat in a minute, then every button, knob and key ([web version](https://janschnurr.github.io/AMEN-1/manual/)) |
| [FIRST-FLASH.md](docs/FIRST-FLASH.md) | Backup, first install, the way back, emergencies |
| [CHANGELOG.md](CHANGELOG.md) | What changed in each version |
| [docs/DEV.md](docs/DEV.md) | Building, tests, the simulator, making a release |
| [SPEC.md](SPEC.md) | The full product description and design system |

## Building

On Linux or Windows with WSL; [docs/DEV.md](docs/DEV.md) has the setup.

```
./build.sh                 # the firmware: build/x0x.fwsc
tests/run_tests.sh         # every host test, including the whole app in the simulator
tools/make_gifs.py         # the manual's animations, recorded from the simulator
tools/release.sh 1.6.0     # a release: package, tests and the website in build/pages
```

## As it is

AMEN-1 is a personal project, shared as it is. There is no support, and requests, issues and pull
requests are not taken. You are welcome to fork it and change it yourself under the GPL-3.0.

## Licence and credits

AMEN-1 is free software under the GNU General Public License, version 3 only ([LICENSE](LICENSE)).
It is a fork of **X0X** by Charles Vestal, itself built on **Felucca** by Leo Kuroshita (Hügelton
Instruments). The synths play Felucca's ANALOG and WHEEL engines (MIT) and an FM engine on msfa
(Dexed's core by Google Inc. and Pascal Gauthier, Apache-2.0); the drums come from 8W8 and 9W9 by
athousanddetails and ER-99 by Matthew Cieplak, the 303 from schwung-303 and Open303. Everything
taken from other projects, and under which licence, is in [CREDITS.md](CREDITS.md) and
[LICENSING.md](LICENSING.md).

M-VAVE and FM-1 are trademarks of their owners. TR-808, TR-909, TR-707, TR-606 and TB-303 are
Roland trademarks, used only to describe what sounds are modelled on. OP-1 is a trademark of
Teenage Engineering, named only as a design inspiration: AMEN-1 contains no Teenage Engineering
code, graphics, data or sounds. AMEN-1 is not affiliated with or endorsed by M-VAVE, Roland,
Teenage Engineering or Hügelton Instruments. AMEN-1 ships no recorded break; the start screen draws
a break from its rhythm.
