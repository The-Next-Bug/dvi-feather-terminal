# The platform

The boards run one firmware at a time, and each is built on the same
platform: the DVI output, the USB host for the keyboard and sticks, the SD
card, the start screen and menus, the flash that keeps the settings. The
pages in this part are about that platform, whichever firmware runs:

- **The terminal firmware** (`dvi-terminal-<version>.zip`): the
  [serial terminal](../terminal/setup.md), and with SET-UP's **Mode** the
  [Z80 CP/M machine](../cpm/overview.md) on the same screen and keyboard.
- **The TRS-80 firmware** (`dvi-trs80-<version>.zip`): the
  [TRS-80 Model 4](../trs80/overview.md).

[Firmware updates](firmware-update.md) change from one to the other; each
keeps its settings in its own part of the flash.

What the platform gives every firmware:

- [USB keyboards and hubs](keyboard.md): connecting a keyboard and its
  power, and the keys every firmware shares;
- [SD card and USB sticks](storage.md): what the card must be, and what
  each firmware keeps on it;
- [The drives panel](drives.md): putting disk images into a machine's
  drives, making and deleting them, drive sets, formatting the card;
- [ROMs](roms.md): a machine's ROM files and the panel that chooses them;
- [Firmware updates](firmware-update.md) from the card or a stick;
- [Troubleshooting](troubleshooting.md): no picture, no keyboard, USB
  sticks, crash reports;
- [File formats](file-formats.md) of the files on the card that are not a
  machine's.

The display modes are in [Displays](../start/displays.md), the boards in
[Boards](../start/boards.md).
