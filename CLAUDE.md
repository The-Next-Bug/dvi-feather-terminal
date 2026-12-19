# Project Instructions for AI Agents

This file provides instructions and context for AI coding agents working on this project.

<!-- BEGIN BEADS INTEGRATION v:1 profile:minimal hash:6ffdf896 -->
## Beads Issue Tracker

This project uses **bd (beads)** for issue tracking. Run `bd prime` to see full workflow context and commands.

### Quick Reference

```bash
bd ready              # Find available work
bd show <id>          # View issue details
bd update <id> --claim  # Claim work
bd close <id>         # Complete work
```

### Rules

- Use `bd` for ALL task tracking — do NOT use TodoWrite, TaskCreate, or markdown TODO lists
- Run `bd prime` for detailed command reference and session close protocol
- Use `bd remember` for durable project facts — not per-tool memory files, which fragment across accounts; keep per-operator preferences in your harness's own memory

**Architecture in one line:** issues live in a local Dolt DB; sync uses `refs/dolt/data` on your git remote; `.beads/issues.jsonl` is a passive export. See https://github.com/gastownhall/beads/blob/main/docs/core-concepts/sync-concepts.md for details and anti-patterns.

## Agent Context Profiles

The managed Beads block is task-tracking guidance, not permission to override repository, user, or orchestrator instructions.

- **Conservative (default)**: Use `bd` for task tracking. Do not run git commits, git pushes, or Dolt remote sync unless explicitly asked. At handoff, report changed files, validation, and suggested next commands.
- **Minimal**: Keep tool instruction files as pointers to `bd prime`; use the same conservative git policy unless active instructions say otherwise.
- **Team-maintainer**: Only when the repository explicitly opts in, agents may close beads, run quality gates, commit, and push as part of session close. A current "do not commit" or "do not push" instruction still wins.

## Session Completion

This protocol applies when ending a Beads implementation workflow. It is subordinate to explicit user, repository, and orchestrator instructions.

1. **File issues for remaining work** - Create beads for anything that needs follow-up
2. **Run quality gates** (if code changed) - Tests, linters, builds
3. **Update issue status** - Close finished work, update in-progress items
4. **Handle git/sync by active profile**:
   ```bash
   # Conservative/minimal/default: report status and proposed commands; wait for approval.
   git status

   # Team-maintainer opt-in only, unless current instructions forbid it:
   git pull --rebase
   bd dolt push
   git push
   git status
   ```
5. **Hand off** - Summarize changes, validation, issue status, and any blocked sync/commit/push step

**Critical rules:**
- Explicit user or orchestrator instructions override this Beads block.
- Do not commit or push without clear authority from the active profile or the current user request.
- If a required sync or push is blocked, stop and report the exact command and error.
<!-- END BEADS INTEGRATION -->


## Build & Test

Everything installs under `.toolchain/` (git-ignored); there is no system
CMake or Arm GCC on the dev host. Use the scripts:

```bash
git submodule update --init   # lib/pico-sdk (2.3.1), lib/tinyusb, lib/zimodem, lib/c-ports, lib/trs80-diagnosticrom; not pico-sdk's own submodules
scripts/setup-toolchain.sh    # pinned CMake, Arm GNU Toolchain, picotool, clang-tidy, mdBook (versions in toolchain.env)
scripts/test.sh               # host unit tests (gcc + ASan/UBSan, ctest in build/test)
scripts/build.sh              # TARGET=<boards/NAME.h> (default pico2-dvi-sock) -> build/<target>/dvi_terminal.uf2
scripts/harness.sh SCRIPT     # a machine in the shell run by a script (test/harness), its pictures as PNG
scripts/lint.sh               # clang-tidy over build/test and build/$TARGET (build both first)
scripts/docs.sh               # the user guide (mdBook) -> build/docs/html
scripts/package.sh            # every built target -> dist/dvi-terminal-<describe>.zip, dvi-trs80-<describe>.zip (needs docs.sh)
scripts/all.sh                # everything CI does: disks, tests, every board, lint, docs, package
scripts/disks.sh              # only the built-in CP/M disk images -> build/disks/generated
scripts/build-zimodem.sh      # the WiFi modem's firmware (MODULE=xhc3f for the ESP32-C3 module)
```

**Before handing work back, always run `scripts/test.sh`, a firmware build
and `scripts/lint.sh`.** Hardware checks are done by the user: no board is
attached to the dev host, and Docker cannot simulate CI.

Useful knobs:

- `CPU_TESTS=1 scripts/test.sh` adds the Z80 exercisers (~3 min);
  `ALONE_TESTS=1` also runs every test on its own (`test/test_alone.sh`,
  minutes; CI does). Every test must pass alone.
