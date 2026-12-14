#!/usr/bin/env python3
"""TRS-80 floppy disk images: JV1 and JV3 to DMK, which the TRS-80 firmware
reads, and back; blank DMK images (bd k3o.1).

Usage: trs80disk.py convert IN OUT [--to dmk|jv1|jv3] [--tracks N]
       trs80disk.py blank OUT.DMK [--tracks N] [--sides 1|2]
       trs80disk.py info IMAGE ...

convert finds out what IN is from its contents, as most JV3 images (and some
of the others) are called .DSK. What OUT is to be comes from its extension,
or from --to. OUT is always a whole new file.

  - To DMK: a disk of at most 40 tracks gets 40, one of at most 80 gets 80
    (--tracks: another number), so that it can be formatted again in a drive
    that cannot make the file longer. From DMK to DMK: the same disk with
    the file made whole, where another emulator left it short.
  - To JV1 or JV3: sectors only, so what those formats cannot keep (wrong
    track numbers in the sector headers, sectors without data or one over
    the other, as copy protections have) is refused, and no file written.

The formats: JV1 and JV3 are from Tim Mann's "Common File Formats for
Emulated TRS-80 Floppy Disks" (dskspec.html in xtrs), DMK from David Keil's
description; docs/ideas/trs80.md has what matters of them.
"""

import argparse
import binascii
import os
import sys
from collections import namedtuple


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


def describe(image):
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


def main():
    parser = argparse.ArgumentParser(description="TRS-80 floppy disk images: JV1, JV3 and DMK.")
    commands = parser.add_subparsers(dest="command", required=True)
    c = commands.add_parser("convert", help="make a DMK of a JV1 or JV3 image, or the other way")
    c.add_argument("input")
    c.add_argument("output")
    c.add_argument("--to", choices=("dmk", "jv1", "jv3"), help="else by OUTPUT's extension")
    c.add_argument("--tracks", type=int, help="a DMK's (default: 40 or 80)")
    b = commands.add_parser("blank", help="make an unformatted DMK")
    b.add_argument("output")
    b.add_argument("--tracks", type=int, default=40)
    b.add_argument("--sides", type=int, default=1, choices=(1, 2))
    i = commands.add_parser("info", help="say what an image is")
    i.add_argument("images", nargs="+")
    args = parser.parse_args()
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
    else:
        to = args.to or os.path.splitext(args.output)[1][1:].lower()
        if to not in ("dmk", "jv1", "jv3"):
            sys.exit("trs80disk: say with --to what %s is to be (dmk, jv1 or jv3)" % args.output)
        with open(args.input, "rb") as f:
            image = f.read()
        try:
            made, notes = convert(image, to, args.tracks)
        except DiskError as e:
            sys.exit("trs80disk: %s: %s" % (args.input, e))
        for note in notes:
            print("%s: %s" % (args.input, note), file=sys.stderr)
    with open(args.output, "wb") as f:
        f.write(made)


if __name__ == "__main__":
    main()
