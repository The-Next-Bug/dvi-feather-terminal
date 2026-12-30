# Flashing

## The release ZIP

Each release (`dvi-terminal-<version>.zip`) holds:

| File | What it is |
|---|---|
| `<target>/FIRMWARE.UF2` | the firmware for one board (see [Boards](boards.md)), for BOOTSEL and, under this name, the [firmware update](../platform/firmware-update.md) |
| `<target>/dvi_terminal.bin` | the same as a raw binary, for other flashing tools |
| `<target>/build-info.txt` | how it was built: versions, options |
| `guide/` | this guide (`guide/index.html`) |
| `modem/` | the [WiFi modem](../platform/wifi-modem.md#the-zimodem-build)'s firmware (`modem/xhc3f/` the XH-C3F's), with `README.txt`, its sources and licenses |
| `FLASHING.txt` | these steps in short |
| `CHANGES.md` | what changed since the previous release |
| `LICENSE`, `THIRD-PARTY.md`, `licenses/` | the licenses |
| `SHA256SUMS` | checksums of the files |
| the source | the source of the built commit |

The same release has `dvi-trs80-<version>.zip`, the
[TRS-80 Model 4](../trs80/overview.md): a firmware of its own, its
`<target>/FIRMWARE.UF2` flashed in the same ways, with `README.txt`, its
licenses and checksums; its guide and source are the terminal's. So has it
`dvi-letni-pc-<version>.zip`, [letni-pc](../pc/overview.md), a PC for the
boards with PSRAM, and `dvi-mac-<version>.zip`, a
[Macintosh LC](../mac/overview.md) for the same boards (without Apple's ROM,
which you provide). The guide
alone is `dvi-terminal-<version>-guide.zip`.

## Flashing over USB (BOOTSEL)

1. Unplug the board. On boards whose USB port is the keyboard's host
   port, disconnect any 5 V supply fed into VBUS (or a powered OTG adapter)
   and the keyboard first
   (see [Keyboard](../platform/keyboard.md)).
2. Hold the **BOOTSEL** button and plug the board into a PC by USB (on the
   Frankless, set the USB switch to the USB-C socket). A drive named
   `RP2350` appears.
3. Copy `<target>/FIRMWARE.UF2` for your board onto that drive. The
   board restarts with the new firmware.

This always works, whatever state the firmware is in, so it is also the
way back after a failed [firmware update](../platform/firmware-update.md).

BOOTSEL is for the first installation and for recovery. Once the firmware
runs, install later versions, and change between firmwares, from an SD card
or a USB stick instead: it needs no PC, no unplugging of the keyboard or
its 5 V supply, and it checks the file before it writes anything. See
[Firmware updates](../platform/firmware-update.md).

## First start

At power-on the startup logo shows for 10 seconds, with the build on the
status line (monitors take a few seconds to show a new signal); a key or
the first byte from the host ends it early. Then the terminal starts with
the default settings: 800x600, 80 columns, VT100, 115200 8N1 on the
serial port, no flow control.

The settings are kept in flash across power-offs and firmware updates.
