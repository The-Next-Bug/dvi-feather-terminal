# ROMs

A machine that starts from a ROM, as the TRS-80 does, has its ROMs as files
on the SD card, in its directory beside its disks (`/TRS80`). The firmware
does not look for them: each of the machine's ROM slots names its file, the
machine's own by default, and the ROM panel changes that. A machine that
needs a ROM does not start without it; its start screen says which is
missing. On the TRS-80 the ROMs are on [set-up's Storage
tab](setup.md#the-storage-tab) (**B** on that screen): a ROM row per slot,
and **ROMs from a USB stick**. The ROM panel below, **M** on that screen and
in the menu, is for a firmware whose set-up has no Storage tab.

Sources: `src/disks/romslots.c` (the slots, `ROMS.CFG`), `src/ui/rompanel.c`
(the panel), `src/ui/rombrowser.c` (copying from a stick).

- A file shorter than its slot is padded with FFh, as address space without
  a ROM reads.
- A longer file runs on past the slot into the addresses after it; where two
  ROMs meet, the later slot's wins. One that would run past the end of the
  address space is refused.
- The choices are kept on the card, in `ROMS.CFG` beside the ROMs, never in
  the flash: the same card brings them to another board.

## The ROM panel

**M** in the menu, or on the screen for a missing ROM, shows a machine's
ROM slots, one a row: on or off, the file, the addresses it takes, and
which known ROM it is.

| Key | Does |
|---|---|
| **Up**, **Down** | select a slot |
| **Left**, **Right** | step through `none`, the slot's default file, and the files in the machine's directory |
| **Space** | turns the slot on or off (not one the machine needs) |
| **A** | types another address, in hex; nothing typed is the slot's own. A `*` marks one that was changed |
| **C** | [copies files from a USB stick](#copying-roms-from-a-usb-stick) |
| **R** | puts every slot back as the machine comes |
| **Return** | saves it all on the card |
| **Esc** | back; without **Return** nothing changes |

![The ROM panel over the demo machine](../images/generated/demobox-roms.png)

Every file is offered except disk images and `.CFG` files, also one the
machine does not know ("not one known"). A slot's default file that is
not on the card is offered too, and shown as "missing". The lines under the slots say
what the selected slot is for, then the file's size and CRC-32, or which
slot it overlaps. After **Return** the machine boots cold with the new ROMs
once the menu closes.

## Copying ROMs from a USB stick

**C** in the ROM panel shows the files on a USB stick, to put ROMs on a new
card or to update one without taking the card out. It works from the
screen for a missing ROM too: **M**, then **C**. A stick may be plugged in
while it is open.

| Key | Does |
|---|---|
| **Up**, **Down**, **Page Up**, **Page Down** | select a file or directory |
| **Return** | opens the directory, or copies the file to the machine's directory on the card (made if it is not there) |
| **D** | deletes the file from the stick, after **Y**; not directories |
| **Left**, **Backspace** | up a directory |
| **Esc** | back to the ROM panel |

A file of the same name on the card is replaced only after **Y**, and only
once the new one is copied whole. Disk images, `.CFG` files and files too
long to be a ROM of the machine are not shown. Copying does not choose a
file for a slot; a slot that already has a file of that name gets the new
one at the cold boot when the menu closes. Nothing is loaded from the
stick itself.

