#!/usr/bin/env bash
# Package finished builds into the release's ZIPs, all <name>-<version>.zip
# in DIST_DIR (bd avd: what is not one firmware's own has a ZIP to itself):
#
#   dvi-terminal   the terminal and CP/M machine (docs/FLASHING.txt)
#   dvi-trs80      the TRS-80 (apps/trs80, bd k3o.11.2; docs/TRS80.txt)
#   dvi-letni-pc   letni-pc (apps/letni-pc, bd adn.8; docs/LETNI-PC.txt)
#   dvi-mac        the Macintosh LC (apps/mac, bd isx.10; docs/MAC.txt). No
#                  ROM or system software of Apple's is in it, or may be.
#   dvi-modem      the WiFi modem's firmware (scripts/build-zimodem.sh), one
#                  folder for each module, esp12f/ and xhc3f/ (docs/MODEM.txt)
#   dvi-guide      the user guide (scripts/docs.sh), every firmware's
#   dvi-source     the source of all of them (docs/SOURCE.txt): source/, the
#                  built commit with its submodules; modem/, Zimodem's and the
#                  LGPL Arduino cores' (about 42 MB); freedos/, that of the
#                  GPL programs on letni-pc's disk DOSTEST. The GPL and LGPL
#                  ask for it: it goes out with every release.
#
# A firmware's ZIP has a folder <target>/ for every target built under
# BUILD_DIR (but experimental boards: boards/experimental/README.md) with its
# UF2 as FIRMWARE.UF2 (once: the name SET-UP's firmware update looks for, and
# BOOTSEL takes any name), its BIN and build-info.txt; plus its readme, the
# third-party notices, the license texts of what it holds, CHANGES.md (from
# the git history since the previous tag) and SHA256SUMS. letni-pc and the
# Macintosh are for the boards with PSRAM: without one there are no such ZIPs.
# CHANGES.md is also written next to the ZIPs for use as release notes.
#
# Without the modem's firmware there is no dvi-modem, and dvi-source is
# without its sources (an error with REQUIRE_ZIMODEM=1, as in CI).
#
# Tagged builds have the tag (v0.1.0) as their version; anything else has
# <git describe>.
#
# Environment overrides:
#   BUILD_DIR   build output root from build.sh (default: build)
#   REQUIRE_ZIMODEM  1: fail without the modem's firmware
#   TARGETS     boards to package, space separated (default: every build
#               under BUILD_DIR)
#   DIST_DIR    where the ZIPs are written       (default: dist)
#   DOCS_DIR    the built user guide            (default: build/docs/html)
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

BUILD_DIR="${BUILD_DIR:-build}"
DIST_DIR="${DIST_DIR:-dist}"
DOCS_DIR="${DOCS_DIR:-build/docs/html}"
[[ -f "$DOCS_DIR/index.html" ]] || { echo "error: no user guide in $DOCS_DIR; run scripts/docs.sh" >&2; exit 1; }

