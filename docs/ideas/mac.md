# A classic Macintosh: what it would take

Status, 2026-12-30: a color Mac LC (68020) runs, `apps/mac` and `src/mac`
(the guide's `mac/`; bd epic isx has the work), not the Plus this study
favors. An LC II (68030) is to follow (bd isx.8). Route B, a Basilisk-style
Mac, is not being built: [what it would be](#route-b-for-reference) is kept
here. What follows is the study of 2026-12-21, unchanged but for that section
and the end. Speculation and prior art only (user, 2026-12-21). Where it
fits: [multi-firmware.md](multi-firmware.md). Speeds are estimates unless
they say measured, and the measured ones are other people's, on other
boards: measure again before relying on them. The machines' specifications
below are from memory unless a source is given; check them before
building.

In short: a Mac Plus or SE is clearly worth it; an SE/30 is marginal as
real hardware, but a Basilisk-style 68030 Mac runs System 7.5 at about
SE/30 speed on an RP2350 today (fruitjam-mac-IIpi, measured); a real IIci
is out of reach. PSRAM boards only (frankless, the PSRAM Feathers): the
Mac's RAM goes in PSRAM.

## Which machine

The user would like something close to a IIci, Mac SE or SE/30.

| | CPU | RAM | ROM | Screen | Other | Speed needed |
|---|---|---|---|---|---|---|
| Plus | 68000, 7.83 MHz | 1-4 MB | 128 KB | 512x342, 1 bpp | SCSI (5380), IWM floppy, Plus keyboard, VIA, SCC | about 1 MIPS (0.6-0.7 by fruitjam-mac-IIpi's PERF.md; "about 1 MIPS for an about 8MHz 68000", Evans) |
| SE | 68000, 7.83 MHz | 1-4 MB | 256 KB | 512x342, 1 bpp | ADB, SWIM (FDHD SE), SCSI, a PDS slot, sound from a buffer in RAM | about 1 MIPS |
| SE/30 | 68030, 15.67 MHz, 68882 FPU | 1-128 MB | 256 KB | 512x342, 1 bpp | ADB, SWIM, SCSI, Apple Sound Chip, 030 PDS slot | about 4 MIPS (estimated: the IIci's 6.3 scaled by clock) |
| IIsi | 68030, 20 MHz, no FPU | 1-17 MB | 512 KB | built-in video, to 640x480 x 8 bpp | ADB, SCSI, one slot | between the SE/30 and IIci |
| IIci | 68030, 25 MHz, 68882 FPU | 1-128 MB | 512 KB | built-in video (RBV) in main RAM, to 640x480 x 8 bpp | 3 NuBus slots, a cache slot | 6.3 MIPS ([Low End Mac](https://lowendmac.com/benchmarks/iici.shtml)) |

The ROMs are Apple's and there is no free replacement: as the TRS-80's
originals, the user puts them on the card (ROM slots). Nothing of Apple's
goes into the repository or the release (fruitjam-mac-IIpi does the same).

## Prior art

| | What | License | For us |
|---|---|---|---|
| [umac](https://github.com/evansm7/umac) / [pico-mac](https://github.com/evansm7/pico-mac) (Matt Evans) | Mac 128K with the Plus ROM on the RP2040 (["MicroMac"](https://axio.ms/projects/2024/06/16/MicroMac.html)): Musashi, its jump table in flash, the disassembler and cycle tables left out, the 200 hot opcode handlers (98% of execution, 89% for the top 100) in SRAM (about 17 KB); the floppy as a paravirtual driver in place of the IWM's (Basilisk-style); the disk image in flash. 300 KIPS at first, about 1.4 MIPS after, at 125 MHz | MIT (Matt Evans' copyright in fruitjam-mac-IIpi's LICENSE) | The base for a Plus/SE |
| pico-mac forks: [jepler's](https://gitea.unpythonic.net/jepler/pico-mac/raw/branch/main/README.md) for Adafruit's [Fruit Jam](https://learn.adafruit.com/fruit-jam-mac-emulator?view=all), Retro-Theory's | RP2350: HSTX DVI at 512x342 or 640x480, PIO USB, PSRAM (to 4 MB reported), sound; System 2 to 7.5.5. "overclocking to 264MHz is known to be incompatible with psram" | MIT | Our hardware, nearly |
| [fruitjam-mac-IIpi](https://github.com/sixvolts/fruitjam-mac-IIpi) (sixvolts) | A Mac IIsi with 8 MB on the Fruit Jam (RP2350B, 8 MB PSRAM): System 7.1 and 7.5.3, 256 colors at 640x480, sound, CD-ROM images. Details below | GPLv2 or later as a whole (Basilisk II inside); its own and pico-mac's parts MIT | The proof that a 68030 Mac runs on an RP2350, and its speed work |
| [Musashi](https://github.com/kstenerud/Musashi) (Karl Stenerud) | A C interpreter for the 68000 to 68040, the 68030 included; MAME's 68k core descends from it, with 68030 PMMU support | MIT-style (fruitjam-mac-IIpi's THIRD-PARTY.md; check its own file) | The CPU core |
| [Moira](https://dirkwhoffmann.github.io/Moira/) (Dirk Hoffmann, vAmiga's) | C++ 68000 to 68020 | MIT | No 68030, no MMU: not for an SE/30 |
| [Snow](https://github.com/twvd/snow) (twvd) | A hardware-level emulator of the 128K to the SE/30, IIx and IIcx, in Rust, for desktops | MIT | The reference for how SE/30 hardware behaves (its code as a reference only, credited) |
| [Basilisk II on the ESP32-P4](https://hackaday.com/2026/01/11/a-much-faster-mac-on-a-microcontroller/) (Amcchord, M5Stack Tab5) | A 68040 Mac to Mac OS 8.1, up to 16 MB, about 2-3 MIPS ([Tom's Hardware](https://www.tomshardware.com/software/macos/retro-apple-emulator-ported-to-usd60-esp32-microcontroller-powered-touchscreen-tablet-supports-mac-os8-1-and-a-virtual-mc68040-cpu-in-major-emulation-leap)) | GPL | A microcontroller with PSRAM at a clock like ours |
| [Mini vMac](https://www.gryphel.com/c/minivmac/license.html), [Basilisk II](https://basilisk.cebix.net/) | The established emulators (Mini vMac's CPU code is UAE's, after vMac) | GPLv2 | Not to be taken: the platform is MIT |

Also: [Hackster on pico-mac on the Pico 2](https://www.hackster.io/news/pining-for-simpler-days-pico-micro-mac-turns-your-raspberry-pi-pico-2-into-the-worst-macintosh-9235ef72e822),
[68kMLA's "More pico-mac stuff"](https://68kmla.org/bb/threads/more-pico-mac-stuff.48673/post-550038),
[Low End Mac's SE/30 benchmarks](https://lowendmac.com/2000/mac-se30-benchmarks/).

### fruitjam-mac-IIpi, in detail

Read 2026-12-21 (README, docs/PERF.md, docs/PLAN-030.md, THIRD-PARTY.md,
LICENSE); 14 commits, its last logged work 2026-11-14.

- **Machine:** a Mac IIsi (its FPU-less ROM: the IIci's needed an FPU to
  boot under Basilisk II), Musashi in 68030 mode, **no MMU and no FPU**;
  SANE (`_FP68K`) native ARM code. The user's ROM (checksum 36B7FB6C),
  patched by a script, in flash.
- **No hardware emulated:** no VIA, SCC, SCSI, SWIM or ASC. The Mac's
  drivers are Basilisk II's (EMUL_OP): raw HFS disk images on the SD card
  (found at start only), CD-ROM images, sound at 22 kHz, USB keyboard and
  mouse as ADB through an `_EgretDispatch` driver, the clock and PRAM in
  files. No floppy, serial port, printing or network.
- **Clocks:** 288 MHz at 1.25 V by default (264 MHz at 1.20 V as an
  option), PSRAM at 144 MHz (rated 133), flash at 96 MHz.
- **Speed, measured:** idle Finder 3.36 MIPS (median), later 3.67-4.00;
  its benchmark 2.85, later 4.13 MIPS ("About Classic II speed"); boot to
  the Finder about 55 s. MIPS are cycles/8, which the author says read
  about 7% high. The XIP cache's hit rate 99.8% after the SRAM work.
- **How:** the 68030 runs on core 1; core 0 does the HSTX line
  conversion, USB host and I2S sound. m68k_execute, the opcode table and
  about 248 hot handlers in SRAM; inline RAM/ROM fast paths; the CPU's
  state in global registers; A-traps, SANE and QuickDraw blits native;
  PSRAM read by 16/32-bit loads with a byte swap.
- **Video:** 640x480 at 60 Hz; 256 colors from a 300 KB frame buffer in
  SRAM through the Mac's palette into a ring of 16 RGB565 lines; 16 colors
  or 1 bpp (37.5 KB) too.

## Is the CPU fast enough?

| | Host | Mac RAM in | MIPS |
|---|---|---|---|
| MicroMac | RP2040, 125 MHz | SRAM | about 1.4 (measured) |
| fruitjam-mac-IIpi | RP2350, 264-288 MHz | PSRAM, 8 MB | 3.4-4.1 (measured) |
| Basilisk II, Tab5 | ESP32-P4, 400 MHz | PSRAM | 2-3 (reported) |
| Ours | RP2350, 384 MHz, 1.30 V | PSRAM | 4.5-5.5 by scaling IIpi's by clock, if our PSRAM keeps up (estimate) |

Against that:

- **Plus/SE (about 1 MIPS):** comfortable, room for a turbo setting as the
  TRS-80's.
- **A real SE/30 (about 4 MIPS):** marginal. The 030 Macs' ROM sets up the
  MMU, so every access goes through an emulated MMU (its ATC lookups), and
  the 68882 is done in software doubles (the M33's FPU is single
  precision): fine for the system, slow for FPU-heavy programs.
- **A Basilisk-style 68030 Mac:** about SE/30 speed now, more at our
  clock; nothing that needs an MMU or FPU runs.
- **A real IIci (6.3 MIPS):** a third to a half of its speed; and its
  8 bpp screen (307 KB) does not fit our SRAM.

Ours loses some of that: core 1 does only video here, so the 68k shares
core 0 with USB and the shell, as the TRS-80's Z80 does; IIpi gives it a
core to itself.

## SRAM

- **The picture:** 512x342 at 1 bpp is 22 KB (the Plus, SE and SE/30),
  640x480 at 1 bpp 38 KB, at 4 bpp 154 KB, at 8 bpp 307 KB. The Mac's
  screen is in its RAM, which is in PSRAM, where core 1 never reads: the
  CPU's writes to the screen's range are also written to a copy in SRAM
  (one compare on the write path).
- **The platform's share:** keyview, our smallest program with the shared
  set-up, ends at 0x2003b004 (about 236 KB, with the terminal's 85 KB
  raster). 256 colors (IIpi's 300 KB) does not fit beside it; 16 colors or
  1 bpp does.
- **Musashi's table:** 65536 opcodes x a 4-byte pointer is 256 KB. pico-mac
  keeps it in flash; IIpi builds it at run time in SRAM. Ours: 16-bit
  handler numbers (128 KB), a two-level decode, or flash and its cache
  misses. Measure.
- **Hot code:** the 200-250 hottest handlers in SRAM (17 KB in pico-mac).

## Two routes

| | A. Hardware-level Plus/SE, then SE/30 | B. Basilisk-style 68030 (as IIpi) |
|---|---|---|
| Base | umac, Musashi (MIT); Snow as the reference | pico-mac + Basilisk II's drivers (GPLv2) |
| Speed | Plus/SE comfortable; SE/30 marginal (MMU) | About SE/30 speed now |
| Runs | The real machine: floppies, serial port, SCSI, its ROM's own drivers | System 7.5 in color; nothing that needs an MMU or FPU; no serial port or floppy |
| Our rules | MIT, as the platform | A GPL program in the release: the user's decision |

A first, with IIpi's MIT speed work (the hot handlers in SRAM, the PSRAM
access, the native traps where they are ours) from the start; B kept as an
option for "System 7 in color" if a GPL program is acceptable.

## Route B, for reference

Was bd isx.9, closed 2026-12-30 (user): the LC does what it was the fallback
for, System 7 in color, without GPL code. Kept in case it is wanted again.

**What it is.** A Mac that is not emulated as hardware, as
[fruitjam-mac-IIpi](#fruitjam-mac-iipi-in-detail) does it: a Mac IIsi's ROM,
patched, on Musashi's 68030 without MMU and FPU. Where the ROM would talk to
a VIA, SCC, SCSI or sound chip, the patches call Basilisk II's replacement
drivers (its EMUL_OP opcodes), which work on whole blocks, samples and key
events.

| | Route B | Our LC |
|---|---|---|
| CPU | 68030, no MMU or FPU | 68020 |
| Speed | 2.85 to 4.13 MIPS in its author's benchmark, at 264-288 MHz | about 3 MIPS in `mactrial`, at 384 MHz |
| Memory | 8 MB | 6 MB |
| Disks | raw HFS images and CDs, found at start only; no floppies | whole SCSI disks, CDs, floppies, changed while it runs |
| Serial, AppleTalk | none | the modem port, or LocalTalk over WiFi |
| ROM | the IIsi's (checksum 36B7FB6C), patched by a script | the LC's, as it is |
| License | GPLv2 or later as a whole | MIT |

**What it could still give:** a 68030 for software that asks for one (but
none that needs its MMU), and time saved by not emulating chips. The LC II
gives the first without the GPL.

**What it would take:**

- **The user's decision on a GPL program.** Basilisk II's drivers make the
  whole of that firmware GPLv2 or later. It would be a program of its own, its
  source in the release under that license, sharing only MIT code with the others.
- **The picture.** IIpi's 256-color frame buffer is 300 KB of SRAM and does not
  fit beside the platform. `src/mac`'s way, the picture in the PSRAM and read
  by DMA ahead of core 1, would do instead.
- **The CPU on core 0.** IIpi gives the 68030 core 1; here that is the video's.
- **The ROM's patches**, made for the IIsi's ROM only, on the board or by a
  script the user runs: a patched ROM cannot be published.

Nothing of umac's `disc.c` and `sonydrv.S` may be taken for the MIT programs
either: they are Basilisk II's.

## What the platform has, and lacks

- **Has:** the runner (P7: real-speed slices, timed events), disk images
  through dvt_disks (P8: SCSI hard disks of hundreds of MB with fast seek;
  800 KB and 1.4 MB floppies), sound as a timed stream (P9: the SE's
  buffer, the ASC), key events (P6), runtime video modes (P5: 640x480 for
  512x342 1:1), the shell, ROM slots, the shared set-up (a Machine tab, the
  Storage and Line widgets), the settings store (PRAM as a machine
  section), the RTC (the Mac's clock), the line (the SCC's serial port to
  the serial port or the WiFi modem, as the TRS-80's RS-232).
- **Lacks:** the USB mouse (bd c0e.11, P11), which the Mac cannot do
  without; the 512x342 picture scaled into 1024x600 (2x across, 1.75 down,
  uneven) or 800x600.

## The work, in order

As planned on 2026-12-21; the beads under epic isx have what became of it:

1. A trial: Musashi on the RP2350 in our firmware (from demobox), its
   table and hot handlers in SRAM, a 4 MB RAM in PSRAM, video running:
   MIPS, SRAM cost, our PSRAM's speed. Check Musashi's and umac's license
   files.
2. The Plus/SE machine, portable and host-tested: VIA, SCC, SCSI (5380),
   the floppy (paravirtual first, as umac's), the keyboard (Plus) or ADB
   (SE), RTC and PRAM, the screen and sound buffers; System 6 booting in
   the harness.
3. Its disk images: SCSI hard disks and floppies through dvt_disks.
4. The program (`apps/mac`): the picture copied to SRAM, the keyboard,
   set-up's Machine tab, ROM slots, Storage.
5. The mouse, on c0e.11.
6. Sound: the SE's buffer through P9.
7. The serial ports: the SCC on the line (the modem, the printer).
8. The SE/30: Musashi's 68030 with the MMU and FPU, the ASC, Snow as the
   reference. Measure before committing to it.
9. Route B, if the user takes a GPL program: a Basilisk-style 68030 Mac (not
   taken: [above](#route-b-for-reference)).
10. The guide and the release.
