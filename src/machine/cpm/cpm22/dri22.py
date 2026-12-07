#!/usr/bin/env python3
"""CP/M 2.2's utilities from Digital Research's sources (lib/dri-cpm/cpm22,
bd y6u.7), the counterpart of ../cpm3/dri3.py.

Usage: dri22.py [--compare] OUTDIR

Writes OUTDIR/{pip,load,stat,submit,ed,dump,asm,ddt,xsub,sysgen}.com and the log
OUTDIR/dri22.log.

- The PL/M programs (PIP, LOAD, STAT, SUBMIT, ED), on the host with the
  PL/M-80 toolchain in PLM80 (src/machine/cpm/plm80/build.sh: c-ports'
  plm80c, PL/M-80 V4.0): compiled, linked with DRI's BDOS interface
  OS5TRINT.SRC (EQUs) and plm80.lib, located at 0100H with a 100-byte
  stack, as z80pack picosim's binaries were (PIP and LOAD come out
  picosim's byte for byte; DRI compiled STAT, SUBMIT and ED with PL/M-80
  V3.1, whose code differs in places: lib/intel80tools/UPSTREAM.md). ED
  without ED20PAT, as picosim's. The last record filled with ^Z, as
  picosim's.
- The assembler programs, by DRI's MAC under picosim's CP/M 2.2 on the Z80
  machine (CPMRUN), as the CCP and BDOS (build.sh): DUMP; SYSGEN (with
  marked local changes for our system: drives A-H, only 8" floppies,
  bd y6u.14); ASM, its seven
  modules (AS0COM-AS6MAIN, each at its own ORG) in one image from 0100H;
  DDT and XSUB, relocatable: the module (DDT1ASM + DDT2MON, XSUB1)
  assembled at 0000H and again at 0100H, the bytes that differ by one
  marked in a bit map after it (what DRI's GENMOD made: genmod()), and the
  mover (DDT0MOV, XSUB0) over the page before it, which takes the
  module's length from 0101H. The last record filled with zeros.

DRI's own binaries hold whatever memory held in DS areas and past the
end (intel80tools' patch files list them), so --compare checks only the
bytes the sources define, against picosim's files (what CPM22 carried),
and fails on any other difference unless EXPECTED_DIFFERENCES gives the
reason.
"""

import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "src", "disks"))
sys.path.insert(0, os.path.join(ROOT, "src", "machine", "cpm"))
sys.path.insert(0, os.path.join(ROOT, "src", "machine", "cpm", "cpm3"))
import diskimg_gen  # noqa: E402
import dri3  # noqa: E402
import hex2bin  # noqa: E402

TREE = os.path.join(ROOT, "lib", "dri-cpm", "cpm22")
DISKS = os.path.join(ROOT, "lib", "z80pack", "picosim", "disks")

PLM_PROGRAMS = ["PIP", "LOAD", "STAT", "SUBMIT", "ED"]
ASM_MODULES = ["AS0COM", "AS1IO", "AS2SCAN", "AS3SYM", "AS4SEAR", "AS5OPER", "AS6MAIN"]
# Relocatable programs: the mover, then the module's sources, each with
# the line that sets its origin (0000H; 0100H in the second copy).
RELOCATABLE = {
    "DDT": ("DDT0MOV", [("DDT1ASM", "\tORG\t0000H\t\t;READY FOR RELOCATION\r\n"),
                        ("DDT2MON", "\tORG\t0000H\r\n")]),
    "XSUB": ("XSUB0", [("XSUB1", "bias\tequ\t0000h\t;bias for relocation\r\n")]),
}

# Programs whose defined bytes --compare lets differ from picosim's, and why.
EXPECTED_DIFFERENCES = {
    "STAT.COM": "DRI compiled it with PL/M-80 V3.1; plm80c is V4.0 (28 short runs of code)",
    "SUBMIT.COM": "DRI compiled it with PL/M-80 V3.1; plm80c is V4.0 (3 short runs of code)",
    "ED.COM": "DRI compiled it with PL/M-80 V3.1; plm80c is V4.0 (57 short runs of code)",
    "SYSGEN.COM": "our local changes (drives A-H, the system track check, bd y6u.14); "
                  "without them picosim's byte for byte",
}


def tree(name):
    with open(os.path.join(TREE, name), "rb") as f:
        return f.read()


def records_from(data, base):
    """A HEX file's bytes as an image from base, gaps zeroed, and the set of
    offsets its records define."""
    out, defined = bytearray(), set()
    for address, record in hex2bin.records(data):
        at = address - base
        if at < 0:
            sys.exit(f"dri22.py: HEX record below {base:04X}H at {address:04X}H")
        out += bytes(max(0, at + len(record) - len(out)))
        out[at:at + len(record)] = record
        defined.update(range(at, at + len(record)))
    return out, defined


