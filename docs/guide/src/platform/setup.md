# Set-up

Set-up is one screen for the board's settings, the same in every firmware:
tabs across the top, the rows on the left, help for the selected row on the
right, as a PC's BIOS set-up has it.

- the **Z80 CP/M machine** (and terminal mode): **F12**, all of its
  settings ([what the terminal has on it](../terminal/setup.md)); its
  **F11** in terminal mode opens a call window drawn the same way.
- the **TRS-80**: **F12** ([what it has on it](../trs80/settings.md)), or
  **B** on the start screen, whatever is missing.
- **letni-pc**: **Ctrl+Alt+F12**, as its F12 is the PC's ([what it has on
  it](../pc/overview.md#set-up-and-resets)), or **B** on the start screen.
- the **Macintosh LC**: **Ctrl+Alt+F12** too ([what it has on
  it](../mac/overview.md#set-up-and-resets)), or **B** on the start screen.

![Set-up's Display tab](../images/generated/trs80-setup-display.png)

Sources: `src/bios-ui/` (the frame `bios.c`, the platform's tabs `w_*.c`,
`bios_store.c`), `src/settings/settings_store.c` (the record),
`src/system/bios_board.c` (what the rows do on the board), `src/ui/w_storage.c`
(the Storage tab), `src/bios-ui/w_line.c` (the Line tab), each firmware's own tab (`apps/terminal/terminal_bios.c`,
`apps/trs80/model4_bios.c`, `apps/letni-pc/letnipc.c`, `apps/mac/maclc.c`).

## Keys

| Key | |
|---|---|
| **Tab**, **Shift+Tab** | the next or previous tab |
| Up, Down | the row |
| Left, Right, Space | change it; most rows show the change at once |
| typing, Backspace | a text row (a name, an address) |
| **Return** | an action, or a sub-page (`>`) |
| **F1** | the selected row's whole help, until a key |
| **F9** | every setting back to its default (not saved until **F10**) |
| **F10** | save and leave |
| **Esc** | back from a sub-page; on a tab, leave, asking first if something changed |

## The tabs

A tab with nothing on it for the firmware or the board is left out. A row
that only shows something (a firmware's version, a board's name, how the
card is formatted) whose text is too long for its place beside the row's
name has it on the lines under the name, indented, whole.

| Tab | |
|---|---|
| Main | the firmware, its version and board; the date and time; a summary of the hardware found |
| Display | the [display mode](displays.md#changing-the-display-mode), the colors and palette, [blank after](displays.md#screen-blanking), the status line: shown, hidden, or one of the firmware's debug lines |
| Clock & Sound | the date and time, set at once (the clock chip too, where the board has one), and the status line's clock: 24 h, 12 h or off, the seconds, the date. On a board with a DAC, the bell's level, the sound chip's, whether the DAC is fitted, and the sound chip's stereo layout; a new bell level beeps, a new sound chip level or stereo layout plays a short chime on the chip |
| Line | the serial line, the WiFi modem and the printer (see [below](#the-line-tab)) |
| Storage | a machine's drives, its ROMs and sets of them, the disks on the card and the card itself ([drives and disks](drives.md), [ROMs](roms.md)); see [below](#the-storage-tab) |
| Machine | the firmware's own settings |
| Diagnostics | the USB log (`USBLOG.TXT` on the SD card; see [Troubleshooting](troubleshooting.md#the-usb-log)), the hardware found |
| Exit | save and leave, leave without saving, the defaults, restart the board, **Clear all saved settings**, [update the firmware](firmware-update.md); a firmware's own actions (the terminal's demo screen) |

## The Line tab

The serial line as one chain: what is on the port, how the line runs, and
what the machine does with it. The terminal has it
([its uses](../terminal/setup.md#the-line-tab): the terminal's host, or in
CP/M mode TTY2's serial port and printer), the TRS-80 ([its
uses](../trs80/serial.md#the-line-tab): its RS-232 port or its printer), the
Macintosh ([its uses](../mac/network.md): its modem port or its printer port), and
keyview (the set-up test bed, with two demo uses).

| Row | |
|---|---|
| Mode | **serial port**: a plain serial port, bytes in and out; **WiFi modem**: a [Zimodem](wifi-modem.md) on the line, which also dials out (telnet, SSH) and prints. Saving a new one restarts the board |
| Modem | the WiFi modem's mode only: **bare**, a Zimodem wired to the serial port's pins only, set up on the modem itself; or **managed**, the board's own, which the firmware starts and updates (the frankless; choosing the WiFi modem's mode there picks it). On a board without one it is fixed at bare, saying `no managed modem`. Saving a new one restarts the board |
| Modem rate | the managed modem only: its line's baud rate, 921600 or [faster](../terminal/wifi-modem.md#faster-than-921600). Saving a new one restarts the board |
| Baud rate, Data/parity/stop, Flow control | the line. Under the managed modem they are fixed at the Modem rate, 8N1 RTS/CTS, and say so. RTS/CTS is offered only where the board has the pins (not on the Adalogger Feathers, whose clock takes them) |
| WiFi network | the managed modem only: a sub-page with its network, its state and its work (below) |
| Use | what the machine puts on the line, from its own list: only the uses the mode gives (printing and dialing out need the WiFi modem). Under it, what the machine sees |
| IPP sends, Job ends after, Printer | the WiFi modem's mode, for a use that prints: see [Printing](../cpm/printing.md#the-printers-rows) |
| Last job | the printer's last job, once there was one |

The line's settings are the board's, the same for every firmware; the use
is each machine's own.

### The WiFi network

Return on **WiFi network** opens the managed modem's sub-page (the
frankless; the [WiFi modem](../terminal/wifi-modem.md)'s network and jobs,
the TRS-80's too). The firmware keeps the network for the module and
gives it to it at each start; the actions below act at once, by the network
as edited, saved or not: **F10** keeps it, and leaving without saving gives
the module the saved one again. keyview does not start the modem: there the
sub-page shows it not started, and its actions say so.

| Row | |
|---|---|
| Network, Password | the WiFi network's name and passphrase (shown as stars). An empty name: the module keeps the one it has |
| Addressing | **DHCP**, the network gives the modem its address; or **static**: then IP address, Subnet mask, Gateway and DNS server (kept under DHCP too, shown only under static) |
| Join the network | gives the module the network above now. A static one is checked first: the mask, the address on its subnet, the gateway beside it, a DNS server |
| Reset the modem | resets the module and sets it up again; the line is the modem's meanwhile |
| Modem defaults | the module's factory settings, then ours and the network above (asked first) |
| Update its firmware | looks for `ZIMODEM.ZMI` at the root of the SD card, then a USB stick, checks all of it (for the module fitted), says what it is and asks, then writes it, with a progress bar; the module starts again and its version is compared with the file's. Do not power off meanwhile. A module without Zimodem: [wait for `no answer`](../terminal/wifi-modem.md#updating-the-modules-firmware) first, about 80 seconds |
| Modem, Joined, Its address, Firmware, Module | the module's state, as it changes: what it is doing, the network it is on and its address (static or DHCP), Zimodem's version, the module fitted |
| Problem | its start-up's last problem, when there is one |

## The Storage tab

A machine's [drives and disks](drives.md) and its [ROMs](roms.md), on rows.
Every firmware with drives or ROMs changes them only here.

| Row | |
|---|---|
| Set | the [drive sets](drives.md#drive-sets) on the card: Left and Right pick one, Return puts it in. Once the drives are changed it says `modified`, and Return saves them over it, after **Y** |
| Drive A, B, ... | each drive's disk: Left and Right pick one of the images on the card it takes, or `none`. A `*` marks a pick not in yet |
| ROM | a machine with ROMs only: each slot's file (see [ROMs](roms.md)) |
| Save as new set | type a name (up to 8 letters and digits), Return; it asks before replacing a set of that name |
| Remove the set | the set shown off the card, after **Y**; its disks stay |
| Disks on the card > | **Disk** (Left and Right pick one; the drive it is in is shown), its format, **Rename to** (type the new name, Return), **Delete it** (after **Y**; a drive it is in is left empty), **Write protection** (the TRS-80's DMK images only), **Blank disk's format** and **New blank disk** (type a name, Return) |
| ROMs from a USB stick > | a machine with ROMs only: ROM files copied from a stick to the card |
| The card > | **SD card** (what was found), **Install the built-in disks** (**replaces** those on the card already, and what was saved on them is lost: it asks first; see [The card](drives.md#the-card)), **Format the card** (after **Y**: everything on it goes; see [Formatting the card](drives.md#formatting-the-card)), **Look at the card again** (after a card was put in or changed) |

**Return** on a Set, Drive or ROM row, or **F10**, puts every pick in.
Leaving with **Esc** asks first, and **N** puts the picks back as they were.
What is done on the card is done at once and stays, saved or not: disks
made, renamed, deleted or write-protected, the built-in disks installed, the
card formatted, sets saved or removed.

A system finds a changed floppy the next time it looks, as with a real one.
The machine starts again when set-up closes after what it cannot have
changed under it: built-in disks replaced, the card formatted, the card looked at again (on the
TRS-80 only with a disk in a fixed drive), a fixed drive's disk changed on a
machine with one. New ROMs boot it cold.

## Saving

**F10** (or the Exit tab's first row) writes the settings to flash and
leaves. Leaving with **Esc** asks first when something changed: **Y** saves,
**N** puts everything back as it was when set-up opened, the display mode
too.

The settings are kept in one record that every firmware on the board shares:
the display, the clock, the sound and the diagnostics are the board's, the
same whichever firmware runs; each firmware's own (its Machine tab) is kept
beside them. Flashing another firmware or a new version keeps them. Two
flash sectors are used in turn, each save with a checksum, so a save cut
short by a power loss keeps the previous settings.

On a board with nothing saved every firmware opens set-up first, saying `No
settings saved yet`: **Esc** leaves the defaults as they are, **F10** saves
them. Settings saved by v0.20.3 and earlier, which kept them elsewhere, are
not carried over: a board updated from such a release starts from the
defaults, set-up first, as a new one does.

**Clear all saved settings** (on the Exit tab, asked twice) erases every
firmware's settings and restarts the board, which then starts as a new
one. Files on the SD card (the drives, the ROMs) stay.
