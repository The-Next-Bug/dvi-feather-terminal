#!/usr/bin/env bash
# What letni-pc needs on a card (bd adn.4), in build/letni-pc-card/LETNIPC:
# copy that folder to the card's root.
#   BIOS.BIN, VGABIOS.BIN  SeaBIOS (lib/seabios), built here by
#                          src/pc/seabios/build.sh (the host's gcc); these,
#                          BENCH, VIDTEST, DOSTEST and TOOLS are in the firmware too, and
#                          set-up installs them (bd adn.19)
#   FREEDOS.IMG            FreeDOS 1.4's LiteUSB image (its installer, which
#                          also leaves you at a DOS prompt), from
#                          assets/pc/FD14-LiteUSB.zip (FreeDOS's release,
#                          checked against its SHA-256; see the README there)
#   BENCH.IMG              the CPU benchmark (test/pcbench, built here: nasm
#                          and the host's gcc): pick it as C: in set-up's
#                          Storage tab; it shows each phase's BIOS ticks
#   VIDTEST.IMG            the video tests (test/pcvideo, built here the same
#                          way): pick it as C: too
#   DOSTEST.IMG            other people's DOS video tests on a FreeDOS disk
#                          (test/dostests): VGATEST and the CGA
#                          Compatibility Tester
#   TOOLS.IMG              our DOS tools (src/pc/tools), a floppy for A:
# The machine boots C: from FREEDOS.IMG unless set-up's Storage tab gives
# it another image.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"
source scripts/lib/output.sh

FREEDOS_SHA256="857dcd2ebf9d3d094320154db5fb5b830acba6fb98f981a95a0ca7ab3350338b"
OUT="build/letni-pc-card/LETNIPC"
ZIP="assets/pc/FD14-LiteUSB.zip"

[[ -f lib/seabios/Makefile ]] || {
  echo "error: lib/seabios missing; run: git submodule update --init" >&2
  exit 1
}
mkdir -p "$OUT"
run_step "letni-pc: SeaBIOS" build pc-seabios.log src/pc/seabios/build.sh build/seabios
cp build/seabios/BIOS.BIN build/seabios/VGABIOS.BIN "$OUT/"

echo "$FREEDOS_SHA256  $ZIP" | sha256sum -c --status || {
  echo "error: $ZIP missing or not FreeDOS's release (SHA-256)" >&2
  exit 1
}
unzip -p "$ZIP" FD14LITE.img > "$OUT/FREEDOS.IMG"
run_step "letni-pc: the CPU benchmark" build pc-bench.log test/pcbench/build.sh build/pcbench
cp build/pcbench/BENCH.IMG "$OUT/"
run_step "letni-pc: the video tests" build pc-video.log test/pcvideo/build.sh build/pcvideo
cp build/pcvideo/VIDTEST.IMG "$OUT/"
run_step "letni-pc: the DOS video tests" build pc-dostests.log test/dostests/build.sh build/dostests
cp build/dostests/DOSTEST.IMG "$OUT/"
run_step "letni-pc: the tools floppy" build pc-tools.log src/pc/tools/build.sh build/pctools
cp build/pctools/TOOLS.IMG "$OUT/"
echo "     $OUT: BIOS.BIN, VGABIOS.BIN, FREEDOS.IMG, BENCH.IMG, VIDTEST.IMG, DOSTEST.IMG, TOOLS.IMG (copy LETNIPC to the card's root)"
