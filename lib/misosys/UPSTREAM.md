# LDOS 5.3.1, LS-DOS 6.3.1 and games (vendored)

The TRS-80's systems from Misosys: LDOS for the Model III, LS-DOS for the
Model 4. They are the built-in disks LDOS and LSDOS of `apps/trs80` (bd
k3o.14), converted to DMK by `tools/trs80disk.py` when it is built
(`src/trs80/CMakeLists.txt`). They need the machine's ROM (`lib/trs80-roms`,
for the tests; the program loads it from the card).

- Source: Tim Mann's TRS-80 pages, http://www.tim-mann.org/misosys.html
  - `ldos-531.dsk`: `ld3-531.dsk` from `ld3-531.zip` (MD5
    `f324060157e3e630a6064666e85450cf`), as it is
  - `lsdos-631.dsk`: `ld4-631.dsk` (MD5 `6c3af4041c773198c5bafeb3d67f2b84`)
    from `ld4-631.zip` (MD5 `f2678aa45b76d935a34a0cd2b108925d`), as it is
    (MODELA/III back on it since 2026-12-15); the build turns drives 2 and 3 on
    in its copy, two bytes (`LSDOS_DRIVES` in `src/trs80/CMakeLists.txt`)
  - `dates-ldos.fix`, `dates-lsdos.fix`: Matthew Reed's patches for dates to
    2079 (05/24/2011, LS-DOS's updated 07/29/2013), from
    https://www.trs-80.com/main-zaps-and-patches.htm#dos, taken 2026-12-30; the
    build puts them on its copies (`trs80disk.py convert --fix`). No license
    is stated
  - `clock-ldos.fix`, `clock-lsdos.fix`: ours (bd 9cf.4), after those: the
    start-up reads ports B8h to BBh where it looked whether to ask for the date
    and time, and the machine here answers with the board's clock. Anywhere
    else such a disk finds FFh there: it starts without a date
  - the build also gives both an `AUTO` command that loads their RS-232 driver
    (bd k3o.30, `trs80disk.py convert --auto`)
  - `cornsoft.zip`: `Cornsoft.zip` (MD5 `427ae5c8f3a332a2b0953ce4cfb54763`),
    Cornsoft's games (Frogger, Scarfman, Bounce, Painter, Castle), as it is
  - `lance.zip`: `Lance.zip` (MD5 `9cc473826760e18f9ef9608d66d8a551`), Leo
    Christopherson's and Lance Micklus's games, as it is
  - `ultrek.bas` (MD5 `1084965abc82e3854558c5421cd113b4`) and
    `ultratrek.txt` (`doc/ultratrek.txt`, MD5
    `876793f3a874d59d5a08622dd2e0dd39`): Galactic Software's Ultra-Trek and
    its manual, as they are
- Vendored: 2026-12-14; the games 2026-12-15
- License: Roy Soltoff and William Schroeder each "grant free permission to
  everyone to download and use this software and documentation and to
  redistribute it to others, provided this notice is retained". `NOTICE.txt`
  has both ZIP files' statements in full. It goes with the disks: the
  program writes it beside them on the card (`/TRS80/MISOSYS.TXT`), and the
  release ZIP has it in `licenses/`.

**The games** are the built-in disk GAMES, an LDOS 5.3.1 data disk of 80
tracks and two sides that `tools/trs80disk.py ldos` makes of them when it is
built (`src/trs80/CMakeLists.txt`): every file of both ZIPs, Ultra-Trek as
`ULTREK/BAS` with its manual as `ULTRATRK/TXT` (turned into the TRS-80's
text: CR line ends, two Windows-1252 quotes and dashes as ASCII), and this
`NOTICE.txt` as `MISOSYS/TXT`. They are Model I/III programs: they run in the
Model III mode, under LDOS. The ZIPs' comment is the permission statement
in `NOTICE.txt`; Ultra-Trek has none of its own, and is part of the
collection Roy Soltoff let Tim Mann give away.

**LSGAMES**, a second disk (40 tracks, two sides), has the seven BASIC ones
of them that LS-DOS's BASIC can run, changed into text that it loads:
`tools/trs80basic.py` converts them when it is built, and
`basic6-fixes.txt` (ours) has the lines changed by hand, each with its
reason. `cornsoft.zip`, `lance.zip` and `ultrek.bas` stay as they are. The
others need the Model III's ROM, graphics or memory.

**MODELA/III** is the Model III's ROM as a file, for the Model 4P, which has
no such ROM: Microsoft's and Tandy's code, with Frank Durda IV's device
driver and booting code, which the statement says he lets this distribution
keep. The machine here (a Model 4, with its own ROM) does not use it. It was
taken off the disk until 2026-12-15; the user put it back with the ROMs
(`lib/trs80-roms`, the same terms: abandoned, removed on request).

**BASIC** on LS-DOS's disk (BASIC/CMD, /OV1, /OV2) is Microsoft's Model 4
BASIC 01.01.02, as enhanced by Logical Systems and Misosys. The permission
covers the enhancements only: the BASIC itself is Microsoft's, licensed to
Tandy, and no license from Microsoft comes with it. LDOS's BASIC only adds
to the one in the ROM.
