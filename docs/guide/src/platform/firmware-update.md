# Firmware updates

Every firmware can install a new one from an SD card or a USB stick,
without a PC: a newer version of itself, or another firmware for the board.

Sources: `src/bios-ui/fwflow.c` (the steps), `src/ui/fwpanel.c` (the
panel), `src/bios-ui/w_firmware.c` (the same in the new set-up),
`src/settings/uf2.c` (checking the file), `src/platform/fwupdate.c`
(installing it).

1. Copy the new firmware for your board to the root of the SD card or a
   USB stick as `FIRMWARE.UF2` (8.3 names only). The release ZIP has it as
   `<target>/FIRMWARE.UF2`.
2. Put the card or stick in. The stick is the one the status line shows as
   `USB`.
3. Choose **Update the firmware** on [set-up](setup.md)'s Exit tab: in the
   terminal **F12**, then **B**, in either mode (in terminal mode the card
   is mounted only for the update); in the TRS-80 **U** in the menu
   (**F12**) or on the start screen, or set-up's Exit tab. With
   `FIRMWARE.UF2` on both, **S** or **U** picks which to install.
4. It reads the file through and checks it (a UF2 for the RP2350 with a
   bootable image that fits), shows its size, which firmware and version it
   is beside the one running (a long name, version or board on the line
   under the row's name), and how long reading took, and asks. **Y** then:
   1. writes the image to the upper half of the flash, beside the running
      firmware, and reads it back (the progress bar). Any problem up to
      here leaves the board as it was;
   2. closes the disks, and leaves `FIRMWARE.UF2` where it is, so the same
      card or stick updates the next board (delete it once you are done);
   3. copies the image over the running firmware (a few seconds; the screen
      says not to power off) and restarts with it.

The settings are kept (from v0.20.3 and earlier they are not: set-up
opens first after such an update, with the defaults). So are the disks on the card: to get the new
firmware's versions of the built-in ones, install them again (**Install the built-in disks** on [set-up's
Storage tab](setup.md#the-storage-tab); for the Z80 CP/M machine see
[After a firmware update](../cpm/new-card.md#after-a-firmware-update)).

## Changing to another firmware

The same panel installs any firmware for the board, not only a newer
terminal: the [TRS-80](../trs80/overview.md), released beside it in
`dvi-trs80-<version>.zip`, and the project's own
[test programs](../hacking/building.md#gfxtest). When the file holds
another program than the one running it says `Another firmware` before it
asks. The board's settings ([set-up](setup.md)'s: the display, the clock,
the sound) are shared by every firmware; each keeps its own beside them, so
the terminal's are still there when it comes back. The other firmware's
own update brings the terminal back the same way: in the TRS-80, **F12** for
its menu, then **U**, with the terminal's `FIRMWARE.UF2` on the card or a
stick.

It also warns, but leaves the choice to you:

- `Made for another board`: the file was built for another board, whose
  pins may differ.
- `It cannot update itself`: the program has no such panel (`hstx_test`).
  Only BOOTSEL and a PC bring another firmware back from it.

Files from before this was added (v0.19 and older) do not say what they
are; the panel shows them as `an older build`.

## After an update

A full power cycle after an update (unplug the board, plug it back in) is
recommended: the USB host (keyboard, sticks) has been seen not working
after the update's restart until the power was cycled. The panel says so
while it installs.

If the power fails during step 3 the board will not start: flash it over
USB with BOOTSEL (see [Flashing](../start/flashing.md)), which always works.
