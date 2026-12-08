#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Make the AMEN-1 site for GitHub Pages (https://janschnurr.github.io/AMEN-1/), after X0X's:

  index.html                  what X0X is, and the three ways in: install, manual, source
  emu/                        X0X in the browser (web/emu: build/emu, from web/emu/build.sh), with the screen reader
                              (words.js, words/ below, and fm1-reader's voice in emu/reader/)
  install/index.html          the web installer (web/x0x_installer.html, with fm1pkg.js, fm1ota.js
                              and the package's metadata inlined; Chrome or Edge, Web MIDI)
  breaks/index.html           your own break loops onto the FM-1 (web/x0x_breaks.html with
                              x0x_breaks.js inlined; Chrome or Edge, Web MIDI)
  backup/index.html           the project to a file and back (web/backup/index.html; Chrome or Edge, Web MIDI)
  manual/index.html, img/     the manual (tools/manual_html.py, from docs/MANUAL.md)
  manual-ja/index.html        its Japanese translation (docs/manual-ja.html; the manual's img/)
  new/index.html, img/new/    what's new in each version (the same, from docs/NEW.md)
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
<meta name="description" content="AMEN-1 is custom firmware for the M-VAVE FM-1: drums and synths for drum & bass and hip-hop.">
<link rel="preconnect" href="https://fonts.googleapis.com">
<link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>
<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Barlow:wght@400;600&family=Barlow+Semi+Condensed:wght@600;700&display=swap">
<style>
/* AMEN-1 palette (SPEC.md 7.1): aubergine, magenta, lavender, mint, peach */
:root { --ground: #f6eef8; --ink: #2a1430; --muted: #7a5f86; --rule: #e2d2e8; --accent: #c4157a; --card: #fff;
        --pink: #ff40a0; --lav: #ba9cff; --mint: #58e8be; --peach: #ffaa78; --hole: #f6eef8; color-scheme: light; }
@media (prefers-color-scheme: dark) {
  :root:not([data-theme="light"]) { --ground: #1a0e20; --ink: #faecf6; --muted: #9a7ca4; --rule: #3a2444; --accent: #ff5aae;
                                    --card: #241430; --hole: #1a0e20; color-scheme: dark; }
}
:root[data-theme="dark"] { --ground: #1a0e20; --ink: #faecf6; --muted: #9a7ca4; --rule: #3a2444; --accent: #ff5aae;
                           --card: #241430; --hole: #1a0e20; color-scheme: dark; }
body { background: var(--ground); color: var(--ink); margin: 0; padding-inline: 16px; padding-block: 48px 64px;
       font: 400 17px/1.6 "Barlow", "Helvetica Neue", Arial, sans-serif; }
main { max-width: 40rem; margin: 0 auto; }
.logo { display: flex; align-items: center; gap: 18px; margin: 0 0 .8rem; }
.logo svg { width: 76px; height: 56px; flex: none; }
h1 { font: 700 2.6rem/1.1 "Barlow Semi Condensed", "Barlow", sans-serif; margin: 0; letter-spacing: .02em; }
.knobs { display: flex; gap: 6px; margin: 0 0 1.4rem; }
.knobs i { width: 12px; height: 12px; display: block; }
.lede { color: var(--muted); margin: 0 0 1.6rem; max-width: 34rem; }
.status { border: 1px solid var(--rule); border-left: 4px solid var(--peach); background: var(--card); border-radius: 8px;
          padding: 12px 16px; margin: 0 0 2rem; }
.ways { display: grid; gap: 12px; margin: 0 0 2rem; }
.ways a { display: block; text-decoration: none; color: var(--ink); background: var(--card); border: 1px solid var(--rule);
          border-radius: 10px; padding: 14px 18px; }
.ways a:hover { border-color: var(--accent); }
.ways a:focus-visible { border-color: var(--accent); outline: 2px solid var(--accent); outline-offset: 2px; }
.ways strong { font: 600 1.25rem "Barlow Semi Condensed", "Barlow", sans-serif; color: var(--accent); display: block; }
.ways span { color: var(--muted); font-size: .95rem; }
code { font-size: .9em; overflow-wrap: anywhere; }
p.small { color: var(--muted); font-size: .9rem; }
a { color: var(--accent); }
a:focus-visible { outline: 2px solid var(--accent); outline-offset: 2px; }
</style>
</head>
<body>
<main>
<div class="logo">
  <svg viewBox="0 0 76 56" aria-hidden="true"><circle cx="28" cy="28" r="28" fill="var(--pink)"/><circle cx="28" cy="28" r="10" fill="var(--hole)"/><rect x="63" y="0" width="13" height="56" fill="var(--lav)"/></svg>
  <h1>AMEN-1</h1>
</div>
<div class="knobs" aria-hidden="true"><i style="background:var(--pink)"></i><i style="background:var(--lav)"></i><i style="background:var(--mint)"></i><i style="background:var(--peach)"></i></div>
<p class="lede">AMEN-1 is custom firmware for the M-VAVE FM-1: a pocket box for drum &amp; bass and hip-hop.
Program drums, jam with basses and synths, all in pink and lilac. Version __VERSION__ is still largely
X0X by Charles Vestal; AMEN-1's own DRUM and SYNTH modes arrive step by step.</p>
<div class="status">AMEN-1 installs and uninstalls the way X0X and Felucca do, and the installer can put M-VAVE's own
firmware back. You install it at your own risk.</div>
<nav class="ways" aria-label="AMEN-1">
  <a href="emu/"><strong>Try it in the browser</strong><span>Listen right here, and play it with a mouse, a touch screen or the keyboard. It runs the same code as the FM-1.</span></a>
  <a href="install/"><strong>Install v__VERSION__</strong><span>Connect your FM-1 by USB and install from Chrome or Edge. There is nothing to install on your computer.</span></a>
  <a href="manual/"><strong>Manual</strong><span>Controls, keys and knobs (X0X's manual until AMEN-1's own modes arrive).</span></a>
  <a href="breaks/"><strong>Your own breaks</strong><span>Load your own loops into the sample slots from Chrome or Edge.</span></a>
  <a href="backup/"><strong>Back up your project</strong><span>Save your project to a file and load it back later.</span></a>
  <a href="firmware/__PKG__"><strong>Download __PKG__</strong><span>For the command-line installer: <code>python3 tools/fm1_install.py __PKG__</code></span></a>
  <a href="__REPO__"><strong>Source</strong><span>On GitHub under GPL-3.0. A fork of X0X (Charles Vestal), built on Felucca (Hügelton Instruments).</span></a>
</nav>
<p class="small">To go back to the official firmware, use "Back to the stock firmware" at the bottom of the installer, or
M-VAVE's M-UPGRADE from <a href="https://www.m-vave.com/download">m-vave.com/download</a>. M-VAVE and FM-1 are trademarks
of their owners. AMEN-1 is not affiliated with M-VAVE, Roland, Teenage Engineering or Hügelton Instruments.</p>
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
    for d in ("install", "manual", "firmware", "breaks", "backup", "new"):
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
    # the break loop uploader
    page = (SRC / "web" / "x0x_breaks.html").read_text(encoding="utf-8")
    if page.count("/*LIB*/") != 1:
        raise SystemExit("x0x_breaks.html must contain /*LIB*/ once")
    lib = strip_module((SRC / "web" / "x0x_breaks.js").read_text(encoding="utf-8"))
    (out / "breaks" / "index.html").write_text(page.replace("/*LIB*/", lib), encoding="utf-8")
    # the backup page (self-contained)
    shutil.copy(SRC / "web" / "backup" / "index.html", out / "backup" / "index.html")
    # the manual (a complete page; its images beside it)
    subprocess.run([sys.executable, str(SRC / "tools" / "manual_html.py"), str(SRC / "docs" / "MANUAL.md"),
                    str(out / "manual" / "index.html")], check=True, capture_output=True)
    shutil.copytree(SRC / "docs" / "img", out / "manual" / "img")
    # the Japanese translation (a complete page, kept by hand): the English manual's pictures
    (out / "manual-ja").mkdir(exist_ok=True)
    ja = (SRC / "docs" / "manual-ja.html").read_text(encoding="utf-8")
    (out / "manual-ja" / "index.html").write_text(ja.replace('src="img/', 'src="../manual/img/'), encoding="utf-8")
    # what's new (the same converter; its pictures beside it)
    subprocess.run([sys.executable, str(SRC / "tools" / "manual_html.py"), str(SRC / "docs" / "NEW.md"),
                    str(out / "new" / "index.html")], check=True, capture_output=True)
    shutil.copytree(SRC / "docs" / "img" / "new", out / "new" / "img" / "new")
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
    print(f"site: {out}: index.html, install/ ({product}), manual/, breaks/, backup/, new/, firmware/{name} ({len(raw)} B)")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:4])
