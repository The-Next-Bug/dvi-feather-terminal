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
`cpmls -f dvi-hd8 DISK.DSK`. See [File formats](reference/file-formats.md).

Drive A must hold a bootable 8" floppy: CP/M reloads itself from its system
tracks on every warm boot.

## Mounting

Disks are put into the drives on [set-up's Storage
tab](../platform/setup.md#the-storage-tab): **F12**, then Tab to Storage, while CP/M runs or from the [start screen](start.md). Each drive's
row picks its disk with Left and Right; Return or **F10** puts the picks in.
[Setting up an SD card](new-card.md) goes through the common jobs step by
step.

![The Storage tab, the built-in disks installed](../images/generated/terminal-setup-storage.png)

The assignments are kept in `/DISKS80/DRIVES.CFG`. CP/M 2.2 sees a changed
drive after a warm boot, so type **^C** at the prompt afterwards (as after
swapping floppies); CP/M 3 sees it at once; under MP/M II type `DSKRESET`.
Don't change a drive a program is using.

Taking the machine's disks away resets it when set-up closes: replacing
the built-in disks, formatting the card, or having it look at the card again (**Look at the card
again**), which may be another one. The RAM disk is in the drives' lists
too; it can be neither renamed nor deleted.

## The built-in disks

The firmware carries these disk images, compressed in flash, to start a
blank card with. **Install the built-in disks** on the Storage tab's **The
card >** writes them to the card and mounts `CPM22` and `Z80TESTS` if drives
A and B are empty.

**Those on the card already are replaced, and what was saved on them is
lost** (it asks first). Keep your files on disks of your own; see [After a
firmware update](new-card.md#after-a-firmware-update).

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

## Drive sets

The Storage tab's Set row puts a [named set](../platform/drives.md#drive-sets) of
disks into A-H at once. To switch systems, pick a set, Return, then reset
the machine (the Machine tab's **Reset the machine**, or **F11** after
set-up). The sets are in `/DISKS80/SETS`. Installing the built-in disks
writes four to start with, `CPM22`, `CPM3`, `MPM` and `WS4`, if they
are missing.

## The RAM disk

On boards with PSRAM (`frankless`, `feather-rp2350-hstx-psram` and its
Adalogger variant) the PSRAM left over after the Z80's banks is a drive
image named `RAMDISK`, in the drives' lists (also
without a card), beside the card's images. It is the largest format that
fits: a 4 MB hard disk with an 8 MB PSRAM (an 8 MB one with
16 MB); the start screen says which.

It is fast and wears nothing, but it starts blank at power-on and every
restart (a Mode change, set-up's restart, a firmware update) and is lost at
power-off: copy what you want to keep to a card image (`PIP`). It keeps its
files while the board runs, also when unmounted or after **F11**.
`DRIVES.CFG` and the sets can name it like any image (a `RAMDISK.DSK` on
the card is never used, and **New blank disk** does not make one).
