# Drives and disk images

The machine has eight drives, A-H. Its disks are image files in `/DISKS80`
on the SD card, so a PC can copy them on and off, in three formats told
apart by their size (all 128-byte sectors, stored track by track):

| Format | Size | Geometry | CP/M capacity | cpmtools |
|---|---|---|---|---|
| 8" floppy (z80pack picosim) | 256256 bytes | 77 tracks x 26 sectors | 241 KB, 64 files | `ibm-3740` |
| 4 MB hard disk (z80pack cpmsim) | 4177920 bytes | 255 x 128 | 4080 KB, 1024 files | `z80pack-hd` |
| 8 MB hard disk | 8355840 bytes | 256 x 255 | 8160 KB, 1024 files | `dvi-hd8` |

cpmtools knows the first two; the 8 MB one is in `docs/cpmtools-diskdefs`
in the source: add it to cpmtools' `diskdefs` file, then for example
`cpmls -f dvi-hd8 DISK.DSK`. See [File formats](../reference/file-formats.md).

Drive A must hold a bootable 8" floppy: CP/M reloads itself from its system
tracks on every warm boot.

## Mounting

Disks are mounted in SET-UP's Drives panel (below), while CP/M runs or from
the [start screen](start.md).

The assignments are kept in `/DISKS80/DRIVES.CFG`. CP/M 2.2 sees a changed
drive after a warm boot, so type **^C** at the prompt afterwards (as after
swapping floppies); CP/M 3 sees it at once; under MP/M II type `DSKRESET`.
Don't change a drive a program is using.

## The Drives panel

F12 opens SET-UP; **D** opens the Drives panel: what is mounted on A-H, and
a way to change it. With no disks on the card it opens on its Disks page.
[Setting up an SD card](new-card.md) goes through the common jobs step by
step.

![The Drives panel](../images/generated/drivepanel.png)

| Key | Action |
|---|---|
| Up, Down | select a drive (or the Set row) |
| Left, Right, Space | pick a disk image from the card for it |
| Return | mount the choices and save them |
| **S** | save the drives as a named set (type a name of up to 8 letters and digits; an existing name is replaced) |
| **R**, Delete | remove the set shown (after **Y**) |
| Tab | the Disks page (below) |
| Esc | back to SET-UP |

## The Disks page

Tab in the Drives panel switches to a list of every disk image on the
card (and the RAM disk), with its format and the drive it is mounted on;
Tab again goes back to the drives.

![The Disks page](../images/generated/diskspanel.png)

