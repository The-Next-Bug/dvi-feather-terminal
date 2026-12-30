# DVI Feather Terminal

Firmware version: {{#include generated/version.md}}

The latest release's guide is online at
<https://the-next-bug.github.io/dvi-feather-terminal/>. The terminal's
release ZIP (`dvi-terminal-<version>.zip`) carries its own in `guide/`, for every
firmware of that release.

The source code, the releases and the issue tracker are on GitHub:
<https://github.com/The-Next-Bug/dvi-feather-terminal>.

The DVI Feather Terminal is a [platform](platform/index.md) for Raspberry
Pi RP2350 boards with a DVI or HDMI connector: the video output, a USB
keyboard and USB sticks, an SD card, a serial port, and on some boards a
clock chip, sound and a WiFi modem, with the start screens, set-up and
firmware updates around them. Machine firmwares are built on it, each an
emulated computer that uses the platform as its hardware:

- **[The Z80 CP/M machine](cpm/overview.md)** (`dvi-terminal-<version>.zip`):
  an emulated Z80 running CP/M 2.2, banked CP/M 3 or MP/M II from disk
  images on the SD card, with a VT100 terminal as its console. In its
  [terminal mode](terminal/index.md), chosen in [set-up](terminal/setup.md#the-machine-tab)
  and the default, that console is a serial terminal on its own: a VT100
  (or a VT52, or an ADM-3A) on a 3.3 V UART, the monitor its screen and the
  USB keyboard typing to the host.
- **[The TRS-80 Model 4](trs80/overview.md)** (`dvi-trs80-<version>.zip`):
  Tandy's Model 4 booting LS-DOS 6.3.1, and in its Model III mode LDOS 5.3.1
  and the Model III's programs, from DMK disk images on the SD card.
- **[letni-pc, a PC](pc/overview.md)** (`dvi-letni-pc-<version>.zip`, for
  boards with PSRAM; early work): a 386 with a VGA, a mouse and a Sound
  Blaster, running DOS from floppy and hard disk images on the SD card.
- **[The Macintosh LC](mac/overview.md)** (`dvi-mac-<version>.zip`, for boards
  with PSRAM; an alpha version): a color Macintosh running System 7 from hard
  disk, CD-ROM and floppy images on the SD card. You provide Apple's ROM and
  System software.

One firmware runs at a time; a [firmware update](platform/firmware-update.md)
from the card or a stick changes to another, and each keeps its own
settings.

![The terminal on a 1024x600 display](images/generated/terminal.png)

## What the platform does

- **Display**: six modes over DVI/HDMI: 1024x600 and 800x600 at 60 Hz, and
  for monitors and capture devices that take only the PC's and TV's modes
  640x480, 720x400, 720x480 and 720x576. Every pixel is the display's own:
  no scaling but by whole steps. A machine's picture is made from its own
  video memory, as character cells or packed pixels. See
  [Displays](platform/displays.md).
- **Keyboard**: a USB keyboard (through up to three hubs, with USB sticks
  beside it). See [USB keyboards and hubs](platform/keyboard.md).
- **Disks**: disk images on an SD card, put into a machine's drives on
  set-up's Storage tab, the built-in disks of each machine installed from flash, ROMs
  and files copied from USB sticks. See
  [SD card and USB sticks](platform/storage.md) and
  [Drives and disks](platform/drives.md).
- **Serial port and WiFi modem**: a 3.3 V UART with RTS/CTS, and on the
  Frankless an ESP module running Zimodem on it. See
  [The serial port](platform/serial.md) and [WiFi modem](platform/wifi-modem.md).
- **Clock**: a real-time clock chip where the board has one. See
  [Clock](terminal/clock.md).
- **Sound**: on boards with an I2S DAC, 32 kHz stereo. See
  [Bell and sound](terminal/sound.md).
- **Settings in flash** for each firmware, and **firmware updates** from
  the SD card or a USB stick. See [Firmware updates](platform/firmware-update.md).

## What the machines do

- **The Z80 CP/M machine**: a Z80 as fast as it goes (roughly 40-50 MHz)
  or at a set speed; up to 15 memory banks on PSRAM boards, with a RAM
  disk; eight drives; built-in CP/M 2.2, CP/M 3 and MP/M II disks, F83
  Forth, WordStar 4, an AY-3-8910 sound chip with a tracker and a tune
  player, tools to move files to and from the SD card and USB sticks, and
  printing through the WiFi modem. Its console, also the terminal mode's
  terminal, is a VT100/VT102 with colors (16, 256 and 24-bit), xterm's
  alternate screen and line drawing, 80 or 132 columns by 24 rows plus a
  status line; the VT100's VT52 mode; a Lear Siegler ADM-3A. In terminal
  mode it dials out by Telnet or SSH through the WiFi modem. See
  [The Z80 CP/M machine](cpm/overview.md).
- **The TRS-80 Model 4**: 128 KB, its ROM, four floppy drives, its 64x16
  and 80x24 screens with block graphics in white, green, amber or blue, at
  its own 2 or 4 MHz or faster; LS-DOS, LDOS and a disk of games built in.
  See [The TRS-80 Model 4](trs80/overview.md).
- **letni-pc**: a 386 with about 7.7 MB of memory, a VGA, a mouse, floppy and
  hard disks, and on the Frankless a Sound Blaster 16. See
  [letni-pc](pc/overview.md).
- **The Macintosh LC**: a 68020 with 6 MB of memory, 640x480 in up to 256
  colors, a keyboard and mouse, seven SCSI drives and a floppy drive, on the
  Frankless sound, and TCP/IP or AppleTalk through its WiFi modem. See
  [The Macintosh LC](mac/overview.md).

![LS-DOS on the TRS-80 Model 4](images/generated/trs80-lsdos.png)

## How this guide is organized

- **Getting started**: the boards and flashing.
- **The platform**: what every firmware on the board shares: the displays
  and the graphics machines draw with, the USB keyboard, the SD card and USB sticks, the serial port and WiFi modem
  wiring, drives and disks, ROMs, firmware updates, troubleshooting.
- **Machines**: the emulated computers, each with its own pages:
  - **The Z80 CP/M machine** (the main firmware): how it starts, its set-up,
    its console (the terminal), disks, CP/M, a help page for each tool on
    the built-in disks, the terminal mode (the console as a serial terminal
    on its own: a host, telnet and SSH), and its programming interfaces:
    escape sequences, keys sent, memory maps, the Z80's I/O ports and the
    protocols of the devices this firmware adds;
  - **The TRS-80 Model 4** (a firmware of its own): its disks, settings and
    keyboard;
  - **letni-pc** (a firmware of its own): the PC, its disks, sound and test
    disks;
  - **The Macintosh LC** (a firmware of its own): getting started with your
    ROM and System software, its disks and networking.
- **Building and hacking**: building the firmware, adding a board or a
  machine, how it works inside, and where everything is in the source.

The settings tables, the board pin tables, the hardware information items
and the screenshots are generated from the firmware's own sources when the
guide is built, so they match the firmware it came with. The screenshots
are rendered by the firmware's display code, pixel for pixel.
