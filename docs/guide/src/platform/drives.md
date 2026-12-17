# The drives panel

Every machine's disks are image files on the SD card, put into its drives
and taken out by the same panel, or by the same jobs on [set-up's Storage
tab](setup.md#the-storage-tab). What differs from machine to machine (its
drives, the formats of its images, its built-in disks) is on its own page:
[the Z80 CP/M machine's](../cpm/drives.md), [the TRS-80's](../trs80/disks.md).

Sources: `src/ui/drivepanel.c` (the panel), `src/disks/` (the images, the
drive sets, formatting the card).

## Opening it

The released firmwares no longer open it: the terminal's and the TRS-80's
drives are on [set-up's Storage tab](setup.md#the-storage-tab) (**F12**,
then **B**), with the same jobs as rows; what follows is what those rows do.
A firmware whose set-up has no Storage tab (the demo machine, in the source)
opens the panel by **D** in its menu (**F12**), or on its start screen when
there is nothing to start from; with no disks on the card it opens on its
[Disks page](#the-disks-page), and **Esc** goes back to the menu.

## The drives

![The drives panel](../images/generated/drivepanel.png)

| Key | Action |
|---|---|
| Up, Down | select a drive (or the Set row) |
| Left, Right, Space | pick a disk image from the card for it; `none` takes the disk out |
| Return | put the choices in, and keep them for the next start |
| **S** | save the drives as a named set (type a name of up to 8 letters and digits; an existing name is replaced) |
| **R**, Delete | remove the set shown (after **Y**) |
| Tab | the Disks page (below) |
| **C** | look at the card again (below) |
| Esc | back to the menu |

Nothing is reset: the machine's system finds a new disk the next time it
looks, as with a real floppy. Do not change a drive a program is using.
Which images are in which drives is kept in `DRIVES.CFG` in the machine's
directory on the card.

## The Disks page

Tab in the panel switches to a list of every disk image on the card, with
its format and the drive it is in; Tab again goes back to the drives.

![The Disks page](../images/generated/diskspanel.png)

| Key | Action |
|---|---|
| Up, Down, Page Up, Page Down, Home, End | select a disk (the list scrolls; `^` and `v` show there are more above or below) |
| **R** | rename the disk: type its new name (up to 8 letters and digits), Return. A disk in a drive stays there under the new name, and the drive sets naming it are changed to match |
| **N** | make a new blank disk: type its name, Return, pick the format with Left and Right, Return. A large one takes a while; the panel shows how far it is |
| **D**, Delete | delete the disk and everything on it (after **Y**). A disk in a drive is taken out first; drive sets naming it leave it out from then on |
| **W** | write-protect the disk, or not, as the notch of a real floppy (the TRS-80's DMK images only) |
| **I** | install the machine's built-in disks on the card. If some are there already it asks first: **Y** replaces them, losing changes to them, **N** only adds those missing, Esc cancels |
| **F** | [format the card](#formatting-the-card-f) |
| **C** | look at the card again, put in or changed since; also on the drives' page. It may be another card, with other disks under the running system, so the machine may have to start again. Cards are better changed [with the power off](storage.md#the-sd-card) |
| Esc | back to the menu |

Deleting a disk the system is using is like pulling out a floppy: the
system reports errors on that drive until another disk is put in.

## Formatting the card (F)

**F** on the [Disks page](#the-disks-page), for a new card or one the
firmware cannot read ("no FAT file system"). **Everything on the card is
lost**, not only the machine's disks, so it asks you to type `FORMAT` and
Return first (Esc or anything else leaves the card alone). A running
machine is stopped when the menu closes.

The format follows the card's size: up to 2 GB FAT16 (FAT12 on the
smallest), FAT32 above it (4 KB clusters below 4 GB, 32 KB up to 64 GB,
64 KB beyond), in one partition with the clusters on 4 MB boundaries
(64 KB up to 2 GB), as the SD Association lays cards out.
Cards over 32 GB get FAT32 rather than exFAT, which the firmware does not
read; PCs read FAT32 cards of any size. A large card takes up to a
minute; the panel shows how far it is. Then **I** puts the built-in disks
on it.

## Drive sets

The Set row above the first drive steps through named sets of disks, each
filling in every drive; Return puts them in. It shows the set the drives
match.

Sets are files in the machine's directory on the card, `SETS/NAME.SET`, one
line a drive as in `DRIVES.CFG` (the drive's name, `=`, the image's name
without its extension), so they can be written on a PC too:

```
A=CPM31
B=CPM32
E=HD8
```

Drives left out are empty; a disk not on the card is left out (the panel
says how many). A machine's built-in disks may come with sets of their own,
written when they are installed if they are missing; after that they are
yours to change or remove. At most 16 sets.
