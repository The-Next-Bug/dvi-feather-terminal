#!/usr/bin/env bash
# letni-pc's disk of other people's DOS video tests (bd adn.18.10):
#   test/dostests/build.sh OUT_DIR
# makes OUT_DIR/DOSTEST.IMG, a small FreeDOS disk (test/freedos/mkboot.py)
# with VGATEST and its source (lib/vgatest, GPL-3.0-or-later) and the CGA
# Compatibility Tester (lib/cga_comp, MIT), each with its text; a test piece
# of ours for the AdLib (fmtest.asm); and FreeDOS's FORMAT, SYS and EDIT, enough
# to make another disk that starts (bd adn.10). EDIT is 0.7d, not the LiteUSB's
# 0.9b, whose package lacks the source of the library in it (assets/pc/README.md).
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$here/../.."
[[ $# -eq 1 ]] || {
  echo "usage: build.sh OUT_DIR" >&2
  exit 2
}
mkdir -p "$1"
out="$(cd "$1" && pwd)"

# The source, the same bytes every time.
python3 -I - "$root/lib/vgatest" "$out/VGATSRC.ZIP" <<'PY'
import os, sys, zipfile
src, out = sys.argv[1:]
names = sorted(os.path.relpath(os.path.join(d, f), src) for d, _, fs in os.walk(src) for f in fs)
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
    for name in names:
        if not name.endswith(".EXE"):
            with open(os.path.join(src, name), "rb") as f:
                z.writestr(zipfile.ZipInfo(name, (2026, 9, 5, 0, 0, 0)), f.read(), zipfile.ZIP_DEFLATED)
PY
nasm -f bin -o "$out/FMTEST.COM" "$here/fmtest.asm"
mkdir -p "$out/cga_comp"
unzip -qo "$root/lib/cga_comp/CGA_COMP.ZIP" CGA_COMP.EXE CGA_COMP.TXT -d "$out/cga_comp"
mkdir -p "$out/edit"
unzip -qojLL "$root/assets/pc/edit07d.zip" bin/edit.exe bin/edit.hlp -d "$out/edit"
files=("$root/lib/vgatest/VGATEST0.EXE" "$root/lib/vgatest/README=VGATEST.TXT"
  "$root/lib/vgatest/COPYING=COPYING.TXT" "$out/VGATSRC.ZIP"
  "$out/cga_comp/CGA_COMP.EXE" "$out/cga_comp/CGA_COMP.TXT"
  "$root/lib/cga_comp/LICENSE=CGA_COMP.LIC" "$out/FMTEST.COM"
  "$out/edit/edit.exe=EDIT.EXE" "$out/edit/edit.hlp=EDIT.HLP")
python3 -I "$root/test/freedos/mkboot.py" --autoexec "$here/autoexec.bat" \
  --package FORMAT:FORMAT.EXE --package KERNEL:SYS.COM \
  "$root/assets/pc/FD14-LiteUSB.zip" "$out/DOSTEST.IMG" "${files[@]}"
