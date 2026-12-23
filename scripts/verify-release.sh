#!/bin/sh
# Verify that dist/monpeek-<version>.exe exists, carries VER.txt, enables PE mitigations
# (HIGH_ENTROPY_VA | DYNAMIC_BASE | NX_COMPAT), and imports only the allowed
# non-network system DLLs.
# Usage: sh scripts/verify-release.sh [dist-dir]
set -eu

root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
cd "$root"

DIST=${1:-dist}
VERSION=$(tr -d '\r\n' < VER.txt)
EXE="$DIST/monpeek-$VERSION.exe"

fail() {
    echo "verify-release: $1" >&2
    exit 1
}

[ -f "$EXE" ] || fail "no $EXE - the built exe is what a release publishes"
[ -s "$EXE" ] || fail "$EXE is empty"

if command -v python3 >/dev/null 2>&1; then
    python3 - "$EXE" "$VERSION" <<'PY' || exit 1
import struct, sys

exe, version = sys.argv[1], sys.argv[2]
data = open(exe, "rb").read()
if version.encode("utf-16-le") not in data:
    sys.exit(f"verify-release: {exe} does not carry {version} - rebuild it")

if data[:2] != b"MZ" or len(data) < 0x40:
    sys.exit(f"verify-release: {exe} is not a valid PE file")
e_lfanew = struct.unpack_from("<I", data, 0x3C)[0]
if data[e_lfanew:e_lfanew + 4] != b"PE\x00\x00":
    sys.exit(f"verify-release: {exe} missing PE signature")

num_sections = struct.unpack_from("<H", data, e_lfanew + 6)[0]
opt_size = struct.unpack_from("<H", data, e_lfanew + 20)[0]
opt = e_lfanew + 24
magic = struct.unpack_from("<H", data, opt)[0]
if magic != 0x20B:
    sys.exit(f"verify-release: {exe} is not PE32+ (magic=0x{magic:x})")

dll_chars = struct.unpack_from("<H", data, opt + 70)[0]
need_chars = 0x0160  # HIGH_ENTROPY_VA | DYNAMIC_BASE | NX_COMPAT
if (dll_chars & need_chars) != need_chars:
    sys.exit(f"verify-release: {exe} missing PE flags: have=0x{dll_chars:04x} need=0x{need_chars:04x}")

imp_rva, imp_size = struct.unpack_from("<II", data, opt + 120)
sections = []
sec_off = opt + opt_size
for i in range(num_sections):
    off = sec_off + i * 40
    vsz, va, rsz, rptr = struct.unpack_from("<IIII", data, off + 8)
    sections.append((va, max(vsz, rsz), rptr, rsz))

def rva_to_off(rva):
    for va, span, rptr, rsz in sections:
        if va <= rva < va + span:
            delta = rva - va
            if delta < rsz:
                return rptr + delta
    return None

dlls = []
if imp_rva and imp_size:
    off = rva_to_off(imp_rva)
    if off is None:
        sys.exit(f"verify-release: {exe} invalid import directory RVA")
    while off + 20 <= len(data):
        ilt, ts, fwd, name_rva, iat = struct.unpack_from("<IIIII", data, off)
        if ilt == 0 and ts == 0 and fwd == 0 and name_rva == 0 and iat == 0:
            break
        noff = rva_to_off(name_rva)
        if noff is None:
            sys.exit(f"verify-release: {exe} invalid DLL name RVA")
        end = data.find(b"\x00", noff)
        if end < 0:
            sys.exit(f"verify-release: {exe} unterminated DLL name")
        dlls.append(data[noff:end].decode("ascii", "replace").lower())
        off += 20

forbidden = {"ws2_32.dll", "wsock32.dll", "winhttp.dll", "wininet.dll", "urlmon.dll", "dnsapi.dll", "iphlpapi.dll"}
allowed = {"gdi32.dll", "kernel32.dll", "msvcrt.dll", "user32.dll"}
bad = sorted(set(dlls) & forbidden)
extra = sorted(set(dlls) - allowed)
if bad:
    sys.exit(f"verify-release: forbidden network DLL import(s): {', '.join(bad)}")
if extra:
    sys.exit(f"verify-release: unexpected DLL import(s): {', '.join(extra)}")
print(f"verify: PE ok (DllCharacteristics=0x{dll_chars:04x}, DLLs={','.join(sorted(set(dlls)))})")
PY
fi

echo "verify: OK $EXE ($(( ($(wc -c < "$EXE") + 1023) / 1024 )) KB, $VERSION)"
