#!/usr/bin/env python3
"""CP/M 3's own parts from John Elliott's build tree (lib/dri-cpm/cpm3, bd
y6u.11): his MAKEFILE's recipes, run with DRI's RMAC, MAC and LINK under
CP/M 3 on the Z80 machine (cpmrun) instead of ZXCC.

Usage: dri3.py [--compare] OUTDIR

CPMRUN names cpmrun (built by build.sh), PLM80 the PL/M-80 toolchain's
directory (src/machine/cpm/plm80/build.sh: c-ports' plm80c, asm80, link,
locate, objhex and plm80.lib; bd y6u.6). The PL/M programs (bd y6u.8)
come first, on the host: every *.MAK of the tree's that PLM_PROGRAMS
names, run line by line with those tools (isis()), the HEX made a COM
file as HEXCOM does. Each cpmrun step then boots picosim's
cpm3-1.dsk on A: with a blank 8" work disk on B: holding the step's
sources and the tools disk on C: (RMAC, MAC and LINK from the tree), runs
the step's commands on B: and takes its outputs off the disk into OUTDIR
(lower-case names). An assembler's error line (its letter in column 1,
then the address), LINK's undefined symbols or a missing file fail the
build. The console log of every step goes to OUTDIR/dri3.log.

--compare (not part of the build: a tool for bringing up a recipe, such
as the PL/M programs') also fails if an output in REFERENCE is not
z80pack picosim's file byte for byte (picosim's CP/M 3 is this release),
unless EXPECTED_DIFFERENCES says why. Every output built so far was
picosim's when its recipe went in (bd y6u.3-5); the sources may change
since (lib/dri-cpm/UPSTREAM.md's local changes), and then --compare
lists them.
"""

import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "src", "disks"))
sys.path.insert(0, os.path.join(ROOT, "src", "machine", "cpm"))
import diskimg_gen  # noqa: E402
import hex2bin  # noqa: E402

TREE = os.path.join(ROOT, "lib", "dri-cpm", "cpm3")
DISKS = os.path.join(ROOT, "lib", "z80pack", "picosim", "disks")

# The tools, from the tree: DRI's, as Elliott's build ran them.
TOOLS = {"RMAC.COM": "RMAC.CPM", "MAC.COM": "MAC.CPM", "LINK.COM": "LINK.CPM"}

# Where picosim keeps each output (its disk), for --compare.
REFERENCE = {
    "DATE.COM": "cpm3-1.dsk",
    "DEVICE.COM": "cpm3-1.dsk",
    "DIR.COM": "cpm3-1.dsk",
    "ED.COM": "cpm3-1.dsk",
    "ERASE.COM": "cpm3-1.dsk",
    "GENCOM.COM": "cpm3-1.dsk",
    "GENCPM.COM": "cpm3-2.dsk",
    "GET.COM": "cpm3-1.dsk",
    "HELP.COM": "cpm3-1.dsk",
    "HELP.HLP": "cpm3-1.dsk",
    "PIP.COM": "cpm3-1.dsk",
    "PUT.COM": "cpm3-1.dsk",
    "RENAME.COM": "cpm3-1.dsk",
    "SET.COM": "cpm3-1.dsk",
    "SETDEF.COM": "cpm3-1.dsk",
    "SHOW.COM": "cpm3-1.dsk",
    "SUBMIT.COM": "cpm3-1.dsk",
    "TYPE.COM": "cpm3-1.dsk",
    "RESBDOS3.SPR": "cpm3gen.dsk",
    "BNKBDOS3.SPR": "cpm3gen.dsk",
    "CCP.COM": "cpm3-1.dsk",
    "CPMLDR.REL": "cpm3gen.dsk",
    "COPYSYS.COM": "cpm3-2.dsk",
    "DUMP.COM": "cpm3-1.dsk",
    "HEXCOM.COM": "cpm3-1.dsk",
    "PATCH.COM": "cpm3-2.dsk",
    "SAVE.COM": "cpm3-1.dsk",
    "SID.COM": "cpm3-1.dsk",
}

