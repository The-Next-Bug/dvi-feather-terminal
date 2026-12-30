#!/usr/bin/env python3
"""Make a 1.44 MB FAT12 floppy image: mkfloppy.py OUT.IMG LABEL FILE[=NAME] ...

The FILEs go into its root, as NAME or their own names; .TXT and .ASM get
DOS's line ends. It is no system disk: its boot sector goes on to the next
one the BIOS starts from (INT 18h), so it may stay in A:.
"""

import os
import struct
import sys

SECTOR = 512
SECTORS = 2880
FATS, FAT_SECTORS, ROOT_ENTRIES = 2, 9, 224
DATA = 1 + FATS * FAT_SECTORS + ROOT_ENTRIES * 32 // SECTOR
CLUSTERS = SECTORS - DATA  # of a sector each
STAMP = struct.pack("<HH", 12 << 11, (2026 - 1980) << 9 | 12 << 5 | 30)  # 2026-12-30, noon


def main():
    if len(sys.argv) < 4:
        sys.exit(__doc__.splitlines()[0])
    out, label, files = sys.argv[1], sys.argv[2], sys.argv[3:]
    name11 = label.ljust(11).encode()
    boot = bytearray(SECTOR)
    boot[0:3] = b"\xeb\x3c\x90"  # to 3Eh
    boot[3:11] = b"LETNI-PC"
    struct.pack_into("<HBHBHHBHHHII", boot, 11, SECTOR, 1, 1, FATS, ROOT_ENTRIES, SECTORS, 0xF0, FAT_SECTORS, 18, 2, 0, 0)
    boot[38] = 0x29
    struct.pack_into("<I", boot, 39, 0x1E7A1C01)
    boot[43:54] = name11
    boot[54:62] = b"FAT12   "
    boot[62:64] = b"\xcd\x18"  # int 18h
    boot[510:512] = b"\x55\xaa"

    chain = [0xFF0, 0xFFF]
    root = name11 + b"\x08" + bytes(10) + STAMP + bytes(6)
    data = b""
    for arg in files:
        path, _, name = arg.partition("=")
        name = name or os.path.basename(path)
        base, ext = name.split(".")
        if len(base) > 8 or len(ext) > 3 or name != name.upper():
            sys.exit(f"mkfloppy.py: not a DOS name: {name}")
        with open(path, "rb") as f:
            body = f.read()
        if ext in ("TXT", "ASM"):
            body = body.replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")
        first, n = len(chain), max(1, -(-len(body) // SECTOR))
        chain += [first + k + 1 for k in range(n - 1)] + [0xFFF]
        root += (base.ljust(8) + ext.ljust(3)).encode() + b"\x20" + bytes(10) + STAMP + struct.pack("<HI", first, len(body))
        data += body.ljust(n * SECTOR, b"\0")
    if len(chain) > CLUSTERS + 2 or len(root) > ROOT_ENTRIES * 32:
        sys.exit("mkfloppy.py: no room")
    fat = bytearray(FAT_SECTORS * SECTOR)
    for n, v in enumerate(chain):
        at = n * 3 // 2
        old = struct.unpack_from("<H", fat, at)[0]
        struct.pack_into("<H", fat, at, old | (v << 4 if n & 1 else v))
    image = bytes(boot) + bytes(fat) * FATS + root.ljust(ROOT_ENTRIES * 32, b"\0") + data
    with open(out, "wb") as f:
        f.write(image.ljust(SECTORS * SECTOR, b"\0"))


if __name__ == "__main__":
    main()
