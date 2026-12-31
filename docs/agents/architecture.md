# Architecture

Moved from `CLAUDE.md`, which says when to read this.

## Overview

A VT100 serial terminal with DVI output on the RP2350 (RP2040 support was
dropped: out of SRAM). 800x600p60 (default, bd n0u), 1024x600p60 or one of
four PC/CEA modes by the Display setting; 80 or 132 columns (80 only in
those four) x 24 rows plus a status line. A second mode
turns the screen and keyboard into the console of a Z80 CP/M machine
(z80pack picosim-compatible). Read the guide's `hacking/how-it-works.md`
and `hacking/source-map.md` first; this section is what they leave out.

## Layout

- Libraries live under `src/<name>/`, each a static `dvt_<name>` with its
  own CMakeLists.txt, listed in `src/CMakeLists.txt`. Public headers sit
  next to the sources; a header only the library's own files share is
  `<name>_internal.h` (bios-ui's: `bios_internal.h`). Types go in
  headers, not .c files (user, 2026-12-16); macros more than one file
  needs (`COUNT`) are `src/common/dvt_macros.h`'s, never defined again.
- **Portable** (host-tested, no pico-sdk includes): common, clock, rtc's
  `dvt_rtc_chips`, screen, term, render, gfx, input, settings, runner, machine (+
  `dvt_z80pack`), trs80 (+ `dvt_trs80_z80pack`), disks, bios-ui (`dvt_bios_ui`), ui, sound, printer, modem. **RP2350 only**
  (under `if(DVT_FIRMWARE)`): board, platform, usb, storage, video, system
  (the start-up every program calls), rtc's
  `dvt_rtc`. RP2350 libraries link only the SDK's `*_headers` targets;
  only programs link SDK libraries.
- `cmake/dvt.cmake`: `dvt_compile_options` (firmware: -ffunction-sections
  -fdata-sections, without which --gc-sections keeps dead code in SRAM;
  tests: sanitizers and -Werror). `cmake/program.cmake`:
  `dvt_program(<target> SOURCES ... [COLD_CODE] [STDIO_UART] [CARD_NAME n]
  [REQUIRES PSRAM] [EXTRA])`; the build writes `build/<target>/programs.txt`
  for build.sh, which runs `scripts/check_sram_only.py` on each program.
- Programs: `apps/terminal/` (the firmware: `main.c` start-up and main
  loop, `*_glue.c` connecting libraries to the platform, `terminal.h`),
  `apps/keyview/` (key events on screen; not packaged), `apps/gfxtest/` (guest video
  test pages, src/gfx's composers; not
  packaged), `apps/trs80/` (the TRS-80: LDOS and LS-DOS boot; packaged on
  its own, bd k3o.11.2), `apps/demobox/` (a made-up machine in the shell: disks, ROM,
  reset; `demobox.c` is portable and tested; not packaged), `apps/mactrial/`
  (Musashi's 68020 timed on a PSRAM board, bd isx.1; not packaged),
  `apps/mac/` (a Macintosh LC in the shell, bd isx.4: `maclc.c` portable,
  in the harness; `main.c`, with letni-pc's `stage.c`; packaged on its own, bd isx.10),
  `apps/hstx_test/`. package.sh
  packages, in a ZIP of its own each (binaries, licenses, `docs/FLASHING.txt`,
  `docs/TRS80.txt`, `docs/LETNI-PC.txt`, `docs/MAC.txt`), the terminal, the TRS-80, letni-pc (`apps/letni-pc/`) and the Macintosh (`apps/mac/`; both PSRAM
  boards); and `dvi-modem`, `dvi-guide` and `dvi-source` (user, 2026-12-31).
- FatFs is the `fatfs` target (`lib/fatfs.cmake`, R0.16 with its patches 1 and 2, vendored; its
  `ffconf.h` has CRLF line endings: edit it byte-wise). Host tests use
  `test/diskio_ram.c` for volumes 0 (SD) and 1 (USB stick).
  `sdcard.c` keeps a CMD25 open while writes follow in sequence (bd dlu);
  every other access must end it first (`stream_end`; `test_sdcard`).
- `lib/`: pico-sdk, tinyusb (pinned upstream master 719252a00, newer than
  the SDK's: our RP2350 host fixes went in as #4458), zimodem (the user's
  fork; all work goes into its branch dvi-feather-terminal-main, which the submodule
  follows; `upstream-*` there are patches to offer upstream, `docs/upstream/`: user,
  2026-12-31), c-ports and trs80-diagnosticrom (GPL-2.0)
  are submodules, in the release's `dvi-source` at their commits (user,
  2026-12-19); z80pack (MIT,
  `UPSTREAM.md` lists our local changes), dri-cpm, intel80tools, f83,
  wordstar, misosys, lsdos-src (LS-DOS 6.3.1's source, built by tools/lsdos.py), trs80-roms,
  fatfs are vendored.

## Cores and timing

- **Core 1** does only video: it composes RGB565 scanlines from
  pre-rendered bit rows (`raster_compose`) into a ring of line buffers
  ahead of the HSTX DMA, whose interrupt is also on core 1. It must never
  touch flash or `const` data (which lands in flash): its code is
  `__not_in_flash_func`, its data non-const; its helpers use ternaries,
  not switch tables (GCC's CSWTCH tables; check the .dis). A late line
  shows stale pixels (`video_stats().late`), it does not break sync.
  About 49% of a line at 1024x600, peaks 59% at 132 columns. A guest
  (`video_set_guest`, bd c0e.4) composes its lines itself from its video
  memory (src/gfx), the screen's rows only where `video_set_text_rows`
  says; composers are called through a pointer, so each is a `root` in
  the program's sram_check.txt.
- **Text renderers**: video.c is the engine; the screen's rows are drawn
  by one of two object libraries (`src/video/video_internal.h`), chosen
  by `dvt_program`: `video_raster.c` (raster.c, 113 KB, every layout and
  132 columns: terminal, TRS-80, keyview) or, with `TEXT_CELLS`,
  `video_cells.c` (`src/render/textcells.c` through `gfx_cells_line`, 80
  columns, bold emboldened, ~20 KB: letni-pc, bd adn.20). The logo's
  memory is the renderer's (`video_text_lend`: the raster's rows, or a
  20 KB buffer `--gc-sections` drops when unused). The harness's
  `cellshot` draws set-up through cells.
- **Core 0** runs the main loop: UART RX ring -> telnet filter -> vtparse
  -> term -> dirty lines rendered (`video_update`) -> USB host poll
  -> in CP/M mode the Z80 through the runner (`machines.md`), by default free
  running in 10 ms slices (new core 0 work costs Z80 speed). Its stack is 2 KB: big
  scratch arrays are static. (Scratch Y below it is empty, so 4 KB before
  it hits anything; main + set-up drawn from the main loop take ~2.5 KB,
  installing disks from it ~3 KB.)
- Video modes have IDs (`src/video/video_mode.h`), all in the Display
  setting (and hstx_test's keys 1-6, gfxtest's M): 640x480, 720x400,
  720x480 and 720x576 have 80 columns of 8x16 only and no logo, text rows
  `text_row_height()` high. `video_set_mode` changes mode while running:
  core 1 stops the output and waits while core 0 retunes PLL_SYS and
  renders everything again.
- Clocks: clk_sys 384 MHz from PLL_USB (`BOARD_SYS_KHZ`, multiple of 48
  MHz; the Feathers too since 2026-12-22, after 336: two hard-faulted at
  random at 400 MHz); PLL_SYS 440/400 MHz feeds only clk_hstx (5 x the
  pixel clock).
- Core voltage (`BOARD_CORE_MV`): 1.30 V, and 1.35 V on the PSRAM boards
  (user, 2026-12-28, who otherwise prefers a lower clock to more voltage):
  at 1.30 V core 1 faulted in letni-pc on the frankless, with some code
  layouts only. A fault that comes and goes with unrelated changes: suspect
  this margin (`docs/ideas/pc-video-loss/`, with a patch that reports it).

## Code in SRAM, and what may stay in flash

- Everything runs from SRAM (`COPY_TO_RAM`, must stay ON): the boot XIP
  setup assumes clk_sys <= 150 MHz.
- Cold code is the exception: `ld/section_copy_to_ram_rodata.incl` keeps
  whole objects' .text/.rodata in flash, run through XIP at 50 MHz (frankless: 96) after
  `nvflash_retime()` (FatFs, parts of TinyUSB, set-up and the rest of src/ui,
  settings, status.c, telnet, the modem code, ...). A program's own cold
  objects go in `apps/<name>/ld/program_cold.incl`. Patterns name
  `*libdvt_<name>.a:<file>.c.o`; one that places nothing (a renamed file)
  fails the build.
- A cold object may keep a few functions in SRAM with
  `__not_in_flash_func` (its `.time_critical` section is not matched):
  `src/usb/usbkbd.c` keeps `usbkbd_poll`'s pass and the text log TinyUSB's
  interrupt writes to; `src/render/splash.c` keeps core 1's
  `splash_compose`. Portable libraries take the macro from `dvt_macros.h`
  (the SDK's section on the device, nothing on the host). A cold static
  function they call must be `noinline`, or GCC copies it into them;
  check with `nm`. A pattern whose object left no `.text`/`.rodata` in
  SRAM (all pinned or dropped by `--gc-sections`) is no error.
- Or the other way round: an object stays in SRAM but for its functions
  marked `__cold__` (`.text.unlikely.*`), placed in flash by a pattern, as
  `ide.c`'s ATAPI commands. letni-pc's CPU (`lib/tiny386`) is ready for the
  same (`COLD_CODE`, `COLD` in `i386ins.def`), but is all in SRAM
  (`I386_NO_COLD`; `UPSTREAM.md` there).
- Cold data can go to the PSRAM on the PSRAM boards: `DVT_PSRAM_BSS(group)`
  (`dvt_macros.h`; SRAM elsewhere and on the host), zeroed by
  `extram_clear` after `nvflash_retime`. Core 0's cold code only:
  `check_sram_only.py` flags PSRAM addresses in the same roots as flash
  ones.
- Nothing may run from flash on core 1, between `video_init` and
  `nvflash_retime`, while flash is erased/programmed, or in the firmware
  update's final copy. `scripts/check_sram_only.py` (run by build.sh)
  follows those call trees in the .dis and fails on flash code or
  0x10xxxxxx literals; each program's roots are in
  `apps/<name>/sram_check.txt`. When moving an object to flash, check it
  is reached by none of those.
- `video_set_idle(fn)`: core 1 calls `fn` while no line is due; letni-pc
  fetches its picture's next lines there (a DMA channel reads the PSRAM for
  core 1, `pc.md`) and plays its OPL2, a sample a call (`src/sound/fm.c`, bd adn.6.2;
  `LETNIPC_FM_CORE1=0`: in core 0's main loop). `fn` is a root of its own in
  the program's `sram_check.txt`: the check cannot follow the pointer.
- Hot paths stay in SRAM: the Z80 core, machine.c's code, term, vtparse,
  raster, video, screen, sdcard, drives, serial, hcd_rp2040, the audio
  IRQ and dvt_sound (rendered inside it; not its tunes).
