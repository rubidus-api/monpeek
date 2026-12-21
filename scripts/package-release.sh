#!/bin/sh
# Stage built monpeek.exe into dist/ and print its SHA-256 checksum.
# Usage: sh scripts/package-release.sh [dist-dir]
set -eu

root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
cd "$root"

DIST=${1:-dist}
EXE="$DIST/monpeek.exe"
BUILT=build-mingw/monpeek.exe

if [ -f "$BUILT" ]; then
    mkdir -p "$DIST"
    cp -f "$BUILT" "$EXE"
fi

[ -f "$EXE" ] || { echo "package-release: no $EXE and no $BUILT - build it first" >&2; exit 1; }

echo "package: OK $EXE"

sh scripts/verify-release.sh "$DIST"

echo
echo "--- checksum for the release notes ---"
printf 'monpeek.exe  SHA-256  %s\n' "$(sha256sum "$EXE" | cut -d' ' -f1)"
