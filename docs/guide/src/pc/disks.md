# Disks and the card

The PC has two floppy drives, A: and B:, and two IDE hard disks, C: and D:.
Their disks are image files on the SD card, picked on set-up's **Storage**
tab (**Ctrl+Alt+F12**). How to pick, make, rename and delete them, and drive
sets, is as [on every machine](../platform/drives.md); this page is what is
the PC's own.

![The Storage tab](../images/generated/letni-pc-storage.png)

| Drive | Images | A change |
|---|---|---|
| A:, B: | exactly 360, 720, 1,200 or 1,440 KB; either drive takes any | at once, while the PC runs |
| C:, D: | whole 512-byte sectors, 1 MB to 4 GB (FAT32's limit for a file) | starts the PC again |

They are raw images, named `*.IMG` in `/LETNIPC`.

A large image is quickest when it lies on the card in few pieces. One copied to
a card that has been used for a while can be in many; above 511 the disk gets
slower the further in a program reads. Copied to a freshly formatted card, it is
in one piece.

To change a floppy while a program waits for it, press Ctrl+Alt+F12, pick
the image and leave set-up; DOS notices.

DOS up to 6.22 wants partitions of 2 GB at most; versions before 4, 32 MB.
Programs that copy-protect a floppy by its format do not work: an image has
only the sectors' data.

## What it boots from

A: if there is a disk in it, then C:. **Boot from** on the **Machine** tab
can leave A: out (`C: only`). A floppy with no system on it says `Not a
system disk`: take it out in set-up and press a key.

## A new disk

**Disks on the card >** on the Storage tab makes blank images: **Blank
disk's format**, then a name at **New blank disk**.

- **A floppy** of 360 KB, 720 KB, 1.2 MB or 1.44 MB is formatted, ready for
  files.
  To start the PC from it, start from `DOSTEST` as C: and run `SYS A:`.
- **A hard disk** of 20, 40, 100, 250 or 500 MB, 1 or 2 GB is empty, as a
  real new one. Put it in D:, run `FDISK` in DOS to partition it, restart the
  PC, then `FORMAT D:`. `DOSTEST` has `FORMAT` and `SYS`, but no `FDISK`. Only its start is written when it is made: the rest
  holds what the card had there before.

## The files on the card

| File in `/LETNIPC` | What | From |
|---|---|---|
| `BIOS.BIN` | the BIOS: SeaBIOS, 128 KB | the firmware |
| `VGABIOS.BIN` | the VGA BIOS: SeaBIOS's | the firmware |
| `VIDTEST.IMG` | our [video tests](test-disks.md#vidtest-the-screen), a hard disk | the firmware |
| `BENCH.IMG` | a [CPU benchmark](test-disks.md#bench-the-cpu), a hard disk | the firmware |
| `DOSTEST.IMG` | a small FreeDOS hard disk with `FORMAT`, `SYS`, `EDIT` and [other tests](test-disks.md#dostest-other-peoples-tests) | the firmware |
| `TOOLS.IMG` | a floppy with [tools](#the-tools-floppy) for DOS | the firmware |
| `FREEDOS.IMG` | the disk C: starts with | you ([Getting started](overview.md#getting-started)) |

### Installing the firmware's files

Set-up's **Storage** tab, **The card**, **Install the built-in disks** puts
the firmware's files on the card. **Do it again after each firmware
update**: the BIOS belongs to the firmware, and an update does not change
the card.

It replaces the three test disks and `TOOLS`, with anything saved on them, and the two
BIOS files where they are not this firmware's. When there is something to
replace it asks first; the PC then boots cold. Your other images stay.

### The tools floppy

Put `TOOLS` in A: in set-up. It may stay there: the PC starts from C: all the
same. `README.TXT` on it says how each tool is used.

`CLRBAD` clears the marks that ScanDisk puts on clusters it cannot read. On an
image larger than 504 MB they are wrong if ScanDisk ran under letni-pc v0.24.0
or older, which could not reach the rest of the disk. Keep a copy of the image
first; there is no undo.

```
A:\CLRBAD C:       counts the marks, changes nothing
A:\CLRBAD C: /W    clears them; then restart the PC
```

It does FAT12 and FAT16, on DOS 4 or later, not under Windows. On a computer,
`tools/clear_bad_clusters.py` in the source does the same to an image file, FAT32
too, and keeps what it changes in a file for `--undo`.

### Another BIOS

Under each ROM's row the Storage tab says whether the file is `SeaBIOS, this
firmware's` or `unknown`: another version's, or your own. To keep a BIOS of
your own, give it another name than the two above and pick it there: the
install leaves it alone.

### Making them from the source

`scripts/pc-card.sh` makes all of the files in
`build/letni-pc-card/LETNIPC`; copy that folder to the card's root. It builds
SeaBIOS from `lib/seabios` with our configuration and patches
(`src/pc/seabios/`) and the test disks from `test/pcbench`, `test/pcvideo`
and `test/dostests`, and takes FreeDOS's image out of
`assets/pc/FD14-LiteUSB.zip`, its release as published.
