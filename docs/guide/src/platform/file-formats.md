# File formats

The files on the SD card or a USB stick that every firmware, or the board
itself, reads and writes. Each machine's own are on its pages: the
[Z80 CP/M machine's](../cpm/reference/file-formats.md) disk images, drive
sets and tunes; the [TRS-80's](../trs80/disks.md#other-disks) DMK images.

## USBLOG.TXT

Text with CR LF line ends, each line the seconds since power-on and an
event (see [Troubleshooting](troubleshooting.md#the-usb-log)).
Each power-on starts with a line giving the firmware and the date.

## FIRMWARE.UF2

A UF2 file for the RP2350 (family `rp2350-arm-s`) with the blocks in order,
as `picotool` and the build write them; see
[Firmware updates](firmware-update.md).

## ZIMODEM.ZMI

The [WiFi modem](../terminal/wifi-modem.md)'s firmware with what it is
for, so that the terminal can refuse a wrong file before it erases
anything ([Updating the module's firmware](../terminal/wifi-modem.md#updating-the-modules-firmware)).
`scripts/build-zimodem.sh` writes it with `src/modem/zmi_gen.py`, and the
terminal's release ZIP has it in `modem/` (the ESP-12F's) and `modem/xhc3f/` (the
XH-C3F's); `src/modem/zmi.c` reads it. Little-endian:

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | `ZMI1` |
| 4 | 2 | header size: 64, or more (a later version's fields, skipped) |
| 6 | 1 | chip: 1 ESP8266, 2 ESP32-C3 |
| 7 | 1 | 0 |
| 8 | 16 | module, NUL-padded (`esp12f`, `xhc3f`) |
| 24 | 24 | Zimodem's version as `ATI4` reports it, NUL-padded |
| 48 | 4 | the flash size the image is built for, in bytes |
| 52 | 4 | parts (1-16) |
| 56 | 4 | bytes of parts, from the header's end to the CRC |
| 60 | 4 | 0 |

Then each part: its flash address (4 bytes; a multiple of 4 KB, ascending,
not overlapping, inside the flash), its length (4 bytes, not 0) and its
data; then a CRC-32 (as zlib's) of every byte before it. Every container
has an ESP image at address 0: `E9h` first, and the flash size in its
header (byte 3, high nibble) is the container's. An ESP8266 container's is
the firmware (sizes coded 0 512 KB, 1 256 KB, 2 1 MB, 3 or 5 2 MB, 4 or 6
4 MB, 8 8 MB, 9 16 MB). An ESP32-C3 container's is the boot loader (sizes
coded 0 1 MB to 4 16 MB, doubling) with chip id 5 in its extended header
(bytes 12-13), followed by the partition table at `8000h`, boot_app0 at
`E000h` and the application at `10000h`: the parts esptool merges into
`zimodem-xhc3f.bin`, without its gaps.

The checks before flashing: the header's fields, the parts, the ESP
image, the CRC, and that the chip is one the board takes, with that
chip's module name and flash size. The chip fitted is then asked in the
boot loader, before anything is erased.
