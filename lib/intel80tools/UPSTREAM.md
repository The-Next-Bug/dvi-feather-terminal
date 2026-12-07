# PL/M-80's run-time library, plm80.lib (vendored source)

`plm80.lib_all.src` is Mark Ogden's reconstructed 8080 source of Intel's
`PLM80.LIB`, the run-time library PL/M-80 programs link with (multiply,
divide, shifts and compares on words; `@P0000`-`@P0113`, `@PRMSK`,
`@PSMSK`: 48 modules). `src/machine/cpm/plm80/build.sh` unpacks it (each
module after a form feed and its name), assembles every module with
c-ports' asm80 and puts them together with c-ports' lib, in the file's
order, for the PL/M-80 toolchain that builds DRI's PL/M programs (bd
y6u.6). The file is kept byte for byte as checked out from upstream
(CR LF lines, per its `.gitattributes`), so `.gitattributes` here marks
it binary.

- Source: https://github.com/ogdenpm/intel80tools, commit
  `c2e7dfc20d72a59ba9009b4ccf5b68164c2bc07d` (2026-11-23), file
  `src/plm80.lib/plm80.lib_all.src`
  (https://github.com/ogdenpm/intel80tools/blob/c2e7dfc20d72a59ba9009b4ccf5b68164c2bc07d/src/plm80.lib/plm80.lib_all.src).
  Fetched 2026-12-06. SHA-256 of the file here:
  `46bfe647d28dfaf61d6d4b3a3b31917148d3c4aee4ad4e41c9873bcf38aeed94`.
- Terms: Intel's library, reverse engineered by Mark Ogden; intel80tools
  states its reconstructions are released "for hobbyist use and academic
  interest", the original owners keeping their rights. Not an
  open-source license. The routines are the ones Intel's PL/M-80 linked
  into every DRI PL/M program, so they are already inside the CP/M
  binaries the firmware has always carried.
- Checked: the library built from it is the same size as Intel's
  (intel80tools `itools/plm80.lib/plm80.lib`, 5615 bytes) and differs only
  in the order of OMF records within modules (Ogden's asm80 writes them in
  another order); every CP/M 3 PL/M program linked with it is z80pack
  picosim's byte for byte (below).

## The tools: lib/c-ports (submodule)

https://github.com/ogdenpm/c-ports, pinned at
`32df153981e8b76c8c8db684c954c94c907309c5` (2026-11-23): Ogden's C ports of
Intel's ISIS-II PL/M-80 V4.0 (`plm80c`), ASM80 V4.1, LINK, LOCATE, OBJHEX
and LIB. COPYING is GPL-2.0, while each source file's header says it is
"released for academic interest and personal use only" (the originals
are Intel's). Build-time only: `src/machine/cpm/plm80/build.sh` compiles
them with the host C compiler into the build directory; nothing of them
goes into the firmware or the release package (`scripts/package.sh`'s
source archive leaves submodules out).

Usage differences from ISIS that matter for DRI's sources:

- `:Fn:` in a file name is replaced by the environment variable
  `ISIS_Fn` (none set: the name as it is, in the working directory).
  Names are case-sensitive on the host: Elliott's tree is upper case,
  its `.MAK` files mix cases.
- `asm80 ... ISISNAME`: only 6 characters of a name count, as in Intel's
  ASM80. DRI's `PUTF.ASM` needs it (it defines `ccpflg1` and uses
  `ccpflg`).
- `locate` needs an explicit `TO file`: without one it crashes
  (c-ports at the pinned commit) making the default name.

## Spike results (bd y6u.6, 2026-12-06)

CP/M 3 (`lib/dri-cpm/cpm3`, Elliott's `*.MAK` recipes, plm80c + asm80
ISISNAME + link + locate + objhex, then HEXCOM as `dri3.py`'s `hexcom`):
DATE, DEVICE, DIR, ED, ERASE, GENCOM, GENCPM, GET, HELP, PIP, PUT, RENAME,
SET, SETDEF, SHOW, SUBMIT and TYPE are all picosim's files byte for byte
(GET, PUT, SET, SUBMIT: the program after GENCOM's header page; picosim's
last record is filled with ^Z, HEXCOM's with zeros). One recipe differs
from how the shipped binary was made: `ERASE.MAK` links `mcd80a, parse,
erase`, the shipped ERASE.COM was linked `mcd80a, erase, parse`.

CP/M 2.2 (`lib/dri-cpm/cpm22`): with `OS5TRINT.SRC` as the BDOS
interface (and for LOAD, STAT and SUBMIT Ogden's `ostrint.a80`, a jump
table, from intel80tools' `cpmsrc/cpm_2.2`), PIP and LOAD are the zip's
`PIP.COM` and `LOAD.COM` byte for byte. z80pack picosim's copies are the
same compiled code linked another way: `OS5TRINT` for all five and
`STACKSIZE(100)` (found by aligning the two disassemblies: the opcodes
match, the data addresses move by a constant); linked so, PIP and LOAD
are picosim's byte for byte (bd y6u.7 builds them that way). STAT, ED and
SUBMIT were compiled with PL/M-80 V3.1, which generates different code in
places (SUBMIT: 3 short runs, STAT 28, ED 57); c-ports has only V4.0. The
zip's `ED1.COM` is ED with `ED20PAT` laid over it; picosim's ED has no
patch.
