#!/bin/sh
# Verify that dist/monpeek.exe exists, is non-empty, and carries VER.txt.
# Usage: sh scripts/verify-release.sh [dist-dir]
set -e

root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
cd "$root"

DIST=${1:-dist}
VERSION=$(tr -d '\r\n' < VER.txt)
EXE="$DIST/monpeek.exe"

fail() {
    echo "verify-release: $1" >&2
    exit 1
}

[ -f "$EXE" ] || fail "no $EXE - the built exe is what a release publishes"
[ -s "$EXE" ] || fail "$EXE is empty"

if command -v python3 >/dev/null 2>&1; then
    python3 -c 'import sys
exe, version = sys.argv[1], sys.argv[2]
with open(exe, "rb") as f:
    if version.encode("utf-16-le") not in f.read():
        sys.exit("verify-release: %s does not carry %s - rebuild it" % (exe, version))' "$EXE" "$VERSION" || exit 1
fi

echo "verify: OK $EXE ($(( ($(wc -c < "$EXE") + 1023) / 1024 )) KB, $VERSION)"
