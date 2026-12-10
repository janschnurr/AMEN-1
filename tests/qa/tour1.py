#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Layout tour 1 for the host QA check (X0X_QA=1): every screen of every instrument, every preset, knobs at both ends.
# tests/run_tests.sh writes the script and fails on any text that touches another, is cut off, drawn over
# or sits on a busy ground (host/x0x_host.c, qa_check).
import sys
L = ["wait 400"]
def w(ms=250): L.append(f"wait {ms}")
def knobs():
    for k in ("K1", "K2", "K3", "K4"):
        L.append(f"spin {k} -300"); w(150)
        L.append(f"spin {k} 300"); w(150)
        L.append(f"spin {k} -150"); w(150)
def page(btn, extra=()):
    L.append(f"tap {btn}"); w(500)
    knobs()
    for e in extra: L.append(e); w(200)
NINST = 24
for i in range(NINST):
    if i:
        L.append(f"inst {i}"); w(900)                # (straight there: SELECT + PRESETS, controls.x0x)
    drum = i < 5
    L.append("tap HOME"); w(500)
    for a in range(9):                      # every preset of the instrument
        L.append("spin ALGO 1"); w(300)
    if drum:
        for v in range(8):                  # (on HOME a pad picks the voice; SELECT there is the track)
            L.append(f"tapkey b{v}"); w(120); knobs()
        page("EDIT"); page("SEQ"); page("SEQ")
        L += ["tap SEQ"]; w(300)
        page("HOME")
    else:
        for b in ("HOME", "ENV", "LFO", "ARP", "SEL"):
            page(b)
            L.append("tapkey w3"); w(100)
    L.append("tap FX"); w(500)
    if i in (0, 5):
        for s in range(7):
            knobs(); L.append("spin SELECT 1"); w(300)
        L.append("spin SELECT -10"); w(200)
    L.append("tap HOME"); w(500)
# transport states
L += ["tap PLAY"]; w(600); L += ["tap REC"]; w(600)
for i in range(6): L.append("tapkey b0"); w(130)
L += ["tap REC", "tap PLAY"]; w(400)
L += ["tap SAVE"]; w(1200)
L += ["tap GLO"]; w(500)
for r in range(16):
    L.append("spin SELECT 1"); w(400)
L += ["tap GLO"]; w(500)
open(sys.argv[1], "w").write("\n".join(L) + "\n")
