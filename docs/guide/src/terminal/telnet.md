# Telnet and SSH

The terminal can speak telnet itself to a host reached over the network
through a WiFi modem on its serial line, such as a
[Zimodem](https://github.com/bozimmerman/Zimodem) on an ESP8266. The modem
then only carries bytes (a raw TCP connection), and the terminal tells the
server what the modem cannot know: its real width (80 or 132 columns, and
again whenever it changes, so full-screen programs redraw for the new
width) and its terminal type.

With the WiFi modem's XH-C3F (an ESP32-C3), whose Zimodem has an SSH
client, the same panel dials [SSH](#ssh) instead.

Telnet and SSH are for terminal mode. In CP/M mode the serial line belongs to the
Z80 (its second serial port and the printer), and **F11** is the
machine's reset key.

*Sources: `src/term/telnet.c` (the protocol), `src/ui/telnetpanel.c` (the
panel), `apps/terminal/telnet_glue.c` (the dial, the hang-up, the panel's
glue), `src/term/dialwatch.c` (the dial's result).*

## Dialing: F11

**F11** in terminal mode opens SET-UP's Telnet panel at its Host row (F11
sends nothing to the host in terminal mode):

![The Telnet panel](../images/generated/telnetpanel.png)

Type the host, a name or an address, with `:port` if it is not 23, and
press **Return**. The terminal leaves SET-UP, which asks whether to
[save](setup.md#saving) what you changed (**N** dials all the same, and
forgets the host afterwards), and sends `ATD"host:port"` to the modem, which
has to be at its AT prompt. The modem's answer (`CONNECT`, `NO ANSWER`, ...)
shows on the screen as usual. Until the call is up the terminal reads
that answer too: `NO ANSWER`, `NO CARRIER`, `BUSY`, `NO DIALTONE` or
`ERROR` ends the call (the panel's Call row says none again). With the
WiFi modem a call whose DCD has not come up within 75 s ends as well.
Once `CONNECT` has come, the host's text is never taken for an answer.
Without the `T` modifier Zimodem makes a raw
TCP connection, so its own telnet handling stays out of the way.

For that call, telnet is on, whatever the Telnet setting says.

**F11** during the call opens the panel at its Call row: **Return** hangs
up. The terminal waits until the line has been quiet for 1.5 s, sends
`+++`, waits another 1.5 s and sends `ATH` (Zimodem's escape needs its
guard time on both sides: keys typed meanwhile are dropped). The status
line shows `hangup` until it is done.

With the WiFi modem (the Port setting, on boards wired for it) the
terminal hangs up with the modem's DTR line instead: DTR goes inactive
until the modem drops the call (its DCD line goes inactive), which takes
a fraction of a second. If the call is still up after 2 s, the `+++` and
`ATH` above follow. The modem's DCD also shows when the far end closes the
connection: the call is over at once, and the telnet negotiation with it.

## The Telnet panel

**N** in SET-UP (terminal mode) opens the panel at its first row.

{{#include ../generated/settings-telnet.md}}

- **Protocol** (boards with the WiFi modem): **telnet** dials `ATD"host"`,
  **SSH** dials `ATDS"user:password@host"` ([SSH](#ssh)). Under SSH the
  Telnet row is skipped, and User and Password are offered.
- **Telnet**: what the terminal does with the host's bytes outside a call
  dialed with F11.
  - **off**: they reach the screen as they come.
  - **auto**: telnet from the first telnet command the host sends (a
    telnet server always starts by negotiating), until RIS. Before that an
    `FFh` byte and the one after it are shown as they are, so a plain
    serial host is not affected unless it sends `FFh` followed by `FBh` to
    `FEh` or `FAh`.
  - **on**: every `FFh` from the host starts a telnet command.
- **Terminal type** (a call keeps the one it was dialed with): the name sent when the server asks (it becomes `TERM`
  there). Empty: the [Terminal type](terminal-types.md) in use, `VT100`,
  `VT52` or `ADM3A`. Type another (no spaces), for example `vt102`, which
  tells full-screen programs they may insert and delete lines. Under SSH
  it is the pty's type, in lower case (`vt100`), as terminfo names them.
- **Host**: the host to dial.
- **User**, **Password** (SSH): the login sent with the dial. The password
  shows as stars, but it is kept in the settings' flash as plain text, as
  the WiFi password is.
- **Call**: the call dialed with F11, if one is up.

Return on Telnet or Terminal type takes the choices back to SET-UP, whose
F10 or S saves them (opened with F11, Return leaves SET-UP, which asks). Esc
goes back without them.

## SSH

With **Protocol** set to SSH, Return on Host sends
`AT&S"41=type"` (the pty's terminal type, from the Terminal type row),
`AT&S"43=COLSx24"` (its size: 80 or 132 columns) and
`ATDS"user:password@host"` to the modem: `S` asks for a secure
connection, and with a user Zimodem's SSH client logs in on port 22
(`host:port` for another). The terminal itself only passes the bytes: the
encryption is the modem's, and telnet is off for the call (an SSH channel
is not telnet: its `FFh` bytes are data). The status line shows `ssh`,
lit while the modem's carrier is up; hanging up is as for telnet.

Only the XH-C3F's Zimodem has SSH. The start-up asks the module which it
is (`ATI13`); with the ESP-12F known to be fitted the dial is refused
with `SSH needs the XH-C3F`. Zimodem's parsing limits the login: no `@`,
`:`, `"` or `,` in the user, no `@`, `"` or `,` in the password, no `"`
in the host; the panel says so instead of dialing.

The server is asked for a terminal of that type and the screen's size,
so `TERM` there is `vt100` (or the type typed in) and `stty size` says
`24 80` (or `24 132`). The size goes only with the dial: after switching
columns during a call, tell the server with `stty cols 132` (or 80).
Older Zimodem builds asked for a terminal called `vanilla` at 80x24
(before 4.0.3-20261201021915), or ignore the size (`ERROR` to
`AT&S"43"`); update the module from the release's ZIMODEM.ZMI.

## What the terminal negotiates

It sends nothing until the server negotiates, then:

| Option | Terminal's answer |
|---|---|
| NAWS (window size) | `WILL`, then the width and 24 rows; the size again whenever the width changes |
| TTYPE (terminal type) | `WILL`, then the Terminal type's name when asked |
| SGA (suppress go-ahead) | accepted both ways |
| ECHO (the server echoes) | accepted |
| anything else | refused |

An `FFh` the terminal sends (it never does from the keyboard) goes out
doubled, as telnet wants; Return goes out as a bare CR. The negotiation is
forgotten on RIS (`ESC c`), when the Telnet setting changes, or when a call
dialed with F11 is hung up. A server that ends the call by itself leaves
the terminal in telnet until one of those: the window size updates it
then sends would reach the modem's AT prompt (which answers `ERROR`).
With the WiFi modem's DCD line the end of the connection counts as a
hang-up.

Local echo (set-up's Machine tab) is off while a connection is open, as the far end
echoes what it gets: during a call dialed with F11, once a server has
negotiated telnet, and with the WiFi modem whenever its DCD line says a
connection is up (a call dialed by hand too). The status line's `echo`
shows only while it is in effect.

## The status line

`telnet` on the [status line](status-line.md) while telnet is on or auto,
lit once the server has negotiated; `ssh` in an SSH call, lit while the
modem's carrier is up; `hangup` while a hang-up is under way.

## Zimodem notes

- Dial with the terminal's F11 rather than `ATDT`: `ATDT` makes Zimodem
  do telnet itself, and it refuses the window size, so the server sees
  80x24.
- With Port on the WiFi modem the terminal sets the line up itself
  (921600 baud, RTS/CTS on both sides); the notes on flow control and
  speed below are for a modem on a plain serial line.
- Use the same flow control on both sides: the Frankless build of Zimodem
  defaults to RTS/CTS, as SET-UP's Flow control should be. `X` in a dial
  command (`ATDTX`) switches Zimodem to XON/XOFF for that call.
- Throughput through an ESP8266 Zimodem is limited by the modem. Wired
  the earlier way (its CTS on GPIO5) it sends one byte per pass of its
  main loop; on GPIO13/GPIO15, the ESP's own RTS/CTS pins, the Frankless
  build fills the UART instead ([the Zimodem build](../platform/wifi-modem.md#the-zimodem-build)).
  The flow control field on the status line shows which side holds the
  other off, and the debug serial status line the bytes per second.
- Faster than 115200: Zimodem's `ATB230400` (up to `ATB921600`) switches
  the modem right after its OK; then set the same Baud rate in SET-UP and,
  once both talk, `AT&W` on the modem. Only with RTS/CTS on both sides.
