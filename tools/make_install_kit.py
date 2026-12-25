#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Budzah
"""Make the folder that installs a JALSA package on an FM-1 from this computer.

    python3 tools/make_install_kit.py PACKAGE.fwsc OUT_DIR [LABEL]

While JALSA is not on the Firmware Hub, the hub cannot install it: it installs only what it lists. The base has its
own installer page for a firmware's site (base/web/installer.html, the page its firmwares' players use),
and this fills it in for one package, so it runs from a folder on localhost:

    OUT_DIR/install/index.html   the installer (Chrome or Edge, over USB MIDI): Install, Back to the stock firmware,
                                 and the crash report
    OUT_DIR/firmware/            the package it writes
    OUT_DIR/licences/            the licences, and the credits and notices they ask to be passed on with it
    OUT_DIR/fonts/               the page's typeface
    OUT_DIR/serve.py             python3 serve.py opens the page
    OUT_DIR/READ-ME-FIRST.txt    the steps, and what to do when something goes wrong

The page is the base's, with the same fields its own site tool fills (base/tools/make_site.py); its foot names JALSA and
points to licences/. The offer
to replace the boot loader afterwards is left out: that writes the FM-1's boot area, and a first install should not.
"""
import hashlib
import json
import pathlib
import re
import shutil
import sys
import tomllib

ROOT = pathlib.Path(__file__).resolve().parent.parent
BASE = ROOT / "base"
sys.path.insert(0, str(BASE / "tools"))
from make_site import product_of, strip_module  # noqa: E402

READ_ME = """JALSA on your FM-1: read this first
====================================

This is {label}, identity {product}, built from commit {commit}.
The package is firmware/{name}
SHA-256 {sha}

JALSA 0.9 beta has been tested on a real FM-1. This package was also checked in simulation: it installed over the official V15 and
left the part that starts the FM-1 untouched.

BEFORE
1. Charge the FM-1.
2. Whatever you saved on the firmware that is on it now may be lost. Back it up first, with that firmware's own tool.
3. Download the official firmware, FM-1.fwsc, from m-vave.com/download (PC Firmware) and keep it. It is the way back.
4. Use Chrome or Edge, and plug the USB cable straight into the computer.

INSTALL
1. In Terminal: type  python3  and a space, drag serve.py into the window, press Enter. The installer page opens.
2. Switch the FM-1 on, connect it, press Install. The browser asks once to allow MIDI: allow it.
3. Do not unplug while it is writing. It takes about a minute. The FM-1 restarts into JALSA.

GOING BACK
On the same page: "Back to the stock firmware". Choose the FM-1.fwsc you downloaded and press its button.
The Firmware Hub (thefirmwarehub.com, "Back to official V15") does the same.

IF SOMETHING GOES WRONG
- The cable came out while writing: plug it in again, open the page again, press Install. It carries on.
- JALSA crashes while starting: after two tries it shows SAFE MODE, with USB on. Use "Back to the stock firmware",
  or install again.
- The screen stays dark: switch off, hold REC, switch on. The FM-1 goes to the chip's own update mode.
  The Firmware Hub's knowledge base also says: hold OCT- while switching on, then install V15 from the hub.
- Nothing above works: the chip's own boot loader cannot be erased by an update. A Mac can put the stock firmware
  back through it (the page links "recovering an FM-1 that won't start"), and the hub's knowledge base lists the
  tools: thefirmwarehub.com/kb
"""


def main(pkg, out, label="a development build"):
    pkg, out = pathlib.Path(pkg), pathlib.Path(out)
    conf = tomllib.loads((ROOT / "app" / "fm1.toml").read_text(encoding="utf-8"))
    raw = pkg.read_bytes()
    product = product_of(raw)
    if not product.startswith(conf["id_prefix"]) or re.fullmatch(r"FM-1_0\d\d", product):
        sys.exit(f"{pkg}: identity {product!r} is not JALSA's ({conf['id_prefix']}...)")
    if b"FELUCCA-LOADER-1" not in raw:
        sys.exit(f"{pkg}: no update loader in it")
    if out.exists():
        shutil.rmtree(out)
    for d in ("install", "firmware", "licences"):
        (out / d).mkdir(parents=True)
    name = pkg.name
    shutil.copy(pkg, out / "firmware" / name)
    for src, dst in ((ROOT / "LICENSE", "LICENSE-MPL-2.0.txt"), (ROOT / "CREDITS.md", "CREDITS.txt"), (BASE / "NOTICE", "NOTICE-platform.txt"),
                     (BASE / "bsp" / "NOTICE", "NOTICE-board-support.txt")):
        shutil.copy(src, out / "licences" / dst)     # JALSA's and the base's. The base's other
    # licence texts go with its own Bluetooth stack and its Link code (base/LICENSING.md); this build has neither
    shutil.copytree(BASE / "web" / "fonts", out / "fonts")
    html = (BASE / "web" / "installer.html").read_text(encoding="utf-8")
    foot = re.search(r'<p class="small">\{\{NAME\}\} is built on .*?\{\{CREDITS\}\}<br>', html, re.S)
    if not foot:
        sys.exit("base/web/installer.html: its foot has changed; look at it again")
    html = html.replace(foot[0], '<p class="small">JALSA by Budzah. Credits and licences: the licences folder beside this page.<br>')
    lib = "\n".join(strip_module((BASE / "web" / f).read_text(encoding="utf-8")) for f in ("fm1ports.js", "fm1pkg.js", "fm1ota.js"))
    meta = json.dumps({"version": label, "product": product, "pkg": "../firmware/" + name, "backup": False, "res": None, "boot": None})
    for mark in ("/*LIB*/", "/*META*/", "/*APP*/"):
        if html.count(mark) != 1:
            sys.exit(f"base/web/installer.html must contain {mark} once")
    repo = conf.get("repo", "")
    for key, val in (("RES", "{{NAME}}'s data"), ("RES_JA", "{{NAME}} のデータ"), ("NAME", conf["name"]), ("REPO", repo),
                     ("REPO_SHORT", re.sub(r"^https?://", "", repo)), ("LICENSE", conf.get("licence", "MPL-2.0")), ("CREDITS", "")):
        html = html.replace("{{" + key + "}}", val)
    (out / "install" / "index.html").write_text(html.replace("/*LIB*/", lib).replace("/*META*/", meta).replace("/*APP*/", "null"), encoding="utf-8")
    shutil.copy(ROOT / "tools" / "emu_serve.py", out / "serve.py")
    import os
    (out / "READ-ME-FIRST.txt").write_text(READ_ME.format(label=label, product=product, name=name, sha=hashlib.sha256(raw).hexdigest(),
                                                           commit=os.environ.get("GITHUB_SHA", "")[:12] or "a local build"), encoding="utf-8")
    print(f"install kit: {out}  ({name}, {len(raw)} bytes, identity {product})")


if __name__ == "__main__":
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    main(*sys.argv[1:])
