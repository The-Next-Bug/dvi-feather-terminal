#!/usr/bin/env python3
"""docs/guide/gen/gen_memory.py: the guide's memory figures out of builds
made up here, and no figures where a build is missing or old."""

import os
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "docs", "guide", "gen"))
import gen_memory as g  # noqa: E402


class Memory(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)

    def build(self, target, version="v1", end=0x2007d400, size=1500000, programs=("dvi_terminal", "trs80", "letni-pc"),
              skipped=""):
        path = os.path.join(self.dir.name, target)
        os.makedirs(path)
        with open(os.path.join(path, "build-info.txt"), "w") as f:
            f.write("target=%s\nskipped=%s\ngit_describe=%s\n" % (target, skipped, version))
        for name in programs:
            with open(os.path.join(path, name + ".elf.map"), "w") as f:
                f.write("   0x20000000   __data_start__ = .\n                0x%08x        __end__ = .\n" % end)
            with open(os.path.join(path, name + ".bin"), "wb") as f:
                f.truncate(size)

    def rows(self, *targets):
        lines, missing = g.table(self.dir.name, targets, "v1")
        self.assertEqual(lines[-1], "Firmware version: v1.")
        return lines[2:-2], missing

    def test_figures(self):
        self.build("a")
        self.assertEqual(self.rows("a"), (["| `a` | 1.50 MB | 9.0 KB | 1.50 MB | 9.0 KB | 1.50 MB | 9.0 KB |"], []))

    def test_a_skipped_program_is_not_missing(self):
        self.build("a", programs=("dvi_terminal", "trs80"), skipped="letni-pc(needs PSRAM) ")
        self.assertEqual(self.rows("a"), (["| `a` | 1.50 MB | 9.0 KB | 1.50 MB | 9.0 KB | – | – |"], []))

    def test_missing_and_old_builds_have_none(self):
        self.build("old", version="v0")
        self.build("half", programs=("dvi_terminal",))
        rows, missing = self.rows("none", "old", "half")
        self.assertEqual(rows, ["| `%s` | not built | – | – | – | – | – |" % t for t in ("none", "old", "half")])
        self.assertEqual(len(missing), 3)
        self.assertIn("none is not built", missing[0])
        self.assertIn("old is of v0, not v1", missing[1])
        self.assertIn("half has no trs80.elf.map", missing[2])


if __name__ == "__main__":
    unittest.main()
