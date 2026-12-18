#!/usr/bin/env python3
"""The reference ROM images of the TRS-80 Model 4, from trs-80.com (bd v0z.2).

The bytes this repo rebuilds from source are gated on reference images, and
the reference images come from the disassembly on trs-80.com (the TRS-80
Revived Site, Ira Goldklang's archive):

- https://www.trs-80.com/sub-disassem-rom-m134.htm carries, in a JavaScript
  array literal `const disassemblyDataRaw = [...]`, the disassembly of every
  Model ROM version (plus RAM-map rows), one row per line, each with a
  bitmask of the versions it belongs to. Four versions are ours: the
  standard Gen 1 and Gen 2 (m4v10, m4v20) and Frank Durda's XDROM and XROM
  v3.33 (M.A.D. Software), which share the Gen 2's ROM A and B.
- https://www.trs-80.com/sub-disassem-rom-xdrom.htm carries the XDROM
  Diagnostic 1.1 (M.A.D. Software, 1989) as an HTML disassembly, at its run
  addresses 3000H-37FFH.

This script turns those pages into the checked-in reference data, and back:

- `from-html M134.HTML XDROM.HTML` parses both pages (the raw HTML is not
  checked in; fetch them, the URLs above) and writes the reference rows
  (`rows-*.txt`, the site's disassembly trimmed to address + bytes + the
  disassembly text, its comments left out) and the reference images
  (`*.rom`). This is the one-off regeneration path.
- `check` (the default) is the hermetic path: it rebuilds the images from
  the checked-in rows and verifies them against the checked-in images, the
  published checksums, the Gen 1 cross-check against the vendored
  `lib/trs80-roms/model4.rom`, the XDROM/XROM diff bytes and the
  Diagnostic's facts. `--out DIR` also writes the rebuilt images to DIR.

The reconstruction (the algorithm the m134 page's version mask implies,
verified against the published checksums and the vendored ROM):

1. A version's rows are the Q/R rows whose mask has the version's bit set
   and whose address is in 0000H-37FFH.
2. Rows whose mask equals the version's bit exactly are version-specific:
   they apply last and override.
3. The other (shared) rows apply first-wins: once an address is filled,
   later shared rows skip it. Site order within each group decides.

The rows a version gets are exactly what `from-html` selects, in that
order, into the version's rows file: the shared section first, then the
version-specific one. `check` rebuilds by the same rules, so the images are
reproducible from the checked-in data alone.

Rows elided with `...` (the page carries a few, all in the RAM map beyond
37FFH, none in the ROMs) are expanded from the mnemonic where it gives a
count (DEFS n reserves n zero bytes) and fail loudly otherwise; the ROM
rows are all explicit, so this is insurance for a future fetch.

Gates, the ones the plan (docs/ideas/xdrom-from-source.md) sets:

- the four 14 KB images match the published 16-bit sums, per region:
  Gen 1 9639/407C/178F (published C 1591), Gen 2 8F46/407C/4ABA (48BC),
  XDROM 8F46/407C/5C1A, XROM 8F46/407C/5C1D. The published C sums of the
  standard ROMs exclude the printer pass-through bytes at 37E8H-37E9H
  (FF FF there); the XDROM's and XROM's published sums are the raw sums
  (00 00 on the chip at 37E8H-37E9H).
- the Gen 1 image equals the vendored `lib/trs80-roms/model4.rom` byte for
  byte.
- XDROM and XROM differ in exactly the five bytes of the three padding
  spots: 31A4H-31A5H (28 0E / 01 27), 3527H-3528H (54 72 / 7D 5B), 37E7H
  (04 / 03), XDROM / XROM.
- the Diagnostic is 2048 bytes with the FF tail at 376FH-37FFH, the stamp
  at 3000H, its zeros at 3010H-3014H, the cold-start entry 3015H (LD
  SP,4100H) and the NMI entry 3039H (JP 3629H); `xdromdiag-full.rom` is
  the Gen 2 image with the Diagnostic in place of its ROM C (bytes
  3000H-37FFH), 14336 bytes.
"""

import json
import os
import re
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
MODEL4_ROM = os.path.normpath(
    os.path.join(HERE, "..", "..", "..", "..", "lib", "trs80-roms", "model4.rom"))

