# Set-up

The TRS-80's settings are in [set-up](../platform/setup.md), the same
screen every firmware on the board has: tabs across the top, the rows on
the left, help for the selected row on the right.

**F12** (or **Pause**) opens it over the machine's screen, as does **B** on
the start screen, also while a ROM is missing (the machine starts when it
closes). The machine stands still while it
is open, and goes on where it was after **Esc** (or **F12** again).

Sources: `apps/trs80/model4_bios.c` (the Machine tab and the line's uses),
`src/bios-ui/` (set-up and the board's tabs), `src/ui/shell.c` (what opens
it), `src/trs80/trs80_picture.c` (the picture's sizes).

Its keys, its tabs and saving are [set-up's](../platform/setup.md),
as in every firmware: the display, the clock, the sound and the serial line
are the board's, the same whichever firmware runs; the TRS-80's own
(Picture, Z80 speed, Tape sound, the line's use) are kept beside them. A new board, or one whose settings were cleared, opens
set-up before the machine starts, saying that nothing is saved yet: **Esc**
leaves it as it is, **F10** saves.

![Set-up's Display tab](../images/generated/trs80-setup-display.png)

| Tab | |
|---|---|
| Main | the firmware, its version and board; the date and time; the hardware found |
| Display | the [display mode](../platform/displays.md#changing-the-display-mode) (without a picture, just wait: the one before comes back), the colors, the palette, blank after, the status line: shown, hidden, or debug |
| Clock & Sound | the date and time, and the status line's clock. On a board with a DAC, the sound's rows: **Sound chip** is the level of the TRS-80's speaker and cassette output (and of the terminal's sound chip: the rows are the board's); the bell and the stereo layout do not matter to the TRS-80 |
| Line | the serial line, the WiFi modem and the printer, and the line's use: the [RS-232 port or the printer](serial.md#the-line-tab) |
| Storage | the drives, the ROM and sets of them, and the disks on the card ([Disks](disks.md)) |
| Machine | the Model 4's own, below |
| Diagnostics | the USB log, the hardware found |
| Exit | save, leave, the defaults, a restart, Clear all, the firmware update |

720x400 is not offered: it is too low for 80x24. Set by another firmware,
the TRS-80 uses 720x480 instead. The status line has the drives, 0 to 3
(`-` for one without a disk), each lit in reverse video while it is read or
written, `USB` with a stick in, the ROM, the text mode and the Z80's speed, and
the clock at the right; as debug, instead of the ROM and the clock, core 1's
longest line and the lines it was late for, and how much of core 0's stack was
used.

![Set-up's Machine tab](../images/generated/trs80-setup-machine.png)

| Machine | |
|---|---|
| Picture | stretched or as on its tube, below |
| Z80 speed | the program's choice of the Model 4's two (2.03 and 4.06 MHz), or always 2, 4, 8 or 12 MHz, or free running, as fast as it goes. The clock keeps its time, but programs that time with loops, games above all, run fast. **Free running, things may not work correctly**: the ROM counts loops to tell when to repeat a key, so one key press types several characters. 12 MHz is the fastest without that |
| Tape sound | **heard** (as it comes) or **silent**. Silent mutes the cassette port only while a program has the tape's motor on, as BASIC's `CSAVE` does to save. With the motor off, as games play through the port, it is always heard. Nothing is recorded either way |
| Keyboard page | the [Model 4's keyboard](keyboard.md#the-keyboard-page), to try which keys the machine sees. **F12** or **Pause** comes back to set-up as it was |
| Reset the machine | it starts again from drive 0 when set-up closes (**F11** does it without set-up) |
| Cold boot | the machine as from power-on, its ROM loaded again, when set-up closes |

## The picture's size

Every pixel of a character is as large as the next, so the sizes go in
steps. As on its tube, 80x24 is the machine's 640x240 with its lines doubled,
and twice as wide would be more than any mode has. Stretched, the cells
around the letters are narrower or wider than the machine's 8 pixels, so
that they fill more:

| Display | 80x24 | stretched | 64x16 | stretched |
|---|---|---|---|---|
| 1024x600 | 640x480 | 960x576 | 1024x576 | 1024x576 |
| 800x600 | 640x480 | 800x576 | 512x384 | 768x576 |
| 720x480, 720x576 | 640x480 | 720x480 | 512x384 | 640x384 |
| 640x480 | 640x480 | 640x480 | 512x384 | 640x384 |

At 640x480 and 720x480 the picture has all the lines, and the status line
shows only with set-up.
