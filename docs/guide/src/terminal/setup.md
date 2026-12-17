# SET-UP

SET-UP is a panel over the bottom of the screen for the terminal's own
settings and its serial line. The selected setting is marked `>` and its
name is bold; each setting's current choice is shown in reverse video.

The board's settings, the display, the clock, the sound and the
diagnostics, are in [set-up](../platform/setup.md), the screen every
firmware shares: **B** opens it from here. So are the hardware list, the
firmware update and the board's restart, and in CP/M mode the machine's
drives and its reset.

![SET-UP](../images/generated/setup.png)

Sources: `src/ui/setup.c` (the page), `src/ui/setupflow.c` (opening,
saving, its panels and set-up over the terminal), `apps/terminal/setup_glue.c`
(the board behind them), `apps/terminal/terminal_bios.c` (the terminal's
set-up).

## Opening it

- **F12** (or **Pause**) on the USB keyboard. While it is open, data from
  the host waits in the receive buffer (with flow control the host is held
  off).
- **`CSI ? 999 ~`** (`ESC [ ? 9 9 9 ~`) from the host, a sequence private
  to this terminal. The bytes the host sends next are taken as keys, so it
  can be driven from a PC: `tools/hostbridge.py` sends it on Ctrl-\ and
  passes your keys to the terminal until F10, or Ctrl-\ again. (Not on the
  ADM-3A, which has no such sequence; F12 still works.)