TRS80_ROM_SIZE = 0x3800
ROM_HI = 0x37FF
FETCHED = "2026-12-18"

# key, m134 version selector, its bit in the page's version mask, rows file,
# image, the page's version name, original authorship.
VERSIONS = [
    ("m4v10", "m4v10", 10, "rows-m4v10.txt", "m4v10.rom",
     "Model 4 - Standard Gen 1 60 Hz", "Tandy / Microsoft"),
    ("m4v20", "m4v20", 11, "rows-m4v20.txt", "m4v20.rom",
     "Model 4 - Standard Gen 2 60 Hz", "Tandy / Microsoft"),
    ("xdrom333", "m4vXDROM333", 19, "rows-xdrom333.txt", "xdrom333.rom",
     "Model 4D - XDROM v3.33 (15 May 1990)", "Frank Durda, M.A.D. Software"),
    ("xrom333", "m4vXROM333", 20, "rows-xrom333.txt", "xrom333.rom",
     "Model 4 - XROM v3.33 (15 May 1990)", "Frank Durda, M.A.D. Software"),
]

# key: A (0000-1FFF), B (2000-2FFF), C raw (3000-37FF), C published, and
# whether the published C sum excludes the printer pass-through bytes at
# 37E8H-37E9H (the standard ROMs; the XDROM's and XROM's are raw, 00 00 on
# the chip there). The m134 page publishes the first three per version.
CHECKSUMS = {
    "m4v10": (0x9639, 0x407C, 0x178F, 0x1591, True),
    "m4v20": (0x8F46, 0x407C, 0x4ABA, 0x48BC, True),
    "xdrom333": (0x8F46, 0x407C, 0x5C1A, 0x5C1A, False),
    "xrom333": (0x8F46, 0x407C, 0x5C1D, 0x5C1D, False),
}

# The XDROM/XROM padding spots: address -> (XDROM byte, XROM byte).
DIFF_SPOTS = {
    0x31A4: (0x28, 0x01),
    0x31A5: (0x0E, 0x27),
    0x3527: (0x54, 0x7D),
    0x3528: (0x72, 0x5B),
    0x37E7: (0x04, 0x03),
}

DIAG_ROWS = "rows-xdromdiag.txt"
DIAG_IMAGE = "xdromdiag.rom"
DIAG_FULL_IMAGE = "xdromdiag-full.rom"

DIAG_STAMP = b"(c) 1989 M.A.D.\x00"  # 3000H-300FH
DIAG_COLD = bytes([0x31, 0x00, 0x41])  # 3015H: LD SP,4100H
DIAG_NMI = bytes([0xC3, 0x29, 0x36])  # 3039H: JP 3629H, the sector-read NMI handler
DIAG_TAIL = 0x376F  # 376FH-37FFH: the unused tail, FF


def fail(msg):
    sys.exit("extract.py: " + msg)


# --- the pages ---------------------------------------------------------------


def m134_rows(html):
    """The m134 page's byte-carrying rows: (addr, raw hex tokens, mnemonic,
    mask), in the page's order. Q/R rows only; the rest are comments,
    sections and EQUates. The tokens are parsed only for the rows a version
    selects (the RAM-map rows elide, and are none of ours)."""
    m = re.search(r"const disassemblyDataRaw = \[(.*?)\n\t\];", html, re.S)
    if not m:
        fail("no disassemblyDataRaw in the m134 page")
    out = []
    for lineno, line in enumerate(m.group(1).splitlines(), 1):
        line = line.strip()
        if not line:
            continue
        try:
            row = json.loads(line.rstrip(","))
        except ValueError as e:
            fail("m134 line %d: %s" % (lineno, e))
        if row[0] not in ("Q", "R"):
            continue
        if not isinstance(row[-1], int):
            fail("m134 line %d: no version mask" % lineno)
        am = re.match(r"^([0-9A-F]{4})H$", row[1])
        if not am:
            fail("m134 line %d: bad address %r" % (lineno, row[1]))
        addr = int(am.group(1), 16)
        mnem = row[4] if len(row) > 4 and isinstance(row[4], str) else ""
        out.append((addr, row[3], mnem, row[-1]))
    return out


