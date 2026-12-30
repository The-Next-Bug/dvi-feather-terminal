# Getting started

You need:

- a board with PSRAM: the Frankless, or a Feather RP2350 HSTX with PSRAM
  ([Boards](../start/boards.md));
- an SD card (FAT32), a USB keyboard and a USB mouse; on a Feather also a hub
  for the two and 5 V for its USB port, as from a powered OTG adapter
  ([USB keyboards and hubs](../platform/keyboard.md#connecting-one));
- the Macintosh LC's ROM, as a file;
- System 7, on a CD-ROM image or a hard disk image.

## The ROM

The firmware needs the LC's own ROM: 512 KB, CRC-32 `71681726`, Apple's
checksum `350EACF0`. It is Apple's, so it is not in the release, and there is no
free one in its place. The [ROM archive on
archive.org](https://archive.org/details/mac_rom_archive_-_as_of_8-19-2011)
has it, named by that checksum. Name the file `MACLC.ROM`.

It can also be copied from a USB stick
([ROMs](../platform/roms.md#copying-roms-from-a-usb-stick)).

Another Mac's ROM does not work. The LC II's is recognized, but it needs a 68030,
which this Mac does not have.

## The card

Make a directory `/MAC` on the card and put these in it:

| File | What it is |
|---|---|
| `MACLC.ROM` | the ROM |
| `*.ISO` | CD-ROM images, such as a System 7 CD |
| `*.HDA` | hard disk images |
| `*.DSK`, `*.IMG` | floppy images |

Names have up to eight characters before the dot, and the extension must be as
above: rename `System-7.5.3.iso` to `SYS753.ISO`. [Disks](disks.md) has what the
images must be.

The Mac adds files of its own: `PRAM.BIN`, its parameter RAM (the startup disk,
the colors, the volume), and `DRIVES.CFG`, which images are in which drives.

## The first start

1. Flash `<target>/FIRMWARE.UF2` from `dvi-mac-<version>.zip` over USB
   ([Flashing](../start/flashing.md)), or install it from another firmware's set-up
   ([Firmware updates](../platform/firmware-update.md)). On the Frankless, after
   flashing over USB, set the USB switch back to the hub.
2. At the start press **B** for set-up. (A new board opens it by itself, until
   something is saved.) On the **Storage** tab the ROM's row says
   `Macintosh LC` under it when the file is the right one, `missing` when it is
   not on the card.
3. Pick a disk with a system on it: a CD at **Drive 3 (CD-ROM)**, a hard disk
   image at another drive. **Return** puts the picks in.
4. **F10** saves and leaves set-up, and the Mac starts. It tests its memory
   first, with the screen gray, then loads the system from the disk.

![The Storage tab](../images/generated/mac-storage.png)

The picture is of a card with a CD-ROM image and a new hard disk, and no ROM yet.

## Installing System 7 on a hard disk

This is what was done with System 7.5.3's CD:

1. In set-up's **Storage** tab open **Disks on the card**, pick a **Blank disk's
   format** (250 MB is plenty) and type a name at **New blank disk**. Back on the
   tab, put the new disk in **Drive 0**, the CD in **Drive 3 (CD-ROM)**, and
   press **Return**.
2. Leave set-up: the Mac starts from the CD. The new disk does not show in the
   Finder yet, as with a real new one.
3. On the CD run **Apple HD SC Setup**. Its **Drive** button goes to the next
   SCSI ID; stop at 0 and choose **Initialize**, which makes the driver and the
   volume. (The CD's other tool, Drive Setup, does not run on an LC.)
4. Open **System Software Installers** on the CD, then **Install System
   Software**. Easy Install takes about 12 minutes at a real LC's speed, and
   longer with a slow card.
5. Restart. If the Mac still starts from the CD, pick the hard disk in the
   **Startup Disk** control panel and restart again.

## Which systems

System 7.1.2 and 7.5.3 have been tried. An LC does not run Mac OS 7.6 and later,
which need a 68030. A System CD that came with one Mac model may refuse to start
another: use one sold on its own.
