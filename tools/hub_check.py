#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Budzah
"""Check JALSA against what the Firmware Hub's submission page asks, as far as a script can.

    python3 tools/hub_check.py [TEST_OUTPUT_DIR]

TEST_OUTPUT_DIR is the folder a test run writes into (./run_tests.sh passes its own). Nothing in it counts as the
firmware's: the voices test leaves eight WAV recordings there, and on GitHub that folder is inside the checkout.

The page is https://thefirmwarehub.com/submit/ . Checked here: fmhub.json's keys and limits,
the card's picture, the sounds line, the identity, the licence, and the page's main hardware warning: an FM-1 sold
since autumn 2026 has another flash chip (UC25HQ80, JEDEC 0xB36014) than the first ones (Puya P25Q80, 0x856014), and
a firmware that knows only the first keeps its saves in RAM there. What no script can check is listed at the end:
those need a real FM-1 and the page itself.
"""
import json
import pathlib
import re
import subprocess
import sys
import tomllib

ROOT = pathlib.Path(__file__).resolve().parent.parent
KINDS = {"synth", "groove", "drums", "chords", "tracker", "other"}
SOUND_FILES = {".wav", ".aif", ".aiff", ".flac", ".mp3", ".ogg", ".syx", ".sf2"}
CHIPS = ("856014", "B36014")
fails = 0


def say(ok, text):
    global fails
    fails += 0 if ok else 1
    print(("ok    " if ok else "FAIL  ") + text)


SKIP = []                                 # folders whose files are a test run's output, not the firmware's


def own_files():
    """the repository's own files: what git tracks, less any test output folder; from a copy without git, everything
    outside the base, the build folders and the test output folder"""
    def mine(p):
        return p.is_file() and not any(p.resolve().is_relative_to(d) for d in SKIP)
    try:
        names = subprocess.run(["git", "-C", str(ROOT), "ls-files"], capture_output=True, text=True, check=True).stdout.split("\n")
        return [ROOT / n for n in names if n and not n.startswith("base/") and mine(ROOT / n)]
    except (OSError, subprocess.CalledProcessError):
        return [p for p in ROOT.rglob("*") if mine(p) and p.relative_to(ROOT).parts[0] not in ("base", "build", "out", ".git")
                and p.relative_to(ROOT).parts[:2] != ("app", "build")]