def merge(hexes, base):
    out, defined = bytearray(), set()
    for data in hexes:
        image, more = records_from(data, base)
        if defined & more:
            sys.exit("dri22.py: HEX files overlap")
        out += bytes(max(0, len(image) - len(out)))
        for at in more:
            out[at] = image[at]
        defined |= more
    return out, defined


def genmod(at0, at1):
    """DRI's GENMOD: the module assembled at 0000H (at0) and at 0100H (at1)
    as the module and a bit map, a bit per byte (first byte in the high
    bit), set where the byte is a page to relocate (at1's is at0's + 1)."""
    if len(at0) != len(at1):
        sys.exit("dri22.py: the two assemblies differ in length")
    bits = bytearray(-(-len(at0) // 8))
    for i, (a, b) in enumerate(zip(at0, at1)):
        if (b - a) & 0xff == 1:
            bits[i // 8] |= 0x80 >> (i % 8)
        elif a != b:
            sys.exit(f"dri22.py: the two assemblies differ by {(b - a) & 0xff} at {i:04X}H")
    return bytes(at0) + bytes(bits)


def zero_pad(data):
    return data.ljust(-(-len(data) // diskimg_gen.SECTOR) * diskimg_gen.SECTOR, b"\0")


def plm_programs(work, log):
    """{NAME.COM: (data, defined offsets)} for the PL/M programs."""
    os.makedirs(work, exist_ok=True)
    for name in os.listdir(TREE):
        with open(os.path.join(work, name.lower()), "wb") as f:
            f.write(tree(name))
    with open(os.path.join(work, "os5trint.asm"), "wb") as f:
        f.write(tree("OS5TRINT.SRC"))
    with open(os.path.join(os.environ["PLM80"], "plm80.lib"), "rb") as f:
        lib = f.read()
    with open(os.path.join(work, "plm80.lib"), "wb") as f:
        f.write(lib)
    dri3.isis(work, "OS5TRINT", log, ["asm80 os5trint.asm"])
    built = {}
    for name in PLM_PROGRAMS:
        n = name.lower()
        dri3.isis(work, name, log, [
            f"plm80 {n}.plm optimize",
            f"link {n}.obj,os5trint.obj,plm80.lib to {n}.mod",
            f"locate {n}.mod to {n} code(0100h) stacksize(100)",
            f"objhex {n} to {n}.hex",
        ])
        with open(os.path.join(work, f"{n}.hex"), "rb") as f:
            image, defined = records_from(f.read(), 0x100)
        built[f"{name}.COM"] = (dri3.pad(bytes(image)), defined)
    return built


def mac_sources():
    """{CP/M name: text} for MAC: the plain sources and the relocatable
    modules' two copies (NAME0 at 0000H, NAME1 at 0100H)."""
    sources = {"DUMP.ASM": tree("DUMP.ASM"), "SYSGEN.ASM": tree("SYSGEN.ASM")}
    for name in ASM_MODULES:
        sources[f"{name}.ASM"] = tree(f"{name}.ASM")
    for mover, modules in RELOCATABLE.values():
        sources[f"{mover}.ASM"] = tree(f"{mover}.ASM")
        for name, line in modules:
            data = tree(f"{name}.ASM")
            if data.count(line.encode()) != 1:
                sys.exit(f"dri22.py: {name}.ASM: {line.strip()!r} is not there once")
            moved = line.replace("0000H", "0100H").replace("0000h", "0100h")
            sources[f"{name}0.ASM"] = data
            sources[f"{name}1.ASM"] = data.replace(line.encode(), moved.encode())
    return sources


def assemble(work, log):
    """Runs MAC on every source under CP/M 2.2; {NAME.HEX: data}."""
    sources = mac_sources()
    image = diskimg_gen.blank("FD")
    for name, data in sources.items():
        diskimg_gen.put_file(image, 0, diskimg_gen.fcb_name(name), dri3.pad(data))
    paths = [os.path.join(work, "a.dsk"), os.path.join(work, "b.dsk")]
    with open(os.path.join(DISKS, "cpm22.dsk"), "rb") as f:
        boot = f.read()
    for path, data in zip(paths, (boot, image)):
        with open(path, "wb") as f:
            f.write(data)
    script = ["! ERROR", "! NO SOURCE FILE", "! DISK FULL", "! DIRECTORY FULL",
              "> A>", "< B:", "> B>"]
    # Each source erased once assembled: they do not all fit with the HEX
    # files on the 8" disk.
    for name in sources:
        script += [f"< A:MAC {name[:-4]} $PZ SZ", "> END OF ASSEMBLY", "> B>",
                   f"< ERA {name}", "> B>"]
    script_path = os.path.join(work, "mac.run")
    with open(script_path, "w") as f:
        f.write("\n".join(script) + "\n")
    result = subprocess.run([os.environ["CPMRUN"], script_path] + paths, capture_output=True)
    console = result.stdout.decode("latin-1").replace("\r", "")
    log.write(console)
    if result.returncode != 0:
        sys.exit(f"{console}{result.stderr.decode()}dri22.py: MAC under CP/M 2.2 failed")
    # MAC lists a line with an error with its letter in column 1, then the
    # address (U E412 C30000 JMP NOWHERE).
    errors = [line for line in console.split("\n") if re.match(r"[A-Z][0-9A-F]{4} ", line)]
    if errors:
        sys.exit("\n".join(errors) + "\ndri22.py: MAC reported errors (the letter before each line)")
    with open(paths[1], "rb") as f:
        image = bytearray(f.read())
    found = {diskimg_gen.plain(name): data
             for user, name, data, _ in diskimg_gen.files(image) if user == 0}
    hexes = {}
    for name in sources:
        hex_name = name[:-4] + ".HEX"
        if diskimg_gen.fcb_name(hex_name) not in found:
            sys.exit(f"dri22.py: MAC made no {hex_name}")
        hexes[hex_name] = found[diskimg_gen.fcb_name(hex_name)]
    return hexes


def asm_programs(work, log):
    """{NAME.COM: (data, defined offsets)} for the assembler programs."""
    os.makedirs(work, exist_ok=True)
    hexes = assemble(work, log)
    built = {}
    image, defined = records_from(hexes["DUMP.HEX"], 0x100)
    built["DUMP.COM"] = (zero_pad(bytes(image)), defined)
    image, defined = records_from(hexes["SYSGEN.HEX"], 0x100)
    built["SYSGEN.COM"] = (zero_pad(bytes(image)), defined)
    image, defined = merge([hexes[f"{name}.HEX"] for name in ASM_MODULES], 0x100)
    built["ASM.COM"] = (zero_pad(bytes(image)), defined)
    for program, (mover, modules) in RELOCATABLE.items():
        at0, def0 = merge([hexes[f"{name}0.HEX"] for name, _ in modules], 0)
        at1, _ = merge([hexes[f"{name}1.HEX"] for name, _ in modules], 0x100)
        module = genmod(at0, at1)
        # The page before the module: the length at 0101H, the mover over it.
        page = bytearray(0x100)
        page[1:3] = len(at0).to_bytes(2, "little")
        moved, def_mover = records_from(hexes[f"{mover}.HEX"], 0x100)
        if len(moved) > 0x100:
            sys.exit(f"dri22.py: {mover} is over a page")
        for at in def_mover:
            page[at] = moved[at]
        defined = def_mover | {1, 2} | {0x100 + at for at in def0} \
            | set(range(0x100 + len(at0), 0x100 + len(module)))
        built[f"{program}.COM"] = (zero_pad(bytes(page) + module), defined)
    return built


def picosim(name):
    image = bytearray(open(os.path.join(DISKS, "cpm22.dsk"), "rb").read())
    for user, fname, data, _ in diskimg_gen.files(image):
        if user == 0 and diskimg_gen.plain(fname) == diskimg_gen.fcb_name(name):
            return data
    sys.exit(f"dri22.py: {name} is not on picosim's cpm22.dsk")


def main():
    args = sys.argv[1:]
    compare = args[:1] == ["--compare"]
    if compare:
        args = args[1:]
    if len(args) != 1:
        sys.exit(__doc__)
    out = args[0]
    work = os.path.join(out, "dri22work")
    os.makedirs(out, exist_ok=True)  # the guide's --compare example names a new one
    with open(os.path.join(out, "dri22.log"), "w") as log:
        built = plm_programs(os.path.join(work, "plm"), log)
        built.update(asm_programs(os.path.join(work, "mac"), log))
    differ = []
    for name, (data, defined) in sorted(built.items()):
        with open(os.path.join(out, name.lower()), "wb") as f:
            f.write(data)
        if compare:
            ref = picosim(name)
            bad = [at for at in sorted(defined) if at >= len(ref) or data[at] != ref[at]]
            print(f"{name:12} {len(data):5} bytes, picosim's {len(ref):5}: "
                  f"{len(bad)} defined bytes differ"
                  + (f" (first {bad[0] + 0x100:04X}H)" if bad else ""))
            if bad and name not in EXPECTED_DIFFERENCES:
                differ.append(name)
    if differ:
        sys.exit("dri22.py: not picosim's in the bytes the sources define: " + ", ".join(differ))


if __name__ == "__main__":
    main()
