#!/bin/sh
# Cross-build verification for MonPeek on a Linux host with mingw-w64.
# Usage: sh scripts/build-mingw.sh [output-dir]
set -eu

CROSS=${CROSS:-x86_64-w64-mingw32}
OUT=${1:-build-mingw}

root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
cd "$root"

make CROSS="$CROSS-" OUT="$OUT" release
make CROSS="$CROSS-" OUT="$OUT" test-compile

if command -v wine >/dev/null 2>&1; then
    for t in tests/*.c; do
        n=$(basename "$t" .c)
        wine "$OUT/$n.exe" >/dev/null && echo "test run (wine): OK $n"
    done
fi

make OUT="$OUT" test-host
make OUT="$OUT" test-san
