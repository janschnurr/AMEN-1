#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Layout tour 2 for the host QA check (X0X_QA=1): playing, REC, voices, bars, mutes, held chords of every type, the arp.
# tests/run_tests.sh writes the script and fails on any text that touches another, is cut off, drawn over
# or sits on a busy ground (host/x0x_host.c, qa_check).
import sys
L = ["wait 400"]
def w(ms=250): L.append(f"wait {ms}")
L += ["tap PLAY"]; w(300)
for i in range(24):
    if i:
        L.append(f"inst {i}"); w(900)                # (straight there: SELECT + PRESETS, controls.x0x)
    if i < 5:
        L += ["tap REC"]; w(200)
        for p in ("HOME", "EDIT"):
            L.append(f"tap {p}"); w(400)
            for v in range(8):
                if p == "EDIT":
                    L += ["spin SELECT 1"]; w(100)
                L += ["tapkey b%d" % (v % 8)]; w(150)
        L += ["tap SEQ"]; w(400); L += ["spin K2 2"]; w(400)
        L += ["spin K3 1"]; w(300); L += ["spin K3 1"]; w(300); L += ["spin K3 -2"]; w(300)
        L += ["tap SEQ"]; w(400)                      # MUTE
        for b in (0, 2, 4): L += ["tapkey b%d" % b]; w(200)
        for b in (0, 2, 4): L += ["tapkey b%d" % b]; w(100)
        L += ["tap SEQ", "tap SEQ"]; w(300); L += ["spin K2 -2"]; w(300)
        L += ["tap REC", "tap HOME"]; w(400)
    else:
        L += ["tap ARP"]; w(400)
        for ch in range(1, 8):                       # every chord type, held
            L += ["spin K3 1"]; w(200)
            L += ["key w0 down", "key w2 down", "key w4 down"]; w(300)
            for p in ("HOME", "ENV", "LFO", "SEL", "ARP"):
                L.append(f"tap {p}"); w(350)
            L += ["key w0 up", "key w2 up", "key w4 up"]; w(200)
        L += ["spin K3 -10", "spin K1 2"]; w(300)
        L += ["key w1 down", "key w5 down"]; w(1200)
        L += ["tap HOME"]; w(800)
        L += ["key w1 up", "key w5 up"]; w(200)
        L += ["tap ARP"]; w(300); L += ["spin K1 -10", "tap HOME"]; w(400)
        L += ["tap REC"]; w(100)                     # the synth's notes, then its SEQ in 1, 2 and 4 bars
        for k in ("w0", "w4", "w9", "w2"): L += [f"key {k} down"]; w(260); L += [f"key {k} up"]; w(90)
        L += ["tap REC", "tap SEQ"]; w(600)
        for b in (1, 1, -2): L += [f"spin K2 {b}"]; w(500); L += ["spin K3 1"]; w(300)
        L += ["tapkey w0", "tap HOME"]; w(400)
        for o in range(4): L += ["tap OCT+"]; w(200)
        L += ["tapkey w9"]; w(300)
        for o in range(8): L += ["tap OCT-"]; w(200)
        L += ["tapkey w9"]; w(300)
        for o in range(4): L += ["tap OCT+"]; w(100)
L += ["tap PLAY"]; w(500)
open(sys.argv[1], "w").write("\n".join(L) + "\n")
