#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Budzah
"""Open the JALSA emulator, or the page that installs JALSA, in your browser.

    python3 serve.py

Both are web pages that must come through a local address: opening index.html by double-click does not work. This
serves the folder it sits in (or the folder named after it) on a port that is free, so it never stops with
"Address already in use", and opens the page: the emulator when the folder holds one, the installer when it holds
install/index.html. Leave the window open while you use the page; Ctrl+C stops it. Nothing is installed on this
computer and nothing leaves it. It needs Python 3 and nothing else.
"""
import functools
import http.server
import pathlib
import socketserver
import sys
import threading
import webbrowser


class Handler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map, ".wasm": "application/wasm", ".js": "text/javascript"}

    def end_headers(self):                    # a newer build in the same folder is shown at once, not an old copy
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def log_message(self, *args):
        pass


class Server(socketserver.ThreadingMixIn, socketserver.TCPServer):
    daemon_threads = True


def main():
    here = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else __file__).resolve()
    folder = here if here.is_dir() else here.parent
    if (folder / "emu" / "index.html").is_file():          # started from the folder above
        folder = folder / "emu"
    if (folder / "install" / "index.html").is_file():      # the install kit (tools/make_install_kit.py)
        page, what, then = "install/", "JALSA installer", "Read READ-ME-FIRST.txt before you press Install."
    elif (folder / "index.html").is_file() and (folder / "app.wasm").is_file():
        page, what, then = "", "JALSA emulator", "Press \"Switch on\" on the page."
    else:
        sys.exit(f"Nothing to open in {folder}: neither an emulator (index.html and app.wasm) nor install/index.html.")
    with Server(("127.0.0.1", 0), functools.partial(Handler, directory=str(folder))) as server:   # port 0: any free one
        url = f"http://localhost:{server.server_address[1]}/{page}"
        print(f"{what}: {url}\n{then} Keep this window open; Ctrl+C stops it.", flush=True)
        threading.Timer(0.5, webbrowser.open, (url,)).start()
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            print("\nStopped.")


if __name__ == "__main__":
    main()
