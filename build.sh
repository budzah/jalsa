#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Build JALSA with the base's build tool, from the repository's root.
#   ./build.sh                   the FM-1 package, a development build: app/build/jalsa.fwsc
#   ./build.sh --host            the host simulator: app/build/host/jalsa_host
#   ./build.sh --web             the browser emulator: app/build/emu/ (needs Emscripten)
#   ./build.sh --release 0.1-beta   a beta package; a suffix on the version marks it so
#   ./build.sh --release 1.0     a full release: refused while any placeholder remains (tools/release_check.py)
# PYTHON names the Python to use; otherwise the base's pinned one (base/.venv) when it is there, else python3.
set -e
cd "$(dirname "$0")"
if [ -z "${PYTHON:-}" ]; then
    PYTHON=python3
    [ -x base/.venv/bin/python ] && PYTHON=base/.venv/bin/python
fi
"$PYTHON" tools/release_check.py "$@"
log=$(mktemp)
st=$(mktemp)
trap 'rm -f "$log" "$st"' EXIT
{ "$PYTHON" base/tools/build.py app "$@" 2>&1 && echo 0 > "$st" || echo $? > "$st"; } | tee "$log"
status=$(cat "$st")
[ "$status" = 0 ] || exit "$status"
# The base only notes this; JALSA refuses it. The FM-1's processor now and then leaves a register one bit off when a
# 32 x 32 -> 64-bit multiply has a load beside it (base/bsp/docs/CPU.md), and a fixed-point engine is made of both.
if grep -q "64-bit multiplies inlined beside loads" "$log"; then
    echo "build.sh: stopped. The functions named in the line above multiply to 64 bits beside a load, which the" >&2
    echo "FM-1's processor faults on. Make each product in a helper that is never inlined (app/engine/fm.c shows how)," >&2
    echo "and divide by no constant there; or name the function under mul64_check_skip in app/fm1.toml, with the reason." >&2
    exit 1
fi
