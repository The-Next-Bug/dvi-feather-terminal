#!/usr/bin/env python3
"""DIAG4P.ROM: misterblack1's Model 4P diagnostic (lib/trs80-diagnosticrom,
GPL-2.0; bd v0z.1) as the TRS-80's 14 KB ROM image.

Usage: diag4p_gen.py trs80m4pdiag.bin OUT.ROM

The diagnostic is a boot ROM at 0000H that runs with no stack and no RAM at
all (its variables are in registers); the image is its bytes padded with
FFh to TRS80_ROM_SIZE (0x3800, src/trs80/trs80.h), the size the app loads
a ROM as. The 1308 bytes fit a 2716 EPROM, as upstream's say. src/trs80/
CMakeLists.txt builds it beside the other ROMs; the harness's trs80-diag4p
boots it. A test checks the result byte for byte.
"""

import sys

TRS80_ROM_SIZE = 0x3800  # src/trs80/trs80.h

with open(sys.argv[1], "rb") as f:
    code = f.read()
if len(code) > TRS80_ROM_SIZE:
    sys.exit("%s: %d bytes, over %d" % (sys.argv[1], len(code), TRS80_ROM_SIZE))
with open(sys.argv[2], "wb") as f:
    f.write(code + b"\xff" * (TRS80_ROM_SIZE - len(code)))