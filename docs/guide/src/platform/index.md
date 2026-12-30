# The platform

The boards run one firmware at a time, and each is built on the same
platform: the DVI output, the USB host for the keyboard and sticks, the SD
card, the start screen and set-up, the flash that keeps the settings. The
pages in this part are about that platform, whichever firmware runs:

- **The main firmware** (`dvi-terminal-<version>.zip`): the
  [Z80 CP/M machine](../cpm/overview.md), whose VT100 console is also, in
  its [terminal mode](../terminal/index.md), a serial terminal on its own.
- **The TRS-80 firmware** (`dvi-trs80-<version>.zip`): the
  [TRS-80 Model 4](../trs80/overview.md).
- **letni-pc** (`dvi-letni-pc-<version>.zip`): [a PC](../pc/overview.md), on
  the boards with PSRAM.
- **The Macintosh LC** (`dvi-mac-<version>.zip`): [a color
  Macintosh](../mac/overview.md), on the same boards.

[Firmware updates](firmware-update.md) change from one to another; the
board's settings ([set-up](setup.md)'s) are shared by all, and each keeps
its own beside them.

What the platform gives every firmware:

- [Set-up](setup.md): the settings screen every firmware shares, and the
  record in flash that keeps them;
- [Displays](displays.md): the DVI output's modes, blanking, and the
  graphics a machine's picture is made with;
- [USB keyboards and hubs](keyboard.md): connecting a keyboard and its
  power, and the keys every firmware shares;
- [SD card and USB sticks](storage.md): what the card must be, and what
  each firmware keeps on it;
- [The serial port](serial.md): wiring a host or a USB-serial adapter;
- [WiFi modem](wifi-modem.md): the ESP module on the serial port, its
  wiring and its Zimodem build;
- [Drives and disks](drives.md): putting disk images into a machine's
  drives, making and deleting them, drive sets, formatting the card;
- [ROMs](roms.md): a machine's ROM files, and choosing them;
- [Firmware updates](firmware-update.md) from the card or a stick;
- [Troubleshooting](troubleshooting.md): no picture, no keyboard, USB
  sticks, crash reports;
- [File formats](file-formats.md) of the files on the card that are not a
  machine's.

The boards are in [Boards](../start/boards.md).