- `TEST_ONLY=mpm ./build/test/test_machine` runs tests whose names contain
  a word (comma list); `TEST_ONLY==test_wordstar` exactly one;
  `TEST_LIST=1` lists them (test/test.h).
- `PROGRAMS="keyview"` builds only the named programs; gfxtest and
  demobox are extras, built only when named (keyview is built by default
  while it is set-up's test bed, user 2026-12-17). `EXPERIMENTAL=1` is
  needed for `boards/experimental/`. Other CMake options go through `CMAKE_ARGS`.
- `DISKIMG_DIR=build/disks/generated` lets test.sh/build.sh skip the
  whole CP/M chain. A stale directory makes test_machine hang (sysgen,
  copysys): run `scripts/disks.sh` again.
- `ZIMODEM=1 scripts/all.sh` adds both modems' firmware; `NO_PACKAGE=1`
  stops after the guide.

Lint: `.clang-tidy` enables only readability-braces-around-statements, as
an error: every if/else/for/while/do body is a `{ }` block (`else if`
allowed). clang-tidy sees code under `#if` only as each build configures
it, so lint both build/test and the board you changed.

The user guide is `docs/guide/` (mdBook; one page per feature, each naming
the sources it documents; `hacking/source-map.md` maps libraries to
pages). **A user-visible change updates its page.** Its parts keep the
platform apart from the machines (user, 2026-12-15): `start/` and
`platform/` are what every firmware shares (keyboard, card and sticks, the
serial port's and the WiFi modem's wiring, the drives, ROMs, updates,
troubleshooting); the Machines part has a chapter per machine. The
terminal is part of the Z80 CP/M machine's (its console; terminal mode is
that console on its own): its pages stay in `terminal/` but are listed in
that chapter, beside `cpm/` (with `cpm/reference/` for the programming
interfaces, the escape sequences included); `trs80/` is the TRS-80's. A
machine's page links to the platform's rather than repeating it, and
wiring goes on the platform's pages. Generated parts
(screenshots from `docs/guide/gen/docgen.c`, board
pin tables from `gen_tables.py`) are made by scripts/docs.sh;
`checklinks.py` fails the build on a broken link. The README is a short
overview that links into `docs/guide/src/` (user, 2026-12-15): details go
in the guide, not the README; keep its links to guide pages valid.

## Boards

A board is `boards/<target>.h`: a pico-sdk board header plus every pin the
firmware uses (`BOARD_*` macros; the commented template is
`boards/example.h`, and the guide's `hacking/boards.md` explains them).
`src/board/board.h` `#error`s on missing settings, wrong pin functions,
pins used twice or off the chip; `test/test_board.sh` (ctest `board`)
runs it on every header and on broken variants. Pin values must be plain
numbers (they are stringified into on-screen messages). CMake follows
only `pico_board_cmake_set` lines in the header itself, so a header
including another restates them.

| Target | Hardware |
|---|---|
| `pico2-dvi-sock` | default: Pico 2 + Pico DVI Sock; UART0 GP0/1 (+CTS/RTS GP2/3), SD SPI0 GP4-7, no RTC/DAC/PSRAM |
| `feather-rp2350-hstx` | Adafruit Feather RP2350 HSTX; clk_sys 336 MHz |
| `feather-rp2350-hstx-psram` | the same with an 8 MB PSRAM on GP8: `PSRAM_BANKS` |
| `feather-rp2350-hstx[-psram]-adalogger` | plus the Adalogger FeatherWing's PCF8523 RTC on I2C1 GP2/3, so no RTS/CTS (`BOARD_HAS_RTSCTS` 0) |
| `frankless` | the user's reworked MicroFRANK (github.com/arlaneenalra/pi-pico-boards, reworked/frankless): PSRAM banks, DS3231 RTC with 1 Hz tick, TDA1387 I2S DAC, the WiFi modem (`WIFI_MODEM`), all of GP0-23 taken |
| `experimental/microfrank`, `experimental/picotop-rev2` | from schematics only, never run; not in CI |

The user is designing a custom board. Dropped hardware (buzzer, card
detect, button, battery ADC, charger, NeoPixel) is an `#error` in
board.h; when dropping a feature, remove its HWINFO record, pin checks
and docs the same way.

## Architecture Overview

A VT100 serial terminal with DVI output on the RP2350 (RP2040 support was
dropped: out of SRAM). 800x600p60 (default, bd n0u), 1024x600p60 or one of
four PC/CEA modes by the Display setting; 80 or 132 columns (80 only in
those four) x 24 rows plus a status line. A second mode
turns the screen and keyboard into the console of a Z80 CP/M machine
(z80pack picosim-compatible). Read the guide's `hacking/how-it-works.md`
and `hacking/source-map.md` first; this section is what they leave out.

### Layout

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
  reset; `demobox.c` is portable and tested; not packaged),
  `apps/hstx_test/`. package.sh
  packages the terminal (with the guide and the source) and, in a ZIP of
  its own (binaries, licenses, `docs/TRS80.txt`), the TRS-80.
