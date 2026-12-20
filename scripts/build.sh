#!/usr/bin/env bash
# Build the firmware programs (apps/: the terminal, hstx_test, ...) for one
# target board with the pinned toolchain from scripts/setup-toolchain.sh.
# Each program (dvt_program, cmake/program.cmake; listed in
# <build>/programs.txt) gets the SRAM-only check, its card copy if it has
# one (the terminal's FIRMWARE.UF2) and its lines in build-info.txt.
#
# Environment overrides:
#   TARGET          board: boards/<TARGET>.h (default: pico2-dvi-sock)
#   PROGRAMS        programs to build, space separated (default: every
#                   program the board can run but the extras, dvt_program
#                   EXTRA, such as gfxtest: PROGRAMS=gfxtest; an unknown
#                   name, or one the board lacks a feature for, is an error)
#   EXPERIMENTAL    1 to build a board in boards/experimental/ (untested,
#                   not built by CI: boards/experimental/README.md)
#   BUILD_DIR       output root; the build lands in BUILD_DIR/TARGET (default: build)
#   BUILD_TYPE      CMake build type (default: Release)
#   TOOLCHAIN_DIR   toolchain location (default: <repo>/.toolchain)
#   CMAKE_ARGS      extra arguments for the CMake configure step
#   DISKIMG_DIR     the CP/M disk images made by scripts/disks.sh (its
#                   generated/): compiled in instead of made here (CI)
#   SDCARD          a mounted SD card: each program's card copy (the
#                   terminal's FIRMWARE.UF2, for set-up to update the
#                   firmware from the card) is copied to its root
#   VERBOSE         the output (scripts/lib/output.sh): quiet under Claude
#                   Code, the steps' logs in BUILD_DIR/TARGET/*.log and a
#                   line per program (its __end__ in SRAM)
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"
source scripts/lib/output.sh

TARGET="${TARGET:-pico2-dvi-sock}"
BUILD_DIR="${BUILD_DIR:-build}"
BUILD_TYPE="${BUILD_TYPE:-Release}"
TOOLCHAIN_DIR="${TOOLCHAIN_DIR:-$ROOT/.toolchain}"

