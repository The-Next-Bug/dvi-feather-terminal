# letni-pc, a PC

letni-pc turns a board with PSRAM (the Frankless, or the Feather RP2350
HSTX with PSRAM) into an AT-class PC: a 386 running SeaBIOS, with a VGA
(text and graphics) on the DVI output, a USB keyboard as its keyboard,
and a hard disk image on the SD card as C:. It boots FreeDOS.

It is a firmware of its own, in the release as
`dvi-letni-pc-<version>.zip` ([Flashing](../start/flashing.md)). It is early
work: what is missing is listed [below](#what-it-has).

## Getting started

1. Put a DOS on the SD card (FAT32): the ZIP has none. FreeDOS 1.4's
   [LiteUSB](https://download.freedos.org/1.4/FD14-LiteUSB.zip) does: copy
   the `FD14LITE.img` in it to the card as `/LETNIPC/FREEDOS.IMG`.
2. Flash `<target>/FIRMWARE.UF2`, or install it from another firmware's
   set-up ([Firmware updates](../platform/firmware-update.md)).
3. At the start press `B` for set-up: **Storage** tab, **The card**,
   **Install the built-in disks** puts the BIOS on the card. Again after
   each update.
4. Esc leaves set-up, and the PC starts from the image.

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
  second: about 1.9 in DOS. Protected mode with paging costs more:
  Windows for Workgroups 3.11 runs at about 1, and `JEMM386` slows DOS.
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
  white, as on a real VGA. The 16-color modes
  of EGA (320x200, 640x200, 640x350) and VGA (640x480) are drawn too, with
  their pages and palettes. On a 640x480 output the [status
  line](#status-line) covers the last lines of a 640x480 picture. So are its
  256-color modes: 13h (320x200), and what programs make of it through the
  registers, known as mode X (320x240, 360x480 and others). Split screens
  and smooth panning are not there yet.
- **The keyboard**: the USB keyboard as a PC keyboard (scan code sets 1 and
  2), but Pause.
- **The mouse**: a USB mouse as a PS/2 one with a wheel ([below](#the-mouse)).
- **C: and D:**: IDE hard disks, any images of whole 512-byte sectors, 1 MB
  to 4 GB (FAT32's limit for a file on the card).
- **A: and B:**: floppy drives, for images of 360 KB, 720 KB, 1.2 MB and
  1.44 MB, changed while the PC runs ([below](#disks)).
- **The clock**: the board's, as the CMOS clock. DOS can set it; the change
  lasts until the machine is switched off.

- **Sound**, on a board with a DAC (the Frankless): the PC speaker, and a
  Sound Blaster 16 with an AdLib's FM ([below](#sound)).

Not yet: an FPU, serial and parallel ports.

## Disks

Set-up's Storage tab puts an image in each drive. The drives and how to
change, make, rename and protect images are as [on every
machine](../platform/drives.md); this is what is the PC's own.

- **Floppies** are told by the image's size: exactly 360, 720, 1,200 or
  1,440 KB. Either drive takes any of them. To change a floppy while a
  program waits for it, press Ctrl+Alt+F12, pick the image in the Storage
  tab and leave set-up; DOS notices.
- **Hard disks** belong to the machine: another image in C: or D: restarts
  it.
- **What it boots from**: A: if there is a disk in it, then C:. Set-up's
  **Machine** tab, **Boot from**, can leave A: out (`C: only`). A floppy with
  no system on it says `Not a system disk`: take it out in set-up and press
  a key.
- **A new disk**: the Storage tab makes blank images, floppies of the four
  sizes and hard disks from 20 MB to 2 GB. A new floppy is formatted, ready
  for files. A new hard disk is not, as a real one: put it in D:, run
  `FDISK` in DOS to partition it, restart the PC, then `FORMAT D:`. Only the
  start of a hard disk is written when it is made, so that it does not take
  minutes: the rest holds what the card had there before.

DOS up to 6.22 wants partitions of 2 GB at most; versions before 4, 32 MB.
Programs that copy-protect a floppy by its format do not work: an image has
only the sectors' data.

## Sound

The board needs its I2S DAC (**Clock & Sound** in set-up has it and the
volumes; the **Sound chip** level is the PC's). Of the PC's boards only the
Frankless has one. The others run the same programs, unheard.

- **The PC speaker** always works, also for programs that play samples on it.
- **The sound card** is picked on set-up's **Machine** tab, **Sound card**,
  from the PC's next restart (**Reset the machine** there, or
  Ctrl+Alt+Del). FM plays with either card, as a Sound Blaster has the
  AdLib's chip too; samples only with the Sound Blaster:

| Sound card | What programs find |
|---|---|
| `Sound Blaster 16` | At 220h, IRQ 5, DMA 1 (8 bits) and 5 (16 bits): samples up to 48 kHz, mono and stereo; its mixer; FM as the AdLib's; its MIDI port (MPU-401) at 330h, with nothing connected |
| `AdLib` | FM music at 388h (an OPL2: nine voices, or six and drums) |
| `none` | The speaker only |

DOS programs that ask want those numbers, or read them from a line in
`AUTOEXEC.BAT` (`FDAUTO.BAT` in FreeDOS):

```
SET BLASTER=A220 I5 D1 H5 P330 T6
```

No driver is needed in DOS. Windows 3.1 has one for the older Sound Blasters,
with FM (`Creative Labs Sound Blaster 1.5`: port 220, interrupt 5).

Creative's own drivers for the Sound Blaster 16 and AWE work too: the basic set,
`SBBASIC.EXE`, from [Phil's Computer
Lab](https://www.philscomputerlab.com/creative-labs-drivers.html). Its
`DIAGNOSE` finds everything at the numbers above, which it offers itself
(MIDI port 330H, IRQ 5, DMA channels 1 and 5).

Not there: recording (programs get silence), compressed (ADPCM) samples,
General MIDI (what is sent to the MIDI port is dropped, so pick AdLib or
Sound Blaster for a game's music), the 16's OPL3 (stereo FM; programs find
an OPL2).

The FM is made by core 1, between the lines of the picture.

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

## The card

The machine's files are in `/LETNIPC` on the card:

| File | What |
|---|---|
| `BIOS.BIN` | The BIOS: SeaBIOS, 128 KB (in the firmware) |
| `VGABIOS.BIN` | The VGA BIOS: SeaBIOS's (in the firmware) |
| `FREEDOS.IMG` | The disk C: starts with |
| `BENCH.IMG` | A CPU benchmark (in the firmware): pick it as C: in set-up's Storage tab |
| `VIDTEST.IMG` | Video tests (in the firmware): pick it as C: the same way |
| `DOSTEST.IMG` | Other people's video tests and our AdLib one, on a small FreeDOS disk (in the firmware): the same way |

Those in the firmware are put on the card by set-up: **Storage** tab, **The
card**, **Install the built-in disks**. **Do it again after each firmware
update**: the BIOS belongs to the firmware, and an update does not change
the card. It writes the ROM files only if they are not this firmware's, and
asks before it replaces any; the machine then boots cold. The Storage tab
says under each ROM's row whether it is `SeaBIOS, this firmware's` or
`unknown`: another version's, or your own. To keep a BIOS of your own, give
it another name and pick it there.

The release's ZIP has only the firmware, with the files in it: a full FreeDOS
is a download ([Getting started](#getting-started)).

`scripts/pc-card.sh` makes all of them in `build/letni-pc-card/LETNIPC`: it builds
SeaBIOS from `lib/seabios` with `src/pc/seabios/letni-pc.config` and a
patch that keeps it to the 386's instructions, and
takes FreeDOS 1.4's LiteUSB image out of `assets/pc/FD14-LiteUSB.zip`,
FreeDOS's release as published (checked against its SHA-256), and builds
the benchmark from `test/pcbench`, the video tests from
`test/pcvideo` and the DOS tests' disk from `test/dostests`. Copy the `LETNIPC` folder to the card's
root.

What `VIDTEST.IMG`, `BENCH.IMG` and `DOSTEST.IMG` show, with pictures of the
right screens: [the test disks](test-disks.md).

The LiteUSB image boots into FreeDOS's installer. To get a DOS prompt,
leave the installer, or install FreeDOS onto a second, larger image on a
PC and use that as C:.

Set-up's Storage tab gives the drives other images and picks other ROM files.
Its Machine tab has the [mouse's speed](#the-mouse), what the PC [boots
from](#disks), and resets the machine
or boots it cold.

**Ctrl+Alt+F12** opens set-up while the PC runs. The PC does not see the
F12, stands still while set-up is open and goes on where it was.
**Ctrl+Alt+Del** is the PC's own, as on any: DOS restarts.

## Status line

For example `POST 00  1.90 MIPS  7936 KB  core 1 50%  late 0  stack 2192/4096`:

- **POST**: the BIOS's last power-on self-test code (port 80h).
- **MIPS**: millions of instructions a second, `(HLT)` while the CPU waits
  for an interrupt.
- The guest's memory, core 1's longest line, the lines it was late for,
  and how much of core 0's stack has been used.

Set-up's **Display** tab can hide it: **Status line**, `hidden`. The picture
then has the whole screen, which at 640x480 shows the last lines of a
640x480 picture.
