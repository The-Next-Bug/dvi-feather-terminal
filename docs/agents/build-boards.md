# Build, boards and the resource budget

Moved from `CLAUDE.md`, which says when to read this.

## Build & Test

Everything installs under `.toolchain/` (git-ignored); there is no system
CMake or Arm GCC on the dev host. Use the scripts:

```bash
git submodule update --init   # lib/pico-sdk (2.3.1), lib/tinyusb, lib/zimodem, lib/c-ports, lib/trs80-diagnosticrom; not pico-sdk's own submodules
scripts/setup-toolchain.sh    # pinned CMake, Arm GNU Toolchain, picotool, clang-tidy, mdBook, Doxygen (versions in toolchain.env)
scripts/test.sh               # host unit tests (gcc + ASan/UBSan, ctest in build/test)
scripts/build.sh              # TARGET=<boards/NAME.h> (default pico2-dvi-sock) -> build/<target>/dvi_terminal.uf2
scripts/harness.sh SCRIPT     # a machine in the shell run by a script (test/harness), its pictures as PNG
scripts/lint.sh               # clang-tidy over build/test and build/$TARGET (build both first)
scripts/docs.sh               # the user guide (mdBook) -> build/docs/html
scripts/package.sh            # every built target -> dist/dvi-{terminal,trs80,letni-pc,mac,modem,guide,source}-<describe>.zip (needs docs.sh)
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
  minutes; CI does, as a job of its own: `=only`). Every test must pass alone.
- Tests run a core each (`JOBS=N`); the slow programs are split into
  ctest's `<name>.<i>of<n>` (`SPLIT_<name>` in `test/CMakeLists.txt`,
  `TEST_SHARD=I/N`).
- `SST_TESTS=1 scripts/test.sh` adds the SingleStepTests on letni-pc's
  CPU against `test/sst/baseline-*.txt` (~2 min), cloned first into
  `lib/sst` by `scripts/setup-toolchain.sh sst`; after a core change that
  moves them, `scripts/sst.sh baseline` then `subset`.
- `TEST_ONLY=mpm ./build/test/test_machine` runs tests whose names contain
  a word (comma list); `TEST_ONLY==test_wordstar` exactly one;
  `TEST_LIST=1` lists them (test/test.h).
- `PROGRAMS="keyview"` builds only the named programs; gfxtest,
  demobox and mactrial (bd isx.1) are extras, built only when named (keyview is built by default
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
(screenshots from `docs/guide/gen/docgen.c`, letni-pc's from
`test/harness/letni-pc-guide.txt` and `gen/vidtest.txt` through `pc_bench`, the
Macintosh's from `test/harness/mac-guide.txt` (without a ROM: never a picture of
Apple's), board
pin tables from `gen_tables.py`, memory figures from `gen_memory.py`) are made by scripts/docs.sh;
`checklinks.py` fails the build on a broken link. The API reference (bd t1s)
is `docs/api/`, in the guide as `api/`: Doxygen over the platform's headers
through `doxyfilter.py`, so headers keep plain `//` comments; a warning of
Doxygen's fails the build. Pages (bd lx7, `pages.yml`,
`gen/pages_site.py`) has `latest/`, `latest-dev/` (main's) and the last five
releases (user, 2026-12-20), put together from the releases' guide ZIPs, not
built again; `workflow_run` uses main's copy of the workflow. The README is a short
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
| `feather-rp2350-hstx` | Adafruit Feather RP2350 HSTX |
| `feather-rp2350-hstx-psram` | the same with an 8 MB PSRAM on GP8: `PSRAM_BANKS` |
| `feather-rp2350-hstx[-psram]-adalogger` | plus the Adalogger FeatherWing's PCF8523 RTC on I2C1 GP2/3, so no RTS/CTS (`BOARD_HAS_RTSCTS` 0) |
| `frankless` | the user's reworked MicroFRANK (github.com/arlaneenalra/pi-pico-boards, reworked/frankless): PSRAM banks, DS3231 RTC with 1 Hz tick, TDA1387 I2S DAC, the WiFi modem (`WIFI_MODEM`), all of GP0-23 taken |
| `experimental/microfrank`, `experimental/picotop-rev2` | from schematics only, never run; not in CI |

The user is designing a custom board. Dropped hardware (buzzer, card
detect, button, battery ADC, charger, NeoPixel) is an `#error` in
board.h; when dropping a feature, remove its HWINFO record, pin checks
and docs the same way.

## Resource budget

After any change that adds static data or code, build and run
`python3 docs/guide/gen/gen_memory.py`: each board's image size and free
SRAM, of the terminal, `trs80`, `letni-pc` and `mac`, from `build/<target>/*.elf.map` and
`*.bin` (no figures for a board not built at this commit; the guide's memory
page has the same table, made by `scripts/docs.sh`; CI builds every board
first and needs them all). No figures are kept here. The link needs a 2 KB
`.heap` below 0x20080000, so the real limit is **`__end__` <=
0x2007f800**. Nothing calls malloc.

The tightest is feather-rp2350-hstx-adalogger for the terminal, the
frankless for `trs80` (`letni-pc` has some 150 KB free there, `mac` 90): check them after adding to
one. The other PSRAM boards have far more room in the terminal.

- SRAM-only boards are nearly full: new features there usually need cold
  code or `#if` out. The biggest .bss: Z80 memory 160 KB (bank 0 + 2 x 48
  KB; a third bank does not fit), raster ~79 KB, fonts 24 KB, stash ~13
  KB, screen 13 KB. newlib's localtime/scanf cost ~20 KB, so the code
  avoids them (and printf is built without float).
- The Sock uses: HSTX, 2 DMA channels + DMA_IRQ_0 (core 1), UART0, SPI0
  (polled), USB host, TIMER0, watchdog. PIO, other DMA channels, UART1,
  SPI1, I2C, PWM, ADC are free.
- The frankless has all of GP0-23 in use; GP24-29 on header J1 are free
  (the modem's control lines use GP24-27). No spare PLL on any board.
