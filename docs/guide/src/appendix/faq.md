# FAQ

**My monitor shows nothing.**
Wait out the 10-second logo; check the monitor takes 800x600 at 60 Hz, the
mode a new board starts in; [set-up](../platform/setup.md)'s Display tab
(**F12**) has the others. See
[Troubleshooting](../platform/troubleshooting.md#no-picture).

**Which TERM should the host use?**
`xterm-256color` for colors and the alternate screen, `vt100` for plain
VT100 software. See [Connecting a host](../terminal/host.md#line-settings).

**Characters go missing during fast output.**
Turn on [flow control](../terminal/host.md#flow-control), RTS/CTS if the board
and adapter have the wires, otherwise XON/XOFF.

**Can I use two hubs?**
Yes: up to three, the Frankless's own included (two have been tried; a
third is experimental). See
[USB keyboards and hubs](../platform/keyboard.md).

**My USB stick is not seen.**
It must be FAT12/16/32 with 512-byte sectors; exFAT sticks need formatting
as FAT32. See [SD card and USB sticks](../platform/storage.md#usb-sticks).

**How do I get files onto CP/M disks?**
Put them in `/XFER` on the SD card or a USB stick and use `XPIP`; see
[Moving files](../cpm/moving-files.md).

**CP/M 2.2 does not see the disk I just mounted.**
Type ^C at the prompt. See [Drives](../cpm/drives.md#mounting).

**How fast is the Z80?**
Roughly 40-50 MHz of Z80 time on a Pico 2, unless set-up's **Z80 speed**
holds it to a real machine's (2 to 15 MHz); see
[The speed](../cpm/overview.md#the-speed). The status line shows
it while CP/M runs.

**Are my settings kept when I update the firmware?**
Yes, both over USB and from the SD card (not from v0.20.3 and earlier: set-up
opens first after that update, with the defaults).

**And my files on the built-in disks?**
An update does not touch the card. Installing the built-in disks again does:
it [replaces them](../platform/drives.md#the-card), with what you saved on
them, so keep your files on disks of your own.

**The board seems hung.**
**Restart the board** on set-up's Exit tab restarts it. A crash shows `PANIC`, `HARD FAULT` or `STUCK`
on the status line and the board restarts by itself after 20 seconds; see
[Troubleshooting](../platform/troubleshooting.md#crash-reports).
