#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""docs/MANUAL.md -> docs/manual.html. The Markdown is the source; run this after editing it.

  tools/manual_html.py [IN.md [OUT.html]] [--fragment]

--fragment writes the page without its <!doctype>/<html>/<head>/<body> wrapper (for hosts that
add their own); the default is a complete document that opens in any browser.

Handles what the manual uses: headings, paragraphs, **bold**, `code`, lists, tables, fenced
code, rules, and the contents list (linked to the sections by number). An image is
![what it shows](src "caption"): the alt text says what the picture shows (a screen: its text), the
caption what it is for; without a caption, the alt text is both."""
import base64
import html
import re
import sys
from pathlib import Path

SRC = Path(__file__).resolve().parents[1]
PART_COLOURS = {}                                    # (X0X marked its parts; AMEN-1 has none to mark)

CSS = """
/* AMEN-1 palette (SPEC.md 7.1): aubergine, magenta, lavender, mint, peach; the four knobs' colours */
:root {
  --ground: #f7f0f9; --sheet: #ffffff; --ink: #2a1430; --muted: #75597f; --rule: #e6d8ec;
  --accent: #c4157a; --code-bg: #f0e4f4; --swatch-ring: rgba(0,0,0,.18); --bezel: #1a0e20;
  --pink: #ff4fa8; --lav: #b99cff; --mint: #58e8be; --peach: #ffaa78;
  --k1: #ff96c8; --k2: #58e8be; --k3: #fae45a; --k4: #ff8c28;
  color-scheme: light;
}
@media (prefers-color-scheme: dark) {
  :root:not([data-theme="light"]) {
    --ground: #160b1b; --sheet: #22132a; --ink: #faecf6; --muted: #a88cb2; --rule: #3a2444;
    --accent: #ff6ab8; --code-bg: #2c1a35; --swatch-ring: rgba(255,255,255,.22); --bezel: #0c060f;
    color-scheme: dark;
  }
}
:root[data-theme="dark"] {
  --ground: #160b1b; --sheet: #22132a; --ink: #faecf6; --muted: #a88cb2; --rule: #3a2444;
  --accent: #ff6ab8; --code-bg: #2c1a35; --swatch-ring: rgba(255,255,255,.22); --bezel: #0c060f;
  color-scheme: dark;
}
body {
  background: var(--ground); color: var(--ink); margin: 0;
  font: 400 17px/1.6 "Barlow", "Helvetica Neue", Arial, sans-serif;
  padding-inline: 16px; padding-block: 32px 64px;
}
main { max-width: 46rem; margin: 0 auto; }
h1, h2, h3 { font-family: "Barlow Semi Condensed", "Barlow", "Arial Narrow", sans-serif; text-wrap: balance; line-height: 1.15; }
h1 { font-size: 2.3rem; font-weight: 700; margin: 0 0 .3rem; letter-spacing: -.01em; }
h1 { font-size: 3rem; letter-spacing: .02em; }
h1::after { content: ""; display: block; width: 66px; height: 10px; margin-top: .5rem;
  background: linear-gradient(90deg, var(--k1) 0 25%, var(--k2) 25% 50%, var(--k3) 50% 75%, var(--k4) 75%); border-radius: 2px; }
h2 { font-size: 1.7rem; font-weight: 700; margin: 3.4rem 0 .9rem; padding-top: 1.2rem; border-top: 1px solid var(--rule); scroll-margin-top: 16px; }
h3 { scroll-margin-top: 16px; }
h2 .num { color: var(--accent); margin-right: .35em; font-variant-numeric: tabular-nums; }
h3 { font-size: 1.2rem; font-weight: 600; margin: 2rem 0 .5rem; }
p, li { max-width: 65ch; }
p { margin: 0 0 1rem; }
ul, ol { padding-left: 1.3rem; margin: 0 0 1rem; }
li { margin: .2rem 0; }
strong { font-weight: 600; }
a { color: var(--accent); text-underline-offset: 2px; }
a:focus-visible { outline: 2px solid var(--accent); outline-offset: 2px; border-radius: 2px; }
code, pre { font-family: "IBM Plex Mono", ui-monospace, Menlo, Consolas, monospace; font-size: .86em; }
code { background: var(--code-bg); padding: .08em .35em; border-radius: 4px; }
pre { background: var(--code-bg); padding: 14px 16px; border-radius: 8px; overflow-x: auto; line-height: 1.45; margin: 0 0 1.2rem; }
pre code { background: none; padding: 0; font-size: inherit; }
hr { display: none; }
.table { overflow-x: auto; margin: 0 0 1.3rem; }
table { border-collapse: collapse; width: 100%; font-size: .95rem; font-variant-numeric: tabular-nums; }
th, td { text-align: left; vertical-align: top; padding: .45rem .7rem .45rem 0; border-bottom: 1px solid var(--rule); }
th { font-family: "Barlow Semi Condensed", "Barlow", sans-serif; font-weight: 600; text-transform: uppercase; letter-spacing: .04em; font-size: .82rem; color: var(--muted); }
td:first-child { white-space: nowrap; }
.lede { color: var(--muted); margin-bottom: 1.6rem; }
.status { background: var(--sheet); border: 1px solid var(--rule); border-radius: 8px; padding: 12px 16px; }
.status p { margin: 0; }
a.home { color: inherit; text-decoration: none; }
main > a.home { display: inline-block; font: 700 1rem "Barlow Semi Condensed", "Barlow", sans-serif; letter-spacing: .03em; color: var(--muted); margin: 0 0 .4rem; }
a.home:hover { color: var(--accent); }
pre:focus-visible, .table:focus-visible { outline: 2px solid var(--accent); outline-offset: 2px; }
summary:focus-visible { outline: 2px solid var(--accent); outline-offset: 2px; border-radius: 2px; }
.skip { position: absolute; left: 16px; top: -100px; background: var(--sheet); color: var(--accent); padding: 8px 14px;
        border: 2px solid var(--accent); border-radius: 8px; font-weight: 600; z-index: 10; }