# Targets: one per board header, boards/<TARGET>.h (pins, flash, crystal;
# boards/example.h is the template for a new board). Headers for boards
# nobody here has are in boards/experimental/, built only on request.
experimental=no
if [[ ! -f "boards/$TARGET.h" ]]; then
  if [[ -f "boards/experimental/$TARGET.h" ]]; then
    [[ "${EXPERIMENTAL:-}" == 1 ]] || {
      echo "error: boards/experimental/$TARGET.h is experimental (never run on" \
        "the board); build it with EXPERIMENTAL=1" >&2
      exit 1
    }
    experimental=yes
    echo "warning: building experimental board $TARGET: untested on hardware" >&2
  else
    echo "error: unknown TARGET '$TARGET': no boards/$TARGET.h; targets:" \
      $(basename -s .h boards/*.h) "(experimental:" \
      $(basename -s .h boards/experimental/*.h)")" >&2
    exit 1
  fi
fi
pico_board="$TARGET"

cmake="$TOOLCHAIN_DIR/cmake/bin/cmake"
gcc="$TOOLCHAIN_DIR/arm-none-eabi/bin/arm-none-eabi-gcc"
for tool in "$cmake" "$gcc"; do
  [[ -x "$tool" ]] || { echo "error: $tool missing; run scripts/setup-toolchain.sh" >&2; exit 1; }
done
# lib/tinyusb (not pico-sdk's own copy): without it pico-sdk quietly drops
# USB support and the link fails later. A file of each is looked for, not
# its .git: a release's source has none.
for file in lib/pico-sdk/pico_sdk_init.cmake lib/tinyusb/src/tusb.h lib/trs80-diagnosticrom/trs80m4pdiag.bin; do
  [[ -f "$file" ]] || {
    echo "error: ${file%/*} missing; run: git submodule update --init" >&2
    exit 1
  }
done

out="$BUILD_DIR/$TARGET"
mkdir -p "$out"
logs="$(cd "$out" && pwd)" # absolute: run_step's logs
run_step "$TARGET: configure" build "$logs/configure.log" \
  "$cmake" -S . -B "$out" \
  -DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
  -DPICO_BOARD="$pico_board" \
  -DPICO_TOOLCHAIN_PATH="$TOOLCHAIN_DIR/arm-none-eabi" \
  -Dpicotool_DIR="$TOOLCHAIN_DIR/picotool/picotool" \
  -DDISKIMG_DIR="${DISKIMG_DIR:+$(cd "$DISKIMG_DIR" && pwd)}" \
  ${CMAKE_ARGS:-}

# The programs the configure step made (bd c0e.1.4): "<target> <kind>
# <source dir> [key=value...]" a line (cmake/program.cmake).
# A program needing a feature the board lacks (dvt_program REQUIRES, bd
# c0e.1.5) is "skipped": not built, and an error only when named.
# An extra (dvt_program EXTRA, bd c0e.1.9) is built only when named.
declare -A kind card needs
known=()
runnable=()
skipped=()
extras=()
while read -r name k _ rest; do
  [[ -n "$name" ]] || continue
  known+=("$name")
  kind[$name]="$k"
  card[$name]=""
  needs[$name]=""
  extra=0
  for kv in $rest; do
    case "$kv" in
      card=*) card[$name]="${kv#card=}" ;;
      needs=*) needs[$name]="${kv#needs=}" ;;
      extra=1) extra=1 ;;
    esac
  done
  if [[ "$k" == skipped ]]; then
    skipped+=("$name")
  elif [[ "$extra" == 1 ]]; then
    extras+=("$name")
  else
    runnable+=("$name")
  fi
done < "$out/programs.txt"
if [[ -n "${PROGRAMS:-}" ]]; then
  programs=()
  for name in $PROGRAMS; do
    [[ -n "${kind[$name]:-}" ]] || {
      echo "error: no program '$name' in $out/programs.txt; programs: ${known[*]}" >&2
      exit 1
    }
    [[ "${kind[$name]}" != skipped ]] || {
      echo "error: $name needs ${needs[$name]}, which $TARGET lacks" >&2
      exit 1
    }
    programs+=("$name")
  done
  build_targets=(--target "${programs[@]}")
else
  programs=("${runnable[@]}")
  build_targets=() # all: skipped programs have no target, extras are not in it
  for name in "${extras[@]}"; do
    echo "not built by default: $name (PROGRAMS=$name builds it)"
  done
  for name in "${skipped[@]}"; do
    echo "skipped: $name (needs ${needs[$name]}, which $TARGET lacks)"
  done
fi

run_step "$TARGET: compile" build "$logs/compile.log" \
  "$cmake" --build "$out" --parallel "$(nproc)" "${build_targets[@]}"

git_rev() { git -C "$1" rev-parse HEAD 2>/dev/null || echo unknown; }
{
  echo "target=$TARGET"
  echo "pico_board=$pico_board"
  echo "experimental=$experimental"
  echo "dvi_mode=$(sed -n 's/^DVI_MODE_USED:INTERNAL=//p' "$out/CMakeCache.txt")"
  echo "build_type=$BUILD_TYPE"
  echo "programs=${programs[*]}"
  echo "skipped=$(for name in "${skipped[@]}"; do printf '%s(needs %s) ' "$name" "${needs[$name]}"; done)"
  for name in "${programs[@]}"; do
    echo "program_$name=$name.uf2 ${kind[$name]}${card[$name]:+ card=${card[$name]}}"
  done
  echo "machine_banks=$(sed -n 's/^MACHINE_BANKS:STRING=//p' "$out/CMakeCache.txt")"
  echo "wifi_modem=$(sed -n 's/^WIFI_MODEM_USED:INTERNAL=//p' "$out/CMakeCache.txt")"
  # TinyUSB workarounds kept (ON) or built out for testing (bd nxv)
  echo "usb_workarounds=$(for o in DEINIT DATASEQ POLL_PAUSE CONTROL_WAIT; do
    printf '%s=%s ' "$o" "$(sed -n "s/^USB_WA_$o:BOOL=//p" "$out/CMakeCache.txt")"; done)restart_key=$(sed -n 's/^USB_RESTART_KEY:BOOL=//p' "$out/CMakeCache.txt")"
  echo "compiler=$("$gcc" --version | head -1)"
  echo "cmake=$("$cmake" --version | head -1)"
  echo "picotool=$("$TOOLCHAIN_DIR/picotool/picotool/picotool" version | head -1)"
  echo "pico_sdk=$(git -C lib/pico-sdk describe --tags --always 2>/dev/null) $(git_rev lib/pico-sdk)"
  echo "tinyusb=$(git -C lib/tinyusb describe --tags --always 2>/dev/null) $(git_rev lib/tinyusb)"
  echo "git_sha=$(git_rev .)"
  echo "git_describe=$(git describe --always --dirty 2>/dev/null || echo unknown)"
  echo "build_date=$(date -u +%Y-%m-%dT%H:%M:%SZ)"
} > "$out/build-info.txt"

# Code that must never read the flash (the firmware update's commit, core 1,
# the clock change, the flash operations) cannot reach cold code or
# constants left in flash: every program built.
check_sram_only() {
  local name
  for name in "${programs[@]}"; do
    python3 scripts/check_sram_only.py "$out" "$name"
  done
}
run_step "$TARGET: SRAM-only check" tail "$logs/sram-check.log" check_sram_only

# Card copies: the name a program's own firmware update looks for (8.3: no
# long names on the card).
[[ -z "${SDCARD:-}" || -d "$SDCARD" ]] || { echo "error: SDCARD=$SDCARD is not a directory" >&2; exit 1; }
for name in "${programs[@]}"; do
  [[ -n "${card[$name]}" ]] || continue
  cp "$out/$name.uf2" "$out/${card[$name]}"
  if [[ -n "${SDCARD:-}" ]]; then
    cp "$out/${card[$name]}" "$SDCARD/${card[$name]}"
    sync
    echo "copied ${card[$name]} ($name) to $SDCARD"
  fi
done

summary() {
  local name
  cat "$out/build-info.txt"
  for name in "${programs[@]}"; do
    "$TOOLCHAIN_DIR/arm-none-eabi/bin/arm-none-eabi-size" "$out/$name.elf"
    ls -l "$out/$name.uf2"
  done
}
if [[ "$VERBOSE" == 1 ]]; then
  summary | tee "$logs/summary.log"
else
  summary > "$logs/summary.log"
  # A line per program: where its static data ends in SRAM, against the
  # limit CLAUDE.md gives (0x2007f800, the top 2 KB left to the stacks).
  for name in "${programs[@]}"; do
    end="$(sed -n 's/^ *\(0x[0-9a-f]*\) *__end__ = \..*/\1/p' "$out/$name.elf.map" | head -1)"
    if [[ -n "$end" ]]; then
      left=$((0x2007f800 - end))
      note="$left bytes under 0x2007f800"
      ((left >= 0)) || note="OVER 0x2007f800 by $((-left)) bytes"
      echo "     $out/$name.uf2: __end__ $end, $note"
    else
      echo "     $out/$name.uf2"
    fi
  done
  echo "     details: $out/build-info.txt, $out/summary.log"
fi
