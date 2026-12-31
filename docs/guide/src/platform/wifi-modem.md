# WiFi modem

A board wired for one (the [Frankless](../start/boards.md#frankless-frankless))
can have an ESP8266 module (an ESP-12F), or an ESP32-C3 in the same
footprint, running [Zimodem](https://github.com/bozimmerman/Zimodem) on its
[serial port](serial.md), with four more lines for its reset, boot loader,
DCD and DTR. This page is the module and its wiring; what the terminal and
the Z80 CP/M machine do with it (the start-up, set-up's WiFi network page, writing its
firmware, calls) is on the terminal's [WiFi modem](../terminal/wifi-modem.md)
page; the TRS-80 does the same ([Serial port and printer](../trs80/serial.md#the-wifi-modem)).

Sources: `boards/frankless.h` (the wiring), `src/platform/modem_lines.c`
(the pins), `lib/zimodem` (the Zimodem build for it).

## Wiring: an ESP-12F by hand

The Frankless's serial port is on J8 (with RTS/CTS); the modem's four
control lines go to J1. Top view, the USB-A end up and the board edge
(audio jack side) on the right; `[ ]` marks the square pin-1 pad. J1's
columns line up with J8's right-hand two.

```
             USB-A end
  J1      odd   even  |
          [1]    2    |   1 VBUS (5 V)   2 GND
           3     4    |   3 GP29         4 GP28
           5     6    |   5 GP27 DTR     6 GP26 DCD
           7     8    |   7 GP25 BOOT    8 GP24 RST
           9    10    |   9 GND         10 3V3
                      |  board edge
  J8   5     3   [1]  |   1 3V3   3 RTS (GP23, out)   5 RX (GP21, in)
       6     4    2   |   2 GND   4 CTS (GP22, in)    6 TX (GP20, out)
             HDMI end
```

ESP-12F pins, antenna up, shield toward you: left side RST, ADC, EN,
GPIO16, GPIO14, GPIO12, GPIO13, VCC; right side TXD, RXD, GPIO5, GPIO4,
GPIO0, GPIO2, GPIO15, GND (top to bottom).

| From | To | Signal | Notes |
|---|---|---|---|
| J8.1 3V3 | VCC, EN (through its pull-up) | power | |
| J8.2 GND | GND | | |
| J8.3 RTS (GP23 out) | GPIO13 (U0CTS) | flow control | |
| J8.4 CTS (GP22 in) | GPIO15 (U0RTS) | flow control | pull-down to GND (a boot strap) |
| J8.5 RX (GP21 in) | TXD | data | |
| J8.6 TX (GP20 out) | RXD | data | |
| J1.6 GP26 (in) | GPIO14 | DCD | low while the modem has a connection open |
| J1.5 GP27 (out) | GPIO12 | DTR | the terminal drops it to hang up |
| J1.8 GP24 (open drain) | RST | reset | pull-up to 3V3 at the module |
| J1.7 GP25 (open drain) | GPIO0 | boot loader | pull-up to 3V3 at the module |
| J1.9 GND | GND | | a second ground, optional |

Pull-ups: GPIO0, GPIO2, EN and RST up to 3V3, GPIO15 down to GND. 4.7k
or 5.1k on RST and GPIO0, not 10k: until the firmware sets GP24-29 they
keep the RP2350's reset pull-downs (about 50k, and erratum RP2350-E9's
leakage), and against those a 10k pull-up gives only about 2.7 V, too close
to the ESP8266's reset threshold; 4.7k or 5.1k gives about 3.0 V. Breakout
boards often pull up EN and pull down GPIO15 already, but not RST or
GPIO0: check. 5.1k for every resistor works (the author's module); what
matters is the direction. A resistor in series on RXD (1k to 5.1k) lets a
USB-serial adapter drive it for flashing and costs nothing at 921600 baud.

Leave J1.1 (VBUS) unused unless the module has its own regulator, and never
feed J8's 3V3 and a regulator together. J1.3 and J1.4 (GP29, GP28) stay
free.

DCD is on GPIO14, the pin the frankless-wifi carrier board uses
(`reworked/frankless-wifi` in the Frankless's board repository: the module,
its own regulator from J1.1 and these lines on one board that plugs onto J1
and J8). Earlier builds used GPIO4: a module wired that way needs the wire
moved to GPIO14 along with the firmware update (the pin is the firmware's
now). The carrier uses 10k pull-ups on RST and GPIO0,
which works because the start-up resets the module once the terminal's
firmware has let go of GP24 and GP25.

The pins are in the board header; the [board's table](../start/boards.md)
lists them, and [HWINFO](../terminal/wifi-modem.md#hwinfo) shows them.

## The Zimodem build

The module runs our Zimodem build (`lib/zimodem`, its own `BUILDING.md`):
hardware RTS/CTS on GPIO13/15 for J8, DCD on GPIO14 and DTR on GPIO12 for
J1, as wired above. The build fixes those pins: whatever the module saved
before is ignored, and `ATS47`, `ATS49`, `ATS51`, `ATS55` refuse other pins,
so a module flashed with it is wired right without any setting. The
terminal's release ZIP has it in `modem/`: `zimodem.bin`, its `build-info.txt` (the
version `ATI4` reports), its sources and its
[licenses](../hacking/licenses.md#the-wifi-modems-firmware);
`modem/README.txt` tells how to flash it with esptool. Zimodem's other
settings (its rate, echo, the DCD and DTR levels, the network) are the
terminal's to set: do not set those by hand, the next start sets them back.

### A computer's own TCP/IP: PPP and SLIP

A computer with a TCP/IP of its own (a Macintosh with MacTCP and MacPPP, a PC
with a packet driver) can use the modem as its way to the network. It dials a
number that stands for a mode:

| Dial | Mode | |
|---|---|---|
| `ATDT5517546` or `AT+PPP` | PPP | the computer is told its address. Ends when it closes the link |
| `ATDT5517545` or `AT+SLIP` | SLIP | give the computer the modem's own address (`ATI2`) by hand |

Both also end at a reset of the modem, or when the computer drops DTR if
`ATS63=2` was given before. The computer uses **the modem's own address** on the
WiFi network, so everything sent there goes to it, and nothing else on the
network needs setting up. Name servers are not passed on: enter your router's
address, or another.

This needs the Zimodem of 2026-12-29 or later: in earlier ones packets from the
network never reached the computer with an ESP-12F.
[Update its firmware](../terminal/wifi-modem.md#updating-the-modules-firmware).
The Macintosh's settings are under
[TCP/IP on the Mac](../mac/network.md#tcpip-on-the-mac).

### AppleTalk: LocalTalk over WiFi

`AT+LOCALTALK` puts the modem on a LocalTalk network that goes over WiFi as
LToUDP: each frame is a UDP multicast to 239.192.76.84, port 1954, after four
bytes that tell its sender. On the serial line each frame (to, from, type and
data, without its check bytes) is a SLIP frame. The answer is `ERROR` without a
WiFi network. The mode ends with a frame of the one byte 0, at a reset of the
modem, or when the computer drops DTR if `ATS63=2` was given before.

A computer on the network can send the modem the same packets at its own
address, UDP port 1955. While they come, at least one in 5 seconds (the four
bytes alone will do), the modem drops the multicasts. `tools/ltoudp.py relay`
does that; [why](../mac/network.md#if-appletalk-is-slow).

[Our router](../mac/network.md#the-router) needs no multicasts in either
direction. The modem sends its four bytes alone every 2 seconds, by broadcast to
UDP port 1956; a router answers with the bytes 0 0 0 1 to the modem's port 1955,
and from then on both send only to each other's address, those ports. After 5
seconds of silence the modem uses the group again.

The Macintosh does all that by itself:
[AppleTalk over WiFi](../mac/network.md#appletalk-over-wifi). It needs the
Zimodem of 2026-12-30 or later.

### The XH-C3F (ESP32-C3)

The frankless-wifi carrier also takes a Sparkleiot XH-C3F, an ESP32-C3 in
the ESP-12F's footprint, and the terminal's release ZIP has a Zimodem build for it in
`modem/xhc3f/` (`ZIMODEM.ZMI` for the terminal, `zimodem-xhc3f.bin` for
esptool, its `build-info.txt`, sources and licenses). Its pins are on the
same pads under the C3's names: CTS IO5, RTS IO10, DCD IO3, DTR IO4, boot
loader IO9 (IO8 must be pulled up), RST on EN; fixed by the build in the
same way. The terminal writes it as it writes the ESP-12F's
([Updating the module's firmware](../terminal/wifi-modem.md#updating-the-modules-firmware)): copy `modem/xhc3f/ZIMODEM.ZMI`
to the card or a stick. Which module is fitted is found when it is
flashed, so a board header names both (`BOARD_MODEM_ESP8266` and
`BOARD_MODEM_ESP32C3`, each with its module's name and flash) and the
file for the other one is refused before anything is erased. By hand,
`zimodem-xhc3f.bin` goes at address 0 with esptool, through the C3's own
USB (pads 19/20, not wired on the carrier) or a USB-serial adapter on
RXD0/TXD0 (`modem/README.txt`). Its boot loader talks at 115200, so the
start-up's first step (the ESP8266's boot text at 74880) reads nothing
useful from it and the panel's ROM line stays empty; the rest of the
start-up is the same.