def m134_data(hexs, mnem, addr):
    """A row's bytes; the elided ones expand from the mnemonic or fail."""
    if "..." in hexs:
        if hexs.split() != ["..."]:
            fail("row at %04X: partial elision %r, cannot expand" % (addr, hexs))
        dm = re.search(r"DEFS\s+(\d+)", mnem)
        if not dm:
            fail("row at %04X: elided, no DEFS count in %r" % (addr, mnem))
        return b"\x00" * int(dm.group(1))
    return parse_hex(hexs.split(), "%04X" % addr)


def xdrom_rows(html):
    """The XDROM Diagnostic page's rows: (addr, data, mnemonic), in the
    page's order, at the run addresses 3000H-37FFH."""
    parts = html.split('<div class="assembly-row-combined"')
    if len(parts) < 2:
        fail("no assembly rows in the XDROM Diagnostic page")
    out = []
    for part in parts[1:]:
        am = re.match(r'[^>]*><div>([^<]*)</div>', part)
        if not am:
            fail("row without an address: %.60r" % part)
        rm = re.match(r"^([0-9A-F]{4})(?:-([0-9A-F]{4}))?$", am.group(1).strip())
        if not rm:
            fail("bad address %r" % am.group(1))
        addr = int(rm.group(1), 16)
        om = re.search(r'<span class="opcode2">(.*?)</span>', part, re.S)
        if not om:
            fail("row at %04X without opcodes" % addr)
        hexs = re.sub(r"<[^>]+>", " ", om.group(1))
        data = parse_hex(hexs.split(), "%04X" % addr)
        if rm.group(2) and int(rm.group(2), 16) != addr + len(data) - 1:
            fail("row at %04X-%04X has %d bytes" %
                 (addr, int(rm.group(2), 16), len(data)))
        if not 0x3000 <= addr <= ROM_HI:
            fail("row at %04X outside the Diagnostic's range" % addr)
        mm = re.search(r"</div><div>(.*?)<span class=\"opcode2\">", part, re.S)
        mnem = ""
        if mm:
            mnem = re.sub(r"\s+", " ", re.sub(r"<[^>]+>", "", mm.group(1))).strip()
        out.append((addr, data, mnem))
    return out


def parse_hex(toks, where):
    """Space-separated byte tokens, some of them `NN x n` repeats (the
    Diagnostic page's shorthand for a run of one byte)."""
    out = bytearray()
    i = 0
    while i < len(toks):
        t = toks[i]
        if not re.match(r"^[0-9A-F]{2}$", t):
            fail("row %s: bad byte token %r" % (where, t))
        b = int(t, 16)
        if i + 2 < len(toks) and toks[i + 1] == "x":
            if not re.match(r"^\d+$", toks[i + 2]):
                fail("row %s: bad repeat count %r" % (where, toks[i + 2]))
            out += bytes([b]) * int(toks[i + 2])
            i += 3
        else:
            out.append(b)
            i += 1
    return bytes(out)


# --- the rows files ----------------------------------------------------------


def format_row(addr, data, mnem):
    return "%04X\t%s%s" % (addr, " ".join("%02X" % b for b in data),
                           "\t" + mnem.replace("\t", " ") if mnem else "")


def write_rows(path, header, rows, overrides):
    with open(path, "w") as f:
        for line in header:
            f.write("# " + line + "\n" if line else "#\n")
        f.write("## shared\n")
        for addr, data, mnem in rows:
            f.write(format_row(addr, data, mnem) + "\n")
        f.write("## version-specific\n")
        for addr, data, mnem in overrides:
            f.write(format_row(addr, data, mnem) + "\n")


def read_rows(path):
    rows, overrides = [], []
    section = None
    with open(path) as f:
        for lineno, line in enumerate(f, 1):
            line = line.rstrip("\n")
            if line == "## shared":
                section = rows
                continue
            if line == "## version-specific":
                section = overrides
                continue
            if not line.strip() or line.startswith("#"):
                continue
            if section is None:
                fail("%s:%d: row before a section" % (path, lineno))
            fields = line.split("\t")
            if not re.match(r"^[0-9A-F]{4}$", fields[0]):
                fail("%s:%d: bad address %r" % (path, lineno, fields[0]))
            data = parse_hex(fields[1].split(), "%s:%d" % (path, lineno))
            mnem = fields[2] if len(fields) > 2 else ""
            section.append((int(fields[0], 16), data, mnem))
    return rows, overrides


