#!/usr/bin/env python3
"""A Z80 assembler for LS-DOS's source (lib/lsdos-src, bd 9cf.2).

It takes the part of Misosys's MRAS that the source uses, written from the
source, its build scripts (l631utl/*.jcl) and the files on the LS-DOS disk,
which it makes byte for byte (scripts of the disk: tools/lsdos.py):

- expressions from left to right, without precedence: + - * / & (and) ! (or)
  # (xor) < (shift: left, by a negative count right) .AND. .OR. .XOR. .MOD.
  and, before a value, - + .NOT.
- EQU DEFL ORG LORG DB DM DW DS DC COM ERR END, MACRO with #PARAMETERS and %%
  (how many there are), IF IFEQ IFNE IFGT IFLT IFDEF IFNDEF ELSE ENDIF
- *GET FILE[/EXT], *MOD (a new module: $? in a label is its own there)

It writes the load modules (/CMD) that TRSDOS and LS-DOS load.
"""

import argparse
import os
import re
import sys


class AsmError(Exception):
    pass


REG8 = {"B": 0, "C": 1, "D": 2, "E": 3, "H": 4, "L": 5, "(HL)": 6, "A": 7}
REG16 = {"BC": 0, "DE": 1, "HL": 2, "SP": 3}
STACK16 = {"BC": 0, "DE": 1, "HL": 2, "AF": 3}
CONDITIONS = {"NZ": 0, "Z": 1, "NC": 2, "C": 3, "PO": 4, "PE": 5, "P": 6, "M": 7}
PLAIN = {
    "NOP": "00", "RLCA": "07", "RRCA": "0f", "RLA": "17", "RRA": "1f", "DAA": "27", "CPL": "2f", "SCF": "37",
    "CCF": "3f", "HALT": "76", "EXX": "d9", "DI": "f3", "EI": "fb", "NEG": "ed44", "RETN": "ed45", "RETI": "ed4d",
    "RRD": "ed67", "RLD": "ed6f", "LDI": "eda0", "CPI": "eda1", "INI": "eda2", "OUTI": "eda3", "LDD": "eda8",
    "CPD": "eda9", "IND": "edaa", "OUTD": "edab", "LDIR": "edb0", "CPIR": "edb1", "INIR": "edb2", "OTIR": "edb3",
    "LDDR": "edb8", "CPDR": "edb9", "INDR": "edba", "OTDR": "edbb",
}
ALU = {"ADD": 0, "ADC": 1, "SUB": 2, "SBC": 3, "AND": 4, "XOR": 5, "OR": 6, "CP": 7}
SHIFTS = {"RLC": 0, "RRC": 1, "RL": 2, "RR": 3, "SLA": 4, "SRA": 5, "SRL": 7}
BITS = {"BIT": 0x40, "RES": 0x80, "SET": 0xc0}
IGNORED = {"TITLE", "SUBTTL", "PAGE", "SPACE"}

TOKEN = re.compile(r"\s*(?:(\.[A-Z]+\.)|('(?:[^']|'')*')|(\d[0-9A-F]*[HBOQD]?)(?![A-Z0-9@$?_])|(%%)"
                   r"|([A-Z@$_?][A-Z0-9@$?_]*)|([-+*/&!#<]))")


def number(text):
    try:
        if text[-1] == "H":
            return int(text[:-1], 16)
        if text[-1] in "OQ":
            return int(text[:-1], 8)
        if text[-1] == "B":
            return int(text[:-1], 2)
        return int(text[:-1] if text[-1] == "D" else text)
    except ValueError:
        raise AsmError("bad number %s" % text)


def shifted(value, by):
    if by > 0x7fff:
        by -= 0x10000
    return value << by if by >= 0 else value >> -by


OPERATORS = {
    "+": lambda a, b: a + b, "-": lambda a, b: a - b, "*": lambda a, b: a * b, "/": lambda a, b: a // b if b else 0,
    "&": lambda a, b: a & b, "!": lambda a, b: a | b, "#": lambda a, b: a ^ b, "<": shifted,
    ".AND.": lambda a, b: a & b, ".OR.": lambda a, b: a | b, ".XOR.": lambda a, b: a ^ b,
    ".MOD.": lambda a, b: a % b if b else 0,
}


def upper(text):
    """text in capitals, but for what is quoted."""
    return "".join(p if i % 2 else p.upper() for i, p in enumerate(re.split(r"('(?:[^']|'')*'?)", text)))


