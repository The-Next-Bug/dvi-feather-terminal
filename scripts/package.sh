#!/usr/bin/env bash
# Package finished builds into a release ZIP: for every target built under
# BUILD_DIR (but experimental boards: boards/experimental/README.md), a
# folder <target>/ with its UF2 as FIRMWARE.UF2 (once: the name SET-UP's
# firmware update looks for, and BOOTSEL takes any name), its BIN and
# build-info.txt; plus flashing instructions, the third-party notices and license texts, CHANGES.md (from the git history since the previous tag), SHA256SUMS and the
# source of the built commit, with its submodules; and the user guide (scripts/docs.sh) as
# guide/, also on its own as <release>-guide.zip. CHANGES.md is also written
# next to the ZIP for use as release notes.
#
# The WiFi modem's firmware (scripts/build-zimodem.sh, BUILD_DIR/zimodem)
# goes into modem/ with its licenses, sources (Zimodem's and the ESP8266
# core's, about 35 MB) and docs/MODEM.txt; the XH-C3F's (MODULE=xhc3f,
# BUILD_DIR/zimodem-xhc3f) into modem/xhc3f/ with its own (Zimodem's and the
# ESP32 core's LGPL part, about 7 MB). Without them the ZIP has no modem/
# or modem/xhc3f/ (an error with REQUIRE_ZIMODEM=1, as in CI).
#
# The TRS-80 (apps/trs80, bd k3o.11.2) is a ZIP of its own,
# dvi-trs80-<version>.zip: the same folders with its trs80.uf2 as
# FIRMWARE.UF2, trs80.bin and build-info.txt, docs/TRS80.txt as README.txt,
# its license texts, CHANGES.md and SHA256SUMS. Its guide and source are the
# terminal ZIP's (one guide, one source tree for every program).
#
# letni-pc (apps/letni-pc, bd adn.8) is one more, dvi-letni-pc-<version>.zip,
# for the boards with PSRAM, made the same way: letni-pc.uf2, letni-pc.bin,
# docs/LETNI-PC.txt as README.txt. Without such a board there is none.
#
# The Macintosh LC (apps/mac, bd isx.10) likewise, dvi-mac-<version>.zip:
# mac.uf2, mac.bin, docs/MAC.txt as README.txt. No ROM or system software of
# Apple's is in it, or may be.
#
# Tagged builds (tags like v0.1.0) are named dvi-terminal-<tag>,
# dvi-trs80-<tag>, dvi-letni-pc-<tag> and dvi-mac-<tag>; anything else has <git describe>.
#
# Environment overrides:
#   BUILD_DIR   build output root from build.sh (default: build)
#   REQUIRE_ZIMODEM  1: fail without the modem's firmware
#   TARGETS     boards to package, space separated (default: every build
#               under BUILD_DIR)
#   DIST_DIR    where the ZIP is written        (default: dist)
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

release="dvi-terminal-$rev"
stage="$DIST_DIR/$release"
rm -rf "$stage"
mkdir -p "$stage"

for f in "${infos[@]}"; do
  dir="$(dirname "$f")"
  target="$(info "$f" target)"
  mkdir -p "$stage/$target"
  cp "$dir/dvi_terminal.uf2" "$stage/$target/FIRMWARE.UF2"
  cp "$dir/dvi_terminal.bin" "$stage/$target/dvi_terminal.bin"
  cp "$f" "$stage/$target/build-info.txt"
done
cp LICENSE docs/FLASHING.txt docs/THIRD-PARTY.md "$stage/"

