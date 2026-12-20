#!/usr/bin/env bash
# Make the built-in CP/M disk images once (src/disks/images): our CP/M 2.2
# and CP/M 3 systems and DRI's programs built from source, MP/M II for each
# bank layout, everything compressed into diskimg_data_mpm<banks>.c. Give
# the output to the other builds as DISKIMG_DIR (scripts/test.sh,
# scripts/build.sh) and they skip making them; CI's disks job does that for
# the test job and every board.
#
# Environment overrides:
#   DISKS_BUILD_DIR  build directory (default: build/disks); the output is
#                    its generated/ (printed at the end)
#   DISKIMG_BANKS    MP/M layouts, banks separated by ';' (default: "2;7")
#   TOOLCHAIN_DIR    toolchain location (default: <repo>/.toolchain)
#   CMAKE            cmake binary (default: $TOOLCHAIN_DIR/cmake/bin/cmake, else cmake on PATH)
#   VERBOSE, LOG_DIR the output (scripts/lib/output.sh): quiet under Claude
#                    Code, the build's log in build/logs/disks.log
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"
source scripts/lib/output.sh

DISKS_BUILD_DIR="${DISKS_BUILD_DIR:-build/disks}"
if [[ -z "${CMAKE:-}" ]]; then
  CMAKE="${TOOLCHAIN_DIR:-$ROOT/.toolchain}/cmake/bin/cmake"
  [[ -x "$CMAKE" ]] || CMAKE=cmake
fi

"$CMAKE" -S src/disks/images -B "$DISKS_BUILD_DIR" -DDISKIMG_BANKS="${DISKIMG_BANKS:-2;7}" >/dev/null
# On stderr with VERBOSE=1: all.sh reads this script's stdout.
run_step "disk images" build disks.log \
  "$CMAKE" --build "$DISKS_BUILD_DIR" --parallel "$(nproc)" --target diskimg_data >&2
echo "DISKIMG_DIR=$(cd "$DISKS_BUILD_DIR/generated" && pwd)"
