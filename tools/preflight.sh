#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Rehearse an install of a JALSA package in simulation, before it goes near an FM-1.
#   tools/preflight.sh PACKAGE.fwsc [OFFICIAL_V15.fwsc]
# The base's own host tests are run on the real package file, with a simulated flash chip:
#   1. a running firmware's updater reads the package and stages its update loader (base/tests/ota_test.c):
#      nothing is written outside the staging area, and nothing is kept unless the host says it is done
#   2. with the official V15 (M-VAVE's FM-1_015.fwsc, checked by its SHA-256): the update loader writes the package
#      over a flash that holds V15 (base/tests/ldr_test.c): the app area equals the package, the boot area below
#      0x4000 is untouched, and nothing is written outside the allowed windows; and the way back, the updater
#      staging V15 again (ota_test.c with the stock file)
# It proves the package is well made. It does not prove the firmware runs: only an FM-1 can.
set -eu
cd "$(dirname "$0")/.."
pkg=$1
stock=${2:-}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cc -o "$tmp/ota_test" base/tests/ota_test.c
cc -o "$tmp/ldr_test" base/tests/ldr_test.c
echo "== the updater stages the package's loader"
"$tmp/ota_test" "$pkg"
if [ -n "$stock" ]; then
    want=db1642b2b6fa5c2cccb11ffd13878068bb28601678d3644049f99dc40e7edb8a
    got=$(sha256sum "$stock" | cut -c1-64)
    [ "$got" = "$want" ] || { echo "preflight: $stock is not M-VAVE's FM-1 V15 (SHA-256 $got)"; exit 1; }
    echo "== the loader writes the package over the official V15"
    "$tmp/ldr_test" "$stock" "$pkg"
    echo "== the way back: the updater stages the official V15"
    "$tmp/ota_test" "$pkg" base/web/m-bootloader/fm1-uboot-*.fwsc "$stock"
else
    echo "preflight: no official V15 given, so the install over it was not rehearsed"
fi
echo "preflight: ok"
