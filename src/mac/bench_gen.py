#!/usr/bin/env python3
"""The 68k programs of the CPU's speed trial (m68k_bench.h, bd isx.1), as C.

There is no 68k assembler among the project's tools, so the few instructions
used are encoded here. Usage: bench_gen.py OUT.h
"""

import sys

VARS = 0x1000  # results and counters, below
COUNT, FAULTS, RESULT, PHASE = VARS, VARS + 4, VARS + 8, VARS + 12
CODE = 0x2000
FLAGS = 0x4000
SRC, DST = 0x100000, 0x110000
WALK = 0x200000
VRAM = 0xF40000  # the LC's
M32 = 0xFFFFFFFF

words = []
labels = {}
fixups = []


def w(*values):
    words.extend(v & 0xFFFF for v in values)


def l(value):
    w(value >> 16, value)


def op_l(op, value):
    """An instruction with a long immediate or address."""
    w(op)
    l(value)


def label(name):
    labels[name] = len(words)


def branch(op, name):
    """A branch, or DBcc, with a 16-bit displacement."""
    w(op)
    fixups.append((len(words), name))
    w(0)


BRA, BSR, BHI, BLS, BCS, BEQ = 0x6000, 0x6100, 0x6200, 0x6300, 0x6500, 0x6700
DBRA = 0x51C8

entries = []  # name, label, expected result


def begin(name, expected):
    entries.append((name, expected))
    label(name)


def end(name):
    op_l(0x52B9, COUNT)  # addq.l #1,COUNT
    branch(BRA, name)


# Any exception: counted, and it stays there.
label("fault")
op_l(0x52B9, FAULTS)
label("stay")
branch(BRA, "stay")

# 64 KB copied a long at a time.
begin("copy", 0)
op_l(0x207C, SRC)  # movea.l #SRC,a0
op_l(0x227C, DST)  # movea.l #DST,a1
w(0x303C, 16383)  # move.w #16383,d0
label("copy1")
w(0x22D8)  # move.l (a0)+,(a1)+
branch(DBRA | 0, "copy1")
end("copy")

# The sieve of BYTE, September 1981: 1899 primes.
begin("sieve", 1899)
op_l(0x207C, FLAGS)
w(0x303C, 8190)
w(0x7201)  # moveq #1,d1
label("sieve1")
w(0x10C1)  # move.b d1,(a0)+
branch(DBRA | 0, "sieve1")
op_l(0x207C, FLAGS)
w(0x7000, 0x7E00)  # moveq #0,d0; moveq #0,d7
label("sieve2")
w(0x4A30, 0x0800)  # tst.b (a0,d0.l)
branch(BEQ, "sieve5")
w(0x2400, 0xD480, 0x5682)  # move.l d0,d2; add.l d0,d2; addq.l #3,d2
w(0x2600, 0xD682)  # move.l d0,d3; add.l d2,d3
label("sieve3")
op_l(0x0C83, 8190)  # cmpi.l #8190,d3
branch(BHI, "sieve4")
w(0x4230, 0x3800)  # clr.b (a0,d3.l)
w(0xD682)  # add.l d2,d3
branch(BRA, "sieve3")
label("sieve4")
w(0x5287)  # addq.l #1,d7
label("sieve5")
w(0x5280)  # addq.l #1,d0
op_l(0x0C80, 8190)  # cmpi.l #8190,d0
branch(BLS, "sieve2")
op_l(0x23C7, RESULT)  # move.l d7,RESULT
end("sieve")

# Calls with a stack frame and saved registers, as compilers make them.
begin("calls", 144)
w(0x700C)  # moveq #12,d0
branch(BSR, "fib")
op_l(0x23C0, RESULT)  # move.l d0,RESULT
end("calls")
label("fib")
w(0x4E56, 0xFFF8)  # link a6,#-8
w(0x48E7, 0x3020)  # movem.l d2-d3/a2,-(sp)
w(0x2D40, 0xFFFC)  # move.l d0,-4(a6)
w(0x7202, 0xB081)  # moveq #2,d1; cmp.l d1,d0
branch(BCS, "fib1")
w(0x5380)  # subq.l #1,d0
branch(BSR, "fib")
w(0x2600)  # move.l d0,d3
w(0x202E, 0xFFFC)  # move.l -4(a6),d0
w(0x5580)  # subq.l #2,d0
branch(BSR, "fib")
w(0xD083)  # add.l d3,d0
label("fib1")
w(0x4CDF, 0x040C)  # movem.l (sp)+,d2-d3/a2
w(0x4E5E, 0x4E75)  # unlk a6; rts


def math16():
    d0, d4 = 12345, 0
    for _ in range(1000):
        d1 = (d0 & 0xFFFF) * 16807
        d4 = (d4 + d1) & M32
        q, r = divmod(d1 >> 4, 60000)
        d4 ^= r << 16 | q
        d0 = d1 + 1 & M32
    return d4


