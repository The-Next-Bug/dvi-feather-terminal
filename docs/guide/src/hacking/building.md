# Building from source

Everything installs under `.toolchain/` in the repository (git-ignored);
the host needs only `curl`, `git`, `python3`, `xz` and a C/C++ compiler
with `make`.

```sh
git submodule update --init      # pico-sdk, TinyUSB, Zimodem and c-ports (not pico-sdk's own submodules)
scripts/setup-toolchain.sh       # CMake, Arm GNU Toolchain, picotool, clang-tidy, mdBook, arduino-cli + ESP8266 core
scripts/all.sh                   # everything CI does in one call: the disks, tests, every board, lint, this guide, the ZIP
scripts/test.sh                  # host unit tests
scripts/harness.sh SCRIPT        # a machine run by a script, its pictures as PNGs
scripts/build.sh                 # -> build/pico2-dvi-sock/dvi_terminal.uf2
scripts/lint.sh                  # clang-tidy over the tests' and the firmware's builds
scripts/docs.sh                  # this guide -> build/docs/html/index.html
scripts/disks.sh                 # the built-in CP/M disk images alone -> build/disks/generated
scripts/build-zimodem.sh         # the WiFi modem's firmware -> build/zimodem/zimodem.bin
MODULE=xhc3f scripts/build-zimodem.sh  # the XH-C3F's -> build/zimodem-xhc3f/zimodem-xhc3f.bin, ZIMODEM.ZMI
scripts/package.sh               # every built target and the modem's -> dist/dvi-terminal-<rev>.zip
```

`scripts/all.sh` runs the other scripts in CI's order and stops at the
first failure: it makes the disk images fresh with `scripts/disks.sh` and
hands them to the tests and to every board's build (`DISKIMG_DIR`), so an
older `build/disks/generated` never gets tested by mistake. `TARGETS`
picks the boards (default: every `boards/*.h` but `example.h`),
`ZIMODEM=1` adds both modems' firmware to the ZIP, `NO_PACKAGE=1` stops
after the guide.

`scripts/setup-toolchain.sh` takes components by name to install only
some: `cmake arm picotool clang-tidy mdbook zimodem`. `zimodem` (about
400 MB, the Xtensa compiler with it) is needed only for
`scripts/build-zimodem.sh`. `zimodem-esp32` (the ESP32 core, about 2 GB
more) is only installed when named, for `MODULE=xhc3f`.

## scripts/build-zimodem.sh

