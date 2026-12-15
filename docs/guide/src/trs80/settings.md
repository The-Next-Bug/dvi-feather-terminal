# Menu and settings

The TRS-80's menu is not the Z80 CP/M machine's SET-UP: the two firmwares
set up quite differently for now, and the TRS-80 has fewer settings (no
USB log, no serial or USB debug lines). Bringing them together is planned
([Adding a machine](../hacking/machines.md#what-is-not-shared-yet)).

**F12** (or **Pause**) opens the menu over the machine's screen. The
machine stands still while it is open, and goes on where it was after
**Esc** or **Return**.

![The menu](../images/generated/trs80-menu.png)

| Key | |
|---|---|
| **D** | the [disks](disks.md): put them in and take them out, make, rename and delete them, format the card |
| **V** | the settings, below |
| **M** | the ROMs: pick their files and addresses, copy files from a USB stick ([The ROM panel](../platform/roms.md#the-rom-panel)) |
| **W** | reset the machine: it starts again from drive 0 (**F11** does without the menu) |
| **C** | cold boot: the machine as from power-on |
| **K** | the [keyboard page](keyboard.md#the-keyboard-page): which keys the machine sees |
| **P** | the [serial port and printer](serial.md#the-panel): RS-232 or printer, the line's rate, the printer's target |
| **N** | on a board with the WiFi modem: [its network, a reset, its firmware](serial.md#the-wifi-modem) |
| **F10** or **S** | save the settings |
| **U** | install another firmware, or the terminal again, from `FIRMWARE.UF2` on the SD card or a USB stick ([Getting started](start.md#back-to-the-terminal)) |
| **R** | restart the board |

Sources: `src/ui/shell.c` (the menu), `apps/trs80/model4.c` (the settings),
`apps/trs80/model4_serial.c` (P's panel), `src/system/wifimodem.c` (N's),
`src/ui/optionpanel.c` (their panel), `src/trs80/trs80_picture.c` (the
picture's sizes).

## Settings

**V** opens them. Up and Down pick a row; Left, Right or Space change it,
at once in the picture above. **Return** goes back to the menu with them,
**Esc** puts them back. **F10** or **S** in the menu saves them in flash,
apart from the terminal's (with those of P's and N's panels, which are the
platform's: see [Serial port and printer](serial.md#the-panel)); left with
changes not saved, the menu asks.

![The settings](../images/generated/trs80-settings.png)

| Setting | |
|---|---|
| Display | 1024x600, 800x600, 640x480, 720x480 or 720x576. Return changes to it, and it is kept only if a key is pressed within 20 s, as [the terminal's](../platform/displays.md#changing-the-display-mode): without a picture, just wait |
| Picture | stretched or as on its tube, below |
| Colors | white, green, amber or blue, the menu's too |
| Status line | shown, hidden, or debug. It has the ROM, the text mode and the Z80's speed; as debug also core 1's longest line and the lines it was late for, and how much of core 0's stack was used |
| Z80 speed | the program's choice of the Model 4's two (2.03 and 4.06 MHz), or always 2, 4, 8 or 12 MHz, or free running, as fast as it goes. The clock keeps its time, but programs that time with loops, games above all, run fast. **Free running, things may not work correctly**: the ROM counts loops to tell when to repeat a key, so one key press types several characters. 12 MHz is the fastest without that |
| Blank after | minutes without a key before the signal goes off; the next key only wakes it |

Until they are saved, Display (720x480 for 720x400, which is too low),
Colors and Blank after are the terminal's.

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
