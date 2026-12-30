# dvi-feather-terminal

> **Note:** this project is built with heavy use of AI. Most of its code,
> tests and documentation were written with an AI coding assistant
> (Anthropic's Claude, through Claude Code), at the maintainer's direction,
> and tested on real hardware by the maintainer. Commits made this way carry
> a `Co-Authored-By: Claude` line.

Firmware for Raspberry Pi RP2350 boards with a DVI/HDMI connector (the
Pico 2 with the Pico DVI Sock, Adafruit's Feather RP2350 HSTX, the
Frankless): a platform made of the video output, a USB keyboard and USB
sticks, an SD card, a serial port, and on some boards a clock chip, sound
and a WiFi modem, with emulated machines built on it:

- **The Z80 CP/M machine** (`dvi-terminal-<version>.zip`): a Z80 running
  CP/M 2.2, banked CP/M 3 or MP/M II from disk images on the SD card, with
  F83 Forth, WordStar 4, an AY-3-8910 sound chip and tools to move files.
  Its console is a VT100/VT102 (also a VT52 and an ADM-3A) with 16, 256 and
  24-bit color, 80 or 132 columns by 24 rows plus a status line. In
  **terminal mode**, the default, that console is a serial terminal on its
  own: a 3.3 V UART in, the monitor as its screen, the USB keyboard typing
  to the host, and on the Frankless Telnet and SSH through the WiFi modem.
- **The TRS-80 Model 4** (`dvi-trs80-<version>.zip`): LS-DOS 6.3.1 and, in
  its Model III mode, LDOS 5.3.1, from DMK disk images on the SD card.
- **letni-pc, a PC** (`dvi-letni-pc-<version>.zip`, for boards with PSRAM;
  early work): a 386 with a VGA, a mouse and a Sound Blaster, running DOS
  from floppy and hard disk images on the SD card.
- **The Macintosh LC** (`dvi-mac-<version>.zip`, for boards with PSRAM; an
  alpha version): a 68020 with 256 colors, running System 7 from hard disk,
  CD-ROM and floppy images on the SD card. Apple's ROM and System software
  are not included.

The name comes from where it started, the Adafruit Feather RP2040 DVI
(supported up to v0.4.0; the firmware outgrew the RP2040).

## Documentation

The **user guide** covers everything: boards and wiring, flashing, the
platform, each machine, and building and hacking on the source.

- Online: [the latest release's](https://the-next-bug.github.io/dvi-feather-terminal/latest/),
  [the one in development](https://the-next-bug.github.io/dvi-feather-terminal/latest-dev/)
- The platform's [API reference](https://the-next-bug.github.io/dvi-feather-terminal/latest-dev/api/),
  for writing a machine or changing the source (the version in development's)
- In the terminal's release ZIP (`dvi-terminal-<version>.zip`) as `guide/`, for
  every firmware
- Source: [`docs/guide/src/`](docs/guide/src/SUMMARY.md) (mdBook; this
  branch's, which may be ahead of the release)

Good places to start:

| | |
|---|---|
| [Introduction](docs/guide/src/introduction.md) | what the platform and the machines do |
| [Boards](docs/guide/src/start/boards.md), [Flashing](docs/guide/src/start/flashing.md) | supported boards, their pins, and installing a release |
| [The platform](docs/guide/src/platform/index.md) | displays, keyboard, SD card and sticks, serial port, drives and disks, firmware updates, troubleshooting |
| [The Z80 CP/M machine](docs/guide/src/cpm/overview.md) | the CP/M machine; [terminal mode](docs/guide/src/terminal/index.md) and [its set-up](docs/guide/src/terminal/setup.md) are in its chapter |
| [The TRS-80 Model 4](docs/guide/src/trs80/overview.md) | the TRS-80 firmware |
| [letni-pc](docs/guide/src/pc/overview.md) | the PC firmware |
| [The Macintosh LC](docs/guide/src/mac/overview.md) | the Macintosh firmware |
| [Building from source](docs/guide/src/hacking/building.md) | toolchain, scripts and build options |
| [How it works](docs/guide/src/hacking/how-it-works.md), [Source map](docs/guide/src/hacking/source-map.md) | the design and where each part of it lives |

## Getting started

1. Download the release ZIP for the machine you want from
   [Releases](https://github.com/The-Next-Bug/dvi-feather-terminal/releases).
2. Hold BOOTSEL while plugging the board into a PC and copy
   `<board>/FIRMWARE.UF2` onto the `RP2350` drive
   ([Flashing](docs/guide/src/start/flashing.md); `docs/FLASHING.txt` in the
   ZIP).
3. Connect a DVI/HDMI monitor and a USB keyboard (through an OTG adapter
   on the Pico 2 and the Feathers).
   In terminal mode, connect a 3.3 V serial adapter (115200 8N1 on the
   Pico 2's GP0/GP1); F12 opens set-up. For the CP/M machine or the
   TRS-80, add a FAT-formatted microSD card
   ([Setting up an SD card](docs/guide/src/cpm/new-card.md)); for the PC, one
   with a DOS on it ([letni-pc](docs/guide/src/pc/overview.md#getting-started));
   for the Macintosh, one with its ROM and a System 7
   ([Getting started](docs/guide/src/mac/start.md)).

## Building

Everything installs under `.toolchain/` (git-ignored); the host needs only
`curl`, `git`, `python3`, `xz`, `nasm` and a C/C++ compiler with `make`.

```sh
git submodule update --init   # pico-sdk, TinyUSB, Zimodem, SeaBIOS, c-ports, trs80-diagnosticrom, test386
scripts/setup-toolchain.sh    # pinned CMake, Arm GNU Toolchain, picotool, clang-tidy, mdBook, Doxygen
scripts/test.sh               # host unit tests
scripts/build.sh              # TARGET=<board> (default pico2-dvi-sock) -> build/<board>/FIRMWARE.UF2
scripts/all.sh                # everything CI does: disks, tests, every board, lint, guide, ZIPs
```

Boards are headers in [`boards/`](boards/) (`example.h` is the template;
see [Adding a board](docs/guide/src/hacking/boards.md)). The rest of the
scripts, the build options, tests and lint, and CI and releasing are in
the guide's [Building and hacking](docs/guide/src/hacking/building.md)
part. Planned work and known issues are tracked with `bd` (beads):
`bd ready`, `bd list`.

## Licenses

The project's own code and documentation are under the MIT license
([`LICENSE`](LICENSE)). Third-party parts (pico-sdk, TinyUSB, z80pack,
FatFs, the Terminus font, Digital Research's CP/M and MP/M, the TRS-80
ROMs and disks, SeaBIOS, Tiny386, and others) keep their own licenses:
[`docs/THIRD-PARTY.md`](docs/THIRD-PARTY.md) lists each, and the guide's
[Licenses](docs/guide/src/hacking/licenses.md) page explains them. Release
ZIPs carry the license texts in `licenses/`.
