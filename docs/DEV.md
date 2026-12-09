# Developing AMEN-1

How to build, test, run the simulator and make a release, so that it can be done without help.
X0X's own notes are in [BUILDING.md](../BUILDING.md); this page is the short, AMEN-1 version for
Linux or Windows with WSL (Ubuntu).

## What runs where

- The FM-1 has a JieLi AC79 (WL82) chip: two cores at 360 MHz, 1 MiB flash (Puya P25Q80
  `0x856014`, or UC25HQ80 `0xB36014` on units sold since autumn 2026), a 240×240 ST7789 screen,
  27 note keys, 14 buttons and 7 encoders. Audio runs at 44.1 kHz.
- The firmware is one C program (`firmware/src/x0x.c` includes everything). `firmware/hal/` and
  the update loader come from Felucca and are **not touched** by AMEN-1.
- What you see and touch is `firmware/src/app/amen_ui.c` (AMEN-1's own: controls, screens, LEDs;
  SPEC.md §5). Under it are X0X's engines (`firmware/src/dsp/`), sequencer (`firmware/src/seq/`),
  `engine.c` and the project and its saving (`project.c`). The start screen is `amen_boot.c`; the
  drum instruments and their flavors are tables in `amen_kits.h`.
- The same app code also runs on a computer: `host/x0x_host.c` (scripted simulator, for tests and
  screenshots) and `web/emu/` (the same compiled to WebAssembly, for the browser).
- Internal names (`x0x_*`, `build/x0x.fwsc`, `X0X_VERSION`) stay as in X0X so upstream fixes
  merge cleanly. Only what you see says AMEN-1.

## One-time setup

```bash
sudo apt install build-essential python3-venv git curl nodejs
```

```bash
tools/get_toolchain.sh
```

```bash
git clone --depth 1 --branch AC79NN_SDK_V1.2.1_2023-12-13 https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK.git ~/fw-AC79_AIoT_SDK
```

```bash
python3 -m venv ~/.venvs/amen1 && ~/.venvs/amen1/bin/pip install Pillow mido python-rtmidi
```

```bash
git clone --depth 1 https://github.com/emscripten-core/emsdk.git ~/emsdk && ~/emsdk/emsdk install latest && ~/emsdk/emsdk activate latest
```

The engine comparison tests need the original engines next to the repository, at the commits
pinned in `.github/workflows/release.yml`:

```bash
cd .. && bash -c 'for p in "schwung-9W9 10cbe5c1e1c9e65b0818bb34644ab1a13092082c" "schwung-8W8 94aa2716d4c2e5851fc7c5dbb4c17adfd133c997" "schwung-303 7680578cdecd91e512cfddb9c9eb07b287fb64f4" "schwung-tb3po f49d81d05d1e29ae37728a08e30f193892be3bc9"; do set -- $p; git init -q $1 && git -C $1 fetch -q --depth 1 https://github.com/charlesvestal/$1.git $2 && git -C $1 checkout -q --detach FETCH_HEAD; done'
```

Upstream (X0X) is a remote, so its fixes can be merged:

```bash
git fetch upstream && git merge upstream/main
```

## Everyday commands

Put the Python venv first on your PATH (`export PATH=~/.venvs/amen1/bin:$PATH`), then:

```bash
./build.sh
```

builds `build/x0x.fwsc` (a development build) and checks the image, RAM and pool sizes.
**RAM is nearly full** (about 97,200 of 98,304 bytes of `.data+.bss`): new features keep
their buffers in the pool or in flash.

```bash
tests/run_tests.sh
```

runs everything on the computer: maths, sequencer, each engine against its original, flash
storage, the update path (against `build/x0x.fwsc`) and the whole app in the simulator
(`tests/scenarios/*.x0x`, screenshots and audio in `build/scenarios/`).

```bash
sh host/build_host.sh && build/host/x0x_host tests/scenarios/amen_boot.x0x build/scenarios/amen_boot
```

runs one simulator script (`splash FILE.png` saves AMEN-1's start screen; the commands are listed
at the top of `host/x0x_host.c`).

With `X0X_PROFILE=1` in front, the simulator also prints what drawing a frame costs on the computer
(`ui frame avg … us, max … us`). Use it to compare screens with each other (a new scene should stay
within about three times a drum scene); the FM-1's own numbers come from PERF TEST on the device.

```bash
python3 tools/make_gifs.py            # or: python3 tools/make_gifs.py env fx
```

records the manual's and the website's animations (`docs/img/amen-*.gif`) from the simulator, so
they always show the current firmware. Each one is a short script in `tools/make_gifs.py`. Run it
after changing a screen, and look at the GIFs before committing them.

```bash
. ~/emsdk/emsdk_env.sh && sh web/emu/build.sh && cd build/emu && python3 -m http.server 8077
```

then open <http://localhost:8077/>: AMEN-1 in the browser.

## Releases

```bash
tools/release.sh 1.5.1
```

builds `build/amen1-1.3.1.fwsc`, runs all tests against it, builds the emulator and the site in
`build/pages`. To try the installer with your own build, serve that folder locally
(`cd build/pages && python3 -m http.server 8000`, open <http://localhost:8000/install/>; Web MIDI
needs localhost or https).

Publishing, after checking the release:

1. Add the version to `CHANGELOG.md` and commit.
2. `git tag amen1-1.0.1 && git push origin main amen1-1.0.1` (tags are `amen1-VERSION`: X0X's own `v1.0.1` and later are in the repo too; up to 1.0.0 AMEN-1 used `vVERSION`)
3. `tools/publish_pages.sh 0.0.1` pushes the site to the `gh-pages` branch
   (<https://janschnurr.github.io/AMEN-1/>; in the repository's settings, Pages must serve the
   `gh-pages` branch).
4. Keep the previous `.fwsc` at hand (GitHub release or `firmware/` on the site), so you can go back.

The package identity (`FM-1_9XXYYZZ`) and the update protocol are X0X's and must stay that way:
M-UPGRADE and the installers depend on them.
