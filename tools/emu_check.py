#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Budzah
"""Open the built browser emulator in headless Chrome and check that it starts, draws and plays in tune.

    python3 tools/emu_check.py [EMU_DIR] [--chrome PATH] [--shot FILE.png]

EMU_DIR is the emulator as ./build.sh --web leaves it (default app/build/emu), or the emu folder of the
emulator a run on GitHub keeps. The check switches the emulator on, looks at the screen, selects the organ (one click
back from the first voice: a held tone with whole-number partials) and plays seven keys in the tuning the firmware
starts with, Bayati on D, where both E keys sound a quarter tone low. Each note's pitch is measured from the
page's own audio and must be within 0.1 cents. Then it presses PLAY on each of the nine tapes: the rhythm must be
heard, stroke after stroke, and be silent again when PLAY is pressed once more.

Needs Python with numpy and playwright (pip install numpy playwright) and a Chrome or Chromium on this computer.
Not part of ./run_tests.sh: the simulator's tests need no browser, and this one does.
"""
import argparse
import functools
import http.server
import math
import pathlib
import shutil
import socketserver
import sys
import threading

ROOT = pathlib.Path(__file__).resolve().parent.parent

# (index among the white keys, MIDI note, cents the tuning adds, name): Bayati on D lowers E and nothing else white
NOTES = [(0, 53, 0, "F3"), (5, 62, 0, "D4, the tonic"), (6, 64, -50, "E4, a quarter tone low"), (8, 67, 0, "G4"),
         (9, 69, 0, "A4"), (13, 76, -50, "E5, a quarter tone low"), (15, 79, 0, "G5")]
TOLERANCE_CENTS = 0.1

# The page's top-level `gain` is the node before the loudspeaker. An analyser on it sees what would be heard.
ANALYSER = """() => {
  if (!window.__check) { window.__check = gain.context.createAnalyser(); window.__check.fftSize = 32768;
                         window.__check.smoothingTimeConstant = 0; gain.connect(window.__check); }
  const buf = new Float32Array(32768);
  window.__check.getFloatTimeDomainData(buf);
  return { samples: Array.from(buf), rate: gain.context.sampleRate, state: gain.context.state };
}"""
SCREEN_COLOURS = """() => {
  const c = document.getElementById('screen'), d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data, seen = new Set();
  for (let i = 0; i < d.length; i += 4) seen.add(d[i] << 16 | d[i + 1] << 8 | d[i + 2]);
  return seen.size;
}"""


