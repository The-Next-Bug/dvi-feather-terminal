#!/usr/bin/env python3
"""tools/trs80disk.py on disks made here: every sector there and back, and
what JV1 and JV3 cannot keep refused."""

import os
import re
import subprocess
import sys
import tempfile
import unittest

TOOL = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools", "trs80disk.py")
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(TOOL))
import lsdos  # noqa: E402
import trs80basic as b  # noqa: E402
import trs80disk as t  # noqa: E402


def data_of(track, side, number, size):
    """Different for every sector, with the marks' bytes among it."""
    return bytes((track * 7 + side * 3 + number * 31 + i * 5) & 0xff for i in range(size))


def jv3_disk(tracks=40, sides=1, dd=True, size=256, numbers=range(18), dir_track=20):
    disk = t.Disk(tracks, sides)
    deleted = 0xf8 if dd else 0xfa
    for track in range(tracks):
        for side in range(sides):
            for n in numbers:
                disk.at(track, side).append(t.Sector(track, side, n, size, dd,
                                                     deleted if track == dir_track else 0xfb, False,
                                                     data_of(track, side, n, size)))
    return disk


def change(disk, on_track, index, **fields):
    side = disk.tracks[on_track][0]
    side[index] = side[index]._replace(**fields)


class Convert(unittest.TestCase):
    def there_and_back(self, image, to):
        dmk, notes = t.convert(image, "dmk")
        self.assertEqual(notes, [])
        back, notes = t.convert(dmk, to)
        self.assertEqual(notes, [])
        self.assertEqual(back, image)
        return dmk

    def test_jv3_double_density(self):
        numbers = [n * 7 % 18 for n in range(18)]  # interleaved: the order stays
        image = t.write_jv3(jv3_disk(numbers=numbers))
        self.assertEqual(len(image), 8704 + 720 * 256)
        dmk = self.there_and_back(image, "jv3")
        self.assertEqual(len(dmk), 16 + 40 * 0x1900)
        self.assertEqual(dmk[:5], b"\x00\x28\x00\x19\x10")

    def test_jv3_two_sides_80_tracks_is_one_block(self):
        dmk = self.there_and_back(t.write_jv3(jv3_disk(80, 2)), "jv3")
        self.assertEqual(len(dmk), 16 + 160 * 0x1900)
        self.assertEqual(dmk[4], 0)

    def test_jv3_second_block_and_8_inch_tracks(self):
        image = t.write_jv3(jv3_disk(77, 2, numbers=range(30)))
        dmk = self.there_and_back(image, "jv3")
        self.assertEqual(int.from_bytes(dmk[2:4], "little"), 0x2940)

    def test_jv3_sizes_densities_marks_and_errors(self):
        disk = t.Disk(40, 1)
        track = disk.at(0, 0)
        n = 0
        for size in (128, 256, 512, 1024):
            for dd in (True, False):
                track.append(t.Sector(0, 0, n, size, dd, 0xfb, size == 512, data_of(0, 0, n, size)))
                n += 1
        for dam in (0xf8, 0xf9, 0xfa, 0xfb):
            disk.at(39, 0).append(t.Sector(39, 0, dam, 256, False, dam, False, data_of(1, 0, dam, 256)))
        self.there_and_back(t.write_jv3(disk), "jv3")

    def test_jv3_write_protected_and_free_headers(self):
        disk = jv3_disk()
        disk.protected = True
        image = bytearray(t.write_jv3(disk))
        dmk = self.there_and_back(bytes(image), "jv3")
        self.assertEqual(dmk[0], 0xff)
        # A free header in the middle keeps its data's place.
        image[3 * 5:3 * 6] = b"\xff\xff\xff"
        disk = t.read(bytes(image))
        self.assertEqual([s.number for s in disk.tracks[0][0]][:6], [0, 1, 2, 3, 4, 6])
        self.assertEqual(disk.tracks[0][0][5].data, data_of(0, 0, 6, 256))

    def test_jv3_cut_short(self):
        image = t.write_jv3(jv3_disk())
        dmk, notes = t.convert(image[:-300], "dmk")
        self.assertIn("2 sectors", notes[0])
        self.assertEqual(t.read(dmk).tracks[39][0][17].data, b"\xe5" * 256)

    def test_jv1(self):
        image = b"".join(data_of(track, 0, n, 256) for track in range(35) for n in range(10))
        self.assertEqual(t.kind(image), "jv1")
        dmk = self.there_and_back(image, "jv1")
        self.assertEqual(dmk[1], 40)
        sectors = t.read(dmk).tracks
        self.assertEqual({s.dam for s in sectors[17][0]}, {0xf8})
        self.assertEqual([s.number for s in sectors[0][0]], [0, 5, 1, 6, 2, 7, 3, 8, 4, 9])
        self.assertFalse(any(s.dd for s in sectors[0][0]))

    def test_tracks(self):
        image = t.write_jv3(jv3_disk(41))
        self.assertEqual(t.convert(image, "dmk")[0][1], 80)
        self.assertEqual(t.convert(image, "dmk", 41)[0][1], 41)
        with self.assertRaises(t.DiskError):
            t.convert(image, "dmk", 40)

    def test_dmk_made_whole(self):
        # As other emulators make a blank: the header, no tracks in it.
        made, _ = t.convert(bytes((0, 0, 0, 0x19, 0x10)) + bytes(11), "dmk")
        self.assertEqual(made, t.blank_dmk(40, 1))
        self.assertEqual(len(made), 16 + 40 * 0x1900)
        self.assertEqual(len(t.blank_dmk(80, 2)), 16 + 160 * 0x1900)
        self.assertEqual(t.read(made).sectors(), [])
        whole = t.write_dmk(jv3_disk())
        self.assertEqual(t.convert(whole[:-100], "dmk")[0][:-100], whole[:-100])

    def test_single_byte_dmk(self):
        # Option 40h: single density without its bytes doubled.
        doubled = t.write_dmk(jv3_disk(1, dd=False, numbers=range(10), dir_track=None), 1)
        track = doubled[16:]
        table = b"".join((128 + (int.from_bytes(track[i:i + 2], "little") - 128) // 2).to_bytes(2, "little")
                         for i in range(0, 20, 2)).ljust(128, b"\x00")
        single = t.dmk_header(1, 128 + 3136, 1)
        single = single[:4] + bytes((single[4] | 0x40,)) + single[5:] + table + track[128::2]
        self.assertEqual(t.read(single).sectors(), t.read(doubled).sectors())


class Refused(unittest.TestCase):
    def refused(self, image, to, why):
        with self.assertRaisesRegex(t.DiskError, why):
            t.convert(image, to)

    def test_not_a_disk(self):
        self.refused(b"", "dmk", "not a disk")
        self.refused(b"x" * 1000, "dmk", "not a disk")

    def test_jv1_needs_its_own_layout(self):
        plain = dict(tracks=35, dd=False, numbers=range(10), dir_track=17)
        t.write_jv1(jv3_disk(**plain))
        self.refused(t.write_dmk(jv3_disk()), "jv1", "sectors 0 to 9")
        self.refused(t.write_dmk(jv3_disk(**{**plain, "dd": True})), "jv1", "single density")
        self.refused(t.write_dmk(jv3_disk(**{**plain, "sides": 2})), "jv1", "one side")
        self.refused(t.write_dmk(jv3_disk(**{**plain, "dir_track": 20})), "jv1", "data mark")
        disk = jv3_disk(**plain)
        change(disk, 3, 4, bad=True)
        self.refused(t.write_dmk(disk), "jv1", "CRC: track 3, sector 4")
        self.refused(t.blank_dmk(40, 1), "jv1", "blank")

    def test_protections(self):
        # A header for another track or side, one with a wrong CRC, no data.
        disk = jv3_disk(1)
        good = t.write_dmk(disk)
        for field, value, why in (("track", 9, "says track 9"), ("side", 5, "side 5")):
            disk = jv3_disk(1)
            change(disk, 0, 2, **{field: value})
            self.refused(t.write_dmk(disk), "jv3", why)
        third = 16 + (int.from_bytes(good[16 + 4:16 + 6], "little") & 0x3fff)
        bad = bytearray(good)
        bad[third + 3] ^= 1
        self.refused(bytes(bad), "jv3", "wrong CRC in its header")
        bad = bytearray(good)
        bad[third + 7 + 22 + 12 + 3] = 0x4e  # the data mark
        bad[third + 7 + 22 + 12 + 4:third + 7 + 90] = bytes(90 - 22 - 16)
        self.refused(bytes(bad), "jv3", "no data")
        # A pointer into the middle of the sector before.
        bad = bytearray(good)
        bad[third + 100:third + 107] = t.field(bytes((0xfe, 0, 0, 77, 1)), True)[3:]
        table = [int.from_bytes(good[i:i + 2], "little") for i in range(16, 16 + 36, 2)]
        table.insert(3, table[2] + 100)
        bad[16:16 + 38] = b"".join(p.to_bytes(2, "little") for p in table)
        self.refused(bytes(bad), "jv3", "runs into the next")

    def test_jv3_marks(self):
        disk = jv3_disk(1)
        change(disk, 0, 0, dam=0xfa)
        self.refused(t.write_dmk(disk), "jv3", "data mark FA")

    def test_too_full(self):
        self.refused(t.write_jv3(jv3_disk(1, numbers=range(40))), "dmk", "room")


class Command(unittest.TestCase):
    def run_tool(self, *args):
        return subprocess.run([sys.executable, TOOL, *args], capture_output=True, text=True)

    def test_commands(self):
        with tempfile.TemporaryDirectory() as d:
            jv3, dmk, dsk = (os.path.join(d, n) for n in ("a.dsk", "a.dmk", "b.dsk"))
            with open(jv3, "wb") as f:
                f.write(t.write_jv3(jv3_disk()))
            self.assertEqual(self.run_tool("convert", jv3, dmk).returncode, 0)
            self.assertIn("--to", self.run_tool("convert", dmk, dsk).stderr)
            self.assertFalse(os.path.exists(dsk))
            self.assertIn("sectors 0 to 9", self.run_tool("convert", dmk, dsk, "--to", "jv1").stderr)
            self.assertFalse(os.path.exists(dsk))
            self.assertEqual(self.run_tool("convert", dmk, dsk, "--to", "jv3").returncode, 0)
            with open(jv3, "rb") as a, open(dsk, "rb") as b:
                self.assertEqual(a.read(), b.read())
            self.assertIn("720 sectors of 256 bytes, double", self.run_tool("info", dmk).stdout)
            self.assertEqual(self.run_tool("blank", dmk, "--tracks", "80", "--sides", "2").returncode, 0)
            self.assertIn("80 tracks, 2 sides", self.run_tool("info", dmk).stdout)



LDOS_DISK = os.path.join(os.path.dirname(TOOL), "..", "lib", "misosys", "ldos-531.dsk")


class Ldos(unittest.TestCase):
    """ldos: what LDOS 5.3.1's FORMAT and BASIC wrote on disks in the harness
    (2026-12-15), byte for byte where it matters."""

    def make(self, files=(), tracks=40, sides=1, name="GAMES"):
        with open(LDOS_DISK, "rb") as f:
            boot = f.read()
        made = t.make_ldos(boot, name, (1991, 12, 13), tracks, sides, list(files))
        return {(s.track, s.side, s.number): s for s in t.read(made).sectors()}

    def test_patched(self):
        self.assertEqual(t.patched(b"\xc9\x01\xc9\x02", ["0:c901=c301", "2:c9=c3"]), b"\xc3\x01\xc3\x02")
        for bad in ("0:c3=c9", "3:0203=0000", "0:c9=", "0:c9=c3c3", "zz", "0:=", "0:c9"):
            with self.assertRaises(t.DiskError):
                t.patched(b"\xc9\x01\xc9\x02", [bad])

    def test_fix(self):
        misosys = os.path.join(os.path.dirname(TOOL), "..", "lib", "misosys")
        for system, dates in (("ldos-531.dsk", "dates-ldos.fix"), ("lsdos-631.dsk", "dates-lsdos.fix")):
            with open(os.path.join(misosys, system), "rb") as f:
                image = f.read()
            with open(os.path.join(misosys, dates)) as f:
                fix = f.read()
            made = t.fixed(image, fix)
            before = b"".join(s.data for s in t.read(image).sectors())
            after = b"".join(s.data for s in t.read(made).sectors())
            wanted = sum(old != new for c in t.read_fix(fix).values() for old, new in c.values())
            self.assertEqual(sum(x != y for x, y in zip(before, after)), wanted)
            with self.assertRaisesRegex(t.DiskError, "the disk has"):
                t.fixed(made, fix)  # already on it
            with open(os.path.join(misosys, dates.replace("dates", "clock"))) as f:
                t.fixed(made, f.read())  # goes on after it
        for bad in ("D00,00=01", "PATCH SYS0/SYS\nD00,00=1", "PATCH SYS0/SYS\nD00,00=01",
                    "PATCH NONE/SYS\nD00,00=01\nF00,00=02", "PATCH SYS0/SYS\nDFF,00=01\nFFF,00=02"):
            with self.assertRaises(t.DiskError):
                t.fixed(image, bad)

    def test_auto(self):
        misosys = os.path.join(os.path.dirname(TOOL), "..", "lib", "misosys")
        for system, at, offset in (("ldos-531.dsk", (20, 0, 0), 0xe0), ("lsdos-631.dsk", (0, 0, 2), 0x20)):
            with open(os.path.join(misosys, system), "rb") as f:
                image = f.read()
            made = t.with_auto(image, "set *cl x/dvr")
            old = {(s.track, s.side, s.number): s.data for s in t.read(image).sectors()}
            new = {(s.track, s.side, s.number): s.data for s in t.read(made).sectors()}
            self.assertEqual([k for k in old if old[k] != new[k]], [at])
            self.assertEqual(new[at][offset:offset + 14], b"SET *CL X/DVR\r")
            self.assertEqual(new[at][:offset] + new[at][offset + 14:], old[at][:offset] + old[at][offset + 14:])
            with self.assertRaisesRegex(t.DiskError, "already"):
                t.with_auto(made, "dir")
            with self.assertRaisesRegex(t.DiskError, "31 characters"):
                t.with_auto(image, "x" * 32)
        with self.assertRaisesRegex(t.DiskError, "neither"):
            t.with_auto(t.blank_dmk(40, 1), "dir")

    def test_add(self):
        misosys = os.path.join(os.path.dirname(TOOL), "..", "lib", "misosys")
        data = bytes(i * 11 & 0xff for i in range(5 * 256 + 9))
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "x")
            with open(path, "wb") as f:
                f.write(data)
            for system in ("ldos-531.dsk", "lsdos-631.dsk"):
                with open(os.path.join(misosys, system), "rb") as f:
                    image = f.read()
                made = t.with_file(image, "NEW/DAT=%s@01/02/2027" % path)
                self.assertEqual(bytes(lsdos.Files(made).get("NEW/DAT"))[:len(data)], data)
                # Nothing else on it has changed
                before, after = lsdos.Files(t.convert(image, "dmk")[0]), lsdos.Files(made)
                for name in ("FORMAT/CMD", "BACKUP/CMD", "SYS0/SYS"):
                    self.assertEqual(before.get(name), after.get(name))
                with self.assertRaisesRegex(t.DiskError, "already"):
                    t.with_file(made, "NEW/DAT=%s@01/02/2027" % path)
                with self.assertRaisesRegex(t.DiskError, "a file to add is"):
                    t.with_file(image, "NEW/DAT=" + path)
            with self.assertRaisesRegex(t.DiskError, "neither"):
                t.with_file(t.blank_dmk(40, 1), "NEW/DAT=%s@01/02/2027" % path)

    def test_hashes(self):
        self.assertEqual(t.ldos_name_hash(b"BOOT    SYS"), 0xa2)
        self.assertEqual(t.ldos_name_hash(b"DIR     SYS"), 0xc4)
        self.assertEqual(t.ldos_name_hash(b"HELLO   BAS"), 0x9b)
        self.assertEqual(t.ldos_password_hash("PASSWORD"), 0x42e0)
        self.assertEqual(t.ldos_password_hash(""), 0x4296)

    def test_empty(self):
        for tracks, sides, gat_cd, free in ((40, 1, 0xca, 0xf8), (80, 2, 0xea, 0xc0)):
            s = self.make(tracks=tracks, sides=sides)
            dir_cyl = tracks // 2
            self.assertEqual(len(s), tracks * sides * 18)
            boot = s[(0, 0, 0)].data
            self.assertEqual((boot[2], boot[0x95]), (dir_cyl, 0x18))
            self.assertEqual(s[(0, 0, 1)].data, boot)
            gat = s[(dir_cyl, 0, 0)].data
            self.assertEqual(gat[0], free | 1)
            self.assertEqual(gat[dir_cyl], 0xff)
            self.assertEqual(gat[1], free)
            self.assertEqual(gat[tracks], 0xff)
            self.assertEqual(gat[0xcb:0xe1], bytes((0x53, tracks - 35, gat_cd, 0xe0, 0x42)) +
                             b"GAMES   12/13/91\r")
            self.assertEqual(s[(0, 0, 3)].data, gat)
            self.assertEqual(s[(dir_cyl, 0, 1)].data[:2], b"\xa2\xc4")
            entries = s[(dir_cyl, 0, 3)].data[:32]
            self.assertEqual(entries.hex(), "5d00000000" + b"DIR     SYS".hex() + "ae019642" +
                             "%02x00%02x%02x" % (min(18 * sides, 34), dir_cyl, 18 * sides // 6 - 1) + "ff" * 8)
            self.assertTrue(all(x.dam == 0xf8 for k, x in s.items() if k[0] == dir_cyl))
            self.assertEqual(s[(5, 0, 7)].data, b"\x6d\xb6" * 128)

    def test_files(self):
        with tempfile.TemporaryDirectory() as d:
            hello, big, doc = (os.path.join(d, n) for n in ("HELLO.BAS", "big.cmd", "doc.txt"))
            with open(hello, "wb") as f:
                f.write(bytes.fromhex("ffd76e0a00b22031000000"))
            data = bytes(i * 7 & 0xff for i in range(100 * 256 + 3))  # 101 sectors: across the directory
            with open(big, "wb") as f:
                f.write(data)
            with open(doc, "wb") as f:
                f.write(b"one\r\ntwo\nit\x92s \x96 so\n")
            s = self.make([hello, big + "=GAME/CMD", "text:" + doc + "=READ/ME"])
        gat = s[(20, 0, 0)].data
        hit = s[(20, 0, 1)].data
        # HELLO/BAS where LDOS put it: cylinder 1's first granule, slot A0h
        self.assertEqual(hit[0xa0], 0x9b)
        self.assertEqual(s[(20, 0, 2)].data[0xa0:0xb8].hex(),
                         "100c6b0b00" + b"HELLO   BAS".hex() + "9642000b0100" + "0100")
        self.assertEqual(s[(1, 0, 0)].data[:11], bytes.fromhex("ffd76e0a00b22031000000"))
        # GAME/CMD: 17 granules from cylinder 1's second on, around the directory
        entry = s[(20, 0, 4)].data[:32]  # slot 2: row 0 of the third sector of entries
        self.assertEqual(entry[5:16], b"GAME    CMD")
        self.assertEqual((entry[3], int.from_bytes(entry[20:22], "little")), (3, 101))
        extents, read = [], b""
        for i in range(22, 30, 2):
            if entry[i] == 0xff:
                break
            extents.append((entry[i], entry[i + 1] >> 5, (entry[i + 1] & 31) + 1))
        self.assertEqual(sum(n for _, _, n in extents), 17)
        self.assertNotIn(20, [c for c, _, _ in extents])
        for cyl, first, count in extents:
            for g in range(first, first + count):
                c, g = cyl + g // 3, g % 3
                for n in range(6):
                    read += s[(c, 0, g * 6 + n)].data
        self.assertEqual(read[:len(data)], data)
        self.assertEqual(gat[1], 0xff)
        self.assertEqual(gat[20], 0xff)
        # READ/ME as the TRS-80's text
        readme = s[(20, 0, 5)].data[:32]  # slot 3
        self.assertEqual(readme[5:16], b"READ    ME ")
        cyl, gran = readme[22], readme[23] >> 5
        self.assertEqual(s[(cyl, 0, gran * 6)].data[:16], b"one\rtwo\rit's - so\r"[:16])

    def test_refused(self):
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "x")
            with open(path, "wb") as f:
                f.write(bytes(200 * 1024))
            with self.assertRaisesRegex(t.DiskError, "full"):
                self.make([path + "=A/CMD"])
            with self.assertRaisesRegex(t.DiskError, "no TRS-80 file name"):
                self.make([path + "=1ABC/CMD"])
            with self.assertRaisesRegex(t.DiskError, "more than 4 extents"):
                self.make([path + "=A/CMD"], tracks=80, sides=2)  # 134 granules, 32 an extent
            with open(path, "wb") as f:
                f.write(b"10")
            with self.assertRaisesRegex(t.DiskError, "twice"):
                self.make([path + "=A", path + "=A"])


def saved(*lines):
    """A program as the Model III's BASIC saves it: (number, text) with the
    words in <> as tokens."""
    out = b"\xff"
    for number, text in lines:
        code = re.sub(r"<([^<>]+|[<>])>", lambda m: chr(0x80 + b.TOKENS.index(m.group(1))), text)
        out += b"\x01\x01" + number.to_bytes(2, "little") + code.encode("latin-1") + b"\0"
    return out + b"\0\0"


class Basic6(unittest.TestCase):
    """The Model III's BASIC programs as LS-DOS 6's BASIC takes them."""

    def line(self, text):
        out = b.basic6(saved((10, text)))
        self.assertTrue(out.endswith(b"\r"))
        return out[:-1].decode("latin-1")

    def test_words_get_spaces(self):
        self.assertEqual(self.line('<FOR>I<=>1<TO>9:<PRINT>"A<TO>B";I:<NEXT>'.replace("A<TO>B", "ATOB")),
                         '10 FOR I=1 TO 9: PRINT "ATOB";I: NEXT')

    def test_names_are_two_characters(self):
        self.assertEqual(self.line("COUNT$<=>RUPEE%<+>AB(COLOR)"), "10 CO$=RU%+AB(CO)")

    def test_print_at(self):
        self.assertEqual(self.line('<PRINT>@450,"X"'), '10 PRINT@(7,2),"X"')
        self.assertEqual(self.line("<PRINT>@L<*>64,X"), "10 PRINT@( INT((L*64)/64),(L*64) AND 63),X")

    def test_if_gets_then(self):
        self.assertEqual(self.line('<IF>A$<=>"S"B$<=>"T"'), '10 IF A$="S" THEN B$="T"')
        self.assertEqual(self.line("<IF>A<=>1<PRINT>A"), "10 IF A=1 THEN PRINT A")
        self.assertEqual(self.line("<IF>A<=>1<GOTO>20:<ELSE>30"), "10 IF A=1 GOTO 20 ELSE 30")

    def test_numbers_and_powers(self):
        self.assertEqual(self.line("A<=>1.5E<->3<[>2"), "10 A=1.5E-3^2")

    def test_clear_loses_the_string_space(self):
        self.assertEqual(self.line("<CLEAR>200:A<=>1"), "10 CLEAR:A=1")

    def test_data_and_comments_stay(self):
        self.assertEqual(self.line("<DATA>A TO B,COUNT:<REM>COUNT <FOR> 1".replace("<FOR>", "FOR")),
                         "10 DATA A TO B,COUNT: REMCOUNT FOR 1")
        self.assertEqual(self.line("A<=>1:<REM><'>COUNT"), "10 A=1 'COUNT")

    def refused(self, why, *lines, fixes=None):
        with self.assertRaisesRegex(b.BasicError, why):
            b.basic6(saved(*lines), fixes)

    def test_refused(self):
        self.refused("line 10: LS-DOS's BASIC has no POKE", (10, "<POKE>15360,1"))
        self.refused("line 10: LS-DOS's BASIC has no SET", (10, "<SET>(1,2)"))
        self.refused("65535", (65535, "<END>"))
        self.refused("line 20: a NEXT more", (10, "<FOR>I<=>1<TO>2"), (20, "<IF>A<THEN><NEXT><ELSE><NEXT>"))
        self.refused("too long", (10, "A$<=>\"" + 250 * "x" + "\""))
        with self.assertRaises(b.BasicError):
            b.basic6(b"10 PRINT\r")

    def test_fixes(self):
        fixes = b.read_fixes("# a comment\nA/BAS 10 CLS\nA/BAS 20\nA/BAS +15 BEEP\nB/BAS 10 END\n")
        self.assertEqual(b.basic6(saved((10, "<POKE>1,2"), (20, "<CLS>"), (30, "<END>")), fixes["A/BAS"]),
                         b"10 CLS\r15 BEEP\r30 END\r")
        self.refused("no line 20", (10, "<CLS>"), fixes=fixes["A/BAS"])
        self.refused("line 15 twice", (10, "<CLS>"), (15, "<CLS>"), (20, "<CLS>"), fixes=fixes["A/BAS"])


if __name__ == "__main__":
    unittest.main()
