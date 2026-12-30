# Troubleshooting

This page is about the Mac itself. No picture at all, no keyboard, or a crash
of the firmware: the platform's [Troubleshooting](../platform/troubleshooting.md).

## "The machine cannot start without its ROM"

`MACLC.ROM` is not in `/MAC` on the card, or has the wrong size. See set-up's
Storage tab, the row **The Macintosh LC's ROM**, and [The ROM](start.md#the-rom).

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
- **An image that set-up does not list**: its name has more than eight characters
  before the dot, another extension, or the name of another image; or a floppy
  image is of another size or kind.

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
- Set-up's **Clock & Sound** tab: **Sound DAC** must be on and **Sound chip** not
  at 0. Without these rows the board has no DAC.
- Mac OS's **Sound** control panel: its **Volumes** page may have Mute on.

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
- **AppleTalk file sharing is very slow**: it is, so far.

## Reporting a problem

[Open an issue](https://github.com/The-Next-Bug/dvi-feather-terminal/issues) with
the firmware's version (set-up's Main tab), the board, the System's version, and
the status line. Please do not attach Apple's ROM or System software.
