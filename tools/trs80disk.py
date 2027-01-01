#!/usr/bin/env python3
"""TRS-80 floppy disk images: JV1 and JV3 to DMK, which the TRS-80 firmware
reads, and back; blank DMK images (bd k3o.1); LDOS disks with files on them.

Usage: trs80disk.py convert IN OUT [--to dmk|jv1|jv3] [--tracks N]
                    [--patch OFFSET:OLD=NEW ...] [--fix FILE ...]
       trs80disk.py blank OUT.DMK [--tracks N] [--sides 1|2]
       trs80disk.py ldos --boot LDOS.DSK --name NAME --date MM/DD/YY
                    [--tracks 40|80] [--sides 1|2] [--fixes FIXES] OUT.DMK FILE ...
       trs80disk.py info IMAGE ...

convert finds out what IN is from its contents, as most JV3 images (and some
of the others) are called .DSK. What OUT is to be comes from its extension,
or from --to. OUT is always a whole new file.

  - To DMK: a disk of at most 40 tracks gets 40, one of at most 80 gets 80
    (--tracks: another number), so that it can be formatted again in a drive
    that cannot make the file longer. From DMK to DMK: the same disk with
    the file made whole, where another emulator left it short.
  - --patch: bytes of IN changed first (all in hex, OFFSET in the file), an
    error if they are not OLD.
  - --fix: changes to the files of an LDOS or LS-DOS system disk, as the lines
    PATCH/CMD takes (PATCH NAME/EXT before each file's): Drr,bb= new bytes,
    Frr,bb= what must be there before.
  - To JV1 or JV3: sectors only, so what those formats cannot keep (wrong
    track numbers in the sector headers, sectors without data or one over
    the other, as copy protections have) is refused, and no file written.

ldos makes an LDOS 5.3.1 data disk, double density, as its FORMAT does (the
master password PASSWORD), with the files on it: FILE is a file, whose name
is the TRS-80's (BOUNCE.CMD is BOUNCE/CMD), PATH=NAME/EXT to give it another,
or a ZIP, every file in it. text:FILE turns a PC text file into the TRS-80's:
CR line ends, Windows-1252's quotes and dashes as ASCII. ZIP/FILE is one file
of a ZIP. basic6:FILE turns a Model III BASIC program into text that LS-DOS
6's BASIC loads (trs80basic.py; FIXES has the lines changed by hand). LS-DOS
6 reads these disks as its own. A file's date is its
ZIP entry's, else the disk's. The boot sector is the LDOS system disk's (the
one in lib/misosys, given as --boot), as FORMAT copies it. The layout (GAT,
HIT, directory entries, the name hash) is LS-DOS 6.3.1's source's
(lib/lsdos-src: Sys2.asm, lbdirc.asm, Filposn.asm), checked against disks
LDOS 5.3.1 formatted and wrote.

The formats: JV1 and JV3 are from Tim Mann's "Common File Formats for
Emulated TRS-80 Floppy Disks" (dskspec.html in xtrs), DMK from David Keil's
description; docs/ideas/trs80.md has what matters of them.
"""

import argparse
import binascii
import os
import re
import sys
import zipfile
from collections import namedtuple

import trs80basic


class DiskError(Exception):
    pass


# A sector on a track, in the track's order. dam: the data address mark, F8
# (deleted) to FB (data). bad: its CRC is wrong.
Sector = namedtuple("Sector", "track side number size dd dam bad data")


class Disk:
    """tracks[track][side]: the sectors there. unkept: what is on it that
    cannot be said in Sectors."""

    def __init__(self, tracks=0, sides=1, protected=False):
        self.tracks = [[[], []] for _ in range(tracks)]
        self.sides = sides
        self.protected = protected
        self.unkept = []
        self.notes = []

    def at(self, track, side):
        while len(self.tracks) <= track:
            self.tracks.append([[], []])
        self.sides = max(self.sides, side + 1)
        return self.tracks[track][side]

    def sectors(self):
        return [s for t in self.tracks for side in t for s in side]


def size_code(size):
    return {128: 0, 256: 1, 512: 2, 1024: 3}[size]


# ---- JV1: sectors of 256 bytes, 10 a track, one side, single density

JV1_SECTORS = 10
JV1_ORDER = (0, 5, 1, 6, 2, 7, 3, 8, 4, 9)  # as xtrs: JV1 does not say
JV1_DIR = 17  # the directory's track, whose sectors have the deleted mark


