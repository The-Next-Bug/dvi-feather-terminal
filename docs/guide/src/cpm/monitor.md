# The monitor

At power-on in CP/M mode the monitor mounts the SD card and boots from
drive A after 3 seconds; any key stops that and shows its menu. It also
comes back when the machine stops (`BYE`, an error) and from SET-UP's
**M**. Its screen shows the card, what the USB host sees, and the drives.

| Key | Action |
|---|---|
| **Return** | boot from drive A (picosim's boot ROM loads track 0 sector 1) |
| **R** | resume the CPU, after leaving it from SET-UP |
| **L** | list the images on the card (and the RAM disk), with their formats; Space or **?** shows the menu again |
| **S** | CPU speed test: a JP loop for a second, in Z80 MHz |
| **C** | check the card again (after changing it) |
| **F12** | SET-UP. Its **D** is the [Drives panel](drives.md#the-drives-panel), which mounts disks, makes new ones, installs the [built-in ones](drives.md#the-built-in-disks-i) and [formats the card](drives.md#formatting-the-card-f); **U** is the [firmware update](../terminal/firmware-update.md) |

For a new card see [Setting up an SD card](new-card.md).

When SET-UP closes after the drives changed, the monitor shows them again.