| Key | Action |
|---|---|
| Up, Down, Page Up, Page Down, Home, End | select a disk (the list scrolls; `^` and `v` show there are more above or below) |
| **R** | rename the disk: type its new name (up to 8 letters and digits), Return. A mounted disk stays mounted under the new name, and the drive sets naming it are changed to match |
| **N** | make a new blank disk: type its name, Return, pick the format with Left and Right, Return. An 8 MB disk takes a while; the panel shows how far it is |
| **D**, Delete | delete the disk and everything on it (after **Y**). A mounted disk is unmounted first; drive sets naming it leave it out from then on |
| **I** | install the [built-in disks](#the-built-in-disks-i) on the card |
| **F** | [format the card](#formatting-the-card-f) |
| **C** | look at the card again, put in or changed since; also on the drives' page. It may be another card, with other disks under the running CP/M, so the machine stops when SET-UP closes: **F11** starts it again. Cards are better changed [with the power off](start.md) |
| Esc | back to SET-UP |

The RAM disk can be neither renamed nor deleted. Deleting a disk CP/M is
using is like pulling out a floppy: CP/M reports errors on that drive
until another disk is mounted.

## The built-in disks (I)

The firmware carries these disk images, compressed in flash, to start a
blank card with. **I** on the [Disks page](#the-disks-page) writes them to
the card and mounts `CPM22` and `Z80TESTS` if drives A and B are empty. If
some are on the card already it asks first: **Y** replaces them, losing
changes to them, **N** only adds those missing, Esc cancels. After
replacing them a running CP/M is stopped when SET-UP closes; **F11** boots it
again.

| Image | Format | Contents |
|---|---|---|
| `CPM22` | 8" floppy | CP/M 2.2 (boots) with its tools, [MEM](tools/mem.md), [HWINFO](tools/hwinfo.md), [WORMS](tools/worms.md), [XLS, XPIP, XERA](moving-files.md), [AYTEST](tools/aytest.md), [AYPLAY](tools/ayplay.md) and its tunes, [AYTRACK](tools/aytrack.md), z80pack's `BYE`, `RESET`, `CPU`, `MEMMAP`, `SURVEY`, `VIEW`, `CLS` ([CP/M 2.2](cpm22.md#everyday-use)) |
| `Z80TESTS` | 8" floppy | [TERMTEST](tools/termtest.md), [ALTSCR](tools/altscr.md), and the Z80 instruction exercisers `EXZ80DOC` and `EXZ80ALL` (about 10 minutes each) and `CPUTEST`. `PRELIM` needs an emulator that runs block moves in one go and wrecks CP/M here: reset after it |
| `EMPTY` | 8" floppy | a blank disk |
| `CPM31` | 8" floppy | [CP/M 3](cpm3.md) (boots) |
| `CPM32` | 8 MB | CP/M 3's tools, with this project's tools added |
| `CPM3GEN` | 8" floppy | CP/M 3's BIOS sources and what builds `CPM3.SYS` and `CPMLDR.COM` |
| `MPM1` | 8" floppy | [MP/M II](mpm.md) (boots) |
| `MPM2` | 8 MB | MP/M II's tools, XIOS source and what builds `MPM.SYS`, with this project's tools added |
| `F83` | 8 MB | [F83 Forth](f83.md) |
| `WS4` | 8 MB | [WordStar 4](wordstar.md), installed for the VT100 |

It also writes these [drive sets](#drive-sets) when they are
missing: `CPM22` (CPM22, Z80TESTS), `CPM3` (CPM31, CPM32), `MPM`
(MPM1, MPM2) and `WS4` (CPM31, CPM32, WS4 on C:, and on H: the RAM disk,
or on boards without PSRAM `WSTEMP`, a blank 4 MB disk it makes when
missing, for [WordStar's temporary files](wordstar.md#temporary-files-on-h)).

## Formatting the card (F)

**F** on the [Disks page](#the-disks-page), for a new card or one the
firmware cannot read ("no FAT file system"). Everything on the card is lost,
so it asks you to type `FORMAT` and Return first (Esc or anything else
leaves the card alone). A running CP/M is stopped when SET-UP closes.

The format follows the card's size: up to 2 GB FAT16 (FAT12 on the
smallest), FAT32 above it (4 KB clusters below 4 GB, 32 KB up to 64 GB,
64 KB beyond), in one partition with the clusters on 4 MB boundaries, as
the SD Association lays cards out.
Cards over 32 GB get FAT32 rather than exFAT, which the firmware does not
read; PCs read FAT32 cards of any size. A large card takes some seconds.
Then **I** puts the built-in disks on it.

## Drive sets

The Set row above A: steps through named sets of disks, each filling in
A-H; Return mounts them. It shows the set the drives match. To switch
systems, pick a set, Return, then **F11** (reset).

Sets are files in `/DISKS80/SETS`, `NAME.SET`, one line a drive as in
`DRIVES.CFG`, so they can be written on a PC too:

```
A=CPM31
B=CPM32
E=HD8
```

Drives left out are empty; a disk not on the card is left out (the panel
says how many). Installing the built-in disks (**I**) writes four to start
with, `CPM22`, `CPM3`, `MPM` and `WS4`, if they are missing; after that
they are yours to change or remove. At most 16 sets.

## The RAM disk

On boards with PSRAM (`frankless`, `feather-rp2350-hstx-psram` and its
Adalogger variant) the PSRAM left over after the Z80's banks is a drive
image named `RAMDISK`, in the panel's list (also
without a card), beside the card's images. It is the largest format that
fits: a 4 MB hard disk with an 8 MB PSRAM (an 8 MB one with
16 MB); the start screen says which.

It is fast and wears nothing, but it starts blank at power-on and every
restart (a Mode change, SET-UP's R, a firmware update) and is lost at
power-off: copy what you want to keep to a card image (`PIP`). It keeps its
files while the board runs, also when unmounted or after **F11**.
`DRIVES.CFG` and the sets can name it like any image (a `RAMDISK.DSK` on
the card is never used, and **N** does not make one).
