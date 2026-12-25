#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""JALSA's flash and RAM against its budget.

    python3 tools/budget.py [app/build/sizes.json]

What any machine can measure is measured: the data the build generates, and the engine's static RAM, by compiling
a few lines against the same headers. The firmware's whole size and RAM come from the device build, which writes
them to app/build/sizes.json; without that file (no JieLi toolchain) those rows say so instead of guessing.
"""
import json
import pathlib
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
BUDGET = [("Code, base included", 300), ("Percussion one-shots", 190), ("Lettering, two languages", 90),
          ("Scenes and other art", 50), ("Patches, rhythms, maqamat", 20), ("Kept free", 31)]
PROBE = r'''
#include <stdio.h>
#include "app/engine/engine.c"
#define lw_lang 0
#include "app/data/lettering.h"
#include "app/data/scenes.h"
int main(void)
{
    printf("lettering %u\n", (unsigned)(sizeof LW_DATA + sizeof LW_ALL + sizeof LW_MAQAM_SIZE + sizeof LW_TONIC_SYLLABLE + sizeof LW_TONIC_SIGN));
    printf("scenes %u\n", (unsigned)(sizeof SC_BG + sizeof SC_BG_ROW + sizeof SC_PAL + sizeof SC_GLOW_DATA + sizeof SC_SPR + sizeof SC_GLOW + sizeof SC_FIRE + sizeof SC_LAMP + sizeof SC_CLAP));
    printf("data %u\n", (unsigned)(sizeof PATCHES + sizeof MAQAMAT + sizeof RHYTHMS + sizeof RHY_STEPS + sizeof STRINGS + sizeof STR_NOTE + sizeof STR_PLUCK));
    printf("kit %u\n", (unsigned)(sizeof KIT_PCM + sizeof KIT_TAKE + sizeof KIT_LIN));
    printf("tables %u\n", (unsigned)(sizeof JT_SINE + sizeof JT_EXP2 + sizeof JT_LEVEL + sizeof JT_DECAY + sizeof JT_ATTACK));
    printf("ram %u\n", (unsigned)(sizeof voices + sizeof evq + sizeof lim_dly + 2 * sizeof(tuning_t) + sizeof drums + sizeof bass + sizeof rh));
    return 0;
}
'''


def main():
    with tempfile.TemporaryDirectory() as d:
        src, exe = pathlib.Path(d) / "probe.c", pathlib.Path(d) / "probe"
        src.write_text(PROBE)
        subprocess.run(["cc", "-std=c99", "-w", f"-I{ROOT}", "-o", str(exe), str(src), "-lm"], check=True)
        got = dict(line.split() for line in subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.splitlines())
    used = {"Lettering, two languages": int(got["lettering"]), "Patches, rhythms, maqamat": int(got["data"]),
            "Percussion one-shots": int(got["kit"]), "Scenes and other art": int(got["scenes"])}
    sizes = json.loads(pathlib.Path(sys.argv[1]).read_text()) if len(sys.argv) > 1 else None
    data = sum(used.values())
    print(f"{'Item':28s} {'Budget':>8s} {'Used':>10s}")
    for name, kb in BUDGET:
        if name in used:
            print(f"{name:28s} {kb:6d} KB {used[name] / 1024:7.1f} KB")
        elif name == "Code, base included" and sizes:
            print(f"{name:28s} {kb:6d} KB {(sizes['flash'] - data) / 1024:7.1f} KB   (the image less the data below)")
        elif name == "Code, base included":
            print(f"{name:28s} {kb:6d} KB    pending   (needs the device build: app/build/sizes.json)")
        elif sizes:
            print(f"{name:28s} {kb:6d} KB {(sizes['app_slot'] - sizes['flash']) / 1024:7.1f} KB   (the slot less the image)")
        else:
            print(f"{name:28s} {kb:6d} KB")
    print(f"\nThe engine's tables (in the code's share): {int(got['tables']) / 1024:.1f} KB")
    print(f"The engine's static RAM: {int(got['ram']) / 1024:.1f} KB; the canvas takes 50.6 KB of the pool")
    if sizes:
        print(f"The whole firmware: {sizes['flash'] / 1024:.1f} KB of the {sizes['app_slot'] / 1024:.0f} KB app slot; "
              f"static RAM {sizes['ram'] / 1024:.1f} KB, pool {sizes['pool'] / 1024:.1f} KB, RAM code {sizes['ramtext'] / 1024:.1f} KB")
    else:
        print("Flash and RAM of the whole firmware: pending the device build.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
