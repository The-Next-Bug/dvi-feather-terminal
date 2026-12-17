# Set-up

Set-up is one screen for the board's settings, the same in every firmware:
tabs across the top, the rows on the left, help for the selected row on the
right, as a PC's BIOS set-up has it. The firmwares are moving their settings
to it a part at a time; what has not moved yet is still in each one's own
menu or page:

- the **Z80 CP/M machine** (and terminal mode): **B** on [SET-UP's
  page](../terminal/setup.md) (**F12**). The serial line, the printer and
  telnet are still on that page.
- the **TRS-80**: **B** in its [menu](../trs80/settings.md) (**F12**), or on
  the start screen while a ROM is missing.

![Set-up's Display tab](../images/generated/trs80-setup-display.png)

Sources: `src/bios-ui/` (the frame `bios.c`, the platform's tabs `w_*.c`,
`bios_store.c`), `src/settings/settings_store.c` (the record),
`src/system/bios_board.c` (what the rows do on the board), `src/ui/w_storage.c`
(the Storage tab), each firmware's own tab (`apps/terminal/terminal_bios.c`,
`apps/trs80/model4_bios.c`).

## Keys

| Key | |
|---|---|
| **Tab**, **Shift+Tab** | the next or previous tab |
| Up, Down | the row |
| Left, Right, Space | change it; most rows show the change at once |
| typing, Backspace | a text row (a name, an address) |
| **Return** | an action, or a sub-page (`>`) |
| **F1** | the selected row's whole help, until a key |
| **F9** | every setting back to its default (not saved until **F10**) |
| **F10** | save and leave |
| **Esc** | back from a sub-page; on a tab, leave, asking first if something changed |

## The tabs

A tab with nothing on it for the firmware or the board is left out.

| Tab | |
|---|---|
| Main | the firmware, its version and board; the date and time; a summary of the hardware found |
| Display | the [display mode](displays.md#changing-the-display-mode), the colors and palette, [blank after](displays.md#screen-blanking), the status line: shown, hidden, or one of the firmware's debug lines |
| Clock & Sound | the date and time, set at once (the clock chip too, where the board has one), and the status line's clock: 24 h, 12 h or off, the seconds, the date. On a board with a DAC, the bell's level, the sound chip's, whether the DAC is fitted, and the sound chip's stereo layout; a new level beeps |
| Storage | a machine's drives, its ROMs and sets of them, the disks on the card and the card itself ([the drives panel](drives.md) and [the ROM panel](roms.md) in one); see [below](#the-storage-tab) |
| Machine | the firmware's own settings |
| Diagnostics | the USB log (`USBLOG.TXT` on the SD card; see [Troubleshooting](troubleshooting.md#the-usb-log)), the hardware found |
| Exit | save and leave, leave without saving, the defaults, restart the board, **Clear all saved settings**, [update the firmware](firmware-update.md) |

## The Storage tab

The jobs of [the drives panel](drives.md), on rows. The terminal has it in
CP/M mode only, and the Z80 CP/M machine's drives are changed only here; the
TRS-80 has the drives panel in its menu as well.

| Row | |
|---|---|
| Set | the [drive sets](drives.md#drive-sets) on the card: Left and Right pick one, Return puts it in. Once the drives are changed it says `modified`, and Return saves them over it, after **Y** |
| Drive A, B, ... | each drive's disk: Left and Right pick one of the images on the card it takes, or `none`. A `*` marks a pick not in yet |
| ROM | a machine with ROMs only: each slot's file (see [ROMs](roms.md)) |
| Save as new set | type a name (up to 8 letters and digits), Return; it asks before replacing a set of that name |
| Remove the set | the set shown off the card, after **Y**; its disks stay |
| Disks on the card > | **Disk** (Left and Right pick one; the drive it is in is shown), its format, **Rename to** (type the new name, Return), **Delete it** (after **Y**; a drive it is in is left empty), **Write protection** (the TRS-80's DMK images only), **Blank disk's format** and **New blank disk** (type a name, Return) |
| ROMs from a USB stick > | a machine with ROMs only: ROM files copied from a stick to the card |
| The card > | **SD card** (what was found), **Install the built-in disks** (those on the card already are kept), **Format the card** (after **Y**: everything on it goes; see [Formatting the card](drives.md#formatting-the-card-f)), **Look at the card again** (after a card was put in or changed) |

**Return** on a Set, Drive or ROM row, or **F10**, puts every pick in.
Leaving with **Esc** asks first, and **N** puts the picks back as they were.
What is done on the card is done at once and stays, saved or not: disks
made, renamed, deleted or write-protected, the built-in disks installed, the
card formatted, sets saved or removed.

A system finds a changed floppy the next time it looks, as with a real one.
The machine starts again when set-up closes after what it cannot have
changed under it: the card formatted, the card looked at again (on the
TRS-80 only with a disk in a fixed drive), a fixed drive's disk changed on a
machine with one. New ROMs boot it cold.

## Saving

**F10** (or the Exit tab's first row) writes the settings to flash and
leaves. Leaving with **Esc** asks first when something changed: **Y** saves,
**N** puts everything back as it was when set-up opened, the display mode
too.

The settings are kept in one record that every firmware on the board shares:
the display, the clock, the sound and the diagnostics are the board's, the
same whichever firmware runs; each firmware's own (its Machine tab) is kept
beside them. Flashing another firmware or a new version keeps them. Two
flash sectors are used in turn, each save with a checksum, so a save cut
short by a power loss keeps the previous settings.

On a board with nothing saved the TRS-80 opens set-up first, saying `No
settings saved yet`: **Esc** leaves the defaults as they are, **F10** saves
them. The terminal's settings from before they moved here are carried over
until the first save in set-up, so an update keeps them.

**Clear all saved settings** (on the Exit tab, asked twice) erases every
firmware's settings, the old records too, and restarts the board, which then
starts as a new one. Files on the SD card (the drives, the ROMs) stay.
