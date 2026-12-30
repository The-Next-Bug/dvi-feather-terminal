# The Macintosh LC

The mac firmware turns a board with PSRAM (the Frankless, or the Feather
RP2350 HSTX with PSRAM) into a Macintosh LC: a 68020 with 6 MB of memory,
640x480 in up to 256 colors on the DVI output, a USB keyboard and mouse, and
hard disks, CD-ROMs and floppies as image files on the SD card. It runs System
7 in color.

It is a firmware of its own, in the release as `dvi-mac-<version>.zip`
([Flashing](../start/flashing.md)). **It is an early (alpha) version**: keep
copies of the disk images you care about, and see [what it does not
have](#what-it-does-not-have).

**It comes without a ROM and without System software.** Both are Apple's: you
provide them ([Getting started](start.md)).

- [Getting started](start.md): the ROM, a card, the first start, installing
  System 7
- [Disks](disks.md): the drives, changing CDs and floppies, new disks
- [Networking](network.md): the modem port, TCP/IP and AppleTalk over WiFi
- [Troubleshooting](troubleshooting.md)

## Set-up and resets

| Keys | |
|---|---|
| **Ctrl+Alt+F12** | [set-up](../platform/setup.md), at any time. The Mac does not see the F12, stands still while set-up is open and goes on where it was |
| **F12** and every other key | the Mac's |

To switch off, choose **Shut Down** in the Finder's **Special** menu first, as
on a real LC: the Mac says when it is safe. **Restart** there is the way to
start it anew.

![Set-up's Machine tab](../images/generated/mac-machine.png)

The **Machine** tab is the Mac's own:

| Row | |
|---|---|
| Memory | 2, 4 or 6 MB (6 unless you change it); from the next cold boot. The more there is, the longer the Mac tests it at power-on |
| Speed | `as fast as it goes`, or `the LC's, at most`; from the next cold boot |
| Mouse speed | from 1/8 to 2 (1/2 unless you change it); at once |
| Reset the machine | as its reset button, when set-up closes. The Mac does not shut down first: Restart in the Finder is better |
| Cold boot | as from power-on, its ROM loaded again. The same holds |

The **Storage** tab has the [drives](disks.md) and the
[ROM](start.md#the-rom), the **Line** tab the [serial
port and the WiFi modem](network.md). The other tabs are the board's, as in [every
firmware](../platform/setup.md#the-tabs).

## What it has

- **The CPU**: a 68020 (Musashi's core), as fast as the board runs it
  ([Speed](#speed)).
- **The screen**: 640x480 in black and white, 4, 16 or 256 colors or grays,
  as Mac OS's Monitors control panel sets it ([below](#the-screen)).
- **The keyboard and mouse**: a USB keyboard and mouse as Apple's ADB ones
  ([below](#the-keyboard-and-mouse)).
- **Disks**: seven SCSI drives, one of them the CD-ROM drive, and a floppy
  drive ([Disks](disks.md)).
- **Sound**: the LC's, on a board with a DAC ([below](#sound)).
- **The modem port**, on the board's serial port or the WiFi modem, or the
  **printer port** as AppleTalk over WiFi ([Networking](network.md)).
- **The clock**: set from the board's at power-on and at a cold boot. It falls
  behind while set-up is open, and while the Mac waits for a slow disk. The Mac
  can set its own; the change lasts until a cold boot or power-off. A board
  without a clock chip (a PSRAM Feather without the Adalogger and its `-adalogger` firmware) starts at 1
  January 2026: set the date and time on set-up's **Clock & Sound** tab before
  the Mac starts.

## What it does not have

- An FPU, or an MMU: programs that need them do not run, nor does virtual
  memory. A real LC has neither.
- Printing: nothing prints from the Mac yet.
- Sound input, expansion cards, and the LC's other monitors (512x384 among
  them).
- AppleTalk and TCP/IP at the same time ([Networking](network.md)).

## The screen

The picture is 640x480 at its own size, in the middle of the output. It fits
every [display mode](../platform/displays.md) but 720x400, which cuts off its
last 80 lines, and the status line covers 16 more there. In 640x480 and 720x480
the [status line](#status-line) covers 19 lines near the bottom. Hide it to see
them.

## The keyboard and mouse

| USB keyboard | The Mac's |
|---|---|
| GUI (Windows), and the menu key | **Command** |
| Alt | **Option** |
| Ctrl | **Control** |
| Backspace | **Delete** |
| Insert | **Help** |
| Num Lock | **Clear** |

The others are where they are on Apple's Extended Keyboard. Mac OS's Keyboard
control panel has the layout.

The mouse's left button is the Mac's only one; the wheel does nothing. If the
pointer is too fast or too slow, set-up's **Machine** tab has the **Mouse
speed**. It works at once; F10 keeps it. Mac OS's Mouse control panel has
a speed of its own besides.

## Sound

The board needs its I2S DAC: only the Frankless has one. The chime at
power-on, alert sounds and programs' samples play on it, in mono at 22 kHz as
the LC has them, on both sides.

- Set-up's **Clock & Sound** tab has the board's level for it, **Sound
  chip**. **Stereo** and **Bell** there do nothing for the Mac.
- Mac OS's **Sound** control panel has the Mac's own: its **Volumes** page the
  volume and Mute, its **Alert Sounds** page the alerts and their volume.

While a disk is busy, sound may stretch or have gaps.

## Speed

The [status line](#status-line) shows millions of instructions a second,
about 3 in our own [CPU trial](../hacking/building.md#mactrial). While a
disk is read or written the Mac waits for the SD card, and everything is
slower.

## Status line

For example `3.02 MIPS  6144 KB  core 1 50%  late 0  stack 1800/4096`:

- **MIPS**: millions of instructions a second; `(halted)` when the CPU has
  stopped for good and only a reset helps.
- The Mac's memory.
- **core 1**: the time the picture's slowest line took, of what a line has.
- **late**: lines that were not ready in time: the one above is shown in their
  place. It should stay 0.
- **stack**: how much of core 0's stack has been used.
- With the line's use set to the printer port, [AppleTalk's
  state](network.md#appletalk-over-wifi).

Set-up's **Display** tab can hide it: **Status line**, `hidden`.

## Sources

`apps/mac/` (the program), `src/mac/` (the machine), `lib/musashi/` (its CPU,
from [Musashi](https://github.com/kstenerud/Musashi)), `src/gfx/` (its
picture), `src/sound/` (its sound's way to the DAC), `src/modem/ltlink.c`
(AppleTalk). More: [Source map](../hacking/source-map.md).
