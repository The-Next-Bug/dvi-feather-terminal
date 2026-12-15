# LDOS 5.3.1 and LS-DOS 6.3.1 (vendored)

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
    (MODELA/III back on it since 2026-12-15)
- Vendored: 2026-12-14
- License: Roy Soltoff and William Schroeder each "grant free permission to
  everyone to download and use this software and documentation and to
  redistribute it to others, provided this notice is retained". `NOTICE.txt`
  has both ZIP files' statements in full. It goes with the disks: the
  program writes it beside them on the card (`/TRS80/MISOSYS.TXT`), and the
  release ZIP has it in `licenses/`.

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
