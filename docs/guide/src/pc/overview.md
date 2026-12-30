# letni-pc, a PC

letni-pc turns a board with PSRAM (the Frankless, or the Feather RP2350
HSTX with PSRAM) into an AT-class PC: a 386 running SeaBIOS, with a VGA on
the DVI output, a USB keyboard and mouse, floppy and hard disks as image
files on the SD card, and on a board with a DAC (the Frankless) a PC speaker
and a Sound Blaster 16. It runs FreeDOS, MS-DOS 6.22 and, slowly, Windows
3.11.

It is a firmware of its own, in the release as
`dvi-letni-pc-<version>.zip` ([Flashing](../start/flashing.md)). It is early
work: see [what it does not have](#what-it-does-not-have).

- [Disks and the card](disks.md): A: to D:, new disks, the files on the card
- [Sound](sound.md): the sound cards and their settings in DOS and Windows
- [Test disks](test-disks.md): whether the machine works, with pictures of
  the right screens
- [Troubleshooting](troubleshooting.md)

## Getting started

1. Put a DOS on the SD card (FAT32): the firmware brings only a [small
   FreeDOS disk](test-disks.md#dostest-other-peoples-tests) with test programs,
   `FORMAT`, `SYS` and `EDIT`. FreeDOS 1.4's
   [LiteUSB](https://download.freedos.org/1.4/FD14-LiteUSB.zip) has more: copy
   the `FD14LITE.img` in it to the card as `/LETNIPC/FREEDOS.IMG`.
2. Flash `<target>/FIRMWARE.UF2`, or install it from another firmware's
   set-up ([Firmware updates](../platform/firmware-update.md)).
3. At the start press `B` for set-up: **Storage** tab, **The card**,
   **Install the built-in disks** puts the BIOS and the test disks on the
   card. **Again after each update**: the BIOS belongs to the firmware.
4. Esc leaves set-up, and the PC starts from the image.

The LiteUSB image boots into FreeDOS's installer. To get a DOS prompt, leave
the installer, or install FreeDOS onto a second, larger image on another PC
and use that as C:.

The name letni-pc has nothing to do with
[Lenti](https://en.wikipedia.org/wiki/Lenti),
the town in Zala County, Hungary. The machine was started in winter by
someone who doesn't speak a word of Polish
([letni](https://dictionary.cambridge.org/dictionary/polish-english/letni)).

## Set-up and resets

| Keys | |
|---|---|
| **Ctrl+Alt+F12** | [set-up](../platform/setup.md), at any time. The PC does not see the F12, stands still while set-up is open and goes on where it was |
| **Ctrl+Alt+Del** | the PC's own, as on any: DOS restarts |
| **F11**, **F12** | the PC's, as every other key |

![Set-up's Machine tab](../images/generated/letni-pc-machine.png)

The **Machine** tab is the PC's own:

| Row | |
|---|---|
| Boot from | `A:, then C:`, or `C: only` ([what it boots from](disks.md#what-it-boots-from)); from the next restart |
| Sound card | `Sound Blaster 16`, `AdLib` or `none` ([Sound](sound.md)); from the next restart |
| Mouse speed | from 1/8 to 2; at once |
| Reset the machine | as its reset button, when set-up closes |
| Cold boot | as from power-on, its ROMs loaded again |

The **Storage** tab has the [drives and the ROMs](disks.md). The other tabs
are the board's, as in [every firmware](../platform/setup.md#the-tabs).

## What it has

- **The CPU**: a 386 without an FPU (Tiny386's core), as fast as the board
  runs it ([Speed](#speed)).
- **Memory**: all of the PSRAM the ROMs and the VGA leave, in 64 KB steps: about 7.7 MB
  on an 8 MB chip.
- **The screen**: a VGA with its 256 KB of memory ([below](#the-screen)).
- **The keyboard**: the USB keyboard as a PC keyboard (scan code sets 1 and
  2), every key but Pause. DOS sets the layout.
- **The mouse**: a USB mouse as a PS/2 one with a wheel
  ([below](#the-mouse)).
- **Disks**: two floppy drives and two IDE hard disks ([Disks](disks.md)).
- **Sound**: the PC speaker, and a Sound Blaster 16 or an AdLib
  ([Sound](sound.md)).
- **The clock**: the board's, as the CMOS clock. DOS can set it; the change
  lasts until the machine is switched off.

## What it does not have

- An FPU, serial or parallel ports, a network card or a CD drive.
- CGA's own registers (ports 3D8h and 3D9h), as a VGA has none: a program
  that writes them directly gets no color change, and mode 05h has mode 04h's
  colors, not a CGA's cyan, red and white.

## The screen

What the VGA shows is drawn from its memory and registers, scaled by whole
steps into the [display mode](../platform/displays.md) in use:

- **Text**: 80x25, 80x28, 80x43, 80x50, 80x60 and 40 columns, in the VGA
  BIOS's fonts or those a program loads (up to 16 lines tall), with the
  colors, the palette, blink and the cursor. On a 640-pixel-wide output the
  characters are 8 pixels wide, not 9.
- **CGA**: 320x200 in 4 colors and 640x200 in 2.
- **EGA**: 320x200, 640x200 and 640x350 in 16 colors, with their pages and
  palettes.
- **VGA**: 640x480 in 2 and 16 colors, 320x200 in 256 (mode 13h), and what
  programs make of it through the registers, known as mode X (320x240,
  360x480 and others).
- Smooth scrolling and split screens, as games use them, in all of these.

On a 640x480 output the [status line](#status-line) covers the last lines of
a 640x480 picture; hide it to see them.

## The mouse

A USB mouse or trackball, plugged in at any time, is the PC's PS/2 mouse:
up to five buttons and the wheel, for a guest that asks for them. It works
while the machine has the keyboard, not in set-up. Moving it wakes a
blanked screen.

- **DOS** needs a mouse driver. FreeDOS's is CuteMouse, `CTMOUSE.EXE`
  (package `CTMOUSE` on its installation disk): run `CTMOUSE`, or put it in
  `AUTOEXEC.BAT`. It says `Installed at PS/2 port`.
- **Windows 3.1** has a driver of its own and needs none in DOS: in
  Windows Setup choose `Microsoft, or IBM PS/2` as the mouse. Its Control
  Panel sets the speed too, but its slowest is still fast for many USB mice.

If the pointer is too fast or too slow, set-up's **Machine** tab has the
**Mouse speed**, from 1/8 to 2 (1/2 unless you change it). It works at once;
F10 keeps it.

## Speed

The [status line](#status-line) shows millions of instructions a second:
2 to 4, depending on the program. The [CPU benchmark](test-disks.md#bench-the-cpu)
makes 3.3 in 16-bit code and 3.8 in 32-bit code. Programs that want a fast 386
are slow.

- **Protected mode with paging** costs more: the benchmark takes 12% longer
  with it, and Windows, which does much else besides, runs at about 1.6.
  `EMM386` and `JEMM386` turn paging on for all of DOS: leave them out of
  `CONFIG.SYS` (`FDCONFIG.SYS`) unless a program needs them.
- **While a disk is read or written** the PC waits for the SD card, so the
  figure falls, at times to a tenth: MS-DOS's ScanDisk shows it most.

## Status line

For example `A - C -  POST 00  1.90 MIPS  7936 KB`:

- The drives by their letters, `-` for one without a disk. A letter lights up
  in reverse video while that drive is read or written.
- **USB** while a USB stick is in, lit while it is read or written.
- **POST**: the BIOS's last power-on self-test code (port 80h).
- **MIPS**: millions of instructions a second, `(HLT)` while the CPU waits
  for an interrupt.
- The guest's memory.
- At the right, the [clock](../terminal/clock.md), once its time is known.

Set-up's **Display** tab, **Status line**, has `debug`: instead of the memory
and the clock, `core 1 50%  late 0  stack 2192/4096`:

- **core 1**: the time the picture's slowest line took, of what a line has.
  The sound made between the lines is not in it.
- **late**: lines that were not ready in time: the one above is shown in their
  place. It should stay 0.
- **stack**: how much of core 0's stack has been used.

With `hidden` there is no status line. The picture
then has the whole screen.

## Sources

`apps/letni-pc/` (the program), `src/pc/` (the machine), `lib/tiny386/` (its
CPU and chips, from [Tiny386](https://github.com/hchunhui/tiny386)),
`lib/seabios/` (its BIOS, [SeaBIOS](https://www.seabios.org/)), `src/gfx/`
(its picture), `src/sound/` (its FM chip and speaker). More:
[Source map](../hacking/source-map.md).
