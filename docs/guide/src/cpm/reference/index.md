# Programming interfaces

For programs, and for systems ported to the Z80 CP/M machine, and for a
host in [terminal mode](../../terminal/index.md).

The console, in both modes:

- [VT100 escape sequences](../../terminal/vt100.md): the control
  characters and escape sequences of the VT100 terminal type, with xterm's
  colors and alternate screen;
- [VT52 and ADM-3A](../../terminal/vt52-adm3a.md): the other two terminal
  types;
- [Keys sent](../../terminal/keys.md): what each key sends, by terminal type
  and mode;
- [Character set](../../terminal/charset.md): the glyphs, the character
  sets and UTF-8.

The Z80 machine:

- [Memory maps](memory-map.md): the Z80's address space, its banks, page
  zero, and CP/M 2.2's and CP/M 3's layouts;
- [Z80 I/O ports](ports.md): every device of the machine, picosim's and
  this firmware's own, with examples;
- [File transfer device (port 0Ah)](xfer.md): reading and writing files on
  the SD card and USB sticks;
- [Hardware information (port 0Ch)](hwinfo.md): what the machine runs on;
- [Writing a BIOS](bios.md): booting, disks, memory and devices for a
  CP/M BIOS of your own;
- [File formats](file-formats.md): disk images, drive sets and the sound
  chip's tunes.