# --- the reconstruction ------------------------------------------------------


def rebuild(rows, overrides, size, what, base=0):
    """First-wins for the shared rows, the version-specific ones last
    (overriding); fail on a gap, the reference data has none. `base` is the
    address the first row carries (the Diagnostic's rows are run addresses,
    3000H and up, in an image that starts at 0)."""
    img = bytearray(size)
    filled = bytearray(size)
    for addr, data, _mnem in rows:
        off = addr - base
        if off < 0 or off + len(data) > size:
            fail("%s: row at %04X runs past the image" % (what, addr))
        if filled[off]:
            continue  # first-wins
        img[off:off + len(data)] = data
        for i in range(len(data)):
            filled[off + i] = 1
    for addr, data, _mnem in overrides:
        off = addr - base
        if off < 0 or off + len(data) > size:
            fail("%s: specific row at %04X runs past the image" % (what, addr))
        img[off:off + len(data)] = data
        for i in range(len(data)):
            filled[off + i] = 1
    gaps = [i for i in range(size) if not filled[i]]
    if gaps:
        fail("%s: %d bytes with no row: %s" %
             (what, len(gaps), " ".join("%04X" % (base + g) for g in gaps[:12])))
    return bytes(img)


def select(m134, bit, lo, hi, what):
    """The rows of one version: the shared ones in page order, then the
    version-specific ones (the page's rows whose mask is exactly the
    version's bit). The elided rows expand here, where the range filter has
    already dropped the RAM map's."""
    shared, specific = [], []
    for addr, hexs, mnem, mask in m134:
        if not (mask & (1 << bit)) or not (lo <= addr <= hi):
            continue
        data = m134_data(hexs, mnem, addr)
        if not data:
            continue
        (specific if mask == (1 << bit) else shared).append((addr, data, mnem))
    return shared, specific


# --- the checks --------------------------------------------------------------


def check_sums(key, img):
    ea, eb, ec, ep, excl = CHECKSUMS[key]
    sums = (sum(img[0x0000:0x2000]) & 0xFFFF,
            sum(img[0x2000:0x3000]) & 0xFFFF,
            sum(img[0x3000:0x3800]) & 0xFFFF)
    if sums != (ea, eb, ec):
        fail("%s: sums %04X %04X %04X, the page has %04X %04X %04X" %
             ((key,) + sums + (ea, eb, ec)))
    published = (sums[2] - sum(img[0x37E8:0x37EA])) if excl else sums[2]
    if published != ep:
        fail("%s: published C sum %04X, the page has %04X" % (key, published, ep))


def check_diag(img):
    if len(img) != 0x800:
        fail("%s: %d bytes, the Diagnostic is 2048" % (DIAG_IMAGE, len(img)))
    if img[0:16] != DIAG_STAMP:
        fail("%s: no stamp at 3000H" % DIAG_IMAGE)
    if img[0x10:0x15] != b"\x00" * 5:
        fail("%s: no zeros at 3010H-3014H" % DIAG_IMAGE)
    if img[0x15:0x18] != DIAG_COLD:
        fail("%s: no LD SP,4100H at 3015H" % DIAG_IMAGE)
    if img[0x39:0x3C] != DIAG_NMI:
        fail("%s: no JP 3629H at 3039H" % DIAG_IMAGE)
    if any(b != 0xFF for b in img[DIAG_TAIL - 0x3000:]):
        fail("%s: the tail from 376FH is not all FF" % DIAG_IMAGE)


