#!/usr/bin/env python3
"""The firmware's size and free SRAM on each board, from the builds (bd ck8).

Usage: gen_memory.py [--build DIR] [--require] [OUT.md]
Reads DIR/<target> (default: build) of every boards/<target>.h: __end__ from
each program's .elf.map, the image's size from its .bin, and build-info.txt.
Writes a Markdown table, or prints it: scripts/docs.sh puts it into the
guide's "The RP2350's memory". A board that is not built, or whose build is
of another commit than the checkout, has no figures in it and is named on
stderr; --require makes that an error (CI).
"""

import argparse
import os
import re
import subprocess
import sys

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
PROGRAMS = (("dvi_terminal", "Terminal"), ("trs80", "TRS-80"), ("letni-pc", "letni-pc"), ("mac", "Macintosh"))
# The link sets a 2 KB .heap aside below the main SRAM's end (20080000h).
LIMIT = 0x2007f800
END = re.compile(r"^\s*(0x[0-9a-f]+)\s+__end__ = \.", re.M)


class Missing(Exception):
    pass


def program(build, name):
    """A program's image size and free SRAM, in bytes."""
    try:
        with open(os.path.join(build, name + ".elf.map")) as f:
            ends = END.findall(f.read())
        size = os.path.getsize(os.path.join(build, name + ".bin"))
    except FileNotFoundError as e:
        raise Missing("%s has no %s" % (build, os.path.basename(e.filename))) from e
    if len(ends) != 1:
        raise Missing("%s/%s.elf.map: __end__ is there %d times" % (build, name, len(ends)))
    return size, LIMIT - int(ends[0], 16)


def board(build, version):
    """Its programs' figures; version: what the checkout is, git describe's."""
    try:
        with open(os.path.join(build, "build-info.txt")) as f:
            info = dict(line.rstrip("\n").split("=", 1) for line in f if "=" in line)
    except FileNotFoundError as e:
        raise Missing("%s is not built" % build) from e
    built = info.get("git_describe", "unknown")
    if built != version:
        raise Missing("%s is of %s, not %s" % (build, built, version))
    # A program that needs what the board has not (letni-pc and mac, PSRAM) is skipped there.
    skipped = [s.split("(")[0] for s in info.get("skipped", "").split()]
    return [None if name in skipped else program(build, name) for name, _ in PROGRAMS]


def table(root, targets, version):
    """The table's lines, and what is missing."""
    head = ["Board"] + ["%s: %s" % (what, f)
                        for _, what in PROGRAMS for f in ("image", "free SRAM")]
    lines = ["| %s |" % " | ".join(head), "|---" * len(head) + "|"]
    missing = []
    for target in targets:
        try:
            cells = ["–" if n is None else "%.2f MB" % (n / 1e6) if i == 0 else "%.1f KB" % (n / 1024)
                     for figures in board(os.path.join(root, target), version)
                     for i, n in enumerate(figures or (None, None))]
        except Missing as e:
            missing.append(str(e))
            cells = ["not built"] + ["–"] * (2 * len(PROGRAMS) - 1)
        lines.append("| `%s` | %s |" % (target, " | ".join(cells)))
    return lines + ["", "Firmware version: %s." % version], missing


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--build", default=os.path.join(REPO, "build"), help="the builds' folder")
    p.add_argument("--require", action="store_true", help="fail when a board's build is missing")
    p.add_argument("out", nargs="?", help="the file to write")
    args = p.parse_args()
    targets = sorted(n[:-2] for n in os.listdir(os.path.join(REPO, "boards"))
                     if n.endswith(".h") and n != "example.h")
    # As scripts/build.sh writes it to build-info.txt.
    version = subprocess.run(["git", "-C", REPO, "describe", "--always", "--dirty"],
                             capture_output=True, text=True, check=False).stdout.strip() or "unknown"
    lines, missing = table(args.build, targets, version)
    for m in missing:
        print("gen_memory.py: no figures: " + m, file=sys.stderr)
    text = "\n".join(lines) + "\n"
    if args.out:
        with open(args.out, "w") as f:
            f.write(text)
    else:
        print(text, end="")
    if missing and args.require:
        sys.exit("gen_memory.py: every board has to be built (--require)")


if __name__ == "__main__":
    main()
