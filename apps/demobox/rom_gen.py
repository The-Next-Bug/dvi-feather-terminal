#!/usr/bin/env python3
"""The demo machine's made-up ROMs (apps/demobox/demobox.c), bd c0e.10.3.

Usage: rom_gen.py <out dir>

Writes the main ROM's two versions the machine knows and two it does not,
and an option ROM:
  BOX11.ROM   version 1.1, amber
  BOX10.ROM   version 1.0, green
  WRONG.ROM   version 1.1 with one bit changed: the size of a ROM, but not one
  BIG.ROM     version 2.0, 3 KB: longer than its slot
  OPTION.ROM  the option ROM, 1 KB: half its slot
The contents never change: demobox.c has the CRC-32s of those it knows, as a
real machine's table has them from a ROM list (test_demobox compares them).

The main ROM, 2048 bytes: "DEMOBOX ROM", NUL; the version, 4 bytes with a NUL; the colors
(background, border, text, bright text, dim text), RGB565, low byte first;
from offset 32 the lines to show at start, each ended by a NUL, and an
empty one; the rest pseudo-random filler. The option ROM, 1024: "DEMOBOX OPT",
NUL; from offset 32 its line, six blanks (its address is put there) and text.
"""
import pathlib
import struct
import sys

SIZE = 2048
TEXT = 32


def rgb(r, g, b):
    return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3


def filled(body, size):
    x = 0xACE1  # a 16-bit LFSR
    filler = bytearray()
    while len(body) + len(filler) < size:
        for _ in range(8):
            x = x >> 1 ^ (0xB400 if x & 1 else 0)
        filler.append(x & 0xFF)
    return body + bytes(filler)


def rom(version, colors, lines, size=SIZE):
    head = b"DEMOBOX ROM\0" + version.encode().ljust(4, b"\0") + struct.pack("<5H", *colors)
    body = head.ljust(TEXT, b"\0") + b"".join(line.encode("ascii") + b"\0" for line in lines) + b"\0"
    return filled(body, size)


def main():
    out = pathlib.Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    amber = [rgb(*c) for c in ((24, 12, 0), (64, 32, 0), (255, 176, 0), (255, 224, 128), (160, 104, 0))]
    green = [rgb(*c) for c in ((0, 16, 4), (0, 48, 16), (48, 224, 96), (176, 255, 192), (24, 128, 56))]
    v11 = rom("1.1", amber, ["DEMOBOX, a made-up machine", "This line and the amber are from its ROM, version 1.1."])
    v10 = rom("1.0", green, ["DEMOBOX, a made-up machine", "This line and the green are from its ROM, version 1.0."])
    wrong = bytearray(v11)
    wrong[-1] ^= 1
    big = rom("2.0", green, ["DEMOBOX, a made-up machine", "This line is from a ROM of 3 KB, version 2.0."], 3072)
    option = filled(b"DEMOBOX OPT\0".ljust(TEXT, b"\0") + b"      a line from the option ROM\0", 1024)
    for name, data in (("BOX11.ROM", v11), ("BOX10.ROM", v10), ("WRONG.ROM", bytes(wrong)), ("BIG.ROM", big),
                       ("OPTION.ROM", option)):
        (out / name).write_bytes(data)


main()
