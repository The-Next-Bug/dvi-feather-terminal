# Getting started

## What it needs

- a board the terminal runs on ([Boards](../start/boards.md)): every one
  has the TRS-80 in the release;
- an SD card, FAT32 ([SD card and USB sticks](../platform/storage.md)): the
  disks and the ROMs live there, in `/TRS80`;
- a USB keyboard ([USB keyboards and hubs](../platform/keyboard.md));
- a USB stick only to copy other ROMs or disks onto the card.

## Installing it

`dvi-trs80-<version>.zip` has a folder for each board with its
`FIRMWARE.UF2`. Either:

- from the running terminal (the better way): copy the board's
  `FIRMWARE.UF2` to the root of the SD card or a USB stick, open set-up
  (**F12**), its Exit tab, **Update the firmware**. It says
  `Another firmware` before it asks; **Y** installs it
  ([Firmware updates](../platform/firmware-update.md#changing-to-another-firmware)); or
- flash it over USB with BOOTSEL, as the terminal
  ([Flashing](../start/flashing.md#flashing-over-usb-bootsel)).

## Back to the terminal

The same way back: the terminal's `FIRMWARE.UF2` (from
`dvi-terminal-<version>.zip`) on the card or a stick, then **F12** for
set-up, its Exit tab, **Update the firmware** (**B** on the start screen opens
set-up too, without a card or ROMs); or BOOTSEL.
The terminal's settings are still there: each firmware keeps its own.

## The first start

At power-on the terminal's logo shows first, in the Colors setting's hue,
for up to 5 seconds (not in the 640x480 and 720x480 modes, which are too
low for it); a key takes it off, and **B** under it already opens set-up. Then the start screen, with the hardware found, shows for the rest
of the 10 seconds (a key ends it; **B** opens [set-up](settings.md), and the
machine starts when it closes). On a card without the ROMs it says what
is missing:

![The start screen on a new card](../images/generated/trs80-no-roms.png)

**B** opens [set-up](settings.md#set-up), before the ROMs are in place: on
its Storage tab, **The card**, **Install the built-in disks** installs
LS-DOS, LDOS, GAMES, LSGAMES, LSUTIL and LDUTIL, with the Model 4's ROMs and
[others](roms.md), into `/TRS80`, writes the [drive sets](disks.md#the-built-in-disks) and puts
LS-DOS into drive 0, with the Model 4's second ROM, `MODEL4G2.ROM`. (Done again later it
[replaces these disks](disks.md#the-built-in-disks), with all that was saved
on them.)

![The disks installed](../images/generated/trs80-drives.png)

With no settings saved yet on the board, set-up says so: **F10** saves them
and **Esc** leaves them as they are (the defaults); either way the machine
then starts from drive 0. (A card that has the ROMs already skips this
screen: set-up then opens by itself before the machine starts.) LS-DOS takes
the date and time from the board's [clock](../terminal/clock.md) and goes on to
`LS-DOS Ready`. Where the board does not know the time, LS-DOS asks for the date, as `12/30/26` (years from 1980 to 2079), and the time, which
Return passes over; then `LS-DOS Ready`. `DIR` lists the disk in drive 0.

A card prepared on a PC works as well: the ROM as `/TRS80/MODEL4.ROM`
(14,336 bytes; the Model 4's has CRC-32 1a92d54d, the Model III's
bddbf843), the disks beside it. The Storage tab's ROM row picks another ROM
file, and **ROMs from a USB stick** copies one from a stick.

## Starting and stopping

- The machine starts from drive 0 at power-on, after the start screen.
  With drive 0 empty it has no disk controller, as a Model 4 without a
  disk, and goes on to the ROM's BASIC: at `Cass ?` and `Memory Size?`
  press Return.
- **F11** is the reset button: the machine starts again from drive 0
  (**Reset the machine** on set-up's Machine tab does the same when set-up
  closes). **Cold boot** there starts it as from power-on.
- **F12** (or **Pause**) opens [set-up](settings.md); the machine stands
  still while it is open.
- Leave the system's disk in drive 0: LDOS and LS-DOS load parts of
  themselves from it all the time.

## The two systems

| | LS-DOS 6.3.1 | LDOS 5.3.1 |
|---|---|---|
| Mode | the Model 4's: 80x24, 4 MHz, 128 KB | Model III: 64x16, 2 MHz, 48 KB |
| Disk | `LSDOS`, put in drive 0 by **Install the built-in disks** | `LDOS`: put it in drive 0 ([Disks](disks.md#changing-disks)), then **F11** |
| Its BASIC | `BASIC` | `BASIC`, then Return at its two questions |
| Runs | Model 4 programs | Model III programs, many Model I ones; the [games](disks.md#the-games) |

`DIR` shows the visible files; `DIR :0 (I)` adds the invisible ones, BASIC
and FORMAT among them, and `DIR :0 (S,I)` the system's too. `LIB` lists the
commands. trs-80.com's
[LS-DOS page](https://www.trs-80.com/sub-reference-dos-lsdos-main.htm) has
the manuals, the history and the known bugs.
