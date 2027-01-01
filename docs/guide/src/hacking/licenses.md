# Licenses

This project's own code and documentation are under the MIT license
(`LICENSE`). Files derived from other projects keep their original notices:
`src/video/hstx_dvi.c` from pico-examples (BSD-3-Clause);
`src/machine/machine.c`, `src/machine/z80pack/` and `src/machine/cpm/` from
z80pack's picosim (MIT); `src/sound/ay8910.c`'s noise generator and
envelope from MAME's `ay8910.cpp` (BSD-3-Clause, that file's own license),
its output levels from Ayumi (MIT); `src/trs80/`'s interrupts, keys, reset,
disk controllers, hard disk driver and RS-232 port follow xtrs (both its licenses: `docs/licenses/xtrs.txt`), its `z80pack/`
picosim.

| Component | License |
|---|---|
| Terminus Font (the 80-column fonts) | SIL Open Font License 1.1 (`assets/fonts/Terminus-OFL.txt`); the tables generated from it stay under it |
| misc-fixed 6x12 (the 132-column font, and the TRS-80's characters) | public domain |
| pico-sdk | BSD-3-Clause; its CMSIS headers Apache-2.0 |
| TinyUSB | MIT |
| z80pack (the Z80 core, picosim, z80asm) | MIT; its CPU core's `log.h` Apache-2.0 |
| xtrs (followed by `src/trs80/`) | Clarendon Hill Software's, permissive; Timothy P. Mann's, MIT |
| FreHD (a reference for `src/trs80/trs80_frehd.c`, its commands, and for the programs that use them, `src/trs80/dos/xlib.asm`; none of its code) | GPL-3.0 (Frederic Vecoven) |
| LDOS 5.3.1, LS-DOS 6.3.1 and the games disks (the TRS-80's built-in disks) | Misosys's: free to use and redistribute with its notice (`lib/misosys/NOTICE.txt`, in the ZIP `licenses/Misosys.txt`) |
| The patches for dates to 2079 on both (`lib/misosys/dates-*.fix`) | Matthew Reed's, published for everyone's disks; no license comes with them (`docs/THIRD-PARTY.md`) |
| BASIC on LS-DOS's disk | Microsoft's Model 4 BASIC, licensed to Tandy; Misosys's permission covers only its enhancements, and no license from Microsoft comes with it (`docs/THIRD-PARTY.md`) |
| LS-DOS 6.3.1's source (`lib/lsdos-src`; the built-in LS-DOS disk is built from it) | Misosys's notice as above; Pete Cervasio's changes free with his notice kept |
| The TRS-80's ROMs (`lib/trs80-roms`, installed with its disks) and MODELA/III on LS-DOS's disk | Tandy's and Microsoft's; no license comes with them: abandoned and widely distributed, removed on request (below) |
| The Adrian Black diagnostic ROM for the Model 4P (`lib/trs80-diagnosticrom`, as `DIAG4P.ROM`, installed with the disks) | GPL-2.0 (Dave Giller KI3V, Frank IZ8DWF, Adrian Black; `licenses/GPL-2.0.txt`; a submodule, its source also in the release's `dvi-source` ZIP) |
| The Model 4's second-generation ROM, XDROM, XROM and the XDROM Diagnostic (`src/trs80/roms`, installed with its disks; their reference data in the repository only) | From trs-80.com's disassembly (Ira Goldklang); the code is Tandy's and Microsoft's and, XDROM, XROM and the Diagnostic, Frank Durda's (M.A.D. Software); no license comes with them: abandoned and widely distributed, removed on request (below) |
| FatFs | ChaN's 1-clause BSD license |
| Tiny386 (letni-pc's CPU, `lib/tiny386`, vendored) | BSD-3-Clause (Chunhui He, `lib/tiny386/LICENSE`); its PC devices and VGA from TinyEMU and QEMU, MIT (Fabrice Bellard, and Vassili Karpov for the DMA controller, in each file) |
| Musashi (the Macintosh's 68020, `lib/musashi`, vendored) | MIT (Karl Stenerud, `lib/musashi/LICENSE`) |
| MAME's Macintosh LC, a reference for `src/mac` (R. Belmont, Olivier Galibert and others) | BSD-3-Clause |
| Snow, a reference for LocalTalk in `src/mac/mac_scc.c` (Thomas W.) | MIT |
| The Macintosh LC's ROM and System software | Apple's: not in the repository or the release, the user provides them |
| emu8950 (a reference for letni-pc's FM chip, `src/sound/opl2.c`, our own code) | MIT (Mitsutaka Okazaki) |
| moo's C reader and the SingleStepTests (the host tests of letni-pc's CPU: `lib/moo`, a subset of the tests in `test/sst/data`; not in the firmware) | MIT (Daniel Balsom: `lib/moo/LICENSE`, `test/sst/data/LICENSE-*`); the 386 suite's data public domain |
| test386.asm (a host test of letni-pc's CPU: `lib/test386`, a submodule; not in the firmware) | GPL-3.0 (Marco Bortolin, Jeff Parsons) |
| SeaBIOS (letni-pc's BIOS, `lib/seabios`, built into ROM files the firmware carries and installs on the card) | LGPL-3.0; a submodule, its source also in the release's `dvi-source` ZIP, with our patches (`src/pc/seabios/*.patch`) |
| FreeDOS 1.4, its LiteUSB release unchanged (`assets/pc/FD14-LiteUSB.zip`, for letni-pc's card; in the firmware only its kernel, SYS, FreeCOM and FORMAT, on the test disk `DOSTEST.IMG`) | GPL-2.0 for those, whose packages with the source are in the `dvi-source` ZIP (`freedos/`); its packages' own licenses, in the image |
| FreeDOS Edit 0.7d (the same disk: `assets/pc/edit07d.zip`) | GPL-2.0; its source is in the same zip, which is in the `dvi-source` ZIP (`freedos/`) |
| VGATEST 1.5 (letni-pc's test disk `DOSTEST.IMG`: `lib/vgatest`) | GPL-3.0-or-later (Marco Bortolin, `lib/vgatest/COPYING`); its source is on the disk too |
| The CGA Compatibility Tester 1.34 (the same disk: `lib/cga_comp`) | MIT (Jim Leonard, `lib/cga_comp/LICENSE`) |
| MAME's AY-3-8910 emulation (`ay8910.cpp`, Couriersud) | BSD-3-Clause |
| Ayumi (the AY's output levels) | MIT |
| F83 | public domain |
| WordStar 4.00 | MicroPro International's; no license comes with the files (`docs/THIRD-PARTY.md`) |
| PL/M-80 tools (c-ports) and `plm80.lib`'s reconstructed source, used by the build only | Mark Ogden's ports and reconstruction of Intel's tools: c-ports' COPYING is GPL-2.0, its files say "academic interest and personal use only" (`docs/THIRD-PARTY.md`); [c-ports](https://github.com/ogdenpm/c-ports) is a submodule, its source also in the `dvi-source` ZIP |
| CP/M 2.2, CP/M 3 and MP/M II | Digital Research's, redistributed under the right to use, distribute and modify CP/M and its derivatives that DRDOS, Inc. stated in 2022, widening Lineo's 2001 grant to The Unofficial CP/M Web Site; CP/M built from DRI's sources (`lib/dri-cpm`), MP/M II as z80pack's picosim ships it |
| MLOAD, WordMaster (on `CPM22`, `CPM32`) | NightOwl Software's MLOAD, freely distributed; MicroPro's WordMaster 1.07A, no license comes with it (`docs/THIRD-PARTY.md`) |
| the Z80 exercisers | Frank D. Cringle's, GPL-2.0 or later (their sources are on the same disk image) |

`THIRD-PARTY.md` in the release ZIPs lists every third-party component in
the firmware with its license, and `licenses/` holds the texts: the
terminal's ZIP all of them, each other machine's those of what its firmware
holds; the TRS-80's also has the ROMs' notes, as `licenses/TRS-80-ROMs.txt`,
`licenses/TRS-80-ROM-set.txt` and `licenses/TRS-80-Diagnostic.txt`.

## Vintage software, and how to have something removed

Most of the vintage software included (on the
[built-in disks](../cpm/drives.md#the-built-in-disks)) is considered
abandonware at this time. If there is something in the archive that you own
and wish to see removed, please reach out to us to get it removed:
[open an issue](https://github.com/The-Next-Bug/dvi-feather-terminal/issues).

## The WiFi modem's firmware

The release's `dvi-modem-<version>.zip` is a program of its own, the
[WiFi modem](../terminal/wifi-modem.md)'s firmware: our build of Zimodem
(`lib/zimodem`, `scripts/build-zimodem.sh`; [our fork](https://github.com/arlaneenalra/Zimodem/tree/frankless-build) of
[the original](https://github.com/bozimmerman/Zimodem)). It has its own licenses, in `esp12f/licenses/`,
and its sources in `dvi-source-<version>.zip`, `modem/esp12f/`: Zimodem's at the commit built and
the ESP8266 core's release archive, the LGPL part's complete source:

| Component | License |
|---|---|
| Zimodem (Bo Zimmerman; our fork) | Apache-2.0, with its NOTICE |
| ESP8266 core for Arduino 2.7.4 | LGPL-2.1, linked statically; rebuild and relink with `scripts/build-zimodem.sh` |
| Espressif's ESP8266 NONOS SDK | Espressif MIT License, for the ESP8266 only |
| lwIP | BSD-3-Clause |
| umm_malloc, SPIFFS | MIT |
| eboot (the boot loader) | BSD-3-Clause |
| newlib, libgcc, libstdc++ | BSD-style; GPL-3.0 with the GCC Runtime Library Exception |

The XH-C3F's build in `xhc3f/` (an ESP32-C3) is Zimodem on the
ESP32 Arduino core and Espressif's ESP-IDF, with its own `licenses/`, and
its sources in `dvi-source`'s `modem/xhc3f/`: Zimodem's, and the core's LGPL part (its release archive
without the precompiled ESP-IDF libraries):

| Component | License |
|---|---|
| Zimodem (Bo Zimmerman; our fork), with its libssh2 (SSH) | Apache-2.0, with its NOTICE; libssh2 BSD-3-Clause |
| ESP32 core for Arduino 2.0.17 | LGPL-2.1, linked statically; rebuild and relink with `scripts/build-zimodem.sh` |
| ESP-IDF 4.4.7 (Espressif), with Mbed TLS | Apache-2.0; its `COPYRIGHT.rst` lists the parts under other licenses |
| FreeRTOS, SPIFFS, cJSON, nghttp2 | MIT |
| lwIP | BSD-3-Clause |
| wpa_supplicant, protobuf-c, FatFs | BSD-style (FatFs: ChaN's) |
| newlib, libgcc, libstdc++ | BSD-style; GPL-3.0 with the GCC Runtime Library Exception |

`THIRD-PARTY.md`'s "WiFi modem firmware" section has the details.