# License texts of the third-party code and data in the firmware
# (docs/THIRD-PARTY.md lists them), from the sources the build used.
mkdir -p "$stage/licenses"
license() {
  [[ -f "$1" ]] || { echo "error: license text $1 missing (submodules checked out?)" >&2; exit 1; }
  cp "$1" "$stage/licenses/$2"
}
license lib/pico-sdk/LICENSE.TXT pico-sdk-BSD-3-Clause.txt
license lib/pico-sdk/src/rp2_common/cmsis/stub/CMSIS/LICENSE.txt Apache-2.0.txt
license lib/tinyusb/LICENSE tinyusb-MIT.txt
license lib/z80pack/LICENSE z80pack-MIT.txt
license lib/fatfs/LICENSE.txt FatFs-BSD-1-Clause.txt
license assets/fonts/Terminus-OFL.txt Terminus-OFL-1.1.txt
license docs/licenses/GPL-2.0.txt GPL-2.0.txt
license docs/licenses/MAME-ay8910-BSD-3-Clause.txt MAME-ay8910-BSD-3-Clause.txt
license docs/licenses/Ayumi-MIT.txt Ayumi-MIT.txt
license docs/licenses/xtrs.txt xtrs.txt
license lib/misosys/NOTICE.txt Misosys.txt
license lib/tiny386/LICENSE Tiny386-BSD-3-Clause.txt
license docs/licenses/Bellard-MIT.txt Bellard-MIT.txt
license docs/licenses/QEMU-DMA-MIT.txt QEMU-DMA-MIT.txt
license docs/licenses/emu8950-MIT.txt emu8950-MIT.txt
license lib/vgatest/COPYING VGATEST-GPL-3.0.txt
license lib/cga_comp/LICENSE CGA_COMP-MIT.txt
license lib/musashi/LICENSE Musashi-MIT.txt
license docs/licenses/MAME-maclc-BSD-3-Clause.txt MAME-maclc-BSD-3-Clause.txt
license docs/licenses/Snow-MIT.txt Snow-MIT.txt
license lib/seabios/COPYING.LESSER SeaBIOS-LGPL-3.0.txt
license lib/seabios/COPYING SeaBIOS-GPL-3.0.txt

# The WiFi modem's firmware (bd xir.17.9), built from lib/zimodem.
zim="$BUILD_DIR/zimodem"
modem_bin=
modem_zmi=
if [[ -f "$zim/zimodem.bin" ]]; then
  mkdir -p "$stage/modem"
  cp -r "$zim/ZIMODEM.ZMI" "$zim/zimodem.bin" "$zim/build-info.txt" "$zim/sources" "$zim/licenses" "$stage/modem/"
  cp docs/MODEM.txt "$stage/modem/README.txt"
  modem_bin=modem/zimodem.bin
  modem_zmi=modem/ZIMODEM.ZMI
elif [[ "${REQUIRE_ZIMODEM:-0}" == 1 ]]; then
  echo "error: no WiFi modem firmware in $zim; run scripts/build-zimodem.sh" >&2
  exit 1
else
  echo "warning: no WiFi modem firmware in $zim (scripts/build-zimodem.sh): no modem/ in the ZIP" >&2
fi
# The XH-C3F's (bd xir.17.12.4): its ZIMODEM.ZMI for set-up's WiFi
# network page (bd xir.17.12.6), the merged image for esptool.
zc3="$BUILD_DIR/zimodem-xhc3f"
modem_c3=
if [[ -f "$zc3/zimodem-xhc3f.bin" && -f "$zc3/ZIMODEM.ZMI" ]]; then
  mkdir -p "$stage/modem/xhc3f"
  cp -r "$zc3/ZIMODEM.ZMI" "$zc3/zimodem-xhc3f.bin" "$zc3/build-info.txt" "$zc3/sources" "$zc3/licenses" \
    "$stage/modem/xhc3f/"
  [[ -f "$stage/modem/README.txt" ]] || cp docs/MODEM.txt "$stage/modem/README.txt"
  modem_c3="modem/xhc3f/zimodem-xhc3f.bin modem/xhc3f/ZIMODEM.ZMI"
elif [[ "${REQUIRE_ZIMODEM:-0}" == 1 ]]; then
  echo "error: no XH-C3F modem firmware in $zc3; run MODULE=xhc3f scripts/build-zimodem.sh" >&2
  exit 1
else
  echo "warning: no XH-C3F modem firmware in $zc3 (MODULE=xhc3f scripts/build-zimodem.sh): no modem/xhc3f/ in the ZIP" >&2
fi

scripts/changelog.sh "$sha" | tee "$stage/CHANGES.md" > "$DIST_DIR/CHANGES.md"
(cd "$stage" && sha256sum -- */FIRMWARE.UF2 */dvi_terminal.bin ${modem_bin:+"$modem_bin"} ${modem_zmi:+"$modem_zmi"} \
  $modem_c3 > SHA256SUMS)

