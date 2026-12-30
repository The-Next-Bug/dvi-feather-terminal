# ROMs

A machine that starts from a ROM, as the TRS-80, letni-pc and the Macintosh do, has its ROMs as files
on the SD card, in its directory beside its disks (`/TRS80`). The firmware
does not look for them: each of the machine's ROM slots names its file, the
machine's own by default, and [set-up's Storage
tab](setup.md#the-storage-tab) changes that. A machine that needs a ROM does
not start without it; its start screen says which is missing, and **B**
there opens set-up.

Sources: `src/disks/romslots.c` (the slots, `ROMS.CFG`), `src/disks/romfile.c`
(the files, copying from a stick), `src/ui/w_storage.c` (the Storage tab's
rows).

- A file shorter than its slot is padded with FFh, as address space without
  a ROM reads.
- A longer file runs on past the slot into the addresses after it; where two
  ROMs meet, the later slot's wins. One that would run past the end of the
  address space is refused.
- The choices are kept on the card, in `ROMS.CFG` beside the ROMs, never in
  the flash: the same card brings them to another board.

## The ROM rows

The Storage tab has a row a slot, under the drives: **Left** and **Right**
step through `off` (not for a slot the machine needs), the slot's default
file and the files in the machine's directory. Under the file is which known
ROM it is ("unknown" for one the machine does not know); a default file that
is not on the card shows as "missing". A `*` marks a pick not in yet.

![The Storage tab over the demo machine](../images/generated/demobox-roms.png)

Every file is offered except disk images and `.CFG` files. **Return** (or
**F10**) keeps the picks on the card; the machine then boots cold with the
new ROMs when set-up closes. A drive set saves the ROMs with the drives
([Drive sets](drives.md#drive-sets)).

## Copying ROMs from a USB stick

**ROMs from a USB stick >** on the Storage tab shows the files on a USB
stick, to put ROMs on a new card or to update one without taking the card
out. A stick may be plugged in while it is open. Its **On the stick** row
steps through the directories (`..` goes up) and the files that can be the
machine's ROMs; **Return** opens a directory, or copies the file to the
machine's directory on the card (made if it is not there). A file of the
same name on the card is replaced only after **Y**, and only once the new
one is copied whole.

Copying does not choose a file for a slot: pick it on the slot's row
afterwards. Nothing is loaded from the stick itself.
