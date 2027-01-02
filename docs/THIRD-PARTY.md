# Third-party components

The firmware images (`<target>/FIRMWARE.UF2`, `dvi_terminal.bin` in the
terminal's release ZIP, `trs80.bin` in the TRS-80's, `letni-pc.bin` and `mac.bin` in theirs) contain code and data
from the projects below; the TRS-80's only the pico-sdk, TinyUSB, z80pack's
CPU core, xtrs, FatFs, the fonts, the AY-3-8910 (set-up's chime), the C library and its built-in disks and
ROMs; [letni-pc](#letni-pc) and [the Macintosh LC](#the-macintosh-lc) have sections
of their own. Their license texts are in `licenses/` in the
release package (`scripts/package.sh` copies them from the sources the build
used). The project's own code is under the MIT license, in `LICENSE`.

## Vintage software, and how to have something removed

Most of the vintage software included here (on the built-in disk images) is
considered abandonware at this time. If there is something in this archive
that you own and wish to see removed, please reach out to us to get it
removed: open an issue at
<https://github.com/The-Next-Bug/dvi-feather-terminal/issues>.

## Components in the firmware

| Component | Used for | License | Text |
|---|---|---|---|
| [Raspberry Pi pico-sdk](https://github.com/raspberrypi/pico-sdk) 2.3.1 | Runtime, hardware drivers; `src/video/hstx_dvi.c` follows its pico-examples HSTX DVI example (same license) | BSD-3-Clause | `licenses/pico-sdk-BSD-3-Clause.txt` |
| CMSIS headers (in pico-sdk) | Cortex-M33 core definitions | Apache-2.0 | `licenses/Apache-2.0.txt` |
| [TinyUSB](https://github.com/hathach/tinyusb) (`lib/tinyusb`) | USB host: keyboards, USB sticks | MIT | `licenses/tinyusb-MIT.txt` |
| [z80pack](https://github.com/udo-munk/z80pack) | Z80 CPU core, disk controller, assembler, CP/M and disk images, vendored (`lib/z80pack`, see its `UPSTREAM.md`); `src/machine/machine.c`, `src/machine/z80pack/` and `src/trs80/z80pack/` follow its picosim | MIT | `licenses/z80pack-MIT.txt` |
| [xtrs](https://github.com/TimothyPMann/xtrs) (Clarendon Hill Software, Timothy P. Mann) | What `src/trs80/trs80.c` and `trs80_memory.c` (the TRS-80) do with interrupts, the cassette output's levels and at a reset, and which key `trs80_keyboard.c` has for a character, what the disk controllers (`wd1793.c`, `trs80_hard.c`) do, the hard disk images' header (`src/disks/drivemount.c`), what the hard disks' driver on the LDOS and LS-DOS disks does (`src/trs80/dos/hddrv.asm` and `hd.asm`, after `xtrshard.z80`), and the RS-232 port's ports and bits (`trs80_uart.c`), follows it | Clarendon Hill Software's (permissive) and MIT | `licenses/xtrs.txt` |
| [FreHD](https://github.com/fvecoven/FreHDv1) (Frederic Vecoven) | What its ports' commands take, give and answer, which `src/trs80/trs80_frehd.c` follows so that its programs run, and where its hard disk controller differs from xtrs's (`trs80_hard.c`), and what has to change in LDOS and LS-DOS to start from a hard disk (`src/trs80/dos/hdboot.asm`), and how its IMPORT2 and EXPORT2 use the ports (`src/trs80/dos/xlib.asm`, `xfile.asm`): a reference only, none of its code is in the firmware | GPL-3.0 | `licenses/FreHD-GPL-3.0.txt` |
| z80pack `z80core/log.h` (David McNaughton, from ESP-IDF) | Logging macros compiled into the CPU core | Apache-2.0 | `licenses/Apache-2.0.txt` |
| [MAME](https://github.com/mamedev/mame)'s AY-3-8910 emulation (`src/devices/sound/ay8910.cpp`, Couriersud) | `src/sound/ay8910.c`'s noise generator and envelope are derived from it | BSD-3-Clause (that file's; MAME as a whole is GPL, and no other MAME code is used in the firmware; the Macintosh has MAME as a reference, below) | `licenses/MAME-ay8910-BSD-3-Clause.txt` |
| [Ayumi](https://github.com/true-grue/ayumi) (Peter Sovietov) | the AY-3-8910's measured output levels in `src/sound/ay8910.c` | MIT | `licenses/Ayumi-MIT.txt` |
| [FatFs](http://elm-chan.org/fsw/ff/) R0.16 with patches 1 and 2 (ChaN) | FAT file system on the SD card (`lib/fatfs`) | 1-clause BSD | `licenses/FatFs-BSD-1-Clause.txt` |
| [Terminus Font](https://terminus-font.sourceforge.net/) 8x16 (Dimitar Toshkov Zhekov) | 80-column glyphs (the generated table is a derivative) | SIL OFL 1.1 | `licenses/Terminus-OFL-1.1.txt` |
| misc-fixed 6x12, 6x10 and 6x13 (X.Org) | 132-column glyphs; with the ones we drew (`assets/fonts/trs80-glyphs.txt`) the TRS-80's characters | Public domain | - |
| newlib and libgcc (Arm GNU Toolchain) | C library and compiler runtime | newlib: BSD-style licenses; libgcc: GPL-3.0 with the GCC Runtime Library Exception | in the toolchain's `license.txt` |

## The Macintosh LC

`mac.uf2` (apps/mac, bd isx), built for the boards with PSRAM, is in the
release's `dvi-mac-<version>.zip`. Beyond pico-sdk, CMSIS, TinyUSB, FatFs, the
Terminus font and the AY-3-8910 (set-up's chime) above it holds the first of
these; the others were references for our own code. `apps/mactrial`, a speed trial
in no release, and the host tests use Musashi too.

| Component | Used for | License | Text |
|---|---|---|---|
| [Musashi](https://github.com/kstenerud/Musashi) (Karl Stenerud) | The 68000 and 68020 CPU, vendored with our changes (`lib/musashi`, see its `UPSTREAM.md`), and its test programs (`lib/musashi/test`) | MIT | `licenses/Musashi-MIT.txt` |
| [MAME](https://github.com/mamedev/mame)'s Macintosh LC (`src/mame/apple/`: `maclc.cpp`, `v8.cpp`, `egret.cpp`, `macscsi.cpp`; `src/devices/`: `pseudovia.cpp`, `ariel.cpp`, `asc.cpp`; R. Belmont, Patrick Mackinlay, Tim Douglas, AJR) and its floppy drives (`swim1.cpp`, `iwm.cpp`, `floppy.cpp`, `src/lib/formats/flopimg.cpp`; Olivier Galibert, Nathan Woods, Miodrag Milanovic) | A reference for what the LC's chips do; the code is our own (`src/mac`) | BSD-3-Clause (those files'; MAME as a whole is GPL) | `licenses/MAME-maclc-BSD-3-Clause.txt` |
| [Snow](https://github.com/twvd/snow) (Thomas W.), its `core/src/mac/scc.rs` and `localtalk_bridge.rs` | A reference for LocalTalk's frames on the Mac's printer port; the code is our own (`src/mac/mac_scc.c`) | MIT | `licenses/Snow-MIT.txt` |

Its 512 KB ROM and the Mac's System software are Apple's, and in none of our
files, the release's included: the user provides them.
The local test that starts it (`test/test_mac_rom.c`) names where a copy is
described and is skipped without one.

## letni-pc

`letni-pc.uf2` (apps/letni-pc, bd adn), built for the boards with PSRAM,
is in the release's `dvi-letni-pc-<version>.zip`. Beyond pico-sdk, CMSIS,
TinyUSB, FatFs, the Terminus font and the AY-3-8910 (set-up's chime) above it holds:

| Component | Used for | License | Text |
|---|---|---|---|
| [Tiny386](https://github.com/hchunhui/tiny386) (Chunhui He) | The x86 CPU (`i386.c`), vendored with our changes (`lib/tiny386`, see its `UPSTREAM.md`) | BSD-3-Clause | `licenses/Tiny386-BSD-3-Clause.txt` |
| [moo](https://github.com/dbalsom/moo)'s C reader (Daniel Balsom) | Reading the SingleStepTests in the host tests (`lib/moo/mooreader.h`; not in the firmware) | MIT | `lib/moo/LICENSE` |
| [SingleStepTests](https://github.com/SingleStepTests) 8086, 80286 and 80386 (Daniel Balsom) | A subset of their tests, cut down, for `test_sst` (`test/sst/data`; not in the firmware); the whole suites are cloned into `lib/sst` by `scripts/setup-toolchain.sh sst`, not in the repository | MIT; the 386's data public domain | `test/sst/data/LICENSE-*` |
| [test386.asm](https://github.com/barotto/test386.asm) (Marco Bortolin, Jeff Parsons) | A ROM that checks a 386's protected mode, assembled and run by `test_test386` (`lib/test386`, a submodule; not in the firmware) | GPL-3.0 | `lib/test386/COPYING` |
| [SeaBIOS](https://www.seabios.org/) 1.17.0 (Kevin O'Connor and others) | The machine's BIOS and VGA BIOS, as ROM files set-up installs on the card (`lib/seabios`, a submodule, with our patches, below) | LGPL-3.0 | `licenses/SeaBIOS-LGPL-3.0.txt`, `SeaBIOS-GPL-3.0.txt`; the source is `source/lib/seabios` in the release's `dvi-source-<version>.zip` |
| TinyEMU and QEMU's PC devices (Fabrice Bellard), as Tiny386 has them | The interrupt controllers, timer, keyboard controller, IDE disks and VGA (`lib/tiny386/i8259.c`, `i8254.c`, `i8042.c`, `ide.c`, `vga.c`) | MIT | `licenses/Bellard-MIT.txt` |
| [emu8950](https://github.com/digital-sound-antiques/emu8950) (Mitsutaka Okazaki) | A reference for the AdLib's FM chip, which is our own code (`src/sound/opl2.c`) | MIT | `licenses/emu8950-MIT.txt` |
| QEMU's DMA controller (Vassili Karpov), as Tiny386 has it | The PC's two DMA controllers (`lib/tiny386/i8257.c`) | MIT | `licenses/QEMU-DMA-MIT.txt` |

SeaBIOS is built by `src/pc/seabios/build.sh` into ROM files, which the
firmware carries as they are and the machine loads from the card (a file of
another name can take their place in set-up), from a copy with our patches (`src/pc/seabios/386-no-bswap.patch`:
its 32-bit byte swap in C, not the 486's BSWAP, so it runs on a 386;
`mono-mode.patch`: the VGA BIOS in monochrome mode, mode 07h, uses the
ports a VGA answers there, 3B4h-3BAh: it reset the attribute controller
through 3DAh, and wrote the CRTC before moving it; `bell-scroll.patch`:
a bell no longer scrolls the screen when the cursor is hidden below it;
`graphics-pages.patch`: the VGA BIOS draws in the page asked for in the EGA's
graphics modes, not always the first; `scan-lines.patch`: text modes with
the 200 or 350 scan lines a program asked for; `any-floppy.patch`: a floppy drive takes disks of any size, and its change
line is looked at).

FreeDOS 1.4's LiteUSB release (FreeDOS's GPL-2.0 kernel and command shell,
and its packages under their own licenses) is kept unchanged as
`assets/pc/FD14-LiteUSB.zip`, whose README gives where it came from;
`scripts/pc-card.sh` puts its image on the card. The image is not in the
firmware.

The built-in disk `DOSTEST` (`test/dostests`) has four files of it, FreeDOS's
kernel 2043 (with no wait for F5 and F8: one byte of its settings, as its SYS
CONFIG sets it), the kernel's SYS, FreeCom 0.86a and FORMAT 0.92a (Brian E.
Reifsnyder), all GPL-2.0 (`licenses/GPL-2.0.txt`). FreeDOS's packages of them,
with their source, are in the release's `dvi-source-<version>.zip` as
`freedos/FreeDOS-KERNEL.zip`, `freedos/FreeDOS-FREECOM.zip` and
`freedos/FreeDOS-FORMAT.zip`, and in the LiteUSB zip. The disk's EDIT is FreeDOS Edit 0.7d (Shaun Raven, Joe Cosentino,
Eric Auer and others, from Dr. Dobb's Journal's D-Flat), GPL-2.0, from
FreeDOS's archive: `assets/pc/edit07d.zip`, program and source, in
`dvi-source` as `freedos/FreeDOS-EDIT-0.7d.zip`. The disk also has
[VGATEST](https://github.com/barotto/VGATEST) 1.5 (Marco Bortolin; parts by
Robert C. Pendleton, public domain), GPL-3.0-or-later: `lib/vgatest` has its
source, its license (`COPYING`) and the author's 16-bit program; the disk
holds all three.

It also has Jim Leonard's
[CGA Compatibility Tester](http://www.oldskool.org/pc/cgacomp) 1.34,
unchanged, under the MIT license (`lib/cga_comp/LICENSE`, from its
[repository](https://github.com/MobyGamer/CGACompatibilityTester)).

## Built-in CP/M disk images

The firmware carries these disk images, compressed, which the Z80
machine's monitor can write to an SD card. The CP/M disks are made by the
build from blank images (bd y6u.13; `src/machine/cpm/README.md`):

- `CPM22`, `CPM31`, `CPM32`, `CPM3GEN`: Digital Research's CP/M 2.2 and
  CP/M 3 (CP/M 3 in John Elliott's 1998 build from DRI's sources), their
  CCP, BDOS, loader and utilities built from the sources vendored in
  `lib/dri-cpm` (`lib/dri-cpm/UPSTREAM.md`: DRI's CP/M 2.2 sources and
  Elliott's CP/M 3 build tree, from http://www.cpm.z80.de); DRI's tools
  that were only ever released as binaries (MAC, RMAC, LINK, LIB, XREF,
  INITDIR, SID 3.0, HIST, TRACE, SDIR); our BIOSes and CP/M 2.2 boot
  loader (`src/machine/cpm`, derived from z80pack picosim's, MIT);
  picosim's CP/M 3 boot loader and loader BIOS, z80pack's tools (BYE,
  RESET, CPU, SW8080, SWZ80, MEMMAP, SURVEY, built from
  `lib/z80pack/cpmtools`), VIEW and VT100DYN (z80pack, MIT;
  `lib/z80pack/picosim/files`). CP/M is © Digital
  Research / Caldera. In 2001 Lineo (Caldera's successor) granted the right
  to use, distribute and modify the CP/M material made available by "The
  Unofficial CP/M Web Site"; in July 2022 Bryan Sparks for DRDOS, Inc.,
  the owner of Digital Research's assets, restated it without that limit:
  "a right to use, distribute, modify, enhance, and otherwise make
  available in a nonexclusive manner CP/M and its derivatives"
  (http://www.cpm.z80.de/license.html). z80pack and this firmware
  redistribute CP/M on that basis. It is a permission statement, not a
  standard open-source license.
  Also on `CPM22` and `CPM32`, as z80pack's disks carry them
  (`lib/z80pack/picosim/files`): MLOAD 2.5 (© NightOwl Software, freely
  distributed) and MicroPro's WordMaster 1.07A (`WM`; © MicroPro
  International, no license comes with it; abandonware, as WordStar for
  CP/M below).
- `MPM1`, `MPM2`: Digital Research's MP/M II as z80pack's picosim ships it,
  with our XIOS (`src/machine/cpm/mpm`, derived from picosim's, MIT); on
  the same terms as CP/M.
- `Z80TESTS` (z80pack `cpmsim/disks/library/z80tests.dsk`): Z80 instruction
  exercisers `EXZ80DOC`, `EXZ80ALL` and `PRELIM` (© 1994 Frank D. Cringle,
  GPL-2.0 or later, as modified for z80pack; `EXZ80ALL` is built by us from
  the same source with all flags tested; their sources `EX.MAC`,
  `EXZ80DOC.MAC`, `EXZ80ALL.MAC` and `PRELIM.MAC` are on the same disk; license text
  `licenses/GPL-2.0.txt`), and `CPUTEST` (SuperSoft Diagnostics II), as
  distributed with z80pack.
- `EMPTY`: a blank, formatted CP/M disk.
- `F83` (`lib/f83`, the files of F83V2-80.ARK, `lib/f83/UPSTREAM.md`):
  F83, FORTH-83 version 2.0 for CP/M-80, by Henry Laxen and Michael Perry,
  public domain ("may be freely distributed and copied, as long as the
  authors are given credit and no copyright notice is placed upon it",
  `README.80`).
- `WS4` (`lib/wordstar`): MicroPro International's WordStar 4.00 for
  CP/M-80, installed for the VT100, its `WS.OVR` and `WS*.COM` patched by
  `src/machine/cpm/ws4/ws4_patch.py`. Copyright MicroPro International;
  no license comes with these files. WordStar for CP/M is effectively
  abandonware: MicroPro is long gone, and the CP/M versions have not
  been sold or supported for decades.

The TRS-80's (`apps/trs80`), made from
`lib/misosys` (its `UPSTREAM.md` has the details):

- `LDOS`, `LSDOS`: Misosys's LDOS 5.3.1 and LS-DOS 6.3.1. "Roy Soltoff and
  William Schroeder each individually grant free permission to everyone to
  download and use this software and documentation and to redistribute it
  to others, provided this notice is retained. All other rights are
  reserved" (`licenses/Misosys.txt`, the notice in full; the program also
  writes it to the card beside the disks). Ours: LS-DOS's drives 2 and 3
  are on and both take the date and time from the board's clock
  (`lib/misosys/clock-*.fix`) and load their RS-232 driver by an `AUTO`
  command, a few bytes changed by the build; and both systems take dates to
  2079 by Matthew Reed's patches (www.trs-80.org, 2011 and 2013;
  `lib/misosys/dates-*.fix`), published on his site and trs-80.com for
  everyone to put on their disks; no license comes with them. LS-DOS's disk has MODELA/III, an
  image of the Model III's ROM for the Model 4P (Microsoft's and Tandy's
  code, with Frank Durda IV's drivers, kept with his permission): no
  license comes with its Microsoft and Tandy parts, as with the ROMs below.
- `GAMES`: an LDOS data disk that `tools/trs80disk.py ldos` makes of the
  Misosys collection's games: Cornsoft's (`cornsoft.zip`), Leo
  Christopherson's and Lance Micklus's (`lance.zip`), whose ZIPs carry Roy
  Soltoff's statement ("Roy grants free permission to everyone to download
  and use this software and to redistribute it to others, provided this
  notice is retained"), and Galactic Software's Ultra-Trek (1979), part of
  the same collection on Tim Mann's pages. The disk has the notice as
  `MISOSYS/TXT`; it is in `licenses/Misosys.txt` too. `LSGAMES` has seven of
  the same programs, changed for LS-DOS's BASIC (`tools/trs80basic.py`,
  `lib/misosys/basic6-fixes.txt`), and the same notice.
- BASIC on `LSDOS` is Microsoft's Model 4 BASIC 01.01.02 (© 1984 Microsoft,
  licensed to Tandy) as enhanced by Logical Systems and Misosys. The notice
  above covers the enhancements, not Microsoft's BASIC, for which there is
  no license; it has been distributed with the system for decades.

- `MODEL4.ROM`, `MODEL3.ROM` (`lib/trs80-roms`), installed with the disks:
  the Model 4's and the Model III's ROMs, Tandy's and Microsoft's code. No
  license comes with them; they are included as abandoned and widely
  distributed, and are removed on request (its `UPSTREAM.md`).
- `DIAG4P.ROM` (`lib/trs80-diagnosticrom`), installed with the disks: the
  Adrian Black diagnostic ROM for the Model 4P, a boot ROM and March memory
  test by Dave Giller KI3V, Frank IZ8DWF and Adrian Black, under GPL-2.0
  (`licenses/GPL-2.0.txt`). It is a submodule of
  https://github.com/misterblack1/trs80-diagnosticrom; its complete source
  is also in `source/lib/trs80-diagnosticrom` of `dvi-source-<version>.zip` of the
  same release (`src/trs80/roms/DIAG4P.md` has the details). Not M.A.D. Software's XDROM
  Diagnostic, a different ROM by different authors.

- `MODEL4G2.ROM`, `XDROM.ROM`, `XROM.ROM`, `XDIAG.ROM` (`src/trs80/roms`),
  installed with the disks: the second generation of the Model 4's ROM
  (Tandy's and Microsoft's), and with it Frank Durda's XDROM and XROM v3.33
  (1990) and XDROM Diagnostic 1.1 (1989), M.A.D. Software. Assembled from
  sources made from the disassembly on trs-80.com (Ira Goldklang's TRS-80
  Revived Site): addresses, bytes and instructions, not the site's comments.
  No license comes with them; they are included as abandoned and widely
  distributed, and are removed on request (`licenses/TRS-80-ROM-set.txt`).
- `lib/lsdos-src`: LS-DOS 6.3.1's source as Pete Cervasio typed it in and
  brought to 6.3.1 (1997-1998), under Roy Soltoff's notice above
  ("free permission to everyone to download and use this software and
  documentation and to redistribute it to others, provided this notice is
  retained") and Cervasio's ("Permission to do whatever you want with my
  changes is granted, as long as my copyright notice is left intact").
  The build assembles the built-in `LSDOS` disk's files from it
  (`tools/lsdos.py`), the same bytes as Misosys's.

In the repository only:

- `src/trs80/roms/reference`: the reference bytes of the ROMs above, the
  Model 4's first one too, as rows and images (its `UPSTREAM.md`).

## Build tools

Used on the build host only; nothing of them is in the firmware.

- PL/M-80 toolchain (bd y6u.6): Mark Ogden's C ports of Intel's ISIS-II
  PL/M-80, ASM80, LINK, LOCATE, OBJHEX and LIB
  ([c-ports](https://github.com/ogdenpm/c-ports), the submodule
  `lib/c-ports`, in `dvi-source-<version>.zip` too). Its COPYING is GPL-2.0;
  its files say they are "released for academic interest and personal
  use only" (the originals are Intel's).
- PL/M-80's run-time library: Ogden's reconstructed source of Intel's
  `PLM80.LIB` (`lib/intel80tools/plm80.lib_all.src`, from
  [intel80tools](https://github.com/ogdenpm/intel80tools); see its
  `UPSTREAM.md`), released by him "for hobbyist use and academic
  interest". Its routines are linked into DRI's PL/M programs, as Intel's
  were into the CP/M binaries the disks carry.

## WiFi modem firmware

`esp12f/zimodem.bin` in the release's `dvi-modem-<version>.zip` is a separate program: the firmware
for the ESP8266 WiFi modem a board can have on its serial port, not part of
the terminal's firmware. It is our build of Zimodem (`lib/zimodem`), made
by `scripts/build-zimodem.sh` with the ESP8266 Arduino core:

- our fork: https://github.com/arlaneenalra/Zimodem/tree/frankless-build
- the original: https://github.com/bozimmerman/Zimodem

Its license texts are in `esp12f/licenses/` (`scripts/build-zimodem.sh`
copies them from the sources and the toolchain the build used), its
sources in `dvi-source-<version>.zip`, `modem/esp12f/`: Zimodem's at the commit built
(`zimodem-<commit>.zip`) and the ESP8266 core's release archive
(`esp8266-2.7.4.zip`).

| Component | Used for | License | Text |
|---|---|---|---|
| [Zimodem](https://github.com/bozimmerman/Zimodem) (Bo Zimmerman), [our fork](https://github.com/arlaneenalra/Zimodem/tree/frankless-build) with the Frankless changes | The modem: Hayes commands, WiFi, telnet, printing | Apache-2.0, with its NOTICE | `esp12f/licenses/Zimodem-Apache-2.0.txt`, `Zimodem-NOTICE.txt` |
| [ESP8266 core for Arduino](https://github.com/esp8266/Arduino) 2.7.4, with its ESP8266WiFi library | Runtime, WiFi and network API | LGPL-2.1 | `esp12f/licenses/esp8266-arduino-LGPL-2.1.txt` |
| Espressif ESP8266 NONOS SDK (in the core) | WiFi driver, system libraries | Espressif MIT License (ESP8266 only) | `esp12f/licenses/Espressif-MIT.txt` |
| [lwIP](https://savannah.nongnu.org/projects/lwip/) 2 (in the core) | TCP/IP stack | BSD-3-Clause | `esp12f/licenses/lwIP-BSD-3-Clause.txt` |
| umm_malloc (Ralph Hempel, in the core) | Heap | MIT | `esp12f/licenses/umm_malloc-MIT.txt` |
| SPIFFS (Peter Andersson, in the core) | File system for Zimodem's settings | MIT | `esp12f/licenses/SPIFFS-MIT.txt` |
| eboot (Ivan Grokhotkov, in the core) | Boot loader at the start of the image | BSD-3-Clause | `esp12f/licenses/eboot-BSD-3-Clause.txt` |
| newlib, libgcc, libstdc++ (the core's Xtensa GCC toolchain) | C and C++ libraries, compiler runtime | newlib: BSD-style licenses; libgcc, libstdc++: GPL-3.0 with the GCC Runtime Library Exception | in the toolchain's sources |

Zimodem's ZMODEM (from Synchronet), HostCM (Robert Ferguson's) and SSH
(libssh2, BSD-3-Clause) code is built only for the ESP32 and is not in
this image.

The ESP8266 core is under the LGPL-2.1 and linked statically into the
image. Its complete source at the version used is in
`modem/esp12f/esp8266-2.7.4.zip` of `dvi-source`, the core's 2.7.4 release
(https://github.com/esp8266/Arduino/releases/tag/2.7.4, the archive
arduino-cli installs, pinned by `lib/zimodem/toolchain.env`); with
Zimodem's source, also there, and `scripts/build-zimodem.sh` the image can
be rebuilt and relinked, with a changed core if wanted.

### WiFi modem firmware: XH-C3F

`xhc3f/zimodem-xhc3f.bin` in `dvi-modem` is the same Zimodem fork built for the
Sparkleiot XH-C3F, an ESP32-C3 module (`MODULE=xhc3f
scripts/build-zimodem.sh`), with the ESP32 Arduino core 2.0.17 and the
ESP-IDF 4.4.7 it is built on. Its license texts are in
`xhc3f/licenses/`: copied from Zimodem and the core's headers, and
fetched by the build, at fixed SHA-256s, where the core does not carry
them (ESP-IDF's LICENSE and COPYRIGHT.rst, wpa_supplicant's, newlib's,
SPIFFS's, the core's own LGPL-2.1 text). Its sources are in
`dvi-source`, `modem/xhc3f/`.

| Component | Used for | License | Text |
|---|---|---|---|
| [Zimodem](https://github.com/bozimmerman/Zimodem), [our fork](https://github.com/arlaneenalra/Zimodem/tree/frankless-build) | The modem | Apache-2.0, with its NOTICE | `Zimodem-Apache-2.0.txt`, `Zimodem-NOTICE.txt` |
| libssh2 (in Zimodem) | SSH client | BSD-3-Clause | `libssh2-BSD-3-Clause.txt` |
| [ESP32 core for Arduino](https://github.com/espressif/arduino-esp32) 2.0.17 | Runtime, WiFi and network API | LGPL-2.1 | `arduino-esp32-LGPL-2.1.txt` |
| [ESP-IDF](https://github.com/espressif/esp-idf) 4.4.7 (Espressif; precompiled in the core), with its WiFi and PHY libraries and Mbed TLS | System, drivers, WiFi, TLS | Apache-2.0; `COPYRIGHT.rst` lists the third-party parts and their licenses | `ESP-IDF-Apache-2.0.txt`, `ESP-IDF-COPYRIGHT.rst` |
| FreeRTOS (in ESP-IDF) | Kernel | MIT | `FreeRTOS-MIT.txt` |
| lwIP (in ESP-IDF) | TCP/IP stack | BSD-3-Clause | `lwIP-BSD-3-Clause.txt` |
| wpa_supplicant (in ESP-IDF) | WiFi security | BSD | `wpa_supplicant-BSD.txt` |
| SPIFFS (in ESP-IDF) | File system for Zimodem's settings | MIT | `SPIFFS-MIT.txt` |
| FatFs (ChaN, in ESP-IDF) | FAT file system | BSD-style (ChaN's) | `FatFs-ChaN.txt` |
| cJSON, nghttp2 (in ESP-IDF) | JSON, HTTP/2 (linked by ESP-IDF's components) | MIT | `cJSON-MIT.txt`, `nghttp2-MIT.txt` |
| protobuf-c (in ESP-IDF) | Provisioning messages (linked by ESP-IDF's components) | BSD-2-Clause | `protobuf-c-BSD-2-Clause.txt` |
| newlib, libgcc, libstdc++ (ESP-IDF's RISC-V GCC toolchain) | C and C++ libraries, compiler runtime | newlib: BSD-style licenses; libgcc, libstdc++: GPL-3.0 with the GCC Runtime Library Exception | `newlib-COPYING.NEWLIB.txt`; the rest in the toolchain's sources |

The ESP32 core is under the LGPL-2.1 and linked statically into the image.
Its source at the version used is in
`modem/xhc3f/arduino-esp32-2.0.17-lgpl.zip` of `dvi-source`: the core's 2.0.17
release archive (https://github.com/espressif/arduino-esp32/releases/tag/2.0.17,
the one arduino-cli installs, pinned by `lib/zimodem/toolchain.env`; its
SHA-256 is in `build-info.txt`) without `tools/sdk/`, the four chips'
precompiled ESP-IDF libraries (Apache-2.0, not LGPL; in the full archive),
and the Windows tools. With Zimodem's source, also there, the full
archive and `scripts/build-zimodem.sh` the image can be rebuilt and
relinked, with a changed core if wanted.
