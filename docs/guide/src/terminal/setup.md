# Set-up

The terminal's settings are on [set-up](../platform/setup.md), the screen
every firmware shares, over every row but the status line: the display, the
clock and sound, the serial line, the CP/M machine's drives, the terminal's
own settings and the diagnostics. Its keys, its tabs and saving are described
on that page; this one is what the terminal puts on it.

![Set-up's Display tab](../images/generated/terminal-setup-display.png)

Sources: `src/ui/setupflow.c` (set-up, the call window and the demo over
the terminal), `apps/terminal/setup_glue.c` (the board behind them),
`apps/terminal/terminal_bios.c` (the terminal's set-up: its widgets, the
host's rows and the call window).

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
  Clear all): set-up opens at the start, saying
  `No settings saved yet: set them up and save (F10).`, at each start until
  something is saved. Esc leaves it for the terminal.

F12 or Pause while it is open is its Esc: with changes not saved it
[asks first](../platform/setup.md#saving). Closing set-up goes back to the
terminal. F11 in terminal mode opens the [call window](telnet.md#dialing-f11)
instead, a smaller box over the terminal.

## The tabs

| Tab | |
|---|---|
| Main | the firmware, its version and board; the date and time; the hardware found |
| Display | the [display mode](../platform/displays.md#changing-the-display-mode), [Colors and Palette](colors.md), [Blank after](../platform/displays.md#screen-blanking), the [Status line](status-line.md): shown, hidden, or its debug lines |
| Clock & Sound | the [clock](clock.md) and the status line's clock; the [bell and the sound chip](sound.md) on a board with a DAC |
| Line | the [serial line](#the-line-tab): the port or the WiFi modem, its rate and flow control, and what the terminal does with it |
| Storage | in both modes: the CP/M machine's [drives, the disks on the card and the card](../platform/setup.md#the-storage-tab) (drive sets, Install the built-in disks, Format the card); the CP/M machine has no ROM rows |
| Machine | the [Mode, the Z80's speed and the terminal's settings](#the-machine-tab); in CP/M mode Reset the machine |
| Diagnostics | the USB log, the hardware found: the board, its chip and clock, the display mode, the serial line, the card, what is on the USB port, and in CP/M mode the machine's memory, sound and drives |
| Exit | save, leave, the defaults, restart the board (the last resort when the terminal is stuck; CP/M drives are written back first), Clear all saved settings, [update the firmware](../platform/firmware-update.md), and [Show the demo screen](#the-demo) |

Its settings are saved by **F10** in the record every firmware shares: the
TRS-80 finds the same display, clock and sound. A display mode with room
for 80 columns only, picked while the terminal is 132 wide, shows the first
80 while set-up is open; the terminal is then 80 wide, cleared as after the
host's DECCOLM. Saving a mode with room for 132 again brings the saved 132
columns back the same way.

What the host switched (DECBKM, DECANM, LNM, DECCOLM) stays in use when set-up
saves, until a reset; the power-on choices are the Machine tab's.

An upgrade from firmware before set-up keeps the values the old SET-UP page
and its panels saved: the line, the printer, the Telnet panel's host and
the WiFi network come over to the Line tab the first time.

## The Line tab

The serial line as [every firmware's Line tab](../platform/setup.md#the-line-tab)
has it: **Mode** (the serial port, or the WiFi modem on it), **Modem**,
**Baud rate**, **Data/parity/stop**, **Flow control** (see
[Connecting a host](host.md#flow-control); RTS/CTS only on boards with the
pins), the managed modem's [WiFi network](../platform/setup.md#the-wifi-network)
(the Frankless), and **Use**. A new Mode or Modem restarts the board when it
is saved; the rate, framing and flow control are in use as set-up closes.

![Set-up's Line tab in terminal mode, on the WiFi modem](../images/generated/terminal-setup-line.png)

**In terminal mode** the line has one use, the terminal's host: the screen
and keyboard as a terminal on the line. Under it are the host's rows, the
defaults the [call window](telnet.md#dialing-f11) opens with:

| Row | |
|---|---|
| Host to call | the WiFi modem only: the host F11's window starts with, `host` or `host:port` |
| Protocol | the WiFi modem only, boards with one: telnet or SSH ([SSH](telnet.md#ssh)) |
| SSH user, SSH password | under SSH: the login sent with the dial. The password shows as stars, but is kept in flash as plain text, as the WiFi password is |
| Telnet | what the terminal does with the host's bytes outside a call: off, auto or on ([Telnet](telnet.md#the-hosts-rows)) |
| Telnet terminal type | the name sent when a server asks; empty: the Terminal type in use |

Set-up never dials: these are saved by F10 like any row, and a call is
F11's.

**In CP/M mode** the line is the Z80's TTY2, used as:

| Use | |
|---|---|
| TTY2 serial port | the line is TTY2: AUX: in CP/M 3, RDR: and PUN: in CP/M 2.2, console 1 in MP/M |
| TTY2 printer | the WiFi modem only: LST: prints through Zimodem's `AT+PRINT` ([Printing](../cpm/printing.md)); with it come IPP sends, Job ends after, Printer and Last job |

![Set-up's Line tab in CP/M mode, the printer chosen](../images/generated/terminal-setup-line-cpm.png)

## The Machine tab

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
Mode restarts the board first): a new terminal type resets the terminal.

## The demo

**Show the demo screen**, the Exit tab's last row, shows the
[demo screen](../platform/displays.md) with its tune, at 80 and then 132
columns, until a key; then set-up is back as it was left. It does not keep
the terminal's screen (there is no memory for a copy), so the terminal comes
back cleared, as after a width change.

## Settings in flash

Set-up's settings live in two flash sectors used in turn, each save with a
sequence number and a checksum, so a save cut short by a power loss keeps
the previous settings. Flashing new firmware keeps them. A save holds up the
terminal for 30-50 ms (the flash erase); the picture stays.