info() { sed -n "s/^$2=//p" "$1"; }
infos=()
for f in "$BUILD_DIR"/*/build-info.txt; do
  [[ -f "$f" ]] || continue
  # the modem's (below), and builds for other modules (zimodem-xhc3f: not
  # packaged yet, bd xir.17.12)
  [[ "$(basename "$(dirname "$f")")" != zimodem* ]] || continue
  # Only the boards named, when TARGETS names them (scripts/all.sh: other
  # build/ folders may be left from older commits).
  if [[ -n "${TARGETS:-}" && " $TARGETS " != *" $(basename "$(dirname "$f")") "* ]]; then
    continue
  fi
  if [[ "$(info "$f" experimental)" == yes ]]; then
    echo "skipping experimental build $(dirname "$f")" >&2
    continue
  fi
  infos+=("$f")
done
((${#infos[@]})) || { echo "error: no builds in $BUILD_DIR; run scripts/build.sh" >&2; exit 1; }

rev="$(info "${infos[0]}" git_describe)"
sha="$(info "${infos[0]}" git_sha)"
psram_infos=()
for f in "${infos[@]}"; do
  [[ "$(info "$f" git_sha)" == "$sha" ]] || { echo "error: $f is from another commit" >&2; exit 1; }
  # The terminal, the TRS-80 and, where the board has the PSRAM it needs,
  # letni-pc and the Macintosh are packaged (bd c0e.1.7, k3o.11.2, adn.8,
  # isx.10; both need the same boards); a build of other
  # programs alone (PROGRAMS=...) would leave older ones there.
  needed="dvi_terminal trs80"
  if [[ "$(info "$f" skipped)" != *"letni-pc("* ]]; then
    needed+=" letni-pc mac"
    psram_infos+=("$f")
  fi
  for program in $needed; do
    [[ " $(info "$f" programs) " == *" $program "* ]] || {
      echo "error: $f: $program was not built there; build it without PROGRAMS" >&2
      exit 1
    }
  done
done

zips=()
stage_new() { # NAME: an empty $stage for NAME-<version>.zip
  release="$1-$rev"
  stage="$DIST_DIR/$release"
  rm -rf "$stage"
  mkdir -p "$stage"
}
stage_zip() {
  (cd "$DIST_DIR" && rm -f "$release.zip" && python3 -m zipfile -c "$release.zip" "$release")
  zips+=("$DIST_DIR/$release.zip")
}

mkdir -p "$DIST_DIR"
scripts/changelog.sh "$sha" > "$DIST_DIR/CHANGES.md"

# License texts of the third-party code and data in the firmware
# (docs/THIRD-PARTY.md lists them), from the sources the build used.
declare -A license_text=(
  [pico-sdk-BSD-3-Clause.txt]=lib/pico-sdk/LICENSE.TXT
  [Apache-2.0.txt]=lib/pico-sdk/src/rp2_common/cmsis/stub/CMSIS/LICENSE.txt
  [tinyusb-MIT.txt]=lib/tinyusb/LICENSE
  [z80pack-MIT.txt]=lib/z80pack/LICENSE
  [FatFs-BSD-1-Clause.txt]=lib/fatfs/LICENSE.txt
  [Terminus-OFL-1.1.txt]=assets/fonts/Terminus-OFL.txt
  [GPL-2.0.txt]=docs/licenses/GPL-2.0.txt
  [MAME-ay8910-BSD-3-Clause.txt]=docs/licenses/MAME-ay8910-BSD-3-Clause.txt
  [Ayumi-MIT.txt]=docs/licenses/Ayumi-MIT.txt
  [xtrs.txt]=docs/licenses/xtrs.txt
  [FreHD-GPL-3.0.txt]=lib/seabios/COPYING
  [Misosys.txt]=lib/misosys/NOTICE.txt
  [TRS-80-ROMs.txt]=lib/trs80-roms/UPSTREAM.md
  [TRS-80-Diagnostic.txt]=src/trs80/roms/DIAG4P.md
  [TRS-80-ROM-set.txt]=src/trs80/roms/reference/NOTICE.txt
  [Tiny386-BSD-3-Clause.txt]=lib/tiny386/LICENSE
  [Bellard-MIT.txt]=docs/licenses/Bellard-MIT.txt
  [QEMU-DMA-MIT.txt]=docs/licenses/QEMU-DMA-MIT.txt
  [emu8950-MIT.txt]=docs/licenses/emu8950-MIT.txt
  [VGATEST-GPL-3.0.txt]=lib/vgatest/COPYING
  [CGA_COMP-MIT.txt]=lib/cga_comp/LICENSE
  [SeaBIOS-LGPL-3.0.txt]=lib/seabios/COPYING.LESSER
  [SeaBIOS-GPL-3.0.txt]=lib/seabios/COPYING
  [Musashi-MIT.txt]=lib/musashi/LICENSE
  [MAME-maclc-BSD-3-Clause.txt]=docs/licenses/MAME-maclc-BSD-3-Clause.txt
  [Snow-MIT.txt]=docs/licenses/Snow-MIT.txt
)
# In every firmware; the AY-3-8910 as set-up's chime for the sound chip's level.
common_licenses="pico-sdk-BSD-3-Clause.txt Apache-2.0.txt tinyusb-MIT.txt FatFs-BSD-1-Clause.txt
  Terminus-OFL-1.1.txt MAME-ay8910-BSD-3-Clause.txt Ayumi-MIT.txt"

# firmware_zip NAME PROGRAM README-SOURCE README "LICENSES" BUILD-INFO...
firmware_zip() {
  local name="$1" program="$2" readme_src="$3" readme="$4" licenses="$5" f l dir target
  shift 5
  stage_new "$name"
  for f in "$@"; do
    dir="$(dirname "$f")"
    target="$(info "$f" target)"
    mkdir -p "$stage/$target"
    cp "$dir/$program.uf2" "$stage/$target/FIRMWARE.UF2"
    cp "$dir/$program.bin" "$stage/$target/$program.bin"
    cp "$f" "$stage/$target/build-info.txt"
  done
  cp LICENSE docs/THIRD-PARTY.md "$DIST_DIR/CHANGES.md" "$stage/"
  cp "$readme_src" "$stage/$readme"
  mkdir -p "$stage/licenses"
  for l in $common_licenses $licenses; do
    [[ -f "${license_text[$l]:-}" ]] || {
      echo "error: license text $l (${license_text[$l]:-not listed}) missing (submodules checked out?)" >&2
      exit 1
    }
    cp "${license_text[$l]}" "$stage/licenses/$l"
  done
  (cd "$stage" && sha256sum -- */FIRMWARE.UF2 */"$program.bin" > SHA256SUMS)
  stage_zip
}

