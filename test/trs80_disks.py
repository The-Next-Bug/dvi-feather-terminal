#!/usr/bin/env python3
"""DMK images for the tests of the TRS-80's disks, by tools/trs80disk.py.

Usage: trs80_disks.py DIRECTORY

mixed.dmk, 40 tracks of one side, 18 sectors of 256 bytes in double density,
numbered from 0, but for track 1 (one sector of each size, 10 to 13), track
2 (single density, 10 sectors) and 3 (sector 5 has a wrong CRC). Track 20
has the deleted-data mark. Byte i of a sector is data_byte().
"""

import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import trs80disk  # noqa: E402


def data_byte(track, number, i):
    return (track * 7 + number * 31 + i * 5) & 0xff


def sector(track, number, size=256, dd=True, dam=0xfb, bad=False):
    data = bytes(data_byte(track, number, i) for i in range(size))
    return trs80disk.Sector(track, 0, number, size, dd, dam, bad, data)


def mixed():
    disk = trs80disk.Disk(40, 1)
    for track in range(40):
        if track == 1:
            sectors = [sector(1, 10 + code, 128 << code) for code in range(4)]
        elif track == 2:
            sectors = [sector(2, n, dd=False) for n in range(10)]
        else:
            sectors = [sector(track, n, dam=0xf8 if track == 20 else 0xfb, bad=(track, n) == (3, 5))
                       for n in range(18)]
        disk.at(track, 0).extend(sectors)
    return trs80disk.write_dmk(disk)


os.makedirs(sys.argv[1], exist_ok=True)
with open(os.path.join(sys.argv[1], "mixed.dmk"), "wb") as f:
    f.write(mixed())
