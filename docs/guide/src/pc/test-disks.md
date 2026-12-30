# letni-pc's test disks

Three disk images show whether letni-pc works, and how fast. Use them after
a firmware update, or when a program looks wrong and you want to know
whether the machine is at fault.

| Image | What | On the card |
|---|---|---|
| `VIDTEST.IMG` | Our own video tests, a known screen for each thing the VGA does | from the firmware |
| `BENCH.IMG` | A benchmark of the CPU | from the firmware |
| `DOSTEST.IMG` | Other people's video tests and our AdLib one, on a FreeDOS disk | from the firmware |

They are put on the card by set-up: **Storage** tab,
**The card**, **Install the built-in disks**. Do it again after a firmware
update, or you run the old tests. Then pick the image as C: in the
**Storage** tab.

## VIDTEST: the screen

![VIDTEST's menu](../images/generated/vidtest-menu.png)

`1` to `8` picks a group, `A` runs them all, `R` shows the results so far.
Each screen says what it is on its first line. Then:

| Key | |
|---|---|
| `Y` | it looks right |
| `N` | it does not |
| Backspace | the screen before |
| Esc | enough: to the results |

The results list the screens you answered `N` to. All of them should look
right. The screens here were drawn by the firmware's own code on an
800x600 output. On a 640-pixel-wide output the characters of text modes are
8 pixels wide, not 9.

A mode's number, as `13h`, is the one DOS programs give the BIOS to set it.

### 1: Video memory

Writes and reads all of the VGA's memory, in a second or so, and judges by
itself: `256 KB good of a VGA's 256 KB` and `PASS`.

### 2: Pages

Fills the eight pages of the text mode 03h with their numbers, shows each
for a moment, and checks that none changed another: `PASS`, among blue 7s.

### 3: Character sets

Modes 00h, 01h, 02h, 03h and 07h: the 256 characters, 32 a row. The first
one, the 33rd and the last are blank.

![The characters in mode 03h](../images/generated/vidtest-characters.png)

### 4: Character attributes

The same modes. Each line looks as it says: the lines called blinking
blink, the others stay. Only the monochrome mode, 07h, has the underlined
ones.

![The attributes in mode 07h](../images/generated/vidtest-attributes.png)

### 5: Text colors

Modes 01h and 03h: each cell shows its attribute, the background's digit
first, then the text's. Rows 0 to 7 have the eight dark backgrounds. Rows 8
to F have the same ones again and their text blinks. Where text and
background are the same color the text cannot be seen: 00, 11, 22 and so on
to 77, and 80, 91, A2 and so on to F7.

![The text colors in mode 03h](../images/generated/vidtest-text-colors.png)

### 6: Graphics grids

Modes 04h, 05h, 06h, 0Dh, 0Eh, 0Fh, 10h, 11h, 12h and 13h: a box around
the picture, all four sides there, with evenly spaced dotted lines in it.
A line that is missing, doubled or bent is a fault. The modes 640 pixels
wide have finer dots, which can look like solid lines.

![The grid in mode 04h](../images/generated/vidtest-grid.png)

### 7: Color palettes

First CGA's six color sets, in modes 04h and 05h. Each screen names its
colors from left to right, after black.

![A CGA palette in mode 04h](../images/generated/vidtest-cga.png)

Then the 16 colors as bars, in modes 0Dh, 0Eh, 10h and 12h: black, blue,
green, cyan, red, magenta, brown, light gray, then dark gray and the bright
ones to white.

![The 16 colors in mode 12h](../images/generated/vidtest-16-colors.png)

Mode 13h has two screens. The first, `colors`, is the BIOS's own palette of
256, 16 a row:

- row 1: the 16 colors above;
- row 2: grays, from black to white;
- rows 3 to 5: the bright hues, then paler ones;
- the rest: paler still, then the same hues darker and darker;
- the last eight, at the bottom right: black. That is no fault: a VGA's
  palette leaves colors 248 to 255 black.

![The 256 colors of mode 13h](../images/generated/vidtest-256-colors.png)

The second, `even ramps`, loads a palette of its own: four bands, red,
green, blue and gray, each going evenly from black at the left to full
brightness at the right. Blocks of mixed colors there mean that the
palette was not loaded. Fine steps are normal: the output has 32 levels of
red and of blue and 64 of green, which also gives some grays a faint tint.

![The ramps in mode 13h](../images/generated/vidtest-ramps.png)

### 8: Color purity

The whole text screen in red, green, blue, then white, with one line of
text at the top and one at the bottom: one even color, without spots or
stripes. This tests the display and its cable as much as the machine.

### What it does not test

Mode X and other modes a program makes through the VGA's registers, split
screens and smooth panning (which letni-pc does not have yet), and anything
a CGA does through its own ports.

## BENCH: the CPU

It runs the same work twice, as 16-bit real-mode code (as DOS programs are)
and as 32-bit protected-mode code (as DOS extenders' games), and shows each
one's time in BIOS ticks (18.2 a second) and a checksum. **The checksum must
be `9D6783E3` each time**: another one means that the CPU calculated
something wrong. The status line's MIPS while it runs is the CPU's speed on
real work.

Then it times the memory: 256 KB filled 128 times, copied 128 times, and read
a million times here and there. That is far more than the 16 KB of the RP2350's
cache, so it shows what the PSRAM costs. Its checksum must be `16F16AA0`.
Last, it does the 32-bit work again with paging on, as Windows and EMM386
have it; that checksum is `9D6783E3` too.
All these times are in hexadecimal.

## DOSTEST: other people's tests

It boots to a DOS prompt with
[VGATEST](https://github.com/barotto/VGATEST) by Marco Bortolin (GPL-3.0 or
later; its source is on the disk): type `VGATEST0`, then the letters and
mode numbers it lists. In Split & Pan the arrows, Page Up, Page Down,
`+` and `-` move the picture and its split. It starts split in the middle,
with the top of the picture shown twice. As on a VGA, Left and Right move it
by up to 7 pixels and then start over, and Up and Down only within a
character's lines. Scrolling is the screen that should move smoothly.

It also has Jim Leonard's
[CGA Compatibility Tester](http://www.oldskool.org/pc/cgacomp) (MIT
license): type `CGA_COMP`. It is made for a real CGA. What it does through a
CGA's own ports (3D8h, 3D9h) or CRTC timing does not work on a VGA, and so
not here.

And one of ours, for the ear: `FMTEST` plays a test piece on the AdLib's FM
chip, 24 seconds long. Set-up's **Sound card** has to be `AdLib` or
`Sound Blaster 16`. It names what it plays:

- five voices, each a scale and a chord: a plain sine, a bright one, a bell,
  an organ, and slow strings that waver a little;
- the drums, four strokes each: bass drum, snare drum, tom-tom, cymbal,
  hi-hat.

**Esc** ends it. It works on any PC with an AdLib or Sound Blaster, so a real
one can be compared.

It has FreeDOS's `FORMAT`, `SYS` and `EDIT` too, enough to edit a file or to
make a floppy that starts the PC: put a disk in A:, then `FORMAT A:` and
`SYS A:`. There is little room on DOSTEST itself, and installing the built-in
disks again replaces it: keep your files on another image.

How the images are made, and how the build runs them by itself:
[Tests and lint](../hacking/tests.md#the-pcs-video-tests).
