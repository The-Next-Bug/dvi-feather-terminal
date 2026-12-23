# letni-pc (in development)

letni-pc turns a board with PSRAM (the Frankless, or the Feather RP2350
HSTX with PSRAM) into an AT-class PC: a 386 running SeaBIOS, with a VGA
(text and CGA graphics so far) on the DVI output, a USB keyboard as its keyboard,
and a hard disk image on the SD card as C:. It boots FreeDOS.

It is early work (bd adn): the first build to try on a board. It is not
in a release yet.

The name has nothing to do with [Lenti](https://en.wikipedia.org/wiki/Lenti),
the town in Zala County, Hungary. The machine was started in winter by
someone who doesn't speak a word of Polish
([letni](https://dictionary.cambridge.org/dictionary/polish-english/letni)).

Sources: `apps/letni-pc/` (the program), `src/pc/` (the machine),
`lib/tiny386/` (its CPU and chips, from
[Tiny386](https://github.com/hchunhui/tiny386)), `lib/seabios/` (its BIOS,
[SeaBIOS](https://www.seabios.org/)).

## What it has

- **The CPU**: a 386 without an FPU (Tiny386's core), as fast as the board
  runs it. The status line shows the speed in millions of instructions a
  second.
- **Memory**: all of the PSRAM the ROMs leave, in 64 KB steps (about 7.7 MB
  on an 8 MB chip).
- **The screen**: an emulated VGA. Text modes (80x25, 80x28, 80x43,
  80x50, 80x60, 40 columns) are drawn as a VGA draws them, from its memory, in
  the VGA BIOS's fonts or the ones a program loads (up to 16 lines tall),
  with the colors, the palette, blink and the cursor. On a 640-pixel-wide
  output the characters are 8 pixels wide, not 9. CGA's
  graphics modes work too (320x200 in 4 colors, 640x200 in 2), as a VGA
  shows them: 640x400 on the output, their palettes set through the BIOS
  (`INT 10h`) or the VGA's registers. A VGA has no CGA registers (ports
  3D8h and 3D9h), so a program that writes them directly gets no color
  change, and mode 05h has mode 04h's colors, not a CGA's cyan, red and
  white, as on a real VGA. Split screens and smooth panning are not there
  yet. EGA's and VGA's own graphics modes are not
  there yet: the screen is black in them.
- **The keyboard**: the USB keyboard as a PC keyboard (scan code sets 1 and
  2), but Pause.
- **C:**: an IDE hard disk, any image of whole 512-byte sectors, 1 MB to
  4 GB (FAT32's limit for a file on the card).
- **The clock**: the board's, as the CMOS clock. DOS can set it; the change
  lasts until the machine is switched off.

Not yet: floppies, a mouse, sound, an FPU, EGA and VGA graphics, serial and parallel
ports, more than one disk, a way to make a new disk image in set-up.

## The card

The machine's files are in `/LETNIPC` on the card:

| File | What |
|---|---|
| `BIOS.BIN` | The BIOS: SeaBIOS, 128 KB (in the firmware) |
| `VGABIOS.BIN` | The VGA BIOS: SeaBIOS's (in the firmware) |
| `FREEDOS.IMG` | The disk C: starts with |
| `BENCH.IMG` | A CPU benchmark (in the firmware): pick it as C: in set-up's Storage tab |
| `VIDTEST.IMG` | Video tests (in the firmware): pick it as C: the same way |
| `DOSTEST.IMG` | Other people's video tests, on a FreeDOS disk: the same way |

Those in the firmware are put on the card by set-up: **Storage** tab, **The
card**, **Install the built-in disks**. **Do it again after each firmware
update**: the BIOS belongs to the firmware, and an update does not change
the card. It writes the ROM files only if they are not this firmware's, and
asks before it replaces any; the machine then boots cold. The Storage tab
says under each ROM's row whether it is `SeaBIOS, this firmware's` or
`unknown`: another version's, or your own. To keep a BIOS of your own, give
it another name and pick it there.

`scripts/pc-card.sh` makes all of them in `build/letni-pc-card/LETNIPC`: it builds
SeaBIOS from `lib/seabios` with `src/pc/seabios/letni-pc.config` and a
patch that keeps it to the 386's instructions, and
takes FreeDOS 1.4's LiteUSB image out of `assets/pc/FD14-LiteUSB.zip`,
FreeDOS's release as published (checked against its SHA-256), and builds
the benchmark from `test/pcbench`, the video tests from
`test/pcvideo` and the DOS tests' disk from `test/dostests`. Copy the `LETNIPC` folder to the card's
root.

`BENCH.IMG` runs the same work twice, as 16-bit real-mode code (as DOS
programs are) and as 32-bit protected-mode code (as DOS extenders'
games), and shows each one's time in BIOS ticks (18.2 a second) and a
checksum, which must be `9D6783E3` both times. The status line's MIPS
while it runs is the CPU's speed on real work.

`VIDTEST.IMG` shows what the emulated VGA does, a screen at a time. Its
menu has eight groups: the video memory, the text pages, the character
sets, attributes and colors of the text modes, a grid in each graphics
mode, the color palettes, and whole screens of one color. `1` to `8` picks
one, `A` runs them all. Each screen says what it is: `Y` if it looks
right, `N` if not, Backspace for the one before, Esc for enough. The
summary at the end lists the wrong ones. Two results are expected for now:

- The video memory is **SHORT**, 188 KB of a VGA's 256 KB, first bad
  address `ABC00h`: the board has no more SRAM for it.
- The grids of modes 0Dh, 0Eh, 10h, 11h, 12h and 13h and the palettes of
  0Dh, 0Eh, 10h, 12h and 13h are black, until EGA's and VGA's graphics are
  there. The keys work all the same.

`DOSTEST.IMG` boots to a DOS prompt with
[VGATEST](https://github.com/barotto/VGATEST) by Marco Bortolin (GPL-3.0 or
later; its source is on the disk): type `VGATEST0`, then the letters and
mode numbers it lists. Expected for now: its Split & Pan and Scrolling
screens do not move smoothly or split, the text modes of 200 and 350 lines
have 400, and the EGA and VGA modes are black.

It also has Jim Leonard's
[CGA Compatibility Tester](http://www.oldskool.org/pc/cgacomp) (CC BY-SA
3.0): type `CGA_COMP`. It is made for a real CGA. What it does through a
CGA's own ports (3D8h, 3D9h) or CRTC timing does not work on a VGA, and so
not here.

The LiteUSB image boots into FreeDOS's installer. To get a DOS prompt,
leave the installer, or install FreeDOS onto a second, larger image on a
PC and use that as C:.

Set-up's Storage tab gives C: another image and picks other ROM files.
Its Machine tab resets the machine or boots it cold. Hold
Ctrl+Alt+Del for 2 seconds to open set-up. The PC sees the keys too, as it
does a short press: DOS restarts once set-up closes.

## Status line

For example `POST 00  1.90 MIPS  7936 KB  core 1 50%  late 0  stack 2192/4096`:

- **POST**: the BIOS's last power-on self-test code (port 80h).
- **MIPS**: millions of instructions a second, `(HLT)` while the CPU waits
  for an interrupt.
- The guest's memory, core 1's longest line, the lines it was late for,
  and how much of core 0's stack has been used.