def main():
    SKIP.extend(pathlib.Path(a).resolve() for a in sys.argv[1:])
    hub = json.loads((ROOT / "fmhub.json").read_text(encoding="utf-8"))
    conf = tomllib.loads((ROOT / "app" / "fm1.toml").read_text(encoding="utf-8"))

    what = hub.get("what", "")
    say(0 < len(what) <= 300, f"fmhub.json what: {len(what)} characters of 300")
    say(not re.search(r"https?://|www\.|<[a-zA-Z/]", what), "fmhub.json what: plain text, no link or markup")
    say(len(hub.get("author", "")) <= 60 and len(hub.get("displayname", "")) <= 40, "fmhub.json author and displayname within 60 and 40 characters")
    kinds = hub.get("kinds")
    kinds = kinds if isinstance(kinds, list) else [kinds]
    say(bool(kinds) and set(kinds) <= KINDS, f"fmhub.json kinds: {', '.join(map(str, kinds))}")
    colour = hub.get("color", "#808080")
    ok = bool(re.fullmatch(r"#[0-9A-Fa-f]{6}", colour))
    light = max(int(colour[i:i + 2], 16) for i in (1, 3, 5)) if ok else 0
    say(ok and light >= 96, f"fmhub.json color {colour}: #RRGGBB and not very dark")
    for key in ("play", "editor", "cheat", "video"):
        if key in hub:
            say(str(hub[key]).startswith("https://"), f"fmhub.json {key} is an https address")
    if "verify" in hub:
        say(bool(re.fullmatch(r"hub-[0-9a-f]{8}", hub["verify"])), "fmhub.json verify has the form hub-xxxxxxxx")

    image = ROOT / hub.get("image", "")
    if "image" in hub:
        from PIL import Image
        good = image.is_file() and image.suffix.lower() in (".png", ".webp", ".jpg", ".jpeg")
        size = Image.open(image).size if good else (0, 0)
        say(good and size[0] == size[1] and 240 <= size[0] <= 1024 and image.stat().st_size <= 300 * 1024,
            f"the card's picture {hub['image']}: {size[0]} x {size[1]}, {image.stat().st_size // 1024 if good else 0} KB (square, 240 to 1024, 300 KB at most)")

    sounds = [p for p in own_files() if p.suffix.lower() in SOUND_FILES]
    line = hub.get("sounds")
    form = line in ("none", "own") or bool(re.match(r"(own|CC0|public domain|licensed): .+", str(line)))
    say(line is not None and form and not (sounds and line == "none"),
        f"fmhub.json sounds: {line!r}, with {len(sounds)} sound file(s) in the repository")

    prefix = conf.get("id_prefix", "FM-1_0")
    say(bool(re.fullmatch(r"FM-1_\d{3,}", prefix)) and prefix not in ("FM-1_015", "FM-1_900"),
        f"the identity {prefix} is JALSA's own form (no default, and not the official V15's)")
    licence = conf.get("licence", "")
    say(licence in ("MPL-2.0", "GPL-3.0-only", "GPL-3.0-or-later") and (ROOT / "LICENSE").is_file(), f"an open licence, {licence}, with its text in LICENSE")
    say((ROOT / ".github" / "workflows" / "release.yml").is_file(), "a release workflow that attaches the .fwsc to a GitHub release")

    # what the screen, the readme and the credits say
    version = (ROOT / "VERSION").read_text(encoding="utf-8").strip()
    say(bool(re.fullmatch(r"\d{1,2}\.\d{1,2}(\.\d{1,2})?(-[A-Za-z0-9]+)?", version)), f"VERSION {version}: a form a release can have")
    readme = (ROOT / "README.md").read_text(encoding="utf-8")
    say(version.replace("-", " ") in readme, "README.md names this version")
    say("back up" in readme.lower() and "saves" in readme, "README.md says what happens to what is saved on the FM-1")
    say(all(n in str(line) for n in ("Versilian Community Sample Library", "VSCO 2")) and "VSCO-2-CE" in (ROOT / "CREDITS.md").read_text(encoding="utf-8"),
        "both sources of the recorded drums are named, in fmhub.json and CREDITS.md")

    # the two flash chips
    accept = (ROOT / "base" / "device" / "fm1_flash_ok.h").read_text(encoding="utf-8")
    say(all("0x" + c + "u" in accept for c in CHIPS), "the base's storage accepts both flash chips, 0x856014 and 0xB36014 (base/device/fm1_flash_ok.h)")
    loader = "".join(p.read_text(encoding="utf-8", errors="replace") for p in (ROOT / "base" / "bsp" / "loader").glob("*.[chS]"))
    say(not re.search(r"0x856014|ldr_flash_known", loader), "the update loader does not refuse a flash chip by its ID (base/bsp/loader)")
    mine = [p for p in own_files() if p.suffix in (".c", ".h") and re.search(r"856014|B36014|jedec", p.read_text(encoding="utf-8", errors="replace"), re.I)]
    say(not mine, "JALSA's own code never asks which flash chip it is on" + ("" if not mine else ": " + ", ".join(str(p.relative_to(ROOT)) for p in mine)))
    say(conf.get("lcd_panel", True) is not False, "the panel's full setup is on, which the newer FM-1's screen needs for its colours (fm1.toml lcd_panel)")
    fw = json.loads((ROOT / "firmware.json").read_text(encoding="utf-8"))
    say(sorted(fw.get("hardware", {}).get("flash", [])) == sorted(CHIPS), "firmware.json names both chips as supported")

    print("\nNot checkable here, and to be done by hand:")
    for line in ("the repository is public, with the complete source",
                 "a GitHub release with the .fwsc attached",
                 "installed on a real FM-1 from V15 and from another firmware, and left again; on both chips if possible",
                 "the confirmation link in the hub's mail opened, and its verify code in fmhub.json"):
        print("  - " + line)
    print(f"hub_check: {'ok' if not fails else str(fails) + ' failed'}")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