def check_diffs(xd, xr):
    diffs = sorted(a for a in range(TRS80_ROM_SIZE) if xd[a] != xr[a])
    if diffs != sorted(DIFF_SPOTS):
        fail("XDROM/XROM differ at %s, not at %s" %
             (["%04X" % a for a in diffs], ["%04X" % a for a in sorted(DIFF_SPOTS)]))
    for a, (bx, br) in DIFF_SPOTS.items():
        if xd[a] != bx or xr[a] != br:
            fail("XDROM/XROM at %04X: %02X/%02X, expected %02X/%02X" %
                 (a, xd[a], xr[a], bx, br))


# --- the modes ---------------------------------------------------------------


def version_header(key, selector, title, authors):
    return [
        "%s (%s) - reference rows" % (title, key),
        "",
        "The bytes of the ROM, from the disassembly on trs-80.com (the TRS-80",
        "Revived Site, Ira Goldklang's archive),",
        "https://www.trs-80.com/sub-disassem-rom-m134.htm (version %s)," % selector,
        "fetched %s. Original code: %s. See UPSTREAM.md beside these rows." %
        (FETCHED, authors),
        "The site's comments are not carried: a row is the address, the bytes",
        "and the disassembly text.",
        "",
        "Format: ADDRESS TAB SPACE-SEPARATED BYTES [TAB DISASSEMBLY TEXT]",
        "Rows apply in order: the \"## shared\" section first-wins (an address",
        "already filled keeps its bytes), then the \"## version-specific\" rows",
        "(the page's rows whose version mask is exactly this version's bit),",
        "which override. extract.py rebuilds the image from these rows and",
        "gates it on the published checksums; the rows carry no bytes for",
        "addresses beyond 37FFH (the RAM map is not ours).",
    ]


def cmd_from_html(m134_path, xdrom_path):
    with open(m134_path, encoding="utf-8", errors="replace") as f:
        m134 = m134_rows(f.read())
    with open(xdrom_path, encoding="utf-8", errors="replace") as f:
        xdrom = xdrom_rows(f.read())
    images = {}
    for key, selector, bit, rows_name, image, title, authors in VERSIONS:
        shared, specific = select(m134, bit, 0x0000, ROM_HI, key)
        write_rows(os.path.join(HERE, rows_name), version_header(key, selector, title, authors),
                   shared, specific)
        img = rebuild(shared, specific, TRS80_ROM_SIZE, key)
        with open(os.path.join(HERE, image), "wb") as f:
            f.write(img)
        images[key] = img
        print("%-10s %s: %d rows + %d specific, %d bytes, CRC-32 %08x" %
              (key, image, len(shared), len(specific), len(img), zlib.crc32(img)))
    write_rows(os.path.join(HERE, DIAG_ROWS), [
        "XDROM Diagnostic 1.1 - reference rows",
        "",
        "The bytes of the Diagnostic, from the disassembly on trs-80.com (the",
        "TRS-80 Revived Site, Ira Goldklang's archive),",
        "https://www.trs-80.com/sub-disassem-rom-xdrom.htm, fetched %s." % FETCHED,
        "(c) 1989 M.A.D. Software, version 1(1) of 1-Apr-89; Frank Durda.",
        "See UPSTREAM.md beside these rows.",
        "",
        "The Diagnostic runs at 3000H-37FFH: the addresses here are its run",
        "addresses (the XDROM chip carries it at offset 1800H-1FFFH, and the",
        "jumper maps the chip's upper 2K over the XDROM 3.33 code at run).",
        "",
        "Format: ADDRESS TAB SPACE-SEPARATED BYTES [TAB DISASSEMBLY TEXT]",
        "The page has one section; the rows apply in order, first-wins.",
    ], xdrom, [])
    diag = rebuild(xdrom, [], 0x800, DIAG_IMAGE, base=0x3000)
    with open(os.path.join(HERE, DIAG_IMAGE), "wb") as f:
        f.write(diag)
    print("%-10s %s: %d rows, %d bytes, CRC-32 %08x" %
          ("xdromdiag", DIAG_IMAGE, len(xdrom), len(diag), zlib.crc32(diag)))
    full = images["m4v20"][:0x3000] + diag
    with open(os.path.join(HERE, DIAG_FULL_IMAGE), "wb") as f:
        f.write(full)
    print("%-10s %s: %d bytes, CRC-32 %08x" %
          ("full", DIAG_FULL_IMAGE, len(full), zlib.crc32(full)))
    run_checks(images, diag, full, regenerated=True)


