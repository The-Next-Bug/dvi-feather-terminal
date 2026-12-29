# Troubleshooting

The [platform's page](../platform/troubleshooting.md) has the display, the
keyboard, USB and crashes; this one the PC itself. The [test
disks](test-disks.md) show whether the machine is at fault.

**`The machine cannot start without its ROMs.`** The card has no BIOS.
**B** opens set-up: [install the firmware's
files](disks.md#installing-the-firmwares-files).

**Something went wrong after a firmware update.** The card still has the
older BIOS: the Storage tab says `unknown` under it. [Install the firmware's
files](disks.md#installing-the-firmwares-files) again. An older BIOS without
floppies, for one, makes DOS say `Error reading from drive A: DOS area:
unknown command given to driver`.

**`Not a system disk`.** There is a floppy without a system in A:. Take it out
on the Storage tab, or set **Boot from** to `C: only` on the Machine tab.

**A new hard disk cannot be read.** It is empty until DOS has partitioned and
formatted it ([A new disk](disks.md#a-new-disk)).

**An image is not offered for a drive.** The floppy drives take only the four
exact sizes, the hard disks 1 MB and more in whole sectors, and only `*.IMG`
in `/LETNIPC`. After copying files to the card, **The card**, **Look at the
card again**.

**No sound.** Only the Frankless has a DAC. Set **Sound DAC** and the **Sound
chip** level on Clock & Sound, and **Sound card** on the Machine tab, which
counts from the PC's next restart. Programs that ask want [these
numbers](sound.md).

**A game has effects but no music.** It may have been set to General MIDI,
which goes nowhere: choose AdLib or Sound Blaster for the music.

**The mouse does not move, or too fast.** DOS needs a driver, and the speed is
set-up's: [The mouse](overview.md#the-mouse).

**It is slow.** See [Speed](overview.md#speed): Windows and long disk
work cost most, then `EMM386` and `JEMM386`.
