#!/usr/bin/env python3
"""Build the LS-DOS 6.3.1 disk from its source (lib/lsdos-src, bd 9cf.2).

Every file that has a source is assembled (tools/mras.py) and put in its
place on a copy of the vendored disk, which has the directory and the files
without one: BASIC, BREF, TED, DOS/HLP and MODELA/III. --compare FILE tells
which of them differ from that disk's.

What Misosys's tools did besides assembling is done here: the command
libraries SYS6 to SYS8 (l631utl/Bldlibs.ccc, by its data files), and the patch
that l631utl/Buildlib.jcl puts on one of their parts.
"""

import argparse
import os
import re
import sys

import mras
import trs80disk

SYSTEM = [("sysres", "SYS0/SYS")] + [("sys%d" % n, "SYS%d/SYS" % n) for n in (1, 2, 3, 4, 5, 9, 10, 11, 12, 13)]
UTILITIES = [
    "BACKUP/CMD", "CLICK/FLT", "COM/DVR", "COMM/CMD", "CONV/CMD", "DATECONV/CMD", "DISKCOPY/CMD", "FLOPPY/DCT",
    "FORMAT/CMD", "FORMS/FLT", "HELP/CMD", "KSM/FLT", "LOG/CMD", "MEMDISK/DCT", "PATCH/CMD", "REPAIR/CMD",
    "TAPE100/CMD",
]
LIBRARIES = {"SYS6/SYS": "l631lib6.dat", "SYS7/SYS": "l631lib7.dat", "SYS8/SYS": "l631lib8.dat"}
PATCHES = {"lbsetki": "setki1.fix"}


def source_dirs(source):
    return [os.path.join(source, "l631sys"), os.path.join(source, "l631utl")]


def source_text(source, name):
    for d in source_dirs(source):
        for f in os.listdir(d):
            if f.lower() == name:
                with open(os.path.join(d, f), encoding="latin-1") as text:
                    return text.read()
    raise trs80disk.DiskError("no %s in %s" % (name, source))


def records(program):
    """A load module's (type, whole record), up to its transfer address."""
    at = 0
    while at < len(program):
        kind, size = program[at], program[at + 1]
        if kind == 1 and size < 3 or size == 0:
            size += 256
        yield kind, program[at : at + 2 + size]
        if kind == 2:
            return
        at += 2 + size


def patched(program, name, fix):
    """program with the X'ADDRESS'=BYTES lines of a fix: records after its
    own, which load over them, as PATCH/CMD has it, after the fix's name."""
    added = bytes((7, len(name))) + name.encode("ascii")
    for line in fix.splitlines():
        found = re.match(r"X'([0-9A-Fa-f]+)'=([0-9A-Fa-f ]+)$", line.strip())
        if found:
            at, data = int(found.group(1), 16), bytes.fromhex(found.group(2))
            added += bytes((1, len(data) + 2, at & 0xff, at >> 8)) + data
    return program[:-4] + added + program[-4:]


def library(number, description, parts):
    """A command library, of l631utl's data file for it."""
    words = iter(description.split())
    next(words), next(words)  # the file's name, the library's number
    names, commands = [], []
    for part in range(int(next(words))):
        names.append(next(words).split("/")[0].lower())
        for _ in range(int(next(words))):
            commands.append((part, int(next(words), 16), int(next(words), 16)))
    head = b"\x05\x06sys%d  \x1f\x17(C) 1982-4,6,90 MISOSYS" % number
    at = len(head) + 8 * len(commands) + 6
    body, places = b"", []
    for name in names:
        places.append(at + len(body))
        body += b"".join(r for kind, r in records(parts[name]) if kind in (1, 7)) + b"\x04\x01\x00"
    directory = b"".join(
        bytes((8, 6, command, start & 0xff, start >> 8, places[part] >> 8 & 0xff, places[part] >> 16, places[part] & 0xff))
        for part, command, start in commands)
    return head + directory + b"\x0a\x01\x00\x04\x01\x00" + body + b"\x02\x02\x00\x00"


