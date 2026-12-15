# Programming interfaces

For programs, and for systems ported to the Z80 CP/M machine:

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

The console is the terminal: its escape sequences and the keys it sends
are the terminal's [Programming interfaces](../../terminal/reference.md).
