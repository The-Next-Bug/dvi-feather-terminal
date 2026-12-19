#!/usr/bin/env python3
"""The Model 4 ROM set as the build makes it (bd v0z.4, v0z.5).

Usage: test_romset.py ROMSET_DIR REFERENCE_DIR

ROMSET_DIR is the build's src/trs80/roms output — MODEL4G2.ROM, XDROM.ROM,
XROM.ROM and XDROMDIAG.ROM, made by roms/build.sh with z80pack's z80asm
from the sources in src/trs80/roms/ — and REFERENCE_DIR the checked-in
reference images (src/trs80/roms/reference). The extraction's own gates —
the rows rebuild the references, the published checksums, the Gen 1
cross-check against lib/trs80-roms/model4.rom, the XDROM/XROM diff bytes,
the Diagnostic's facts — are the romref test's (bd v0z.2); this is the
byte-exact comparison of the built images against the references, with
the facts that keep the comparison honest if a reference ever changes:

- every image is 14336 bytes (TRS80_ROM_SIZE) and byte-identical to its
  reference (m4v20.rom, xdrom333.rom, xrom333.rom, xdromdiag-full.rom);
- all four share the Gen 2's ROM A and B — the first 12 KB, the images
  differing only in ROM C;
- XDROM and XROM differ at exactly the three padding spots (31A4H,
  3527H and 37E7H — 31A4H-31A5H and 3527H-3528H are pairs, five bytes
  over three spots), with the table's values;
- XDROMDIAG.ROM's ROM C is the 2 KB Diagnostic (reference/xdromdiag.rom,
  2048 bytes) at its run addresses, with its cold start at 3015H (LD
  SP,4100H = 31 00 41), its NMI entry at 3039H (JP 3629H = C3 29 36) and
  its unprogrammed FFH tail from 376FH.
"""

import sys

TRS80_ROM_SIZE = 0x3800
IMAGE_REF = [("MODEL4G2.ROM", "m4v20.rom"), ("XDROM.ROM", "xdrom333.rom"),
             ("XROM.ROM", "xrom333.rom"), ("XDROMDIAG.ROM", "xdromdiag-full.rom")]
# The three padding spots, address, XDROM byte, XROM byte (docs/ideas/
# xdrom-from-source.md, "XDROM vs XROM").
PADS = [(0x31A4, 0x28, 0x01), (0x31A5, 0x0E, 0x27),
        (0x3527, 0x54, 0x7D), (0x3528, 0x72, 0x5B), (0x37E7, 0x04, 0x03)]

if len(sys.argv) != 3:
    sys.exit("usage: test_romset.py ROMSET_DIR REFERENCE_DIR")
romset_dir, ref_dir = sys.argv[1:3]


def read(path):
    with open(path, "rb") as f:
        return f.read()


images = {}
for name, ref in IMAGE_REF:
    image = read("%s/%s" % (romset_dir, name))
    reference = read("%s/%s" % (ref_dir, ref))
    if len(image) != TRS80_ROM_SIZE:
        sys.exit("%s is %d bytes, not %d" % (name, len(image), TRS80_ROM_SIZE))
    if len(reference) != TRS80_ROM_SIZE:
        sys.exit("reference/%s is %d bytes, not %d"
                 % (ref, len(reference), TRS80_ROM_SIZE))
    if image != reference:
        at = next(i for i in range(TRS80_ROM_SIZE) if image[i] != reference[i])
        sys.exit("%s differs from %s at %04X: %02X, not %02X"
                 % (name, ref, at, image[at], reference[at]))
    images[name] = image

# The Gen 2's ROM A and B are shared: the first 12 KB identical in all four.
ab = images["MODEL4G2.ROM"][:0x3000]
for name, image in images.items():
    if image[:0x3000] != ab:
        sys.exit("%s's ROM A/B differ from MODEL4G2.ROM's" % name)

# XDROM vs XROM: exactly the padding spots, with the table's values.
xd, xr = images["XDROM.ROM"], images["XROM.ROM"]
diff = [i for i in range(TRS80_ROM_SIZE) if xd[i] != xr[i]]
if diff != [addr for addr, _, _ in PADS]:
    sys.exit("XDROM and XROM differ at %s, not at the padding spots %s"
             % (["%04X" % i for i in diff], ["%04X" % a for a, _, _ in PADS]))
for addr, xd_byte, xr_byte in PADS:
    if xd[addr] != xd_byte or xr[addr] != xr_byte:
        sys.exit("padding at %04X: XDROM %02X (want %02X), XROM %02X (want %02X)"
                 % (addr, xd[addr], xd_byte, xr[addr], xr_byte))

# XDROMDIAG.ROM's ROM C: the 2 KB Diagnostic at its run addresses.
diag = images["XDROMDIAG.ROM"][0x3000:]
ref_diag = read("%s/xdromdiag.rom" % ref_dir)
if len(ref_diag) != 2048:
    sys.exit("reference/xdromdiag.rom is %d bytes, not 2048" % len(ref_diag))
if diag != ref_diag:
    at = next(i for i in range(len(diag)) if diag[i] != ref_diag[i])
    sys.exit("XDROMDIAG.ROM's ROM C differs from the Diagnostic at %04X" % (0x3000 + at))
if diag[0x15:0x18] != bytes.fromhex("310041"):
    sys.exit("the Diagnostic's cold start at 3015H is not 31 00 41 (LD SP,4100H)")
if diag[0x39:0x3C] != bytes.fromhex("c32936"):
    sys.exit("the Diagnostic's NMI entry at 3039H is not C3 29 36 (JP 3629H)")
if diag[0x76F:] != b"\xff" * 145:
    sys.exit("the Diagnostic's tail from 376FH is not 145 bytes of FFH")

print("romset: four images, %d bytes each, byte-exact against the references; "
      "XDROM/XROM differ at the three padding spots; the Diagnostic's facts hold"
      % TRS80_ROM_SIZE)