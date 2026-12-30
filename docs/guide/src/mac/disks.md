# Disks

The Mac's disks are image files in `/MAC` on the SD card, picked on set-up's
**Storage** tab (**Ctrl+Alt+F12**). How to pick, make, rename and delete them, and
drive sets, is as [on every machine](../platform/drives.md); this page is what is
the Mac's own.

| Drive | Images | A change |
|---|---|---|
| 0, 1, 2, 4, 5, 6 | hard disks (`*.HDA`), or CDs (`*.ISO`) | starts the Mac anew |
| 3 (CD-ROM) | CDs only | [while the Mac runs](#changing-a-cd) |
| FD | floppies (`*.DSK`, `*.IMG`) | [while the Mac runs](#floppies) |

The numbers are SCSI IDs; the Mac itself is 7. It starts from the disk its Startup
Disk control panel names, else from the first it finds with a system on it.

**Shut the Mac down before you change a hard disk**, with **Shut Down** in the
Finder's Special menu: the disk is changed at **Return**, the Mac starts anew when
set-up closes, and what the system had not written yet is lost.

## The images

| File | What it must be |
|---|---|
| `*.HDA` | a whole disk, with Apple's driver and partitions on it, as BlueSCSI and similar SCSI drives use them. An image of a bare volume, as some emulators make, does not start |
| `*.ISO` | a CD-ROM of 2,048-byte sectors; only read |
| `*.DSK`, `*.IMG` | a floppy of 400 KB, 800 KB or 1.4 MB: its sectors alone, or as Disk Copy 4.2 makes them. Disk Copy's are write protected |

- Names have up to eight characters before the dot. Of images with the same name
  only one is seen: the hard disk, then the CD.
- Keep volumes to 2 GB, the most that System 7.1 takes; FAT32 files end at 4 GB.
- A CD's audio tracks do not play.

## Changing a CD

Drive 3 is there also when it is empty. It needs Apple's CD-ROM extension in the
Mac's System Folder, which System 7.5.3's Easy Install puts in.

1. Put the CD away in the Finder: drag it to the Trash, or select it and press
   **Command+Y**.
2. In set-up pick another at **Drive 3 (CD-ROM)**, **Return**, and leave.
3. It is on the desktop a few seconds later.

While the Mac still uses a CD, changing it starts the Mac anew. A CD put away
is back after a restart. Another drive that had a CD in it when the Mac started
works in the same way until the next start.

## Floppies

A floppy goes in while the Mac runs, and as on a real Mac only Mac OS puts it
out: drag it to the Trash, or select it and press **Command+E** (that leaves its
gray icon, and the Mac asks for the disk again when it needs it). It is out of its
drive in set-up then. Picking another in set-up while one is in starts the Mac
anew.

The Mac starts from a floppy with a system on it if it is in at the start.

## A new disk

**Disks on the card** on the Storage tab makes blank images: **Blank disk's
format**, then a name at **New blank disk**.

- **A floppy** of 400 KB, 800 KB or 1.4 MB: the Mac offers to initialize it when
  it goes in.
- **A hard disk** of 20, 40, 80, 160, 250 or 500 MB, 1 or 2 GB: empty, as a real
  new one. The Finder does not show it until it is initialized with **Apple HD SC
  Setup** ([how](start.md#installing-system-7-on-a-hard-disk)).

## The parameter RAM

What a Mac keeps while it is off (the startup disk, the colors, the volume) is in
`/MAC/PRAM.BIN`, written a second or two after a change. To "zap the PRAM", delete
that file on a PC; the Mac makes it anew.
