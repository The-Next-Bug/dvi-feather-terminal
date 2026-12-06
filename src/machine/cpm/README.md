# CP/M 2.2 system for the Z80 machine

The built-in `CPM22` disk is z80pack's picosim `cpm22.dsk` with its system
tracks replaced by a 62K CP/M 2.2 with eight drives (A-H), each of which can
hold an 8" floppy, a 4 MB or an 8 MB hard disk image (`src/disks/drives.h`).
`src/disks/diskimg.cmake` builds it on every build:

1. `build.sh` compiles z80pack's `z80asm` (`lib/z80pack/z80asm`) with the
   host C compiler and assembles `boot.asm` (the boot loader, track 0
   sector 1) and `bios.asm` (the BIOS), checking that the BIOS's code and
   tables fit the 7 sectors left on the two system tracks and that its data
   area (8 x 255-byte allocation vectors, 8 x 16-byte check vectors) ends
   below the boot ROM page at FF00H.
2. `cpm22/build.sh` assembles the CCP and BDOS from Digital Research's
   sources (`lib/dri-cpm/cpm22`: `OS2CCP.ASM`, `OS3BDOS.ASM`; bd y6u.2)
   for 62K with DRI's MAC, run under picosim's CP/M 2.2 on the Z80 machine
   (`cpm3/cpmrun.c`, below): copies of the sources get the CCP's and
   BDOS's origins for the memory size (DRI's are 0000H and 0800H, which
   MOVCPM relocated), MAC's HEX files become `ccpbdos.bin` (`hex2bin.py`).
   `src/disks/diskimg_gen.py --system` writes loader, CCP, BDOS and BIOS
   to the system tracks before compressing the image. The BDOS carries
   picosim's one change, marked in the source: rubout (DEL) erases the
   last character, as backspace does, instead of echoing it. At 64K the
   build is picosim's `cpm.bin` byte for byte, and at 62K the system the
   relocation bitmap made from it before.
3. `build.sh` also assembles `worms.asm`, `xls.asm`, `xpip.asm` and
   `xera.asm` (Z80 mnemonics; the last three include `xfer.inc`, the port 10 constants and a
   command-tail parser for `SD:`/`USB:` specs, so z80asm runs from this
   folder) into `.com` files, and `diskimg_gen.py --file CPM22 WORMS.COM`
   (and XLS, XPIP, XERA) writes them into the image's CP/M directory (user 0; the
   build fails if the name is taken or the disk is full). Programs of our
   own go on the disk the same way. `--delete CPM22 XDIR.COM` takes
   z80pack's XDIR off first (it only works on drives A and B).
   `termtest.asm` (the terminal types, page by page) and `altscr.asm`
   (the alternate screen) go onto the `Z80TESTS` disk the same way
   (`--file Z80TESTS TERMTEST.COM`, `ALTSCR.COM`).
4. `aytest.asm`, `ayplay.asm` and `aytrack.asm` (the AY-3-8910 on ports
   D8h/D0h: a test menu, a PSG player, a tracker writing `.AYT` songs and
   exporting PSG) go onto `CPM22` and `CPM32` (AYTEST on `CPM31` too), with AYPLAY's tunes: `tunes/psg_gen.py` renders our arrangements
   of public-domain melodies (note lists, a volume envelope per frame)
   into `KOROBEIN.PSG`, `JACQUES.PSG` and `ODE.PSG`. Both programs print
   through BDOS 6, as they read keys: CP/M 2.2's console output (BDOS 2)
   takes a key typed meanwhile into a buffer BDOS 6 never sees.