- By itself, on a board with nothing saved (a new one, or after set-up's
  Clear all): [set-up](#set-up) opens at the start, saying
  `No settings saved yet: set them up and save (F10).`, at each start until
  something is saved. Esc leaves it for the terminal.

## Keys

| Key | Action |
|---|---|
| Up, Down | select a setting |
| Left, Right, Space | change it |
| **F10**, **S** | save to flash, apply and leave (a terminal type with 80 columns only clears a wider screen, as the host's DECCOLM does) |
| **Esc**, F12, Pause | leave; with changes that are not saved it [asks first](#saving) |
| **Return** | on the Port row, with the WiFi modem: the [Modem panel](#the-modem-panel) |
| **B** | [set-up](#set-up): the display, the clock and sound, the diagnostics and hardware list, the firmware update, the restart; in CP/M mode the drives and the machine's reset. With changes on this page not saved, it says to save or undo them first |
| **T** | show the [demo screen](../platform/displays.md) until a key |
| **P** | the Printer panel: the Z80 machine's printer through a WiFi modem; see [Printing](../cpm/printing.md#the-printer-panel) |
| **N** | terminal mode: the Telnet panel, for a host reached through a WiFi modem; see [Telnet](telnet.md#the-telnet-panel) |

## Saving

Nothing is written to flash before **F10** or **S** on this page. The panels
opened from it (P, N) hand their choices back with Return, and Esc
drops what was changed in them. While something is not saved, the page says
`Not saved yet`, and leaving it asks:

![SET-UP asks before it is left with changes](../images/generated/setup-ask.png)

**Y** saves and leaves, **N** leaves with everything as it was, and Esc (or
F12 again) goes back to the page. F12 in one of the panels drops that
panel's changes first. A new Mode or Port restarts the board when it is
saved; its row, the page and the question say so.

The WiFi module is on a network as soon as the Modem panel joins it;
leaving SET-UP without saving (Esc, N) resets the module and it joins the
saved network again (unless none is saved: the module then keeps its own).

## The settings

{{#include ../generated/settings-main.md}}

| Setting | Notes |
|---|---|
| Port | boards with a WiFi modem only (the Frankless): the serial port as a plain serial line, or the WiFi modem wired to it. Saving a new Port restarts the board. With the WiFi modem, Baud rate, Data/parity/stop and Flow control show its fixed line (`921600`, `8N1`, `RTS/CTS`, each marked `(WiFi modem)`) and are skipped, and Return on the Port row opens the modem's settings |
| Baud rate, Data/parity/stop | the serial line; applied as soon as SET-UP saves |
| Flow control | see [Connecting a host](host.md#flow-control); RTS/CTS only on boards with the pins |

The terminal's own settings, the Mode and the Z80's speed are on
[set-up's Machine tab](#the-machine-tab); the Status line and the USB log on
its Display and Diagnostics tabs.

What the host switched (DECBKM, DECANM, LNM, DECCOLM) stays in use when this
page saves, until a reset; the power-on choices are the Machine tab's.

**T** does not keep the terminal's screen (there is no memory for a copy),
so SET-UP comes back over a cleared screen, as after a width change.

## Set-up

**B** opens [set-up](../platform/setup.md) over every row but the status
line; the keys, its tabs and saving are described there. In the terminal it
has:

| Tab | |
|---|---|
| Main | the firmware, its version and board; the date and time; the hardware found |
| Display | the [display mode](../platform/displays.md#changing-the-display-mode), [Colors and Palette](colors.md), [Blank after](../platform/displays.md#screen-blanking), the [Status line](status-line.md): shown, hidden, or its debug lines |
| Clock & Sound | the [clock](clock.md) and the status line's clock; the [bell and the sound chip](sound.md) on a board with a DAC |
| Storage | in both modes: the CP/M machine's [drives, the disks on the card and the card](../platform/setup.md#the-storage-tab) (drive sets, Install the built-in disks, Format the card); the CP/M machine has no ROM rows |
| Machine | the [Mode, the Z80's speed and the terminal's settings](#the-machine-tab); in CP/M mode Reset the machine |
| Diagnostics | the USB log, the hardware found: the board, its chip and clock, the display mode, the serial line, the card, what is on the USB port, and in CP/M mode the machine's memory, sound and drives |
| Exit | save, leave, the defaults, restart the board (the last resort when the terminal is stuck; CP/M drives are written back first), Clear all saved settings, [update the firmware](../platform/firmware-update.md) |

Its settings are saved by its own **F10**, apart from this page's, in the
record every firmware shares: the TRS-80 finds the same display, clock and
sound. Closing set-up goes back to the terminal, not to this page. A
display mode with room for 80 columns only, picked while the terminal is
132 wide, shows the first 80 while set-up is open; the terminal is then 80
wide, cleared as after the host's DECCOLM. Saving a mode with room for 132
again brings the saved 132 columns back the same way.

### The Machine tab

![Set-up's Machine tab in CP/M mode](../images/generated/terminal-setup-machine.png)

| Setting | Notes |
|---|---|
| Mode | a serial terminal, or the console of the [Z80 CP/M machine](../cpm/overview.md); saving a new mode restarts the board |
| Z80 speed | CP/M mode: free running, or held to a speed from 2 to 15 MHz. See [The machine's speed](../cpm/overview.md#the-speed). In terminal mode it shows `(CP/M mode)` and is skipped |
| Columns | 80 or 132 at power-on, and after F11 in CP/M mode; the screen changes width at once, cleared. With Terminal type ADM-3A, or a display mode with room for 80 columns only, it shows `80` with the reason and is skipped |
| Terminal type | VT100, VT52 or ADM-3A at power-on and after a reset; see [Terminal types](terminal-types.md). Changing to or from ADM-3A clears the screen |
| Character set | UTF-8 or Latin-1: what the host's bytes from 80h mean, for the VT100 in terminal mode; see [Character set](charset.md#utf-8). With the VT52, the ADM-3A or in CP/M mode it shows `Latin-1` with the reason and is skipped |
| Backspace sends | what Backspace sends at power-on and after a reset (DECBKM); BS suits vttest and CP/M software |
| Local echo | keys typed are shown on the terminal as well as sent |
| New line (LNM) | at power-on and after a reset: Return sends CR LF, and LF also returns the cursor. Not used in CP/M mode |
| Reset the machine | CP/M mode only: Return, and the machine [starts again](../cpm/start.md#starting-again) from drive A when set-up closes, as **F11** does without set-up |

Columns is in use at once: a new width clears the screen as the host's
DECCOLM does (leaving set-up without saving puts the width back, cleared
again). The others are in use as set-up closes, after its **F10** (a new
Mode restarts the board first): a new terminal type resets the terminal. An upgrade from firmware before set-up
keeps the values the old SET-UP saved.

## The Modem panel

With Port on the WiFi modem (boards wired for one: the Frankless),
**Return** on the Port row opens the Modem panel, also before a new Port
is saved: the network can be set first, and the save that restarts the
board keeps it (the modem itself starts only then, so its other actions
wait):

- **Network** and **Password**: the WiFi network the modem joins, kept in
  the terminal's flash (the password in plain text) and given to the
  modem at every start, so a reflashed or replaced module joins by itself.
  Type them (Backspace takes the last character off; the password shows as
  stars); **Return** on either has the modem join, and keeps them for
  SET-UP's F10 or S to [save](#saving): leaving SET-UP without saving
  resets the module, which goes back to the saved network. Left empty, the modem keeps the network it was given some other way.
  Zimodem cannot take a comma or a quote in the name, or a quote in the
  password.
- **Address**: `DHCP` (the network gives the modem its address) or
  `static`, the current one highlighted; Left, Right or Space change it. Static adds **IP address**,
  **Subnet mask**, **Gateway** and **DNS server** (digits and dots, e.g.
  `192.168.1.20`, `255.255.255.0`); under DHCP they show `-` and are
  skipped, but kept for the next time. **Return** on Address or any of
  them keeps the network and has the modem join with that addressing,
  once the addresses make sense together: a mask like `255.255.255.0`,
  the address and the gateway two different hosts on that subnet, a DNS
  server set, and a network name. Going back to DHCP restarts the module
  after the join: until then it keeps its static address.
- **Reset modem**: resets the module and sets it up again, as at power-on.
- **Defaults** (Return twice): the module's factory settings, then the
  terminal's own (rate, flow control, the DCD and DTR lines, the network).
- **Update firmware**: Return finds `ZIMODEM.ZMI` on the SD card or a USB
  stick and checks it; Return again finds which chip is fitted and, if it
  is the file's, writes it into the module; see
  [Updating the module's firmware](wifi-modem.md#updating-the-modules-firmware).
- **Status**, **Firmware**, **Problem**: where the modem's start-up is,
  the network it is on and its address, Zimodem's version and the module
  (from `ATI13` at the start-up, or found by a flash), the ESP8266's last
  reset cause, and the last thing that went wrong.

Every start in WiFi modem mode (power-on, a restart, a crash) resets the module
and sets it up; the status line says `WiFi modem: ...` meanwhile, and the
serial port is the modem's until it is done. The wiring, the start-up's
steps and what goes wrong: [WiFi modem](wifi-modem.md).

## Settings in flash

This page's settings live in two flash sectors used in turn, each save with
a sequence number and a checksum, so a save cut short by a power loss keeps
the previous settings; set-up's are kept the same way in a record of their
own. Flashing new firmware keeps them. A save holds up the terminal for
30-50 ms (the flash erase); the picture stays.
