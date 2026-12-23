#!/bin/sh
# Build, stage, and verify the MonPeek release executable in dist/.
# Usage: sh scripts/release.sh [dist-dir]
set -eu

root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
cd "$root"

DIST=${1:-dist}
VERSION=$(tr -d '\r\n' < VER.txt)

rm -rf "$DIST"

echo "release: $VERSION - build and package"
sh scripts/build-mingw.sh build-mingw
sh scripts/package-release.sh "$DIST"
sh scripts/verify-release.sh "$DIST"

echo
echo "release: $VERSION is ready in $DIST/"
ls -l "$DIST"
echo "release: upload $DIST/monpeek-$VERSION.exe with the checksum above"