5. `f83/` holds F83's block files as text: `viewdrv.fth` (loaded into
   `F83.COM`) and `ay.fth` (`AY.BLK`, the AY words). `f83/build.sh` turns
   them into 1 KB screens of 16 x 64 characters: a screen has no line
   ends, so a code line must stay within 63 columns (a 64th runs into the
   next line's first word); a `===` line starts the shadow screens, which
   F83 finds at the screen's number + half the file.

The memory size, 62K, is `CPM22_MSIZE` in `src/disks/diskimg.cmake`
(passed to `cpm22/build.sh`) and `MSIZE` in `boot.asm` and `bios.asm`:
all three must agree.

The BIOS asks the machine's port 8 for the format of the image on a drive
when CP/M selects it (`machine.h`) and fills in that drive's disk parameter
header: the skew table and the floppy parameters, or no skew and one of the
hard disk ones. CP/M only selects a drive again after a warm boot, so after
changing a disk type `^C` at the prompt.

| Format | Tracks x sectors | Block | Directory | Capacity | Reserved tracks |
|---|---|---|---|---|---|
| 8" floppy | 77 x 26 (skew 6) | 1 KB | 64 | 241 KB | 2 (the system) |
| 4 MB hard disk (z80pack's) | 255 x 128 | 2 KB | 1024 | 4080 KB | 0 |
| 8 MB hard disk | 256 x 255 | 4 KB | 1024 | 8160 KB | 0 |

cpmtools definitions for them are in `docs/cpmtools-diskdefs`.

The MP/M II images z80pack ships keep their own XIOS: four floppy drives,
A-D, which never asks port 8, so the machine refuses it hard-disk images
(`machine.h`); the built-in `MPM1` has ours (below). On `CPM22` itself, `BIOS.ASM`, `MOVCPM.COM` and
`SYSGEN64.SUB` are still picosim's 64K four-drive system: running them would
replace this one.

## CP/M 3 (`cpm3/`)

picosim's banked CP/M 3 disks are built in as `CPM31` (boot disk), `CPM32`
(picosim's second floppy's files on an 8 MB disk, `diskimg_gen.py --convert`,
with WORMS, XLS, XPIP, XERA, MEM, HWINFO, AYTEST, AYPLAY and its tunes,
AYTRACK added by `--file CPM32`; HWINFO and AYTEST also on `CPM31`) and
`CPM3GEN` (bd f8w). `CPM31` gets our `PROFILE.SUB` (`cpm3/profile.sub`:
VT100DYN only, its help text patched away by `cpm3/build.sh`) and
`README.TXT` (`cpm3/readme.txt`): our BIOS sets SETDEF's defaults (search
default, A:, B:; COM before SUB; temporary files on B:; bd f8w.9).
`CPM31`'s `CPM3.SYS` is ours, made at build time:

- `cpm3/bnkbios3.asm`: picosim's banked BIOS (8080, RMAC) with eight drives,
  A-H, of any of the formats above. SELDSK asks port 8 when the BDOS logs a
  drive in and puts that format's DPB (common memory: BDOS function 31
  hands programs its address) and skew in the drive's DPH (banked). GENCPM
  sizes the vectors from `DPBMAX`, the DPB every DPH starts with: the most
  blocks and checksums of any format. READ and WRITE ask port 8 again and
  return 0FFH, media changed, when the drive's format or mount count
  differs from its log-in's, so the BDOS logs it in again. Hard disks have
  no checksums but are not marked permanent (8000H), whose media changes
  the BDOS ignores. No hashing, as in picosim's. Character devices TTY1,
  TTY2 and LPT (the printer on ports 5/6, LST: at boot; bd wt6.2). The
  common part (CSEG) must stay within 0300H or the TPA loses a page: 02F5H
  with LPT, room made by one CCP.COM error message for open and read.
- `cpm3/gencpm.dat`: picosim's, with 16 directory buffers for E-H too and
  bank 0's segment cut to 0000H-76FFH (the BIOS's vectors and buffers grew
  into the rest). The TPA is 61K, a page more than picosim's.
- `cpm3/build.sh` (from `src/disks/diskimg.cmake`): builds `cpm3/cpmrun.c`, a
  host program that runs `src/machine/machine.c` on plain 8" images with a script
  at the console, and runs `cpm3/sysgen.run`: picosim's `SYSGEN.SUB` steps
  (`RMAC`, `LINK`, `GENCPM AUTO`) with `CPM31` on A:, a copy of `CPM3GEN`
  holding our sources on B: and `CPM32` (RMAC, LINK) on C:. RMAC's error
  lines, LINK's undefined symbols, any GENCPM error or a TPA under 61K fail
  the build. The work disk becomes the built-in `CPM3GEN`, so its RELs,
  SPRs and `CPM3.SYS` are the shipped ones. Run unchanged on picosim's
  BIOS, this makes picosim's `CPM3.SYS` byte for byte.
