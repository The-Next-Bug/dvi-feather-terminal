#!/usr/bin/env python3
"""The tests' own ROM for the TRS-80 in the harness: TEST.ROM in a directory.

Usage: trs80_rom.py OUTDIR

It says hello, counts its starts in the RAM a reset leaves alone, and then
waits for a key and changes the text mode, the characters and the speed by
it: 8 80x24, 6 64x16, W wide, F 4 MHz, I inverse (80x24).
"""

import os
import sys

VIDEO = 0x3C00
code = bytearray()
labels = {}
fixups = []


def op(*values):
    code.extend(values)


def op16(opcode, value):
    op(opcode, value & 255, value >> 8)


def label(name):
    labels[name] = len(code)


def jump(opcode, name):
    fixups.append((len(code) + 1, name))
    op16(opcode, 0)


def show(column, row, text):
    """Text at a cell of the 64x16 screen."""
    op16(0x21, 0x3000 + len(texts))  # LD HL
    op16(0x11, VIDEO + row * 64 + column)  # LD DE
    op16(0x01, len(text))  # LD BC
    op(0xED, 0xB0)  # LDIR
    texts.extend(text.encode("ascii"))


texts = bytearray()
op(0xF3)  # DI
op16(0x31, 0x8000)  # LD SP,8000
op16(0x21, VIDEO)
op16(0x11, VIDEO + 1)
op16(0x01, 0x3FF)
op(0x36, 0x20, 0xED, 0xB0)  # LD (HL),' '; LDIR
op(0x3E, 0x08, 0xD3, 0xEC)  # the special characters
show(0, 0, "TRS-80 TEST ROM")
show(0, 1, "STARTS:")
op16(0x21, 0x5000)
op(0x34, 0x7E, 0xC6, 0x30)  # INC (HL); LD A,(HL); ADD A,'0'
op16(0x32, VIDEO + 64 + 8)
show(0, 3, "!")
label("wait")
for address, bit, then in ((0x3820, 1, "eighty"), (0x3810, 64, "sixteen"), (0x3804, 128, "wide"),
                           (0x3801, 64, "fast"), (0x3802, 2, "inverse")):
    op16(0x3A, address)  # LD A,(address)
    op(0xE6, bit)  # AND bit
    jump(0xC2, then)  # JP NZ
jump(0xC3, "wait")
for name, port84, portec in (("eighty", 4, 8), ("sixteen", 0, 8), ("wide", 0, 12), ("fast", 0, 0x48),
                             ("inverse", 12, 8)):
    label(name)
    op(0x3E, port84, 0xD3, 0x84, 0x3E, portec, 0xD3, 0xEC)
    jump(0xC3, "wait")
for at, name in fixups:
    code[at:at + 2] = labels[name].to_bytes(2, "little")

rom = bytearray(b"\xff" * 0x3800)
rom[:len(code)] = code
rom[0x3000:0x3000 + len(texts)] = texts
os.makedirs(sys.argv[1], exist_ok=True)
with open(os.path.join(sys.argv[1], "TEST.ROM"), "wb") as f:
    f.write(rom)
