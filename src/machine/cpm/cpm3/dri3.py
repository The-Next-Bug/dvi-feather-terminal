#!/usr/bin/env python3
"""CP/M 3's own parts from John Elliott's build tree (lib/dri-cpm/cpm3, bd
y6u.11): his MAKEFILE's recipes, run with DRI's RMAC, MAC and LINK under
CP/M 3 on the Z80 machine (cpmrun) instead of ZXCC.

Usage: dri3.py OUTDIR

CPMRUN names cpmrun (built by build.sh). Each step boots picosim's
cpm3-1.dsk on A: with a blank 8" work disk on B: holding the step's
sources and the tools disk on C: (RMAC, MAC and LINK from the tree), runs
the step's commands on B: and takes its outputs off the disk into OUTDIR
(lower-case names). An assembler's error line (its letter in column 1,
then the address), LINK's undefined symbols or a missing file fail the
build; so does an output that is not z80pack picosim's file byte for
byte (picosim's CP/M 3 is this release), unless EXPECTED_DIFFERENCES
says why. The console log of every step goes to OUTDIR/dri3.log.
"""

import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "src", "disks"))
import diskimg_gen  # noqa: E402

TREE = os.path.join(ROOT, "lib", "dri-cpm", "cpm3")
DISKS = os.path.join(ROOT, "lib", "z80pack", "picosim", "disks")

# The tools, from the tree: DRI's, as Elliott's build ran them.
TOOLS = {"RMAC.COM": "RMAC.CPM", "MAC.COM": "MAC.CPM", "LINK.COM": "LINK.CPM"}

# Where picosim keeps each output (its disk), to compare with.
REFERENCE = {
    "RESBDOS3.SPR": "cpm3gen.dsk",
    "BNKBDOS3.SPR": "cpm3gen.dsk",
}

# Outputs allowed to differ from picosim's, with the reason (none yet).
EXPECTED_DIFFERENCES = {}


def concat(*names):
    """Sources joined as DOS's COPY A+B+C joins text: each up to its ^Z,
    one ^Z at the end (an assembler stops at the first)."""
    data = b""
    for name in names:
        with open(os.path.join(TREE, name), "rb") as f:
            data += f.read().split(b"\x1a")[0]
    return data + b"\x1a"


def tree(name):
    with open(os.path.join(TREE, name), "rb") as f:
        return f.read()


# The steps: (sources on B: as {CP/M name: bytes}, commands run on B:,
# outputs taken off B:). Commands name the tools on C:.
STEPS = [
    # RESBDOS3.SPR: the resident BDOS (common memory).
    ({"RESBDOS.ASM": tree("RESBDOS.ASM"), "MAKEDATE.LIB": tree("MAKEDATE.LIB")},
     ["C:RMAC RESBDOS $PZ SZ", "C:LINK RESBDOS3=RESBDOS[OS]"],
     ["RESBDOS3.SPR"]),
    # BNKBDOS3.SPR: the banked BDOS, CPMBDOS2 (BANKED on) + CONBDOS + BDOS30.
    ({"CPMBDOS.ASM": concat("CPMBDOS2.ASM", "CONBDOS.ASM", "BDOS30.ASM"),
      "MAKEDATE.LIB": tree("MAKEDATE.LIB")},
     ["C:RMAC CPMBDOS $PZ SZ", "C:LINK BNKBDOS3=CPMBDOS[OS]"],
     ["BNKBDOS3.SPR"]),
]

FAILS = ["UNDEFINED SYMBOL", "NO FILE", "NO SOURCE FILE", "DISK FULL", "DIRECTORY FULL",
         "CANNOT CLOSE", "ERROR"]


def blank():
    with open(os.path.join(DISKS, "empty.dsk"), "rb") as f:
        return bytearray(f.read())


def tools_disk():
    image = blank()
    for cpm_name, tree_name in TOOLS.items():
        diskimg_gen.put_file(image, 0, diskimg_gen.fcb_name(cpm_name), pad(tree(tree_name)))
    return image


def pad(data):
    records = -(-len(data) // diskimg_gen.SECTOR)
    return data.ljust(records * diskimg_gen.SECTOR, b"\x1a")


def run_step(work, number, sources, commands, outputs, tools, log):
    image = blank()
    for name, data in sources.items():
        diskimg_gen.put_file(image, 0, diskimg_gen.fcb_name(name), pad(data))
    paths = [os.path.join(work, f"step{number}-{d}.dsk") for d in "abc"]
    with open(os.path.join(DISKS, "cpm3-1.dsk"), "rb") as f:
        boot = f.read()
    for path, data in zip(paths, (boot, image, tools)):
        with open(path, "wb") as f:
            f.write(data)
    # A: boots and runs picosim's PROFILE.SUB (VT100DYN's cursor query
    # takes typed keys: wait it out, as sysgen.run).
    script = [f"! {text}" for text in FAILS]
    script += ["> to see if it works", "> A>", "< B:", "> B>"]
    for command in commands:
        script += [f"< {command}", "> B>"]
    script_path = os.path.join(work, f"step{number}.run")
    with open(script_path, "w") as f:
        f.write("\n".join(script) + "\n")
    result = subprocess.run([os.environ["CPMRUN"], script_path] + paths,
                            capture_output=True)
    console = result.stdout.decode("latin-1").replace("\r", "")
    log.write(console)
    if result.returncode != 0:
        sys.exit(f"{console}{result.stderr.decode()}dri3.py: step {number} "
                 f"({commands[0]}) failed")
    errors = [line for line in console.split("\n") if re.match(r"[A-Z][0-9A-F]{4} ", line)]
    if errors:
        sys.exit("\n".join(errors) + f"\ndri3.py: step {number}: assembler errors (the letter "
                 "before each line)")
    with open(paths[1], "rb") as f:
        image = bytearray(f.read())
    found = {diskimg_gen.plain(name): data
             for user, name, data, _ in diskimg_gen.files(image) if user == 0}
    built = {}
    for name in outputs:
        if diskimg_gen.fcb_name(name) not in found:
            sys.exit(f"dri3.py: step {number} made no {name}")
        built[name] = found[diskimg_gen.fcb_name(name)]
    return built


def reference(name):
    image = bytearray(open(os.path.join(DISKS, REFERENCE[name]), "rb").read())
    for user, fname, data, _ in diskimg_gen.files(image):
        if user == 0 and diskimg_gen.plain(fname) == diskimg_gen.fcb_name(name):
            return data
    sys.exit(f"dri3.py: {name} is not on picosim's {REFERENCE[name]}")


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    out = sys.argv[1]
    work = os.path.join(out, "dri3work")
    os.makedirs(work, exist_ok=True)
    tools = tools_disk()
    differ = []
    with open(os.path.join(out, "dri3.log"), "w") as log:
        for number, (sources, commands, outputs) in enumerate(STEPS, 1):
            for name, data in run_step(work, number, sources, commands, outputs, tools,
                                       log).items():
                with open(os.path.join(out, name.lower()), "wb") as f:
                    f.write(data)
                if name in REFERENCE and data != reference(name) \
                        and name not in EXPECTED_DIFFERENCES:
                    differ.append(name)
    if differ:
        sys.exit("dri3.py: not picosim's (z80pack's CP/M 3) byte for byte: " + ", ".join(differ)
                 + f"\n(built in {out}; EXPECTED_DIFFERENCES lists the known ones)")


if __name__ == "__main__":
    main()
