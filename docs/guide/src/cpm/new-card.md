# Setting up an SD card

From a new card to a running CP/M, all on the board. The built-in disks
take about 40 MB. What is on the card can stay if it is already FAT12,
FAT16 or FAT32: the board only uses [files and directories of its
own](../platform/storage.md#the-sd-card).

Everything here is in SET-UP's
[Drives panel](../platform/drives.md#the-drives-panel), which is there in CP/M mode:
set **Mode** to *CP/M machine* on [set-up's Machine tab](../terminal/setup.md#the-machine-tab)
(F12, then B) and press F10, and the board
restarts into the [start screen](start.md).

## 1. Look at the card

Put the card in before switching on. Put in afterwards, it is only found by
**F12**, **D** and **C** ([why the power is better off](start.md)). The start screen's `SD card` line says what was found:

| The start screen says | Then |
|---|---|
| the card's size and `FAT16` or `FAT32`, and `No disks on the card` | the card is fine: go on to [step 3](#3-install-the-built-in-disks) |
| `no FAT file system` | [format it](#2-format-it-if-needed). New cards over 32 GB come as exFAT, which the firmware does not read |
| `none found` | check that the card is all the way in, and the wiring against the pins shown; then **C** again |

![The start screen with a card it cannot read](../images/generated/card-new.png)

## 2. Format it, if needed

**Formatting erases everything on the card**, not only the CP/M disks.

1. Press **F12** for SET-UP, then **D**. With no disks on the card the
   panel opens on its [Disks page](../platform/drives.md#the-disks-page); otherwise
   press Tab to get there.
2. Press **F**. The panel shows the card's size and the format it will get:
   check that it is the card you mean.
3. Type `FORMAT` and press Return. Esc, or anything else typed, leaves the
   card as it was.

![Formatting the card](../images/generated/card-format.png)

A large card takes some seconds. The panel then says `Formatted`, and the
card is ready for the next step. [Formatting the
card](../platform/drives.md#formatting-the-card-f) has the details of the format.

## 3. Install the built-in disks

The firmware carries CP/M 2.2, CP/M 3, MP/M II, F83 Forth, WordStar and
their tools as [disk images](drives.md#the-built-in-disks-i).

1. On the Disks page (**F12**, **D**) press **I**. The panel shows the disk
   it is writing and how far it is; leave the card in and the power on
   until it says `Installed`.
2. Press Esc twice, to leave the panel and SET-UP. The start screen
   now shows `CPM22` on A: and `Z80TESTS` on B:.
3. CP/M 2.2 boots after 3 seconds, or at a key; P holds it.

![Writing the built-in disks](../images/generated/card-install.png)

![The start screen, ready to boot](../images/generated/card-ready.png)

From now on the board boots from drive A by itself when it is switched on.
[CP/M 2.2](cpm22.md) goes on from there.

## Starting another system

Installing also writes a [drive set](drives.md#drive-sets) for each system:

| Set | Starts |
|---|---|
| `CPM22` | [CP/M 2.2](cpm22.md) |
| `CPM3` | [CP/M 3](cpm3.md) |
| `MPM` | [MP/M II](mpm.md) |
| `WS4` | [WordStar 4](wordstar.md) under CP/M 3 |

1. **F12**, **D**, then Up from A: to the Set row.
2. Left or Right until the set you want shows, and Return to mount it.
3. Esc twice, then **F11** to boot it.

![The Drives panel](../images/generated/drivepanel.png)

## A disk of your own

Keep your files on your own disks rather than on the built-in ones, which
a later install may replace:

1. On the Disks page press **N**, type a name and press Return.
2. Pick the format with Left and Right, and press Return.
3. Press Tab for the drives, select a free one, pick the new disk with
   Left and Right, and press Return to mount it.
4. Esc twice. Under CP/M 2.2 type **^C** at the prompt before using it.

![The Disks page](../images/generated/diskspanel.png)

## After a firmware update

Updating the firmware does not touch the card: the disks on it stay as
they were installed. To get the new firmware's versions press **I** on the
Disks page again. As there are built-in disks on the card, it asks:

- **Y** replaces all of them. Changes to them, and files you saved on them,
  are lost; disks with other names are left alone. Copy anything you want
  to keep to a disk of your own first. A running CP/M stops when you leave
  SET-UP: **F11** boots it again.
- **N** writes only those that are missing, such as one you deleted. CP/M
  carries on.
- **Esc** does nothing.

To get a fresh copy of one disk only, delete it on the Disks page (**D**),
then **I** and **N**.

Drive sets that are already there are never replaced.

## If it does not work

| The panel says | Meaning |
|---|---|
| `No SD card found` | none was there at power-on or at the last **C** |
| `No FAT file system on the card` | the card must be [formatted](#2-format-it-if-needed) first |
| `... could not be (card full?)` | the card is full or failing. Delete what you do not need, then **I** and **N** for the rest |
| `The card could not be formatted` | the card did not take the writes: try it in a PC, or another card |
