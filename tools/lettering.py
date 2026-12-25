#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""JALSA's lettering, Arabic and English, drawn at build time.

    python3 tools/lettering.py           writes app/data/lettering.h, and every word on one sheet: app/build/lettering.png

The firmware never shapes Arabic. Every word it shows is listed in assets/lettering/words.toml (with the maqam names
from assets/maqamat.toml and the voice names from assets/patches/), shaped here with HarfBuzz through Pillow's RAQM
layout, drawn at four times size and reduced to a 2-bit coverage bitmap. Titles also get a 1-bit ring plane, the
letters grown by the outline's width: the firmware paints the shadow and the outline from it, in the tape's colours.

A PNG named after a title's id in assets/lettering/ replaces the typeface for that title: that is how a
calligrapher's drawing enters. Needs Python 3.11 or later and Pillow built with RAQM.
"""
import math
import pathlib
import sys
import tomllib

from PIL import Image, ImageChops, ImageDraw, ImageFont, features

ROOT = pathlib.Path(__file__).resolve().parent.parent
LET = ROOT / "assets" / "lettering"
SS = 4                      # drawn at four times size
BUDGET = 100 * 1024         # what the words may take of the flash


def font(path, px):
    return ImageFont.truetype(str(ROOT / path), px * SS, layout_engine=ImageFont.Layout.RAQM)


def quantise(im):
    """An 8-bit image reduced SS times to four levels (0..3)."""
    small = im.resize((im.width // SS, im.height // SS), Image.BOX)
    return small.point(lambda v: (v * 3 + 127) // 255)


LEVEL = {}                  # words that climb so steeply that the box would make them small: how much of it is taken back


def word_tilted(text, face, px, tilt):
    """One word, rising toward its end by `tilt` degrees: levels 0..3, tightly boxed."""
    f = font(face, px)
    probe = ImageDraw.Draw(Image.new("L", (8, 8)))
    bb = probe.textbbox((0, 0), text, font=f, direction="rtl", language="ar")
    pad = 6 * SS
    im = Image.new("L", (bb[2] - bb[0] + 2 * pad, bb[3] - bb[1] + 2 * pad), 0)
    ImageDraw.Draw(im).text((pad - bb[0], pad - bb[1]), text, font=f, fill=255, direction="rtl", language="ar")
    if text in LEVEL:                                       # leaned column by column: the strokes keep their width
        k, more = LEVEL[text], math.ceil(LEVEL[text] * im.width)
        im = im.transform((im.width, im.height + more), Image.AFFINE, (1, 0, 0, -k, 1, 0), Image.BICUBIC)
    if tilt:
        im = im.rotate(-tilt, resample=Image.BICUBIC, expand=True)
    box = im.getbbox()
    im = im.crop(box)
    w, h = math.ceil(im.width / SS) * SS, math.ceil(im.height / SS) * SS
    canvas = Image.new("L", (w, h), 0)
    canvas.paste(im, (w - im.width, h - im.height))
    return quantise(canvas)


def dilate(mask, r):
    """A 1-bit image grown by a disc of radius r."""
    out = mask.copy()
    for dy in range(-r, r + 1):
        for dx in range(-r, r + 1):
            if (dx or dy) and dx * dx + dy * dy <= r * r + 1:
                out = ImageChops.lighter(out, ImageChops.offset(mask, dx, dy))
    return out


def title(text, face, box, tilt, r, shadow, lo=12, hi=72):
    """A title at the largest size that fits its box: (px, coverage, ring). Each word is lettered on its own and the
    words set side by side, right to left; a Ruq'ah face would otherwise stack them. Both planes are the size of
    the whole artwork, outline and shadow included."""
    sx, sy = shadow
    padl, padr, padt, padb = r + max(0, -sx), r + max(0, sx), r + max(0, -sy), r + max(0, sy)
    words = text.split(" ")
    for px in range(hi, lo - 1, -1):
        covs = [word_tilted(w, face, px, tilt) for w in words]
        gap = max(2, round(px * 0.16)) if len(words) > 1 else 0
        art = [(c.width + padl + padr, c.height + padt + padb) for c in covs]
        tw, th = sum(a[0] for a in art) + gap * (len(art) - 1), max(a[1] for a in art)
        if tw <= box[0] and th <= box[1]:
            break
    else:
        sys.exit(f"lettering: '{text}' does not fit {box[0]} x {box[1]} even at {lo} px")
    cov = Image.new("L", (tw, th), 0)
    x = tw
    for c, a in zip(covs, art):
        x -= a[0]
        cov.paste(c, (x + padl, th - a[1] + padt))
        x -= gap
    solid = cov.point(lambda v: 255 if v else 0)
    ring = dilate(solid, r)
    return px, cov, ring


def from_png(path, box, r):
    """A calligrapher's drawing in place of the typeface: white on black, scaled down to the box if larger."""
    im = Image.open(path).convert("L")
    im = im.crop(im.getbbox())
    room = (box[0] - 2 * r - 2, box[1] - 2 * r - 2)
    k = min(1.0, room[0] / im.width, room[1] / im.height)
    im = im.resize((max(1, round(im.width * k)), max(1, round(im.height * k))), Image.LANCZOS)
    cov = Image.new("L", (im.width + 2 * r + 2, im.height + 2 * r + 2), 0)
    cov.paste(im.point(lambda v: (v * 3 + 127) // 255), (r + 2, r))
    return 0, cov, dilate(cov.point(lambda v: 255 if v else 0), r)


def line(text, face, px, way={"direction": "rtl", "language": "ar"}):
    """A word set level at a fixed size: (coverage, baseline row). Words at one size share a baseline."""
    f = font(face, px)
    probe = ImageDraw.Draw(Image.new("L", (8, 8)))
    l, t, r, b = probe.textbbox((0, 0), text, font=f, anchor="rs", **way)
    up = math.ceil(-t / SS) * SS + SS
    down = math.ceil(max(b, 0) / SS) * SS + SS
    wide = math.ceil((r - l) / SS) * SS + 2 * SS
    im = Image.new("L", (wide, up + down), 0)
    ImageDraw.Draw(im).text((wide - SS - r, up), text, font=f, fill=255, anchor="rs", **way)
    cov = quantise(im)
    box = cov.getbbox()
    cov = cov.crop(box)
    return cov, up // SS - box[1]


def pack(cov, ring=None):
    """Rows padded to whole bytes: coverage at 2 bits a pixel, then the ring at 1 bit."""
    w, h = cov.size
    px = cov.load()
    out = bytearray()
    for y in range(h):
        for x0 in range(0, w, 4):
            b = 0
            for k in range(4):
                b = (b << 2) | (px[x0 + k, y] if x0 + k < w else 0)
            out.append(b)
    if ring is not None:
        rp = ring.load()
        for y in range(h):
            for x0 in range(0, w, 8):
                b = 0
                for k in range(8):
                    b = (b << 1) | (1 if x0 + k < w and rp[x0 + k, y] else 0)
                out.append(b)
    return bytes(out)


def main():
    if not features.check("raqm"):
        sys.exit("lettering: Pillow has no RAQM layout here, so Arabic cannot be shaped (install libraqm)")
    conf = tomllib.loads((LET / "words.toml").read_text(encoding="utf-8"))
    maqamat = tomllib.loads((ROOT / "assets" / "maqamat.toml").read_text(encoding="utf-8"))["maqam"]
    number, _, stage = (ROOT / "VERSION").read_text(encoding="utf-8").strip().partition("-")   # 0.9-beta: "0.9 beta"
    for some, beta in ((conf, "تجريبي"), (conf["english"], "beta")):
        some["labels"]["version_name"] = f"{number} {beta if stage == 'beta' else stage}".strip()
    voices = [tomllib.loads((ROOT / "assets" / "patches" / f"{n}.toml").read_text(encoding="utf-8"))["arabic"]
              for n in ("oud", "qanun", "ney", "kaman", "watariyat", "rababa", "jaras", "org")]
    tface, xface = conf["faces"]["title"], conf["faces"]["text"]
    tc = conf["title"]
    words, data, report, kept = [], bytearray(), [], {}

    def entry(name, cov, base=0, ring=None):
        rows = pack(cov, ring)
        if rows not in kept:                             # a word that is there already is kept once
            kept[rows] = len(data)
            data.extend(rows)
        return (name, kept[rows], cov.width, cov.height, base, 1 if ring is not None else 0)

    def add(name, cov, base=0, ring=None):
        words.append(entry(name, cov, base, ring))
        return len(words) - 1

    # the logotype: small for the label strip (plain), large for the power-on signature (with its ring)
    px, cov, _ = title(conf["logo"]["text"], tface, conf["logo"]["box"], tc["tilt"], 0, (0, 0), lo=8, hi=40)
    add("LW_LOGO", cov)
    report.append(("logo", px))
    px, cov, ring = title(conf["logo"]["text"], tface, conf["logo"]["big"], tc["tilt"], tc["outline"], tc["shadow"], hi=140)
    add("LW_LOGO_BIG", cov, 0, ring)
    add("LW_BYLINE", *line(conf["byline"]["text"], xface, conf["byline"]["size"]))
    add("LW_BOOT_VERSION", *line(conf["english"]["labels"]["version_name"], xface, 14, {"direction": "ltr", "language": "en"}))
    # the rhythm titles
    LEVEL.update(tc.get("level", {}))
    first_rhythm = len(words)
    for r in conf["rhythm"]:
        png = LET / f"{r['id']}.png"
        if png.exists():
            px, cov, ring = from_png(png, tc["box"], tc["outline"])
        else:
            px, cov, ring = title(r["text"], tface, tc["box"], tc["tilt"], tc["outline"], tc["shadow"])
        add(f"LW_RHYTHM_{r['id'].upper()}", cov, 0, ring)
        report.append((r["text"], px if px else "drawn"))
    # the second line: each maqam at the largest size that leaves room for the widest tonic beside it
    sizes, room = conf["line"]["sizes"], conf["line"]["room"]
    tonic_names = conf["tonic"]["names"]
    syll = sorted(set(tonic_names), key=tonic_names.index)
    ton = {s: {n: line(n, xface, s) for n in syll} for s in sizes}
    widest = {s: max(c.width for c, _ in ton[s].values()) for s in sizes}
    first_maqam, maqam_size = len(words), []
    for m in maqamat:
        for si, s in enumerate(sizes):
            cov, base = line(m["arabic"], xface, s)
            if cov.width + round(s * 0.3) + widest[s] + 9 <= room:
                break
        else:
            sys.exit(f"lettering: maqam '{m['arabic']}' does not fit the second line at any size")
        add(f"LW_MAQAM_{m['id'].upper()}", cov, base)
        maqam_size.append(si)
    first_tonic = len(words)
    for si, s in enumerate(sizes):
        for k, n in enumerate(syll):
            add(f"LW_TONIC_{si}_{k}", *ton[s][n])
    first_voice = len(words)
    for k, v in enumerate(voices):
        add(f"LW_VOICE_{k}", *line(v, xface, conf["badge"]["size"]))
    first_label = len(words)
    for key, text in conf["labels"].items():
        add(f"LW_{key.upper()}", *line(text, xface, conf["label"]["size"]))

    for r in conf["rhythm"]:                             # the English name under the Arabic title: nothing in Arabic
        words.append((f"LW_CAPTION_{r['id'].upper()}", 0, 0, 0, 0, 0))

    # the same words in English, under the same numbers; what is not said otherwise is the same drawing
    en, ltr, english, en_size = conf["english"], {"direction": "ltr", "language": "en"}, {w[0]: w for w in words}, []

    def put(name, cov, base=0, ring=None):
        english[name] = entry(name, cov, base, ring)
    for r in conf["rhythm"]:
        name, png = r["id"].upper(), LET / f"{r['id']}.png"
        if png.exists():
            px, cov, ring = from_png(png, en["title_box"], tc["outline"])
        else:
            px, cov, ring = title(r["text"], tface, en["title_box"], tc["tilt"], tc["outline"], tc["shadow"])
        put(f"LW_RHYTHM_{name}", cov, 0, ring)
        put(f"LW_CAPTION_{name}", *line(r["english"], xface, en["caption_size"], ltr))
    ton = {s: [line(n, xface, s, ltr) for n in en["notes"]] for s in sizes}
    for m in maqamat:
        for si, s in enumerate(sizes):
            cov, base = line(m["latin"], xface, s, ltr)
            if cov.width + round(s * 0.3) + max(c.width for c, _ in ton[s]) + 9 <= room:
                break
        else:
            sys.exit(f"lettering: maqam '{m['latin']}' does not fit the second line at any size")
        put(f"LW_MAQAM_{m['id'].upper()}", cov, base)
        en_size.append(si)
    for si, s in enumerate(sizes):
        for k, word in enumerate(ton[s]):
            put(f"LW_TONIC_{si}_{k}", *word)
    for k, v in enumerate(en["voices"]):
        for px in range(conf["badge"]["size"], 11, -1):
            cov, base = line(v, xface, px, ltr)
            if cov.width <= 48:
                break
        put(f"LW_VOICE_{k}", cov, base)
    if set(en["labels"]) != set(conf["labels"]):
        sys.exit(f"lettering: words in one language only: {sorted(set(en['labels']) ^ set(conf['labels']))}")
    for key, text in en["labels"].items():
        for px in range(conf["label"]["size"], 12, -1):
            cov, base = line(text, xface, px, ltr if text.isascii() else {"direction": "rtl", "language": "ar"})
            if cov.width <= en["label_room"] or key in en["wide"]:
                break
        else:
            report.append((text + " (wide)", cov.width))
        put(f"LW_{key.upper()}", cov, base)
    both = words + [(w[0] + "_EN",) + english[w[0]][1:] for w in words if english[w[0]] != w]

    if len(data) > BUDGET:
        sys.exit(f"lettering: {len(data)} bytes, over the {BUDGET} byte budget")

    s = "/* Generated by tools/lettering.py from assets/lettering/words.toml. Do not edit. */\n#pragma once\n#include <stdint.h>\n\n"
    s += "typedef struct {\n    uint32_t off;          /* into LW_DATA: the coverage rows (2 bits a pixel), then the ring rows (1 bit) */\n"
    s += "    uint8_t w, h;\n    int8_t base;           /* rows from the top to the baseline (words set level) */\n"
    s += "    uint8_t ring;          /* 1: a ring plane follows, for the outline and the shadow */\n} lw_t;\n\n"
    s += "enum {\n" + "".join(f"    {w[0]},\n" for w in words) + "    LW_COUNT\n};\n"
    s += f"#define LW_FIRST_RHYTHM {first_rhythm}\n#define LW_NRHYTHM {len(conf['rhythm'])}\n"
    s += f"#define LW_FIRST_MAQAM {first_maqam}\n#define LW_FIRST_TONIC {first_tonic}\n#define LW_NSYLLABLE {len(syll)}\n"
    s += f"#define LW_FIRST_VOICE {first_voice}\n#define LW_FIRST_LABEL {first_label}\n"
    s += f"#define LW_OUTLINE {tc['outline']}\n#define LW_SHADOW_X ({tc['shadow'][0]})\n#define LW_SHADOW_Y ({tc['shadow'][1]})\n"
    s += f"#define LW_FIRST_CAPTION LW_CAPTION_{conf['rhythm'][0]['id'].upper()}\n#define LW_BYTES {len(data)}u\n\n"
    s += "enum { LANG_EN, LANG_AR };\n#define LW LW_ALL[lw_lang]     /* the words in the language of the moment (ui/letter.c) */\n"
    s += "static const lw_t LW_ALL[2][LW_COUNT] = {\n" + "".join("    {\n" + "".join(
        f"        {{{w[1]}, {w[2]}, {w[3]}, {w[4]}, {w[5]}}},\n" for w in some) + "    },\n"
        for some in ([english[w[0]] for w in words], words)) + "};\n"
    s += "/* which size of tonic names sits beside each maqam */\n"
    s += "static const uint8_t LW_MAQAM_SIZE[2][" + str(len(maqamat)) + "] = {{" + ", ".join(map(str, en_size)) + "}, {" + ", ".join(map(str, maqam_size)) + "}};\n"
    s += "/* the syllable and the sign of each tonic, by pitch class from C: 0 none, 1 sharp, 2 flat */\n"
    s += "static const uint8_t LW_TONIC_SYLLABLE[12] = {" + ", ".join(str(syll.index(n)) for n in tonic_names) + "};\n"
    s += "static const uint8_t LW_TONIC_SIGN[12] = {" + ", ".join({"": "0", "#": "1", "b": "2"}[g] for g in conf["tonic"]["signs"]) + "};\n\n"
    s += f"static const uint8_t LW_DATA[{len(data)}] = {{\n"
    for i in range(0, len(data), 24):
        s += "    " + ",".join(str(b) for b in data[i:i + 24]) + ",\n"
    s += "};\n"
    out = ROOT / "app" / "data" / "lettering.h"
    out.parent.mkdir(parents=True, exist_ok=True)
    if not out.exists() or out.read_text(encoding="utf-8") != s:
        out.write_text(s, encoding="utf-8")

    (ROOT / "app" / "build").mkdir(exist_ok=True)
    sheet(both, bytes(data), ROOT / "app" / "build" / "lettering.png")
    print(f"lettering: {len(words)} words, {len(data)} bytes of {BUDGET} ({100 * len(data) // BUDGET} %)")
    print("lettering: title sizes  " + "  ".join(f"{t} {p}" for t, p in report))
    return 0


def unpack(data, w):
    """A word back from its packed bytes, as the firmware reads it: (coverage, ring or None)."""
    name, off, ww, hh, base, has_ring = w
    cov = Image.new("L", (ww, hh), 0)
    cp = cov.load()
    stride = (ww + 3) // 4
    for y in range(hh):
        for x in range(ww):
            cp[x, y] = (data[off + y * stride + x // 4] >> (6 - 2 * (x % 4))) & 3
    ring = None
    if has_ring:
        ring = Image.new("L", (ww, hh), 0)
        rp = ring.load()
        r0, rs = off + stride * hh, (ww + 7) // 8
        for y in range(hh):
            for x in range(ww):
                rp[x, y] = (data[r0 + y * rs + x // 8] >> (7 - x % 8)) & 1
    return cov, ring


def sheet(words, data, path):
    """Every word as the firmware will draw it, from the packed bytes: a check on the data, and a page to read."""
    ink, paper, card, shadow, fill = (26, 24, 20), (239, 233, 221), (240, 179, 35), (240, 179, 35), (228, 71, 43)
    cols, cw, ch = 4, 240, 96
    words = [w for w in words if w[2]]
    rows = (len(words) + cols - 1) // cols
    im = Image.new("RGB", (cols * cw, rows * ch), paper)
    px = im.load()
    for i, w in enumerate(words):
        cov, ring = unpack(data, w)
        x0, y0 = (i % cols) * cw + (cw - cov.width) // 2, (i // cols) * ch + (ch - cov.height) // 2
        bg = paper if ring is not None or w[0].startswith("LW_LOGO") else card
        fg = fill if ring is not None else ink
        ImageDraw.Draw(im).rectangle([(i % cols) * cw, (i // cols) * ch, (i % cols) * cw + cw - 2, (i // cols) * ch + ch - 2], fill=bg)
        cp, rp = cov.load(), ring.load() if ring is not None else None
        for y in range(cov.height):
            for x in range(cov.width):
                under = bg
                if rp is not None:
                    sx, sy = x + 2, y - 2
                    if 0 <= sx < cov.width and 0 <= sy < cov.height and rp[sx, sy]:
                        under = shadow
                    if rp[x, y]:
                        under = ink
                c = cp[x, y]
                px[x0 + x, y0 + y] = tuple((under[k] * (3 - c) + fg[k] * c) // 3 for k in range(3))
    path.parent.mkdir(parents=True, exist_ok=True)
    out = im.resize((im.width * 2, im.height * 2), Image.NEAREST)
    try:                                 # the same picture is left alone: another Pillow packs the same pixels into
        with Image.open(path) as old:    # other bytes, and the file would show as changed after every test run
            if old.size == out.size and old.convert("RGB").tobytes() == out.convert("RGB").tobytes():
                return
    except OSError:
        pass
    out.save(path)


if __name__ == "__main__":
    sys.exit(main())
