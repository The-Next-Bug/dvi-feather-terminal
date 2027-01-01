# How it works

## Video

The RP2350's HSTX peripheral has a TMDS encoder, so DVI needs no CPU work
per pixel: the CPU supplies RGB565 scanlines and the HSTX serializes them
(`src/video/hstx_dvi.c`, after Raspberry Pi's pico-examples).

- **Clocks**: the HSTX (clk_hstx) runs at 5 x the pixel clock: 220 MHz
  for 1024x600, 200 MHz for 800x600. It is the system PLL's only user,
  which runs at twice that (440 or 400 MHz) and feeds nothing else. The
  CPU (clk_sys) runs from the USB PLL at 384 MHz,
  which also gives USB, the ADC and the peripherals their clocks. So the
  CPU's speed does not depend on the display mode, and no part of the
  chip is clocked above 384 MHz. That is far over the RP2350's rated
  150 MHz, so the core voltage is raised too: 1.30 V, or 1.35 V on the
  boards with PSRAM (`BOARD_CORE_MV`).
- **Two DMA channels** take turns feeding the HSTX: blanking command lists,
  then each active line's commands and pixels, reloaded by an interrupt.
- **The screen** is a buffer of cells: a glyph code, colors and attributes
  each (`src/screen/screen.c`). When a line changes, core 0 renders it
  into bit strings, one per scanline of the row, with the attributes
  applied (`src/render/raster.c`).
- **Core 1** composes each scanline from those bits and the palette into
  RGB565 pixels a couple of lines ahead of the DMA, and inverts the cursor
  cell (`src/video/video.c`, `raster_compose`). At 132 columns it takes
  about half of the time a scanline lasts. A program running an emulated
  machine gives it a guest instead (`video_set_guest`): its lines are
  composed from the guest's own video memory (`src/gfx`: packed pixels,
  character cells), and only the text rows it names (the status line,
  set-up) come from the screen.
- **Blanking**: the HSTX stops and its pins are left undriven, so the
  monitor sleeps; waking restarts it at a frame start, and a second start
  follows 3 s later.

## Core 0

The UART's receive interrupt fills a ring buffer (`src/platform/serial.c`);
the main loop feeds it to the escape sequence parser (`src/term/vtparse.c`)
and the terminal (`src/term/term.c` with its personalities), renders
changed lines, polls the USB host (TinyUSB; `src/usb/usbkbd.c` turns
keyboard reports into key down and up events with `src/input/hidkeys.c`,
and `src/term/vtkeys.c` turns those into key codes), and in CP/M
mode runs the Z80 (`src/machine/machine.c` on z80pack's core).

The **runner** (`src/runner/runner.c`) decides how long the Z80 runs each
time, and knows nothing of the Z80 itself, so that another machine can use
it:

- free running, for 10 ms at a time;
- at a set speed, for the cycles due since the last pass of the main loop.
  It never waits: once those have run, the main loop has the rest of the
  time. A machine that falls behind (a slow disk, set-up open) catches up
  20 ms at most.
- A halted Z80 gives its time back too, until an interrupt.

The machine has a time of its own, counted in its cycles at a set speed.
Events are due at such a time (the 60 Hz timer is one, periodic) and are
called between two instructions: the run before one is cut to end there.

The [TRS-80](../trs80/overview.md) is another firmware on the same parts
(`apps/trs80`): the shell (`src/ui/shell.c`) has its start screen and opens its set-up,
the runner runs a second build of z80pack's core (`src/trs80/z80pack`,
apart from the CP/M machine's: a firmware has one or the other), and core
1 composes its 64x16 or 80x24 screen as a guest from the machine's video
memory (`src/trs80/trs80_picture.c` on `src/gfx`). Its memory is a table
of 1 KB pages, which the Model 4's port 84h switches between its maps and
banks (`trs80_memory.c`); its disk controller (`wd1793.c`) reads and writes
DMK images through `src/disks`, timed by one of the runner's events.

## Memory

The firmware runs entirely from SRAM: the boot-time flash setup is for
clocks up to 150 MHz, far below 384. Some code that is used rarely stays
in flash and runs from there through the flash cache, at 50 MHz, 96 on the frankless (the
CP/M start screen, set-up, FatFs, parts of TinyUSB). Nothing may run from
flash on core 1, during the clock change, while the flash is written, or in
the firmware update's final copy; `scripts/check_sram_only.py` checks that
at every build.

SRAM is the tight resource: the Z80's memory (160 KB on boards without
PSRAM), the raster (79 KB), the fonts in use (24 KB), the screen and the
saved rows. The PSRAM boards keep the Z80's banks but the first and a RAM disk in PSRAM
(see [the RP2350's memory](memory.md#psram)).

## Flash

The firmware ([its size](memory.md#each-boards-figures): code, fonts, the
logo, the built-in disk images, compressed) from the start, the firmware update's staging area in
the upper half, the settings in the sectors before the last (the pair of
the record every firmware shares, and the old records' pairs, reserved:
`src/platform/nvflash.h`), and the last left blank (UF2 flashing erases it). The
[RP2350's memory maps](memory.md) give the
addresses for each flash size, and the SRAM's and PSRAM's layout.

## Settings

One record every firmware on the board shares, in two flash sectors used
in turn, with a sequence number and a CRC-32
(`src/settings/settings_store.c`): sections of tagged items, the
platform's (the display, the clock, the sound, the serial line) and each
machine's own, so a firmware keeps what another's section holds and an
older record lacks only the newer items, which keep their defaults. Set-up
([its frame](../platform/setup.md), `src/bios-ui`) reads and writes it;
`settings_t` (`src/settings/settings.h`) is the view of it every firmware
reads, filled in at the start.

Releases up to v0.20.3 kept the settings in records of their own (the
terminal's `DVTS`, gfxtest's and the TRS-80's), each in its own pair of
sectors. Nothing reads them any more: a board updated from such a release
starts from the defaults, set-up first. Their pairs are never written or
reused; clearing all saved settings erases them with the shared one.

## Which firmware an image is

Every program's image holds its name, version and board
(`src/settings/firmware_id.h`, filled in by `apps/firmware_id.c`). The
firmware update finds it while it checks a UF2 file, and set-up shows it
beside the running one's.

## The USB host

TinyUSB (upstream master, newer than pico-sdk's, with the fixes for the
RP2350's host controller) with the boot keyboard and mass storage classes. Up to three
hubs. A watchdog turns off the hub port of a device past the limits
(which never gets an address), and restarts the USB host when a device
stays half set up or the hub stops answering; see [Troubleshooting](../platform/troubleshooting.md).