- FatFs is the `fatfs` target (`lib/fatfs.cmake`, R0.16 with its patches 1 and 2, vendored; its
  `ffconf.h` has CRLF line endings: edit it byte-wise). Host tests use
  `test/diskio_ram.c` for volumes 0 (SD) and 1 (USB stick).
  `sdcard.c` keeps a CMD25 open while writes follow in sequence (bd dlu);
  every other access must end it first (`stream_end`; `test_sdcard`).
- `lib/`: pico-sdk, tinyusb (pinned upstream master 719252a00, newer than
  the SDK's: our RP2350 host fixes went in as #4458), zimodem (the user's
  fork, branch frankless-build), c-ports and trs80-diagnosticrom (GPL-2.0)
  are submodules, in the release's source/ at their commits (user,
  2026-12-19); z80pack (MIT,
  `UPSTREAM.md` lists our local changes), dri-cpm, intel80tools, f83,
  wordstar, misosys, lsdos-src (LS-DOS 6.3.1's source, bd 9cf), trs80-roms,
  fatfs are vendored.

### Cores and timing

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
- **Core 0** runs the main loop: UART RX ring -> telnet filter -> vtparse
  -> term -> dirty lines rendered (`raster_render_line`) -> USB host poll
  -> in CP/M mode the Z80 through the runner (below), by default free
  running in 10 ms slices (new core 0 work costs Z80 speed). Its stack is 2 KB: big
  scratch arrays are static. (Scratch Y below it is empty, so 4 KB before
  it hits anything; main + set-up drawn from the main loop take ~2.5 KB,
  installing disks from it ~3 KB.)
- Video modes have IDs (`src/video/video_mode.h`), all in the Display
  setting (and hstx_test's keys 1-6, gfxtest's M): 640x480, 720x400,
  720x480 and 720x576 have 80 columns of 8x16 only and no logo, text rows
  `raster_row_height()` high. `video_set_mode` changes mode while running:
  core 1 stops the output and waits while core 0 retunes PLL_SYS and
  renders everything again.
- Clocks: clk_sys 384 MHz from PLL_USB (`BOARD_SYS_KHZ`, multiple of 48
  MHz; the Feathers 336, as two hard-faulted at random at 400 MHz) at
  1.30 V; PLL_SYS 440/400 MHz feeds only clk_hstx (5 x the pixel clock).
  The user prefers lower clocks over raising the voltage past 1.30 V.

### Code in SRAM, and what may stay in flash

- Everything runs from SRAM (`COPY_TO_RAM`, must stay ON): the boot XIP
  setup assumes clk_sys <= 150 MHz.
- Cold code is the exception: `ld/section_copy_to_ram_rodata.incl` keeps
  whole objects' .text/.rodata in flash, run through XIP at 50 MHz after
  `nvflash_retime()` (FatFs, parts of TinyUSB, set-up and the rest of src/ui,
  settings, status.c, telnet, the modem code, ...). A program's own cold
  objects go in `apps/<name>/ld/program_cold.incl`. Patterns name
  `*libdvt_<name>.a:<file>.c.o`; one that places nothing (a renamed file)
  fails the build.
- Nothing may run from flash on core 1, between `video_init` and
  `nvflash_retime`, while flash is erased/programmed, or in the firmware
  update's final copy. `scripts/check_sram_only.py` (run by build.sh)
  follows those call trees in the .dis and fails on flash code or
  0x10xxxxxx literals; each program's roots are in
  `apps/<name>/sram_check.txt`. When moving an object to flash, check it
  is reached by none of those.
- Hot paths stay in SRAM: the Z80 core, machine.c's code, term, vtparse,
  raster, video, screen, sdcard, drives, serial, hcd_rp2040, the audio
  IRQ and dvt_sound (rendered inside it; not its tunes).

### Persistent state (flash)

- **The store** (bd o62.7.3): `src/settings/settings_store.c`'s DVTB record
  of tagged sections, every firmware's, in `NVFLASH_PAIR_SETTINGS` (3),
  written only by set-up's save (and erased by its Clear all). **Section
  tags and field keys are never reused or given another meaning**
  (`machine_tag.h`, the `BIOS_*` keys in `bios_widgets.h`). `settings_t`
  (settings.h) is the runtime view every firmware reads, filled by
  `bios_store_to_settings`; a choice list set-up's widgets share with
  `settings_fields[]` is a `SETTINGS_CHOICES_*` macro there.
- **The old records are gone** (bd o62.12.4, user 2026-12-17: a clean break
  from v0.20.3): releases up to v0.20.3 saved the terminal's DVTS, gfxtest's
  GFXT and the TRS-80's TRS8 in pairs 0-2. Nothing reads or writes them;
  such a board starts as a new one (store empty: `bios_unsaved`, set-up
  first). Pairs 0-2 stay reserved, never reused; Clear all still erases
  them, as part of its one erase over every pair (no code of their own).
  `settings_t`'s order is free now; `settings_fields[]` is indexed by it (by
  `offsetof`), filled only for set-up's fixed rows and Display's
  names). Display value 2 is never a mode (the old `display_was` none).
