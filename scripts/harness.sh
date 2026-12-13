#!/usr/bin/env bash
# Run a machine in the shell on this host from a script (test/harness,
# bd c0e.10.4; the guide's hacking/tests.md): its pictures as PNGs, its
# recordings as WAVs.
#   scripts/harness.sh SCRIPT [FILES]
# FILES: the directory for the files SCRIPT names (default: the machine's).
#
# Environment overrides: OUT_DIR (default: build/harness), and test.sh's
# TEST_BUILD_DIR, TOOLCHAIN_DIR, CMAKE and DISKIMG_DIR.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
[[ $# -ge 1 && $# -le 2 ]] || { echo "usage: $0 SCRIPT [FILES]" >&2; exit 2; }
script="$(realpath -- "$1")"
files=()
[[ $# -eq 1 ]] || files=("$(realpath -- "$2")")
cd "$ROOT"

TEST_BUILD_DIR="${TEST_BUILD_DIR:-build/test}"
OUT_DIR="${OUT_DIR:-build/harness}"
if [[ -z "${CMAKE:-}" ]]; then
  CMAKE="${TOOLCHAIN_DIR:-$ROOT/.toolchain}/cmake/bin/cmake"
  [[ -x "$CMAKE" ]] || CMAKE=cmake
fi
options=(-DCMAKE_BUILD_TYPE=Debug)
[[ -z "${DISKIMG_DIR:-}" ]] || options+=("-DDISKIMG_DIR=$(cd "$DISKIMG_DIR" && pwd)")
"$CMAKE" -S test -B "$TEST_BUILD_DIR" "${options[@]}" >/dev/null
"$CMAKE" --build "$TEST_BUILD_DIR" --parallel "$(nproc)" --target harness >/dev/null

ppm="$(mktemp -d)"
trap 'rm -rf "$ppm"' EXIT
status=0
"$TEST_BUILD_DIR/harness" "$script" "$ppm" "${files[@]}" || status=$?
# Also those from before a failure.
if compgen -G "$ppm/*.ppm" >/dev/null; then
  mkdir -p "$OUT_DIR"
  python3 -I docs/guide/gen/ppm2png.py "$ppm"/*.ppm "$OUT_DIR"
  for f in "$ppm"/*.ppm; do
    echo "$OUT_DIR/$(basename "$f" .ppm).png"
  done
fi
if compgen -G "$ppm/*.wav" >/dev/null; then
  mkdir -p "$OUT_DIR"
  for f in "$ppm"/*.wav; do
    cp "$f" "$OUT_DIR/"
    echo "$OUT_DIR/$(basename "$f")"
  done
fi
exit "$status"
