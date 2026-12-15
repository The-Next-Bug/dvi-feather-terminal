# WiFi modem

A board wired for one (the [Frankless](../start/boards.md#frankless-frankless))
can have an ESP8266 module running
[Zimodem](https://github.com/bozimmerman/Zimodem) on its serial port and
switch the port between a plain serial line and that modem (we build
[our fork](https://github.com/arlaneenalra/Zimodem/tree/frankless-build) of it, with hardware flow control for this wiring). In WiFi modem
mode the terminal resets the module at every start, finds it, sets it up
and gives it the WiFi network from its own settings, so the module never
needs setting up by hand, and a reflashed or replaced one joins by itself.

Calls go out from the modem: [Telnet](telnet.md)'s F11 in terminal mode,
the Z80's [printer](../cpm/printing.md), or a CP/M program talking Hayes
commands on the second serial port (TTY2) in CP/M mode.

The module, its wiring and its Zimodem build are on the platform's
[WiFi modem](../platform/wifi-modem.md) page; this page is what the
terminal does with it. The TRS-80 has the same start-up and Modem panel
(**N** in its menu: [its serial port](../trs80/serial.md#the-wifi-modem)).

*Sources: `src/modem/modem.c` (the start-up), `src/modem/carrier.c` (DCD
and DTR), `src/ui/modempanel.c` (the Modem panel),
`src/system/wifimodem.c` (the board's modem: start-up, panel and
firmware, which the TRS-80 shares), `apps/terminal/modem_glue.c` (SET-UP's
panel and HWINFO),
`src/platform/modem_lines.c` (the pins), `boards/frankless.h` (the
wiring), `lib/zimodem` (the Zimodem build for it).*

## Updating the module's firmware

The terminal writes the module's firmware itself, through the chip's own
boot loader over the serial port, so a module [wired as the board has it](../platform/wifi-modem.md#wiring-an-esp-12f-by-hand) never needs a
USB-serial adapter (a fresh one, still on Espressif's AT firmware or the
vendor's, included). Copy the release ZIP's `modem/ZIMODEM.ZMI` (the
ESP-12F's) or `modem/xhc3f/ZIMODEM.ZMI` (the XH-C3F's) to the root of the
SD card or a USB stick, open the [Modem panel](setup.md#the-modem-panel)
(Return on SET-UP's Port row) and press **Return** on **Update firmware**:

1. The terminal looks for `ZIMODEM.ZMI` on the card, then the stick, and
   checks all of it before anything is erased: the
   [container](../platform/file-formats.md#zimodemzmi) and its CRC, the
   ESP image in it, and that it is for a chip the board takes, its module
   (the board header's `BOARD_MODEM_ESP8266_NAME`, `esp12f`, or
   `BOARD_MODEM_ESP32C3_NAME`, `xhc3f`) and fits its flash (`_FLASH_KB`).
   It shows the file's Zimodem version and module (the module's own
   version is on the Firmware row) or why the file cannot be used.
2. **Return** again writes it: BOOT (the ESP8266's GPIO0, the C3's IO9)
   held low across a reset starts the boot loader, which must answer at
   115200 baud and say which chip it is. A file for the other chip is
   refused here (`Not written: it is an ESP32-C3; the file is for ...`),
   nothing erased. Then the image's parts are erased and written 1 KB at a
   time, each block checked by the loader; the C3's loader is first moved
   to 460800 baud, and reads each part back for an MD5 check. The panel
   and the status line show the progress; about a minute for the
   ESP-12F's 400 KB, a little longer for the C3's 1.1 MB. Keys do nothing
   meanwhile: do not switch off.
3. The module is reset into the new firmware and the usual
   [start-up](#the-start-up) runs: writing it erased Zimodem's saved
   settings, and the start-up gives them back (the rate, the profile, the
   network from SET-UP). Then the panel compares the version the module
   reports with the file's: `Updated: Zimodem ...`, or what it reports
   instead.

The ESP8266's boot loader cannot read the flash back, so the check of its
write is the loader's per-block checksums and the version the new firmware
reports; the C3's also compares an MD5 of each part as read back
(`the flash reads back wrong (MD5)`). If anything goes wrong (`Not written: ...` and the reason), the
module is reset and runs whatever its flash holds; a write cut short
leaves no working firmware, and the start-up says `no answer`, but the
boot loader is in the chip's ROM: Update firmware again always works.

## The Port setting

SET-UP's **Port** row (boards wired for a modem only): `Serial` or `WiFi
modem`. Saving a new Port restarts the board. With the WiFi modem the
line is fixed at 921600 baud, 8N1, RTS/CTS: Baud rate, Data/parity/stop
and Flow control show that, marked `(WiFi modem)`, and are skipped, and
CP/M programs cannot change the rate. Return on the Port row opens the
[Modem panel](setup.md#the-modem-panel): the network, the password,
the address (DHCP or static), Reset modem, Defaults and what the start-up
found. It opens also when WiFi modem is chosen but not saved yet: the
network can be set then, before the save that restarts the board, and the
modem joins it when it starts; its other actions wait for that start.

The network, password and addressing are kept in the terminal's flash,
the password in plain text, like the module's own copy.

## The start-up

At every start in WiFi modem mode (power-on, a reboot, a crash), and on
the panel's Reset modem, the terminal:

1. holds the module in reset 20 ms and reads its boot text at 74880 baud
   (the ESP8266's ROM: the reset cause, shown on the panel's Firmware row),
2. waits for an answer to `AT` at 921600. Zimodem joins its saved network
   before it says anything, for up to 30 s, so silence is waited out (up to
   35 s); bytes that are not text mean another rate,
3. otherwise tries the rates in turn (115200 first, 74880, then 460800
   down to 1200) and moves the module to 921600,
4. sets what it needs (`ATI5`'s profile compared, only differences sent):
   echo (off in terminal mode, on for CP/M programs), result codes, DCD and
   DTR on their pins, DTR hanging up a call,
5. gives it the network (`ATW`) when it is not on it, or not with the
   addressing set on the Modem panel (`ATI9` lists the module's static
   address, if it has one; a static one goes with `ATW`), and saves the
   settings in the module (`AT&W`) only after a change. From a static
   address back to DHCP it then resets the module once: until it
   restarts, the module keeps the static address,
6. reads its version and address, and asks which module it is (`ATI13`,
   the Zimodem builds released with this firmware: `esp12f` or `xhc3f`). The Modem
   panel's Firmware row and HWINFO name it (`ESP32-C3 (xhc3f)`); an older
   Zimodem answers `ERROR` and the module stays unknown until it is
   flashed. The [Telnet panel](telnet.md#ssh) offers SSH unless the module
   is known to be the ESP-12F.

Meanwhile the status line starts with `WiFi modem: ` and the step
(`resetting`, `starting`, `finding its rate`, `joining the network`,
`setting it up`), and the serial port is the modem's: the terminal sends
nothing and shows nothing from it, and CP/M's TTY2 and the printer wait.
If no rate answers, it resets the module once more before giving up.

## On the status line

Once the start-up is over the status line shows the modem where the baud
rate and framing were (in CP/M mode before the flow control):

```
 VT100 80x24 | v0.15.0 | wifi RTS/CTS | telnet | kbd | USB                    14:05
```

| Field | Meaning |
|---|---|
| `wifi` | the modem is on a network; lit (reverse video) while it has a connection open (its DCD) |
| `no wifi` | the modem answers, but has no network: set one on the Modem panel |
| `modem?` | the modem did not answer at any rate |

The network state is what the start-up found: the module is not asked
again, so a network lost later still shows `wifi` until the next start-up.

Calls: while DCD is active (any connection the modem has open) local echo
is off and `wifi` is lit; DCD going inactive ends a telnet call. Hanging up
from the Telnet panel drops DTR, which makes Zimodem drop the call at once
(and falls back to `+++` and `ATH` if it does not).

## HWINFO

[HWINFO](../cpm/tools/hwinfo.md) under CP/M lists the modem as item 36,
`WiFi modem`: the module, Zimodem's version, the network and address
(`(static)` when it is one; and
`connected` during a call), or `no network`, or `missing` when it did not
answer; then the serial port, its rate and the four control lines' pins.
With Port on the serial line it shows `no`, and the pins.

## Troubleshooting

`modem?` or `no answer` on the panel:

- Check the module's power and the four data wires (TXD to J8.5, RXD to
  J8.6, and the two flow control lines, which are crossed: our RTS to its
  GPIO13, our CTS to its GPIO15; [the wiring](../platform/wifi-modem.md#wiring-an-esp-12f-by-hand)).
- The module may be stuck in its boot loader: GPIO0 low at reset (check
  its pull-up).
  The Firmware row shows the ROM's last reset cause and boot mode; boot
  mode `(1,x)` is the boot loader, `(3,x)` the flash.
- Reset modem on the panel tries again; Defaults restores the module's
  factory settings first, then the terminal's (it takes a while).
- A module with no working firmware (a write cut short, the wrong image
  flashed by hand) still has its boot loader:
  [Update firmware](#updating-the-modules-firmware) writes ours.

`no wifi` with Problem `it refused the settings`: the module is not
running our Zimodem build (a fresh ESP-12F has Espressif's AT firmware,
which answers `AT` but not Zimodem's commands):
[Update firmware](#updating-the-modules-firmware) writes it.

Update firmware's `Not written: no answer from the loader`: check the
BOOT (J1.7 to GPIO0) and RST (J1.8) wires and their pull-ups; the loader
also needs GPIO15 low and GPIO2 high at reset, as for a normal start.

`no wifi` otherwise: the network's name or password is wrong, or the network is out
of range. The panel's Problem row says what went wrong last. Zimodem
cannot take a comma or a quote in the name, or a quote in the password.

A long start at every boot (`starting` for up to 35 s): Zimodem is trying
a network it cannot join. Set the right one on the Modem panel.