- Flash map (4 MB boards): image from 0 (Sock ~1.56 MB; capped at 2 MB -
  36 KB by fwupdate), staging for firmware updates 0x200000-0x3f6fff,
  settings 0x3f7000-0x3fefff (`NVFLASH_PAIR_*` in nvflash.h: a pair of
  sectors each, never moved or reused): from the top the terminal's old
  DVTS (0), gfxtest's old GFXT (1), the TRS-80's old TRS8 (2), the shared
  DVTB record (3, 0x3f7000-0x3f8fff); pairs 0-2 reserved, unused (o62.12.4).
  The last sector blank (UF2's E10 workaround
  block erases it). Larger flashes: staging at half the flash, settings
  at the top. New persistent storage comes out of the image's growth room.
- `src/platform/nvflash.c`: raw erase/program with interrupts off per
  operation (no flash_safe_execute; core 1 is in RAM); afterwards
  `rom_flash_select_xip_read_mode` back to 03h at <= 50 MHz, then quad
  EBh if a read-back matches. Callers silence the audio first
  (`audio_silence`).
- Firmware identity (`src/settings/firmware_id.h`, bd c0e.2): every image
  carries name, version, board; uf2.c finds it, set-up shows it and says
  when the file is another firmware or for another board. Never change its
  layout or rename a program. A guest's own settings: a section of the
  store (its tag in `machine_tag.h`).
- Firmware update (only set-up's Exit tab, bd o62.12.6: bios-ui's
  `w_firmware.c` over `fwflow.c`, `src/platform/fwupdate.c`):
  FIRMWARE.UF2 from the card or a stick is checked (`src/settings/uf2.c`),
  staged, CRC-verified, left on the card for the next board (user,
  2026-12-15: no FIRMWARE.OLD rename), then copied over the image
  with interrupts off for good, reading nothing from the old image.

### Subsystems worth knowing before changing them

- **Terminal** (`src/term/`): term.c is the cell-level core and API;
  each personality's byte meanings live in its own file (vt100.c with its
  VT52 mode in vt52.c, adm3a.c). Changing personality resets the
  terminal. Set-up always gets VT100 ANSI keys. UTF-8
  maps code points onto existing glyphs (`unicode_table.c` is generated
  by `unicode_gen.py`, checked in, rerun by hand). The host opens set-up
  with `CSI ? 999 ~`.
