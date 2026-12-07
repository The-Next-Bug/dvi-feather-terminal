# Digital Research CP/M sources (vendored)

Digital Research's sources for CP/M 2.2 and CP/M 3, from which the build
makes the CP/M parts of the built-in disks (bd y6u). The files are kept
byte for byte as the archives have them (CP/M text: CR LF, ^Z padding;
upper-case names), so `.gitattributes` marks them binary.

- Source: The Unofficial CP/M Web Site, http://www.cpm.z80.de/source.html
  (its HTTPS certificate has lapsed: use http). Fetched 2026-12-06.
- License: CP/M is (c) Digital Research / Caldera. In July 2022 Bryan
  Sparks for DRDOS, Inc., the owner of Digital Research's assets, granted
  "a right to use, distribute, modify, enhance, and otherwise make
  available in a nonexclusive manner CP/M and its derivatives"
  (http://www.cpm.z80.de/license.html), restating Lineo's 2001 grant
  without its limit to the site. A permission statement, not a standard
  open-source license; docs/THIRD-PARTY.md says the same.

| Directory | Archive | SHA-256 of the archive |
|-----------|---------|------------------------|
| `cpm22/` | http://www.cpm.z80.de/download/cpm2-plm.zip | `0c9baa32ce95860caeca2c87e629d19d690190f0551339ed71ccd3685dbed84c` |
| `cpm3/` | http://www.cpm.z80.de/download/cpm3src.zip | `fb393fe1b82d388c036c7620ff8aef23a8eb3a0024a5d74d0b79e85bedf40a46` |

## `cpm22/`: CP/M 2.2 (cpm2-plm.zip, all 56 files)

DRI's original CP/M 2.2 sources, as Caldera released them: the system
(`OS1BOOT.ASM` boot, `OS2CCP.ASM` CCP, `OS3BDOS.ASM` BDOS, `OS4BIOS.ASM`
and `CBIOS.ASM`/`BIOS.ASM`/`DEBLOCK.ASM` sample BIOSes, `CPMOVE.ASM`,
`SYSGEN.ASM`) and tools in 8080 assembler (ASM: `AS0COM`-`AS6MAIN`, DDT:
`DDT0MOV`-`DDT2MON`, `DUMP`, `XSUB0`/`XSUB1`, `ED20PAT`), the PL/M
utilities (`PIP`, `STAT`, `ED`, `SUBMIT`, `LOAD`: `.PLM` with their
`.LIN` listings) and DRI's binaries (`*.COM`). `OS3BDOS1.ASM` is the
BDOS from Caldera's own PLM.ZIP, which differs from `OS3BDOS.ASM` in
one short sequence (`README.TXT`).

## `cpm3/`: CP/M 3 (cpm3src.zip, John Elliott's build tree)

John Elliott's (seasip.info) build of CP/M 3 from DRI's sources, the
"Caldera 1998" release (`MAKEDATE.LIB`: 101198): CPM3FIX.PAT's patches
1-18 applied (not 5 and 9), year-2000 DATE, DIR and SHOW, SETDEF
[US|UK|YMD], and a CCP fix (`README.1ST`). Its `MAKEFILE` and `*.MAK`
files drive the build: RMAC, MAC and LINK run under ZXCC (we run them
under our cpmrun instead), the PL/M utilities under Intel's PL/M-80 tools
in an ISIS emulator, `HEXCOM.C` and `HEXPAT.C` on the host
(`ASSEMBLE.DOC`, `MAKING.DOC`). `RMAC.CPM`, `MAC.CPM` and `LINK.CPM` are
DRI's tools (LINK is picosim's byte for byte; RMAC and MAC differ from
picosim's in a few bytes).

z80pack picosim's CP/M 3 binaries (`lib/z80pack/picosim/disks/cpm3-*.dsk`,
`cpm3gen.dsk`) are this release: they carry its "Copyright 1998, Caldera,
Inc. 101198". DRI's original 1982 release (cpm3-s.zip, cpm3_src.zip on
the same site) differs from them in nearly every file and is not
vendored.

Left out: `ZXCC.EXE` and `BIOS.BIN` (the DOS build of ZXCC and its
BIOS). Not vendored either: cpm2-asm.zip (a commented disassembly),
cpm2000s.zip (the year-2000 sources alone, already in cpm3src.zip).

## Local changes

A change to a file here is marked in the file (`local:`) and listed here
with its bd issue.

- `cpm22/OS3BDOS.ASM`: rubout (DEL) in console line input erases the
  last character, as backspace does (a jump to the backspace code,
  label `backx1`), instead of echoing it; z80pack picosim's change,
  found by comparing (bd y6u.2): with it, the CCP and BDOS assembled at
  64K are picosim's `cpm.bin` byte for byte.