def math32():
    d0, d4 = 12345, 0
    for _ in range(1000):
        d1 = d0 * 16807 & M32
        d4 = (d4 + d1) & M32
        d4 ^= d1 >> 16 & 0xFFF
        d4 ^= d1 // 1000
        d0 = d1 + 1 & M32
    return d4


def math_start():
    op_l(0x203C, 12345)  # move.l #12345,d0
    w(0x7800, 0x3A3C, 999)  # moveq #0,d4; move.w #999,d5


# Multiplying and dividing, the 68000's way...
begin("math", math16())
math_start()
label("math1")
w(0x2200, 0xC2FC, 16807)  # move.l d0,d1; mulu.w #16807,d1
w(0xD881, 0x2401)  # add.l d1,d4; move.l d1,d2
w(0xE88A, 0x84FC, 60000)  # lsr.l #4,d2; divu.w #60000,d2
w(0xB584)  # eor.l d2,d4
w(0x2001, 0x5280)  # move.l d1,d0; addq.l #1,d0
branch(DBRA | 5, "math1")
op_l(0x23C4, RESULT)  # move.l d4,RESULT
end("math")

# ...and the 68020's, with a bit field.
begin("math020", math32())
math_start()
label("math2")
w(0x2200, 0x4C3C, 0x1000)  # move.l d0,d1; mulu.l #16807,d1
l(16807)
w(0xD881)  # add.l d1,d4
w(0xE9C1, 0x210C)  # bfextu d1{4:12},d2
w(0x2601, 0x4C7C, 0x3003)  # move.l d1,d3; divu.l #1000,d3
l(1000)
w(0xB584, 0xB784)  # eor.l d2,d4; eor.l d3,d4
w(0x2001, 0x5280)
branch(DBRA | 5, "math2")
op_l(0x23C4, RESULT)
end("math020")


def walk():
    d0 = 1
    for _ in range(16384):
        d0 = d0 * 5 + 0x3C6EF35F & M32
    return d0


# Longs all over 1 MB, read and written: past any cache.
begin("walk", walk())
op_l(0x207C, WALK)
w(0x7001)  # moveq #1,d0
op_l(0x223C, 0xFFFFC)  # move.l #$FFFFC,d1
w(0x3A3C, 16383)
label("walk1")
w(0x2400, 0xE580, 0xD082)  # move.l d0,d2; asl.l #2,d0; add.l d2,d0
op_l(0x0680, 0x3C6EF35F)  # addi.l #...,d0
w(0x2600, 0xE08B, 0xC681)  # move.l d0,d3; lsr.l #8,d3; and.l d1,d3
w(0xD8B0, 0x3800)  # add.l (a0,d3.l),d4
w(0x2180, 0x3800)  # move.l d0,(a0,d3.l)
branch(DBRA | 5, "walk1")
op_l(0x23C0, RESULT)
end("walk")

# The screen, 640x480 of 256 colors, filled: a moving pattern.
begin("fill", 0)
op_l(0x207C, VRAM)
op_l(0x2039, PHASE)  # move.l PHASE,d0
w(0x3A3C, 479)  # move.w #479,d5
label("fill1")
w(0x383C, 159)  # move.w #159,d4
label("fill2")
w(0x20C0)  # move.l d0,(a0)+
branch(DBRA | 4, "fill2")
op_l(0x0680, 0x01010101)
branch(DBRA | 5, "fill1")
op_l(0x06B9, 0x01010101)  # addi.l #$01010101,PHASE
l(PHASE)
end("fill")

for at, name in fixups:
    disp = (labels[name] - at) * 2
    assert -0x8000 <= disp < 0x8000
    words[at] = disp & 0xFFFF
assert CODE + len(words) * 2 < FLAGS

with open(sys.argv[1], "w", encoding="ascii") as f:
    f.write("// Generated by src/mac/bench_gen.py.\n")
    for name in ("COUNT", "FAULTS", "RESULT", "PHASE", "CODE", "VRAM"):
        f.write(f"#define BENCH_{name} 0x{globals()[name]:x}u\n")
    f.write(f"#define BENCH_FAULT 0x{CODE + labels['fault'] * 2:x}u\n")
    f.write("static const struct {\n\tconst char *name;\n\tuint32_t entry, result;\n} bench_programs[] = {\n")
    for name, expected in entries:
        f.write(f'\t{{"{name}", 0x{CODE + labels[name] * 2:x}u, 0x{expected:x}u}},\n')
    f.write("};\nstatic const uint16_t bench_code[] = {\n")
    for i in range(0, len(words), 12):
        f.write("\t" + " ".join(f"0x{v:04x}," for v in words[i : i + 12]) + "\n")
    f.write("};\n")
