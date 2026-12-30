#!/usr/bin/env bash
# letni-pc's floppy of tools of our own: src/pc/tools/build.sh OUT_DIR
# makes OUT_DIR/TOOLS.IMG, 1.44 MB, FAT12, the same bytes every time.
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
[[ $# -eq 1 ]] || {
  echo "usage: build.sh OUT_DIR" >&2
  exit 2
}
mkdir -p "$1"
nasm -f bin -o "$1/CLRBAD.COM" "$here/clrbad.asm"
python3 -I "$here/mkfloppy.py" "$1/TOOLS.IMG" "TOOLS" \
  "$here/readme.txt=README.TXT" "$1/CLRBAD.COM" "$here/clrbad.asm=CLRBAD.ASM"