def cmd_check(out_dir):
    images, diag = {}, None
    for key, _selector, _bit, rows_name, image, _title, _authors in VERSIONS:
        shared, specific = read_rows(os.path.join(HERE, rows_name))
        img = rebuild(shared, specific, TRS80_ROM_SIZE, key)
        with open(os.path.join(HERE, image), "rb") as f:
            checked = f.read()
        if img != checked:
            fail("%s: the rows rebuild to different bytes than the checked-in image" % image)
        images[key] = img
    shared, _specific = read_rows(os.path.join(HERE, DIAG_ROWS))
    diag = rebuild(shared, [], 0x800, DIAG_IMAGE, base=0x3000)
    with open(os.path.join(HERE, DIAG_IMAGE), "rb") as f:
        if diag != f.read():
            fail("%s: the rows rebuild to different bytes than the checked-in image" % DIAG_IMAGE)
    full = images["m4v20"][:0x3000] + diag
    with open(os.path.join(HERE, DIAG_FULL_IMAGE), "rb") as f:
        if full != f.read():
            fail("%s: the rows rebuild to different bytes than the checked-in image" % DIAG_FULL_IMAGE)
    if out_dir:
        os.makedirs(out_dir, exist_ok=True)
        for key, _s, _b, _r, image, _t, _a in VERSIONS:
            with open(os.path.join(out_dir, image), "wb") as f:
                f.write(images[key])
        for name, img in ((DIAG_IMAGE, diag), (DIAG_FULL_IMAGE, full)):
            with open(os.path.join(out_dir, name), "wb") as f:
                f.write(img)
    run_checks(images, diag, full, regenerated=False)


def run_checks(images, diag, full, regenerated):
    for key, _s, _b, _r, image, _t, _a in VERSIONS:
        img = images[key]
        if len(img) != TRS80_ROM_SIZE:
            fail("%s: %d bytes, the image is %d" % (image, len(img), TRS80_ROM_SIZE))
        check_sums(key, img)
        print("%-12s sums %04X %04X %04X, CRC-32 %08x" %
              (key, sum(img[0:0x2000]) & 0xFFFF, sum(img[0x2000:0x3000]) & 0xFFFF,
               sum(img[0x3000:0x3800]) & 0xFFFF, zlib.crc32(img)))
    check_diffs(images["xdrom333"], images["xrom333"])
    print("XDROM/XROM differ at exactly the %d padding-spot bytes" % len(DIFF_SPOTS))
    check_diag(diag)
    print("%-12s 2048 bytes, stamp, entries at 3015H/3039H, FF tail from 376FH" % "xdromdiag")
    if len(full) != TRS80_ROM_SIZE or full[:0x3000] != images["m4v20"][:0x3000] \
            or full[0x3000:] != diag:
        fail("%s: not the Gen 2 image with the Diagnostic in ROM C" % DIAG_FULL_IMAGE)
    print("%-12s %d bytes, Gen 2 A+B + the Diagnostic, CRC-32 %08x" %
          ("xdromdiag-full", len(full), zlib.crc32(full)))
    with open(MODEL4_ROM, "rb") as f:
        vendored = f.read()
    if images["m4v10"] != vendored:
        fail("the Gen 1 image is not the vendored model4.rom (%d bytes here, %d there)" %
             (len(images["m4v10"]), len(vendored)))
    print("Gen 1 equals the vendored lib/trs80-roms/model4.rom byte for byte")
    if not regenerated:
        print("the rows rebuild every image; all gates pass")


def main():
    args = sys.argv[1:]
    if args and args[0] == "from-html":
        if len(args) != 3:
            fail("usage: extract.py from-html M134.HTML XDROM.HTML")
        cmd_from_html(args[1], args[2])
    else:
        out_dir = None
        if args and args[0] == "check":
            args = args[1:]
        if args and args[0] == "--out":
            if len(args) != 2:
                fail("usage: extract.py check [--out DIR]")
            out_dir = args[1]
        elif args:
            fail("usage: extract.py check [--out DIR]")
        cmd_check(out_dir)


if __name__ == "__main__":
    main()