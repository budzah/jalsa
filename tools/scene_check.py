#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Budzah
"""Compare the scenes the simulator drew with the drawing itself.

    python3 tools/scene_check.py SHOT_DIR

Every scene_ID_hHEAT_cCLAPS.png in SHOT_DIR (app/tests/screens.txt writes them) is a screenshot of the firmware.
Its window must be, pixel for pixel, what tools/scenes.py draws for that scene, intensity and number of clappers,
in one of the fire's phases. This checks the packing, the firmware's unpacking, the glow, the sprites and the seats.
"""
import pathlib
import re
import sys

from PIL import Image

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import scenes  # noqa: E402


def main():
    src = pathlib.Path(sys.argv[1])
    shots = sorted(src.glob("scene_*.png"))
    fails = 0
    if len(shots) < 8:
        print(f"FAIL  only {len(shots)} scene screenshots in {src}")
        fails += 1
    for path in shots:
        m = re.fullmatch(r"scene_([a-z_]+)_h(\d)_c(\d)", path.stem)
        scene = next((s for s in scenes.SCENES if m and s["id"] == m[1]), None)
        if not scene:
            print(f"FAIL  {path.name}: not a scene's name")
            fails += 1
            continue
        heat, claps = int(m[2]), int(m[3])
        raw = Image.open(path).convert("RGB").crop((0, scenes.Y0, scenes.W, scenes.Y1)).tobytes()
        got = [(raw[i] >> 3) << 11 | (raw[i + 1] >> 2) << 5 | (raw[i + 2] >> 3) for i in range(0, len(raw), 3)]
        pal = [scenes.rgb565(c) for c in scenes.palette(scene, heat)]
        best = None
        for phase in range(scenes.PHASES):
            want = [pal[c] for row in scenes.compose(scene, heat, claps, phase) for c in row]
            diff = sum(1 for a, b in zip(got, want) if a != b)
            best = diff if best is None else min(best, diff)
            if not diff:
                break
        if best:
            print(f"FAIL  {path.name}: {best} pixels differ from the drawing")
            fails += 1
        else:
            print(f"ok    {path.name}")
    print(f"scene_check: {'ok' if not fails else str(fails) + ' failed'}")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