def boot(source, there):
    """BOOT/SYS: lowcore's parts over what formatting left there. The first
    sector is page 2, the next the loader, which the ROM runs at 4300H, and
    from the third on it is memory from 400H."""
    made = bytearray(there)
    for part in mras.Assembler(source_dirs(source)).assemble("lowcore"):
        if part[0] == "code":
            at = part[1] - (0x4200 if part[1] >= 0x4300 else 0x200)
            made[at : at + len(part[2])] = part[2]
    if len(made) != len(there):
        raise trs80disk.DiskError("BOOT/SYS does not fit its place")
    return bytes(made)


def build(source, disk):
    """{name on the disk: contents} of all that has a source; disk: the Files."""
    descriptions = {name: source_text(source, data) for name, data in LIBRARIES.items()}
    parts = sorted({w.split("/")[0].lower() for d in descriptions.values() for w in d.split() if w.startswith("LB")})
    programs = [s for s, _ in SYSTEM] + [u.split("/")[0].lower() for u in UTILITIES] + parts
    made = {p: mras.assemble(source_dirs(source), p, "SYS0" if p == "sysres" else p) for p in programs}
    for name, fix in PATCHES.items():
        made[name] = patched(made[name], fix.split(".")[0].upper(), source_text(source, fix))
    files = {"BOOT/SYS": boot(source, disk.get("BOOT/SYS"))}
    files.update({name: made[s] for s, name in SYSTEM})
    files.update({u: made[u.split("/")[0].lower()] for u in UTILITIES})
    files.update({name: library(int(name[3]), d, made) for name, d in descriptions.items()})
    return files


class Files:
    """The files on a system disk's image."""

    def __init__(self, image):
        self.disk = trs80disk.read(image)
        self.sectors = {(s.track, s.side, s.number): s for s in self.disk.sectors()}
        self.data = {at: s.data for at, s in self.sectors.items()}

    def size(self, name):
        cyl = self.data[(0, 0, 0)][2]
        for (track, _, number), data in self.data.items():
            for at in range(0, 256, 32) if track == cyl and number > 1 else ():
                e = data[at : at + 32]
                if e[0] & 0x90 == 0x10 and e[5:16] == trs80disk.ldos_name(name):
                    whole = e[20] | e[21] << 8
                    return (whole - 1) * 256 + e[3] if e[3] else whole * 256
        raise trs80disk.DiskError("the disk has no %s" % name)

    def get(self, name):
        where = trs80disk.system_file(self.sectors, name)
        return b"".join(self.data[at] for at in where)[: self.size(name)]

    def put(self, name, contents):
        if len(contents) != self.size(name):
            raise trs80disk.DiskError("%s has %d bytes, on the disk %d: its directory entry would have to change" % (
                name, len(contents), self.size(name)))
        for n, at in enumerate(trs80disk.system_file(self.sectors, name)):
            block = contents[n * 256 : (n + 1) * 256]
            self.data[at] = block + self.data[at][len(block) :]

    def image(self):
        for track in self.disk.tracks:
            for side in track:
                side[:] = [s._replace(data=self.data[(s.track, s.side, s.number)]) for s in side]
        return trs80disk.write_jv3(self.disk)


def difference(name, made, there):
    if made == there:
        return None
    at = next((i for i, (a, b) in enumerate(zip(made, there)) if a != b), min(len(made), len(there)))
    return "%s: %d bytes, %d there; from %04X: %s, %s there" % (
        name, len(made), len(there), at, made[at : at + 8].hex(" "), there[at : at + 8].hex(" "))


def main():
    parser = argparse.ArgumentParser(description="Build the LS-DOS disk from its source.")
    parser.add_argument("source", help="lib/lsdos-src")
    parser.add_argument("disk", help="the disk with the rest, lsdos-631.dsk")
    parser.add_argument("output", nargs="?", help="the image to write (JV3)")
    parser.add_argument("--compare", action="store_true", help="fail if a file is not as on the disk")
    args = parser.parse_args()
    try:
        with open(args.disk, "rb") as f:
            files = Files(f.read())
        made = build(args.source, files)
        differ = [d for d in (difference(n, c, files.get(n)) for n, c in made.items()) if d]
        if args.output:
            for name, contents in made.items():
                files.put(name, contents)
            with open(args.output, "wb") as f:
                f.write(files.image())
    except (mras.AsmError, trs80disk.DiskError) as e:
        sys.exit("lsdos: %s" % e)
    if args.compare:
        print("\n".join(differ) or "all %d files as on the disk" % len(made))
        sys.exit(bool(differ))


if __name__ == "__main__":
    main()
