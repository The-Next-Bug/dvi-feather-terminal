#!/usr/bin/env python3
"""tools/trs80disk.py on disks made here: every sector there and back, and
what JV1 and JV3 cannot keep refused."""

import os
import subprocess
import sys
import tempfile
import unittest

TOOL = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools", "trs80disk.py")
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(TOOL))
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


if __name__ == "__main__":
    unittest.main()