# Outputs --compare lets differ from picosim's, with the reason.
EXPECTED_DIFFERENCES = {
    "COPYSYS.COM": "our local changes (drives A-H, the system track check, the default "
                   "source drive selected, a bad name asked again; bd y6u.16); without "
                   "them picosim's byte for byte",
    "HELP.HLP": "MINHLP writes what memory held into bytes nothing reads: the record "
                "and offset words of the index's two $ (end) entries and the last "
                "record after the text (Elliott ran it under ZXCC; text and index the same)",
}


def concat(*names):
    """Sources joined as DOS's COPY A+B+C joins text: each up to its ^Z,
    one ^Z at the end (an assembler stops at the first)."""
    data = b""
    for name in names:
        with open(os.path.join(TREE, name), "rb") as f:
            data += f.read().split(b"\x1a")[0]
    return data + b"\x1a"


def tree(name, top=TREE):
    """A file of DRI's sources (dri22.py passes the CP/M 2.2 tree)."""
    with open(os.path.join(top, name), "rb") as f:
        return f.read()


def plm_work(work, top=TREE):
    """work set up for the PL/M toolchain: every file of the tree, named in
    lower case, and plm80.lib (from PLM80, plm80/build.sh's output)."""
    os.makedirs(work, exist_ok=True)
    for name in os.listdir(top):
        with open(os.path.join(work, name.lower()), "wb") as f:
            f.write(tree(name, top))
    with open(os.path.join(work, "plm80.lib"), "wb") as f:
        f.write(tree("plm80.lib", os.environ["PLM80"]))


def hexcom(data):
    """Elliott's HEXCOM.C (DRI's HEXCOM): a HEX file's bytes as a COM file,
    from its first record's address to its last byte, gaps zeroed."""
    out, start = bytearray(), None
    for address, record in hex2bin.records(data):
        if start is None:
            start = address
        if address < start + len(out):
            sys.exit(f"dri3.py: HEX records out of order at {address:04X}H")
        out += bytes(address - start - len(out)) + record
    return bytes(out)


def hexpat(base, data):
    """Elliott's HEXPAT.C: the file base (as loaded at 0100H) with a HEX
    file's bytes laid over it, extended with zeros if they go past it."""
    out = bytearray(base)
    for address, record in hex2bin.records(data):
        at = address - 0x100
        if at < 0:
            sys.exit(f"dri3.py: HEX record below 0100H at {address:04X}H")
        out += bytes(max(0, at + len(record) - len(out)))
        out[at:at + len(record)] = record
    return bytes(out)


def ccp_phase(errors):
    """LOADER3.ASM and CCP3.ASM list each other's addresses as phase
    errors on purpose (equ1-equ11 and EQU1-EQU11, EQU12 the CCP's end):
    they must agree. Returns the other errors."""
    loader, ccp, rest = {}, {}, []
    for line in errors:
        m = re.match(r"P([0-9A-F]{4}) =\s+(equ|EQU)(\d+)\s", line)
        if m:
            (loader if m.group(2) == "equ" else ccp)[int(m.group(3))] = m.group(1)
        elif re.match(r"P040A =\s+ccporg\s", line) or re.match(r"P0369 =\s+patch\s", line):
            pass  # the loader's own two: ccporg is equ11's, patch CCPDATE's
        else:
            rest.append(line)
    if sorted(loader) != list(range(1, 11)) or sorted(ccp) != list(range(1, 13)):
        sys.exit("dri3.py: LOADER3/CCP3: the phase check's equates are not all there")
    if any(loader[n] != ccp[n] for n in loader) or ccp[11] != "040A" or ccp[12] != "0D80":
        sys.exit(f"dri3.py: LOADER3 and CCP3 disagree on addresses: {loader} {ccp}")
    return rest


# The PL/M programs (bd y6u.8): each built by its .MAK (Elliott's ISIS
# command files), after the objects every one links (MCD80A, MCD80F:
# the start-up for programs at 0100H; PARSE: the file name parser).
# MINHLP is HELP cut down to make HELP.HLP (a step below). GET, PUT, SET
# and SUBMIT get their RSXes from GENCOM in the steps below.
PLM_OBJECTS = ["MCD80A", "MCD80F", "PARSE"]
PLM_PROGRAMS = ["DATE", "DEVICE", "DIR", "ED", "ERASE", "GENCOM", "GENCPM", "GET", "HELP",
                "MINHLP", "PIP", "PUT", "RENAME", "SET", "SETDEF", "SHOW", "SUBMIT", "TYPE"]


