#!/usr/bin/env python3
"""The reference ROM images and the extractor (bd v0z.2).

Usage: test_romref.py REFERENCE_DIR

Runs src/trs80/roms/reference/extract.py in its hermetic mode: the
checked-in rows (rows-*.txt, the trs-80.com disassembly trimmed to
address + bytes + disassembly text) rebuild the checked-in images byte
for byte, and every gate passes — the published checksums per region, the
Gen 1 cross-check against the vendored lib/trs80-roms/model4.rom, the
XDROM/XROM diff bytes at the three padding spots, and the Diagnostic's
facts (the stamp at 3000H, the entries at 3015H and 3039H, the FF tail
from 376FH). The rebuilt images go to a temporary directory; the
checked-in ones stay untouched.
"""

import os
import subprocess
import sys
import tempfile

if len(sys.argv) != 2:
    sys.exit("usage: test_romref.py REFERENCE_DIR")
ref_dir = sys.argv[1]
extract = os.path.join(ref_dir, "extract.py")
with tempfile.TemporaryDirectory() as out:
    result = subprocess.run([sys.executable, extract, "check", "--out", out],
                            capture_output=True, text=True)
sys.stdout.write(result.stdout)
sys.stderr.write(result.stderr)
sys.exit(result.returncode)