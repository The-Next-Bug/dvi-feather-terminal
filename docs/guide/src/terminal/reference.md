# Programming interfaces

What a host, or a program on the Z80 CP/M machine, can send the terminal,
and what its keys send back:

- [VT100 escape sequences](vt100.md): the control characters and escape
  sequences of the VT100 terminal type, with xterm's colors and alternate
  screen;
- [VT52 and ADM-3A](vt52-adm3a.md): the other two terminal types;
- [Keys sent](keys.md): what each key sends, by terminal type and mode;
- [Character set](charset.md): the glyphs, the character sets and UTF-8.

The Z80 CP/M machine's own devices (its I/O ports, file transfer, hardware
information) are in its [Programming interfaces](../cpm/reference/index.md).
