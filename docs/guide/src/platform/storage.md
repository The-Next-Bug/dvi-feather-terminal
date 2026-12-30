# SD card and USB sticks

Every firmware keeps its disks on a microSD card, and reads USB sticks
beside the keyboard. Each uses only files and directories of its own, so
one card serves them all, beside anything else on it.

Sources: `src/storage/` (the card and the sticks), `src/disks/diskcard.c`
(the card the machines' disks are on).

## The SD card

An SPI microSD adapter for 3.3 V, wired as the board's header says (see
[Boards](../start/boards.md)). The card must have a FAT file system
(FAT12, FAT16 or FAT32). Cards up to 32 GB come as FAT32; bigger ones come
as exFAT, which the firmware does not read: format them as FAT32 on a PC,
or on the board ([Formatting the card](drives.md#formatting-the-card)).

What the firmwares keep on the card:

| Path | What |
|---|---|
| `/DISKS80/` | the Z80 CP/M machine's disk images, `DRIVES.CFG` and its sets ([Drives and disk images](../cpm/drives.md)) |
| `/XFER/` | files to move to and from CP/M ([Moving files](../cpm/moving-files.md)) |
| `/TRS80/` | the TRS-80's disk images, ROMs, drives and sets ([Disks](../trs80/disks.md)) |
| `/LETNIPC/` | letni-pc's disk images, BIOS, drives and sets ([Disks and the card](../pc/disks.md)) |
| `/MAC/` | the Macintosh's ROM, disk images, parameter RAM, drives and sets ([Disks](../mac/disks.md)) |
| `/FIRMWARE.UF2` | a [firmware update](firmware-update.md) to install; it stays after installing, for the next board |
| `/USBLOG.TXT` | the [USB log](troubleshooting.md#the-usb-log), when it is on |

**Change the card with the power off.** The board cannot tell that a card
was taken out or put in. One taken out, or put back, while a machine runs
can lead to unexpected results: lost writes, errors on its drives, and with
another card in its place damaged files. With the machine's system idle and
nothing being written, **Look at
the card again** on [set-up's Storage tab](setup.md#the-storage-tab), looks
at the card again.

## USB sticks

USB sticks go into the USB port through the hub, next to the keyboard
([USB keyboards and hubs](keyboard.md)). They can hold a firmware update;
the Z80 CP/M machine's file transfer tools see one as `USB:`, and the
[Storage tab](roms.md#copying-roms-from-a-usb-stick) copies ROMs from one.

- The stick must be FAT12, FAT16 or FAT32 with 512-byte sectors: most
  sticks up to 32 GB come that way; larger ones are usually exFAT and need
  formatting as FAT32 first. A card reader shows its first slot only.
- **One stick at a time is used**: the first one plugged in. Another
  plugged in meanwhile waits (`USB+1` on the status line) and takes over
  when the first is pulled. A stick that cannot be used (not FAT, or exFAT)
  is passed over (`usb?` on the status line, or a `?` after `USB` while
  another is in use) until it is plugged in again.
- **Pull a stick between copies**, when `USB` on the status line is not
  lit: every file is closed when a copy finishes with it. Pulled in the
  middle of a copy, the copy stops with an error and the file on the stick
  may be incomplete; the copy never carries on onto another stick.
