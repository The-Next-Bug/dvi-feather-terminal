# Terminal mode

With [set-up's](setup.md#the-machine-tab) **Mode** set to *terminal* (the default), the board is a
serial terminal: the Z80 CP/M machine's console on its own, connected to
a host over the [serial port](../platform/serial.md) instead of to the
Z80. What the host sends is shown, and keys typed on the USB keyboard go
to the host.

Everything the console does in CP/M mode it does here: the
[terminal types](terminal-types.md), [colors](colors.md), the
[escape sequences](vt100.md) and the [keys sent](keys.md). What is
terminal mode's own:

- [Connecting a host](host.md): the line settings, flow control, `TERM`,
  and trying it from a PC;
- [Telnet and SSH](telnet.md): dialing a host through the
  [WiFi modem](wifi-modem.md) with F11.

[SET-UP](setup.md), the [keyboard](keyboard.md), the
[status line](status-line.md), the [clock](clock.md) and the
[bell](sound.md) are the same in both modes.
