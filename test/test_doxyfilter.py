#!/usr/bin/env python3
"""docs/api/doxyfilter.py: what it makes of the headers' comments for
Doxygen, and that no header of the platform loses one."""

import os
import re
import sys
import unittest

sys.dont_write_bytecode = True
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.join(ROOT, "docs", "api"))
import doxyfilter as d  # noqa: E402


def convert(text):
    return "\n".join(d.convert(text.split("\n"), "lib/x.h"))


TOP = "#define X_H\n\n// The file. More.\n\n"
TOP_OUT = "#define X_H\n/// @file lib/x.h\n/// The file. More.\n\n"


class Filter(unittest.TestCase):
    def check(self, text, out):
        self.assertEqual(convert(TOP + text), TOP_OUT + out)

    def test_above_and_beside(self):
        self.check("// Does it.\nvoid f(void);\nint g(void); // how many\n",
                   "/// Does it.\nvoid f(void);\nint g(void); ///< how many\n")

    def test_beside_goes_on(self):
        self.check("typedef struct { // a thing\n\tint a; // one,\n\t       // and more\n\t// the next\n\tint b;\n} t;\n",
                   "typedef struct { // a thing\n\tint a; ///< one,\n\t       ///< and more\n\t/// the next\n\tint b;\n} t;\n")

    def test_alone_is_the_files(self):
        self.check("int a;\n\n// Of all below.\n\nint b;\n",
                   "int a;\n/// @file lib/x.h\n/// Of all below.\n\nint b;\n")

    def test_define_before_its_function(self):
        self.check("// The text of it.\n#define TEXT_MAX 4\nvoid text(char t[TEXT_MAX]);\n",
                   "#define TEXT_MAX 4\n/// The text of it.\nvoid text(char t[TEXT_MAX]);\n")
        self.check("// Two.\n#define A 1\n#define B 2\nint a;\n", "/// Two.\n#define A 1\n#define B 2\nint a;\n")

    def test_text_is_text(self):
        self.check('const char *s; // "//" <a> @SOUND \\r 5% #1 @param x\n',
                   'const char *s; ///< "//" \\<a\\> \\@SOUND \\\\r 5\\% \\#1 @param x\n')
        self.check('#define U "http://x"\n', '#define U "http://x"\n')

    def test_the_headers(self):
        with open(os.path.join(ROOT, "docs", "api", "Doxyfile"), encoding="utf-8") as f:
            dirs = re.findall(r"src/[\w-]+", f.read())
        self.assertGreater(len(dirs), 15)
        for lib in dirs:
            for name in sorted(os.listdir(os.path.join(ROOT, lib))):
                if not name.endswith(".h"):
                    continue
                with open(os.path.join(ROOT, lib, name), encoding="utf-8") as f:
                    lines = f.read().split("\n")
                with self.subTest(header=lib + "/" + name):
                    out = d.convert(list(lines), name)
                    self.assertEqual(len(out), len(lines))
                    # The code as it was, but for a define's change of place.
                    code = [re.sub(r"\s*//.*", "", x) for x in (lines, out) for x in x]
                    self.assertEqual(sorted(code[:len(lines)]), sorted(code[len(lines):]))


if __name__ == "__main__":
    unittest.main()
