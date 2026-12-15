#!/usr/bin/env python3
"""Generate the TRS-80's character generator: its 8x12 cells (64x16 text) and
8x10 ones (80x24), and the narrower and wider ones of the stretched picture
(CELLS).

Usage: font_gen.py FONT.bdf GLYPHS.txt OUT.c

FONT.bdf is a 6x12 font (misc-fixed), shown in the middle of a wider cell
(one column in from the left of the 8-pixel one); GLYPHS.txt has the
characters it lacks, 8 pixels wide and 6. The output defines
trs80_font_<width>x<lines> (src/trs80/trs80_picture.c), TRS80_GLYPHS glyphs
each: codes 00-FF, then C0-FF of the alternate set, the international one.
One uint16_t a row, bit 0 the leftmost pixel.

Codes 80-BF are the 2x3 blocks, computed: 4 lines each, as the machine takes
them from the line counter, so that the lowest ones have 2 in the 10-line
cell; they fill a cell of any width. That cell shows the last 10 lines of the
12; a character that needs
the first two (accented capitals) is pressed together instead, above the
same base line.
"""

import os
import re
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "render"))
from font_gen import load_bdf  # noqa: E402

# What the codes show, as Unicode. "\0": in GLYPHS.txt.
C0 = "ÄÖÜéßó£§äöüàèù°ëïâêîôûç▭\0¤▎◣\0\0ƒ¨"
UPPER = "♠♥♦♣☺☹≤≥αβγδεζηθικλμνξοπρστυφχψωΩ√÷∑≈∆⌇≠⌁%⍾∞✓§\0©¤¶¢®\0\0\0℞℅♂♀\0\0\0\0\0"
ALTERNATE = "ˊàç£ˋµ°˚†§®©¼¾½¶¥ÄÖÜ¢˜äöüß™éùè¨ƒâêîôûˆëïáíóú¡ñãõÆæÅåØøÑÉÁÍÓÚ¿ÙÈÀ"
ASCII = "".join(map(chr, range(0x20, 0x7F))) + "±"
assert len(C0) == 32 and len(ASCII) == 96 and len(UPPER) == 64 and len(ALTERNATE) == 64

CELLS = ((8, 12), (8, 10), (6, 12), (9, 10), (10, 12))  # width, lines
JOINING = (0x1C, 0xF4, 0xF5, 0xF6)  # drawn characters that go on in the next cell

BASE_LINE = 10  # the line below the letters' feet, of the 12


def load_glyphs(path):
    """{width: {index: 12 rows, the leftmost pixel in the top bit}} of
    GLYPHS.txt."""
    glyphs = {8: {}, 6: {}}
    rows = None
    for n, line in enumerate(open(path, encoding="utf-8"), 1):
        line = line.strip()
        if not line or line.startswith("# "):
            continue
        m = re.fullmatch(r"(a?)([0-9A-F]{2})", line)
        if m:
            index = int(m[2], 16) + (64 if m[1] else 0)
            if m[1] and index < 256:
                sys.exit(f"{path}:{n}: the alternate set is C0-FF")
            rows = []
        elif re.fullmatch(r"[.#]{8}|[.#]{6}", line) and rows is not None and len(rows) < 12:
            if not rows:
                glyphs[len(line)][index] = rows
                width = len(line)
            if len(line) != width:
                sys.exit(f"{path}:{n}: {len(line)} pixels, not {width}")
            rows.append(int(line.replace(".", "0").replace("#", "1"), 2))
        else:
            sys.exit(f"{path}:{n}: not a code or a line of 8 or 6 pixels")
    for width, set_ in glyphs.items():
        for index, rows in set_.items():
            if len(rows) != 12:
                sys.exit(f"{path}: glyph {index:02X} has {len(rows)} lines, not 12")
    if glyphs[8].keys() != glyphs[6].keys():
        sys.exit(f"{path}: not every character has both widths")
    return glyphs


def block(code, width, height):
    """A 2x3 block character: bit 0 is the top left."""
    right = (1 << width // 2) - 1
    left = (1 << width) - 1 - right
    rows = []
    for y in range(height):
        bits = code >> y // 4 * 2 & 3
        rows.append((left if bits & 1 else 0) | (right if bits & 2 else 0))
    return rows


def widen(rows, width, cell, join):
    """A glyph in the middle of a cell; with join, what is at its edges goes on
    to the cell's."""
    before = (cell - width) // 2
    after = cell - width - before
    out = []
    for row in rows:
        wide = row << after
        if join and row & 1:
            wide |= (1 << after) - 1
        if join and row >> (width - 1):
            wide |= ((1 << before) - 1) << (cell - before)
        out.append(wide)
    return out


def low(rows):
    """A 12-line glyph in 10 lines."""
    if not any(rows[:2]):
        return rows[2:]
    top, below = list(rows[:BASE_LINE]), rows[BASE_LINE:]
    for _ in range(2):
        # A line that repeats the one above changes the shape least, best an
        # empty one (between the accent and the letter); else the lowest of
        # those with the fewest pixels.
        def cost(i):
            return (top[i] != top[i - 1], bin(top[i]).count("1"), -i)
        blank = [i for i in range(len(top)) if not top[i]]
        del top[blank[0] if blank else min(range(1, len(top)), key=cost)]
    return top + below


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    bdf, text, out = sys.argv[1:]
    chars = load_bdf(bdf, 6, 12)
    drawn = load_glyphs(text)
    codes = C0 + ASCII + "\0" * 64 + UPPER + ALTERNATE
    font = {cell: [] for cell in CELLS}
    missing = []
    for index, ch in enumerate(codes):
        if not 0x80 <= index < 0xC0 and index not in drawn[8] and ch not in chars:
            missing.append(f"{index:02X} {ch!r}")
            continue
        for (width, height), glyphs in font.items():
            if 0x80 <= index < 0xC0:
                glyphs.append(block(index, width, height))
                continue
            source = 6 if width < 8 or index not in drawn[8] else 8
            rows = drawn[source][index] if index in drawn[8] else chars[ch]
            rows = widen(rows, source, width, index in JOINING)
            glyphs.append(rows if height == 12 else low(rows))
    if missing:
        sys.exit(f"{bdf}: lacks {', '.join(missing)}; draw them in {text}")

    lines = [
        f"// Generated by src/trs80/font_gen.py from {os.path.basename(bdf)} and {os.path.basename(text)} -- do not edit.",
        '#include "trs80_font.h"',
    ]
    for (width, height), glyphs in font.items():
        lines += ["", f"const uint16_t trs80_font_{width}x{height}[TRS80_GLYPHS * {height}] FONT_FLASH_DATA = {{"]
        for index, rows in enumerate(glyphs):
            mirrored = (int(f"{row:0{width}b}"[::-1], 2) for row in rows)
            lines.append(f"\t/* {index:03x} */ " + " ".join(f"0x{row:02x}," for row in mirrored))
        lines.append("};")
    with open(out, "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
