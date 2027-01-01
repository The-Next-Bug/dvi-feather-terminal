# Serial port and printer

<!-- Documents: src/trs80/trs80_uart.c (ports E8h-EBh), src/trs80/trs80.c's
     port F8h, apps/trs80/serial_glue.c, model4_bios.c (the line's uses on
     set-up's Line tab), src/system/wifimodem.c. -->

The board has one [serial port](../platform/serial.md). The TRS-80 uses it
as its RS-232 port, for its printer, or for both over a WiFi modem, as the
**Use** on set-up's Line tab says. The one not chosen is not there: a program
finds no RS-232 board, or a printer that is always ready and prints nothing.

Sources: `src/trs80/trs80_uart.c` (the RS-232 port), `src/trs80/trs80.c`
(the printer's port), `apps/trs80/serial_glue.c` (the board's line behind
them), `apps/trs80/model4_bios.c` (the uses), `src/bios-ui/w_line.c` (the
Line tab), `src/printer/` (the print jobs, the CP/M machine's too, and `lineshare.c`,
the modem shared),
`src/system/wifimodem.c` (the WiFi modem, the terminal's too).

## The Line tab

The line is on [set-up](settings.md#set-up)'s **Line** tab (**F12**,
then **Tab** to it), the same tab every firmware has: its rows are
[set-up's](../platform/setup.md#the-line-tab). The TRS-80's uses are:

![The Line tab with the RS-232 use](../images/generated/trs80-serial.png)

| Use | |
|---|---|
| RS-232 (ports E8h-EBh) | the Model 4's RS-232 board, below; the default, and the only one on a plain serial port |
| printer (port F8h) | the printer, below, through a Zimodem on the line: only in the **WiFi modem** mode |
| RS-232 and printer | both, [taking turns](#both-on-one-modem) on the modem: only in the **WiFi modem** mode |

The line's own rows (its mode, the modem's kind, its rate, framing and flow
control, the WiFi network, and the printer's IPP sends, Job ends after and
Printer) are the board's: every firmware on it has the same ones, and
saving them in one changes them for all. The use is the TRS-80's own.
**F10** saves; a new Mode or Modem restarts the board, the rest is in use
when set-up closes.

## The RS-232 port

*Use: RS-232 (ports E8h-EBh)*, the default. This is the Model 4's
RS-232 board: its UART at ports E8h-EBh, with its interrupts, for the
systems' communications drivers, terminal programs and file transfers. The
tests run both systems' drivers and terminal programs over it; not tried on
hardware with those yet.

The built-in disks load their driver as they start, as the device `*CL`:

| | LS-DOS | LDOS |
|---|---|---|
| The `AUTO` command on the disk | `HD/DCT SET *CL COM/DVR` | `HD/DCT SET *CL RS232T/DVR` |
| Terminal program | `COMM *CL` | `SET *KI KI/DVR` once, then `LCOMM *CL` |
| Another rate and framing | `SETCOM (BAUD=9600,WORD=8,PARITY=OFF)` | `SET *CL RS232T/DVR (BAUD=9600,WORD=8,PARITY=OFF)` |

- Both drivers start at 300 baud, 7 bits, even parity, their own default, and
  the board's port follows. Set the line's rate as
  above, after each start, before you use it. (With the managed WiFi modem the
  board's port stays at the modem's rate, but the bytes still come at this one.)
- `HD/DCT` before it loads the [hard disks' driver](disks.md#hard-disks), if there
  is one, and goes on with the rest.
- `AUTO` alone takes the command off the disk (the driver uses a little memory);
  `AUTO` with a command puts another there. Holding **Return** at the start
  skips it once.
- On a board without a clock LDOS may skip it too when you answer its `Time ?`
  very quickly: type `SET *CL RS232T/DVR`, or press **F11**.
- Disks installed before this need **Install the built-in disks** again, which
  replaces them.

- The line starts at the Line tab's rate, framing and flow control. Once a
  program sets a rate (50 to 19,200 baud) and framing, the board's port
  follows it; the reset button puts the Line tab's back.
- Bytes come and go at the rate the program set, never faster, so its
  timing holds. A byte the program has not read yet waits in the board's
  buffer, whose flow control (RTS/CTS or XON/XOFF, if chosen) holds the
  other side off: nothing is lost to an overrun, as on the real board.
- The modem lines read as connected (CTS, DSR, carrier).
- With the board's managed WiFi modem on the line (the Frankless), the line
  stays at the modem's rate (921600 baud unless changed) whatever the program sets: the program talks to
  Zimodem (`ATDT host:port` and the rest, see
  [WiFi modem](../terminal/wifi-modem.md)), with its echo and result codes
  on, as for CP/M programs.

## The WiFi modem

On a board with the modem, the TRS-80 starts it as the terminal does: at
power-on, with the Line tab's Mode on the WiFi modem and the modem managed,
it resets the module, finds it, sets it up and gives it the network, while
the logo and the start screen show (the status line says how far it is; the
line is the modem's until then). The Line tab's **WiFi network** page has
the network (name, password, DHCP or a static address), its reset, its
defaults and its firmware's update, which writes `ZIMODEM.ZMI` from the SD
card or a USB stick into the module: [The WiFi
network](../platform/setup.md#the-wifi-network). The network is the
board's: **F10** saves it for every firmware; left unsaved, the module joins
the saved one again.

## The printer

*Use: printer (port F8h)*. The printer's port, F8h, sends
what is printed to a print job through a Zimodem on the serial line, as
the CP/M machine's printer does: each job goes over IPP to a network
printer or a CUPS queue ([Printing](../cpm/printing.md) has how it works
and the modem).

- The printer's **Printer** (its target), **IPP sends** (text or raw) and
  **Job ends after** are under the Use, with the last job (the terminal has
  the same settings). The terminal's TTY2 printer does not matter here.
- The line runs at the Line tab's rate: a bare Zimodem on it must be set to
  it. With the managed modem it is the modem's.
- The port says busy only while the job cannot take more yet; a job
  that cannot be opened, or is lost, prints nothing and the printer is
  ready again. The status line shows `printing` while a job goes, and
  `printer:` with what went wrong after one failed.
- The TRS-80 ends a line with a CR alone, as its printers took it. Sent as
  text, each goes out as CR LF; raw data goes as the program sent it, so
  plain text sent raw may print its lines over each other.
- BASIC's `LPRINT` and `LLIST`, and the systems' printer device (`*PR`),
  print through this port.

## Both on one modem

*Use: RS-232 and printer*. The modem is the RS-232 port's until something is
printed. A job then borrows it, and an open connection (a BBS, say) waits
and goes on afterwards.

- Before the job the line must be silent for a moment: with a connection open
  it takes about four seconds until the first byte goes to the printer. The job
  is over once nothing came for **Job ends after**, so a short time there
  (5 s) gives the connection back sooner. The status line says `printing, line
  waits`.
- What the other end sends meanwhile is kept by it and the modem, and what the
  TRS-80 sends waits: nothing is lost, but a file transfer may give up
  waiting. Do not print during one.
- The other end gets the `+++` that calls the modem, as with any Hayes modem.
- If the connection ends during the job, the program gets `NO CARRIER` after it.
- If you left a connection with `+++` yourself (`ATO` would go back to it), a
  job ends it.
- This needs the board's managed modem, whose carrier line says that a connection
  is open. With a bare Zimodem on the line a job ends the connection.
- The line keeps the Line tab's rate, whatever a program sets.

Not tried on a board yet: the tests run it against a modem made after
Zimodem's source.
