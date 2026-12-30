# The serial port

Every board has a 3.3 V UART, the board's serial port, on the pins its
header names (see [Boards](../start/boards.md)), with RTS and CTS for
hardware flow control on most. What goes over it is the firmware's:

- in terminal mode, the [host](../terminal/host.md) the terminal is
  connected to;
- in CP/M mode, the Z80's [second serial port](../cpm/reference/ports.md#second-serial-port-02h-03h)
  (TTY2) and its [printer](../cpm/printing.md);
- in the TRS-80, its RS-232 port or its printer, as the line's use on
  set-up's Line tab says ([Serial port and printer](../trs80/serial.md));
- in the Macintosh, its modem port or, through the WiFi modem, its printer port ([Networking](../mac/network.md));
- on a board wired for one, the [WiFi modem](wifi-modem.md), which then
  has the port to itself.

Sources: `src/platform/serial.c` (the UART, its buffers and flow control),
the board's header (`BOARD_UART_*`).

## Wiring

Use a 3.3 V USB-serial adapter (not RS-232 levels):

- the board's **TX** to the adapter's **RX**,
- the board's **RX** to the adapter's **TX**,
- **GND** to **GND**,
- for RTS/CTS flow control also the board's **RTS** to the adapter's
  **CTS** and the board's **CTS** to the adapter's **RTS**.

Which pins those are depends on the board: see [Boards](../start/boards.md).
The line settings (rate, framing, flow control) are on set-up's
[Line tab](setup.md#the-line-tab): see
[Connecting a host](../terminal/host.md#line-settings).

## Flow control wires

RTS is the board's output: it is asserted while the board can take more.
CTS is its input: the board sends only while it is asserted. With RTS/CTS
flow control chosen, both must be wired: an unconnected CTS floats, and if
it reads as "hold" the board never sends its keys or replies. Without the
wires use XON/XOFF, which needs none, or no flow control.

The Adalogger Feathers have no RTS/CTS: the FeatherWing's real-time clock
takes those pins (I2C), so their set-up does not offer it.
