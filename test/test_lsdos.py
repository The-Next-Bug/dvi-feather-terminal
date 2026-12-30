#!/usr/bin/env python3
"""LS-DOS from its source (tools/lsdos.py) and the assembler for it
(tools/mras.py), bd 9cf.2."""

import os
import sys
import unittest

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.join(ROOT, "tools"))

import lsdos  # noqa: E402
import mras  # noqa: E402


def code(*lines):
    """The bytes these lines assemble to, at 5200H."""
    text = "\n".join(("\tORG\t5200H",) + lines + ("\tEND",))
    return b"".join(p[2] for p in mras.Assembler([], {"x.asm": text}).assemble("x") if p[0] == "code").hex()


class Assembler(unittest.TestCase):
    def test_instructions(self):
        for line, want in (
                ("LD A,(IX+5)", "dd7e05"), ("LD (IY-1),H", "fd74ff"), ("LD (IX),7", "dd360007"),
                ("LD A,(1234H)", "3a3412"), ("LD (1234H),BC", "ed433412"), ("LD IX,(1234H)", "dd2a3412"),
                ("LD HL,1234H", "213412"), ("LD SP,IX", "ddf9"), ("LD A,R", "ed5f"), ("LD (HL),'A'", "3641"),
                ("ADD HL,DE", "19"), ("ADD IX,IX", "dd29"), ("SBC HL,BC", "ed42"), ("SUB 'A'", "d641"),
                ("ADC A,(IY+2)", "fd8e02"), ("CP (HL)", "be"), ("INC (IX+1)", "dd3401"), ("DEC IY", "fd2b"),
                ("BIT 7,(HL)", "cb7e"), ("SET 2,(IX+3)", "ddcb03d6"), ("RLC C", "cb01"), ("SRL (IX+1)", "ddcb013e"),
                ("JP (IY)", "fde9"), ("JP PE,1234H", "ea3412"), ("CALL NC,1234H", "d43412"), ("RET M", "f8"),
                ("JR NZ,$", "20fe"), ("DJNZ $+2", "1000"), ("RST 28H", "ef"), ("EX (SP),IX", "dde3"),
                ("EX AF,AF'", "08"), ("IN A,(0E8H)", "dbe8"), ("OUT (C),D", "ed51"), ("PUSH AF", "f5"),
                ("IM 1", "ed56"), ("LDIR", "edb0")):
            op, _, operands = line.partition(" ")
            self.assertEqual(code("\t%s\t%s" % (op, operands)), want, line)

    def test_expressions(self):
        for text, want in (("2+3*4", 20), ("1<8!2", 0x102), ("1234H<-8", 0x12), ("$&0FFH+1", 1), ("-1", 0xffff),
                           (".NOT.0", 0xffff), ("'A'!80H", 0xc1), ("'KI'", 0x4b49), ("101B", 5), ("17.MOD.5", 2),
                           ("6#3", 5)):
            self.assertEqual(code("\tDW\t" + text), (want & 0xffff).to_bytes(2, "little").hex(), text)

    def test_statements(self):
        self.assertEqual(code("\tDB\t'a;b',0,'it''s'"), b"a;b\0it's".hex())
        self.assertEqual(code("X\tDEFL\t1", "\tDB\tX", "X\tDEFL\tX+1", "\tDB\tX"), "0102")
        self.assertEqual(code("M\tMACRO\t#A", "\tIFEQ\t%%,1", "\tLD\tA,#A", "\tELSE", "\tNOP", "\tENDIF", "\tENDM",
                              "\tM\t5", "\tM"), "3e0500")
        self.assertEqual(code("$?1\tNOP", "*MOD", "$?1\tJR\t$?1", "\tJR\t$A1"), "0018fe18fc")
        self.assertEqual(code("\tDC\t3,'x'", "\tDW\tLATER", "LATER\tEQU\t$"), "7878780552")

    def test_errors(self):
        for lines, what in ((("\tLD\tA,NONE",), "no symbol NONE"), (("\tDB\t300",), "not a byte"),
                            (("\tJR\t$+200",), "JR's reach"), (("\tLD\t(HL),(HL)",), "no such instruction"),
                            (("\tFOO",), "x.asm:2"), (("\tERR\t'Too big'",), "Too big")):
            with self.assertRaisesRegex(mras.AsmError, what):
                code(*lines)

    def test_module(self):
        text = "\tCOM\t'<note>'\n\tORG\t3000H\nGO\tDC\t257,1\n\tEND\tGO"
        self.assertEqual(mras.assemble([], "x", files={"x.asm": text}),
                         b"\x05\x06X     \x1f\x04note\x01\x02\x00\x30" + b"\x01" * 256 + b"\x01\x03\x00\x31\x01\x02\x02\x00\x30")


class Disk(unittest.TestCase):
    def test_the_disk(self):
        """Every file with a source, and so the whole image, is Misosys's."""
        with open(os.path.join(ROOT, "lib", "misosys", "lsdos-631.dsk"), "rb") as f:
            image = f.read()
        files = lsdos.Files(image)
        made = lsdos.build(os.path.join(ROOT, "lib", "lsdos-src"), files)
        self.assertEqual(len(made), 32)
        for name, contents in made.items():
            self.assertIsNone(lsdos.difference(name, contents, files.get(name)))
            files.put(name, contents)
        self.assertEqual(files.image(), image)
        with self.assertRaises(lsdos.trs80disk.DiskError):
            files.put("SYS1/SYS", b"short")


if __name__ == "__main__":
    unittest.main()
