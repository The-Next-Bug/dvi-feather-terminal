# CP/M 3

Banked CP/M 3 (CP/M Plus) is built in: mount `CPM31` on A: and `CPM32` on
B: on set-up's [Storage tab](../platform/setup.md#the-storage-tab) (**F12**, **B**) (or pick the `CPM3`
[drive set](drives.md#drive-sets)) and boot. Mount `CPM22` on A: again to go back.

## The system

- The banked system uses bank 1, so every build runs it; it has a 61K TPA.
- Its BIOS is this project's (`src/machine/cpm/cpm3/bnkbios3.asm`, made
  into `CPM3.SYS` when the firmware is built): eight drives, A-H, each any
  of the image formats, as under CP/M 2.2.
- Mounting another image on a drive while CP/M 3 runs needs no `^C`: the
  BIOS tells the BDOS the media changed.
- `CPM32` is an 8 MB disk with the second disk's tools (`GENCPM`, `COPYSYS`,
  `PATCH`, `INITDIR`, `MAC`, `RMAC`, `LINK`, `LIB`, `XREF`, z80pack's `BYE`,
  `RESET`, `CPU`, `CLS`, MicroPro's WordMaster) and room to spare.
- It is Digital Research's CP/M 3 as John Elliott rebuilt it in 1998 from
  DRI's sources, with DRI's patches 1-18 (but 5 and 9): dates past 1999 in
  `DATE`, `DIR` and `SHOW`, `SETDEF [US]`, `[UK]` and `[YMD]` for the date
  format, and a CCP fix (after a failed command, a `:` command on the same
  line is skipped). The firmware's build makes the BDOS, the CCP, the
  loader and every utility but `INITDIR`, `XREF`, `HIST` and `TRACE` from
  those sources (DRI released `MAC`, `RMAC`, `LINK`, `LIB` and `XREF` only
  as programs), and the disks from blank ones ([Building from
  source](../hacking/building.md#the-cpm-disks)).

## Search path and defaults

The BIOS sets `SETDEF`'s defaults at every cold boot:

- programs are found on the default drive, then A:, then B:, so `XLS`,
  `XPIP`, `XERA`, `MEM`, `HWINFO`, `AYTEST`, `AYPLAY`, `AYTRACK` and
  `WORMS` on `CPM32` run from any drive;
- COM files before SUB files;
- temporary files on B:, not the nearly full A:.

`README.TXT` on `CPM31` describes them and how to change them with a
`SETDEF` line in `PROFILE.SUB` (which otherwise only loads `VT100DYN`).

CP/M 3 shows the user number in its prompt (`3A>`) and finds system files
in user 0 from any user area.

## The serial port

CP/M 3 has two character devices: `TTY1`, the screen and keyboard, and
`TTY2`, the board's serial port at SET-UP's line settings and flow control.
AUX: (AUXIN: and AUXOUT:) is `TTY2` from the cold boot:

```
A>PIP AUX:=REPORT.TXT
A>PIP CAPTURE.TXT=AUX:
A>DEVICE CONOUT:=TTY1,TTY2
```

PIP reads AUX: until a ^Z (1Ah). `DEVICE` shows and changes the
assignments; the last line above sends console output to the serial port
as well as the screen (`DEVICE CONOUT:=TTY1` stops it). LST: is `LPT`, the
printer on ports 05h/06h: see [Printing](printing.md), which takes TTY2
over (AUX: then gets nothing). `DEVICE LST:=NULL` turns it off.

`TTY2` starts at SET-UP's baud rate, and `DEVICE` can change it (no space
before the bracket):

```
A>DEVICE TTY2[9600]
A>DEVICE TTY2
```

The second line shows the rate in use. CP/M 3 knows rates from 50 to
19200 baud only, so at SET-UP's 38400 and above it shows `NONE`.
Rates below 134 are too slow for the board's UART and are left as they
were. Data bits, parity, stop bits and flow control stay SET-UP's. The
new rate lasts until the machine is reset (**F11**) or SET-UP's settings
are saved, and is never saved itself. While it is in use, the terminal's
status line and `HWINFO` show it.

## Date and time

`DATE` shows the date and time, and `DATE SET` sets them, together with the
board's real-time clock chip where it has one, so the time survives
power-off. See [Clock](../terminal/clock.md).

## Rebuilding CPM3.SYS

`CPM3GEN` holds the BIOS sources and `GENCPM.DAT`, `GENCPM`, the RELs, SPRs
and the `CPM3.SYS` the firmware's build made from them; `SYSGEN.SUB` lists
the steps (`RMAC` and `LINK` are on `CPM32`). To change the BIOS, edit its
source, assemble and link it, run `GENCPM`, and copy the new `CPM3.SYS` to
`CPM31`. `CPMLDR.SUB` links `CPMLDR.COM`, the loader on `CPM31`'s system
tracks, from `CPMLDR.REL` and `LDRBIOS.ASM`; `COPYSYS` copies the system
tracks (and `CPM3.SYS`) to another 8" floppy. It takes drives `A` to `H`
and copies system tracks only from and to an 8" floppy: a hard disk image
has no system tracks, and writing them would overwrite its directory, so
COPYSYS says `No system tracks there` and asks again (as CP/M 2.2's
`SYSGEN` does). `CPM3.SYS` itself may come from and go to any drive. See
[Writing a BIOS](reference/bios.md).