def fundamental(samples, rate, near):
    """The frequency within 130 cents of `near` whose first six harmonics carry the most energy, to 0.01 cents."""
    import numpy as np
    x = np.asarray(samples, dtype=np.float64)
    size = 1 << 20
    spectrum = np.abs(np.fft.rfft(x * np.hanning(len(x)), size))

    def energy(f):
        return sum(spectrum[int(round(f * h * size / rate))] for h in range(1, 7) if f * h < rate / 2)

    coarse = near * 2 ** (np.arange(-130, 131) / 1200.0)
    best = coarse[int(np.argmax([energy(f) for f in coarse]))]
    fine = best * 2 ** (np.arange(-100, 101) / 100.0 / 1200.0)
    return float(fine[int(np.argmax([energy(f) for f in fine]))])


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("emu", nargs="?", default=str(ROOT / "app" / "build" / "emu"))
    ap.add_argument("--chrome", default=None, help="the browser to run; otherwise the first Chrome or Chromium found")
    ap.add_argument("--shot", default=None, help="save the emulator's page as a PNG")
    a = ap.parse_args()
    emu = pathlib.Path(a.emu).resolve()
    if not (emu / "index.html").is_file() or not (emu / "app.wasm").is_file():
        sys.exit(f"emu_check: no built emulator in {emu} (./build.sh --web makes app/build/emu)")
    chrome = a.chrome or next((p for p in map(shutil.which, ("google-chrome", "chromium", "chromium-browser", "chrome")) if p), None)
    if not chrome:
        sys.exit("emu_check: no Chrome or Chromium found; name one with --chrome")
    try:
        import numpy as np
        from playwright.sync_api import sync_playwright
    except ImportError as e:
        sys.exit(f"emu_check: {e}. Install with: pip install numpy playwright")

    class Handler(http.server.SimpleHTTPRequestHandler):
        extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map, ".wasm": "application/wasm", ".js": "text/javascript"}

        def log_message(self, *args):
            pass

    server = socketserver.TCPServer(("127.0.0.1", 0), functools.partial(Handler, directory=str(emu)))
    threading.Thread(target=server.serve_forever, daemon=True).start()

    fails, errors = 0, []

    def say(ok, text):
        nonlocal fails
        fails += 0 if ok else 1
        print(("ok    " if ok else "FAIL  ") + text)

    with sync_playwright() as pw:
        browser = pw.chromium.launch(executable_path=chrome, headless=True,
                                     args=["--autoplay-policy=no-user-gesture-required", "--no-sandbox"])
        page = browser.new_page(viewport={"width": 1100, "height": 900})
        page.on("pageerror", lambda e: errors.append(str(e)[:200]))
        page.goto(f"http://127.0.0.1:{server.server_address[1]}/index.html")
        page.click("#go")
        try:
            page.wait_for_function("() => document.getElementById('start').hidden", timeout=20000)
            started = True
        except Exception:
            started = False
        say(started, "the emulator switches on" + ("" if started else ": " + page.inner_text("#status")[:120]))
        if started:
            page.wait_for_timeout(800)
            first = page.evaluate(ANALYSER)                      # makes the analyser now, so it is full before the first note
            say(first["state"] == "running" and first["rate"] == 44100, f"audio runs at {first['rate']} Hz ({first['state']})")
            colours = page.evaluate(SCREEN_COLOURS)
            say(colours >= 8, f"the screen is drawn ({colours} colours)")
            say(max(abs(v) for v in first["samples"]) == 0.0, "silent before a key is played")
            page.locator('#controls [aria-label^="FX"]').focus()        # dry, for the pitches: the tape's flutter off
            page.keyboard.press("Space")
            page.locator('#controls [aria-label="PRESETS"]').focus()
            page.keyboard.press("ArrowLeft")
            page.wait_for_timeout(500)
            white = page.locator('#controls [role=group][aria-label="White keys"] .hit')
            say(white.count() == 16, f"the panel has {white.count()} white keys")
            for index, note, cents, name in NOTES:
                white.nth(index).focus()
                page.keyboard.down("Space")
                page.wait_for_timeout(1300)
                got = page.evaluate(ANALYSER)
                page.keyboard.up("Space")
                page.wait_for_timeout(900)
                want = 440.0 * 2 ** ((note - 69 + cents / 100.0) / 12.0)
                peak = float(np.max(np.abs(got["samples"])))
                if peak <= 0.0:
                    say(False, f"{name}: no sound")
                    continue
                hz = fundamental(got["samples"], got["rate"], want)
                off = 1200.0 * math.log2(hz / want)
                say(abs(off) <= TOLERANCE_CENTS, f"{name}: {hz:.3f} Hz, {off:+.2f} cents from {want:.3f} Hz")
            page.locator('#controls [aria-label^="FX"]').focus()        # and the effects back, for the band
            page.keyboard.press("Space")
            for tape in ("Samri", "Khobeiti", "Dosari", "Gulf rumba", "Sawt Arabi", "Sawt Shami", "Adani", "Khaliji", "Dag Alzeer"):
                page.locator('#controls [aria-label^="PLAY"]').focus()
                page.keyboard.press("Space")
                strokes, peak = 0, 0.0
                for _ in range(4):        # three seconds of it, in pieces of 0.74 s: the slowest, Sawt Arabi, has four strokes in 3 s
                    page.wait_for_timeout(745)
                    got = page.evaluate(ANALYSER)
                    x = np.asarray(got["samples"])
                    peak = max(peak, float(np.max(np.abs(x))))
                    e = np.sqrt(np.mean(x[: len(x) // 441 * 441].reshape(-1, 441) ** 2, axis=1))      # 10 ms steps
                    up = [i for i in range(2, len(e)) if e[i] > 0.012 and e[i] > 1.7 * min(e[i - 1], e[i - 2])]
                    strokes += sum(1 for k, i in enumerate(up) if k == 0 or i - up[k - 1] > 4)
                if a.shot and tape == "Samri":
                    page.screenshot(path=a.shot)
                page.locator('#controls [aria-label^="PLAY"]').focus()
                page.keyboard.press("Space")
                page.wait_for_timeout(4200)               # (the echo and the room end first)
                rest = float(np.max(np.abs(np.asarray(page.evaluate(ANALYSER)["samples"]))))
                say(strokes >= 3 and 0.05 < peak < 0.95 and rest < 0.003,
                    f"{tape}: PLAY starts it ({strokes} strokes heard in 3 s, peak {peak:.2f}) and stops it ({rest:.4f} after)")
                page.locator('#controls [aria-label^="SELECT"]').focus()
                page.keyboard.press("ArrowRight")
                page.wait_for_timeout(200)
        say(not errors, "no script errors on the page" + ("" if not errors else ": " + "; ".join(errors[:3])))
        browser.close()
    server.shutdown()
    print(f"emu_check: {'ok' if not fails else str(fails) + ' failed'}")
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
