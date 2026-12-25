#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# JALSA's tests, from the repository's root. No hardware and no device toolchain: a C compiler, and Python 3.11 or
# later with Pillow (built with RAQM, for the Arabic lettering).
#   ./run_tests.sh [OUT_DIR]
# It regenerates the data, builds the host simulator, then runs the stand-alone checks (app/tests/*_check.c), the
# simulator scripts (app/tests/*.txt), the scenes against their drawing and the hub's checklist. Every line must say ok.
set -e
cd "$(dirname "$0")"
OUT="${1:-build/tests}"
mkdir -p "$OUT"
# PYTHON names the Python to use; otherwise the base's pinned one (base/.venv) when it is there, else python3
if [ -z "${PYTHON:-}" ]; then
    PYTHON=python3
    [ -x base/.venv/bin/python ] && PYTHON=base/.venv/bin/python
fi
"$PYTHON" tools/gen_data.py
"$PYTHON" tools/lettering.py > "$OUT/lettering.log"
"$PYTHON" tools/scenes.py > "$OUT/scenes.log"
if ! "$PYTHON" base/tools/build.py app --host > "$OUT/build.log" 2>&1; then
    echo "FAIL  the simulator did not build (see $OUT/build.log)"
    exit 1
fi
fail=0
for c in app/tests/*_check.c; do
    n=$(basename "$c" .c)
    if cc -O2 -std=c99 -Wall -Wextra -Werror -Wno-unused-function -o "$OUT/$n" "$c" -lm > "$OUT/$n.log" 2>&1 &&
       "$OUT/$n" >> "$OUT/$n.log" 2>&1; then
        echo "ok    $n  ($(sed -n 's/^.*: \([0-9][0-9]*\) checks.*/\1/p' "$OUT/$n.log") checks)"
    else
        echo "FAIL  $n  (see $OUT/$n.log)"
        fail=1
    fi
done
H=app/build/host/jalsa_host
for t in app/tests/*.txt; do
    n=$(basename "$t" .txt)
    if "$H" "$t" "$OUT" > "$OUT/$n.log" 2>&1; then
        echo "ok    $n  ($(grep -c '^ *ok ' "$OUT/$n.log") checks)"
    else
        echo "FAIL  $n  (see $OUT/$n.log)"
        fail=1
    fi
done
# the scenes the simulator drew, against the drawing itself
if "$PYTHON" tools/scene_check.py "$OUT" > "$OUT/scene_check.log" 2>&1; then
    echo "ok    scene_check  ($(grep -c '^ok ' "$OUT/scene_check.log") checks)"
else
    echo "FAIL  scene_check  (see $OUT/scene_check.log)"
    fail=1
fi
# what the hub's submission page asks, as far as a script can check it
if "$PYTHON" tools/hub_check.py "$OUT" > "$OUT/hub_check.log" 2>&1; then
    echo "ok    hub_check  ($(grep -c '^ok ' "$OUT/hub_check.log") checks)"
else
    echo "FAIL  hub_check  (see $OUT/hub_check.log)"
    fail=1
fi
exit $fail