def isis(work, mak, log, lines=None):
    """Runs one of the tree's ISIS command files (NAME.MAK; or the command
    lines given, named mak in messages) in work, which holds the sources
    under lower-case names, with c-ports' tools in PLM80. Elliott ran them under an ISIS emulator with Intel's tools, :F1:
    to :F3: their directories; here: :Fn: dropped, names lower-cased (ISIS
    knew no case), PLM80 is plm80c, asm80 takes ISISNAME (Intel's ASM80
    told names apart by 6 characters: PUTF.ASM uses ccpflg for ccpflg1),
    locate gets its TO (c-ports' locate crashes making the default name).
    An error fails the build."""
    tools = os.environ["PLM80"]
    if lines is None:
        with open(os.path.join(TREE, mak), "rb") as f:
            lines = f.read().split(b"\x1a")[0].decode("ascii").replace("\r", "").split("\n")
    for line in lines:
        words = re.sub(r":[Ff]\d:", "", line).lower().split()
        if not words or words == ["exit"]:
            continue
        tool, args = words[0], words[1:]
        if tool == "plm80":
            tool = "plm80c"
        elif tool == "asm80":
            args.append("isisname")
        elif tool == "locate" and "to" not in args:
            args[1:1] = ["to", args[0].rsplit(".", 1)[0]]
        if tool not in ("plm80c", "asm80", "link", "locate", "objhex"):
            sys.exit(f"dri3.py: {mak}: unknown tool in {line!r}")
        result = subprocess.run([os.path.join(tools, tool)] + args, cwd=work,
                                capture_output=True, text=True)
        out = result.stdout + result.stderr
        log.write(f"{mak}: {tool} {' '.join(args)}\n{out}")
        listing = os.path.join(work, args[0].rsplit(".", 1)[0] + ".lst")
        if tool in ("plm80c", "asm80") and os.path.exists(listing):
            with open(listing, errors="replace") as f:
                text = f.read()
        else:
            text = out
        failed = (result.returncode != 0
                  or re.search(r"\b[1-9]\d* (PROGRAM )?ERRORS?\b", text)
                  or re.search(r"UNRESOLVED|OVERLAP|open error|fatal", out, re.I))
        if failed:
            sys.exit(f"{out}dri3.py: {mak}: {line.strip()} failed")


def plm_programs(work, log):
    """The PL/M programs as COM files ({NAME.COM: data}), from the tree."""
    plm_work(work)
    for name in PLM_OBJECTS + PLM_PROGRAMS:
        isis(work, f"{name}.MAK", log)
    built = {}
    for name in PLM_PROGRAMS:
        with open(os.path.join(work, f"{name.lower()}.hex"), "rb") as f:
            built[f"{name}.COM"] = pad(hexcom(f.read()))
    return built


class Built:
    """A step's source that an earlier output is (by its CP/M name)."""
    def __init__(self, name):
        self.name = name


def step(sources, commands, take, make=None, check=None):
    """A step: sources on B: ({CP/M name: bytes}), commands run on B:,
    the files it takes off B:, optionally make (given {name: data} of
    those, returns the outputs; else they are the outputs) and check
    (given the assembler's error lines, returns the real ones). Commands
    name the tools on C: (and, on A:, picosim's SID until it is built
    here); a source given as Built(name) is an earlier output; a tuple of cpmrun lines in a command's place talks
    to a program's own prompts."""
    return {"sources": sources, "commands": commands, "take": take, "make": make,
            "check": check}


def with_date(*names):
    return {name: tree(name) for name in names + ("MAKEDATE.LIB",)}


