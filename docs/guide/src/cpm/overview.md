# The Z80 CP/M machine

The board's main firmware (`dvi-terminal-<version>.zip`) is a small CP/M
computer: a Z80 emulated by the RP2350 (z80pack's CPU core, as in its
picosim for the Pico) with a VT100 terminal as its console, the USB keyboard
as its keyboard, disk images on a microSD card, and the serial port as its
second serial port.

[Set-up's](../terminal/setup.md#the-machine-tab) **Mode** (its Machine tab; **F12**) chooses what the board is:

- *CP/M machine*: the Z80, with the terminal as its console;
- *terminal* (the default): the [terminal mode](../terminal/index.md),
  the same terminal on its own, connected to a host over the serial port.

Saving a new Mode restarts the board. What both modes share, set-up,
the keyboard, the status line, the console's terminal types and colors, the
clock and the sound, is in this part too.

## Getting started

1. Wire an SD card (see [Boards](../start/boards.md)) and put in a card
   with a FAT file system (cards up to 32 GB usually come that way;
   otherwise the next step can [format it](../platform/drives.md#formatting-the-card)).
2. Press **F12** for set-up; on its Machine tab set Mode to
   *CP/M machine* and press **F10**. The board restarts into
   its [start screen](start.md).
3. Press **F12** for set-up, and Tab to its [Storage
   tab](../platform/setup.md#the-storage-tab); on **The card >**, Return
   on **Install the built-in disks** writes them onto the card. **F10**
   goes back to the start screen, which boots CP/M 2.2 from drive A.

[Setting up an SD card](new-card.md) goes through this step by step, with
pictures, and on to starting the other systems.

```
A>DIR
A: ASM      COM : BYE      COM : DDT      COM : DUMP     COM
...
A>HWINFO
```

## The machine

- **CPU**: a Z80, as fast as it goes (roughly 40-50 MHz of Z80 time on a
  Pico 2) or held to a [speed](#the-speed) you choose.
- **Memory**: bank 0 (64 KB) plus 48 KB banks for banked systems: two in
  SRAM on most boards, 15 on those with a PSRAM (the Frankless, the PSRAM
  Feathers). There bank 1, where CP/M 3 runs its programs, is in SRAM, as
  it is faster; the others are in the PSRAM, and the rest of that is a
  [RAM disk](drives.md#the-ram-disk).
- **Disks**: eight drives, A-H, each a disk image on the SD card (8" floppy,
  4 MB or 8 MB hard disk). See [Drives and disk images](drives.md).
- **Devices**: picosim's console, second serial port, disk controller,
  MMU, clock and timer, plus this firmware's own: the drive format port,
  file transfer to the SD card and USB sticks, hardware information, a
  millisecond tick, and an AY-3-8910 sound chip. See
  [Z80 I/O ports](reference/ports.md).

## The speed

[Set-up's](../terminal/setup.md#the-machine-tab) **Z80 speed** sets how fast the Z80 runs:

- **free running** (the default): in 10 ms slices between the keyboard,
  disk and screen work, at roughly 40-50 MHz of Z80 time on a Pico 2. The
  status line shows what it is just now.
- **2, 4, 6, 8, 10, 12 or 15 MHz**: at the speed of a real machine, for
  games and other programs that time themselves by counting instructions. The
  Z80 gets through that many clock cycles a second (the emulation counts
  each instruction's; there are no wait states), and the board's time left
  over goes to the rest of its work. Only the CPU slows down: the disks,
  the screen and the serial port stay as fast as they are.

Saving a new speed applies it at once, also to a running program. The
status line shows the speed while CP/M runs: at a set speed what the Z80
really got through, so less than the setting where it cannot keep up (long
disk transfers hold it up; time lost that way is not made up).

At a set speed the 60 Hz timer interrupt ([port 43h](reference/ports.md))
counts the Z80's cycles; the clock and the millisecond tick always show
real time.

## Keys

| Key | Action |
|---|---|
| **F11** | the reset button: reboots from drive A at once (keys typed ahead are dropped; with drive A empty the [start screen](start.md) comes back). It also resets the terminal, as RIS does, clears the screen and returns to the set-up width |
| **F12** | set-up; the CPU waits while it is open. The drives are on the [Storage tab](../platform/setup.md#the-storage-tab) and **Reset the machine** on the [Machine tab](../terminal/setup.md#the-machine-tab) |
| **Return** | sends CR alone, as CP/M expects, whatever the New line setting says |

`BYE.COM` and `RESET.COM` on `CPM22` use the hardware control port:
`BYE` stops the machine ([F11 starts it again](start.md#when-the-machine-stops)), `RESET` reboots it.

## Sources

Digital Research's own sources for CP/M 2.2 and CP/M 3, its tools and much
else are on [The Unofficial CP/M Web Site](http://www.cpm.z80.de/) (its
[source page](http://www.cpm.z80.de/source.html)). The firmware's build
makes the CP/M 2.2 and CP/M 3 disks from those sources, with BIOSes of
this project's own ([Building from source](../hacking/building.md#the-cpm-disks));
MP/M II is z80pack's, with this project's XIOS.
