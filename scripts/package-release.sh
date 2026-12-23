#!/bin/sh
# Stage the built monpeek.exe as dist/monpeek-<version>.exe and print its SHA-256 checksum.
# Usage: sh scripts/package-release.sh [dist-dir]
set -eu

root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
cd "$root"

DIST=${1:-dist}
VERSION=$(tr -d '\r\n' < VER.txt)
EXE="$DIST/monpeek-$VERSION.exe"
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
printf '%s  SHA-256  %s\n' "$(basename "$EXE")" "$(sha256sum "$EXE" | cut -d' ' -f1)"