.skip:focus { top: 12px; }
.callout { border-left: 3px solid var(--accent); background: var(--sheet); border-radius: 0 8px 8px 0; padding: 10px 16px; margin: 0 0 1.2rem; max-width: 65ch; }
.callout p { margin: 0; }
details { border: 1px solid var(--rule); border-radius: 8px; padding: 0 16px; margin: 0 0 1.2rem; }
details > summary { cursor: pointer; padding: 10px 0; font-weight: 600; color: var(--muted); }
details[open] > summary { margin-bottom: .4rem; }
details > :last-child { margin-bottom: 1rem; }
.swatch { display: inline-block; width: .7em; height: .7em; border-radius: 3px; margin-right: .4em; vertical-align: .02em; box-shadow: 0 0 0 1px var(--swatch-ring); }
nav.contents ol { columns: 2 14rem; column-gap: 2rem; padding-left: 1.3rem; }
.figs { display: flex; flex-wrap: wrap; gap: 20px; margin: .4rem 0 1.6rem; }
figure { margin: 0; flex: 0 1 auto; }
figure img { display: block; max-width: 100%; height: auto; border-radius: 10px; }
figure.shot img { width: 320px; background: var(--bezel); padding: 12px; border-radius: 22px;
  box-shadow: 0 0 0 1px var(--rule), 0 12px 32px -14px rgba(90, 20, 80, .45); }