def split_outside(text, at):
    """text split at the characters `at` outside quotes."""
    parts, start, quoted = [], 0, False
    for i, c in enumerate(text):
        if c == "'":
            quoted = not quoted
        elif c in at and not quoted:
            parts.append(text[start:i])
            start = i + 1
    return parts + [text[start:]]


class Assembler:
    def __init__(self, dirs, files=None):
        self.dirs = dirs
        self.files = files or {}  # name.ext: text, before the directories'
        self.cache = {}
        self.symbols = {"@MOD2": 0, "@MOD4": 0xffff}  # lbsetcom takes them as given: MRAS is a Model 4's

    # ---- the source

    def read(self, name):
        name = name.strip().lower()
        base, _, ext = name.partition("/")
        wanted = "%s.%s" % (base, ext or "asm")
        if wanted not in self.cache:
            text = self.files.get(wanted)
            for d in self.dirs if text is None else ():
                for f in os.listdir(d):
                    if f.lower() == wanted:
                        with open(os.path.join(d, f), encoding="latin-1") as source:
                            text = source.read()
                        break
                if text is not None:
                    break
            if text is None:
                raise AsmError("no source file %s" % wanted)
            self.cache[wanted] = [self.split(line) for line in text.replace("\x1a", "").splitlines()]
        return wanted, self.cache[wanted]

    @staticmethod
    def split(line):
        """(label, operation, operands, the whole line)"""
        if line[:1] == "*":
            return ("", line.split()[0].upper(), line[len(line.split()[0]):], line)
        code = split_outside(line, ";")[0].rstrip()
        found = re.match(r"(\S*)(?:\s+(\S+)(?:\s+(.*))?)?$", code, re.S)
        label, op, rest = found.groups() if found else ("", "", "")
        return (label.upper().rstrip(":"), (op or "").upper(), upper(rest or "").strip(), line)

    # ---- values

    def value(self, text):
        """An expression's value, in 16 bits."""
        text = text.strip()
        at, total, operator = 0, None, None
        while True:
            signs = []
            while True:
                found = TOKEN.match(text, at)
                if not found:
                    raise AsmError("bad expression %s" % text)
                at = found.end()
                if found.group(6) in ("-", "+") or found.group(1) == ".NOT.":
                    signs.append(found.group(6) or found.group(1))
                else:
                    break
            dot, quoted, digits, count, name, sign = found.groups()
            if quoted is not None:
                body = quoted[1:-1].replace("''", "'")
                v = 0
                for c in body[:2]:
                    v = v << 8 | ord(c)
            elif digits:
                v = number(digits)
            elif count:
                v = self.macro_count
            elif name:
                v = self.symbol(name)
            else:
                raise AsmError("bad expression %s" % text)
            for s in reversed(signs):
                v = -v if s == "-" else ~v if s == ".NOT." else v
            v &= 0xffff
            total = v if operator is None else OPERATORS[operator](total, v) & 0xffff
            if not text[at:].strip():
                return total
            found = TOKEN.match(text, at)
            operator = found and (found.group(1) or found.group(6))
            if operator not in OPERATORS:
                raise AsmError("bad expression %s" % text)
            at = found.end()

    def symbol(self, name):
        if name == "$":
            return self.here
        name = self.local(name)
        if name in self.symbols:
            return self.symbols[name]
        if self.last_pass:
            raise AsmError("no symbol %s" % name)
        return 0

    def local(self, name):
        """$?2 is $A2 after the first *MOD, $B2 after the next: kidvr has a $L2."""
        if "$?" not in name:
            return name
        letters, n = "", self.module
        while n:
            letters, n = chr(ord("A") + (n - 1) % 26) + letters, (n - 1) // 26
        return name.replace("$?", "$" + letters)

    def define(self, name, value, again=False):
        """A name defined twice, but by DEFL, has its last value everywhere, as
        MRAS has it: lbdevice's label BREAK is a value in svcequ too."""
        name = self.local(name)
        if again or not self.last_pass:
            self.symbols[name] = value
        self.values.setdefault(name, []).append(value)

    # ---- the code

    def emit(self, data):
        if data:
            if self.fresh or not self.out or self.out[-1][0] != "code":
                self.out.append(("code", self.here + self.load & 0xffff, bytearray()))
                self.fresh = False
            self.out[-1][2].extend(data)
            self.here = self.here + len(data) & 0xffff

    def byte(self, text):
        v = self.value(text)
        if self.last_pass and 0xff < v < 0xff00 and "'" not in text:
            raise AsmError("%s is not a byte: %04XH" % (text, v))
        return v & 0xff

    def word(self, text):
        v = self.value(text)
        return bytes((v & 0xff, v >> 8))

    def relative(self, text):
        by = (self.value(text) - self.here - 2) & 0xffff
        by = by - 0x10000 if by > 0x7fff else by
        if self.last_pass and not -128 <= by <= 127:
            raise AsmError("%s is out of a JR's reach" % text)
        return by & 0xff

    def indexed(self, operand):
        """(prefix, displacement) of (IX+n), or None"""
        found = re.match(r"\(\s*(IX|IY)\s*([-+].*)?\)$", operand)
        if not found:
            return None
        return (0xdd if found.group(1) == "IX" else 0xfd,
                self.byte(found.group(2)) if found.group(2) else 0)

    def r8(self, operand):
        """(prefix bytes, code, displacement bytes) of an 8-bit operand, or None"""
        if operand in REG8:
            return b"", REG8[operand], b""
        x = self.indexed(operand)
        return x and (bytes([x[0]]), 6, bytes([x[1]]))

    @staticmethod
    def r16(operand, table):
        """(prefix, code), IX and IY as HL, or None"""
        if operand in table:
            return b"", table[operand]
        if operand in ("IX", "IY") and "HL" in table:
            return (b"\xdd" if operand == "IX" else b"\xfd"), 2
        return None

    @staticmethod
    def address(operand):
        return operand[1:-1] if operand[:1] == "(" and operand[-1:] == ")" else None

    def instruction(self, op, args):
        a = args[0] if args else ""
        b = args[1] if len(args) > 1 else ""
        if op in PLAIN and not args:
            return bytes.fromhex(PLAIN[op])
        if op == "LD":
            return self.load_instruction(a, b)
        if op in ALU:
            if len(args) == 2:
                if a in ("HL", "IX", "IY"):
                    p, _ = self.r16(a, REG16)
                    code = REG16.get(b, 2 if b == a else None)
                    base = {"ADD": b"\x09", "ADC": b"\xed\x4a", "SBC": b"\xed\x42"}.get(op)
                    if code is None or base is None or (p and op != "ADD"):
                        raise AsmError("no such instruction")
                    return p + base[:-1] + bytes([base[-1] | code << 4])
                if a != "A":
                    raise AsmError("no such instruction")
                a = b
            r = self.r8(a)
            if r:
                return r[0] + bytes([0x80 | ALU[op] << 3 | r[1]]) + r[2]
            return bytes([0xc6 | ALU[op] << 3, self.byte(a)])
        if op in ("INC", "DEC"):
            r = self.r8(a)
            if r:
                return r[0] + bytes([(4 if op == "INC" else 5) | r[1] << 3]) + r[2]
            r = self.r16(a, REG16)
            if r:
                return r[0] + bytes([(3 if op == "INC" else 0x0b) | r[1] << 4])
        if op in ("PUSH", "POP"):
            r = self.r16(a, STACK16)
            if r:
                return r[0] + bytes([(0xc5 if op == "PUSH" else 0xc1) | r[1] << 4])
        if op in ("JP", "CALL"):
            if op == "JP" and a in ("(HL)", "(IX)", "(IY)"):
                return {"(HL)": b"\xe9", "(IX)": b"\xdd\xe9", "(IY)": b"\xfd\xe9"}[a]
            if b:
                return bytes([(0xc2 if op == "JP" else 0xc4) | self.condition(a) << 3]) + self.word(b)
            return (b"\xc3" if op == "JP" else b"\xcd") + self.word(a)
        if op == "JR":
            if b:
                code = self.condition(a)
                if code > 3:
                    raise AsmError("no such instruction")
                return bytes([0x20 | code << 3, self.relative(b)])
            return bytes([0x18, self.relative(a)])
        if op == "DJNZ":
            return bytes([0x10, self.relative(a)])
        if op == "RET":
            return bytes([0xc0 | self.condition(a) << 3]) if a else b"\xc9"
        if op == "RST":
            v = self.value(a)
            if v & ~0x38:
                raise AsmError("no such instruction")
            return bytes([0xc7 | v])
        if op in SHIFTS or op in BITS:
            first = SHIFTS[op] << 3 if op in SHIFTS else BITS[op] | (self.value(a) & 7) << 3
            r = self.r8(a if op in SHIFTS else b)
            if r:
                return r[0] + b"\xcb" + r[2] + bytes([first | r[1]])
        if op == "EX":
            if (a, b) in (("AF", "AF'"), ("DE", "HL")):
                return b"\x08" if a == "AF" else b"\xeb"
            r = self.r16(b, {"HL": 2})
            if a == "(SP)" and r:
                return r[0] + b"\xe3"
        if op == "IM" and a in ("0", "1", "2"):
            return b"\xed" + {"0": b"\x46", "1": b"\x56", "2": b"\x5e"}[a]
        if op == "IN" and b == "(C)" and a in REG8 and a != "(HL)":
            return bytes([0xed, 0x40 | REG8[a] << 3])
        if op == "OUT" and a == "(C)" and b in REG8 and b != "(HL)":
            return bytes([0xed, 0x41 | REG8[b] << 3])
        if op == "IN" and a == "A" and self.address(b):
            return bytes([0xdb, self.byte(self.address(b))])
        if op == "OUT" and b == "A" and self.address(a):
            return bytes([0xd3, self.byte(self.address(a))])
        raise AsmError("no such instruction: %s %s" % (op, ",".join(args)))

    def condition(self, name):
        if name not in CONDITIONS:
            raise AsmError("no condition %s" % name)
        return CONDITIONS[name]

    def load_instruction(self, a, b):
        to, of = self.r8(a), self.r8(b)
        if to and of and not (to[1] == 6 and of[1] == 6):
            return (to[0] or of[0]) + bytes([0x40 | to[1] << 3 | of[1]]) + (to[2] or of[2])
        special = {("A", "(BC)"): "0a", ("A", "(DE)"): "1a", ("(BC)", "A"): "02", ("(DE)", "A"): "12",
                   ("I", "A"): "ed47", ("R", "A"): "ed4f", ("A", "I"): "ed57", ("A", "R"): "ed5f"}.get((a, b))
        if special:
            return bytes.fromhex(special)
        pair = self.r16(a, REG16)
        if a == "SP" and b in ("HL", "IX", "IY"):
            return self.r16(b, REG16)[0] + b"\xf9"
        if self.address(b) and not of:
            if a == "A":
                return b"\x3a" + self.word(self.address(b))
            if pair:
                code = b"\x2a" if pair[1] == 2 else bytes([0xed, 0x4b | pair[1] << 4])
                return pair[0] + code + self.word(self.address(b))
        if self.address(a) and not to:
            if b == "A":
                return b"\x32" + self.word(self.address(a))
            pair = self.r16(b, REG16)
            if pair:
                code = b"\x22" if pair[1] == 2 else bytes([0xed, 0x43 | pair[1] << 4])
                return pair[0] + code + self.word(self.address(a))
        elif to and not self.address(b):
            return to[0] + bytes([6 | to[1] << 3]) + to[2] + bytes([self.byte(b)])
        elif pair and not self.address(b):
            return pair[0] + bytes([1 | pair[1] << 4]) + self.word(b)
        raise AsmError("no such instruction: LD %s,%s" % (a, b))

    # ---- the statements

    def data(self, op, rest):
        out = bytearray()
        for item in split_outside(rest, ","):
            item = item.strip()
            if op == "DW":
                out += self.word(item)
            elif re.fullmatch(r"'(?:[^']|'')*'", item) and len(item) > 3:
                out += item[1:-1].replace("''", "'").encode("latin-1")
            else:
                out.append(self.byte(item))
        return bytes(out)

    def test(self, op, rest):
        if op in ("IFDEF", "IFNDEF"):
            return (self.local(rest) in self.symbols) == (op == "IFDEF")
        if op == "IF":
            return self.value(rest) != 0
        a, b = (self.value(x) for x in rest.split(","))
        return {"IFEQ": a == b, "IFNE": a != b, "IFGT": a > b, "IFLT": a < b, "IFGE": a >= b, "IFLE": a <= b}[op]

    def lines(self, lines, where):
        """Assemble lines; True after END."""
        i = 0
        while i < len(lines):
            label, op, rest, whole = lines[i]
            i += 1
            try:
                if op.startswith("IF"):
                    self.ifs.append(all(self.ifs) and self.test(op, rest))
                    continue
                if op == "ELSE":
                    self.ifs[-1] = all(self.ifs[:-1]) and not self.ifs[-1]
                    continue
                if op == "ENDIF":
                    self.ifs.pop()
                    continue
                if not all(self.ifs):
                    continue
                if op == "MACRO":
                    end = next(n for n in range(i, len(lines)) if lines[n][1] == "ENDM")
                    names = [n.strip() for n in rest.split(",")] if rest else []
                    self.macros[label] = (names, [x[3] for x in lines[i:end]])
                    i = end + 1
                    continue
                if self.statement(label, op, rest):
                    return True
            except AsmError as e:
                raise AsmError(e if "\n" in str(e) else "%s:%d: %s\n%s" % (where, i, e, whole))
            except (ValueError, KeyError, IndexError, StopIteration) as e:
                raise AsmError("%s:%d: %r\n%s" % (where, i, e, whole))
        return False

    def statement(self, label, op, rest):
        if op in ("EQU", "DEFL"):
            self.define(label, self.value(rest), again=op == "DEFL")
            return False
        if label:
            self.define(label, self.here)
        if not op or op in IGNORED or op == "*LIST":
            return False
        if op == "*GET":
            name, lines = self.read(split_outside(rest, ";")[0])
            return self.lines(lines, name) and False
        if op == "*MOD":
            self.module += 1
        elif op in self.macros:
            names, body = self.macros[op]
            given = [x.strip() for x in split_outside(rest, ",")] if rest else []
            text = body
            for n, name in enumerate(names):
                value = given[n] if n < len(given) else ""
                text = [line.replace(name, value) for line in text]
            before, self.macro_count = self.macro_count, len(given)
            self.lines([self.split(line) for line in text], op)
            self.macro_count = before
        elif op == "ORG":
            self.here = self.value(rest)
            self.load = 0
            self.fresh = True
        elif op == "LORG":
            self.load = self.value(rest) - self.here
            self.fresh = True
        elif op in ("DB", "DM", "DEFB", "DEFM", "DW", "DEFW"):
            self.emit(self.data("DW" if op in ("DW", "DEFW") else "DB", rest))
        elif op in ("DS", "DEFS"):
            self.here = self.here + self.value(rest) & 0xffff
            self.fresh = True
        elif op == "DC":
            count, value = split_outside(rest, ",")
            self.emit(bytes([self.byte(value)]) * self.value(count))
        elif op == "COM":
            self.out.append(("comment", re.search(r"<(.*)>", rest).group(1).encode("latin-1")))
        elif op == "ERR":
            if self.last_pass:
                raise AsmError(rest)
        elif op == "END":
            self.start = self.value(rest) if rest else 0
            return True
        else:
            self.emit(self.instruction(op, [x.strip() for x in split_outside(rest, ",")] if rest else []))
        return False

    def one_pass(self, name):
        self.here = self.load = self.start = self.module = self.macro_count = 0
        self.out, self.ifs, self.macros, self.values = [], [], {}, {}
        self.fresh = True
        where, lines = self.read(name)
        self.lines(lines, where)

    def assemble(self, name):
        """The program's parts: ("code", address, bytes) and ("comment", bytes)"""
        self.last_pass = False
        before = None
        for _ in range(8):
            self.one_pass(name)
            if self.values == before:
                break
            before = self.values
        self.last_pass = True
        self.one_pass(name)
        if self.values != before:
            raise AsmError("%s: the labels do not settle" % name)
        return self.out


