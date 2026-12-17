# Menu and set-up

The TRS-80's settings are in **set-up**, the same screen every firmware on
the board is moving to: tabs across the top, the rows on the left, help for
the selected row on the right. The menu still has what has not moved there
yet: the serial port and printer, the WiFi modem, the keyboard page and the
disks' and ROMs' own panels.

**F12** (or **Pause**) opens the menu over the machine's screen. The
machine stands still while it is open, and goes on where it was after
**Esc** or **Return**.

![The menu](../images/generated/trs80-menu.png)

| Key | |
|---|---|
| **D** | the [disks](disks.md): put them in and take them out, make, rename and delete them, format the card |
| **B** | set-up, below |
| **M** | the ROMs: pick their files and addresses, copy files from a USB stick ([The ROM panel](../platform/roms.md#the-rom-panel)) |
| **W** | reset the machine: it starts again from drive 0 (**F11** does without the menu) |
| **C** | cold boot: the machine as from power-on |
| **K** | the [keyboard page](keyboard.md#the-keyboard-page): which keys the machine sees |
| **P** | the [serial port and printer](serial.md#the-panel): RS-232 or printer, the line's rate, the printer's target |
| **N** | on a board with the WiFi modem: [its network, a reset, its firmware](serial.md#the-wifi-modem) |
| **F10** or **S** | save the settings of P's and N's panels |
| **U** | install another firmware, or the terminal again, from `FIRMWARE.UF2` on the SD card or a USB stick ([Getting started](start.md#back-to-the-terminal)) |
| **R** | restart the board |

Sources: `src/ui/shell.c` (the menu), `apps/trs80/model4_bios.c` (set-up's
Machine tab), `src/bios-ui/` (set-up and the board's tabs),
`apps/trs80/model4_serial.c` (P's panel), `src/system/wifimodem.c` (N's),
`src/trs80/trs80_picture.c` (the picture's sizes).

## Set-up

**B** in the menu opens it. **Tab** and **Shift+Tab** go from tab to tab,
Up and Down pick a row, Left, Right or Space change it, at once where they
can. **F1** shows a row's whole help, **F9** puts every setting back to its
default, **F10** saves and leaves; **Esc** leaves, asking first if
something changed. The Exit tab has the same, a restart, and **Clear all
saved settings** (every firmware's).

The settings are kept in flash in one record that every firmware on the
board shares: the display, the clock and the sound are the board's, the
same whichever firmware runs; the TRS-80's own (Picture, Z80 speed) are
kept beside them. A new board, or one whose settings were cleared, opens
set-up before the machine starts, saying that nothing is saved yet: **Esc**
leaves it as it is, **F10** saves.

![Set-up's Display tab](../images/generated/trs80-setup-display.png)

| Tab | |
|---|---|
| Main | the firmware, its version and board; the date and time; the hardware found |
| Display | the display mode, shown as soon as Left or Right picks it: another key within 20 s keeps it, Left and Right go on to the next one, and with no key the one before comes back (without a picture, just wait; as [the terminal's](../platform/displays.md#changing-the-display-mode)), the colors, the palette, blank after, the status line: shown, hidden, or debug |
| Clock & Sound | the date and time, and the status line's clock. The sound's rows are not shown: the TRS-80 makes no sound yet (they stay as another firmware set them) |
| Storage | the drives, the ROM and sets of them, as [the disks' panel](disks.md) has them |
| Machine | the Model 4's own, below |
| Diagnostics | the USB log, the hardware found |
| Exit | save, leave, the defaults, a restart, Clear all, the firmware update |

720x400 is not offered: it is too low for 80x24. Set by another firmware,
the TRS-80 uses 720x480 instead. The status line has the ROM, the text mode
and the Z80's speed, and the clock at the right; as debug, instead of the
clock, core 1's longest line and the lines it was late for, and how much of
core 0's stack was used.

![Set-up's Machine tab](../images/generated/trs80-setup-machine.png)

| Machine | |
|---|---|
| Picture | stretched or as on its tube, below |
| Z80 speed | the program's choice of the Model 4's two (2.03 and 4.06 MHz), or always 2, 4, 8 or 12 MHz, or free running, as fast as it goes. The clock keeps its time, but programs that time with loops, games above all, run fast. **Free running, things may not work correctly**: the ROM counts loops to tell when to repeat a key, so one key press types several characters. 12 MHz is the fastest without that |
| Reset the machine, Cold boot | done when set-up closes |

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
shows only with the menu.
