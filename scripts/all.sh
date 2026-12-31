#!/usr/bin/env bash
# Everything CI does, locally, from one call (bd i6g): the CP/M disk images
# made fresh, the host tests, every board's firmware, lint, the user guide
# and the release ZIPs, in that order, stopping at the first failure.
#
# The disk images are always remade first (scripts/disks.sh: a CMake build,
# so quick when nothing changed) and handed to the tests and every board as
# DISKIMG_DIR, as CI's disks job does: an old build/disks/generated left
# over from before a change to the CP/M sources fails test_machine.
#
# Environment overrides:
#   TARGETS      boards to build, space separated (default: every
#                boards/*.h but example.h, the template: CI's matrix)
#   ZIMODEM      1: also build the WiFi modem's firmware for both modules
#                (scripts/build-zimodem.sh, setup-toolchain.sh's zimodem and
#                zimodem-esp32 components, ~2 GB) so the ZIP has modem/, and
#                require it there (REQUIRE_ZIMODEM=1, as CI's package job)
#   NO_PACKAGE   1: stop after the guide (no dist/ ZIP)
#   CPU_TESTS, ALONE_TESTS: passed on to scripts/test.sh (the Z80
#                exercisers; each test on its own, as CI does)
# The steps' own overrides (BUILD_TYPE, CMAKE_ARGS, TOOLCHAIN_DIR, ...) pass
# through the environment. BUILD_DIR is not supported: lint.sh and the
# tests look in build/.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

[[ -z "${BUILD_DIR:-}" || "${BUILD_DIR}" == build ]] || {
  echo "error: all.sh builds under build/ only (BUILD_DIR=$BUILD_DIR)" >&2
  exit 1
}
unset BUILD_DIR

if [[ -z "${TARGETS:-}" ]]; then
  TARGETS=""
  for header in boards/*.h; do
    name="$(basename "$header" .h)"
    [[ "$name" == example ]] || TARGETS+="$name "
  done
fi

start=$SECONDS
step() {
  echo
  echo "=== all.sh: $* ($((SECONDS - start)) s)"
}

step "disk images"
DISKIMG_DIR="$(scripts/disks.sh | sed -n 's/^DISKIMG_DIR=//p')"
[[ -n "$DISKIMG_DIR" && -d "$DISKIMG_DIR" ]] || {
  echo "error: scripts/disks.sh named no DISKIMG_DIR" >&2
  exit 1
}
export DISKIMG_DIR

step "host tests"
scripts/test.sh

lint_dirs=(build/test)
for target in $TARGETS; do
  step "firmware: $target"
  TARGET="$target" scripts/build.sh
  lint_dirs+=("build/$target")
done

step "lint: ${lint_dirs[*]}"
scripts/lint.sh "${lint_dirs[@]}"

if [[ "${ZIMODEM:-}" == 1 ]]; then
  step "WiFi modem firmware: ESP8266"
  scripts/build-zimodem.sh
  step "WiFi modem firmware: XH-C3F"
  MODULE=xhc3f scripts/build-zimodem.sh
fi

step "user guide"
scripts/docs.sh

if [[ "${NO_PACKAGE:-}" != 1 ]]; then
  step "release ZIPs"
  if [[ "${ZIMODEM:-}" == 1 ]]; then
    TARGETS="$TARGETS" REQUIRE_ZIMODEM=1 scripts/package.sh
  else
    TARGETS="$TARGETS" scripts/package.sh
  fi
fi

step "done: disks, tests, ${TARGETS% }, lint, guide$([[ "${NO_PACKAGE:-}" == 1 ]] || echo ", ZIPs")"
