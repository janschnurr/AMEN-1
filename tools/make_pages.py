#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Make the AMEN-1 site for GitHub Pages (https://janschnurr.github.io/AMEN-1/), after X0X's:

  index.html                  what AMEN-1 is, and the ways in: try, install, manual, source
  emu/                        AMEN-1 in the browser (web/emu: build/emu, from web/emu/build.sh)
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
<meta name="description" content="AMEN-1: custom firmware that turns the M-VAVE FM-1 into a pocket groovebox: drums, bass, chords and lead.">
<link rel="preconnect" href="https://fonts.googleapis.com">
<link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>
<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Barlow:wght@400;600&family=Barlow+Semi+Condensed:wght@600;700&display=swap">
<style>
:root { --ground: #f7f0f9; --ink: #2a1430; --muted: #75597f; --rule: #e6d8ec; --accent: #c4157a; --bezel: #1a0e20;
  --k1: #ff96c8; --k2: #58e8be; --k3: #fae45a; --k4: #ff8c28; color-scheme: light; }
@media (prefers-color-scheme: dark) {
  :root:not([data-theme="light"]) { --ground: #160b1b; --ink: #faecf6; --muted: #a88cb2; --rule: #3a2444;
                                    --accent: #ff6ab8; --bezel: #0c060f; color-scheme: dark; }
}
:root[data-theme="dark"] { --ground: #160b1b; --ink: #faecf6; --muted: #a88cb2; --rule: #3a2444;
                           --accent: #ff6ab8; --bezel: #0c060f; color-scheme: dark; }
* { box-sizing: border-box; }
body { background: var(--ground); color: var(--ink); margin: 0; padding: 48px 16px 56px;
       font: 400 17px/1.55 "Barlow", "Helvetica Neue", Arial, sans-serif; }
main { max-width: 60rem; margin: 0 auto; }
h1, h2 { font-family: "Barlow Semi Condensed", "Barlow", sans-serif; line-height: 1.1; margin: 0; }
a { color: var(--accent); }
a:focus-visible { outline: 2px solid var(--accent); outline-offset: 3px; border-radius: 4px; }
.screen { display: block; width: 100%; height: auto; background: var(--bezel); padding: 10px; border-radius: 20px; }
.hero { display: grid; grid-template-columns: minmax(0, 1fr) minmax(0, 300px); gap: 40px; align-items: center; margin: 0 0 64px; }
.hero h1 { font-size: clamp(3rem, 9vw, 5rem); font-weight: 700; }
.knobs { display: flex; gap: 8px; margin: 12px 0 20px; }
.knobs i { width: 22px; height: 10px; border-radius: 2px; }
.lede { font-size: 1.2rem; margin: 0 0 24px; max-width: 30rem; }
.cta { display: flex; flex-wrap: wrap; gap: 10px; margin: 0 0 14px; }
.btn { text-decoration: none; font: 600 1.1rem "Barlow Semi Condensed", "Barlow", sans-serif; letter-spacing: .03em;
       padding: 10px 20px; border-radius: 12px; border: 2px solid var(--accent); color: var(--accent); }
.btn.main { background: var(--accent); color: var(--ground); }
.note { color: var(--muted); font-size: .95rem; margin: 0; }
.grid { display: grid; grid-template-columns: repeat(auto-fill, minmax(min(100%, 200px), 1fr)); gap: 28px 20px; margin: 0 0 56px; }
.grid figure { margin: 0; }
.grid h2 { font-size: 1.25rem; margin: 12px 0 2px; }
.grid p { margin: 0; color: var(--muted); font-size: .95rem; }
footer { color: var(--muted); font-size: .9rem; border-top: 1px solid var(--rule); padding-top: 18px; }
footer p { margin: 0 0 6px; }
@media (max-width: 700px) { .hero { grid-template-columns: 1fr; gap: 24px; } .hero .shot { max-width: 300px; } }
</style>
</head>
<body>
<main>
<section class="hero">
  <div>
    <h1>AMEN-1</h1>
    <div class="knobs" aria-hidden="true"><i style="background:var(--k1)"></i><i style="background:var(--k2)"></i><i style="background:var(--k3)"></i><i style="background:var(--k4)"></i></div>
    <p class="lede">Free firmware that turns the M-VAVE FM-1 into a pocket groovebox: <b>drums, bass, chords and lead</b>,
      one beat, a mixer and effects you play.</p>
    <div class="cta">
      <a class="btn main" href="install/">Install v__VERSION__</a>
      <a class="btn" href="emu/">Try it in the browser</a>
      <a class="btn" href="manual/">Manual</a>
    </div>
    <p class="note">Installs from Chrome or Edge over USB. Goes back to the stock firmware the same way.</p>
  </div>
  <div class="shot"><img class="screen" src="manual/img/amen-boot.gif" width="240" height="240" alt="The AMEN-1 start screen."></div>
</section>

<div class="grid">
  <figure><img class="screen" src="manual/img/amen-beat.gif" width="240" height="240" loading="lazy" alt="A beat on the 808 and its step grid.">
    <figcaption><h2>Drums</h2><p>808, 909, 707, 606 and SP-12. Velocity and nudge per step.</p></figcaption></figure>
  <figure><img class="screen" src="manual/img/amen-synthrec.gif" width="240" height="240" loading="lazy" alt="Recorded chords as a note roll, playing back.">
    <figcaption><h2>Bass, chords, lead</h2><p>Three synth tracks. Play them live or put notes on a step.</p></figcaption></figure>
  <figure><img class="screen" src="manual/img/amen-mute.gif" width="240" height="240" loading="lazy" alt="The mixer: a fader per track, tracks muted and back.">
    <figcaption><h2>Mixer and FX</h2><p>A level, mute, filter, drive and sends for every track.</p></figcaption></figure>
  <figure><img class="screen" src="manual/img/amen-perform.gif" width="240" height="240" loading="lazy" alt="Performance effects on the white keys.">
    <figcaption><h2>Perform</h2><p>Hold a key: repeat, filter sweep, echo throw, tape stop.</p></figcaption></figure>
</div>

<footer>
  <p>Open source (GPL-3.0) on <a href="__REPO__">GitHub</a>. A fork of X0X by Charles Vestal, built on Felucca by Leo Kuroshita
    (Hügelton Instruments). Full credits in the <a href="manual/#s10">manual</a>.</p>
  <p>Shared as it is, at your own risk; no support. M-VAVE and FM-1 are trademarks of their owners; TR-808 and TR-909 are Roland
    trademarks. Not affiliated with M-VAVE or Roland.</p>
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
    (out / ".nojekyll").write_text("")
    print(f"site: {out}: index.html, install/ ({product}), manual/, backup/, firmware/{name} ({len(raw)} B)")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:4])
