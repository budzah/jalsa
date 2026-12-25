#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Join the simulator's screenshots into one contact sheet for review.

    python3 tools/contact_sheet.py SHOT_DIR home.png

Every tape_*.png in SHOT_DIR, in name order, four to a row at twice size.
"""
import pathlib
import sys

from PIL import Image


def main():
    src, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
    shots = sorted(src.glob("tape_*.png"))
    if not shots:
        sys.exit(f"contact_sheet: no tape_*.png in {src}")
    k, gap, cols = 2, 12, 4
    rows = (len(shots) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * 240 * k + (cols + 1) * gap, rows * 240 * k + (rows + 1) * gap), (26, 24, 20))
    for i, p in enumerate(shots):
        im = Image.open(p).convert("RGB").resize((240 * k, 240 * k), Image.NEAREST)
        sheet.paste(im, (gap + (i % cols) * (240 * k + gap), gap + (i // cols) * (240 * k + gap)))
    out.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(out)
    print(f"contact_sheet: {len(shots)} screens -> {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
