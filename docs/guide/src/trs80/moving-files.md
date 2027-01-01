# Moving files

The disks `LSUTIL` (for LS-DOS) and `LDUTIL` (for LDOS) have commands that move
files between TRS-80 disks and the folder `/XFER` on the SD card or a USB stick.
Each works as the system's own command of that name without the X; the card is a
drive called `:SD`, the stick `:USB`.

| Command | As | |
|---|---|---|
| `XDIR` | `DIR` | lists `/XFER` |
| `XCOPY` | `COPY` | copies one file |
| `XBACKUP` | `BACKUP` | copies many |
| `XREMOVE` (LS-DOS), `XKILL` (LDOS) | `REMOVE`, `KILL` | erases files in `/XFER` |

With them comes [`WORMS`](#worms).

Pick the set `LSUTIL` or `LDUTIL` (**Set** on set-up's [Storage
tab](../platform/setup.md#the-storage-tab), Return, then Esc and **F11**): the
system is in drive 0, the commands in drive 1. Without these disks on the card,
[install the built-in disks](disks.md#the-built-in-disks) first. To have
them on your [hard disk](disks.md#hard-disks): `BACKUP :1 :4`.

Sources: `src/trs80/dos/` (`xdir.asm`, `xcopy.asm`, `xbackup.asm`,
`xremove.asm`, `worms.asm`, and what they share, `xlib.asm` and `xfile.asm`),
`src/trs80/trs80_frehd.c` (the ports they use, FreHD's).

## XDIR: list

```
XDIR [-][name/ext][:SD | :USB] [(N)]
```

Lists names, sizes in bytes and dates; `:SD` if nothing is said. A full screen
waits for a key, with `(N)` it does not. BREAK (Esc) stops this and the other
commands.

| | |
|---|---|
| `XDIR` | everything on the card |
| `XDIR /TXT:USB` | the stick's `/TXT` files |
| `XDIR -/DVR` | all but the `/DVR` files |

Part of a name stands for all that begin so, and `$` for any one character, as
with `DIR`.

LDOS and LS-DOS take names of letters and digits, a letter first. A PC's file with
another name shows as it is there, with a `*`; a long name shows in its short form
(`LONGFI~1.TXT`).

## XCOPY: copy one file

```
XCOPY file1 file2 [(BIN)]
```

One of the two is on `:SD` or `:USB`, the other on a disk. What the second name
leaves out is as in the first.

| | |
|---|---|
| `XCOPY NOTES/TXT:0 :SD` | a file to the card |
| `XCOPY NOTES/TXT:SD :1` | and from it to drive 1 |
| `XCOPY NOTES/TXT:0 OLD/TXT:USB` | to the stick, with a new name |
| `XCOPY "READ-ME.1ST":SD README/TXT:1` | a file whose name the system cannot have: in quotes, and a new one for it |

A file of the same name at the destination is replaced. If a copy cannot be
finished (the disk is full, BREAK), nothing half made is left, but the
file it was replacing may be gone.

## XBACKUP: copy many

```
XBACKUP [-][name/ext]:d :d [(QUERY,SYS,INV,NEW,OLD,BIN)]
```

| | |
|---|---|
| `XBACKUP :1 :SD` | drive 1's files to the card |
| `XBACKUP /BAS:SD :4` | the card's `/BAS` files to the hard disk |
| `XBACKUP -/CMD:0 :USB (NEW)` | all but the `/CMD` files, those the stick does not have |

| Option | |
|---|---|
| `QUERY` | asks for each file: **Y** or **N** |
| `SYS`, `INV` | system and invisible files too; `BOOT/SYS` and `DIR/SYS`, the disk's own, never |
| `NEW` | only files the destination does not have |
| `OLD` | only files it has |
| `BIN` | every byte as it is ([below](#text-and-line-ends)) |

Files whose names the system cannot have are named and left out: `XCOPY` can take
them. Only the files are copied: not their passwords, dates or whether they are invisible.

## XREMOVE and XKILL: erase

```
XREMOVE file [file ...]
```

`XREMOVE OLD/TXT:SD NOTES/TXT:USB` erases files in `/XFER` by their full names.
For files on a disk there is `REMOVE` or `KILL`.

## Text and line ends

The TRS-80 ends a line with CR, a PC with CR LF or LF. `XCOPY` and `XBACKUP` turn
them round where that is safe, and say `(text)` after the file. They read all of
it first:

- **Text** has only printable characters, tabs, form feeds and line ends, all of these
  of the one kind: CR on a disk, CR LF or LF on the card. With any other byte
  in it, or line ends of two kinds, a file is copied as it is, byte for byte.
- Programs, drivers, disk images, archives and the like (`/CMD`, `/DVR`, `.HDV`,
  `.ZIP` and more) are never changed, whatever is in them.
- `(BIN)` changes nothing, in either direction.

To the card the lines end with CR LF. So a file that had LF alone comes back from
a TRS-80 disk with CR LF. A data file that happens to look like text is changed
too, and is as it was once it is copied back: if a program on the PC
is to read it, use `(BIN)`. BASIC programs are not text unless saved with `,A`.

## WORMS

```
WORMS [(N=number,L=length,D=milliseconds,F,T)]
```

Worms wandering about the screen, after BSD's worms(6); any key ends it.

| Option | |
|---|---|
| `N=` | how many, 1 to 40 (3) |
| `L=` | how long, 2 to 255 (16) |
| `D=` | the wait between steps, to 255 (40); 0: as fast as it goes |
| `F` | a field of dots for them to eat |
| `T` | they leave a trail |

`WORMS (N=40,L=30,F)` is a good start. ([The CP/M one](../cpm/tools/worms.md) has
colors.)

## On a real FreHD

The commands use FreHD's own file commands and should run there too, with a folder
`/XFER` on its card; this has not been tried. It has no USB stick, and cannot erase
files: `XREMOVE` says so.