# Source of exactly the commit that was built, its submodules (pico-sdk,
# TinyUSB, Zimodem, ...) at that commit's versions among it, whatever is
# checked out now: the source/ builds without git (user, 2026-12-19), and
# has what the GPL asks for with the Adrian Black diagnostic ROM. Not
# pico-sdk's own submodules: nothing here uses them.
mkdir -p "$stage/source"
git archive --format=tar "$sha" | tar -x -C "$stage/source"
git ls-tree -r "$sha" | while read -r _ type commit path; do
  [[ "$type" == commit ]] || continue
  git -C "$path" cat-file -e "$commit^{commit}" 2>/dev/null || {
    echo "error: $path has not the commit built ($commit); run: git submodule update --init" >&2
    exit 1
  }
  git -C "$path" archive --format=tar "$commit" | tar -x -C "$stage/source/$path"
done

# The user guide (bd 1ay): guide/index.html, readable offline.
cp -r "$DOCS_DIR" "$stage/guide"
guide="$release-guide"
rm -rf "$DIST_DIR/$guide"
cp -r "$DOCS_DIR" "$DIST_DIR/$guide"

(cd "$DIST_DIR" && rm -f "$release.zip" "$guide.zip" && python3 -m zipfile -c "$release.zip" "$release" \
  && python3 -m zipfile -c "$guide.zip" "$guide" && rm -rf "$guide")

# The TRS-80's ZIP (bd k3o.11.2): its firmware for every board and what has
# to go with it; the guide and the source are in the terminal's.
trs80="dvi-trs80-$rev"
tstage="$DIST_DIR/$trs80"
rm -rf "$tstage"
mkdir -p "$tstage/licenses"
for f in "${infos[@]}"; do
  dir="$(dirname "$f")"
  target="$(info "$f" target)"
  mkdir -p "$tstage/$target"
  cp "$dir/trs80.uf2" "$tstage/$target/FIRMWARE.UF2"
  cp "$dir/trs80.bin" "$tstage/$target/trs80.bin"
  cp "$f" "$tstage/$target/build-info.txt"
done
cp LICENSE docs/THIRD-PARTY.md "$stage/CHANGES.md" "$tstage/"
cp docs/TRS80.txt "$tstage/README.txt"
# What trs80.uf2 holds (docs/THIRD-PARTY.md): no CP/M disks. The AY-3-8910 is in
# every firmware (set-up's chime for the sound chip's level).
for l in pico-sdk-BSD-3-Clause.txt Apache-2.0.txt tinyusb-MIT.txt z80pack-MIT.txt FatFs-BSD-1-Clause.txt \
    Terminus-OFL-1.1.txt xtrs.txt Misosys.txt GPL-2.0.txt MAME-ay8910-BSD-3-Clause.txt Ayumi-MIT.txt; do
  cp "$stage/licenses/$l" "$tstage/licenses/"
done
cp lib/trs80-roms/UPSTREAM.md "$tstage/licenses/TRS-80-ROMs.txt"
cp src/trs80/roms/DIAG4P.md "$tstage/licenses/TRS-80-Diagnostic.txt"
cp src/trs80/roms/reference/NOTICE.txt "$tstage/licenses/TRS-80-ROM-set.txt"
(cd "$tstage" && sha256sum -- */FIRMWARE.UF2 */trs80.bin > SHA256SUMS)
(cd "$DIST_DIR" && rm -f "$trs80.zip" && python3 -m zipfile -c "$trs80.zip" "$trs80")