- `cpm22/AS1IO.ASM`, `cpm22/AS2SCAN.ASM`: DRI's ASM 2.0 patch, as their
  ASM.COM has it (the sources are 1.4): the sign-on says VER 2.0, and
  GNCN no longer turns a string's characters to upper case (its `CALL
  TRANS` became a jump to `GNCNS`, at the module's end, which skips it
  while `TOKEN` is `STRNG`). Found by comparing (bd y6u.7); with it,
  ASM.COM is DRI's (and picosim's) byte for byte.
- `cpm22/SYSGEN.ASM` (bd y6u.14): the `ENDIF` DRI's source lacks after
  the translate table's padding (MAC reported a B error at END and
  assembled the rest wrongly); with only that, SYSGEN.COM is z80pack
  picosim's in every byte the source defines (picosim did not change it;
  the zip's `SYSGEN.COM` is another DRI version). Ours: drives A-H
  (`NDISKS`), and `SELSYS` checks after selecting a drive that the BIOS
  knows it and that its format has 26 records a track and 2 reserved
  tracks (an 8" floppy), refusing it otherwise: our hard disk formats
  have no system tracks, so SYSGEN would write over their directory.
- `cpm3/CPMLDR.ASM`: the loader's sign-on starts with one line feed
  instead of 24 (the boot no longer scrolls the screen away); z80pack
  picosim's change, found by comparing (bd y6u.4): with it, `CPMLDR.REL`
  is picosim's byte for byte.
- `cpm3/ERASE.MAK`: links `mcd80a.obj,ERASE.obj,parse.obj` (Elliott's
  had `parse` before `ERASE`): the order the shipped ERASE.COM was
  linked in, found by comparing (bd y6u.6); with it ERASE.COM is
  picosim's byte for byte. An ISIS command file has no comments, so the
  change is only marked here.
- `cpm3/COPYSYS.ASM`: `SKEW equ 1` (DRI's sample has 2): picosim's
  disks keep their system tracks in order; z80pack picosim's change,
  found by comparing (bd y6u.5).
  Ours (bd y6u.16): drives A-H (`NDISKS`); `SYSCHK`, while the system
  tracks are copied, selects the drive through the BDOS (CP/M 3: with
  BDOS errors returned, function 45) and refuses it unless its DPB
  (function 31: the BIOS's DPH is in bank 0) has 26 records a track and
  2 reserved tracks, as SYSGEN's `SELSYS` (bd y6u.14); Return for the
  source selects and checks the current drive (DRI's read whatever drive
  the BIOS had selected last); a bad destination name asks again (DRI's
  jumped to `PUTSYS`, which wrote the system tracks when the name was
  for `CPM3.SYS`'s copy).

## How the build uses these files

- `cpm22/OS2CCP.ASM`, `cpm22/OS3BDOS.ASM`: CPM22's CCP and BDOS,
  assembled by DRI's MAC under CP/M 2.2 on the Z80 machine for 62K
  (`src/machine/cpm/cpm22/build.sh`, bd y6u.2; copies with the origins
  for the memory size). z80pack's z80asm cannot take DRI's syntax (`!`
  between statements, indented labels, long names), so MAC assembles
  every DRI CP/M 2.2 part.
- `cpm3/SCB.ASM`: on the `CPM3GEN` work disk, where `SYSGEN.SUB` assembles
  it with our BIOS (bd y6u.13; picosim's copy differs only in white
  space). `cpm3/RMAC.CPM`, `MAC.CPM`, `LINK.CPM` and `cpm22/MAC.COM`,
  `LINK.COM`, `LIB.COM` (DRI released them only as binaries) go on
  `CPM22` and `CPM32` as they are.
- `cpm3/`: John Elliott's `MAKEFILE` recipes, run by
  `src/machine/cpm/cpm3/dri3.py` with the tree's RMAC, MAC and LINK under
  CP/M 3 on the Z80 machine (bd y6u.11). Each output was compared with
  picosim's when its recipe went in (`dri3.py --compare`, which the build
  does not run, so these sources can be changed): `RESBDOS3.SPR` (`RESBDOS.ASM`) and `BNKBDOS3.SPR`
  (`CPMBDOS2.ASM` + `CONBDOS.ASM` + `BDOS30.ASM`; bd y6u.3), `CCP.COM`
  (`LOADER3.ASM`, `CCP3.ASM`, `CCPDATE.ASM`, put together by SID as
  `CCP.MAK` does) and `CPMLDR.REL` (`CPMLDR.ASM`; bd y6u.4), all
  picosim's byte for byte. LOADER3 and CCP3 list each other's addresses
  as phase errors on purpose; `dri3.py` checks they agree.
- `cpm3/`, the programs in assembler (bd y6u.5): `COPYSYS.COM`,
  `DUMP.COM`, `HEXCOM.COM`, `PATCH.COM` (MAC, then `HEXCOM.C`'s
  conversion done on the host, the last record zero-filled as picosim's
  copies are), `SAVE.COM` (RMAC, LINK `[OP]`, then GENCOM `[NULL]`) and
  `SID.COM` (PRS1ASM and PRS2MON linked `[OS]`, PRS0MOV laid over its
  first page as `HEXPAT.C` does), all picosim's byte for byte (COPYSYS
  without our local changes above, bd y6u.16). Not built:
  `HIST.UTL` and `TRACE.UTL` (`UTL0MOV`-`UTL2TRC.ASM`): DRI made them with
  GENMOD and a hand patch in SID (`UTL0MOV.ASM`'s notes), Elliott's
  MAKEFILE has no recipe, and picosim's copies are not DRI's original
  ones either; they stay picosim's binaries (vendored one by one in
  `lib/z80pack/picosim/files`, bd y6u.13). The RSXes (`DIRLBL`,
  `GETRSX`, `PUTRSX`, `SUBRSX`) wait for the PL/M programs that carry
  them (below).
- `cpm3/`, the PL/M programs (bd y6u.8): DATE, DEVICE, DIR, ED, ERASE,
  GENCOM, GENCPM, GET, HELP, PIP, PUT, RENAME, SET, SETDEF, SHOW, SUBMIT,
  TYPE (and MINHLP, only to make HELP.HLP), each by its `*.MAK`, run on
  the host by `dri3.py` with Ogden's C ports of Intel's PL/M-80 tools
  (`lib/c-ports`) and `plm80.lib` built from `lib/intel80tools`
  (`src/machine/cpm/plm80/build.sh`, bd y6u.6; how the ISIS command
  lines are translated: `dri3.py`'s `isis`), then HEXCOM's conversion,
  the last record filled with ^Z as picosim's are. GET, PUT, SET and
  SUBMIT get their RSXes (GETRSX, PUTRSX, DIRLBL; GETRSX again as
  SUB.RSX) from RMAC, LINK `[OP]` and our GENCOM under CP/M 3, as the
  MAKEFILE does; GET's RSX is assembled with `GETRSX.LIB` saying
  `submit equ true`, as the tree's GETRSX.LIB does (the MAKEFILE writes
  false first, but the shipped GET.COM's RSX is the true one). HELP.HLP
  is MINHLP `[CREATE]` from HELP.DAT. All are picosim's byte for byte but
  HELP.HLP, whose text and index are, while bytes nothing reads (the two
  `$` index entries' numbers, the last record after the text) hold what
  memory held (`dri3.py`'s EXPECTED_DIFFERENCES). GENCPM is built before
  CP/M 3's system is made with it (cpm3/build.sh puts it on the CPM3GEN
  work disk). INITDIR (PL/I; Elliott's tree has no source for it) stays
  picosim's binary (`lib/z80pack/picosim/files`).
- `cpm22/`, the utilities (bd y6u.7), by `src/machine/cpm/cpm22/dri22.py`:
  PIP, LOAD, STAT, SUBMIT and ED (PL/M) compiled by c-ports' plm80c,
  linked with `OS5TRINT.SRC` (DRI's BDOS interface, EQUs) and
  `plm80.lib`, located at 0100H with `STACKSIZE(100)`: how z80pack
  picosim's binaries were linked (the `.COM` files in `cpm22/` were
  linked with a jump-table interface and the default stack instead;
  the compiled code is the same). PIP and LOAD come out picosim's byte
  for byte; STAT, SUBMIT and ED were compiled by DRI with PL/M-80 V3.1,
  plm80c is V4.0, so their code differs in short runs (SUBMIT 3, STAT
  28, ED 57), and test_machine's test_cpm22_tools runs them. ED without
  `ED20PAT.ASM`'s speed-up, as picosim's (the zip's `ED1.COM` has it).
  DUMP, ASM (AS0COM-AS6MAIN, each at its ORG, in one image), DDT
  (DDT0MOV; DDT1ASM + DDT2MON) and XSUB (XSUB0; XSUB1) by MAC under
  picosim's CP/M 2.2, as the CCP and BDOS; DDT's and XSUB's module is
  assembled at 0000H and at 0100H and made relocatable as DRI's GENMOD
  did (a bit per byte after it; `dri22.py`'s `genmod`), its mover over
  the page before it. All four are picosim's in every byte their
  sources define (`dri22.py --compare`, by hand); the rest of DRI's
  files is what memory held when they were saved (intel80tools' patch
  files list it), zeros here. SYSGEN (bd y6u.14) by MAC too, with the
  local changes above. MOVCPM and picosim's own 64K system files are no
  longer on CPM22: our system is made by the build.
