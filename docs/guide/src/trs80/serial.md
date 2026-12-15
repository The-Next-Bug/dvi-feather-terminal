# Serial port and printer

<!-- Documents: src/trs80/trs80_uart.c (ports E8h-EBh), src/trs80/trs80.c's
     port F8h, apps/trs80/serial_glue.c, model4_serial.c (P's panel), main.c's
     N panel over src/system/wifimodem.c. -->

The board has one [serial port](../platform/serial.md). The TRS-80 uses it
either as its RS-232 port or for its printer, as its **Serial port**
setting says. The other one is then not there: a program finds no RS-232
board, or a printer that is always ready and prints nothing.

Sources: `src/trs80/trs80_uart.c` (the RS-232 port), `src/trs80/trs80.c`
(the printer's port), `apps/trs80/serial_glue.c` (the board's line behind
them), `apps/trs80/model4_serial.c` (the panel), `src/printer/` (the print
jobs, the CP/M machine's too), `src/system/wifimodem.c` (the WiFi modem,
the terminal's too).

## The panel

**P** in the [menu](settings.md) opens it:

![The serial port and printer panel](../images/generated/trs80-serial.png)

| Row | |
|---|---|
| Serial port | the RS-232 port (ports E8-EB) or the printer (IPP via Zimodem) |
| Port | on a board with the WiFi modem: the serial line or the modem; a new Port is used from the board's start, so saving one restarts the board |
| Baud rate, Data/parity/stop, Flow control | where the line starts; fixed at the modem's with the Port on the WiFi modem |
| IPP sends, Job ends after, Printer target | the printer's, as [the CP/M machine's](../cpm/printing.md#the-printer-panel) |

Return keeps them, in use at once; **F10** or **S** in the menu saves them,
and leaving the menu with them not saved asks, as for the settings. All but
the Serial port are the platform's: the terminal has the same ones in its
SET-UP, and saving them in either firmware changes them for both.

## The RS-232 port

*Serial port: RS-232 (ports E8-EB)*, the default. This is the Model 4's
RS-232 board: its UART at ports E8h-EBh, with its interrupts, for the
systems' communications drivers (LS-DOS's `COM/DVR`), terminal programs
and file transfers. Not tried on hardware with those yet: the tests drive
the ports with programs of their own.

- The line starts at the terminal's settings (its rate, framing and flow
  control, from its [SET-UP](../terminal/host.md#line-settings)). Once a
  program sets a rate (50 to 19,200 baud) and framing, the board's port
  follows it; the reset button puts the terminal's back.
- Bytes come and go at the rate the program set, never faster, so its
  timing holds. A byte the program has not read yet waits in the board's
  buffer, whose flow control (RTS/CTS or XON/XOFF, if chosen) holds the
  other side off: nothing is lost to an overrun, as on the real board.
- The modem lines read as connected (CTS, DSR, carrier).
- With the **Port** on *WiFi modem* (the Frankless), the line stays at the
  modem's 921600 baud whatever the program sets: the program talks to
  Zimodem (`ATDT host:port` and the rest, see
  [WiFi modem](../terminal/wifi-modem.md)), with its echo and result codes
  on, as for CP/M programs.

## The WiFi modem

On a board with the modem, the TRS-80 starts it as the terminal does: at
power-on, with the Port on the modem, it resets the module, finds it, sets
it up and gives it the network, while the logo and the start screen show
(the status line says how far it is; the line is the modem's until then).
**N** in the menu opens the same Modem panel as the terminal's SET-UP: the
network (name, password, DHCP or a static address), **Reset modem**,
**Defaults**, and **Update firmware**, which writes `ZIMODEM.ZMI` from the
SD card or a USB stick into the module ([Updating the module's
firmware](../terminal/wifi-modem.md#updating-the-modules-firmware)). The
network is the platform's too: **F10** or **S** in the menu saves it for
both firmwares; left unsaved, the module joins the saved one again.

## The printer

*Serial port: printer: IPP via Zimodem*. The printer's port, F8h, sends
what is printed to a print job through a Zimodem on the serial line, as
the CP/M machine's printer does: each job goes over IPP to a network
printer or a CUPS queue ([Printing](../cpm/printing.md) has how it works
and the modem).

- The printer's **Printer target**, **IPP sends** (text or raw) and **Job
  ends after** are on the panel (and the terminal's Printer panel: the
  same settings). The terminal's *Printer on TTY2* does not matter here.
- The line runs at the panel's rate: a Zimodem on it must be set to it.
  With the Port on the WiFi modem it is the modem's.
- The port says busy only while the job cannot take more yet; a job
  that cannot be opened, or is lost, prints nothing and the printer is
  ready again. The status line shows `printing` while a job goes, and
  `printer:` with what went wrong after one failed.
- BASIC's `LPRINT` and `LLIST`, and the systems' printer device (`*PR`),
  print through this port.

Both at once over one WiFi modem (a terminal connection and print jobs) is
not possible yet: a print job takes the modem's attention, which would end
a connection.
