#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Refuse a full release while anything in JALSA is still a placeholder.

    python3 tools/release_check.py [build.sh's arguments]

Only `--release X.Y` with no suffix is a full release. A version with a suffix (0.1-beta) is a beta: it builds, and
this prints what is still a placeholder. Any other build passes without a word.
"""
import pathlib
import sys
import tomllib

ROOT = pathlib.Path(__file__).resolve().parent.parent


def placeholders():
    found = []
    for path in sorted((ROOT / "assets" / "patches").glob("*.toml")):
        if tomllib.loads(path.read_text(encoding="utf-8")).get("draft", True):
            found.append(f"voice {path.stem} is a draft (assets/patches/{path.name})")
    conf = tomllib.loads((ROOT / "app" / "fm1.toml").read_text(encoding="utf-8"))
    if conf.get("id_prefix", "FM-1_0") == "FM-1_0":
        found.append("the firmware identity is the base's default, FM-1_0 (app/fm1.toml id_prefix)")
    if "jalsa.invalid" in (ROOT / "app" / "words.tsv").read_text(encoding="utf-8"):
        found.append("the screen reader's word list has a placeholder address (app/words.tsv)")
    return found


def main(argv):
    if "--release" not in argv:
        return 0
    at = argv.index("--release")
    version = argv[at + 1] if at + 1 < len(argv) else ""
    said = (ROOT / "VERSION").read_text(encoding="utf-8").strip()
    if version != said:                      # the screen, the cheat sheet and the package have to say the same
        print(f"release_check: this is version {said} (VERSION), not {version}. Change VERSION first, run tools/lettering.py "
              "and tools/make_cheatsheet.sh, and commit.")
        return 1
    found = placeholders()
    if not found:
        return 0
    beta = "-" in version
    print(f"release_check: {len(found)} placeholder(s) in JALSA {version}:")
    for line in found:
        print(f"  - {line}")
    if beta:
        print("release_check: a beta version, so the build goes on")
        return 0
    print("release_check: a full release is refused until these are real. Use a beta version (for example 0.1-beta).")
    return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
