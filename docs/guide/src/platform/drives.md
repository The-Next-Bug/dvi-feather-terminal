# Drives and disks

Every machine's disks are image files on the SD card, put into its drives
and taken out on [set-up's Storage tab](setup.md#the-storage-tab) (**F12**,
**Ctrl+Alt+F12** in letni-pc and the Macintosh, or **Ctrl+Alt+Del** held for 2 seconds in the
test programs, then the Storage tab). What differs from machine to machine (its drives, the formats
of its images, its built-in disks) is on its own page: [the Z80 CP/M
machine's](../cpm/drives.md), [the TRS-80's](../trs80/disks.md), [letni-pc's](../pc/disks.md),
[the Macintosh's](../mac/disks.md).

Sources: `src/ui/w_storage.c` (the Storage tab), `src/ui/drivepanel.c` (the
drives' logic under it), `src/disks/` (the images, the drive sets,
formatting the card).

## The drives

![The Storage tab over the demo machine](../images/generated/demobox-roms.png)

Each drive has a row: **Left** and **Right** pick one of the images on the
card it takes, or `none`, with its size beside it (`[FREEDOS] 32 MB`), and a
`*` marks a pick not in yet. **Return** (or
**F10**) puts the picks in, and keeps them for the next start. Leaving with
**Esc** asks first; **N** puts the picks back as they were.

Nothing is reset for a floppy: the machine's system finds a new disk the
next time it looks, as with a real one (the Macintosh puts its own out:
[Floppies](../mac/disks.md#floppies)). Do not change a drive a program is
using. A drive the machine cannot have changed under it (a fixed disk on a
machine that has one) makes the machine start again when set-up closes.
Which images are in which drives is kept in `DRIVES.CFG` in the machine's
directory on the card.

## The disks on the card

**Disks on the card >** lists every disk image on the card, one at a time
on its **Disk** row (Left and Right), with its size, its format and the
drive it is in.

![The disks on the card](../images/generated/demobox-disks.png)

- **Rename to**: type the new name (up to 8 letters and digits), Return. A
  disk in a drive stays there under the new name, and the drive sets naming
  it are changed to match.
- **Delete it**: the disk and everything on it, after **Y**. A disk in a
  drive is taken out first; drive sets naming it leave it out from then on.
  Deleting a disk the system is using is like pulling out a floppy: the
  system reports errors on that drive until another disk is put in.
- **Write protection**: as the notch of a real floppy (the TRS-80's DMK
  images only).
- **Blank disk's format** and **New blank disk**: type a name, Return. A
  large one takes a while; it shows how far it is.

What is done to the disks is done at once and stays, saved or not.

## The card

The clock is the fastest that the card and the board do: 32 MHz for a card
with high-speed mode, else 21 MHz. Everything read and written is checked. At
the first error at 32 MHz the transfer is repeated at 21 MHz, and the card
stays there until the next restart: a card that shows 21 MHz after a while, not
at first, has a poor connection.

**The card >** says what was found (**SD card**: its kind, size and clock), and
has:

- **Install the built-in disks**: the machine's own disks put on the card,
  as this firmware has them. **Built-in disks that are on the card already
  are replaced, and everything saved on them is lost**: files, settings
  patched into programs, high scores. When there are any it asks first
  (**Y**; anything else leaves the card alone), and the machine starts again
  when set-up closes. Keep your own files on [disks of your
  own](#the-disks-on-the-card), or copy them to one before. Only disks with a
  built-in disk's name are replaced: your other disks, the drive sets and a
  machine's ROM files stay as they are, and only missing ones are written
  (but letni-pc's BIOS, which is [the
  firmware's own](../pc/disks.md#installing-the-firmwares-files), is replaced).
- **Format the card**: see [below](#formatting-the-card).
- **Look at the card again**: after a card was put in or changed. It may be
  another card, with other disks under the running system, so the machine
  may have to start again. Cards are better changed [with the power
  off](storage.md#the-sd-card).

## Formatting the card

For a new card or one the firmware cannot read ("no FAT file system").
**Everything on the card is lost**, not only the machine's disks, so it
asks first (**Y**; anything else leaves the card alone). A running machine
starts again when set-up closes.

The format follows the card's size: up to 2 GB FAT16 (FAT12 on the
smallest), FAT32 above it (4 KB clusters below 4 GB, 32 KB up to 64 GB,
64 KB beyond), in one partition with the clusters on 4 MB boundaries
(64 KB up to 2 GB), as the SD Association lays cards out.
Cards over 32 GB get FAT32 rather than exFAT, which the firmware does not
read; PCs read FAT32 cards of any size. A large card takes up to a
minute; it shows how far it is. Then **Install the built-in disks** puts
the machine's disks on it.

## Drive sets

The **Set** row above the first drive steps through named sets of disks,
each filling in every drive; Return puts them in. It shows the set the
drives match, or `modified` once they are changed: Return then saves them
over it, after **Y**. **Save as new set** saves the drives under a new name
(up to 8 letters and digits; it asks before replacing a set of that name),
**Remove the set** takes the set shown off the card (after **Y**; its disks
stay).

Sets are files in the machine's directory on the card, `SETS/NAME.SET`, one
line a drive as in `DRIVES.CFG` (the drive's name, `=`, the image's name
without its extension), so they can be written on a PC too:

```
A=CPM31
B=CPM32
E=HD8
```

Drives left out are empty; a disk not on the card is left out (the Set row
says how many). A machine with ROMs keeps them in its sets too, as
`ROM.<SLOT>=` lines. A machine's built-in disks may come with sets of their
own, written when they are installed if they are missing; after that they
are yours to change or remove. At most 16 sets.
