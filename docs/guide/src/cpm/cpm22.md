# CP/M 2.2

`CPM22` is a 62K CP/M 2.2: Digital Research's CCP and BDOS with this
project's BIOS (`src/machine/cpm/bios.asm`), which knows eight drives, A-H,
each any of the three image formats (it asks the machine which, through
[port 08h](reference/ports.md#drive-format-08h)). The firmware's build
makes the whole disk: the CCP, the BDOS and CP/M's utilities from Digital
Research's sources, assembled and compiled for this system, on a blank
disk with the files listed below ([Building from
source](../hacking/building.md#the-cpm-disks)).

## Booting

Mount `CPM22` on A: ([installing the built-in disks](drives.md#the-built-in-disks-i) does) and reset with
**F11**, or switch the board on: it [boots by itself](start.md). Drive B: is usually `Z80TESTS`.

## Everyday use

- `DIR`, `STAT`, `TYPE`, `ERA`, `REN`, `PIP`, `ED`, `ASM`, `LOAD`, `DDT`,
  `DUMP`, `SUBMIT`, `XSUB` and `SYSGEN` are CP/M's own; Digital Research's
  `MAC`, `RMAC`, `LINK` and `SID` (3.0) are there too, and `SDIR`, `MLOAD`
  and MicroPro's WordMaster (`WM`).
- z80pack's tools: `BYE` stops the machine, `RESET` resets it (as
  **F11**), `CPU` names the processor, `MEMMAP` and `SURVEY` show the
  memory (`SURVEY.MAC` is its source), `VIEW` shows a text file a page at
  a time, `CLS` clears the screen. `SW8080` and `SWZ80` do nothing here:
  the machine has only a Z80.
- After changing a disk on a drive, type **^C** at the prompt so CP/M logs
  it in again.
- Return sends CR alone; backspace sends BS by default (set-up's Backspace
  sends), which CP/M takes as a rub-out.
- This project's tools are on the disk too: see [Tools](tools/index.md)
  and [Moving files](moving-files.md).

## SYSGEN

`SYSGEN` copies the system tracks (the boot loader, CCP, BDOS and BIOS)
from one disk to another, or from a file to a disk, as DRI's does, with
two changes: any drive A-H, and only 8" floppy images, the only format
with system tracks (on a hard-disk image it would overwrite the
directory, so it says `NO SYSTEM TRACKS THERE` and asks again). To make a
blank floppy bootable:

```
A>SYSGEN
SYSGEN VER 2.0
SOURCE DRIVE NAME (OR RETURN TO SKIP)A
SOURCE ON A, THEN TYPE RETURN
FUNCTION COMPLETE
DESTINATION DRIVE NAME (OR RETURN TO REBOOT)C
DESTINATION ON C, THEN TYPE RETURN
FUNCTION COMPLETE
DESTINATION DRIVE NAME (OR RETURN TO REBOOT)
```

There is no `MOVCPM`: the firmware's build assembles the system for 62K
(`CPM22_MSIZE` in `src/disks/diskimg.cmake`).

## The serial port

The board's serial port is CP/M's reader and punch (RDR: and PUN:), at
SET-UP's line settings and flow control:

```
A>PIP PUN:=REPORT.TXT
A>PIP CAPTURE.TXT=RDR:
```

PIP reads from the reader until a ^Z (1Ah), so end what the other side
sends with one. Sending to the punch, PIP adds 40 NULs (00h) of paper-tape
leader before and after the file, and a ^Z at the end; CP/M 3's PIP
does not. The printer (LST:) is ports 05h/06h: see [Printing](printing.md),
which takes TTY2 over (RDR: and PUN: then get nothing). The BIOS ignores the
IOBYTE: RDR: and PUN: are always the serial port, CON: always the screen
and keyboard.

## Time

CP/M 2.2 has no clock commands, but programs can read the machine's clock
(ports 41h/42h). Set the time on set-up's Clock & Sound tab (SET-UP's
**B**; see [Clock](../terminal/clock.md#setting-it)).
