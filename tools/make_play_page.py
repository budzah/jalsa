#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Budzah
"""Make the public page that plays JALSA in the browser, from the emulator the build leaves.

    python3 tools/make_play_page.py EMU_DIR OUT_DIR

EMU_DIR is app/build/emu (./build.sh --web). OUT_DIR gets a whole site: index.html is the base's emulator page with JALSA's
header, cards, words and look (site/), and beside it what it loads. The panel, the sound and the controls stay the base's.
Left out: the base's built-in speaking voice (another program, under the GPL). The screen is still read out by the
computer's own screen reader. Every place where the base's page is changed must be there once, or this stops.
"""
import hashlib
import pathlib
import re
import shutil
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
SITE = ROOT / "site"
URL = "https://budzah.github.io/jalsa/"
WHAT = "A pocket band for Khaleeji music, the music of the Arabian Gulf. Play it in your browser, with sound."


def main(emu, out):
    emu, out = pathlib.Path(emu), pathlib.Path(out)
    page = (emu / "index.html").read_text(encoding="utf-8")
    part = dict(re.findall(r"<!-- ([A-Z]+) -->\n(.*?)(?=<!-- [A-Z]+ -->\n|\Z)", (SITE / "body.html").read_text(encoding="utf-8"), re.S))
    version = (ROOT / "VERSION").read_text(encoding="utf-8").strip().replace("-", " ")

    def put(old, new):
        nonlocal page
        if page.count(old) != 1:
            sys.exit(f"make_play_page: the base's page has {page.count(old)} of {old[:60]!r}, not one; look at it again")
        page = page.replace(old, new)

    def cut(start, end, new):
        i = page.find(start)
        j = page.find(end, i)
        if i < 0 or j < 0:
            sys.exit(f"make_play_page: the base's page has no {start[:60]!r}; look at it again")
        put(page[i:j + len(end)], new)

    cut("<title>", "</title>", "<title>Play JALSA in your browser</title>")
    cut('<meta name="description"', ">", f'<meta name="description" content="{WHAT}">\n'
        f'<meta property="og:title" content="JALSA, a pocket band for Khaleeji music">\n<meta property="og:description" content="{WHAT}">\n'
        f'<meta property="og:type" content="website">\n<meta property="og:url" content="{URL}">\n<meta property="og:image" content="{URL}share.png">\n'
        '<meta name="twitter:card" content="summary_large_image">\n<meta name="theme-color" content="#1a1814">\n<link rel="icon" href="icon.png">\n'
        f'<link rel="canonical" href="{URL}">')
    put('<link rel="stylesheet" href="../fonts/fonts.css">', '<link rel="stylesheet" href="fonts/fonts.css">')
    put("</style>\n</head>", '</style>\n<link rel="stylesheet" href="play.css">\n</head>')
    cut("<header>", "</header>", part["TOP"].strip())
    put("Turn your phone sideways for bigger controls.", "Turn your phone sideways for bigger keys.")
    put('\n<div class="bar">', "\n" + part["DECK"] + '\n<div class="bar">')
    cut('    <label><input type="radio" name="speak" value="voice">', "</label>\n", "")
    put("The built-in voice could not start in this browser. Choose System screen reader.", "")
    put('"../words/${file}`' if '"../words/${file}`' in page else "`../words/${file}`", "`words/${file}`")
    # a phone starts sound only inside the tap itself, and the page asks for it after loading: asked for at once as well
    put('const ac = new AudioContext({ sampleRate: 44100, latencyHint: "interactive" });',
        'const ac = new AudioContext({ sampleRate: 44100, latencyHint: "interactive" });\n    ac.resume().catch(() => {});')
    put("</main>", part["WORDS"] + "</main>\n" + part["FOOT"].replace("VERSION_HERE", version))
    put("</script>\n</body>", '</script>\n<script src="play.js"></script>\n</body>')

    for name in ("play.css", "play.js"):                   # a browser keeps files for ten minutes: a changed one has a new address
        mark = hashlib.sha256((SITE / name).read_bytes()).hexdigest()[:8]
        put(f'"{name}"', f'"{name}?{mark}"')
    mark = hashlib.sha256(b"".join((emu / n).read_bytes() for n in ("app.wasm", "app.js", "app_worklet.js", "worklet.js"))).hexdigest()[:8]
    for name in ('"app.wasm"', '"app_worklet.js"', '"worklet.js"', '"./app.js"'):
        put(name, name[:-1] + "?" + mark + '"')

    if out.exists():
        shutil.rmtree(out)
    (out / "fonts").mkdir(parents=True)
    (out / "index.html").write_text(page, encoding="utf-8")
    for f in ("app.wasm", "app.js", "app_worklet.js", "worklet.js"):
        shutil.copy(emu / f, out / f)
    shutil.copytree(emu / "parts", out / "parts")
    (out / "reader").mkdir()
    shutil.copy(emu / "reader" / "words.js", out / "reader" / "words.js")
    shutil.copy(SITE / "LICENSE-fm1-reader.txt", out / "reader" / "LICENSE.txt")
    shutil.copytree(ROOT / "app" / "web" / "words", out / "words")
    for f in (ROOT / "base" / "web" / "fonts").iterdir():
        shutil.copy(f, out / "fonts" / f.name)
    for f in ("Lalezar-Regular.ttf", "ArefRuqaa-Bold.ttf", "OFL-Lalezar.txt", "OFL-ArefRuqaa.txt"):
        shutil.copy(ROOT / "assets" / "fonts" / f, out / "fonts" / f)
    for f in ("play.css", "play.js", "share.png", "icon.png"):
        shutil.copy(SITE / f, out / f)
    shutil.copy(ROOT / "docs" / "CHEATSHEET.pdf", out / "cheat-sheet.pdf")
    shutil.copy(ROOT / "LICENSE", out / "LICENSE.txt")
    shutil.copy(ROOT / "CREDITS.md", out / "CREDITS.txt")
    (out / ".nojekyll").write_text("")
    print(f"play page: {out}  ({sum(p.stat().st_size for p in out.rglob('*') if p.is_file()) // 1024} KB)")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(*sys.argv[1:])