def read_jv1(image):
    disk = Disk()
    if not image or len(image) % 256 or len(image) > 255 * JV1_SECTORS * 256:
        raise DiskError("not a disk image: neither DMK nor JV3, and no JV1 has this size")
    short = -len(image) % (JV1_SECTORS * 256)
    if short:
        disk.notes.append("the last track is short: %d sectors filled with E5" % (short // 256))
        image += b"\xe5" * short
    for track in range(len(image) // (JV1_SECTORS * 256)):
        for n in JV1_ORDER:
            at = (track * JV1_SECTORS + n) * 256
            # The 1793 cannot tell JV1's mark there, FA, from FB (dskspec):
            # F8 is what its systems write and look for.
            dam = 0xf8 if track == JV1_DIR else 0xfb
            disk.at(track, 0).append(Sector(track, 0, n, 256, False, dam, False, image[at:at + 256]))
    return disk


def write_jv1(disk):
    image = bytearray()
    last = last_used(disk)
    if disk.protected:
        disk.notes.append("JV1 has no write protection: lost")
    for track in range(last + 1):
        if disk.tracks[track][1]:
            raise DiskError("JV1 has one side only: track %d has sectors on the other" % track)
        sectors = {s.number: s for s in disk.tracks[track][0]}
        if sorted(sectors) != list(range(JV1_SECTORS)) or len(disk.tracks[track][0]) != JV1_SECTORS:
            raise DiskError("JV1 has sectors 0 to 9 on every track: track %d has others" % track)
        for n in range(JV1_SECTORS):
            s = sectors[n]
            where = "track %d, sector %d" % (track, n)
            if s.dd or s.size != 256:
                raise DiskError("JV1 has sectors of 256 bytes, single density, only: not %s" % where)
            if s.bad:
                raise DiskError("JV1 cannot keep a wrong CRC: %s" % where)
            if (s.dam == 0xfb) == (track == JV1_DIR):
                raise DiskError("JV1 has the directory's data mark on track %d, and there only: not %s"
                                % (JV1_DIR, where))
            image += s.data
    return bytes(image)


def last_used(disk):
    used = [t for t, sides in enumerate(disk.tracks) if sides[0] or sides[1]]
    if not used:
        raise DiskError("the disk is blank: JV1 and JV3 have nothing to keep")
    return used[-1]


# ---- JV3: up to two blocks of 2901 sector headers and their data

JV3_IDS = 2901
JV3_HEADER = JV3_IDS * 3 + 1  # with the write protect byte
JV3_DD, JV3_SIDE, JV3_BAD, JV3_NONIBM = 0x80, 0x10, 0x08, 0x04
JV3_SD_DAMS = {0x00: 0xfb, 0x20: 0xfa, 0x40: 0xf9, 0x60: 0xf8}
JV3_DD_DAMS = {0x00: 0xfb, 0x20: 0xf8}


def jv3_headers(image, at):
    """The headers of the block at `at`: (track, sector, flags, size, data's
    place), track None for a free one; and where the data ends."""
    headers = []
    place = at + JV3_HEADER
    ids = image[at:at + JV3_IDS * 3].ljust(JV3_IDS * 3, b"\xff")
    for i in range(0, len(ids), 3):
        track, number, flags = ids[i:i + 3]
        free = track == 0xff
        size = 128 << ((flags & 3) ^ (2 if free else 1))
        headers.append((None if free else track, number, flags, size, place))
        place += size
    return headers, place


def is_jv3(image):
    if len(image) < JV3_HEADER or image[JV3_HEADER - 1] not in (0, 0xff) or image[:2] == b"\x00\xfe":
        return False
    headers, _ = jv3_headers(image, 0)
    used = [h for h in headers if h[0] is not None]
    # A JV1 may have that byte by chance, but not the headers: 96 tracks is
    # what emulators take, and the first sectors' data must be there.
    return all(h[0] < 96 for h in used) and all(h[1] == 0xff for h in headers if h[0] is None) and \
        (not used or used[0][4] < len(image))


def read_jv3(image):
    disk = Disk(protected=image[JV3_HEADER - 1] == 0)
    headers, end = jv3_headers(image, 0)
    if len(image) > end:
        headers += jv3_headers(image, end)[0]
    short = 0
    for track, number, flags, size, place in headers:
        if track is None:
            continue
        side = 1 if flags & JV3_SIDE else 0
        dd = bool(flags & JV3_DD)
        dam = (JV3_DD_DAMS if dd else JV3_SD_DAMS).get(flags & 0x60)
        where = "track %d, side %d, sector %d" % (track, side, number)
        if dam is None:
            raise DiskError("%s: a data mark that JV3 does not have" % where)
        if flags & JV3_NONIBM:
            raise DiskError("%s: a sector of the Model I's own sizes (xtrs's VTOS 3.0 disks)" % where)
        data = image[place:place + size]
        if len(data) < size:
            short += 1
            data = data.ljust(size, b"\xe5")
        disk.at(track, side).append(Sector(track, side, number, size, dd, dam, bool(flags & JV3_BAD), data))
    if short:
        disk.notes.append("the file ends early: %d sectors filled with E5" % short)
    return disk


def write_jv3(disk):
    last_used(disk)
    sectors = disk.sectors()
    if len(sectors) > 2 * JV3_IDS:
        raise DiskError("JV3 has room for %d sectors, this disk has %d" % (2 * JV3_IDS, len(sectors)))
    image = bytearray()
    for at in range(0, len(sectors), JV3_IDS):
        block = sectors[at:at + JV3_IDS]
        ids, data = bytearray(), bytearray()
        for s in block:
            dams = JV3_DD_DAMS if s.dd else JV3_SD_DAMS
            flag = [f for f, dam in dams.items() if dam == s.dam]
            if not flag:
                raise DiskError("JV3 cannot keep the data mark %02X in double density: track %d, sector %d"
                                % (s.dam, s.track, s.number))
            ids += bytes((s.track, s.number, (JV3_DD if s.dd else 0) | flag[0] | (JV3_SIDE if s.side else 0) |
                          (JV3_BAD if s.bad else 0) | (size_code(s.size) ^ 1)))
            data += s.data
        image += ids.ljust(JV3_IDS * 3, b"\xff") + (b"\x00" if disk.protected and not at else b"\xff") + data
    return bytes(image)


# ---- DMK: the tracks as the controller writes them

DMK_HEADER = 16
DMK_TABLE = 128  # a track's: 64 pointers to its sectors' headers
DMK_DD = 0x8000
DMK_ONE_SIDE, DMK_SINGLE_BYTES, DMK_NO_DENSITY = 0x10, 0x40, 0x80
DMK_LENGTHS = (0x1900, 0x2940)  # 5" and 8", double density


def crc16(data):
    return binascii.crc_hqx(data, 0xffff)


def field(data, dd, bad=False):
    """A header or data field with its mark and CRC."""
    if dd:
        data = b"\xa1\xa1\xa1" + data
    crc = crc16(data) ^ (0xffff if bad else 0)
    return data + crc.to_bytes(2, "big")


def dmk_track(sectors, length):
    """The track with these sectors, or None if length is not enough. The
    gaps are IBM's, gap 3 as long as fits but 12 bytes at least. After gap
    2 the data field begins where the 1793 puts it when it writes."""
    room = length - DMK_TABLE
    fields = []
    for s in sectors:
        head = field(bytes((0xfe, s.track, s.side, s.number, size_code(s.size))), s.dd)
        data = field(bytes((s.dam,)) + s.data, s.dd, s.bad)
        if s.dd:
            fields.append((b"\x00" * 12, head + b"\x4e" * 22 + b"\x00" * 12 + data, b"\x4e", s.dd))
        else:
            fields.append((b"\x00" * 6, head + b"\xff" * 11 + b"\x00" * 6 + data, b"\xff", s.dd))
    used = sum((len(sync) + len(body)) * (1 if dd else 2) for sync, body, _, dd in fields)
    if fields:
        gap = min((room - 32 - used) // len(fields), 56)
        if gap < 12 or len(fields) > DMK_TABLE // 2:
            return None
    filler = b"\x4e" if not sectors or sectors[0].dd else b"\xff"
    track, table = bytearray(filler * 32), bytearray()
    for sync, body, fill, dd in fields:
        step = 1 if dd else 2
        for byte in sync:
            track += bytes((byte,)) * step
        at = DMK_TABLE + len(track) + (3 if dd else 0)  # the mark FE
        table += (at | (DMK_DD if dd else 0)).to_bytes(2, "little")
        for byte in body:
            track += bytes((byte,)) * step
        track += fill * (gap // step * step)
        filler = fill
    return bytes(table.ljust(DMK_TABLE, b"\x00") + track.ljust(room, filler))


def dmk_header(tracks, length, sides, protected=False):
    return bytes((0xff if protected else 0, tracks)) + length.to_bytes(2, "little") + \
        bytes((DMK_ONE_SIDE if sides == 1 else 0,)) + bytes(11)


def round_tracks(n, wanted):
    if wanted is None:
        return 40 if n <= 40 else 80 if n <= 80 else n
    if wanted < n:
        raise DiskError("the disk has %d tracks, not %d" % (n, wanted))
    return wanted


def write_dmk(disk, tracks=None):
    tracks = round_tracks(len(disk.tracks), tracks)
    for length in DMK_LENGTHS:
        made = []
        for t in range(tracks):
            for side in range(disk.sides):
                sectors = disk.tracks[t][side] if t < len(disk.tracks) else []
                # Nothing on it: as an unformatted one, all zeros.
                made.append(dmk_track(sectors, length) if sectors else bytes(length))
        if None not in made:
            return dmk_header(tracks, length, disk.sides, disk.protected) + b"".join(made)
    raise DiskError("more sectors on a track than a disk has room for")


def blank_dmk(tracks, sides):
    return write_dmk(Disk(tracks, sides), tracks)


def is_dmk(image):
    if len(image) < DMK_HEADER or image[0] not in (0, 0xff) or any(image[12:16]):
        return False
    length = int.from_bytes(image[2:4], "little")
    # Reserved bytes and unused option bits, so that no JV1 passes for one.
    return DMK_TABLE < length <= 0x4000 and not image[4] & 0x2f and not any(image[5:12])


def whole_dmk(image, tracks=None):
    """The image with every track in its file."""
    sides = 1 if image[4] & DMK_ONE_SIDE else 2
    length = int.from_bytes(image[2:4], "little")
    tracks = round_tracks(image[1], tracks)
    size = DMK_HEADER + tracks * sides * length
    return (image[:1] + bytes((tracks,)) + image[2:size]).ljust(size, b"\x00")


def read_dmk(image):
    protected, tracks = image[0] == 0xff, image[1]
    length = int.from_bytes(image[2:4], "little")
    sides = 1 if image[4] & DMK_ONE_SIDE else 2
    disk = Disk(tracks, sides, protected)
    whole = DMK_HEADER + tracks * sides * length
    if len(image) < whole:
        disk.notes.append("the file is short of %d bytes: unformatted tracks" % (whole - len(image)))
        image = image.ljust(whole, b"\x00")
    for t in range(tracks):
        for side in range(sides):
            at = DMK_HEADER + (t * sides + side) * length
            read_dmk_track(disk, t, side, image[at:at + length], bool(image[4] & (DMK_SINGLE_BYTES | DMK_NO_DENSITY)))
    return disk


def read_dmk_track(disk, t, side, track, single_bytes):
    pointers = []
    for i in range(0, DMK_TABLE, 2):
        p = int.from_bytes(track[i:i + 2], "little")
        if not p:
            break
        pointers.append((p & 0x3fff, bool(p & DMK_DD)))
    where = "track %d, side %d" % (t, side)
    for i, (at, dd) in enumerate(pointers):
        step = 1 if dd or single_bytes else 2
        start = b"\xa1\xa1\xa1" if dd else b""
        head = track[at:at + 7 * step:step]
        if len(head) < 7 or head[0] != 0xfe:
            disk.unkept.append("%s: a pointer to no sector header" % where)
            continue
        id_track, id_side, number, code = head[1:5]
        sector = "%s, sector %d" % (where, number)
        if crc16(start + head) != 0:
            disk.unkept.append("%s: a wrong CRC in its header" % sector)
            continue
        if id_track != t or id_side != side or code > 3:
            disk.unkept.append("%s: its header says track %d, side %d, size %d" %
                               (sector, id_track, id_side, code))
            continue
        # The data mark must come soon after (1793 data sheet).
        at += 7 * step
        for _ in range(43 if dd else 30):
            if at < len(track) and 0xf8 <= track[at] <= 0xfb:
                break
            at += step
        else:
            disk.unkept.append("%s: no data" % sector)
            continue
        size = 128 << code
        data = track[at:at + (size + 3) * step:step]
        end = at + (size + 3) * step
        if len(data) < size + 3 or (i + 1 < len(pointers) and end > pointers[i + 1][0] >= at):
            disk.unkept.append("%s: its data runs into the next sector or past the track" % sector)
            continue
        disk.at(t, side).append(Sector(t, side, number, size, dd, data[0], crc16(start + data) != 0, data[1:-2]))


# ---- the commands

def kind(image):
    return "dmk" if is_dmk(image) else "jv3" if is_jv3(image) else "jv1"


def read(image):
    return {"dmk": read_dmk, "jv3": read_jv3, "jv1": read_jv1}[kind(image)](image)


def convert(image, to, tracks=None):
    """image as a `to` image, and what there is to say about it."""
    if to == "dmk" and is_dmk(image):
        return whole_dmk(image, tracks), []
    disk = read(image)
    if disk.unkept:
        raise DiskError("%s cannot keep this disk: %s%s" % (to.upper(), disk.unkept[0],
                        " (and %d more)" % (len(disk.unkept) - 1) if len(disk.unkept) > 1 else ""))
    made = write_dmk(disk, tracks) if to == "dmk" else write_jv3(disk) if to == "jv3" else write_jv1(disk)
    return made, disk.notes


def describe_hdv(image):
    """A hard disk with Matthew Reed's header, as FreHD, xtrs and the board take it."""
    sectors = image[29] or 256
    heads = image[26] or sectors // 32
    cylinders = (image[27] & 3) << 8 | image[28] or 256
    size = cylinders * sectors * 256
    lines = ["HDV hard disk, %d cylinders, %d heads, %d sectors of 256 bytes a track%s" % (
        cylinders, heads, sectors // heads if heads else 0, ", write protected" if image[7] & 0x80 else "")]
    if len(image) - 256 < size:
        lines.append("%d KB, of %d when all of it was written" % ((len(image) - 256) // 1024, size // 1024))
    return lines


def describe(image):
    if len(image) >= 256 and image[:2] == b"\x56\xcb":
        return describe_hdv(image)
    disk = read(image)
    sectors = disk.sectors()
    lines = ["%s, %d track%s, %d side%s%s%s" % (
        kind(image).upper(), len(disk.tracks), "" if len(disk.tracks) == 1 else "s", disk.sides,
        "" if disk.sides == 1 else "s", ", track length %04Xh" % int.from_bytes(image[2:4], "little")
        if is_dmk(image) else "", ", write protected" if disk.protected else "")]
    if sectors:
        count = {}
        for s in sectors:
            count[(s.size, s.dd)] = count.get((s.size, s.dd), 0) + 1
        lines += ["%d sectors of %d bytes, %s density" % (n, size, "double" if dd else "single")
                  for (size, dd), n in sorted(count.items())]
        deleted = sorted({s.track for s in sectors if s.dam != 0xfb})
        if deleted:
            lines.append("other data marks on track%s %s" % ("" if len(deleted) == 1 else "s",
                                                             ", ".join(map(str, deleted))))
        bad = sum(s.bad for s in sectors)
        if bad:
            lines.append("%d sectors with a wrong CRC" % bad)
    else:
        lines.append("not formatted")
    return lines + disk.notes + disk.unkept


# ---- LDOS 5.3.1 data disks: 256-byte sectors numbered 0-17 on each side,
# a granule of 6 sectors, a cylinder's sectors counted across its sides

LDOS_SECTORS = 18
LDOS_GRANULE = 6
LDOS_ORDER = (0, 6, 12, 1, 7, 13, 2, 8, 14, 3, 9, 15, 4, 10, 16, 5, 11, 17)  # FORMAT's, 1:3
LDOS_FILL = b"\x6d\xb6" * 128  # what FORMAT leaves in a sector
LDOS_BOOT_STEP = 0x95  # the boot sector's seek command (step rate 0); 1Bh on the system disk
LDOS_FIRST_SLOT = 0xa0  # where LDOS puts a new disk's first file
LDOS_SYSTEM_HASH = 0x01ae  # BOOT/SYS's and DIR/SYS's owner password
LDOS_MAX_EXTENT = 32  # granules


def ldos_name_hash(name11):
    """The HIT's byte for a name and extension, 8 + 3 bytes (Sys2.asm)."""
    a = 0
    for c in name11:
        a ^= c
        a = ((a << 1) | (a >> 7)) & 0xff
    return a or 1


def ldos_password_hash(password):
    """A password, 8 bytes padded with spaces, hashed (Sys2.asm's HASHPSWD)."""
    pw = password.upper().ljust(8)[:8].encode("ascii")
    hl = 0xffff
    for c in reversed(pw):
        l, h = hl & 0xff, hl >> 8
        a = (((l & 7) << 5) | ((l & 7) >> 3)) & 0xff  # RRCA three times
        l = a ^ l
        hl = (l << 4) & 0xffff
        d = l ^ (hl >> 8) ^ c
        a = hl & 0xff
        hl2 = (hl << 1) & 0xffff
        e = a ^ (hl2 >> 8) ^ h
        hl = (d << 8 | e) & 0xffff
    return hl


def ldos_name(name):
    """NAME/EXT as the directory's 11 bytes."""
    base, _, ext = name.upper().partition("/")
    if not 1 <= len(base) <= 8 or len(ext) > 3 or not (base + ext).isalnum() or not base[0].isalpha():
        raise DiskError("%s is no TRS-80 file name" % name)
    return (base.ljust(8) + ext.ljust(3)).encode("ascii")


def ldos_date(year, month, day):
    if not 1980 <= year <= 2079:
        raise DiskError("LDOS takes years 1980 to 2079, not %d" % year)
    return year, month, day


def ldos_text(data):
    """A PC text file as the TRS-80 has them."""
    data = data.replace(b"\r\n", b"\r").replace(b"\n", b"\r")
    return data.translate(bytes.maketrans(b"\x91\x92\x93\x94\x96\x97", b"''\"\"--"))


class LdosDisk:
    def __init__(self, boot, name, date, tracks, sides):
        if tracks not in (40, 80) or sides not in (1, 2):
            raise DiskError("LDOS disks here have 40 or 80 tracks, one side or two")
        self.tracks, self.sides = tracks, sides
        self.spc = LDOS_SECTORS * sides  # sectors on a cylinder
        self.gpc = self.spc // LDOS_GRANULE
        self.dir_cyl = tracks // 2
        self.dir_sectors = min(self.spc - 2, 32)  # of entries: the HIT has 32 columns
        self.sectors = {}  # (cylinder, logical sector): 256 bytes
        self.free_mask = (0xff << self.gpc) & 0xff
        self.used = [[False] * self.gpc for _ in range(tracks)]
        self.hit = bytearray(256)
        self.entries = {}  # HIT position: 32 bytes
        self.name, self.date = name, date
        for c in range(tracks):
            for s in range(self.spc):
                self.sectors[(c, s)] = LDOS_FILL
        self.used[0][0] = True
        self.used[self.dir_cyl] = [True] * self.gpc
        sector = bytearray(boot)
        sector[2] = self.dir_cyl
        sector[LDOS_BOOT_STEP] = 0x18
        self.sectors[(0, 0)] = self.sectors[(0, 1)] = bytes(sector)
        self.sectors[(0, 2)] = b"\x53" + bytes(255)  # the system information sector
        self.sectors[(0, 3)] = self.gat()  # FORMAT's copy, as made
        system = (0x5e, b"BOOT    SYS", LDOS_SYSTEM_HASH, 0, 5, [(0, 0, 1)])
        self.add_entry(0, *system)
        self.add_entry(1, 0x5d, b"DIR     SYS", LDOS_SYSTEM_HASH, 0x4296, self.dir_sectors + 2,
                       [(self.dir_cyl, 0, self.gpc)])

    def gat(self):
        g = bytearray(b"\xff" * 256)
        for c in range(self.tracks):
            g[c] = self.free_mask | sum(1 << i for i, u in enumerate(self.used[c]) if u)
            g[0x60 + c] = self.free_mask  # nothing locked out
        g[0xcb] = 0x53  # LDOS 5.3
        g[0xcc] = self.tracks - 35
        g[0xcd] = 0xca | (0x20 if self.sides == 2 else 0)  # double density, 3 granules a side
        g[0xce:0xd0] = ldos_password_hash("PASSWORD").to_bytes(2, "little")
        g[0xd0:0xd8] = self.name.upper().ljust(8)[:8].encode("ascii")
        y, m, d = self.date
        g[0xd8:0xe0] = b"%02d/%02d/%02d" % (m, d, y % 100)
        g[0xe0] = 0x0d  # no AUTO command
        g[0xe1:] = b" " * 31
        return bytes(g)

    def add_entry(self, at, attributes, name11, owner, user, records, extents, eof=0, date=None):
        e = bytearray(32)
        e[0] = attributes
        if date:
            y, m, d = date
            e[1] = m
            # LDOS 5.3.1's dates: the year beside the time, 5 bits; its bits above
            # those are in the old year field, as lib/misosys/dates-*.fix have it.
            e[2] = d << 3 | (((y - 1980) & 7) ^ ((y - 1980) >> 5))
            user = ((y - 1980) & 0x1f) << 8
        e[3] = eof
        e[5:16] = name11
        e[16:18] = owner.to_bytes(2, "little")
        e[18:20] = user.to_bytes(2, "little")
        e[20:22] = records.to_bytes(2, "little")
        e[22:32] = b"\xff" * 10
        if len(extents) > 4:
            raise DiskError("%s takes more than 4 extents" % name11.decode().strip())
        for i, (cyl, gran, count) in enumerate(extents):
            e[22 + 2 * i] = cyl
            e[23 + 2 * i] = gran << 5 | (count - 1)
        self.hit[at] = ldos_name_hash(name11)
        self.entries[at] = bytes(e)

    first_slot = 2

    def slot(self):
        """A free directory entry: where LDOS looks first, then in order."""
        for at in (LDOS_FIRST_SLOT,) + tuple(range(self.first_slot, 256)):
            if (at & 0x1f) < self.dir_sectors and not self.hit[at]:
                return at
        raise DiskError("the directory is full")

    def allocate(self, granules):
        """Free granules from cylinder 1 on, as LDOS takes them, cylinder 0's
        last; as extents (cylinder, first, count)."""
        extents = []
        for c in list(range(1, self.tracks)) + [0]:
            for g in range(self.gpc):
                if granules == 0:
                    return extents
                if self.used[c][g]:
                    continue
                self.used[c][g] = True
                granules -= 1
                last = extents[-1] if extents else None
                if last and last[2] < LDOS_MAX_EXTENT and \
                        (last[0] * self.gpc + last[1] + last[2]) == c * self.gpc + g:
                    extents[-1] = (last[0], last[1], last[2] + 1)
                else:
                    extents.append((c, g, 1))
        if granules:
            raise DiskError("the disk is full")
        return extents

    def add(self, name, data, date):
        name11 = ldos_name(name)
        if any(e[5:16] == name11 for e in self.entries.values()):
            raise DiskError("%s twice" % name)
        records = (len(data) + 255) // 256
        extents = self.allocate(max(1, (records + LDOS_GRANULE - 1) // LDOS_GRANULE))
        sectors = [(c, (g + i) % self.gpc * LDOS_GRANULE + s)
                   for cyl, first, count in extents for i in range(count)
                   for c, g in [(cyl + (first + i) // self.gpc, first)] for s in range(LDOS_GRANULE)]
        for n, at in enumerate(sectors[:records]):
            self.sectors[at] = data[n * 256:(n + 1) * 256].ljust(256, b"\x00")
        self.add_entry(self.slot(), 0x10, name11, 0x4296, 0x4296, records, extents,
                       eof=len(data) % 256, date=ldos_date(*date))

    def disk(self):
        directory = {0: self.gat(), 1: bytes(self.hit)}
        for n in range(self.dir_sectors):
            directory[2 + n] = b"".join(self.entries.get(row * 32 + n, bytes(32)) for row in range(8))
        d = Disk(self.tracks, self.sides)
        for c in range(self.tracks):
            for side in range(self.sides):
                for number in LDOS_ORDER:
                    s = side * LDOS_SECTORS + number
                    data = directory.get(s, bytes(256)) if c == self.dir_cyl else self.sectors[(c, s)]
                    d.tracks[c][side].append(Sector(c, side, number, 256, True,
                                                    0xf8 if c == self.dir_cyl else 0xfb, False, data))
        return d


class LdosSystemDisk(LdosDisk):
    """An LDOS or LS-DOS disk there is, to add files to."""

    first_slot = 0x40  # those before are the system files'

    def __init__(self, image):
        self.image = read(image)
        self.tracks = 1 + max((s.track for s in self.image.sectors()), default=0)
        self.sides = 1 + max((s.side for s in self.image.sectors()), default=0)
        self.spc = LDOS_SECTORS * self.sides
        self.gpc = self.spc // LDOS_GRANULE
        self.sectors = {(s.track, s.side * LDOS_SECTORS + s.number): s.data for s in self.image.sectors()}
        try:
            self.dir_cyl = self.sectors[0, 0][2]
            self.table = self.sectors[self.dir_cyl, 0]
            self.hit = bytearray(self.sectors[self.dir_cyl, 1])
        except KeyError:
            raise DiskError("neither an LDOS nor an LS-DOS disk")
        self.dir_sectors = min(self.spc - 2, 32)
        self.used = [[bool(self.table[c] >> g & 1) for g in range(self.gpc)] for c in range(self.tracks)]
        self.entries = {row * 32 + n: self.sectors[self.dir_cyl, 2 + n][row * 32 : row * 32 + 32]
                        for n in range(self.dir_sectors) for row in range(8)}

    def add(self, name, data, date):
        name11 = ldos_name(name)
        if any(self.hit[at] and e[5:16] == name11 for at, e in self.entries.items()):
            raise DiskError("the disk has %s already" % name)
        # A deleted file's entry keeps its name: no hindrance.
        kept, self.entries = self.entries, {}
        super().add(name, data, date)
        self.entries = {**kept, **self.entries}

    def disk(self):
        table = bytearray(self.table)
        for c, used in enumerate(self.used):
            table[c] |= sum(1 << g for g, u in enumerate(used) if u)
        self.sectors[self.dir_cyl, 0] = bytes(table)
        self.sectors[self.dir_cyl, 1] = bytes(self.hit)
        for n in range(self.dir_sectors):
            self.sectors[self.dir_cyl, 2 + n] = b"".join(self.entries[row * 32 + n] for row in range(8))
        for track in self.image.tracks:
            for side in track:
                side[:] = [s._replace(data=self.sectors[s.track, s.side * LDOS_SECTORS + s.number]) for s in side]
        return self.image


def with_file(image, spec):
    """image, an LDOS or LS-DOS disk, with a file added, as a DMK: spec is
    NAME/EXT=FILE@MM/DD/YYYY."""
    m = re.fullmatch(r"([^=]+)=(.+)@(\d\d)/(\d\d)/(\d{4})", spec)
    if not m:
        raise DiskError("%s: a file to add is NAME/EXT=FILE@MM/DD/YYYY" % spec)
    with open(m[2], "rb") as f:
        data = f.read()
    disk = LdosSystemDisk(image)
    disk.add(m[1], data, (int(m[5]), int(m[3]), int(m[4])))
    return write_dmk(disk.disk())


def ldos_files(spec, default_date, fixes):
    """(name, data, date) of each file a FILE argument names."""
    how = next((h for h in ("text:", "basic6:") if spec.startswith(h)), "")
    path, _, name = spec[len(how):].partition("=")
    name = name or os.path.basename(path).upper().replace(".", "/")
    if os.path.dirname(path).lower().endswith(".zip"):
        with zipfile.ZipFile(os.path.dirname(path)) as z:
            i = z.getinfo(os.path.basename(path))
            return [(name, ldos_converted(how, name, z.read(i), fixes), i.date_time[:3])]
    if path.lower().endswith(".zip"):
        with zipfile.ZipFile(path) as z:
            return [(i.filename.replace(".", "/"), z.read(i), i.date_time[:3])
                    for i in z.infolist() if not i.is_dir()]
    with open(path, "rb") as f:
        data = f.read()
    return [(name, ldos_converted(how, name, data, fixes), default_date)]


def ldos_converted(how, name, data, fixes):
    if how == "basic6:":
        try:
            return trs80basic.basic6(data, fixes.get(name))
        except trs80basic.BasicError as e:
            raise DiskError("%s: %s" % (name, e)) from e
    return ldos_text(data) if how == "text:" else data


def make_ldos(boot_image, name, date, tracks, sides, specs, fixes=None):
    boot = next(s.data for s in read(boot_image).sectors() if (s.track, s.side, s.number) == (0, 0, 0))
    disk = LdosDisk(boot, name, date, tracks, sides)
    for spec in specs:
        for file_name, data, file_date in ldos_files(spec, date, fixes or {}):
            disk.add(file_name, data, file_date)
    return write_dmk(disk.disk(), tracks)


def patched(image, patches):
    """image with each patch, "OFFSET:OLD=NEW" in hex, made."""
    image = bytearray(image)
    for patch in patches:
        try:
            at, _, change = patch.partition(":")
            old, new = (bytes.fromhex(x) for x in change.split("="))
            at = int(at, 16)
        except ValueError:
            raise DiskError("--patch is OFFSET:OLD=NEW in hex, not %s" % patch) from None
        if not old or len(old) != len(new):
            raise DiskError("--patch %s: as many new bytes as old ones" % patch)
        if image[at : at + len(old)] != old:
            raise DiskError("--patch %s: the image has %s there" % (patch, image[at : at + len(old)].hex()))
        image[at : at + len(new)] = new
    return bytes(image)


def system_file(sectors, name):
    """Where a system disk's file is: its records as (track, side, sector)."""
    dir_cyl = sectors[(0, 0, 0)].data[2]
    sides = 1 + max(side for _, side, _ in sectors)
    for side in range(sides):
        for number in range(2 if side == 0 else 0, LDOS_SECTORS):
            entries = sectors[(dir_cyl, side, number)].data
            for at in range(0, 256, 32):
                e = entries[at : at + 32]
                if e[0] & 0x90 == 0x10 and e[5:16] == ldos_name(name):  # in use, and no second entry
                    found = []
                    for cyl, gran in zip(e[22:30:2], e[23:30:2]):
                        if cyl == 0xff:
                            break
                        first = cyl * LDOS_SECTORS * sides + (gran >> 5) * LDOS_GRANULE
                        found += range(first, first + ((gran & 0x1f) + 1) * LDOS_GRANULE)
                    return [(n // (LDOS_SECTORS * sides), n // LDOS_SECTORS % sides, n % LDOS_SECTORS) for n in found]
    raise DiskError("the disk has no %s" % name)


def read_fix(text):
    """The changes of a file of PATCH/CMD's lines (lib/misosys/dates-*.fix):
    {file: {(record, byte): [old, new]}}."""
    files, changes = {}, None
    for n, line in enumerate(text.splitlines(), 1):
        if not line or line.startswith("."):
            continue
        if line.startswith("PATCH "):
            changes = files.setdefault(line[6:].strip(), {})
            continue
        m = re.fullmatch(r"([DF])([0-9A-F]{2}),([0-9A-F]{2})=((?:[0-9A-F]{2} ?)+)", line)
        if not m or changes is None:
            raise DiskError("line %d of the fix: %s" % (n, line))
        for i, byte in enumerate(bytes.fromhex(m[4])):
            at = divmod(int(m[2], 16) * 256 + int(m[3], 16) + i, 256)
            change = changes.setdefault(at, [None, None])
            if change[m[1] == "D"] is not None:
                raise DiskError("line %d of the fix: byte %02X,%02X twice" % (n, *at))
            change[m[1] == "D"] = byte
    return files


def fixed(image, text):
    """image, a system disk, with read_fix's changes made, as a DMK."""
    disk = read(image)
    sectors = {(s.track, s.side, s.number): s for s in disk.sectors()}
    data = {at: bytearray(s.data) for at, s in sectors.items()}
    for name, changes in read_fix(text).items():
        where = system_file(sectors, name)
        for (record, byte), (old, new) in changes.items():
            if record >= len(where):
                raise DiskError("%s has no record %02X" % (name, record))
            sector = data[where[record]]
            if old is None or new is None:
                raise DiskError("%s %02X,%02X: the fix lacks its D or F" % (name, record, byte))
            if sector[byte] != old:
                raise DiskError("%s %02X,%02X: the disk has %02X there, not %02X" % (name, record, byte, sector[byte], old))
            sector[byte] = new
    for track in disk.tracks:
        for side in track:
            side[:] = [s._replace(data=bytes(data[(s.track, s.side, s.number)])) for s in side]
    return write_dmk(disk)


def with_auto(image, command):
    """image, an LDOS or LS-DOS system disk without an AUTO command, with this
    one, as the AUTO command puts it there, as a DMK."""
    disk = read(image)
    sectors = {(s.track, s.side, s.number): s for s in disk.sectors()}
    try:
        version = sectors[0, 0, 2].data[0]
        # LS-DOS keeps it in its system information sector, LDOS in the GAT.
        at, offset = {0x63: ((0, 0, 2), 0x20), 0x53: ((sectors[0, 0, 0].data[2], 0, 0), 0xe0)}[version]
        old = sectors[at]
    except (KeyError, IndexError):
        raise DiskError("neither an LDOS 5.3 nor an LS-DOS 6.3 system disk")
    text = command.upper().encode("ascii") + b"\r"
    if len(text) > 32:
        raise DiskError("an AUTO command has 31 characters at most")
    if old.data[offset] != 0x0d:
        raise DiskError("the disk has an AUTO command already")
    data = old.data[:offset] + text + old.data[offset + len(text):]
    for side in disk.tracks[at[0]]:
        side[:] = [s._replace(data=data) if (s.track, s.side, s.number) == at else s for s in side]
    return write_dmk(disk)


def main():
    parser = argparse.ArgumentParser(description="TRS-80 floppy disk images: JV1, JV3 and DMK.")
    commands = parser.add_subparsers(dest="command", required=True)
    c = commands.add_parser("convert", help="make a DMK of a JV1 or JV3 image, or the other way")
    c.add_argument("input")
    c.add_argument("output")
    c.add_argument("--to", choices=("dmk", "jv1", "jv3"), help="else by OUTPUT's extension")
    c.add_argument("--tracks", type=int, help="a DMK's (default: 40 or 80)")
    c.add_argument("--patch", action="append", default=[], metavar="OFFSET:OLD=NEW", help="bytes of INPUT to change, hex")
    c.add_argument("--fix", action="append", default=[], help="a file of PATCH/CMD's lines, for an LDOS or LS-DOS system disk")
    c.add_argument("--add", action="append", default=[], metavar="NAME/EXT=FILE@MM/DD/YYYY", help="a file to put on an LDOS or LS-DOS disk")
    c.add_argument("--auto", metavar="COMMAND", help="what an LDOS or LS-DOS system disk does at its start")
    b = commands.add_parser("blank", help="make an unformatted DMK")
    b.add_argument("output")
    b.add_argument("--tracks", type=int, default=40)
    b.add_argument("--sides", type=int, default=1, choices=(1, 2))
    m = commands.add_parser("ldos", help="make an LDOS 5.3.1 data disk with files on it")
    m.add_argument("output")
    m.add_argument("files", nargs="*")
    m.add_argument("--boot", required=True, help="the LDOS system disk, for its boot sector")
    m.add_argument("--name", required=True)
    m.add_argument("--date", required=True, help="MM/DD/YY, 1980 to 2079")
    m.add_argument("--tracks", type=int, default=40, choices=(40, 80))
    m.add_argument("--sides", type=int, default=1, choices=(1, 2))
    m.add_argument("--fixes", help="the lines of basic6: programs changed by hand")
    i = commands.add_parser("info", help="say what an image is")
    i.add_argument("images", nargs="+")
    # Python before 3.12.7 or so takes no more of FILE once an option came
    # between them and OUT ("unrecognized arguments"): those left over are
    # files all the same.
    args, extra = parser.parse_known_args()
    if extra and (args.command != "ldos" or any(e.startswith("-") for e in extra)):
        parser.error("unrecognized arguments: %s" % " ".join(extra))
    if extra:
        args.files += extra
    if getattr(args, "tracks", None) is not None and not 1 <= args.tracks <= 96:
        sys.exit("trs80disk: 1 to 96 tracks")

    if args.command == "info":
        failed = False
        for name in args.images:
            with open(name, "rb") as f:
                image = f.read()
            try:
                print("%s: %s" % (name, "\n  ".join(describe(image))))
            except DiskError as e:
                print("%s: %s" % (name, e))
                failed = True
        sys.exit(failed)
    if args.command == "blank":
        made, notes = blank_dmk(args.tracks, args.sides), []
    elif args.command == "ldos":
        try:
            m, d, y = (int(x) for x in args.date.split("/"))
            with open(args.boot, "rb") as f:
                boot = f.read()
            fixes = {}
            if args.fixes:
                with open(args.fixes) as f:
                    fixes = trs80basic.read_fixes(f.read())
            made, notes = make_ldos(boot, args.name, (1900 + y if y >= 80 else 2000 + y, m, d),
                                    args.tracks, args.sides, args.files, fixes), []
        except (DiskError, ValueError, OSError, KeyError) as e:
            sys.exit("trs80disk: %s" % e)
    else:
        to = args.to or os.path.splitext(args.output)[1][1:].lower()
        if to not in ("dmk", "jv1", "jv3"):
            sys.exit("trs80disk: say with --to what %s is to be (dmk, jv1 or jv3)" % args.output)
        with open(args.input, "rb") as f:
            image = f.read()
        try:
            image = patched(image, args.patch)
            for name in args.fix:
                with open(name) as f:
                    image = fixed(image, f.read())
            for spec in args.add:
                image = with_file(image, spec)
            if args.auto:
                image = with_auto(image, args.auto)
            made, notes = convert(image, to, args.tracks)
        except (DiskError, OSError) as e:
            sys.exit("trs80disk: %s: %s" % (args.input, e))
        for note in notes:
            print("%s: %s" % (args.input, note), file=sys.stderr)
    with open(args.output, "wb") as f:
        f.write(made)


if __name__ == "__main__":
    main()
