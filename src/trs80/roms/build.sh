#!/usr/bin/env bash
# Assemble the Model 4 ROM set from source (src/trs80/roms/*.asm, bd
# v0z.3): the Gen 2 image (MODEL4G2.ROM), the XDROM and XROM v3.33 images
# (XDROM.ROM and XROM.ROM, one source behind the IF XDROM conditional,
# -dXDROM=1/0) and the XDROM Diagnostic image (XDROMDIAG.ROM) into
# OUTDIR/*.ROM, 14 KB each (TRS80_ROM_SIZE), with z80pack's z80asm, built
# here from lib/z80pack/z80asm with the host C compiler (CC, default cc).
# Each image INCLUDEs the Gen 2's ROM A, the shared ROM B and its ROM C;
# the Diagnostic boots through the stock Gen 2 ROM A's entries (reset
# 3015H, NMI 3039H) with no patching. Fails unless the images come out at
# the published checksums (the plan's table, documented below) and the
# Diagnostic's own facts. Run by src/trs80/CMakeLists.txt (target
# trs80_romset); the byte-exact test against the reference images is the
# romset test (bd v0z.5).
set -euo pipefail

out="$1"
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
z80asm_src="$here/../../../lib/z80pack/z80asm"
mkdir -p "$out"

if [[ ! -x "$out/z80asm" || "$out/z80asm" -ot "$z80asm_src/z80asm.c" ]]; then
  "${CC:-cc}" -O2 -w -o "$out/z80asm" "$z80asm_src"/*.c
fi

asm() { # source binary listing [z80asm options]
  # From here: INCLUDE names are relative to the working directory. No -8:
  # these are Z80 sources (it selects the 8080 instruction set).
  (cd "$here" && "$out/z80asm" -fb -sn -p0 ${4-} -l"$3" -o"$2" "$1") > "$out/z80asm.log" 2>&1 ||
    { cat "$out/z80asm.log" >&2; exit 1; }
  grep -q "^0 error(s)" "$out/z80asm.log" || { cat "$out/z80asm.log" >&2; exit 1; }
}
asm "$here/image-model4g2.asm" "$out/MODEL4G2.ROM" "$out/model4g2.lis" ""
asm "$here/image-xdrom.asm" "$out/XDROM.ROM" "$out/xdrom.lis" "-dXDROM=1"
asm "$here/image-xrom.asm" "$out/XROM.ROM" "$out/xrom.lis" "-dXDROM=0"
asm "$here/image-xdromdiag.asm" "$out/XDROMDIAG.ROM" "$out/xdromdiag.lis" ""

# The 16-bit sums per region - ROM A (0000-1FFF), ROM B (2000-2FFF), ROM C
# (3000-37FF) - at the published values: Gen 2 8F46/407C/48BC, XDROM
# 8F46/407C/5C1A, XROM 8F46/407C/5C1D (the plan's table). The standard
# ROMs' published C sums exclude the printer pass-through bytes at
# 37E8H-37E9H - FF FF in the image, which trs80_memory.c overwrites with
# the printer status at reset: published = raw - 0x1FE (Gen 2's raw 4ABA
# is the published 48BC). The XDROM chip's 37E8H/37E9H are 00 00, so its
# published sums are the raw ones. The Diagnostic has no published C sum:
# gate its A and B sums, its entries - the cold start at 3015H (LD
# SP,4100H = 31 00 41) and the NMI entry at 3039H (JP 3629H = C3 29 36),
# where the stock Gen 2 ROM A's reset and NMI jumps land - and its
# unprogrammed FFH tail (376FH-37FFH, 145 bytes) instead.

size() { stat -c %s "$1"; }
expect() { # actual expected what
  [[ "$1" == "$2" ]] || { echo "$3: $1, expected $2" >&2; exit 1; }
}
region_sum() { # file lo hi -> XXXX, the 16-bit sum of the bytes lo..hi
  tail -c +"$((16#$2 + 1))" "$1" | head -c "$((16#$3 - 16#$2 + 1))" |
    od -An -tu1 -v | awk '{for (i = 1; i <= NF; i++) s += $i} END {printf "%04X\n", s % 65536}'
}
bytes_at() { # file addr count -> the bytes, lowercase hex
  tail -c +"$((16#$2 + 1))" "$1" | head -c "$3" | od -An -tx1 -v | tr -d ' \n'
}

for rom in MODEL4G2 XDROM XROM XDROMDIAG; do
  (( $(size "$out/$rom.ROM") == 14336 )) || { echo "$rom.ROM is not 14336 bytes" >&2; exit 1; }
done

expect "$(region_sum "$out/MODEL4G2.ROM" 0000 1FFF)" 8F46 "MODEL4G2.ROM ROM A"
expect "$(region_sum "$out/MODEL4G2.ROM" 2000 2FFF)" 407C "MODEL4G2.ROM ROM B"
expect "$(region_sum "$out/MODEL4G2.ROM" 3000 37FF)" 4ABA "MODEL4G2.ROM ROM C (raw; published 48BC)"
expect "$(bytes_at "$out/MODEL4G2.ROM" 37E8 2)" ffff "MODEL4G2.ROM's pass-through bytes"
expect "$(region_sum "$out/XDROM.ROM" 0000 1FFF)" 8F46 "XDROM.ROM ROM A"
expect "$(region_sum "$out/XDROM.ROM" 2000 2FFF)" 407C "XDROM.ROM ROM B"
expect "$(region_sum "$out/XDROM.ROM" 3000 37FF)" 5C1A "XDROM.ROM ROM C"
expect "$(bytes_at "$out/XDROM.ROM" 37E8 2)" 0000 "XDROM.ROM's 37E8H (the chip's are 00 00)"
expect "$(region_sum "$out/XROM.ROM" 0000 1FFF)" 8F46 "XROM.ROM ROM A"
expect "$(region_sum "$out/XROM.ROM" 2000 2FFF)" 407C "XROM.ROM ROM B"
expect "$(region_sum "$out/XROM.ROM" 3000 37FF)" 5C1D "XROM.ROM ROM C"
expect "$(bytes_at "$out/XROM.ROM" 37E8 2)" 0000 "XROM.ROM's 37E8H (the chip's are 00 00)"
expect "$(region_sum "$out/XDROMDIAG.ROM" 0000 1FFF)" 8F46 "XDROMDIAG.ROM ROM A"
expect "$(region_sum "$out/XDROMDIAG.ROM" 2000 2FFF)" 407C "XDROMDIAG.ROM ROM B"
expect "$(bytes_at "$out/XDROMDIAG.ROM" 3015 3)" 310041 "XDROMDIAG.ROM's cold start"
expect "$(bytes_at "$out/XDROMDIAG.ROM" 3039 3)" c32936 "XDROMDIAG.ROM's NMI entry"
expect "$(bytes_at "$out/XDROMDIAG.ROM" 376F 145)" "$(printf 'ff%.0s' {1..145})" "XDROMDIAG.ROM's tail"