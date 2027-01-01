# The TRS-80 Model 4

The TRS-80 firmware turns the same boards into a Tandy TRS-80 Model 4: a
Z80 with 128 KB of RAM, its ROM, a floppy disk controller with four drives,
and its 80x24 and 64x16 screens on the DVI output, with a USB keyboard as
its keyboard. It boots LS-DOS 6.3.1, the Model 4's own system, and, in the
Model 4's Model III mode, LDOS 5.3.1 and the Model III's programs. Both
systems and a disk of games are built in.

![LS-DOS's directory of its system disk](../images/generated/trs80-lsdos.png)

It is a firmware of its own, `trs80.uf2`, released beside the terminal's in
`dvi-trs80-<version>.zip` ([Flashing](../start/flashing.md#the-release-zip)).
Installed, it replaces the terminal until the terminal is installed again;
each keeps its settings in its own part of the flash.
[Getting started](start.md) has the way there and back.

Sources: `apps/trs80/` (the program: `model4.c` its ROM, disks and
settings, `model4_keys.c` the keyboard page, `serial_glue.c` the serial
line, `main.c` the board around it),
`src/trs80/` (the machine), `src/ui/shell.c` (the start screen and menu it
shares with the other machines), `src/disks/` (the disk images).

## What it has

- **The Model 4** as Tandy built it first (not the 4P or 4D): the Model 4's
  ROM starts it in its Model III mode, 64x16 at 2 MHz, as on the real one;
  LS-DOS switches it to the Model 4's mode, 80x24 at 4 MHz, with its RAM
  banks.
- **Memory**: 128 KB on every board (64 KB is a build option,
  `BOARD_TRS80_RAM_KB` in [the board's header](../hacking/boards.md)).
- **Disks**: four floppy drives, DMK images in `/TRS80` on the SD card,
  changed while the machine runs ([Disks](disks.md)).
- **Screen**: 64x16 and 80x24, inverse video, double-width characters and
  the block graphics of its character set, in white, green, amber or blue,
  stretched or as on its tube ([Set-up](settings.md)).
- **Keyboard**: a PC key types what it says; the Model 4's own keys are on
  keys of their own ([Keyboard](keyboard.md)).
- **Speed**: the machine's own (2 or 4 MHz, as the program asks), or 2, 4,
  8 or 12 MHz, or free running ([not yet reliable](settings.md#set-up)).
- **ROMs**: the Model 4's, both generations, with Frank Durda's XDROM and
  XROM, the Model III's, and two diagnostics, the XDROM's and Adrian
  Black's, installed on the card with the
  built-in disks ([ROMs](roms.md)); others can be copied from a USB stick.
- **RS-232 port and printer** on the board's serial port, one or the other, or
  both taking turns on a WiFi modem:
  the printer prints over WiFi through a Zimodem, as the CP/M machine's
  ([Serial port and printer](serial.md)).
- **Sound**: the Model 4's one-bit speaker (port 90h: LS-DOS's `@SOUND`, its
  BASIC's `SOUND`), and the cassette output (port FFh), which many games play
  through, as Frogger does in two voices, on a board with a DAC.

## What it does not have (yet)

- cassettes: nothing to load from or save to (the sound of the cassette output
  is there, above);
- starting from a hard disk (they [work as drives 4 to 7](disks.md#hard-disks));
- the high-resolution graphics board;
- the Model 4P's boot ROM.

Programs that need one of these do not find it, as on a machine without it.

## In this part

- [Getting started](start.md): installing it, the first start, the way back
  to the terminal.
- [Disks](disks.md): the built-in disks and the games, changing disks,
  making and converting images.
- [Set-up](settings.md): the display, colors, clock, speed, reset and cold boot.
- [Keyboard](keyboard.md): which PC key is which of the Model 4's.
- [Serial port and printer](serial.md): the RS-232 port, printing over
  WiFi.
- [Troubleshooting](troubleshooting.md).