- `cpm3/dri3.py` (run by `cpm3/build.sh` first; bd y6u.11): CP/M 3's own
  parts from DRI's sources, John Elliott's build tree (`lib/dri-cpm/cpm3`,
  the 1998 release picosim's binaries are): his `MAKEFILE`'s recipes as a
  list of steps, each a cpmrun session with `CPM31` on A:, a blank work
  disk with the step's sources on B: and the tree's RMAC, MAC and LINK on
  C: (8" disks: a step carries only what it needs; sources joined as
  DOS's COPY joins text, up to each ^Z). Assembler error lines, LINK's
  undefined symbols or a missing output fail the build. The sources can
  be changed: nothing holds the outputs to picosim's binaries. Each was
  picosim's byte for byte when its recipe went in; `dri3.py --compare`
  (by hand, not part of the build; for bringing up new recipes such as
  the PL/M programs') still checks that against `REFERENCE`, except
  `EXPECTED_DIFFERENCES`. Built: `RESBDOS3.SPR` and
  `BNKBDOS3.SPR` (bd y6u.3), which replace picosim's on the work disk
  before GENCPM, `CPMLDR.REL` (on `CPM3GEN` too) and `CCP.COM` (on
  `CPM31`; SID, picosim's on A:, lays CCP3 and the build date over
  LOADER3.PRL as `CCP.MAK` does; bd y6u.4), and the programs in
  assembler (bd y6u.5): `DUMP`, `HEXCOM`, `SAVE` (an RSX that picosim's
  GENCOM puts on an empty program) and `SID` on `CPM31`, `COPYSYS` and
  `PATCH` on `CPM32`, all with the system attribute as picosim's
  (`diskimg_gen.py --file NAME[SYS]`). picosim's three changes to DRI's
  sources (CP/M 2.2's rubout, CPMLDR's sign-on, COPYSYS's skew) are
  marked local changes in `lib/dri-cpm` (its `UPSTREAM.md`, which also
  says what stays a binary and why).

`diskimg_gen.py --edit IMAGE` changes a raw image in place (`--delete`,
`--file`, `--extract`), for the work disks.

## MP/M II (`mpm/`)

picosim's MP/M II disks are built in as `MPM1` (boot disk) and `MPM2`
(picosim's work disk, converted to an 8 MB disk with our tools added; bd
l1j). Both are made by `mpm/build.sh`:

- `mpm/bnkxios.mac`: picosim's banked XIOS (Z80, M80) with eight drives,
  A-H, of any of the formats above. The banked part (before COMMONBASE,
  bank 0 only, the banked BDOS's) has SELDSK, which asks port 8 at a log-in
  (E bit 0 clear, as MP/M's BDOS passes it) and puts that format's DPB and
  skew in the drive's DPH, the DPHs and the allocation and checksum vectors
  (as large as any format needs). The common part (from COMMONBASE, above
  C000H) has what runs with a user's bank selected: the console, memory
  and clock entries, the interrupt handler, the disk I/O itself (the
  controller reads the command block and moves the data in the user's
  bank), the command block, the directory buffer and the DPBs (BDOS
  function 31). MP/M II's BDOS has no media change return and logs a drive
  in again only on a reset (`DSKRESET`), so READ and WRITE fail while port
  8's format or mount count differs from the log-in's. Console 1's output
  status tests bit 7, as console 0's (picosim's tested bit 1, never set).
- `mpm/build.sh` (from `src/disks/diskimg.cmake`, with `cpm3/`'s cpmrun):
  boots picosim's `mpm-1.dsk` (CP/M 2.2) with a copy of `mpm-2.dsk`
  holding our XIOS on B: and types picosim's `SYSGEN.SUB` steps (M80, LINK
  `[OS]`) and GENSYS's answers (`gensys.run`, written by the script): top
  page FE (FF00H is not free), two consoles, no dayfile, every RSP
  (HWCLOCK sets the time of day from ports 65/66), and the memory segments
  for BANKS: 7 on PSRAM_BANKS builds (banks 1-7: MP/M II has eight
  segments, the system's counted), MACHINE_BANKS on the others plus bank 0
  below the system (GENSYS trims it). M80's fatal errors, LINK's
  undefined symbols, GENSYS's entry errors or an XIOS common part below
  C000H fail the build. `MPM1` is `mpm-1.dsk` with this `MPM.SYS` and,
  on the system tracks as picosim's `putsys.c` writes them, picosim's
  `boot.asm` and `mpmldr.bin` (MPMLDR with its LDRBIOS), so it boots MP/M
  without CP/M 2.2. The work disk (with `SYSTEM.DAT`, so `SYSGEN.SUB`'s
  `GENSYS $$A` makes the same system on the machine) becomes `MPM2`. The
  host tests build both layouts (`mpm/` for 2 banks, `mpm7/`).
