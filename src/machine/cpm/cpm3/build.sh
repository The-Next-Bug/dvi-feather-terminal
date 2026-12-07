#!/usr/bin/env bash
# Make CP/M 3's CPM3.SYS with our banked BIOS (bnkbios3.asm, gencpm.dat)
# the way picosim's SYSGEN.SUB does, and CPMLDR.COM as its CPMLDR.SUB
# does, by running DRI's RMAC, LINK and GENCPM under CP/M 3 on the Z80
# machine: cpmrun (cpmrun.c with src/machine/machine.c and z80pack's CPU,
# built here with the host C compiler, CC, default cc) boots picosim's
# cpm3-1.dsk (only to run the tools) and types sysgen.run.
#
#   build.sh OUTDIR
#
# Writes OUTDIR/cpm3.sys, OUTDIR/cpmldr.com (with picosim's LDRBIOS: CPM31's
# system tracks), OUTDIR/vt100dyn.com (picosim's, quieter),
# OUTDIR/profile.sub, OUTDIR/readme.txt and
# OUTDIR/cpm3gen.dsk (the work disk, made from a blank one: our sources,
# DRI's SCB.ASM, picosim's LDRBIOS.ASM and SUBMIT files, and this build's
# RELs, SPRs, CPMLDR.COM and CPM3.SYS: the same SYSGEN.SUB run on the
# machine makes the same system; bd y6u.13), the console
# log OUTDIR/sysgen.log, and dri3.py's outputs from DRI's sources (the
# BDOS modules RESBDOS3.SPR and BNKBDOS3.SPR, CCP.COM, CPMLDR.REL, the
# utilities, the PL/M ones too since bd y6u.8; its log OUTDIR/dri3.log).
# Fails if a step reports an error or the common part of the system grows
# (the TPA must stay 61K). Run by src/disks/diskimg.cmake (PYTHON: the
# interpreter for diskimg_gen.py; PLM80: the PL/M-80 toolchain's
# directory, src/machine/cpm/plm80/build.sh's output, for dri3.py).
set -euo pipefail

out="$1"
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$here/../../../.."
z80pack="$root/lib/z80pack"
disks="$z80pack/picosim/disks"
edit() { "${PYTHON:-python3}" "$root/src/disks/diskimg_gen.py" --edit "$@"; }
blank() { "${PYTHON:-python3}" "$root/src/disks/diskimg_gen.py" --blank FD "$1"; }
files="$z80pack/picosim/files/cpm3"
dri="$root/lib/dri-cpm/cpm3"
work="$out/cpm3work"
mkdir -p "$work"

"${CC:-cc}" -O2 -w -o "$out/cpmrun" -I"$root/src/machine" -I"$root/src/machine/z80pack" -I"$root/src/clock" \
  -I"$z80pack/z80core" -I"$z80pack/iodevices" "$here/cpmrun.c" "$root/src/machine/machine.c" \
  "$root/src/clock/datetime.c" \
  "$z80pack"/z80core/sim{glb,core,z80,z80-cb,z80-dd,z80-ddcb,z80-ed,z80-fd,z80-fdcb}.c \
  "$z80pack/iodevices/sd-fdc.c"

# CP/M 3's own parts from DRI's sources (John Elliott's build tree,
# lib/dri-cpm/cpm3; bd y6u.11): RMAC, MAC and LINK under CP/M 3 in
# cpmrun (dri3.py --compare, by hand, checks them against picosim's).
CPMRUN="$out/cpmrun" "${PYTHON:-python3}" "$here/dri3.py" "$out"

# CP/M text files end their lines in CR LF.
sed 's/$/\r/' "$here/bnkbios3.asm" > "$work/bnkbios3.asm"
sed 's/$/\r/' "$here/gencpm.dat" > "$work/gencpm.dat"
sed 's/$/\r/' "$z80pack/picosim/srccpm3/ldrbios.asm" > "$work/ldrbios.asm"
# CPM31's PROFILE.SUB without picosim's SETDEFs: our BIOS sets their
# defaults (bd f8w.9), so the boot prints no tables; README.TXT says how
# to change them.
sed 's/$/\r/' "$here/profile.sub" > "$out/profile.sub"
sed 's/$/\r/' "$here/readme.txt" > "$out/readme.txt"

