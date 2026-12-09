# Credits

AMEN-1 is GPL-3.0-only. This file lists every project AMEN-1 builds on or takes code, data or
fonts from: who made it, its licence, and what exactly AMEN-1 uses. [LICENSING.md](LICENSING.md)
maps the same origins to files.

## Base

| Project | Author | Licence | What AMEN-1 uses |
|---|---|---|---|
| [X0X](https://github.com/charlesvestal/fm1-x0x) | Charles Vestal and contributors | GPL-3.0-only | The whole firmware AMEN-1 is forked from (at upstream commit `37dbb02`): app, sequencer, engines, simulator, browser emulator, tests, installer, backup and breaks pages, build and release tools |
| [Felucca](https://github.com/hugelton/Felucca) | Leo Kuroshita (@kurogedelic), Hügelton Instruments | GPL-3.0-only | Through X0X: the hardware layer, USB (MIDI, audio), update loader, flash storage, web installer, package tools |
| [Felucca-Engines](https://github.com/hugelton/Felucca-Engines) (commit 9a304aa) | Leo Kuroshita (@kurogedelic), Hügelton Instruments | MIT | AMEN-1's SYNTH engines ANALOG and WHEEL, their DSP helpers and table generator (`firmware/src/felucca/`, licence in `firmware/src/felucca/LICENSE`; WHEEL's state marked for the pool) |
| [Felucca](https://github.com/hugelton/Felucca) `voice.c` (commit a099e11) | Leo Kuroshita (@kurogedelic), Hügelton Instruments | GPL-3.0-only | The SYNTH part's voice handling, envelope and per-block modulation, cut down (`firmware/src/dsp/synth.c`) |
| msfa by Google Inc. and Pascal Gauthier, from [Dexed](https://github.com/asb2m10/dexed), as ported to integer C in [Felucca](https://github.com/hugelton/Felucca) `fm6_core.c` | Google Inc., Pascal Gauthier; port by Leo Kuroshita (@kurogedelic), Hügelton Instruments | Apache-2.0 | The SYNTH part's FM engine core (`firmware/src/felucca/fm6_core.c`, licence in `firmware/src/felucca/LICENSE-Apache-2.0-msfa.txt`; its bus marked for the pool) |
| [Felucca](https://github.com/hugelton/Felucca) `tools/gen_fm6_patches.py`, `tools/gen_tables.py` | Leo Kuroshita (@kurogedelic), Hügelton Instruments | GPL-3.0-only | The FM core's precomputed tables and the patches TINE EP (RHODES), GLASS BELL (BELL), ROUND BASS (FM), SOFT PAD (FM PAD), WOOD BARS (MARIMBA) and NYLON PICK (NYLON), in `tools/gen_amen_fm6.py`; WURLI and HOUSE PIANO are AMEN-1's own |

## Sound engines and DSP (through X0X)

| Project | Author | Licence | What |
|---|---|---|---|
| [9W9](https://github.com/athousanddetails/schwung-9W9) | athousanddetails | GPL-3.0 | The 909 engine and FX bus |
| [ER-99](https://github.com/matthewcieplak/er-99) | Matthew Cieplak | GPL-3.0 | 909 basis; the 909 hi-hat, ride and crash samples (`assets/909/`) |
| [8W8](https://github.com/athousanddetails/schwung-8W8) | athousanddetails | GPL-3.0 | The 808 engine (rim shot after sc808 by Yoshinosuke Horiuchi / Sam Aaron) |
| [schwung-303](https://github.com/charlesvestal/schwung-303) | Charles Vestal | GPL-3.0 | The 303 engine |
| Open303 | Robin Schmidt | MIT | The 303's core (inside schwung-303) |
| jc303 / dm-Rat | midilab / Dave Mollen | as part of schwung-303 (GPL-3.0) | Devilfish extensions and the RAT drive of the 303 |
| [schwung-tb3po](https://github.com/charlesvestal/schwung-tb3po) | Charles Vestal, after Phazerville Hemisphere Suite (djphazer and contributors) | GPL-3.0 | The TB-3PO line generator |
| [BB Gen / schwung-breakbeat](https://github.com/mestela/schwung-breakbeat) | mestela | GPL-3.0-only here, by the author's permission | The break generator |
| ROOM reverb | luchak (in X0X) | GPL-3.0-only (part of X0X) | The shared reverb |
| [Optimist](https://github.com/w0ts/optimist) | henri / hdavid | GPL-3.0-only | Speed-ups of the 303, 909 and 808 renders |

## Platform pieces (through X0X)

| Project | Author | Licence | What |
|---|---|---|---|
| [Melodee](https://github.com/keremimo/melodee) | keremimo | GPL-3.0 | How the second core is started and handed jobs |
| [Jangada](https://github.com/zednaked/jangada) | zednaked | credit (measurements, layout) | Second-core measurements and mailbox layout |
| [fm1-base](https://github.com/charlesvestal/fm1-base) | Charles Vestal; Laurens (@profikid) | MPL-2.0 | Screen reader firmware side, the flash-chip list (old and new FM-1 chips), update handshake tests |
| [felucca-bsp](https://github.com/hugelton/felucca-bsp) | Charles Vestal | MPL-2.0 | Update handshake tests |
| [FM-1-transporter](https://github.com/kurogedelic/FM-1-transporter) | Leo Kuroshita | — | The protocol and write policy of the rescue script (no code) |
| [jl-uboot-tool](https://github.com/kagaimiq/jl-uboot-tool) | kagaimiq | — | JieLi's flash loader, downloaded and hash-checked by the rescue script (not in this tree) |
| JieLi AC79 SDK | JieLi | Apache-2.0 | Three files read from your SDK checkout at build time (not in this tree) |
| [Groove OS](https://www.groove-os.com/) | Peter Gombos | credit only | The idea of a browser emulator (no code) |

## Fonts

| Font | Author | Licence |
|---|---|---|
| Barlow Semi Condensed | The Barlow Project Authors | SIL OFL 1.1 |
| Terminus | Dimitar Toshkov Zhekov | SIL OFL 1.1 |
| Fukiai icon font (web pages) | Hügelton Instruments | MIT |

## AMEN-1's own

The headphone jack's switch (PB5) and the backlight pin's second role (the key matrix's /OE) are
from the community's [fm1-dev wiki](https://github.com/fm1-dev/wiki) (docs/Pinout.md).

AMEN-1's performance effects in `firmware/src/dsp/amen_perf.c` (REPEAT, the filter throws, ECHO,
TAPE STOP) are AMEN-1's own code; the filter is the well-known topology-preserving state-variable
filter (V. Zavalishin, "The Art of VA Filter Design").

AMEN-1's effects in `firmware/src/dsp/amen_fx.c` (TAPE, WOBBLE, the HALL's predelay, SPRING, the
warm master) are AMEN-1's own code. The SPRING follows the published idea of a chain of stretched
allpass filters for a spring's chirp (J. Parker, "Efficient Dispersion Generation Structures for
Spring Reverb Emulation", EURASIP Journal on Advances in Signal Processing, 2011); no code was
taken from it.

The AMEN-1 name, start screen, monogram, palette and the restyled web pages are AMEN-1's own design.
The OP-1 by Teenage Engineering is a design inspiration only: no code, graphics, data or sounds of
it, or of any closed-source firmware, are in AMEN-1.
