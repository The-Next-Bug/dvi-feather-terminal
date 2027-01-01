#!/usr/bin/env python3
"""trs80_boot.c from hdboot1.asm and hdboot.asm as tools/mras.py made them:

    boot_gen.py SECTOR LOADER OUTPUT

The sector is there twice: alone, and as the one track of a DMK image, which
the floppy disk controller shows the ROM (wd1793.h)."""

import sys

PAGES = 8  # as hdboot1.asm has it
TABLE = 128


def flat(name, org, size):
    with open(name, "rb") as f:
        module = f.read()
    made, at = bytearray(size), 0
    while module[at] != 2:
        kind, length = module[at], module[at + 1]
        length += 256 if length < 3 and kind == 1 or length == 0 else 0
        if kind == 1:
            to = (module[at + 2] | module[at + 3] << 8) - org
            data = module[at + 4 : at + 2 + length]
            if to < 0 or to + len(data) > size:
                sys.exit("boot_gen: %s does not fit in %d bytes at %04X" % (name, size, org))
            made[to : to + len(data)] = data
        at += 2 + length
    return bytes(made)


def crc(data):
    value = 0xFFFF
    for b in data:
        value ^= b << 8
        for _ in range(8):
            value = (value << 1 ^ (0x1021 if value & 0x8000 else 0)) & 0xFFFF
    return value.to_bytes(2, "big")


def track(sector):
    header = b"\xa1\xa1\xa1\xfe\0\0\1\1"
    data = b"\xa1\xa1\xa1\xfb" + sector
    gap = bytes(12)
    made = gap + header + crc(header) + b"\x4e" * 22 + gap + data + crc(data) + b"\x4e" * 24
    mark = TABLE + len(gap) + 3
    return (0x8000 | mark).to_bytes(2, "little") + bytes(TABLE - 2) + made


def array(name, data):
    lines = ["\t" + " ".join("0x%02x," % b for b in data[i : i + 16]) for i in range(0, len(data), 16)]
    return "const uint8_t %s[%d] = {\n%s\n};\n" % (name, len(data), "\n".join(lines))


def main():
    sector, loader = flat(sys.argv[1], 0x4300, 256), flat(sys.argv[2], 0x7000, PAGES * 256)
    made = track(sector)
    with open(sys.argv[3], "w") as f:
        f.write('// Made by src/trs80/dos/boot_gen.py.\n#include "trs80_boot.h"\n\n')
        f.write("const unsigned trs80_boot_track_len = %d;\n" % len(made))
        f.write(array("trs80_boot_track", made) + array("trs80_boot_sector", sector) + array("trs80_boot_loader", loader))


main()