# letni-pc's ZIP (bd adn.8), as the TRS-80's.
pc=
if ((${#psram_infos[@]})); then
  pc="dvi-letni-pc-$rev"
  pstage="$DIST_DIR/$pc"
  rm -rf "$pstage"
  mkdir -p "$pstage/licenses"
  for f in "${psram_infos[@]}"; do
    dir="$(dirname "$f")"
    target="$(info "$f" target)"
    mkdir -p "$pstage/$target"
    cp "$dir/letni-pc.uf2" "$pstage/$target/FIRMWARE.UF2"
    cp "$dir/letni-pc.bin" "$pstage/$target/letni-pc.bin"
    cp "$f" "$pstage/$target/build-info.txt"
  done
  cp LICENSE docs/THIRD-PARTY.md "$stage/CHANGES.md" "$pstage/"
  cp docs/LETNI-PC.txt "$pstage/README.txt"
  # What letni-pc.uf2 holds: no Z80, no CP/M or TRS-80 disks.
  for l in pico-sdk-BSD-3-Clause.txt Apache-2.0.txt tinyusb-MIT.txt FatFs-BSD-1-Clause.txt \
      Terminus-OFL-1.1.txt Tiny386-BSD-3-Clause.txt Bellard-MIT.txt QEMU-DMA-MIT.txt emu8950-MIT.txt SeaBIOS-LGPL-3.0.txt SeaBIOS-GPL-3.0.txt \
      GPL-2.0.txt VGATEST-GPL-3.0.txt CGA_COMP-MIT.txt MAME-ay8910-BSD-3-Clause.txt Ayumi-MIT.txt; do
    cp "$stage/licenses/$l" "$pstage/licenses/"
  done
  # The built-in disk DOSTEST has FreeDOS's kernel (with SYS), shell, FORMAT
  # and EDIT (GPL-2.0): their
  # packages with the sources, as FreeDOS's release has them. (VGATEST's
  # source is on the disk itself.)
  mkdir -p "$pstage/source"
  python3 -B test/freedos/packages.py assets/pc/FD14-LiteUSB.zip "$pstage/source" KERNEL FREECOM FORMAT
  cp assets/pc/edit07d.zip "$pstage/source/FreeDOS-EDIT-0.7d.zip"
  (cd "$pstage" && sha256sum -- */FIRMWARE.UF2 */letni-pc.bin > SHA256SUMS)
  (cd "$DIST_DIR" && rm -f "$pc.zip" && python3 -m zipfile -c "$pc.zip" "$pc")
else
  echo "warning: no board with PSRAM among the builds: no letni-pc or mac ZIP" >&2
fi

# The Macintosh's ZIP (bd isx.10), as letni-pc's.
mac=
if ((${#psram_infos[@]})); then
  mac="dvi-mac-$rev"
  mstage="$DIST_DIR/$mac"
  rm -rf "$mstage"
  mkdir -p "$mstage/licenses"
  for f in "${psram_infos[@]}"; do
    dir="$(dirname "$f")"
    target="$(info "$f" target)"
    mkdir -p "$mstage/$target"
    cp "$dir/mac.uf2" "$mstage/$target/FIRMWARE.UF2"
    cp "$dir/mac.bin" "$mstage/$target/mac.bin"
    cp "$f" "$mstage/$target/build-info.txt"
  done
  cp LICENSE docs/THIRD-PARTY.md "$stage/CHANGES.md" "$mstage/"
  cp docs/MAC.txt "$mstage/README.txt"
  # What mac.uf2 holds, and its references: no disks, nothing of Apple's.
  for l in pico-sdk-BSD-3-Clause.txt Apache-2.0.txt tinyusb-MIT.txt FatFs-BSD-1-Clause.txt \
      Terminus-OFL-1.1.txt Musashi-MIT.txt MAME-maclc-BSD-3-Clause.txt Snow-MIT.txt \
      MAME-ay8910-BSD-3-Clause.txt Ayumi-MIT.txt; do
    cp "$stage/licenses/$l" "$mstage/licenses/"
  done
  (cd "$mstage" && sha256sum -- */FIRMWARE.UF2 */mac.bin > SHA256SUMS)
  (cd "$DIST_DIR" && rm -f "$mac.zip" && python3 -m zipfile -c "$mac.zip" "$mac")
fi

echo "$DIST_DIR/$release.zip"
echo "$DIST_DIR/$trs80.zip"
[[ -z "$pc" ]] || echo "$DIST_DIR/$pc.zip"
[[ -z "$mac" ]] || echo "$DIST_DIR/$mac.zip"
echo "$DIST_DIR/$guide.zip"