- **Screen/raster**: the screen stores palette indices only. raster writes
  into the slot core 1 reads, replacing cell bits under a mask (a memset
  there blanked lines mid-render). Fonts are generated at build time
  (`font_gen.py`), live in flash, and are copied to one 24 KB SRAM pair
  on a layout change. `screen_stash_t` (main.c's `stash_buf`) holds the
  alternate screen's main screen and set-up's saved rows; at 132 columns
  set-up over the alternate screen has no room and its rows come back
  blank.
- **Keys**: `hidkeys` (boot report -> key events) -> `vtkeys` (bytes,
  repeat, F12/Pause set-up, F11 dial in terminal mode / reset in CP/M
  mode); `keyroute` splits events between a guest and its set-up (keyview's
  Ctrl+Alt+Del held 2 s). Their key decoder is bios-ui's `bios_keys.c`; Shift+Tab sends ESC [ Z only where `vtkeys_modes_t.backtab`
  asks (the shell's keys), Tab to a host. The rules for set-up screens
  (flash written only by the frame's save) are at the top of `bios.h`.
- **USB host** (`src/usb/usbkbd.c`, `src/storage/usbmsc.c`): see
  "Hardware constraints" below. Debug with set-up's USB log setting
  (0:/USBLOG.TXT gets usbkbd's events and TinyUSB's TU_LOG1 lines, so a
  temporary TU_LOG1 in lib/tinyusb is the quickest probe) and
  `src/system/crash.c` (panic, hard fault and hang reports on the
  status line via an NMI watchdog; they survive the reboot; decode PCs
  with addr2line against the same build's .elf).
- **Runner** (`src/runner`, bd c0e.7; knows no CPU, SRAM code): runs a
  machine's CPU free or at a set kHz, with timed events on the machine's
  own time (ns). It never waits: ahead of its speed or in HALT it returns
  at once, so `machine_run(us)` may return early (tests wait by time:
  `run_ms`). Behind, it catches up 20 ms at most. A port handler that may
  take long or adds an event calls `check_run` (machine.c). z80pack's own
  limiter (`f_value`) stays off.
- **Z80 machine** (`src/machine/machine.c`): z80pack's CPU state is
  globals, so only machine.c includes its headers. picosim's port map
  plus ours (drive formats 8, file transfer 10, HWINFO 12, serial rate
  14, millisecond tick 68/69, the AY on D8h/D0h); protocols are in
  `machine.h` and the guide's `cpm/reference/ports.md`. FDC I/O to a hard disk
  image is refused until the BIOS asked port 8 about that drive, so
  picosim's BIOSes cannot write over an HD as a floppy.
- **TRS-80** (`src/trs80`, bd k3o; design in `docs/ideas/trs80.md`; the
  program is `apps/trs80`): a Model 4 on a second build of z80pack's core with its own
  `sim*.h`. The core's state is globals: a program or test uses dvt_trs80
  or dvt_machine, never both (dvt_ui and dvt_disks bring dvt_machine along:
  name dvt_trs80 first). Memory is a table of 1 KB pages
  (`trs80_memory.c`; LS-DOS writes port 84h for every look at the screen:
  keep that cheap). Interrupt sources go through `trs80_int`/`trs80_nmi`
  (`trs80_internal.h`), never `int_int` itself, which is a level here. The
  real ROMs are in `lib/trs80-roms` (user, 2026-12-15: abandoned and
  widely distributed, taken down on request as the vintage disks): the
  tests use them, and the program installs them with its disks, but loads
  them from the card as any ROM (a 4P's boot ROM perhaps later). LDOS and
  LS-DOS are its built-in disks
  (`lib/misosys`, as distributed, MODELA/III too), with GAMES, an LDOS data
  disk `tools/trs80disk.py ldos` makes of Misosys's games (Model III mode);
  the ROMs are installed beside them: also the Gen 2, XDROM, XROM and XDROM
  Diagnostic ones, assembled from `src/trs80/roms` (bd v0z; byte for byte
  checked against its `reference/`: an edit there must not change a byte)
  and the GPL-2.0 Model 4P diagnostic (`lib/trs80-diagnosticrom`). The disk
  controller is `wd1793.c`: portable, driven by one timer the machine gives
  it, on `drives_dmk_*` (src/disks); LS-DOS writes port F4h for every byte of
  a transfer: keep that cheap too. No test uses free running for now: it is
  known not to work correctly (user, 2026-12-14; bd k3o.24).
- **Disk images** (`src/disks`, bd c0e.8): a firmware describes its disks
  to `drives_init` (`cpmdisks.c` is the CP/M machine's: `/DISKS80`, port
  8's format numbers), with its drives as slots: label (the key in
  DRIVES.CFG and the sets), formats taken, the machine's unit number,
  fixed or not; `diskcard` is the card they are on (one FATFS; the CP/M machine's
  and the shell's); `drivepanel` is the drives' logic under the Storage tab
  (no screen of its own since bd o62.12.2),
  with hooks (`drivepanel_program_t`) for its built-in disks and formatting
  the card. Callers ask for sectors by track, side, number and
  attributes, never file offsets (a richer image may come behind them).
  drives.c (sector I/O) is SRAM code, drivemount.c and drivecfg.c cold.
  Mounted files use FatFs's fast seek (a 16-word cluster map each): they
  must not grow or be rewritten while mounted.
- **bios-ui** (`src/bios-ui`, bd o62; plan `docs/ideas/bios-setup.md`,
  built glass back: the frame first, the settings store, o62.7, last): the
  BIOS-style set-up every firmware shares. `bios.c` is the frame
  (tabs, panes, help, keys, working structs compared with their copy at
  opening, F9/F10, the Exit tab), `w_*.c` the platform's widgets; a
  firmware gives a `bios_config_t` (its widgets) and the shell opens it
  (`shell_config_t.bios`). A widget's working struct is
  its store section's (`bios_display_t`, ...: a global in its `w_*.c`) and
  each stored row carries its key; the hardware only through
  `bios_board_t` (`shell_platform_t.bios`; the harness fakes it, the
  RP2350's is `src/system/bios_board.c`, every firmware's, keeping the
  program's `settings_t` in step). `system_config_t.bios` makes
  `system_start` load the store; `bios_moved` says which platform sections a
  firmware takes from it (the platform's; the line where it has one). With nothing saved
  the shell opens set-up before the guest (`bios_unsaved`); Clear all erases
  every pair. keyview is its test bed
  (`apps/keyview/keyview_bios.c`, also the harness's `keyview` machine);
  it saves to the shared DVTB record (`system_settings_slots`). The
  store (`src/settings/settings_store.c`, `machine_tag.h`, bd o62.7.1) is
  portable; `bios_store.c` (o62.7.2) makes its tables from a config's
  widgets and checks them (`test_bios_store`). keyview starts from the
  defaults (Display 800x600) until its first save.
  The Storage widget is `src/ui/w_storage.c` (o62.4), not bios-ui, since
  dvt_disks brings dvt_machine along; widgets ask for a reset or cold boot
  after closing with `bios_after`, and sets carry `ROM.<SLOT>=` lines
  (drivecfg keeps lines whose key has a dot).
- **Shell** (`src/ui/shell.c`, bd c0e.3.4, c0e.10.2, .3, .6; portable, the board in
  `src/system/shell_board.c`): start screen and set-up around a
  guest program. **B** on the start screen and on the ROMs' opens set-up
  whatever is missing (card, ROM, saved settings), so an update is always
  possible; closed there, the guest starts. With a `shell_machine_t` it owns the card: mounted before
  the guest starts, let go only before an update's commit or a restart;
  its ROMs are loaded then, and it does not start without those it needs
  (`SHELL_ROMS`).
  Run the machine only when `shell_poll` returned `SHELL_GUEST`. The
  escape (and F12 or Pause with `hot_keys`) opens set-up; there is no menu
  (bd o62.12.5). A machine's drives and ROMs are set-up's
  Storage tab's, its reset and cold boot rows of its own (`bios_after`).
  A program's own page (`shell_page_t`, the TRS-80's keyboard) is asked for
  by a widget's action (`bios_page`, `BIOS_EVENT_PAGE`), covers
  every row above the status line and has the raw key events, Esc too;
  F12 or Pause goes back to set-up as it was left, unsaved edits too. The TRS-80's line, printer and network are
  set-up's Line tab's (`BIOS_MOVED_LINE`, its use in TRS80_M4 03, bd
  o62.8.4), taken into use when the frame closes (`shell_config_t.bios_closed`).
- **Saving settings** (rules at the top of `bios.h`, bd c0e.12.3): only the
  set-up frame writes flash, by F10 or its Exit tab; left with changes it
  asks. So a network joined from a sub-pane goes by the settings as edited,
  saved or not, never by `settings`. The terminal's call
  window (F11) is a dialog (`bios_dialog_open`): what is typed there is for
  that call only, never saved.
- **Set-up's flow** (`src/ui/setupflow.c`, bd c0e.12.6; portable, cold):
  F12 (and `CSI ? 999 ~`) opens the set-up frame (`SETUPFLOW_BIOS`, bd o62.5,
  o62.5.5) over every row but the status line, its keys queued for the main
  loop; F11 in terminal mode the call window (`SETUPFLOW_CALL`, a dialog of
  `terminal_call`); the demo (`SETUPFLOW_DEMO`) is the Exit tab's. The
  terminal's widgets are `apps/terminal/terminal_bios.c` (the platform's,
  the Line with the host's rows in terminal mode and TTY2's uses in CP/M
  mode, Storage, its own on the Machine tab, the demo on Exit). A new Display is the Display widget's,
  shown at once (`video_set_mode`; bios-ui's `displayask.c` asks):
  `term_show_columns` shows 80 of 132 columns meanwhile without clearing,
  and setupflow sets the width when the frame closes.
  `setup_glue.c` is only the board behind `setupflow_config_t`. Keys
  arrive inside the USB stack: the frame's are queued for the main loop.
- **CP/M's start and stops** (`src/ui/cpmboot.c`, bd c0e.12.7, .8; portable, cold):
  the start screen boots from A, or says what is missing; there is no monitor
  or menu: the disks are set-up's Storage tab's (`cpm_drivepanel` given to
  `bios_storage_init`), the reset F11's and the Machine tab's, a stop only a
  notice on the console. The hardware's rows (`hwlist.h`) are the program's:
  `hardware_row` (HWINFO's records; set-up's hardware list too),
  `shell_board.c`'s and the shell's machine rows.
- **Host harness** (`test/harness`, bd c0e.10.4): runs a machine in the
  real shell from a script (keys, card, stick, simulated time), checks
  text and sound (tones, silence, WAVs) and writes the picture the output
  would show; a new machine is an entry in `machines.c`;
  the terminal (terminal mode) is `terminal.c` there, to be kept like main.c. `test/picture.c`
  composes as `video.c` does (change both); docgen uses it too.
- **ROM slots** (`src/disks/romslots.c`, bd c0e.10.6; cold): a machine's
  ROMs by slot (default file and address, size, needed), the user's
  choices in ROMS.CFG on the card, never in flash; set-up's Storage tab
  (`w_storage.c`) changes them and copies ROM files from a USB stick
  (never disk images).
  A short file is padded (FFh), a long one runs on into later addresses,
  later slots win; a slot has a named file or none, never one found by
  its checksum (user, 2026-12-13).
- **CP/M disks**: built at build time from source where possible (DRI's
  CP/M 2.2 and 3 sources run under `cpmrun`, our BIOSes, our tools in
  `src/machine/cpm/*.asm`), packed by `diskimg_gen.py` as raw deflate into
  flash and installed to the card by the Storage tab's "The card" (`cpminstall.c`; the built-in disks there
  are replaced, asked first, sets and ROM files kept: user, 2026-12-18; starter sets CPM22,
  CPM3, MPM, WS4). Details: `src/machine/cpm/README.md` and the guide's
  `hacking/building.md#the-cpm-disks`. CP/M 3's BIOS common part must
  stay <= 0300H or GENCPM takes a page off the TPA. MP/M II's XIOS common
  part must be >= C000H.
- **PSRAM boards** (`PSRAM_BANKS`): Z80 banks (up to 15 x 48 KB) then the
  RAM disk (largest format that fits) are taken from `extram`; a new
  PSRAM user goes between them. Core 1 never touches the PSRAM.
- **WiFi modem** (`WIFI_MODEM`, frankless only; requires PSRAM_BANKS):
  `src/modem/` (start-up, carrier, firmware container and ESP flashing),
  `src/system/wifimodem.c` (the board's modem for every program: start-up,
  set-up's WiFi network page's work, ZIMODEM.ZMI;
  the terminal and the TRS-80 share it), `apps/terminal/modem_glue.c` (HWINFO); while it owns the line
  (`modem_owns_line`) nothing else may use the UART. Guide:
  `terminal/wifi-modem.md`, its wiring `platform/wifi-modem.md`; design notes in `docs/ideas/`. Zimodem
  itself: `lib/zimodem` (BUILDING.md there).
- **Telnet/SSH** dial-out (terminal mode) and the **printer** (CP/M
  ports 5/6 through Zimodem's AT+PRINT) are cold code with glue in
  `apps/terminal/telnet_glue.c` / `printer_glue.c`.
- **Sound**: `src/platform/audio.c` builds a 9-instruction I2S PIO
  program at runtime (no pioasm), 32 kHz, two DMA channels each reading a
  1 KB block as a ring (so interrupts off repeat a block rather than run
  through SRAM); `src/sound/` mixes the bell and the AY-3-8910 emulation
  in the refill IRQ (SRAM, non-const tables). `tune.c` and `chiptune.c`
  (set-up's chime, the demo's tune, on the stopped machine's borrowed chip
  through `bios_board_t.chip`) run from the main loop, cold.
- **Speaker** (`src/sound/speaker.c`, bd c0e.9; SRAM code): a machine's
  output level with its time, as samples in a 32 ms ring between the main
  loop and that IRQ (same core, no locks); about 20 ms are kept, corrected
  by a sample now and then. Feed `speaker_advance` the runner's `time_ns`
  after each `runner_run`, not `runner_time` (free running that is ahead of
  the events still to come).

## Resource budget

Check `__end__` in `build/<target>/dvi_terminal.elf.map` after any
change that adds static data or code; do not trust the figures here.
The link needs a 2 KB `.heap` below 0x20080000, so the real limit is
**`__end__` <= 0x2007f800**. Nothing calls malloc.

| Build (2026-12-18, the tunes in flash, bd o62.15) | `__end__` | Headroom |
|---|---|---|
| pico2-dvi-sock | 0x2007d860 | ~7.9 KB |
| feather-rp2350-hstx-adalogger | 0x2007e210 | ~5.5 KB (the tightest; bd o62.5.6) |
| frankless | 0x2006a028 | ~86 KB |

(feather-rp2350-hstx sits with the Sock, the PSRAM Feathers far below; not
rebuilt for this table.)

That is the terminal; `trs80` ends at 0x20077d10 (Sock) to 0x2007ab8c
(frankless, with the WiFi modem), 19-30 KB below the limit with its 128 KB
of RAM, the serial line's buffers, the RTC and the set-up frame (2026-12-18,
bd o62.12.7). Its tightest is the frankless: check it after adding to it.

- SRAM-only boards are nearly full: new features there usually need cold
  code or `#if` out. The biggest .bss: Z80 memory 160 KB (bank 0 + 2 x 48
  KB; a third bank does not fit), raster ~85 KB, fonts 24 KB, stash ~13
  KB, screen 13 KB. newlib's localtime/scanf cost ~20 KB, so the code
  avoids them (and printf is built without float).
- The Sock uses: HSTX, 2 DMA channels + DMA_IRQ_0 (core 1), UART0, SPI0
  (polled), USB host, TIMER0, watchdog. PIO, other DMA channels, UART1,
  SPI1, I2C, PWM, ADC are free.
- The frankless has all of GP0-23 in use; GP24-29 on header J1 are free
  (the modem's control lines use GP24-27). No spare PLL on any board.

## Conventions & Patterns

- Style: C11, tabs, K&R braces, comments explain why; match surrounding
  code. American spelling (color, gray, center, license, -ize) except in
  third-party texts. A new source goes into its library's CMakeLists.txt;
  a new library into `src/CMakeLists.txt` (RP2350 ones under
  DVT_FIRMWARE) and the programs' `target_link_libraries`.
- Code or data derived from another project (even reworked, or used only
  as a reference for logic) is credited in the file's header comment
  (project, file, copyright holder, license), listed in
  `docs/THIRD-PARTY.md` and the guide's `hacking/licenses.md`, and its
  license text is shipped: from the submodule, or from `docs/licenses/`
  via `license` lines in `scripts/package.sh`. Check the upstream file's
  own license: MAME is GPL as a whole, but `ay8910.cpp` is BSD-3-Clause.
- No paths outside the project in code, tests or scripts (user,
  2026-12-13); files that must not be published go in a directory git
  ignores, as `roms/`.
- When writing C sources from a Python script, keep escapes such as `\r`,
  `\n` and `\x1b` escaped (raw strings or a quoted heredoc); otherwise
  they become raw control bytes. Check with
  `grep -lP '[\x00-\x08\x0b-\x1f]' src/* test/*`.
- Git: work on a branch, merge to `main` with `git merge --no-ff`; commit
  and push only when the user asks (they usually say "commit and push" /
  "merge"). Chain git steps with `&&`. Remotes: `origin` (GitHub,
  primary) and `gitlab` (a manual mirror: after pushing to origin, `git
  push gitlab`). Tags `vX.Y.Z` make a GitHub release and publish the
  guide to Pages; tags with a hyphen make a pre-release. CI is
  `.github/workflows/ci.yml`; its status is not visible from here.
- bd: the pre-commit hook re-exports `.beads/issues.jsonl` after `bd
  close` in the same command; check `git status` after committing and
  amend if needed before switching branches.

### Hardware constraints learned the hard way

- RP2350 USB host: never start an EPX transfer (bulk or control) while
  the controller may be polling interrupt endpoints by itself. The pinned
  TinyUSB master polls them on EPX, so our pause (`USB_WA_POLL_PAUSE`)
  and the other `USB_WA_*` workarounds default OFF; ON builds them back
  in for comparison (`BUILD_DIR=build/wa-<variant> CMAKE_ARGS=...`).
- TinyUSB leaves a device past `CFG_TUH_DEVICE_MAX`/`CFG_TUH_HUB` (7
  devices, 3 hubs) half set up, blocking every later attach; usbkbd.c's
  watchdog disables its hub port, and restarts the host when a device
  stays half set up or the hub stops answering. Send our own control
  transfers (keyboard LEDs, the probe) from `usbkbd_poll` only once every
  device is mounted, never from TinyUSB callbacks.
- CTS/RTS pins use `GPIO_FUNC_UART` (UART_FUNCSEL_NUM is wrong for GPIO
  2/3 on the RP2350). Under VIDEO_DIAG, CTS stays off (its blocking
  writes would hang on a held CTS).
- The I2S word select must switch one BCK before each MSB (Philips I2S),
  or the TDA1387 reads bit 14 as the sign.
- After a monitor wakes from blanking, the DVI signal is taken off for
  0.5 s 3 s later: a panel showed no picture after waking otherwise.
- `psram_reinitialize` goes through `flash_start_xip`, so on PSRAM boards
  `extram_retime()` runs before `nvflash_retime()`.

### User decisions to respect

- Flow control defaults to none; 80 columns use the full width; no
  centered 8x16 layout.
- Deferred nice-to-haves: smooth scrolling, double-size lines,
  scrollback in PSRAM.
- No raw TCP (JetDirect) printing; no `+++` at a print job's end
  (Zimodem treats it as data after a backlog).
- CP/M 3 parts built from DRI's sources are ours to change: the build no
  longer compares them with picosim's binaries (`dri3.py --compare` does,
  by hand).
- `WIFI_MODEM` needs PSRAM_BANKS: no SRAM to spare on the other boards.
- keyview is not packaged; the release has the terminal's ZIP (with the
  guide and the source of everything) and the TRS-80's (its UF2s only; its
  ROMs and GAMES stay inside trs80.uf2: user, 2026-12-15, bd k3o.11.3).
