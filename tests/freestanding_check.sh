#!/bin/sh
# CLDiffRT - freestanding (-ffreestanding -nostdinc) build verification.
#
# Purpose:
#   Proves that every library translation unit and both public headers
#   compile with -ffreestanding -nostdinc in C11 and in C++17/C++20
#   (extern "C" surface), using only the minimal headers shipped in
#   freestanding/. This is the cldiffrt equivalent of the OSDev drop-in
#   guarantee of the original single-header cldiff.
#
# Role in the cldiffrt test suite:
#   Registered with CTest as the `freestanding` test; run after a normal
#   configure so that CC/CXX point at the toolchain CMake selected.
#
# Requirements:
#   - $CC / $CXX environment (defaults: cc / c++), POSIX sh.
#   - Run from the repository root: tests/freestanding_check.sh
#
# Compatibility:
#   - POSIX shell; no assembly, no network.

set -e

CC="${CC:-cc}"
CXX="${CXX:-c++}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
INC="-I$ROOT -I$ROOT/freestanding"
FS="-ffreestanding -nostdinc"
# cldhashrt.h hard-errors in freestanding builds unless BOTH allocator
# macros are predefined (P7); the prelude supplies a bump allocator.
PRE="-include $ROOT/tests/freestanding_prelude.h"
TMP="${TMPDIR:-/tmp}/cldiffrt_fs_$$"
mkdir -p "$TMP"
trap 'rm -rf "$TMP"' EXIT

echo "== freestanding check: C11 units =="
for f in "$ROOT"/src/*.c; do
    "$CC" $FS $PRE -std=c11 $INC -c "$f" -o "$TMP/$(basename "$f").o" \
        -Wall -Wextra
    echo "  OK  $(basename "$f")"
done

echo "== freestanding check: C++17 units (-x c++) =="
for f in "$ROOT"/src/*.c; do
    "$CXX" $FS $PRE -std=c++17 -x c++ $INC -c "$f" -o "$TMP/$(basename "$f").cpp17.o" \
        -Wall -Wextra
    echo "  OK  $(basename "$f")"
done

echo "== freestanding check: C++20 units (-x c++) =="
for f in "$ROOT"/src/*.c; do
    "$CXX" $FS $PRE -std=c++20 -x c++ $INC -c "$f" -o "$TMP/$(basename "$f").cpp20.o" \
        -Wall -Wextra
    echo "  OK  $(basename "$f")"
done

echo "== freestanding check: public headers =="
for h in cldiffrt.h cldhashrt.h; do
    printf '#include "%s"\n' "$h" > "$TMP/hdr.c"
    "$CC" $FS $PRE -std=c11 $INC -fsyntax-only "$TMP/hdr.c"
    echo "  OK  $h (C11)"
    printf '#include "%s"\n' "$h" > "$TMP/hdr17.cpp"
    "$CXX" $FS $PRE -std=c++17 -x c++ $INC -fsyntax-only "$TMP/hdr17.cpp"
    echo "  OK  $h (C++17)"
    printf '#include "%s"\n' "$h" > "$TMP/hdr20.cpp"
    "$CXX" $FS $PRE -std=c++20 -x c++ $INC -fsyntax-only "$TMP/hdr20.cpp"
    echo "  OK  $h (C++20)"
done

echo "FREESTANDING PASS: all units and headers build with -ffreestanding -nostdinc."
