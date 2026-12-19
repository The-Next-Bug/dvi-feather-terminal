#!/usr/bin/env python3
"""DIAG4P.ROM's bytes (bd v0z.1): the vendored Model 4P diagnostic padded.

Usage: test_diag4p.py DIAG4P.ROM trs80m4pdiag.bin trs80m4pdiag.hex

DIAG4P.ROM is the one src/trs80/CMakeLists.txt builds (from the bin, with
roms/diag4p_gen.py), so the build has to have run; the test checks:

- the bin is the bytes the hex file has at 0000H (upstream's two, in step);
- the image is the bin padded with FFh to 14336 (TRS80_ROM_SIZE);
- the image's CRC-32 is what apps/trs80/model4.c's known[] has it as
  ("Adrian Black 4P Diagnostic"), so the app knows it.
"""

import sys
import zlib

TRS80_ROM_SIZE = 0x3800
CRC = 0x6818622B  # apps/trs80/model4.c, known[]


def intel_hex(path):
    data = bytearray()
    base = 0
    with open(path) as f:
        for lineno, line in enumerate(f, 1):
            line = line.strip()
            if not line:
                continue
            if not line.startswith(":"):
                sys.exit("%s:%d: not an Intel HEX record" % (path, lineno))
            record = bytes.fromhex(line[1:])
            count, address, kind = record[0], (record[1] << 8) | record[2], record[3]
            body, checksum = record[4:-1], record[-1]
            if sum(record) & 0xFF:
                sys.exit("%s:%d: bad checksum" % (path, lineno))
            if kind == 0x00:
                if base + address + count > len(data):
                    data.extend(b"\x00" * (base + address + count - len(data)))
                data[base + address : base + address + count] = body
            elif kind == 0x01:
                break
            elif kind == 0x04:
                base = ((body[0] << 8) | body[1]) << 16
            else:
                sys.exit("%s:%d: record type %02X" % (path, lineno, kind))
    return bytes(data)


image_path, bin_path, hex_path = sys.argv[1:4]
with open(bin_path, "rb") as f:
    bin_bytes = f.read()
hex_bytes = intel_hex(hex_path)
if hex_bytes != bin_bytes:
    sys.exit("%s and %s differ" % (bin_path, hex_path))

with open(image_path, "rb") as f:
    image = f.read()
want = bin_bytes + b"\xff" * (TRS80_ROM_SIZE - len(bin_bytes))
if image != want:
    sys.exit("%s is not the bin padded with FFh to %d bytes" % (image_path, TRS80_ROM_SIZE))
crc = zlib.crc32(image)
if crc != CRC:
    sys.exit("%s: CRC-32 %08x, known[] has %08x" % (image_path, crc, CRC))
print("DIAG4P.ROM: %d bytes, bin %d bytes, CRC-32 %08x" % (len(image), len(bin_bytes), crc))