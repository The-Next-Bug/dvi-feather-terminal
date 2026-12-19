# The Adrian Black diagnostic ROM (DIAG4P.ROM)

A modern community diagnostic boot ROM and March memory test for the
TRS-80's, by Dave Giller KI3V (programmer and designer), Frank IZ8DWF
(testing methodology and initial test routines) and Adrian Black (testing,
initial concept and QA); it came out of Adrian's repair of a broken Model
III (the README has the repair videos). One image per machine, each within
2 KB (a 2716 EPROM), testing the video RAM and the dynamic RAM with a
March test and nothing else — good RAM and the machine should boot into
BASIC. This is not M.A.D. Software's XDROM Diagnostic 1.1, a different ROM
by different authors (that one comes from the trs-80.com disassemblies,
bd v0z); both ship side by side.

| File | Bytes | What |
|---|---|---|
| `trs80m13diag.bin` | 1317 | The Model I/III's image |
| `trs80m2diag.bin` | 2013 | The Model II's image |
| `trs80m4pdiag.bin` | 1308 | The Model 4P's image: `.org 0000h`, no stack and no RAM at all (its variables live in registers); the README says it "has only been tested on the model 4P, but is expected to work on the model 4 and 4D as well (all GA and NGA models)" |

- Source: https://github.com/misterblack1/trs80-diagnosticrom, commit
  82f372b (2022-10-10), as it is: the submodule `lib/trs80-diagnosticrom`
  (user, 2026-12-19; bd v0z.1). To update it, check out the new commit
  there, and change the commit here and the CRC-32 in `apps/trs80/model4.c`
  and the `diag4p` test.
- What we use: `trs80m4pdiag.bin` as `DIAG4P.ROM` — `src/trs80/roms/
  diag4p_gen.py` pads it with FFh to the 14 KB `TRS80_ROM_SIZE` the TRS-80
  app loads a ROM as, `src/trs80/CMakeLists.txt` builds and embeds it
  beside the other ROMs, and `apps/trs80/model4.c` knows it ("Adrian
  Black 4P Diagnostic"); the harness's `trs80-diag4p` boots it. The M1/III
  and M2 images are not used (other machines).
- Building: upstream assembles with `zmac` (George Phillips' Z80 macro
  assembler; `make` runs `zmac --zmac`), which we do not have, so the
  upstream `.bin` ships as it is. Only the FFh padding to 14 KB is ours, and a test
  checks it byte for byte.
- License: GPL-2.0 (the submodule's `LICENSE`). The terminal's release ZIP
  has the complete source, in `source/lib/trs80-diagnosticrom` (without
  upstream's `documentation/`, 17 MB of GIFs and photos). The three authors are credited in
  the ROM's own banner ("TRS-80 M4P TEST ROM -- FRANK IZ8DWF / DAVE KI3V /
  ADRIAN BLACK") and above.