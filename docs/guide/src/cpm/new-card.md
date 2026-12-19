# Setting up an SD card

From a new card to a running CP/M, all on the board. The built-in disks
take about 40 MB. What is on the card can stay if it is already FAT12,
FAT16 or FAT32: the board only uses [files and directories of its
own](../platform/storage.md#the-sd-card).

Everything here is on [set-up's Storage
tab](../platform/setup.md#the-storage-tab) (**F12**, then Tab to Storage), in terminal mode too: the disks can be installed and put in the
drives before the machine first starts. To start it, set **Mode** to *CP/M
machine* on [set-up's Machine tab](../terminal/setup.md#the-machine-tab)
and press F10, and the board restarts into the [start
screen](start.md).

## 1. Look at the card

Put the card in before switching on. Put in afterwards, it is only found by
**Look at the card again** on the Storage tab's **The card >** ([why the
power is better off](start.md)). The start screen's `SD card` line says what was found:

| The start screen says | Then |
|---|---|
| the card's size and `FAT16` or `FAT32`, and `No disks on the card` | the card is fine: go on to [step 3](#3-install-the-built-in-disks) |
| `no FAT file system` | [format it](#2-format-it-if-needed). New cards over 32 GB come as exFAT, which the firmware does not read |
| `none found` | check that the card is all the way in, and the wiring against the pins shown; then **Look at the card again** |

![The start screen with a card it cannot read](../images/generated/card-new.png)

## 2. Format it, if needed

**Formatting erases everything on the card**, not only the CP/M disks.

1. Press **F12** for set-up and Tab to its **Storage** tab.
2. Go down to **The card >** and press Return. Its **SD card** row shows
   what was found: check that it is the card you mean.
3. Select **Format the card** and press Return, then **Y**. **N** leaves
   the card as it was.

A large card takes some seconds; set-up shows how far it is. It then says
`Formatted`, and the card is ready for the next step. [Formatting the
card](../platform/drives.md#formatting-the-card) has the details of the format.

## 3. Install the built-in disks

The firmware carries CP/M 2.2, CP/M 3, MP/M II, F83 Forth, WordStar and
their tools as [disk images](drives.md#the-built-in-disks).

1. On the Storage tab's **The card >** (**F12**, Tab to Storage),
   select **Install the built-in disks** and press Return. Set-up shows the
   disk it is writing and how far it is; leave the card in and the power on
   until it says `Installed`. (A card that has some of them already: they
   would be [replaced](#after-a-firmware-update), so it asks first.)
2. Press **F10** to leave set-up. The start screen now shows `CPM22` on A:
   and `Z80TESTS` on B:.
3. CP/M 2.2 boots after 3 seconds, or at a key; P holds it.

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

1. **F12**, then Tab to the **Storage** tab; its first row is Set.
2. Left or Right until the set you want shows, and Return to mount it.
3. Go to the **Machine** tab, select **Reset the machine** and press
   Return, then **F10**: the machine boots the set when set-up closes.
   (Or **F10**, then **F11**.)

## A disk of your own

Keep your files on your own disks, not on the built-in ones:
[installing the built-in disks](#after-a-firmware-update) again replaces
those, with all that is on them.

1. On the Storage tab go down to **Disks on the card >** and press Return.
2. Pick the format on **Blank disk's format** with Left and Right.
3. On **New blank disk** type a name and press Return.
4. Esc goes back to the drives: select a free one, pick the new disk with
   Left and Right, and press Return to mount it.
5. **F10** to leave set-up. Under CP/M 2.2 type **^C** at the prompt before
   using it.

## After a firmware update

Updating the firmware does not touch the card: the disks on it stay as
they were installed. To get the new firmware's versions, **Install the
built-in disks** again.

**Warning: this replaces every [built-in disk](drives.md#the-built-in-disks)
on the card. Files you saved on one, and changes you made to it, are lost.**
Copy anything you want to keep to [a disk of your own](#a-disk-of-your-own)
first, or rename the disk (**Disks on the card >**, **Rename to**): under
another name it stays as it is. Set-up asks before it replaces anything; only
**Y** goes on.

![Set-up asking before it replaces the built-in disks](../images/generated/terminal-setup-card.png)

Disks in a drive are put back in it, new, and the machine starts again when
set-up closes. Disks of your own, `WSTEMP` and drive sets that are already
there are never replaced.

## If it does not work

| Set-up says | Meaning |
|---|---|
| `No SD card found` | none was there at power-on or at the last **Look at the card again** |
| `No FAT file system on the card` | the card must be [formatted](#2-format-it-if-needed) first |
| `... could not be (card full?)` | the card is full or failing. Delete what you do not need, then **Install the built-in disks** again for the rest |
| `The card could not be formatted` | the card did not take the writes: try it in a PC, or another card |
