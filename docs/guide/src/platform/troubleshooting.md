# Troubleshooting

What follows holds for every firmware: the display, the keyboard, USB
sticks and crashes. The [TRS-80](../trs80/troubleshooting.md),
[letni-pc](../pc/troubleshooting.md) and the
[Macintosh](../mac/troubleshooting.md) have pages of their own for the machine
itself.

The tools for finding out more are [set-up](setup.md)'s, in every
firmware: the status line's debug lines (Display tab: the Z80 CP/M
machine's `debug`, `debug usb` and `debug serial`, the TRS-80's `debug`),
the USB log (Diagnostics tab) and the hardware found (Diagnostics tab, and
Main's summary).

## No picture

- **At power-on**: monitors take a few seconds to show a new signal; the
  logo shows for 10 seconds. Check the DVI/HDMI cable and that the monitor
  takes 800x600 at 60 Hz, the mode a new board starts in.
- **After changing the Display mode**: wait 20 seconds, or switch the board
  off and on; it goes back to the old mode (see
  [Displays](displays.md#changing-the-display-mode)).
- **A capture device shows nothing**: try Display 720x480 or 640x480;
  many take neither 1024x600 nor 800x600.
- **The monitor shows no mode it starts in**: set another on a monitor
  that does, or build a firmware with `-DDVI_MODE=1024x600` (see
  [Building from source](../hacking/building.md)), its default until a mode
  is saved. A saved Display setting still wins over it.
- **After the screen blanked**: press a key; the monitor takes a few
  seconds to find the signal, and the firmware gives it a second start
  after 3 seconds.

## The keyboard does nothing

- In the terminal, check `kbd` on the [status line](../terminal/status-line.md): no `kbd` means the USB
  host does not see a keyboard (in the TRS-80, the
  [keyboard page](../trs80/keyboard.md#the-keyboard-page) shows the last USB
  key). On the Pico 2 and the Feathers the keyboard
  needs 5 V, from a powered OTG adapter or fed into VBUS (a Feather's USB
  pin; see [Keyboard](keyboard.md)); on the Frankless the USB switch must be
  on the hub.
- Up to three hubs are supported (the Frankless's own counts; a third is
  experimental, not yet tried on hardware). A fourth
  shows in set-up's hardware list (Diagnostics), in the `USB devices` row, as `0 (hub n port p) setting up`
  for about 20 s, while devices plugged in meanwhile wait; then its port
  is turned off and the row says `1 refused (too many)`.
  Unplugging it and plugging it in again tries it again.
- The screen is blanked: the first key only wakes it.
- In the terminal, `key ...` on the **debug serial** status line changes but the host
  sees nothing: check the
  serial wiring and line settings ([Connecting a host](../terminal/host.md)),
  and Flow control (`RTS/CTS` without the wires holds every key back).

## USB sticks

The stick must be FAT12, FAT16 or FAT32 with 512-byte sectors (most up to
32 GB; larger ones are usually exFAT and need formatting as FAT32 first).
The status line shows `USB` when a stick is in use, `?` when one could not
be used. Pull a stick only when `USB` is not lit.

## The USB host restarts by itself

The firmware checks the USB host. When a device has been setting up for
over 20 seconds, a device on the port could not be set up at all, the hub (or the device on the port) stops answering a
status request sent every 5 seconds, or a USB stick stops answering in the
middle of a command, it restarts the USB host: every device is dropped and
set up again, without resetting the terminal or the machine; the
keyboard is gone for about half a second, and a stick in use as `USB:` is
unmounted and mounted again. If restarting does not help, it waits longer
each time before the next (up to 16 times as long). The `debug usb`
status line shows the events.

## The USB log

With **USB log** on [set-up](setup.md)'s Diagnostics tab set to `SD card USBLOG.TXT` (and saved), the USB
host keeps a log in `USBLOG.TXT` in the SD card's root, created if it is
not there. Every few seconds the USB events, TinyUSB's own error messages
and any restart (with the devices it saw) are added, each line with the
seconds since power-on; each power-on starts with a line giving the
firmware and the time. Set it back to `off` to stop (the file stays). In
terminal mode the card is mounted for the log; in CP/M mode it is written
only while the card is mounted.

## Crash reports

If the firmware stops (a crash, or the main loop stuck for 8 seconds: no
clock, no keyboard), the status line says so: `PANIC ...`,
`HARD FAULT ...` or `STUCK ...`, with the code addresses involved, which
identify the place with the build's `dvi_terminal.elf` (CI keeps it with
each build). After a crash, or 20 seconds stuck inside an interrupt
handler, the board restarts by itself after 20 seconds; the next start
shows `The last run ended with: ...` under the banner and adds it to the
USB log. Please include that line and the firmware version in a bug report.

`STUCK` also shows during long operations that keep the main loop busy,
such as formatting a card or checking a firmware file; it goes away once
they finish.

## The status LED

Boards with a status LED (see [Boards](../start/boards.md)): off while the
screen is on, flashing while the SD card, a USB stick or the serial line is
busy. With the screen blanked it also flashes once a second, so a board
that has hung shows a light that stays on or stays off.

## Starting over

- **Restart the board** on set-up's Exit tab restarts the board, as at
  power-on.
- To flash afresh, use BOOTSEL ([Flashing](../start/flashing.md)); the
  settings are kept.