def module(name, parts, start):
    """The load module, as MRAS writes it."""
    out = bytearray(b"\x05\x06" + name.upper().encode("ascii")[:6].ljust(6))
    for part in parts:
        if part[0] == "comment":
            out += bytes((0x1f, len(part[1]))) + part[1]
            continue
        _, at, data = part
        while data:
            block, data = data[:256], data[256:]
            out += bytes((1, len(block) + 2 & 0xff, at & 0xff, at >> 8 & 0xff)) + block
            at += len(block)
    return bytes(out + bytes((2, 2, start & 0xff, start >> 8)))


def assemble(dirs, name, output=None, files=None):
    a = Assembler(dirs, files)
    return module(output or name, a.assemble(name), a.start)


def main():
    parser = argparse.ArgumentParser(description="Assemble a TRS-80 load module, as MRAS does.")
    parser.add_argument("source", help="NAME[/EXT], in a -I directory")
    parser.add_argument("output")
    parser.add_argument("-I", action="append", default=[], dest="dirs")
    args = parser.parse_args()
    try:
        made = assemble(args.dirs or ["."], args.source, os.path.splitext(os.path.basename(args.output))[0])
    except AsmError as e:
        sys.exit("mras: %s" % e)
    with open(args.output, "wb") as f:
        f.write(made)


if __name__ == "__main__":
    main()