Builds the [WiFi modem](../terminal/wifi-modem.md)'s firmware from
`lib/zimodem` (our Zimodem fork, branch `frankless-build`) with its own
`scripts/build.sh` and the pinned arduino-cli and ESP8266 core
(`lib/zimodem/toolchain.env`), into `build/zimodem/`: `zimodem.bin` (an
ESP-12F's image, written at 0x0), `ZIMODEM.ZMI` (the same in the
[container](../reference/file-formats.md#zimodemzmi) the terminal will flash
from), `build-info.txt`, the
[license texts](licenses.md#the-wifi-modems-firmware) in `licenses/` and
the sources in `sources/` (Zimodem's at the commit, and the ESP8266 core's
release archive, from arduino-cli's download or fetched again, checked
against the package index's SHA-256). The version Zimodem reports (`ATI4`) is
`4.0.3-` and the submodule commit's time, so one commit always builds the
same version. `BUILD_DIR`, `BUILD_ID` and `FRANKLESS_HW_FLOW` override.
`scripts/package.sh` puts it in the ZIP's `modem/` (CI requires it there:
`REQUIRE_ZIMODEM=1`).

`MODULE=xhc3f` builds for the XH-C3F (ESP32-C3) instead, with the ESP32
core 2.0.17, into `build/zimodem-xhc3f/`: `zimodem-xhc3f.bin` (boot loader,
partition table and Zimodem merged, written at 0x0), the parts beside it,
`build-info.txt`, `licenses/` (from the core's headers, and texts the core
lacks fetched from ESP-IDF 4.4.7 and the others at fixed SHA-256s) and
`sources/` (Zimodem's, and the core's release archive without the
precompiled ESP-IDF libraries: its LGPL part), and `ZIMODEM.ZMI` (the
parts in the container, module `xhc3f`, for the terminal to flash).
`scripts/package.sh` puts it in `modem/xhc3f/`.

## scripts/build.sh

| Variable | Meaning |
|---|---|
| `TARGET` | the board: `boards/<TARGET>.h` (default `pico2-dvi-sock`; see [Boards](../start/boards.md)) |
| `EXPERIMENTAL=1` | allow a header from `boards/experimental/` |
| `BUILD_DIR` | output root (default `build`; the build lands in `BUILD_DIR/TARGET`) |
| `CMAKE_ARGS` | extra CMake arguments, e.g. `-DDVI_MODE=800x600` |
| `PROGRAMS` | the programs to build, e.g. `PROGRAMS=keyview` (default: all but the extras, [keyview](#keyview), [gfxtest](#gfxtest) and [demobox](#demobox)) |
| `SDCARD` | a mounted SD card to copy `FIRMWARE.UF2` to |

It builds the programs in `apps/`: the terminal, `dvi_terminal`, and the
HSTX test pattern, `hstx_test` (only the video and the board's early
pins: the first program to try on a new board); `keyview`, `gfxtest`
`demobox` and `trs80` (below) only when asked for.
Each comes out as `<program>.uf2`, `.bin`, `.elf`,
the disassembly and map; it copies the terminal's UF2 to `FIRMWARE.UF2`,
writes `build-info.txt` and runs `scripts/check_sram_only.py` on each,
which fails the build if code that must never read the flash could reach
code or data left there (the firmware update's final copy, the video core,
the clock change, the flash writes). The release ZIP has only the
terminal.

### A program's start-up

Every program but `hstx_test` brings the board up with `system_start`
(`src/system`), in the order the hardware needs: the pins that must be
set first (the PSRAM's select, the USB port's 5 V), the saved settings,
read while the flash is still in its boot-time setup, the video with the
saved Display (which sets the final system clock), the PSRAM and the
flash timed for that clock, the status LED and the crash reports. The
board's extras only come up for a program that names them in its
`system_config_t`, each by the function that starts it, so a program
that leaves one out does not even link its code (the terminal names all
four, `demobox` the sound, the other test programs none):
`serial = system_serial`, the UART at the saved line; `rtc = system_rtc`,
the time from the RTC chip (otherwise the clock runs from 1.1.2026);
`sound = system_sound`, the DAC by the Sound DAC setting, at the saved
Bell and Sound chip levels; `modem =
system_modem`, the WiFi modem's control lines. Left out, or on a board
without it, the part stays as the reset left it. Then the program sets its palette, says which screen row
crash reports go on (`crash_set_display`: its status line), starts the
USB host with its own key handler and starts the video with its screen.
Every program so gets the terminal's `PANIC`, `HARD FAULT` and `STUCK`
reports ([Troubleshooting](../terminal/troubleshooting.md)). Its main
loop calls `system_poll` on every pass: the hang check's heartbeat, USB
sticks coming and going, the USB log on the card (if the program turns
it on: `system_set_usb_log`), the status LED and the screen blanking
(`system_set_blank_after`, with `system_wake` for each key). Between the clock change
and the flash's new timing nothing may run from flash; that window is in
`system_start`, which `scripts/check_sram_only.py` checks in every
program that links it.

### A program's disks and ROMs

A program with an emulated machine describes its disks once, at the
start, with `drives_init` (`src/disks/drives.h`): the directory on the
card, the images' extension, the formats, what a new disk is filled with,
and the drives (up to 8). Each drive has a label (`A`, `HD0`), which also
names it in `DRIVES.CFG` and the drive sets, the formats it takes, the
machine's own number for it (`drives_of_unit` finds the drive, e.g. a
PC BIOS's 80h), the image mounted when nothing is saved, and whether it
is fixed: one whose disk cannot change while the machine runs. A floppy
does not go in a hard disk's drive. The CP/M machine's description is `cpmdisks.c`. An
image is flat, sectors of 128, 256 or 512 bytes in the order track, side,
sector, and its format is told by its size, so no two formats may have
the same size. Mounting, new and renamed images, `DRIVES.CFG` and the
drive sets then work in that directory as they do in `/DISKS80`.

The mount panel (`src/ui/drivepanel.h`) is the same for every program:
SET-UP's [Drives panel](../cpm/drives.md#the-drives-panel) is the CP/M
machine's. It offers each drive the images it takes, and after a change
to a fixed drive tells the program to restart the machine. A program with
built-in disks gives the panel hooks to install them and to format the card
(`drivepanel_program_t`; the CP/M machine's are in `src/ui/cpmboot.c`,
those for the card in `src/disks/diskcard.c`).

The machine's disk controller asks for a sector by track, side and
number and gets its data and its attributes (size, density, whether it
has a deleted-data mark), never a place in the file. Writing a sector
with attributes a flat image cannot keep is refused, and the caller
decides what to do.

Disks can be built in, compressed in flash: `src/disks/diskimg_gen.py --list`
makes the table, `diskimg_install_all` (`src/disks/diskimg.h`) writes them to
the card, and two hooks of the mount panel (`builtin`, `install`) give it
its **I**.

Or the description says that the images are DMKs (`.dmk`), which keep each
track as a floppy controller writes it. Then the header tells an image's
tracks and sides, the geometries are the blank disks the panel can make,
the panel's **W** sets and takes off the image's write protection, and the
machine's controller reads and writes pieces of a track itself
(`drives_dmk_read`). An image whose file ends before its last track, as
some emulators make them, is not mounted: `tools/trs80disk.py convert`
makes it whole.

ROMs that cannot be shipped with a program are the user's to put on the
card, in the program's directory. The machine describes its ROM slots
(`src/disks/romslots.h`): a label, an address, a size, the name of the
file it has by default (or none), whether the machine needs it, and
whether it starts off. It gives the memory that stands for the address
space ROMs can be in, and `romslots_load` fills it. The user may pick
another file or none, another address, or turn a slot off, in the [ROM
panel](#the-rom-panel). Only the file a slot names is loaded, none is ever
looked for; the ROMs a machine knows for a slot by size and CRC-32
(`src/disks/romfile.h`) only tell the user what a file is.

- A file shorter than its slot is padded to the slot's size with the
  machine's padding value, FFh unless it sets another. Address space
  without a ROM reads the same.
- A longer file runs on past the slot and takes the address space it
  needs. Where two ROMs meet, the one of the later slot is there.
- A file that would run past the end of the address space is refused, not
  cut short.

The choices are on the card, beside the ROMs, in `ROMS.CFG`: a line for
each slot that is not as the machine has it, `LABEL=FILE,ADDRESS,ON`, e.g.
`OPT=MYROM.BIN,D000,ON`. Without a file the slot has none, without an
address (hex) it has its own; a slot that is off has `OFF`. Without
`ROMS.CFG` everything is as the machine comes.

### A machine in the shell

A program whose guest is an emulated machine with disks gives the shell
(`src/ui/shell.h`) a `shell_machine_t`: the mount panel's titles and
built-in disks, and the functions that reset the machine and, if that is
something else, start it as from power-on. The SD card is then the
shell's. It mounts the card, and the drives as saved, just before the
guest starts, keeps it mounted while the machine runs, and flushes what
the machine wrote. The escape's menu has more entries:

| Key | Does |
|---|---|
| **D** | the mount panel: the disks on the drives, new, renamed and deleted ones, formatting the card |
| **V** | the program's settings (only where it has any: `options`, an `optionpanel_program_t`) |
| **M** | the [ROM panel](#the-rom-panel) (only where the program has ROM slots) |
| **W** | resets the machine |
| **C** | a cold boot (only where the program has one) |
| **F10**, **S** | saves the settings and goes back to the guest (with **V**) |
| **U** | the firmware update |
| **R** | restarts the board |

The boards have no card detect: after a card was put in or changed, **C** in
the mount panel looks at it again. For a machine without drives the ROM panel
and the firmware update do when they are opened.

For a machine whose keyboard has no such keys (`hot_keys`; the TRS-80)
F11 is the reset and F12 or Pause the menu, without the escape.

A program's settings (`src/ui/optionpanel.h`, for a guest without disks too)
are a table of choices and a byte for each, which it keeps in a record of its
own (`system_record_t`). A choice is in effect at once; the one that is the
video mode changes with Return and is kept only by a key. A row the terminal
has too points at its entry in `settings_fields`, without the choices the
program does not take, so that names and choices cannot differ. The menu
saves, as SET-UP's own page does: after changes it says `not saved yet`, and
leaving it, also by **W** or **C**, asks `Save the changes?`. **N** puts them
back.

Such a screen is a list of rows (`src/ui/panelrows.h`): the program says what
each row is (a choice, a text, a secret, an action, or one of its own), and
the list moves the selection, steps and types the values, and draws them.
SET-UP's own page and its Video panel are made of the same rows. The rules every
set-up screen keeps, whatever the firmware, are at the top of `src/ui/panel.h`.

A new disk in a fixed drive (a hard disk), **C** in the mount panel with one mounted,
replaced built-in disks and a formatted card all need the machine to start
again: the menu says so, and resets it when it closes. Before an update is
installed or the board restarts, everything written is flushed, the disks
are closed and the card unmounted. Leaving the update without installing
leaves the disks as they were.

A machine with ROM slots ([above](#a-programs-disks-and-roms)) gives them
as `roms`. The shell loads the ROMs once the card is mounted, before the
guest starts. While the file of a needed one, or one the user picked, is
not on the card, the machine does not start: a screen says what is
missing, and which versions of it are known, with their sizes and CRC-32s.
(A slot that may be empty is, if only its default file is missing.) **C** or **Return**
there looks at the card again, **M** opens the ROM panel, **U** is the
firmware update and **R** restarts the board. Once started, the machine
no longer needs the ROM files: a card changed later may lack them.

The machine stands still while the menu or a panel is open: the program
runs it only when `shell_poll` returned `SHELL_GUEST`. The card itself is
`src/disks/diskcard.c`, which the CP/M machine uses too;
`diskcard_problem` says why there is none. The shell knows the board only
through `shell_platform_t`, so `test/test_shell.c` runs all of it on the
host. No program uses the machine side yet.

### A machine's speaker

`src/sound/speaker.h` turns an output that a program switches (a PC's
speaker, a TRS-80's sound port, a small DAC) into samples. The machine
calls `speaker_level` with the new level and the machine's own time
(`runner_time`) at each change, and `speaker_advance` with the runner's
`time_ns` after every `runner_run`, as a level that stays needs samples
too; `audio_attach_speaker` has it played, as loud as the Sound chip
setting says. A level is 0 and `SPEAKER_ONE` for a one-bit output, or
anything between -32768 and 32767. Each sample is the level's average over
its 31 µs, so sound made by pulse width comes out right however fast the
pulses are.

A change is heard 20 to 30 ms later: that much is kept, as the machine
runs in slices. Where the machine stands still (the menu, a slow disk)
the sound stops without a click and goes on afterwards. A machine whose
clock starts again at 0 needs to do nothing; one that is reset sets the
level back to 0 itself. On a board without a DAC the same calls do
nothing audible and need no `#if`. `demobox` is the example.

### The ROM panel

**M** in the menu, or on the screen for a missing ROM, shows a machine's
ROM slots, one a row: on or off, the file, the addresses it takes, and
which known ROM it is.

| Key | Does |
|---|---|
| **Up**, **Down** | select a slot |
| **Left**, **Right** | step through `none`, the slot's default file, and the files in the machine's directory |
| **Space** | turns the slot on or off (not one the machine needs) |
| **A** | types another address, in hex; nothing typed is the slot's own. A `*` marks one that was changed |
| **C** | [copies files from a USB stick](#copying-roms-from-a-usb-stick) |
| **R** | puts every slot back as the machine comes |
| **Return** | saves it all on the card |
| **Esc** | back; without **Return** nothing changes |

![The ROM panel over the demo machine](../images/generated/demobox-roms.png)

Every file is offered except disk images and `.CFG` files, also one the
machine does not know ("not one known"). A slot's default file that is
not on the card is offered too, and shown as "missing". The lines under the slots say
what the selected slot is for, then the file's size and CRC-32, or which
slot it overlaps. After **Return** the machine boots cold with the new ROMs
once the menu closes.

#### Copying ROMs from a USB stick

**C** in the ROM panel shows the files on a USB stick, to put ROMs on a new
card or to update one without taking the card out. It works from the
screen for a missing ROM too: **M**, then **C**. A stick may be plugged in
while it is open.

| Key | Does |
|---|---|
| **Up**, **Down**, **Page Up**, **Page Down** | select a file or directory |
| **Return** | opens the directory, or copies the file to the machine's directory on the card (made if it is not there) |
| **D** | deletes the file from the stick, after **Y**; not directories |
| **Left**, **Backspace** | up a directory |
| **Esc** | back to the ROM panel |

A file of the same name on the card is replaced only after **Y**, and only
once the new one is copied whole. Disk images, `.CFG` files and files too
long to be a ROM of the machine are not shown. Copying does not choose a
file for a slot; a slot that already has a file of that name gets the new
one at the cold boot when the menu closes. Nothing is loaded from the
stick itself.

### keyview

`keyview` is a hardware check for USB keyboards, and the second program
on the platform the terminal is built on: it shows each key event as a
line (the time, down or up, the HID usage and its name, the modifiers
after it), the keys held and the lock LEDs on the bottom line. Caps, Num
and Scroll Lock toggle the keyboard's LEDs. It reads the terminal's saved
Display, Colors and Palette and never writes the settings, so the
terminal finds them as it left them.

It is not in the default build, nor in CI's or the release ZIP. Build it
for a board by naming it:

```bash
TARGET=frankless PROGRAMS=keyview scripts/build.sh
```

which writes `build/frankless/keyview.uf2` (`PROGRAMS="dvi_terminal
keyview"` builds both). To put it on the board, copy it to the SD card or
a USB stick as `FIRMWARE.UF2` and use SET-UP's U, or use BOOTSEL.

It starts with a screen for 10 seconds: U there installs `FIRMWARE.UF2`
from the SD card or a USB stick, as SET-UP's U does; any other key starts
keyview at once. That is the way back to the terminal, also on a board
without a BOOTSEL button: copy `dvi_terminal.uf2` as `FIRMWARE.UF2`,
restart and press U. The bottom line says how many keyboards it sees and
whether a stick is mounted, so U is seen before the time runs out; N or
Esc in the update goes back to the start screen, its countdown restarted.
If the last run ended in a crash, its report is shown there too. Under
that is the hardware found: the board, the chip, the PSRAM, the display mode
and, around a machine with disks, its card and drives.

While the events run, hold **Ctrl+Alt+Del** for 2 seconds for keyview's
menu: **U** the firmware update as above, **R** restarts the board, **Esc**
or **Return** goes back to the events where they were. A shorter press is
an event like any other. The events show what a program behind a menu
gets from the keyboard: Ctrl, Alt and Del going down, then their ups when
the menu takes the keys, and nothing of the keys that close it.

The keys are routed by `src/input/keyroute.c`, which a program that runs
a guest (an emulated machine) shares: it gives the key events either to
the guest or to the program's menu, so that each sees whole key presses,
and it watches for the escape chord, which the program sets (the key,
its modifiers, at once or after a hold, whether the guest sees it too, or
none). How else the menu opens, at start or by the guest, is up to the
program.

The start screen, the menu and the firmware update are the platform's
shell (`src/ui/shell.c`, with the board behind it in
`src/system/shell_board.c`), which keyview and gfxtest share and any
program with a guest can use: the program gives its titles, the guest's
key handler, what to draw when the guest starts, and what to do when the
menu or a panel covers some of the guest's rows (keyview keeps them
and puts them back; gfxtest shows them as text rows over its picture).
For an emulated machine with disks it does more:
[A machine in the shell](#a-machine-in-the-shell).

### gfxtest

`gfxtest` shows test pages through the video core's guest composers
(`src/gfx`): the way an emulated machine's video will be shown, from its
own video memory, scaled into the output:

| Page | Mode | Composer |
|---|---|---|
| 1 | CGA 320x200, 4 colors (two banks of 8 KB, even and odd lines) | packed pixels |
| 2 | CGA 640x200, 2 colors | packed pixels |
| 3 | Tandy 160x200, 16 colors (four banks, by line) | packed pixels |
| 4 | Tandy 320x200, 16 colors | packed pixels |
| 5 | Tandy 640x200, 4 colors | packed pixels |
| 6 | VGA 320x200, 256 colors, colors 32-255 cycling | packed pixels |
| 7 | 256x200, 256 colors in lines of 256 bytes (so the start address wraps cleanly), the start address scrolling the top, a split screen (line compare) from line 150 | packed pixels |
| 8 | PC text, 80x25, every attribute, blinking cells, the cursor | character cells |
| 9 | Mystify: bouncing figures with trails, after the classic screen saver, on the whole screen at its own resolution | lines |

Each graphics page has a frame on the image's edge, bars of every color,
diagonals, a one-pixel checkerboard (each pixel the same width and
height means the scaling is even) and a band of all the colors. **1**-**9**
pick a page, **Left** and **Right** or **Space** step through them. The
bottom line stays the screen's text over the picture: the page, and core
1's longest line in the last half second as a share of a line's time
("core 1"), with the lines it was late for ("late", which should stay 0).
Mystify has no bottom line: it shows while the menu is open.

It first starts in the terminal's saved Display mode. **M** on the pages goes to
the next of the video driver's modes and **F1**-**F6** pick one: 800x600,
1024x600 (both 60 Hz), 640x480 (60 Hz), 720x400 (70 Hz), 720x480 (59.94
Hz), 720x576 (50 Hz). The signal stops for half a second and the monitor
locks to the new one, or does not: a box asks for a key, and without one
within 15 seconds the last mode a key kept comes back. A
kept mode is saved, apart from the terminal's settings, and gfxtest starts
in it from then on.
The pages are scaled to fit each mode, and the text is 80 columns of
Terminus 8x16 in the 640 and 720 wide ones.

It starts, and has a menu, as keyview does: a start screen for 10 seconds
whose U installs `FIRMWARE.UF2` (the way back to the terminal on a board
without BOOTSEL), and **Ctrl+Alt+Del** held for 2 seconds on the pages
for the menu (U, R, Esc), drawn as text rows over the picture: the
picture shows above and below its box. Build it
with `PROGRAMS=gfxtest` (not in CI or the release ZIP).

### demobox

`demobox` is a made-up machine in the shell, for development: the disks,
the ROMs and the reset of [A machine in the
shell](#a-machine-in-the-shell), with nothing of a real machine in it. It
is also the shortest example of such a program: `apps/demobox/demobox.c`
is the machine (portable, also run by `test/test_demobox.c`), `main.c` the
board around it.

```bash
PROGRAMS=demobox scripts/build.sh
```

writes `demobox.uf2` and, in `build/<target>/demobox-roms`, its ROMs.
It needs `BOX11.ROM` in a directory `/DEMOBOX` on the SD card; any of them
can be picked in the ROM panel once they are there:

| File | |
|---|---|
| `BOX11.ROM` | version 1.1, in amber: the main ROM by default |
| `BOX10.ROM` | version 1.0, in green |
| `WRONG.ROM` | a ROM's size, but one bit off: not one known |
| `BIG.ROM` | version 2.0, 3 KB, longer than its slot |
| `OPTION.ROM` | the option ROM by default, 1 KB, half its slot; may be missing |

Its ROMs can be at 8000h-FFFFh: the main one (slot MAIN) at 8000h, where
the machine starts, and an option ROM (OPT) at C000h. It looks for the
option ROM at every multiple of 800h, so that one works at other
addresses; the main one moved away from 8000h, or another kind of file
there, leaves the machine without a program, which it says.

It has a floppy drive (A, 160 KB) and a hard disk (HD0, 5 MB), both empty
at first: **D** in the menu, then **N** on the Disks page, makes disks.
Its screen, as the [harness](tests.md#a-machine-run-by-a-script) draws it:

![The demo machine](../images/generated/demobox.png)

It shows:

- the first lines of its ROM, and the option ROM's line with the address it
  was found at;
- how long it has run since the last reset (the time stands still under
  the menu), and the resets and cold boots. A reset keeps a note being
  typed, a cold boot does not;
- how often it was started from the disk in HD0, counted on that disk.
  Changing that disk resets the machine;
- the notes on the floppy. Type one (letters, digits, space, comma and
  period) and **Return** writes it; the last 8 are kept. Changing the
  floppy shows the other one's notes, without a reset.

On a board with a DAC its [speaker](#a-machines-speaker) clicks for each
character typed and plays four notes when a note is written. They stop
under the menu and go on after it; a reset ends them.

The bottom line has the ROM and its file, core 1's longest line and late
lines as in gfxtest, the part of core 0's time the sound takes (with a
DAC), and how many bytes of core 0's stack have been used so far: 2048 are
set aside for it, and the 2048 below them are free. It
starts, updates and has its menu as gfxtest does, uses the terminal's
saved Display mode, and is not in CI or the release ZIP.

### trs80

`trs80` is a TRS-80 Model 4 in the shell, being built: it boots LDOS and
LS-DOS from disk images, or without a disk starts in its Model III mode with
the ROM's BASIC; it has no cassette and no sound yet. `src/trs80` is the
machine, `apps/trs80/model4.c` its ROM, disks and settings for the shell,
`main.c` the board around it.

Every `scripts/build.sh` writes `trs80.uf2` beside the terminal's (or
`PROGRAMS=trs80` alone), and `scripts/package.sh` puts it in a release ZIP of
its own ([CI and releases](ci.md#the-release-zips)). It loads its ROM from the SD card: the 14,336 bytes of a
Model 4 (CRC-32 1a92d54d) or a Model III (bddbf843), as `MODEL4.ROM` in a
directory `/TRS80`. Without it the program says what is missing: **D** there
installs the built-in disks with both ROMs (`MODEL4.ROM`, `MODEL3.ROM`), and
**M** copies another from a USB stick.

Its four drives take DMK images from the same directory, which **D** in the
menu puts in. **I** there installs the two systems that are built in, and a
disk of games:

| Disk | |
|---|---|
| `LSDOS` | LS-DOS 6.3.1, the Model 4's own system, 80 columns at 4 MHz, with its BASIC. Put into drive 0 if that is empty |
| `LDOS` | LDOS 5.3.1, for the Model III mode |
| `GAMES` | Model I/III games from the Misosys collection, an LDOS data disk of 80 tracks and two sides: Cornsoft's Frogger, Scarfman, Bounce, Painter and Castle; Leo Christopherson's Dancing Demon, Android Nim, Bee Wary, Snake Eggs and more; Lance Micklus's Dog Star, Star Flite, Treasure and more, with their manuals (`/DOC`); and Ultra-Trek (`ULTREK/BAS`, its manual `ULTRATRK/TXT`) |

and beside them `MISOSYS.TXT`, the [permission](licenses.md) they come with.
Then **W** starts the machine from drive 0. Both ask for the date, as
`12/13/91`, and take years up to 2011 (`11`); Return passes over the time.

Disks can be changed while the machine runs, as on the real one: **F12**,
**D**, pick them with Left and Right, **Return**; **Esc**, and again, goes on
where it was. Nothing is reset; the system finds the new disk the next time
it looks. Leave the system's own disk in drive 0: the systems load parts of
themselves from it all the time.

The games run under LDOS, with `GAMES` in drive 1: a `/CMD` by its name
(`FROGGER`), a `/BAS` from LDOS's BASIC (`BASIC`, Return twice, then
`RUN "ULTREK/BAS:1"`), and a manual with `LIST ULTRATRK/TXT:1`.

`DIR` shows only the ordinary files. `DIR :0 (I)` adds the invisible ones,
BASIC and FORMAT among them, and `DIR :0 (S,I)` the system's too.
trs-80.com's [LS-DOS page](https://www.trs-80.com/sub-reference-dos-lsdos-main.htm)
has the manuals, the history and the known bugs.

Disks in the other formats, JV1 and JV3 (`.DSK`), are converted on a PC
first:

```bash
tools/trs80disk.py convert GAMES.DSK GAMES.DMK
```

and blank ones are made in the panel (**Tab**, then **N**), to be formatted
by the system. The machine starts from drive 0, when it is switched on or with
**F11**. With drive 0 empty at that moment it has no disk controller, and goes
on to BASIC, until the next reset.

In the ROM's BASIC, at `Cass ?` and `Memory Size?` press Return. Keys go by
what they type on a US keyboard; Esc is BREAK, Home, Num Lock and Alt are
CLEAR, F11 the reset button and F12 the menu. [The TRS-80's
keyboard](../trs80/keyboard.md) has them all, and **K** in the menu shows the
Model 4's keyboard with the keys the machine sees lit.

**V** in the menu opens the settings, kept in flash apart from the
terminal's. Left, Right or Space change a row, at once in the picture above;
Return goes back to the menu with them, Esc puts them back. In the menu F10 or
S saves them; left with changes that are not saved, it asks.

| Setting | |
|---|---|
| Display | 1024x600, 800x600, 640x480, 720x480 or 720x576. Return changes to it, and it is kept only if a key is pressed within 20 s, as [the terminal's](../start/displays.md#changing-the-display-mode): without a picture, just wait |
| Picture | stretched or as on its tube, below |
| Colors | white, green, amber or blue, the menu's too |
| Status line | shown, hidden, or debug. It has the ROM, the text mode and the Z80's speed; as debug also core 1's longest line and the lines it was late for, and how much of core 0's stack was used |
| Z80 speed | the program's choice of the Model 4's two (2.03 and 4.06 MHz), or always 2, 4, 8 or 12 MHz, or free running, as fast as it goes. The clock keeps its time, but programs that time with loops, games above all, run fast. **Free running, things may not work correctly**: the ROM counts loops to tell when to repeat a key, so one key press types several characters. 12 MHz is the fastest without that |
| Blank after | minutes without a key before the signal goes off; the next key only wakes it |

Until they are saved, Display (720x480 for 720x400, which is too low),
Colors and Blank after are the terminal's.

Every pixel of a character is as large as the next, so the sizes go in
steps. As on its tube, 80x24 is the machine's 640x240 with its lines doubled,
and twice as wide would be more than any mode has. Stretched, the cells
around the letters are narrower or wider than the machine's 8 pixels, so
that they fill more:

| Display | 80x24 | stretched | 64x16 | stretched |
|---|---|---|---|---|
| 1024x600 | 640x480 | 960x576 | 1024x576 | 1024x576 |
| 800x600 | 640x480 | 800x576 | 512x384 | 768x576 |
| 720x480, 720x576 | 640x480 | 720x480 | 512x384 | 640x384 |
| 640x480 | 640x480 | 640x480 | 512x384 | 640x384 |

At 640x480 and 720x480 the picture has all the lines, and the status line
shows only with the menu.

## Build options

| CMake option | Default | Meaning |
|---|---|---|
| `DVI_MODE` | the board's, else `1024x600` | the Display setting's default until one is saved, and the mode `hstx_test` starts in: `1024x600` or `800x600` |
| `HSTX_TEST_MODE` | `DVI_MODE`'s | the mode `hstx_test` starts in, if not that: also `640x480`, `720x400`, `720x480`, `720x576` |
| `STARTUP_LOGO` | ON | the startup logo |
| `LOGO_IMAGE` | `assets/logo/ColorLogo-576.png` | the logo's PNG: non-interlaced 8-bit, at most 800x576, a multiple of 8 wide, one hue on black |
| `LOGO_MS` | 10000 | how long the logo shows, in ms |
| `LOGO_IN_FLASH` | ON | keep the logo's data in flash (saves about 19 KB of SRAM) |
| `STARTUP_DEMO` | OFF | run the demo after the logo until input |
| `MACHINE_BANKS` | 2 | the Z80's 48 KB banks besides bank 0, in SRAM (each costs 48 KB; a third does not fit) |
| `PSRAM_BANKS` | the board's | the banks in the board's PSRAM instead (up to 15), and the rest a RAM disk |
| `VIDEO_DIAG` | OFF | bring-up diagnostics on the UART's TX: boot markers, the video core's timing, fault reports |
| `COPY_TO_RAM` | ON | run from SRAM; must stay ON |
| `USB_WA_*` | see `CMakeLists.txt` | workarounds for TinyUSB's RP2350 host (all OFF by default) |
| `HSTX_MODE` | | retired after v0.10.0: CMake refuses it and names `DVI_MODE` |

## Toolchain versions

Pinned in `toolchain.env`, the single source of truth for
`scripts/setup-toolchain.sh`: CMake, the Arm GNU Toolchain, picotool,
clang-tidy and mdBook, each with its SHA-256. To upgrade one, change its
version and checksum there; CI's toolchain cache is keyed on the file, so
the next run installs the new one.
pico-sdk, TinyUSB, Zimodem and c-ports are submodules under `lib/`;
z80pack (the Z80 core, z80asm, its tools' sources and picosim's disks),
Digital Research's CP/M sources (`lib/dri-cpm`), Intel's `plm80.lib`
source (`lib/intel80tools`), FatFs, F83 and WordStar 4 (`lib/wordstar`) are
vendored; each has an `UPSTREAM.md`.

## The CP/M disks

The built-in disks are made at every build (or once by `scripts/disks.sh`,
as CI does) by `src/disks/diskimg.cmake`, with nothing but the host's C
compiler and Python, and without the network:

- z80asm (z80pack's, built for the host) assembles the CP/M 2.2 boot loader
  and BIOS, this project's CP/M programs, z80pack's tools
  (`lib/z80pack/cpmtools`) and CP/M 3's boot loader;
- `cpmrun` (`src/machine/cpm/cpm3/cpmrun.c`: the firmware's Z80 machine on
  the host, with plain disk image files and a script typed at the
  console) boots picosim's CP/M 2.2 and CP/M 3 disks to run Digital
  Research's own tools on DRI's sources (`lib/dri-cpm`): MAC for CP/M
  2.2's CCP, BDOS and assembler utilities (`cpm22/build.sh`,
  `cpm22/dri22.py`); RMAC, MAC, LINK, SID and GENCOM for CP/M 3's BDOS,
  CCP, loader and programs, following John Elliott's makefile
  (`cpm3/dri3.py`); RMAC, LINK and GENCPM for `CPM3.SYS` and `CPMLDR.COM`
  with this project's BIOS (`cpm3/build.sh`);
- the PL/M programs (CP/M 2.2's PIP, STAT, ED, SUBMIT, LOAD; most of CP/M
  3's) are compiled on the host with Mark Ogden's C ports of Intel's
  PL/M-80 tools (`lib/c-ports`, `src/machine/cpm/plm80/build.sh`);
- `src/disks/diskimg_gen.py` puts the systems on the system tracks of
  blank images, adds the files, and compresses the images into the
  firmware. The few files no source exists for (DRI's XREF, INITDIR, HIST,
  TRACE, SDIR and CP/M 2.2's SID 3.0; z80pack's VIEW and VT100DYN; MLOAD,
  WordMaster) are vendored one by one in `lib/z80pack/picosim/files`, and
  DRI's MAC, RMAC, LINK and LIB, released only as programs, come from
  `lib/dri-cpm`.

`src/machine/cpm/README.md` gives the details, and `lib/dri-cpm/UPSTREAM.md`
lists the changes made to DRI's sources and what each built file was
checked against. The build does not compare its output with picosim's
binaries, as the sources are ours to change; `dri22.py --compare` and
`dri3.py --compare` do, by hand, with `CPMRUN` and `PLM80` set to a
build's tools:

```sh
G=$PWD/build/test/src/disks/generated
CPMRUN=$G/cpm3/cpmrun PLM80=$G/plm80 src/machine/cpm/cpm22/dri22.py --compare /tmp/out22
CPMRUN=$G/cpm3/cpmrun PLM80=$G/plm80 src/machine/cpm/cpm3/dri3.py --compare /tmp/out3
```

## This guide

`scripts/docs.sh` builds the guide: it builds `docgen` with the host tests
(`docs/guide/gen/docgen.c`), which renders the screenshots with the
firmware's own display code and writes the settings tables; runs the demo
machine's [script](tests.md#a-machine-run-by-a-script) for its pictures; turns the
screenshots into PNGs; writes the tables from headers (`gen_tables.py`:
the board pins, the hardware information items); runs mdBook over
`docs/guide/src`; and checks every link. Pages are Markdown in
`docs/guide/src/`, the table of contents is `SUMMARY.md`.
