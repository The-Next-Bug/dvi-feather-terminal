# Troubleshooting

**The start screen says the machine cannot start without its ROMs.** The
card has no `/TRS80/MODEL4.ROM` (or not the ROM picked last), or another
file there. **B** opens set-up:
its Storage tab's **The card**, **Install the built-in disks** installs the
ROMs with the built-in disks; its ROM row picks another file, and **ROMs from
a USB stick** copies one ([Getting started](start.md#the-first-start)).

**It starts in BASIC (`Cass ?`) instead of a system.** Drive 0 was empty
when the machine started: put a system's disk there (**F12**, the
Storage tab), leave set-up and press **F11**.

**The first key after `LDOS Ready` is lost.** Just after LDOS says Ready
it can miss the first key typed; type it again.

**The system stops with an error after a disk change.** A disk taken out
of drive 0, or another put there, leaves the system without the parts it
loads from its own disk. Put its disk back (**F12**, the Storage tab) and, if it does
not go on, reset it (**F11**). Change the disks of the other drives
freely.

**A disk cannot be written.** Its write protection may be on: **Write
protection** under the Storage tab's **Disks on the card** switches it.

**A disk from the net is not on the Storage tab.** The drives take DMK
images with 8.3 names in `/TRS80`: convert JV1 and JV3 (`.DSK`) images on a
PC with `tools/trs80disk.py` ([Disks](disks.md#other-disks)), and **The
card**, **Look at the card again** on the Storage tab reads the card again.

**A key types several characters.** The Z80 speed is free running: the ROM
times the key repeat with loops. Set it to 12 MHz or less
([Set-up](settings.md#set-up)).

**Games run too fast.** They time themselves with loops: set the Z80 speed
to the program's choice.

**No sound.** It needs a board with a DAC, and set-up's Clock & Sound tab to
have it fitted and the Sound chip's level above 0. Games that play through
the cassette output (the Model III had no speaker) are heard too.
What `CSAVE` sends to the cassette is heard unless set-up's
[Tape sound](settings.md) is silent.

**No picture after changing the Display setting.** Wait 20 seconds: it
goes back to the mode before. A capture card may refuse 1024x600, which is
not a standard mode; 800x600 is.

The platform's [Troubleshooting](../platform/troubleshooting.md) page has
more on the keyboard, the SD card and the display, which every firmware
shares.
