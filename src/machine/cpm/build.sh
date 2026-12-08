#!/usr/bin/env bash
# Assemble the CP/M 2.2 boot loader and BIOS (boot.asm, bios.asm) into
# OUTDIR/boot.bin and OUTDIR/bios.bin, and WORMS, XLS, XPIP, XERA, TERMTEST,
# ALTSCR, MEM, HWINFO, AYTEST, AYPLAY and AYTRACK (worms.asm, xls.asm, xpip.asm and xera.asm with xfer.inc,
# termtest.asm, altscr.asm, mem.asm, hwinfo.asm, aytest.asm, ayplay.asm, aytrack.asm; Z80 mnemonics; most
# with console.inc, the AY tools with ay.inc) into OUTDIR/*.com,
# CLS (cls.asm), z80pack's tools (lib/z80pack/cpmtools) and CP/M 3's boot
# loader (OUTDIR/boot3.bin), with z80pack's z80asm, built here from
# lib/z80pack/z80asm with the host C compiler (CC, default cc). Checks that
# they fit the system tracks: the loader one sector, the BIOS's code and
# tables the 7 sectors after CCP and BDOS, its data area below the boot ROM
# page (FF00H). Run by src/disks/diskimg.cmake.
set -euo pipefail

out="$1"
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
z80asm_src="$here/../../../lib/z80pack/z80asm"
mkdir -p "$out"

if [[ ! -x "$out/z80asm" || "$out/z80asm" -ot "$z80asm_src/z80asm.c" ]]; then
  "${CC:-cc}" -O2 -w -o "$out/z80asm" "$z80asm_src"/*.c
fi

asm() { # source binary listing [z80asm options: 8080 mnemonics by default]
  # From here: INCLUDE names are relative to the working directory.
  (cd "$here" && "$out/z80asm" ${4--8 -x} -fb -sn -p0 -l"$3" -o"$2" "$1") > "$out/z80asm.log" 2>&1 ||
    { cat "$out/z80asm.log" >&2; exit 1; }
  grep -q "^0 error(s)" "$out/z80asm.log" || { cat "$out/z80asm.log" >&2; exit 1; }
}
asm "$here/boot.asm" "$out/boot.bin" "$out/boot.lis"
asm "$here/bios.asm" "$out/bios.bin" "$out/bios.lis"
asm "$here/worms.asm" "$out/worms.com" "$out/worms.lis" ""
asm "$here/xls.asm" "$out/xls.com" "$out/xls.lis" ""
asm "$here/xpip.asm" "$out/xpip.com" "$out/xpip.lis" ""
asm "$here/xera.asm" "$out/xera.com" "$out/xera.lis" ""
asm "$here/termtest.asm" "$out/termtest.com" "$out/termtest.lis" ""
asm "$here/altscr.asm" "$out/altscr.com" "$out/altscr.lis" ""
asm "$here/mem.asm" "$out/mem.com" "$out/mem.lis" ""
asm "$here/hwinfo.asm" "$out/hwinfo.com" "$out/hwinfo.lis" ""
asm "$here/aytest.asm" "$out/aytest.com" "$out/aytest.lis" ""
asm "$here/ayplay.asm" "$out/ayplay.com" "$out/ayplay.lis" ""
asm "$here/aytrack.asm" "$out/aytrack.com" "$out/aytrack.lis" ""
asm "$here/cls.asm" "$out/cls.com" "$out/cls.lis" "-8"

# z80pack's own tools for its machines (lib/z80pack/cpmtools, bd y6u.13),
# with its Makefile's options: BYE, RESET (port A0h), SW8080, SWZ80, CPU
# (the CPU switch), MEMMAP and SURVEY (Z80).
z80pack="$here/../../../lib/z80pack"
for tool in bye cpu reset sw8080 swz80 memmap; do
  asm "$z80pack/cpmtools/$tool.asm" "$out/$tool.com" "$out/$tool.lis" "-8"
done
asm "$z80pack/cpmtools/survey.mac" "$out/survey.com" "$out/survey.lis" "-e20"
sed 's/$/\r/' "$z80pack/cpmtools/survey.mac" > "$out/survey.mac" # CP/M text: CR LF
# CP/M 3's boot loader (picosim's, lib/z80pack/picosim/srccpm3): track 0
# sector 1 of CPM31, loading CPMLDR.COM from sector 2 to 0100H.
asm "$z80pack/picosim/srccpm3/boot.asm" "$out/boot3.bin" "$out/boot3.lis" "-8"

size() { stat -c %s "$1"; }
(( $(size "$out/boot.bin") <= 128 )) || { echo "boot.bin is over one sector" >&2; exit 1; }
(( $(size "$out/boot3.bin") <= 128 )) || { echo "boot3.bin is over one sector" >&2; exit 1; }
(( $(size "$out/bios.bin") <= 7 * 128 )) || { echo "bios.bin is over 7 sectors" >&2; exit 1; }
enddat=$(sed -n 's/.*ENDDAT *\([0-9a-f]\{4\}\).*/\1/p' "$out/bios.lis" | tail -1)
[[ -n "$enddat" ]] || { echo "ENDDAT not in bios.lis" >&2; exit 1; }
(( 16#$enddat <= 16#ff00 )) || { echo "BIOS data ends at $enddat, in the boot ROM page" >&2; exit 1; }
