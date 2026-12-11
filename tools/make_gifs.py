#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The manual's and the site's animations, recorded from the host build (build/host/x0x_host), so
they always show the current firmware.

  tools/make_gifs.py [NAME ...]        all, or only these; writes docs/img/amen-NAME.gif

Each animation is a short script for the host: commands, recorded stretches (a frame every 40 ms)
and knob turns spread over frames. Needs Pillow."""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image

SRC = Path(__file__).resolve().parents[1]
HOST = SRC / "build" / "host" / "x0x_host"
OUT = SRC / "docs" / "img"
FRAME = 40                                   # ms a frame

BEAT = ["wait 300",
        "tapkey b0", "tapkey w0", "tapkey w6", "tapkey w10",          # kick
        "tapkey b1", "tapkey w4", "tapkey w12",                       # snare
        "tapkey b3", "tapkey w2", "tapkey w8", "tapkey w14",          # closed hat
        "tapkey b0"]


def rec(ms):
    return ("rec", ms)


def knob(enc, total, frames):
    return ("knob", enc, total, frames)


def splash(ms):
    return ("splash", ms)


GIFS = {
    # the start screen: a break recorded, chopped, played into the pads
    "boot": [splash(1800 + 600)],
    # a beat: the kit's machine plays it, then the steps
    "beat": BEAT + ["tap PLAY", rec(1600), "tap SEQ", rec(500), "tapkey b4", rec(200), "tapkey w14", rec(160),
                    "tapkey w15", rec(1400)],
    # turning a voice's sound: its picture follows the knobs
    "edit": BEAT + ["tap PLAY", "tap EDIT", rec(400), knob("K2", 40, 22), rec(300), knob("K1", -24, 16), rec(300),
                    knob("K4", 30, 16), rec(500)],
    # SELECT on HOME: the tracks (DRUM, BASS, CHORDS, LEAD); PRESETS the instrument in each, a page turn each time
    # it rests; then ALGORITHM through the lead's presets to an empty USER place
    "presets": BEAT + ["tap PLAY", rec(300)] + sum(([f"turn {e} 1 1", rec(560)] for e in
                                                    ("PRESET", "PRESET", "SELECT", "PRESET", "SELECT", "PRESET", "SELECT")), [])
               + sum(([ "turn ALGO 1 1", rec(700)] for _ in range(3)), []),
    # BARS: the beat made two bars long (bar 2 a copy), BAR (KNOB 3) to bar 2, a snare fill there; it plays through both
    # the synth recorded into the beat: chords on RHODES, then its SEQ playing them back
    "synthrec": BEAT + ["inst 10", "wait 900", "tap ARP", "spin K3 1", "tap HOME", "tap REC", "tap PLAY",
                        "wait 150", "key w0 down", "wait 420", "key w0 up", "wait 60", "key w5 down", "wait 420",
                        "key w5 up", "wait 60", "key w3 down", "wait 200", "key w3 up", "wait 40", "key w4 down",
                        "wait 650", "key w4 up", "tap REC", "tap SEQ", rec(3900)],
    "bars": BEAT + ["tap SEQ", "tap PLAY", rec(900), knob("K2", 1, 6), rec(500), knob("K3", 1, 4), rec(400),
                    "tapkey b1", "tapkey w13", rec(150), "tapkey w14", rec(150), "tapkey w15", rec(2400)],
    # MIXER: the tracks' faders, the drums muted and back, the snare muted and back
    "mute": BEAT + ["tap PLAY", "tap SEQ", "tap SEQ", rec(700), "tapkey w0", rec(800), "tapkey w0", rec(400),
                    "tapkey b1", rec(800), "tapkey b1", rec(400)],
    # a synth played: KEYS, the scene answers every key
    "synth": ["wait 300", "inst 10", "wait 400",
              "key 5 down", "key 9 down", "key 12 down", rec(800), "key 5 up", "key 9 up", "key 12 up",
              "key 3 down", "key 7 down", "key 10 down", rec(800), "key 3 up", "key 7 up", "key 10 up",
              "key 0 down", "key 4 down", "key 7 down", "key 11 down", rec(1100), "key 0 up", "key 4 up", "key 7 up",
              "key 11 up", rec(500)],
    # ENV: the envelope as a hill, a light riding it, the knobs reshaping it
    "env": ["wait 300", "inst 15", "wait 400", "tap ENV", rec(300), "key 12 down", rec(900),
            knob("K1", -30, 14), "key 12 up", rec(1200), "key 14 down", rec(700), "key 14 up", rec(900)],
    # ARP: the held notes as steps, the playing one lit
    "arp": ["wait 300", "inst 10", "wait 400", "tap ARP", rec(200), knob("K1", 1, 4),
            "key 7 down", "key 11 down", "key 14 down", "key 19 down", rec(2200), "key 7 up", "key 11 up",
            "key 14 up", "key 19 up", rec(300)],
    # SEL: the ring of notes turning to the key
    "scale": ["wait 300", "inst 5", "wait 400", "tap SEL", rec(400), knob("K1", 5, 20), rec(400),
              knob("K2", 2, 10), rec(600)],
    # FX: the delay slot under a beat, the time and feedback turned
    "fx": BEAT + ["tap PLAY", "press FX", "wait 500", "release FX", "turn K1 3 1", rec(600), knob("K3", 30, 16), rec(400),
                  knob("K2", -3, 10), rec(900)],
    # PERFORM: a white key held repeats the beat
    "trackfx": BEAT + ["tap PLAY", "tap FX", rec(500), "turn K1 1 1", "turn K2 -64 40", rec(900), "turn K2 64 40",
                       "turn K1 2 1", "turn K2 45 40", "turn K3 30 40", rec(1000), "turn K2 -45 1", "turn K3 -30 1",
                       "turn K1 2 1", "turn K2 90 40", rec(1000), "turn K2 -90 1", "turn K1 1 1", "turn K2 50 40", "turn K3 80 40", rec(900)],
    "perform": BEAT + ["tap PLAY", "press FX", "wait 500", "release FX", "turn K1 8 1", rec(700), "key w1 down", rec(900), "key w1 up",
                       rec(300), "key w8 down", rec(800), "key w8 up", rec(200), "key w11 down", rec(800), "key w11 up",
                       rec(200), "key w13 down", rec(800), "key w13 up", rec(400)],
    # the site: a tour through the five drum machines, the beat playing on each
    "kits": BEAT + ["tap PLAY", rec(1300)] + sum(([f"inst {k}", rec(1300)] for k in (1, 2, 3, 4)), []),
    # the site: a tour through the synths, each played (bass, keys, pad, lead)
    "synths": ["wait 300"] + sum(([f"inst {n}", "wait 420"] + [f"key {k} down" for k in ks] + [rec(760)]
                                  + [f"key {k} up" for k in ks] + [rec(240)]
                                  for n, ks in ((6, (0,)), (8, (5,)), (10, (5, 9, 12)), (12, (3, 7, 10, 14)),
                                                (15, (0, 4, 7)), (17, (2, 5, 9)), (19, (12, 19)), (20, (14,)))), []),
    # STEP EDIT: stopped on CHORDS, REC; a chord put on step 1, then on step 9
    "stepedit": ["wait 300", "inst 10", "wait 400", "tap SEQ", "tap REC", rec(300), "tapkey w0", rec(200),
                 "tapkey w2", rec(200), "tapkey w4", rec(400), knob("K2", 7, 8), rec(300), knob("K1", 8, 10), rec(200),
                 "tapkey w3", rec(200), "tapkey w5", rec(200), "tapkey w7", rec(900)],
    # synth EDIT, the detail view: the real wave, each knob's own picture (REESE drive, RHODES detune,
    # WARM noise, ACID slide)
    "synthedit": ["wait 300", "inst 6", "wait 300", "tap EDIT", "key 5 down", rec(500), knob("K1", 70, 14), rec(300),
                  knob("K3", 60, 12), rec(400), "key 5 up",
                  "inst 10", "wait 300", "tap EDIT", "key 5 down", "key 9 down", rec(400), knob("K1", 60, 14), rec(600),
                  "key 5 up", "key 9 up",
                  "inst 15", "wait 300", "tap EDIT", "key 5 down", rec(400), knob("K3", 60, 12), rec(500), "key 5 up",
                  "inst 8", "wait 300", "tap EDIT", "key 5 down", rec(300), knob("K3", 80, 12), rec(500), "key 5 up", rec(300)],
    # SAVE winds a tape
    "save": BEAT + ["wait 300", "tap SAVE", rec(1100)],
    # the screen at rest
    "idle": ["wait 31000", rec(3600)],
}


def run(name, steps):
    work = Path(tempfile.mkdtemp(prefix="amen-gif-"))
    lines, n = [], 0

    def shot():
        nonlocal n
        lines.append(f"shot f{n:04d}.png")
        n += 1

    for s in steps:
        if isinstance(s, str):
            lines.append(s)
        elif s[0] == "rec":
            for _ in range(max(1, s[1] // FRAME)):
                lines.append(f"wait {FRAME}")
                shot()
        elif s[0] == "knob":
            _, enc, total, frames = s
            done = 0
            for i in range(frames):
                to = round(total * (i + 1) / frames)
                if to != done:
                    lines.append(f"spin {enc} {to - done}")
                    done = to
                lines.append(f"wait {FRAME}")
                shot()
        elif s[0] == "splash":
            for t in range(0, s[1], FRAME):
                lines.append(f"splash f{n:04d}.png {t}")
                n += 1
    (work / "s.x0x").write_text("\n".join(lines) + "\n")
    r = subprocess.run([str(HOST), str(work / "s.x0x"), str(work)], capture_output=True, text=True)
    if r.returncode:
        raise SystemExit(f"{name}: host failed:\n{r.stdout[-800:]}{r.stderr[-800:]}")
    frames = [Image.open(work / f"f{i:04d}.png").convert("RGB").crop((0, 0, 240, 240)) for i in range(n)]
    pal = [f.quantize(colors=128, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE) for f in frames]
    dur = [FRAME] * (len(pal) - 1) + [1200]
    out = OUT / f"amen-{name}.gif"
    pal[0].save(out, save_all=True, append_images=pal[1:], duration=dur, loop=0, optimize=True, disposal=1)
    shutil.rmtree(work)
    print(f"  {out.relative_to(SRC)}  {len(pal)} frames, {out.stat().st_size // 1024} KB")


def main(names):
    if not HOST.exists():
        raise SystemExit("no build/host/x0x_host: run sh host/build_host.sh")
    for name in names or GIFS:
        run(name, GIFS[name])


if __name__ == "__main__":
    main(sys.argv[1:])
