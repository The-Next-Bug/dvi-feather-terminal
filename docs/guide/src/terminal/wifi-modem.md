# WiFi modem

A board wired for one (the [Frankless](../start/boards.md#frankless-frankless))
can have an ESP8266 module running
[Zimodem](https://github.com/bozimmerman/Zimodem) on its serial port and
switch the port between a plain serial line and that modem (we build
[our fork](https://github.com/arlaneenalra/Zimodem/tree/dvi-feather-terminal-main) of it, with hardware flow control for this wiring). In WiFi modem
mode the terminal resets the module at every start, finds it, sets it up
and gives it the WiFi network from its own settings, so the module never
needs setting up by hand, and a reflashed or replaced one joins by itself.

Calls go out from the modem: [Telnet](telnet.md)'s F11 in terminal mode,
the Z80's [printer](../cpm/printing.md), or a CP/M program talking Hayes
commands on the second serial port (TTY2) in CP/M mode.

The module, its wiring and its Zimodem build are on the platform's
[WiFi modem](../platform/wifi-modem.md) page; this page is what the
terminal does with it. The terminal's network and the modem's work are
on set-up's Line tab, its [WiFi network](../platform/setup.md#the-wifi-network)
page. The TRS-80 has the same start-up and the same page
([its serial port](../trs80/serial.md#the-wifi-modem)).

*Sources: `src/modem/modem.c` (the start-up), `src/modem/carrier.c` (DCD
and DTR), `src/bios-ui/w_line.c` (the Line tab and its WiFi network
page), `src/system/wifimodem.c` (the board's modem: start-up, the page's
work and the firmware, which the TRS-80 shares), `apps/terminal/modem_glue.c`
(HWINFO),
`src/platform/modem_lines.c` (the pins), `boards/frankless.h` (the
wiring), `lib/zimodem` (the Zimodem build for it).*

## Updating the module's firmware

The terminal writes the module's firmware itself, through the chip's own
boot loader over the serial port, so a module [wired as the board has it](../platform/wifi-modem.md#wiring-an-esp-12f-by-hand) never needs a
USB-serial adapter (a fresh one, still on Espressif's AT firmware or the
vendor's, included). Copy `esp12f/ZIMODEM.ZMI` (the ESP-12F's) or
`xhc3f/ZIMODEM.ZMI` (the XH-C3F's) from the release's `dvi-modem-<version>.zip` to the root of the
SD card or a USB stick, open set-up's Line tab, Return on
[WiFi network](../platform/setup.md#the-wifi-network), and press **Return**
on **Update its firmware**.

**The first time, wait before that.** A module that has no Zimodem yet does not
answer, and the update has to wait until the start-up has given up: it
listens, tries every rate, resets the module and does it all once more, about
80 seconds in all. Until then set-up says `The modem is busy`. Go on
once the page's **Modem** row says `no answer`: that is what a new module should
say, not a fault. (With the vendor's firmware it may say something else sooner;
any state but a step of the start-up will do.) The line's **Mode** must be the
WiFi modem's and saved, or the start-up does not run at all.

Then:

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
   to 460800 baud, and reads each part back for an MD5 check. The page
   shows the progress: a bar, and the step on its Modem row (`firmware: erasing`,
   `firmware: writing`). So does the status line (`WiFi modem: writing 42%`),
   but for a machine that has not started yet. The bar stays at 0% while the
   flash is erased. It takes about a minute for the
   ESP-12F's 400 KB, a little longer for the C3's 1.1 MB. Keys do nothing
   meanwhile: do not switch off.
3. The module is reset into the new firmware and the usual
   [start-up](#the-start-up) runs: writing it erased Zimodem's saved
   settings, and the start-up gives them back (the rate, the profile, the
   network from set-up). Then the page compares the version the module
   reports with the file's: `Updated: Zimodem ...`, or what it reports
   instead.

The ESP8266's boot loader cannot read the flash back, so the check of its
write is the loader's per-block checksums and the version the new firmware
reports; the C3's also compares an MD5 of each part as read back
(`the flash reads back wrong (MD5)`). If anything goes wrong (`Not written: ...` and the reason), the
module is reset and runs whatever its flash holds; a write cut short
leaves no working firmware, and the start-up says `no answer`, but the
boot loader is in the chip's ROM: Update firmware again always works.

## The Line tab

On set-up's [Line tab](setup.md#the-line-tab) (boards wired for a modem
only), **Mode** `WiFi modem` with **Modem** `managed` is this modem; `serial
port` is a plain serial line. Saving a new Mode or Modem restarts the board.
With the managed modem the line is fixed at the **Modem rate** (921600 baud
unless changed, [below](#faster-than-921600)), 8N1, RTS/CTS: Baud
rate, Data/parity/stop and Flow control show that, marked `(managed modem)`,
and CP/M programs cannot change the rate. Return on **WiFi network** opens
[its page](../platform/setup.md#the-wifi-network): the network, the
password, the address (DHCP or static), Join the network, Reset the modem,
Modem defaults, Update its firmware and what the start-up found. Its actions
wait for the modem's start, after the save that restarts the board.

The network, password and addressing are kept in flash, the password in
plain text, like the module's own copy.

## Faster than 921600

**Modem rate** on the Line tab, shown for the managed modem, takes 921600, the
default, or 1000000, 1500000, 2000000, 3000000 or 4000000 baud. Saving it
restarts the board. Over 921600 the module needs the Zimodem released with this
firmware: [update it](#updating-the-modules-firmware) first, at 921600.

The start-up tests a faster rate before it uses or saves it. If the module
refuses it or answers come garbled, the line runs at 921600 as before, and the WiFi
network page's Problem row says that the faster rate failed; its Modem row has
the rate in use (`ready at 2000000`). Short wires matter at these rates; if
transfers go wrong, choose a slower one. (Not yet run on a board.)

## The start-up

At every start in WiFi modem mode (power-on, a reboot, a crash), and on
the WiFi network page's Reset the modem, the terminal:

1. holds the module in reset 20 ms and reads its boot text at 74880 baud
   (the ESP8266's ROM: the reset cause, shown on the page's Firmware row),
2. waits for an answer to `AT` at the **Modem rate** (921600 unless changed). Zimodem joins its saved network
   before it says anything, for up to 30 s, so silence is waited out (up to
   35 s); bytes that are not text mean another rate,
3. otherwise tries the rates in turn (115200 first, 74880, then 4000000
   down to 1200) and moves the module to the Modem rate. One over 921600 is
   tested with ten long answers; if it fails, the module starts over at 921600,
4. sets what it needs (`ATI5`'s profile compared, only differences sent):
   echo (off in terminal mode, on for CP/M programs), result codes, DCD and
   DTR on their pins, DTR hanging up a call,
5. gives it the network (`ATW`) when it is not on it, or not with the
   addressing set on the WiFi network page (`ATI9` lists the module's static
   address, if it has one; a static one goes with `ATW`), and saves the
   settings in the module (`AT&W`) only after a change. From a static
   address back to DHCP it then resets the module once: until it
   restarts, the module keeps the static address,
6. reads its version and address, and asks which module it is (`ATI13`,
   the Zimodem builds released with this firmware: `esp12f` or `xhc3f`). The WiFi
   network page's Module row and HWINFO name it (`ESP32-C3 (xhc3f)`); an older
   Zimodem answers `ERROR` and the module stays unknown until it is
   flashed. The [call window](telnet.md#ssh) dials SSH unless the module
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
| `no wifi` | the modem answers, but has no network: set one on the WiFi network page |
| `modem?` | the modem did not answer at any rate |

The network state is what the start-up found: the module is not asked
again, so a network lost later still shows `wifi` until the next start-up.

Calls: while DCD is active (any connection the modem has open) local echo
is off and `wifi` is lit; DCD going inactive ends a telnet call. Hanging up
from the call window drops DTR, which makes Zimodem drop the call at once
(and falls back to `+++` and `ATH` if it does not).

## HWINFO

[HWINFO](../cpm/tools/hwinfo.md) under CP/M lists the modem as item 36,
`WiFi modem`: the module, Zimodem's version, the network and address
(`(static)` when it is one; and
`connected` during a call), or `no network`, or `missing` when it did not
answer; then the serial port, its rate and the four control lines' pins.
With the line's Mode on the serial port it shows `no`, and the pins.

## Troubleshooting

`modem?` or `no answer` on the WiFi network page:

- Check the module's power and the four data wires (TXD to J8.5, RXD to
  J8.6, and the two flow control lines, which are crossed: our RTS to its
  GPIO13, our CTS to its GPIO15; [the wiring](../platform/wifi-modem.md#wiring-an-esp-12f-by-hand)).
- The module may be stuck in its boot loader: GPIO0 low at reset (check
  its pull-up).
  The Firmware row shows the ROM's last reset cause and boot mode; boot
  mode `(1,x)` is the boot loader, `(3,x)` the flash.
- Reset the modem tries again; Modem defaults restores the module's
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

`Updated: ... (a locked loader: not read back)`: the C3's loader refuses the read-back check, as one
its vendor locked does. The firmware is written all the same, checked block by block
and by the version it reports. `Not written: the chip is locked to its maker's
firmware`: it starts nothing else; nothing was erased.

`Not written: the loader refused ...` with an error number: the boot loader
answered, but not with a yes. Try again first, after switching the board off and
on; if it comes again, the whole message says at which step (please report it with
the module's name).

`no wifi` otherwise: the network's name or password is wrong, or the network is out
of range. The page's Problem row says what went wrong last. Zimodem
cannot take a comma or a quote in the name, or a quote in the password.

A long start at every boot (`starting` for up to 35 s): Zimodem is trying
a network it cannot join. Set the right one on the WiFi network page.
