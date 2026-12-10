#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Make the AMEN-1 site for GitHub Pages (https://janschnurr.github.io/AMEN-1/), after X0X's:

  index.html                  what AMEN-1 is, and the ways in: try, install, manual, source
  emu/                        AMEN-1 in the browser (web/emu: build/emu, from web/emu/build.sh), with the screen reader
                              (words.js, words/ below, and fm1-reader's voice in emu/reader/)
  install/index.html          the web installer (web/x0x_installer.html, with fm1pkg.js, fm1ota.js
                              and the package's metadata inlined; Chrome or Edge, Web MIDI)
  backup/index.html           the project to a file and back (web/backup/index.html; Chrome or Edge, Web MIDI)
  manual/index.html, img/     the manual (tools/manual_html.py, from docs/MANUAL.md)
  firmware/x0x-VERSION.fwsc   the package the installer writes; also the download

  tools/make_pages.py build/x0x-0.1-beta.fwsc 0.1-beta OUT_DIR

The package must be a release build (./build.sh --release X.Y-beta): its identity, FM-1_9XXYYZZ (FM-1_9XY up to 0.9), is
what the installer checks the download against and what the FM-1 reports after the install."""
import html
import json
import re
import shutil
import subprocess
import sys
from pathlib import Path

SRC = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(SRC / "web"))
from make_site import product_of, strip_module  # noqa: E402  (Felucca's: the package format)

REPO = "https://github.com/janschnurr/AMEN-1"

LANDING = """<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>AMEN-1 for the FM-1</title>
<meta name="description" content="AMEN-1 is custom firmware for the M-VAVE FM-1: five drum machines, four synths and a performance FX chain for drum & bass, hip-hop and house.">
<link rel="preconnect" href="https://fonts.googleapis.com">
<link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>
<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Barlow:wght@400;600&family=Barlow+Semi+Condensed:wght@600;700&display=swap">
<style>
/* AMEN-1 palette (SPEC.md 7.1): aubergine, magenta, lavender, mint, peach */
:root { --ground: #f7f0f9; --ink: #2a1430; --muted: #75597f; --rule: #e6d8ec; --accent: #c4157a; --card: #fff;
        --bezel: #1a0e20; --pink: #ff4fa8; --lav: #b99cff; --mint: #58e8be; --peach: #ffaa78;
  --k1: #ff96c8; --k2: #58e8be; --k3: #fae45a; --k4: #ff8c28; color-scheme: light; }
@media (prefers-color-scheme: dark) {
  :root:not([data-theme="light"]) { --ground: #160b1b; --ink: #faecf6; --muted: #a88cb2; --rule: #3a2444;
                                    --accent: #ff6ab8; --card: #22132a; --bezel: #0c060f; color-scheme: dark; }
}
:root[data-theme="dark"] { --ground: #160b1b; --ink: #faecf6; --muted: #a88cb2; --rule: #3a2444;
                           --accent: #ff6ab8; --card: #22132a; --bezel: #0c060f; color-scheme: dark; }
* { box-sizing: border-box; }
body { background: var(--ground); color: var(--ink); margin: 0; padding-inline: 16px; padding-block: 40px 64px;
       font: 400 17px/1.6 "Barlow", "Helvetica Neue", Arial, sans-serif; }
main { max-width: 64rem; margin: 0 auto; }
h1, h2, h3 { font-family: "Barlow Semi Condensed", "Barlow", sans-serif; line-height: 1.1; text-wrap: balance; }
a { color: var(--accent); }
a:focus-visible { outline: 2px solid var(--accent); outline-offset: 3px; border-radius: 4px; }
.screen { display: block; width: 100%; height: auto; background: var(--bezel); padding: 12px; border-radius: 24px;
          box-shadow: 0 0 0 1px var(--rule), 0 18px 40px -18px rgba(120, 20, 90, .55); }
.hero { display: grid; grid-template-columns: minmax(0, 1fr) minmax(0, 360px); gap: 48px; align-items: center; margin: 0 0 72px; }
.hero h1 { font-size: clamp(3.2rem, 9vw, 5.6rem); font-weight: 700; margin: 0; letter-spacing: .01em; }
.knobs { display: flex; gap: 8px; margin: 14px 0 22px; }
.knobs i { width: 22px; height: 10px; display: block; border-radius: 2px; }
.lede { font-size: 1.2rem; margin: 0 0 28px; max-width: 32rem; }
.lede b { font-weight: 600; }
.cta { display: flex; flex-wrap: wrap; gap: 12px; margin: 0 0 18px; }
.btn { display: inline-flex; align-items: center; gap: 8px; text-decoration: none; font: 600 1.1rem "Barlow Semi Condensed", "Barlow", sans-serif;
       letter-spacing: .03em; padding: 11px 20px; border-radius: 12px; border: 2px solid var(--accent); color: var(--accent); }
.btn.main { background: var(--accent); color: var(--ground); }
.btn:hover { transform: translateY(-1px); }
.note { color: var(--muted); font-size: .95rem; margin: 0; }
h2 { font-size: 2.1rem; margin: 0 0 8px; }
.sub { color: var(--muted); margin: 0 0 28px; max-width: 40rem; }
.grid { display: grid; grid-template-columns: repeat(auto-fill, minmax(min(100%, 280px), 1fr)); gap: 28px 24px; margin: 0 0 72px; }
.grid figure { margin: 0; }
.grid h3 { font-size: 1.3rem; margin: 14px 0 4px; display: flex; align-items: center; gap: 10px; }
.grid h3 i { width: 12px; height: 12px; border-radius: 3px; flex: none; }
.grid p { margin: 0; color: var(--muted); font-size: .97rem; }
.ways { display: grid; grid-template-columns: repeat(auto-fill, minmax(min(100%, 280px), 1fr)); gap: 14px; margin: 0 0 48px; }
.ways a { display: block; text-decoration: none; color: var(--ink); background: var(--card); border: 1px solid var(--rule);
          border-radius: 14px; padding: 16px 18px; }
.ways a:hover { border-color: var(--accent); }
.ways strong { font: 600 1.25rem "Barlow Semi Condensed", "Barlow", sans-serif; color: var(--accent); display: block; }
.ways span { color: var(--muted); font-size: .95rem; }
.safe { border: 1px solid var(--rule); border-left: 5px solid var(--mint); background: var(--card); border-radius: 12px;
        padding: 16px 20px; margin: 0 0 48px; }
.safe p { margin: 0; }
code { font-size: .9em; overflow-wrap: anywhere; }
footer { color: var(--muted); font-size: .9rem; border-top: 1px solid var(--rule); padding-top: 20px; }
footer p { margin: 0 0 8px; }
@media (max-width: 760px) { .hero { grid-template-columns: 1fr; gap: 28px; } .hero .shot { max-width: 360px; } }
</style>
</head>
<body>
<main>
<section class="hero">
  <div>
    <h1>AMEN-1</h1>
    <div class="knobs" aria-hidden="true"><i style="background:var(--k1)"></i><i style="background:var(--k2)"></i><i style="background:var(--k3)"></i><i style="background:var(--k4)"></i></div>
    <p class="lede">Custom firmware that turns the M-VAVE FM-1 into a pocket box for <b>drum &amp; bass, hip-hop and house</b>.
      Five drum machines, four synths, one beat of up to four bars, and an effects chain you play with your fingers.</p>
    <div class="cta">
      <a class="btn main" href="emu/">Try it in the browser</a>
      <a class="btn" href="install/">Install v__VERSION__</a>
      <a class="btn" href="manual/">Manual</a>
    </div>
    <p class="note">Free and open source (GPL-3.0). Installs from Chrome or Edge, and goes back to the stock firmware the same way.</p>
  </div>
  <div class="shot"><img class="screen" src="manual/img/amen-boot.gif" width="240" height="240" alt="The AMEN-1 start screen: a drum break runs into a sampler's display, is chopped into four slices, and each slice strikes a pad that spells AMEN."></div>
</section>

<h2>An instrument, not a menu</h2>
<p class="sub">Every button does what its label says. Turn PRESETS for an instrument, ALGORITHM for its preset, and the four
  knobs, always pink, mint, lemon and pumpkin, shape it. Every sound and effect has its own moving picture of what the knobs do.</p>
<div class="grid">
  <figure><img class="screen" src="manual/img/amen-beat.gif" width="240" height="240" loading="lazy" alt="A beat on the 808: the machine's panel plays along, then the step grid."><figcaption>
    <h3><i style="background:var(--pink)"></i>Five drum machines</h3><p>808, 909, 707, 606 and SP-12, synthesized and tunable, each with presets from boom bap to DnB, plus four of your own. One beat of up to four bars with swing, mute and live recording.</p></figcaption></figure>
  <figure><img class="screen" src="manual/img/amen-synth.gif" width="240" height="240" loading="lazy" alt="KEYS RHODES played: tines strike over the keys, the chord name Fmaj7 appears."><figcaption>
    <h3><i style="background:var(--lav)"></i>Four synths</h3><p>BASS, KEYS, PAD and LEAD: reese and 808 bass, Rhodes and Wurli, warm pads, bells and plucks. The screen names every note and chord, and what you play records into the beat next to the drums.</p></figcaption></figure>
  <figure><img class="screen" src="manual/img/amen-env.gif" width="240" height="240" loading="lazy" alt="The envelope drawn as a hill in the knobs' colours, a light riding it."><figcaption>
    <h3><i style="background:var(--mint)"></i>See what you shape</h3><p>The envelope is a hill you reshape with four knobs, the LFO a moving wave, the arp its notes stepping by.</p></figcaption></figure>
  <figure><img class="screen" src="manual/img/amen-arp.gif" width="240" height="240" loading="lazy" alt="The arpeggiator: held notes as steps, the playing one lit."><figcaption>
    <h3><i style="background:var(--peach)"></i>Key, scale, chords, arp</h3><p>Lock the keys to a scale, play whole chords from one key, and let the arpeggiator run in time with the beat.</p></figcaption></figure>
  <figure><img class="screen" src="manual/img/amen-fx.gif" width="240" height="240" loading="lazy" alt="The delay slot: echoes pulsing in time."><figcaption>
    <h3><i style="background:var(--pink)"></i>One effects chain</h3><p>Track filter, filter, color, delay, space and pump, each drawn as it sounds, with a send per voice.</p></figcaption></figure>
  <figure><img class="screen" src="manual/img/amen-perform.gif" width="240" height="240" loading="lazy" alt="The perform slot: white keys held, repeat and echo throw lighting up."><figcaption>
    <h3><i style="background:var(--lav)"></i>Effects you play</h3><p>Hold a key for beat repeat, filter sweeps, echo throws or a tape stop. Let go and the beat is back.</p></figcaption></figure>
</div>

<h2>Get started</h2>
<p class="sub">Try it first in the browser: it runs the same code as the FM-1, with sound.</p>
<nav class="ways" aria-label="AMEN-1">
  <a href="emu/"><strong>Simulator</strong><span>Play it with a mouse, a touch screen or the keyboard.</span></a>
  <a href="install/"><strong>Install v__VERSION__</strong><span>Connect your FM-1 by USB and install from Chrome or Edge. Nothing to install on your computer.</span></a>
  <a href="manual/"><strong>Manual</strong><span>Your first beat in a minute, then every button, knob and key.</span></a>
  <a href="backup/"><strong>Back up your project</strong><span>Save your beat and sounds to a file and load them back later.</span></a>
  <a href="firmware/__PKG__"><strong>Download __PKG__</strong><span>For the command-line installer: <code>python3 tools/fm1_install.py __PKG__</code></span></a>
  <a href="__REPO__"><strong>Source</strong><span>On GitHub under GPL-3.0. A fork of X0X (Charles Vestal), built on Felucca (Hügelton Instruments).</span></a>
</nav>

<div class="safe"><p><strong>Always a way back.</strong> AMEN-1 installs and uninstalls the way X0X and Felucca do, and the installer
  can put M-VAVE's own firmware back ("Back to the stock firmware" at the bottom of the installer, or M-VAVE's M-UPGRADE from
  <a href="https://www.m-vave.com/download">m-vave.com/download</a>). You install it at your own risk.</p></div>

<footer>
  <p>AMEN-1 stands on X0X by Charles Vestal and Felucca by Leo Kuroshita (Hügelton Instruments), with drum engines from 8W8, 9W9 and ER-99,
    the 303 from schwung-303 and Open303. Full credits are in the <a href="manual/#s10">manual</a>.</p>
  <p>M-VAVE and FM-1 are trademarks of their owners; TR-808, TR-909 and TB-303 are Roland trademarks. AMEN-1 is not affiliated with
    M-VAVE, Roland, Teenage Engineering or Hügelton Instruments.</p>
  <p>A personal project, shared as it is: no support, no requests taken. The source is on
    <a href="https://github.com/janschnurr/AMEN-1">GitHub</a> (GPL-3.0); fork it and make it yours.</p>
</footer>
</main>
</body>
</html>
"""


def main(pkg, version, out):
    pkg, out = Path(pkg), Path(out)
    raw = pkg.read_bytes()
    product = product_of(raw)
    if not re.fullmatch(r"FM-1_9(\d\d|\d{6})", product) or product == "FM-1_900":
        raise SystemExit(f"{pkg}: identity {product!r}: make a release build (./build.sh --release X.Y-beta)")
    if b"FELUCCA-LOADER-1" not in raw:
        raise SystemExit(f"{pkg}: no update loader in it")
    name = f"amen1-{re.sub(r'[^A-Za-z0-9.-]', '-', version)}.fwsc"
    if out.exists():
        shutil.rmtree(out)
    for d in ("install", "manual", "firmware", "backup"):
        (out / d).mkdir(parents=True)
    shutil.copy(pkg, out / "firmware" / name)
    # the installer
    page = (SRC / "web" / "x0x_installer.html").read_text(encoding="utf-8")
    lib = strip_module((SRC / "web" / "fm1pkg.js").read_text(encoding="utf-8")) + "\n" + \
        strip_module((SRC / "web" / "fm1ota.js").read_text(encoding="utf-8"))
    meta = json.dumps({"version": version, "product": product, "pkg": "../firmware/" + name})
    for mark in ("/*LIB*/", "/*META*/"):
        if page.count(mark) != 1:
            raise SystemExit(f"x0x_installer.html must contain {mark} once")
    (out / "install" / "index.html").write_text(page.replace("/*LIB*/", lib).replace("/*META*/", meta), encoding="utf-8")
    # the backup page (self-contained)
    shutil.copy(SRC / "web" / "backup" / "index.html", out / "backup" / "index.html")
    # the manual (a complete page; its images beside it)
    subprocess.run([sys.executable, str(SRC / "tools" / "manual_html.py"), str(SRC / "docs" / "MANUAL.md"),
                    str(out / "manual" / "index.html")], check=True, capture_output=True)
    shutil.copytree(SRC / "docs" / "img", out / "manual" / "img")
    # the landing page
    (out / "index.html").write_text(LANDING.replace("__VERSION__", html.escape(version)).replace("__PKG__", name)
                                    .replace("__REPO__", REPO), encoding="utf-8")
    emu = SRC / "build" / "emu"
    if not (emu / "x0x.wasm").exists():
        raise SystemExit("no build/emu/x0x.wasm: run web/emu/build.sh (needs Emscripten)")
    shutil.copytree(emu, out / "emu")
    # the screen reader's words files (fm1-reader): every one ever made, for the devices that point at them
    shutil.copytree(SRC / "web" / "words", out / "words")
    (out / "reader").mkdir()                     # (the screen reader's first test address: moved)
    (out / "reader" / "index.html").write_text(
        '<!doctype html>\n<html lang="en">\n<head>\n<meta charset="utf-8">\n'
        '<meta name="viewport" content="width=device-width, initial-scale=1">\n<title>Screen reader · AMEN-1</title>\n'
        '<meta http-equiv="refresh" content="0; url=https://charlesvestal.github.io/fm1-reader/">\n</head>\n<body>\n<main>\n'
        '<h1>The screen reader has moved</h1>\n<p>It is now at <a href="https://charlesvestal.github.io/fm1-reader/">'
        'charlesvestal.github.io/fm1-reader</a>.</p>\n</main>\n</body>\n</html>\n', encoding="utf-8")
    (out / ".nojekyll").write_text("")
    print(f"site: {out}: index.html, install/ ({product}), manual/, backup/, firmware/{name} ({len(raw)} B)")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:4])