# What each holds: docs/THIRD-PARTY.md. The terminal's has every
# program's texts, but the notes on the TRS-80's ROMs.
all_texts="$(printf '%s\n' "${!license_text[@]}" | grep -v '^TRS-80-')"
firmware_zip dvi-terminal dvi_terminal docs/FLASHING.txt FLASHING.txt "$all_texts" "${infos[@]}"
firmware_zip dvi-trs80 trs80 docs/TRS80.txt README.txt \
  "z80pack-MIT.txt xtrs.txt FreHD-GPL-3.0.txt Misosys.txt GPL-2.0.txt TRS-80-ROMs.txt TRS-80-Diagnostic.txt TRS-80-ROM-set.txt" \
  "${infos[@]}"
if ((${#psram_infos[@]})); then
  firmware_zip dvi-letni-pc letni-pc docs/LETNI-PC.txt README.txt \
    "Tiny386-BSD-3-Clause.txt Bellard-MIT.txt QEMU-DMA-MIT.txt emu8950-MIT.txt SeaBIOS-LGPL-3.0.txt
     SeaBIOS-GPL-3.0.txt GPL-2.0.txt VGATEST-GPL-3.0.txt CGA_COMP-MIT.txt" "${psram_infos[@]}"
  firmware_zip dvi-mac mac docs/MAC.txt README.txt \
    "Musashi-MIT.txt MAME-maclc-BSD-3-Clause.txt Snow-MIT.txt" "${psram_infos[@]}"
else
  echo "warning: no board with PSRAM among the builds: no letni-pc or mac ZIP" >&2
fi

# The WiFi modem's (bd xir.17.9, xir.17.12.4): ZIMODEM.ZMI for set-up's WiFi
# network page (bd xir.17.12.6), the image for esptool. Its sources go into
# dvi-source, below.
modems=()
for m in esp12f:zimodem:zimodem.bin xhc3f:zimodem-xhc3f:zimodem-xhc3f.bin; do
  IFS=: read -r module folder image <<< "$m"
  if [[ -f "$BUILD_DIR/$folder/$image" && -f "$BUILD_DIR/$folder/ZIMODEM.ZMI" ]]; then
    modems+=("$m")
  elif [[ "${REQUIRE_ZIMODEM:-0}" == 1 ]]; then
    echo "error: no $module modem firmware in $BUILD_DIR/$folder; run MODULE=$module scripts/build-zimodem.sh" >&2
    exit 1
  else
    echo "warning: no $module modem firmware in $BUILD_DIR/$folder (MODULE=$module scripts/build-zimodem.sh)" >&2
  fi
done
if ((${#modems[@]})); then
  stage_new dvi-modem
  for m in "${modems[@]}"; do
    IFS=: read -r module folder image <<< "$m"
    mkdir -p "$stage/$module"
    for f in ZIMODEM.ZMI "$image" build-info.txt licenses; do
      cp -r "$BUILD_DIR/$folder/$f" "$stage/$module/"
    done
  done
  cp docs/MODEM.txt "$stage/README.txt"
  cp docs/THIRD-PARTY.md "$stage/"
  (cd "$stage" && sha256sum -- */ZIMODEM.ZMI */*.bin > SHA256SUMS)
  stage_zip
fi

# The user guide (bd 1ay): index.html, readable offline. The Pages site is
# made from it (docs/guide/gen/pages_site.py knows its name).
stage_new dvi-guide
cp -r "$DOCS_DIR/." "$stage/"
stage_zip
rm -rf "$stage"

# Source of exactly the commit that was built, its submodules (pico-sdk,
# TinyUSB, Zimodem, ...) at that commit's versions among it, whatever is
# checked out now: the source/ builds without git (user, 2026-12-19), and
# has what the GPL asks for with the Adrian Black diagnostic ROM and SeaBIOS.
# Not pico-sdk's own submodules: nothing here uses them.
stage_new dvi-source
cp docs/SOURCE.txt "$stage/README.txt"
mkdir -p "$stage/source" "$stage/freedos"
git archive --format=tar "$sha" | tar -x -C "$stage/source"
git ls-tree -r "$sha" | while read -r _ type commit path; do
  [[ "$type" == commit ]] || continue
  git -C "$path" cat-file -e "$commit^{commit}" 2>/dev/null || {
    echo "error: $path has not the commit built ($commit); run: git submodule update --init" >&2
    exit 1
  }
  git -C "$path" archive --format=tar "$commit" | tar -x -C "$stage/source/$path"
done
for m in "${modems[@]}"; do
  IFS=: read -r module folder image <<< "$m"
  mkdir -p "$stage/modem/$module"
  cp "$BUILD_DIR/$folder/sources/"* "$stage/modem/$module/"
done
# letni-pc's built-in disk DOSTEST has FreeDOS's kernel (with SYS), shell,
# FORMAT and EDIT (GPL-2.0): their packages with the sources, as FreeDOS's
# release has them. (VGATEST's source is on the disk itself.)
python3 -B test/freedos/packages.py assets/pc/FD14-LiteUSB.zip "$stage/freedos" KERNEL FREECOM FORMAT
cp assets/pc/edit07d.zip "$stage/freedos/FreeDOS-EDIT-0.7d.zip"
stage_zip
rm -rf "$stage"

printf '%s\n' "${zips[@]}"