# A: only boots CP/M 3 to run the tools. B: is the work disk, from a
# blank one: the BDOS modules, CPMLDR.REL and GENCPM.COM built from
# DRI's sources (GENCPM makes CPM3.SYS from the former; CPM3GEN ships
# them), DRI's SCB.ASM, our BIOS and picosim's LDRBIOS and SUBMIT files.
# C: has the tree's RMAC and LINK (lib/dri-cpm/cpm3).
cp "$disks/cpm3-1.dsk" "$work/a.dsk"
blank "$work/b.dsk"
blank "$work/c.dsk"
edit "$work/b.dsk" --file BNKBIOS3.ASM "$work/bnkbios3.asm" --file GENCPM.DAT "$work/gencpm.dat" \
  --file SCB.ASM "$dri/SCB.ASM" --file LDRBIOS.ASM "$work/ldrbios.asm" \
  --file RESBDOS3.SPR "$out/resbdos3.spr" --file BNKBDOS3.SPR "$out/bnkbdos3.spr" \
  --file CPMLDR.REL "$out/cpmldr.rel" --file GENCPM.COM "$out/gencpm.com" \
  --file SYSGEN.SUB "$files/SYSGEN.SUB" --file CPMLDR.SUB "$files/CPMLDR.SUB"
edit "$work/c.dsk" --file RMAC.COM "$dri/RMAC.CPM" --file LINK.COM "$dri/LINK.CPM"

if ! "$out/cpmrun" "$here/sysgen.run" "$work/a.dsk" "$work/b.dsk" "$work/c.dsk" \
    > "$out/sysgen.log" 2> "$work/cpmrun.err"; then
  cat "$out/sysgen.log" "$work/cpmrun.err" >&2
  exit 1
fi
# RMAC lists a line with an error with its letter in column 1, then the
# address (U0218 C30000  JMP NOWHERE).
if tr -d '\r' < "$out/sysgen.log" | grep -E '^[A-Z][0-9A-F]{4} ' >&2; then
  echo "RMAC reported errors (the letter before each line above); log: $out/sysgen.log" >&2
  exit 1
fi
# GENCPM's map: the TPA ends at RESBDOS3, at F500H in picosim's system
# (61K); no lower.
resbdos=$(sed -n 's/^ RESBDOS3 SPR  \([0-9A-F]\{4\}\)H.*/\1/p' "$out/sysgen.log" | tail -1)
[[ -n "$resbdos" ]] && (( 16#$resbdos >= 16#F500 )) ||
  { grep "SPR" "$out/sysgen.log" >&2; echo "CP/M 3's TPA is below 61K" >&2; exit 1; }

edit "$work/b.dsk" --extract CPM3.SYS "$out/cpm3.sys" --extract CPMLDR.COM "$out/cpmldr.com"
# The boot loader (src/machine/cpm/build.sh's boot3.bin, picosim's
# srccpm3/boot.asm) loads 25 sectors of CPMLDR.COM.
(( $(stat -c %s "$out/cpmldr.com") <= 25 * 128 )) ||
  { echo "CPMLDR.COM is over the 25 sectors the boot loader loads" >&2; exit 1; }

# VT100DYN (PROFILE.SUB's RSX) without its "Try DEVICE CONSOLE [PAGE]"
# help (bd f8w.9): a $ after "RSX loaded and initialized." ends the
# BDOS 9 message there; nothing moves.
"${PYTHON:-python3}" - "$files/VT100DYN.COM" "$out/vt100dyn.com" <<'PY'
import sys
data = open(sys.argv[1], 'rb').read()
text = b'RSX loaded and initialized.\r\n'
at = data.find(text + b'\nTry')
if at < 0 or data.count(text) != 1:
    sys.exit('VT100DYN.COM: its help text is not where it was')
at += len(text)
open(sys.argv[2], 'wb').write(data[:at] + b'$' + data[at + 1:])
PY
cp "$work/b.dsk" "$out/cpm3gen.dsk"
