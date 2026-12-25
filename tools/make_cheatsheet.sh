#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Print docs/cheatsheet/index.html to docs/CHEATSHEET.pdf, three A4 pages, with Chrome (CHROME names it). Run by hand
# after a change to the controls (docs/CONTROLS.md) or to VERSION.
set -eu
cd "$(dirname "$0")/.."
v=$(tr - ' ' < VERSION)
page=docs/cheatsheet/.print.html
trap 'rm -f "$page"' EXIT
sed "s/VERSION_HERE/$v/" docs/cheatsheet/index.html > "$page"
"${CHROME:-google-chrome}" --headless --no-sandbox --disable-gpu --no-pdf-header-footer --print-to-pdf=docs/CHEATSHEET.pdf "file://$PWD/$page" 2>/dev/null
