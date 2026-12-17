# Displays

Every firmware drives the DVI/HDMI output in the same modes, chosen by its
Display setting: SET-UP's [Video panel](../terminal/setup.md#the-video-panel)
in the Z80 CP/M machine, the Display tab of the [TRS-80's set-up](../trs80/settings.md#set-up).
The text layouts below are the Z80 CP/M machine's console; a machine with a
picture of its own, as the TRS-80, fits it into the same modes
([Graphics for machines](#graphics-for-machines)).

Sources: `src/video/` (the output, the modes, core 1's scanlines),
`src/render/` (text into pixels), `src/gfx/` (a machine's picture).

## The modes

| Display | Timing | Pixel clock | Text |
|---|---|---|---|
| **1024x600** (the default) | 60 Hz, reduced blanking (CVT-RB, 1184 x 619) | 44 MHz | 80 columns of Terminus 12x24 (960 pixels wide, centered); 132 columns of misc-fixed 6x12 in 7-pixel cells, each glyph row on two scanlines (924 pixels, centered) |
| **800x600** | 60 Hz (VESA's, with a 44-pixel front porch) | 40 MHz | 80 columns of Terminus 10x20 across the full width; 132 columns of 6x12 in 6-pixel cells (792 pixels, centered) |
| **720x576** | 50 Hz (CEA-861, 576p) | 27 MHz | 80 columns of Terminus 8x16 in 9-pixel cells, 23-line rows |
| **720x480** | 59.94 Hz (CEA-861, 480p) | 27 MHz | the same in 19-line rows |
| **720x400** | 70 Hz (VGA text) | 28.3 MHz | the same in 16-line rows |
| **640x480** | 60 Hz (VGA) | 25.2 MHz | 80 columns of Terminus 8x16, 19-line rows |

Every mode has 24 text rows and the status line; at 1024x600 and 800x600
a row is 24 scanlines. 1024x600 is the native size of the common 7" HDMI panels, so every pixel
is shown as it is, unscaled; desktop monitors take it as well. 800x600
suits monitors that do not take 1024x600.

**1024x600 can disturb 2.4 GHz WiFi.** Its signal is known to interfere
with 2.4 GHz WiFi near the board and the cable, and there is little the
firmware can do about it. The [WiFi modem](wifi-modem.md)'s modules are
2.4 GHz ones: on a board with a modem, or near other 2.4 GHz WiFi, choose
800x600.

The four smaller ones are what PCs sent, and what video capture devices
take: many of those refuse 1024x600, or show it only sometimes, as it is
no standard video format. 720x480 is the one to try first. They have room
for 80 columns only: the Video panel's Columns shows `80` with the mode's name, and
a host that asks for 132 gets the screen cleared, as always, but 80
columns. The startup logo does not fit and is left out.

![The demo screen at 1024x600, 80 columns](../images/generated/demo-1024-80.png)

![The demo screen at 1024x600, 132 columns](../images/generated/demo-1024-132.png)

![The demo screen at 800x600, 80 columns](../images/generated/demo-800-80.png)

![The demo screen at 720x480](../images/generated/demo-720x480.png)

## Changing the display mode

**Display** in SET-UP's [Video panel](../terminal/setup.md#the-video-panel)
picks the mode. Return changes to it at once, without a restart, and asks whether to keep it:

![The prompt after changing the display mode](../images/generated/display-prompt.png)

- Any key keeps the new mode (the key goes nowhere else) and goes back to
  SET-UP's own page, whose [F10 or S saves it](../terminal/setup.md#saving).
  Leaving SET-UP without saving changes back.
- Without a key within 20 seconds (say the monitor shows nothing in the new
  mode), the old mode is back, and SET-UP as it was.
- The picture goes away once more for a moment, about 3 seconds in: the signal
  starts a second time, for capture devices and monitors that missed the
  first.
- Nothing is saved before the key, so switching the board off and on during
  the wait also comes back to the old mode.
- What is on the screen stays, and in CP/M mode the program goes on
  afterwards. At 132 columns a mode with room for 80 shows the first 80 while
  it is tried; saving it clears the screen, as any change of the width does.

In the new set-up (the TRS-80's **B**, and keyview's), the Display tab's
**Display mode** row works the same way, as soon as Left or Right picks a
mode: while it asks, Left and Right go on to the next mode (the 20 seconds
start again, and no key still brings back the mode from before the first
step); stepping back to that mode asks nothing; Return or another key keeps
the one shown, and **F10** saves it.

A release build starts in 1024x600 until a mode is saved (800x600, the
safer one with WiFi, is to become the default); a build made
with `-DDVI_MODE=800x600` starts in 800x600 (see
[Building from source](../hacking/building.md)).

## Graphics for machines

A machine is not limited to the text screen: the video core composes its
picture line by line from the machine's own video memory, as the real
hardware's video circuits did, scaled into the output mode, with the
platform's text rows (the status line, the menu) over it where the
machine asks. The composers (`src/gfx`) do:

- **character cells**: a character per cell through the machine's own
  character generator, alone (the TRS-80's 64x16 and 80x24, with its block
  graphics, inverse video and double width) or with an attribute (a PC's
  text modes: colors, blink, a cursor), in 8- or 9-pixel cells;
- **packed pixels**, 1, 2, 4 or 8 bits each, with memory in banks taken by
  line: CGA's 320x200 in 4 colors and 640x200 in 2, the Tandy's and PCjr's
  16-color modes, VGA's 320x200 in 256 colors; a start address and a split
  screen, as a CRT controller has;
- **lines** drawn into a picture of the mode's own size.

The [TRS-80](../trs80/overview.md) is the first machine to use them; the
packed pixels are there for machines still to come. Each pixel is the same
size as the next, so a picture is scaled by whole steps; the
[TRS-80's picture sizes](../trs80/settings.md#the-pictures-size) show how
that works out in each mode. `gfxtest`
([Building from source](../hacking/building.md#gfxtest)) shows every one of
them in every mode.

## Screen blanking

**Blank after** in SET-UP's [Video panel](../terminal/setup.md#the-video-panel) (never, 1, 5, 10, 30 or 60 minutes) turns the
screen off after that long without a key. The DVI signal stops and the
outputs are left undriven, as if the cable were pulled, so the monitor goes
into power saving and turns its backlight off. Output from the host or the
Z80 does not wake it; it carries on unseen. The next key wakes it and is
not sent anywhere.

On waking the monitor has to find the signal again, which takes it a few
seconds. Three seconds after waking the signal stops for half a second
once more: a monitor that woke without locking to it gets a fresh start
(one that had locked locks again).

## The startup logo

At power-on the logo shows for 10 seconds, tinted with the Colors setting,
with the build on the status line. A key or the first byte from the host
ends it early. It is not shown in the modes smaller than 800x600.

## Test pattern

`hstx_test.uf2` (built with the firmware, not in the release ZIP) shows a
test pattern instead of the terminal: a border on the outermost pixels,
the 64 basic colors, a 1-pixel checkerboard with a moving line, and level
ramps; the serial port prints the clocks and the frame rate every second.
It starts in the build's default mode. A key sent to the serial port
(115200 baud, 8N1) restarts it in another, to see what a monitor or a
capture device takes: 1 800x600, 2 1024x600, 3 640x480 (60 Hz),
4 720x400 (70 Hz), 5 720x480 (59.94 Hz), 6 720x576 (50 Hz). [gfxtest](../hacking/building.md#gfxtest)
changes between them from the keyboard.
