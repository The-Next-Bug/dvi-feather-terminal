# Serial port and printer

<!-- Documents: src/trs80/trs80_uart.c (ports E8h-EBh), src/trs80/trs80.c's
     port F8h, apps/trs80/serial_glue.c, model4.c's Serial port setting. -->

The board has one [serial port](../platform/serial.md). The TRS-80 uses it
either as its RS-232 port or for its printer, as the **Serial port**
setting says ([Menu and settings](settings.md#settings)). The other one is
then not there: a program finds no RS-232 board, or a printer that is
always ready and prints nothing.

Sources: `src/trs80/trs80_uart.c` (the RS-232 port), `src/trs80/trs80.c`
(the printer's port), `apps/trs80/serial_glue.c` (the board's line behind
them), `src/printer/` (the print jobs, the CP/M machine's too).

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
- With the terminal's **Port** on *WiFi modem* (the Frankless), the line
  stays at the modem's 921600 baud whatever the program sets: the program
  talks to Zimodem (`ATDT host:port` and the rest, see
  [WiFi modem](../terminal/wifi-modem.md)). The TRS-80 does not set the
  module up itself: it uses it as the terminal last left it, its network
  saved in it.

## The printer

*Serial port: printer: IPP via Zimodem*. The printer's port, F8h, sends
what is printed to a print job through a Zimodem on the serial line, as
the CP/M machine's printer does: each job goes over IPP to a network
printer or a CUPS queue ([Printing](../cpm/printing.md) has how it works
and the modem).

- The printer's **Target**, **IPP sends** (text or raw) and **Job ends
  after** are the terminal's: set them in its SET-UP's
  [Printer panel](../cpm/printing.md#the-printer-panel) and save them
  there, then install the TRS-80. Its *Printer on TTY2* setting does not
  matter here.
- The line is the terminal's, at its rate: the modem must be set to it.
- The port says busy only while the job cannot take more yet; a job
  that cannot be opened, or is lost, prints nothing and the printer is
  ready again. The status line shows `printing` while a job goes, and
  `printer:` with what went wrong after one failed.
- BASIC's `LPRINT` and `LLIST`, and the systems' printer device (`*PR`),
  print through this port.

Both at once over one WiFi modem (a terminal connection and print jobs) is
not possible yet: a print job takes the modem's attention, which would end
a connection.
