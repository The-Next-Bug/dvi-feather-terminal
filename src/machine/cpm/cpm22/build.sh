#!/usr/bin/env bash
# CP/M 2.2's CCP and BDOS from Digital Research's sources (lib/dri-cpm/cpm22:
# OS2CCP.ASM, OS3BDOS.ASM with picosim's rubout change), assembled for
# MSIZE K by DRI's MAC under picosim's CP/M 2.2 on the Z80 machine (cpmrun,
# CPMRUN, made by ../cpm3/build.sh), as DRI built them (bd y6u.2).
#
#   build.sh OUTDIR MSIZE
#
# Writes OUTDIR/ccpbdos.bin, the 5632 bytes of CCP (CCP = 3400H + (MSIZE -
# 20) K, as boot.asm and bios.asm) and BDOS (CCP + 800H) that
# diskimg_gen.py --system puts on CPM22's system tracks, and the console
# log OUTDIR/mac.log. The sources keep DRI's origins (CCP 0000H, BDOS
# 0800H, which MOVCPM relocated); the copies assembled here get MSIZE's.
# At 64K this is z80pack picosim's cpm.bin byte for byte. PYTHON: the
# interpreter for diskimg_gen.py and hex2bin.py. Then CP/M 2.2's
# utilities from DRI's sources: dri22.py (PLM80: the PL/M-80 toolchain's
# directory), OUTDIR/*.com.
set -euo pipefail

out="$1"
msize="$2"
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$here/../../../.."
src="$root/lib/dri-cpm/cpm22"
python="${PYTHON:-python3}"
edit() { "$python" "$root/src/disks/diskimg_gen.py" --edit "$@"; }
work="$out/work"
mkdir -p "$work"

ccp=$(( 0x3400 + (msize - 20) * 1024 ))
bdos=$(( ccp + 0x800 ))
(( ccp % 256 == 0 && msize <= 64 )) || { echo "MSIZE $msize: no CP/M 2.2 there" >&2; exit 1; }

# The sources with the origin for MSIZE: DRI's non-test ORG line, which
# must be there once (in CR LF text, as MAC wants it).
origin() { # source copy old new
  "$python" - "$1" "$2" "$3" "$4" <<'PY'
import sys
src, dst, old, new = sys.argv[1:]
data = open(src, 'rb').read()
line = b'\torg\t' + old.encode() + b'\r\n'
if data.count(line) != 1:
    sys.exit(f'{src}: "org {old}" is not there once')
open(dst, 'wb').write(data.replace(line, b'\torg\t' + new.encode() + b'\r\n'))
PY
}
origin "$src/OS2CCP.ASM" "$work/ccp.asm" 000h "$(printf '0%04xh' "$ccp")"
origin "$src/OS3BDOS.ASM" "$work/bdos.asm" 0800h "$(printf '0%04xh' "$bdos")"

cp "$root/lib/z80pack/picosim/disks/cpm22.dsk" "$work/a.dsk"
"$python" "$root/src/disks/diskimg_gen.py" --blank FD "$work/b.dsk"
edit "$work/b.dsk" --file CCP.ASM "$work/ccp.asm" --file BDOS.ASM "$work/bdos.asm"
if ! "${CPMRUN:?}" "$here/mac.run" "$work/a.dsk" "$work/b.dsk" > "$out/mac.log" 2> "$work/cpmrun.err"; then
  cat "$out/mac.log" "$work/cpmrun.err" >&2
  exit 1
fi
# MAC lists a line with an error on the console too, its letter in
# column 1, then the address (U E412 C30000 JMP NOWHERE), as RMAC.
if tr -d '\r' < "$out/mac.log" | grep -E '^[A-Z][0-9A-F]{4} ' >&2; then
  echo "MAC reported errors (the letter before each line above); log: $out/mac.log" >&2
  exit 1
fi
# hex2bin.py fails on a byte outside the CCP's or BDOS's room.
edit "$work/b.dsk" --extract CCP.HEX "$work/ccp.hex" --extract BDOS.HEX "$work/bdos.hex"
"$python" "$here/../hex2bin.py" "$work/ccp.hex" "$ccp" 0x800 "$work/ccp.bin"
"$python" "$here/../hex2bin.py" "$work/bdos.hex" "$bdos" 0xe00 "$work/bdos.bin"
cat "$work/ccp.bin" "$work/bdos.bin" > "$out/ccpbdos.bin"

# The utilities (bd y6u.7): dri22.py, with the PL/M-80 toolchain in PLM80.
"$python" "$here/dri22.py" "$out"