def mac_com(name):
    """A COM file from one MAC source, as Elliott's MAKEFILE: MAC, then
    HEXCOM (on the host), its last record filled with zeros (as picosim's
    copies of his DOS files are)."""
    def make(got):
        data = hexcom(got[f"{name}.HEX"])
        return {f"{name}.COM": data.ljust(-(-len(data) // diskimg_gen.SECTOR)
                                          * diskimg_gen.SECTOR, b"\0")}
    return step(with_date(f"{name}.ASM"), [f"C:MAC {name} $PZ SZ"], [f"{name}.HEX"], make)


def rsx_com(program, source, rsx, lib=None):
    """A PL/M program (built) with an RSX (source.ASM, RMAC and LINK
    [OP] as rsx.RSX) attached by GENCOM."""
    sources = {**with_date(f"{source}.ASM"), f"{program}.COM": Built(f"{program}.COM"),
               "GENCOM.COM": Built("GENCOM.COM")}
    if lib is not None:
        sources["GETRSX.LIB"] = lib
    return step(sources, [f"C:RMAC {source} $PZ SZ", f"C:LINK {rsx}.RSX={source}[OP]",
                          f"GENCOM {program}.COM {rsx}.RSX"], [f"{program}.COM"])


STEPS = [
    # RESBDOS3.SPR: the resident BDOS (common memory).
    step(with_date("RESBDOS.ASM"),
         ["C:RMAC RESBDOS $PZ SZ", "C:LINK RESBDOS3=RESBDOS[OS]"],
         ["RESBDOS3.SPR"]),
    # BNKBDOS3.SPR: the banked BDOS, CPMBDOS2 (BANKED on) + CONBDOS + BDOS30.
    step({"CPMBDOS.ASM": concat("CPMBDOS2.ASM", "CONBDOS.ASM", "BDOS30.ASM"),
          "MAKEDATE.LIB": tree("MAKEDATE.LIB")},
         ["C:RMAC CPMBDOS $PZ SZ", "C:LINK BNKBDOS3=CPMBDOS[OS]"],
         ["BNKBDOS3.SPR"]),
    # CCP.COM: LOADER3.PRL (the loader RSX at 0100H) with CCP3 from 040AH
    # and the build date (CCPDATE, at 0368H in the loader's patch area)
    # laid over it by SID, as CCP.MAK: the PRL's code moved down over its
    # header page, the rest to 1000H zeroed, both HEX files read, 0100H-
    # 0D80H written. LOADER3.ASM's and CCP3.ASM's equates of each other's
    # addresses must match (DRI's notes: phase errors show a mismatch).
    step(with_date("LOADER3.ASM", "CCP3.ASM", "CCPDATE.ASM"),
         ["C:RMAC LOADER3 $PZ SZ", "C:LINK LOADER3[OP]", "C:MAC CCP3 $PZ SZ",
          "C:MAC CCPDATE $PZ SZ",
          ("< A:SID LOADER3.PRL", "> #", "< M200,500,100", "> #", "< F400,1000,0", "> #",
           "< ECCP3.HEX", "> #", "< ECCPDATE.HEX", "> #", "< WCCP.COM,100,D80", "> #",
           "< G0", "> B>")],
         ["CCP.COM"], check=ccp_phase),
    # CPMLDR.REL: the loader's BDOS, linked with a loader BIOS by CPMLDR.SUB.
    step(with_date("CPMLDR.ASM"), ["C:RMAC CPMLDR $PZ SZ"], ["CPMLDR.REL"]),
    # Utilities in MAC assembler (bd y6u.5).
    mac_com("COPYSYS"),
    mac_com("DUMP"),
    mac_com("HEXCOM"),
    mac_com("PATCH"),
    # SAVE.COM: an RSX (SAVE.RSX, a PRL) on an empty program, by GENCOM.
    step({**with_date("SAVE.ASM"), "GENCOM.COM": Built("GENCOM.COM")},
         ["C:RMAC SAVE $PZ SZ", "C:LINK SAVE.RSX=SAVE[OP]", "GENCOM SAVE [NULL]"],
         ["SAVE.COM"]),
    # GET, PUT, SET and SUBMIT: the PL/M program with its RSX attached by
    # GENCOM, as Elliott's MAKEFILE (RMAC, LINK [OP], GENCOM PROG.COM
    # NAME.RSX). GETRSX.ASM is GET's RSX and SUBMIT's: GETRSX.LIB says
    # which (the MAKEFILE writes it before each).
    rsx_com("GET", "GETRSX", "GET", lib=b"submit equ true ;true if submit RSX \r\n"),
    rsx_com("PUT", "PUTRSX", "PUT"),
    rsx_com("SET", "DIRLBL", "DIRLBL"),
    rsx_com("SUBMIT", "GETRSX", "SUB", lib=b"submit equ true ;true if submit RSX \r\n"),
    # HELP.HLP: HELP.DAT indexed by MINHLP [CREATE] (Elliott's MAKEFILE;
    # MINHLP is HELP with only [CREATE] and [EXTRACT]).
    step({"HELP.DAT": tree("HELP.DAT"), "MINHLP.COM": Built("MINHLP.COM")},
         ["MINHLP [CREATE]"], ["HELP.HLP"]),
    # SID.COM: the debugger, PRS1ASM and PRS2MON linked as SID.SPR, its
    # first page the mover PRS0MOV (MAC) laid over it (Elliott's HEXPAT).
    step(with_date("PRS0MOV.ASM", "PRS1ASM.ASM", "PRS2MON.ASM"),
         ["C:RMAC PRS1ASM $PZ SZ", "C:RMAC PRS2MON $PZ SZ", "C:LINK SID.SPR=PRS1ASM,PRS2MON[OS]",
          "C:MAC PRS0MOV $PZ SZ"],
         ["SID.SPR", "PRS0MOV.HEX"],
         lambda got: {"SID.COM": hexpat(got["SID.SPR"], got["PRS0MOV.HEX"])}),
]

FAILS = ["UNDEFINED SYMBOL", "NO FILE", "NO SOURCE FILE", "DISK FULL", "DIRECTORY FULL",
         "CANNOT CLOSE", "ERROR"]


def blank():
    return diskimg_gen.blank("FD")


def tools_disk():
    image = blank()
    for cpm_name, tree_name in TOOLS.items():
        diskimg_gen.put_file(image, 0, diskimg_gen.fcb_name(cpm_name), pad(tree(tree_name)))
    return image


def pad(data):
    records = -(-len(data) // diskimg_gen.SECTOR)
    return data.ljust(records * diskimg_gen.SECTOR, b"\x1a")


def run_step(work, number, step, tools, log, built):
    sources, commands, check = step["sources"], step["commands"], step["check"]
    image = blank()
    for name, data in sources.items():
        if isinstance(data, Built):
            data = built[data.name]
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
        if isinstance(command, str):
            script += [f"< {command}", "> B>"]
        else:  # cpmrun lines as they are (a program's own prompts)
            script += list(command)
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
    if check:
        errors = check(errors)
    if errors:
        sys.exit("\n".join(errors) + f"\ndri3.py: step {number}: assembler errors (the letter "
                 "before each line)")
    with open(paths[1], "rb") as f:
        image = bytearray(f.read())
    found = {diskimg_gen.plain(name): data
             for user, name, data, _ in diskimg_gen.files(image) if user == 0}
    taken = {}
    for name in step["take"]:
        if diskimg_gen.fcb_name(name) not in found:
            sys.exit(f"dri3.py: step {number} made no {name}")
        taken[name] = found[diskimg_gen.fcb_name(name)]
    return step["make"](taken) if step["make"] else taken


def reference(name):
    image = bytearray(open(os.path.join(DISKS, REFERENCE[name]), "rb").read())
    for user, fname, data, _ in diskimg_gen.files(image):
        if user == 0 and diskimg_gen.plain(fname) == diskimg_gen.fcb_name(name):
            return data
    sys.exit(f"dri3.py: {name} is not on picosim's {REFERENCE[name]}")


def main():
    args = sys.argv[1:]
    compare = args[:1] == ["--compare"]
    if compare:
        args = args[1:]
    if len(args) != 1:
        sys.exit(__doc__)
    out = args[0]
    work = os.path.join(out, "dri3work")
    os.makedirs(work, exist_ok=True)
    tools = tools_disk()
    differ = []
    built = {}

    def output(name, data):
        built[name] = data
        with open(os.path.join(out, name.lower()), "wb") as f:
            f.write(data)

    with open(os.path.join(out, "dri3.log"), "w") as log:
        for name, data in plm_programs(os.path.join(work, "plm"), log).items():
            output(name, data)
        for number, step in enumerate(STEPS, 1):
            for name, data in run_step(work, number, step, tools, log, built).items():
                output(name, data)
    if compare:
        differ = [name for name in sorted(built) if name in REFERENCE
                  and built[name] != reference(name) and name not in EXPECTED_DIFFERENCES]
    if differ:
        sys.exit("dri3.py: not picosim's (z80pack's CP/M 3) byte for byte: " + ", ".join(differ)
                 + f"\n(built in {out}; EXPECTED_DIFFERENCES lists the known ones)")


if __name__ == "__main__":
    main()
