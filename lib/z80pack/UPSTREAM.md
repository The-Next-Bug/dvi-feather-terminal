# z80pack (vendored subset)

The parts of z80pack this project builds, copied from upstream instead of
a git submodule so the Z80 core can carry local fixes.

- Upstream: https://github.com/udo-munk/z80pack
- Commit: `91fd28eb04e675c2127df88ed3f40675e15282e2` (2025-06-17, "Merge pull
  request #549 from udo-munk/dev")
- Vendored: 2026-10-01
- Licence: MIT, `LICENSE` (whole project), `z80core/COPYING`,
  `z80asm/COPYING`. Copyright Udo Munk, Thomas Eberhardt and others.

The directory layout is upstream's, so paths match the upstream tree.

## Files

| Path | Used for |
|------|----------|
| `z80core/simglb.[ch]`, `simcore.[ch]`, `simz80.[ch]`, `simz80-{cb,dd,ddcb,ed,fd,fdcb}.[ch]`, `simdefs.h`, `log.h` | The Z80 core (`dvt_z80pack`, `src/machine/CMakeLists.txt`), configured by `src/machine/z80pack/*.h` in place of a machine's `sim.h`; and a second time for the TRS-80 (`dvt_trs80_z80pack`, `src/trs80/`) |
| `iodevices/sd-fdc.[ch]` | picosim's disk controller, port 4 |
| `z80asm/` | The assembler, built for the host to assemble `src/machine/cpm` (`src/machine/cpm/build.sh`) |
| `cpmsim/disks/library/z80tests.dsk` | The built-in Z80TESTS disk (`src/disks/diskimg.cmake`); changed, see below |
| `picosim/disks/cpm22.dsk`, `picosim/disks/cpm3-1.dsk` | Booted by the build's cpmrun to run DRI's tools (MAC under CP/M 2.2, RMAC/LINK/GENCPM/SID under CP/M 3: `src/machine/cpm/cpm22`, `cpm3`, `f83`); and the references `dri22.py --compare` and `dri3.py --compare` check the programs built from DRI's sources against, by hand. The built-in disks are no longer made from them (bd y6u.13) |
| `picosim/disks/cpm3-2.dsk`, `cpm3gen.dsk` | Only those references, for `dri3.py --compare` |
| `picosim/srccpm3/boot.asm`, `ldrbios.asm` | CP/M 3's boot loader and the loader BIOS CPMLDR.COM is linked with: CPM31's system tracks (`src/machine/cpm/build.sh`, `cpm3/build.sh`; bd y6u.13). Taken at the commit above on 2026-12-07 |
| `cpmtools/bye.asm`, `cpu.asm`, `reset.asm`, `sw8080.asm`, `swz80.asm`, `memmap.asm`, `survey.mac` | z80pack's tools on CPM22 and CPM32, assembled by `src/machine/cpm/build.sh` with upstream's Makefile options (bd y6u.13). BYE, CPU, RESET, SW8080 and SWZ80 come out as picosim's binaries were byte for byte, MEMMAP but for its fill bytes; SURVEY has upstream's fix of 2024-06-13, newer than picosim's binary. Taken at the commit above on 2026-12-07 |
| `picosim/files/` (not an upstream directory) | Files with no published source, copied one by one off picosim's disks at the commit above (2026-12-07, bd y6u.13) so the built-in disks need nothing else from them; below |
| `picosim/disks/mpm-1.dsk`, `mpm-2.dsk`, `picosim/srcmpm/` (`bnkxios.mac`, `ldrbios.mac`, `boot.asm`, `mpmldr.bin`, `putsys.c`) | MP/M II (picosim's XIOS, DRI's system and utilities, the loader with picosim's LDRBIOS): the built-in MPM1 and MPM2 disks, made by `src/machine/cpm/mpm/build.sh` (bd l1j); `bnkxios.mac` is the starting point of ours, `putsys.c` documents the system tracks' layout |

### `picosim/files/`

Copied with `diskimg_gen.py --extract` (whole records, as on the disk)
from the images at the commit above; byte for byte what picosim ships.

| File | From | What |
|------|------|------|
| `cpm22/VIEW.COM` | `cpm22.dsk` | Udo Munk's file viewer (V1.3, 2007); z80pack, MIT |
| `cpm22/MLOAD.COM` | `cpm22.dsk` | NightOwl Software's MLOAD 2.5 (HEX loader), freely distributed |
| `cpm22/SDIR.COM` | `cpm22.dsk` | DRI's SDIR 1.0 (CP/M 3 / MP/M directory program) |
| `cpm22/SID.COM` | `cpm22.dsk` | DRI's SID 3.0 as picosim put it on its CP/M 2.2 disk |
| `cpm22/WM.COM`, `WM.HLP` | `cpm22.dsk` (`WM.HLP` on both) | MicroPro's WordMaster 1.07A |
| `cpm3/WM.COM` | `cpm3-2.dsk` | the same, installed differently (121 bytes differ) |
| `cpm3/XREF.COM`, `INITDIR.COM` | `cpm3-2.dsk` | DRI's: XREF (shipped only as a binary), INITDIR (PL/I; no source in John Elliott's tree) |
| `cpm3/HIST.UTL`, `TRACE.UTL` | `cpm3-1.dsk` | DRI's SID utilities (GENMOD and a hand patch; `lib/dri-cpm/UPSTREAM.md`) |
| `cpm3/VT100DYN.COM` | `cpm3-1.dsk` | z80pack's VT100 RSX for CP/M 3 (PROFILE.SUB loads it; `src/machine/cpm/cpm3/build.sh` patches its help text away) |
| `cpm3/SYSGEN.SUB`, `CPMLDR.SUB` | `cpm3gen.dsk` | picosim's SUBMIT files for making CPM3.SYS and CPMLDR.COM on the machine (on CPM3GEN) |

DRI's MAC, RMAC, LINK and LIB on the disks come from `lib/dri-cpm`
instead (RMAC and MAC differ from picosim's copies in a few bytes; LINK
is the same).

Everything else upstream (the other machines, the 8080 core, the
alternative `ALT_Z80` core, the front panel, other disks) is left out.

## Local changes

Each change is marked in the source with a `/* local: ... */` comment and
listed here with its bd issue. To take a newer upstream, diff upstream at the
commit above against its new version and port the changes here.

- `z80core/simz80-dd.c`, `z80core/simz80-fd.c`, `trap_dd`/`trap_fd`: a
  DD or FD prefix before an opcode that does not use HL is ignored, as on a
  real Z80, instead of stopping the CPU with OPTRAP2 (bd lpt.10; EXZ80DOC's
  `ld <bcdexya>,<bcdexya>` test stopped at DD 40).
- `z80core/simdefs.h` and all of `z80core/simz80*.c`: the undocumented
  flags Y and X (F bits 5 and 3) are set as a Z80 sets them, through the
  `SET_XY`/`SET_XY_BLOCK` macros (simdefs.h says where each comes from);
  upstream never set them (bd lpt.6; CPUTEST failed test 0025h). Not
  modelled: MEMPTR, so `BIT n,(HL)` leaves them as they were.
- `z80core/simz80.c`, two options a machine's `sim.h` can set, for the
  TRS-80 (`src/trs80/z80pack/sim.h`, bd k3o.3; without them the core is as
  it was): `INT_LEVEL`, `int_int` is a line that stays up when the
  interrupt is taken, until the device is served (upstream drops it, an
  edge); `HALT_WAITS`, HALT only calls `sleep_for_ms` once, with interrupts
  off too, and the machine decides what ends it (upstream stops the CPU
  with OPHALT when interrupts are off, though an NMI could still come).
- `z80core/simz80.c`, two more such options, which leave out a test before
  every instruction (bd jey.8): `NO_BUS_DMA` (`bus_mode`; both machines) and
  `NO_NMI` (`int_nmi`; only the CP/M machine, as the TRS-80's disk
  controller raises NMIs).
- `z80core/simcore.c`, another, for the CP/M machine (bd jey.7):
  `IO_TIMES_ITSELF`, IN and OUT do not read the clock twice for `io_time`;
  the devices that may take long add their time to it.
- `cpmsim/disks/library/z80tests.dsk`: added `EXZ80ALL.COM` (EX.MAC built
  with `exkind equ 2`, all flags tested; z80asm reproduces the shipped
  EXZ80DOC.COM exactly from EXZ80DOC.MAC, bar `ds` fill bytes) and its
  source wrapper `EXZ80ALL.MAC`.

## Removed

- `picosim/disks/empty.dsk` (bd y6u.13): blank disks are made by
  `diskimg_gen.py` (`--blank`, `@FD`/`@HD8`): E5 throughout, as it was.

- `picosim/srccpm2/cpm.bin` (picosim's 64K CCP+BDOS, which the build
  relocated to 62K): since bd y6u.2 the CCP and BDOS are assembled from
  DRI's sources (`lib/dri-cpm/cpm22`), which reproduce it byte for byte
  at 64K with picosim's rubout change (`lib/dri-cpm/UPSTREAM.md`).