figure.wide { flex-basis: 100%; }
figure.wide img { width: 100%; }
figcaption { color: var(--muted); font-size: .88rem; margin-top: .55rem; max-width: 344px; }
main > .figs:first-of-type { justify-content: center; }
main > .figs:first-of-type figure.shot img { width: 360px; }
@media (max-width: 420px) { figure.shot img { width: calc(100vw - 56px); } }
figure.wide figcaption { max-width: none; }
nav.contents li { break-inside: avoid; }
nav.contents a { text-decoration: none; }
nav.contents a.on { font-weight: 600; }
@media (min-width: 1180px) {
  nav.contents { position: fixed; top: 32px; left: max(16px, calc(50% - 23rem - 16rem)); width: 13rem; }
  nav.contents h2 { border: 0; margin: 0 0 .6rem; padding: 0; font-size: 1rem; text-transform: uppercase; letter-spacing: .08em; color: var(--muted); }
  nav.contents ol { columns: 1; padding: 0; list-style: none; border-left: 2px solid var(--rule); }
  nav.contents li { margin: 0; }
  nav.contents a { display: block; padding: .18rem .8rem; color: var(--muted); margin-left: -2px; border-left: 2px solid transparent; }
  nav.contents a.on { color: var(--accent); border-left-color: var(--accent); }
}
@media (prefers-reduced-motion: no-preference) { html { scroll-behavior: smooth; } }
"""


# a table wider than the page scrolls: then the keyboard can reach it (and it has a name)
SCRIPT = """<script>
(() => {
  const tables = [...document.querySelectorAll(".table")];
  tables.forEach((t) => {
    const th = t.querySelector("th");
    t.setAttribute("aria-label", "Table" + (th ? ": " + th.textContent : ""));
  });
  const fit = () => tables.forEach((t) => {
    if (t.scrollWidth > t.clientWidth + 1) { t.tabIndex = 0; t.setAttribute("role", "region"); }
    else { t.removeAttribute("tabindex"); t.removeAttribute("role"); }
  });
  fit();
  addEventListener("resize", fit);
  // the contents marks the section on screen
  const links = new Map([...document.querySelectorAll("nav.contents a")].map((a) => [a.getAttribute("href").slice(1), a]));
  const io = new IntersectionObserver((es) => es.forEach((e) => {
    if (!e.isIntersecting) return;
    links.forEach((a) => a.classList.remove("on"));
    const a = links.get(e.target.id); if (a) a.classList.add("on");
  }), { rootMargin: "0px 0px -70% 0px" });
  links.forEach((_, id) => { const h = document.getElementById(id); if (h) io.observe(h); });
})();
</script>
"""


def inline(t):
    t = html.escape(t, quote=False)
    t = re.sub(r"`([^`]+)`", r"<code>\1</code>", t)
    t = re.sub(r"\*\*([^*]+)\*\*", r"<strong>\1</strong>", t)
    t = re.sub(r"\[([^\]]+)\]\(([^)\s]+)\)", lambda m: f'<a href="{m.group(2)}">{m.group(1)}</a>', t)
    for name, col in PART_COLOURS.items():          # a part named at the start of a table cell gets its swatch
        t = re.sub(rf"^<strong>{name}</strong>", f'<span class="swatch" style="background:{col}"></span><strong>{name}</strong>', t)
    return t


def slug(title):
    m = re.match(r"(\d+)\. ", title)                 # "8. Break", not "1.0.9 · 15 October" (an id each)
    return f"s{m.group(1)}" if m else re.sub(r"[^a-z0-9]+", "-", title.lower()).strip("-")


IMG_BASE = SRC / "docs"
EMBED = False                                         # --fragment: images as data URIs


def figure(alt, src, caption=None):
    path = IMG_BASE / src
    if EMBED:
        mime = "image/svg+xml" if src.endswith(".svg") else "image/gif" if src.endswith(".gif") else "image/png"
        url = f"data:{mime};base64," + base64.b64encode(path.read_bytes()).decode()
    else:
        url = src
    cls = "wide" if src.endswith(".svg") else "shot"
    return (f'<figure class="{cls}"><img src="{url}" alt="{html.escape(alt)}" loading="lazy">'
            f"<figcaption>{inline(caption or alt)}</figcaption></figure>")


def convert(md):
    lines = md.splitlines()
    out, i, contents, sections = [], 0, None, {}
    for ln in lines:                                  # section numbers -> ids, for the contents
        m = re.match(r"## (\d+)\. (.+)", ln)
        if m:
            sections[m.group(2).strip()] = f"s{m.group(1)}"
    while i < len(lines):
        ln = lines[i]
        if ln.startswith("```"):
            j = i + 1
            while j < len(lines) and not lines[j].startswith("```"):
                j += 1
            label = "Command" if j - i == 2 else "Commands"     # a pre scrolls: the keyboard can reach it
            out.append(f'<pre tabindex="0" aria-label="{label}"><code>' + html.escape("\n".join(lines[i + 1:j]), quote=False) +
                       "</code></pre>")
            i = j + 1
            continue
        if ln.startswith("!["):                      # consecutive image lines: one row of figures
            figs = []
            while i < len(lines) and (lines[i].startswith("![") or (not lines[i].strip() and i + 1 < len(lines)
                                                                    and lines[i + 1].startswith("!["))):
                m = re.match(r'!\[(.*)\]\((\S+)(?: "(.*)")?\)', lines[i])
                if m:
                    figs.append(figure(m.group(1), m.group(2), m.group(3)))
                i += 1
            out.append('<div class="figs">' + "".join(figs) + "</div>")
            continue
        if ln.strip().startswith("<details>"):          # a toggle: <details><summary>…</summary> … </details>
            m = re.match(r"\s*<details>\s*<summary>(.*)</summary>\s*$", ln)
            out.append(f"<details><summary>{inline(m.group(1)) if m else ''}</summary>")
            i += 1
            continue
        if ln.strip() == "</details>":
            out.append("</details>")
            i += 1
            continue
        if ln.startswith("> "):                           # a callout: the important bit
            para = []
            while i < len(lines) and lines[i].startswith(">"):
                para.append(lines[i][1:].strip())
                i += 1
            out.append(f'<div class="callout"><p>{inline(" ".join(para))}</p></div>')
            continue
        if ln.startswith("# "):                         # the title; X0X's own a way home (the site's root)
            t = ln[2:].strip()
            if t == "AMEN-1":
                out.append('<h1><a class="home" href="../">AMEN-1</a></h1>')
            else:
                out.append(f'<a class="home" href="../">AMEN-1</a>\n<h1>{inline(t)}</h1>')
        elif ln.startswith("## "):
            t = ln[3:].strip()
            m = re.match(r"(\d+)\. (.+)", t)
            if t == "Contents":
                contents = True
                out.append('<nav class="contents" aria-label="Contents"><h2 id="contents">Contents</h2>')
            elif m:
                out.append(f'<h2 id="s{m.group(1)}"><span class="num">{m.group(1)}</span>{inline(m.group(2))}</h2>')
            else:
                out.append(f'<h2 id="{slug(t)}">{inline(t)}</h2>')
        elif ln.startswith("### "):
            out.append(f'<h3 id="{slug(ln[4:])}">{inline(ln[4:])}</h3>')
        elif ln.strip() == "---":
            if contents:
                out.append("</nav>")
                contents = None
            out.append("<hr>")
        elif ln.startswith("|"):
            rows = []
            while i < len(lines) and lines[i].startswith("|"):
                rows.append([c.strip() for c in lines[i].strip().strip("|").split("|")])
                i += 1
            head, body = rows[0], [r for r in rows[1:] if not set("".join(r)) <= set("-: ")]
            out.append('<div class="table"><table><thead><tr>' + "".join(f"<th>{inline(c)}</th>" for c in head) +
                       "</tr></thead><tbody>" + "".join("<tr>" + "".join(f"<td>{inline(c)}</td>" for c in r) + "</tr>"
                                                         for r in body) + "</tbody></table></div>")
            continue
        elif re.match(r"(\d+\.|-) ", ln):
            ordered = ln[0].isdigit()
            items = []
            while i < len(lines) and (re.match(r"(\d+\.|-) ", lines[i]) or (lines[i].startswith("  ") and items)):
                if lines[i].startswith("  "):
                    items[-1] += " " + lines[i].strip()
                else:
                    items.append(re.sub(r"^(\d+\.|-) ", "", lines[i]))
                i += 1
            if contents:
                items = [f'<a href="#{sections.get(t.strip(), slug(t))}">{inline(t)}</a>' for t in items]
            else:
                items = [inline(t) for t in items]
            tag = "ol" if ordered else "ul"
            out.append(f"<{tag}>" + "".join(f"<li>{t}</li>" for t in items) + f"</{tag}>")
            continue
        elif ln.strip():
            para = [ln]
            while i + 1 < len(lines) and lines[i + 1].strip() and not re.match(r"(#|\||```|---|\d+\. |- |!\[|> |\s*</?details)", lines[i + 1]):
                i += 1
                para.append(lines[i])
            text = inline(" ".join(p.strip() for p in para))
            if text.startswith("<strong>Status.</strong>"):
                out.append(f'<div class="status"><p>{text}</p></div>')
            elif out and out[-1].startswith("<h1>"):
                out.append(f'<p class="lede">{text}</p>')
            else:
                out.append(f"<p>{text}</p>")
        i += 1
    return "\n".join(out)


def main():
    args = [a for a in sys.argv[1:] if a != "--fragment"]
    global EMBED
    fragment = "--fragment" in sys.argv
    EMBED = fragment
    src = Path(args[0]) if args else SRC / "docs" / "MANUAL.md"
    dst = Path(args[1]) if len(args) > 1 else SRC / "docs" / "manual.html"
    md = src.read_text()
    h1 = re.search(r"^# (.+)$", md, re.M)
    title, what = ("Manual · AMEN-1", "The manual") if not h1 or h1.group(1) == "AMEN-1" else (f"{h1.group(1)} · AMEN-1", h1.group(1))
    body = convert(md)
    page = (f"<title>{html.escape(title)}</title>\n"
            f'<meta name="description" content="{html.escape(what)} for AMEN-1, drum and synth firmware for the M-VAVE FM-1.">\n'
            '<link rel="preconnect" href="https://fonts.googleapis.com">\n'
            '<link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>\n'
            '<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Barlow:wght@400;600&'
            'family=Barlow+Semi+Condensed:wght@600;700&family=IBM+Plex+Mono:wght@400&display=swap">\n'
            f"<style>{CSS}</style>\n<main>\n{body}\n</main>\n{SCRIPT}")
    skip = re.search(r'</nav>\n<hr>\n<h2 id="([^"]+)"', body)     # past the contents, or to the page
    page = page.replace("<main>", f'<a class="skip" href="#{skip.group(1) if skip else "content"}">Skip to content</a>\n'
                        '<main id="content">', 1)
    if not fragment:
        head, _, rest = page.partition('<a class="skip"')
        rest = '<a class="skip"' + rest
        page = ('<!doctype html>\n<html lang="en">\n<head>\n<meta charset="utf-8">\n'
                '<meta name="viewport" content="width=device-width, initial-scale=1">\n' + head +
                "</head>\n<body>\n" + rest + "</body>\n</html>\n")
    dst.write_text(page)
    print(f"{dst}: {len(page)} bytes")


if __name__ == "__main__":
    main()
