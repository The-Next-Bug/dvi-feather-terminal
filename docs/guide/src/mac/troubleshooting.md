# Troubleshooting

This page is about the Mac itself. No picture at all, no keyboard, or a crash
of the firmware: the platform's [Troubleshooting](../platform/troubleshooting.md).

## "The machine cannot start without its ROMs"

`MACLC.ROM` is not in `/MAC` on the card, or cannot be read; the lines under the
message say more. See [The ROM](start.md#the-rom).

If the Mac does not come up and set-up's Storage tab says `unknown` under **The
Macintosh LC's ROM**, the file is not the LC's ROM or is not whole: compare its
size and CRC-32 with [those there](start.md#the-rom).

## The screen stays gray

- **For a while after power-on**: the Mac tests its memory. Less memory (set-up's
  Machine tab) makes that shorter.
- **A disk with a blinking question mark**: the Mac finds no disk with a system
  on it. Is one in a drive on the Storage tab? A new blank disk has no system
  yet, a data CD has none, and an image of a bare volume does not start
  ([The images](disks.md#the-images)).

## A disk is not on the desktop

- **A new hard disk** must be initialized first with Apple HD SC Setup
  ([how](start.md#installing-system-7-on-a-hard-disk)).
- **A CD** needs Apple's CD-ROM extension when the Mac was not started from it.
- **An image that set-up does not list**: it has another extension, or the name of
  another image. One with more than eight characters before the dot shows under a
  short form such as `SYSTEM~1`: rename it on a PC.
- **"A disk could not be mounted (not a disk image?)"**: the file is not of a size
  that the drive takes, such as a floppy image that is not of 400 KB, 800 KB or 1.4
  MB ([The images](disks.md#the-images)).

## The Mac starts from the wrong disk

Pick the disk in the **Startup Disk** control panel and restart. If that does not
help, delete `/MAC/PRAM.BIN` on a PC, or take the other disk out of its drive on
the Storage tab.

## "This disk is damaged", or files are missing

Most likely the Mac was switched off, or a hard disk changed, without **Shut
Down**. Run Disk First Aid from the System 7 CD, or go back to a copy of the
image: they are plain files, so copy them on a PC now and then.

## No sound

- Only a board with a DAC (the Frankless) has sound.
- Set-up's **Clock & Sound** tab: **Sound DAC** must be `fitted` and **Sound
  chip** not `off`. Without these rows the board has no DAC.
- Mac OS's **Sound** control panel: its **Volumes** page may have Mute on.

## The status line says `(halted)`

The Mac's CPU has stopped for good. After a crash, **Reset the machine** on
set-up's Machine tab. If it does so at every start, the ROM may be the wrong
one: see [above](#the-machine-cannot-start-without-its-roms).

## A program does not run

It may need a 68030, an FPU or virtual memory, which an LC does not have; or more
memory than is free (**About This Macintosh** in the Apple menu tells). With
System 7.5.3, 6 MB does not leave much.

## The network

[TCP/IP](network.md#tcpip-on-the-mac) and
[AppleTalk](network.md#appletalk-over-wifi) have their own notes. In short: a
Zimodem new enough, joined to the WiFi network, and only one of the two at a time.

- **MacPPP says "insufficient memory"**: seen on one installation while AppleTalk
  was active, not explained. Make AppleTalk Inactive in the Chooser and restart.
- **AppleTalk file sharing is very slow**: use
  [our router](network.md#the-router), which needs no multicasts over WiFi.

## Reporting a problem

[Open an issue](https://github.com/The-Next-Bug/dvi-feather-terminal/issues) with
the firmware's version (set-up's Main tab), the board, the System's version, and
the status line. Please do not attach Apple's ROM or System software.
