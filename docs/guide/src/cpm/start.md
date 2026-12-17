# Starting and stopping

At power-on in CP/M mode, after the logo, the start screen shows what the
board found, as a PC's BIOS does: the processor and its memory, the display
mode, the serial port, what is on the USB port, the SD card and the disks on
the drives. After 3 seconds CP/M boots from drive A. **P** stops the
countdown, to read it all, and starts it again; any other key boots at once.

![The start screen](../images/generated/card-ready.png)

**F12** opens SET-UP there as everywhere: its **B** opens set-up, whose
[Storage tab](../platform/setup.md#the-storage-tab) has the disks and the card. When
set-up closes the start screen has the drives as they are now, and its 3
seconds begin again.

With nothing to boot it waits, and says what to do:

| It says | Then |
|---|---|
| `No SD card` | best switch off and put one in. Put in with the power on, it is found by **Look at the card again** (**F12**, **B**, the Storage tab's **The card >**) |
| `The SD card cannot be read` | it answers, but with errors: switch off and put it in again |
| `No FAT file system on the card` | **Format the card** [formats it](new-card.md#2-format-it-if-needed) (**F12**, **B**, the Storage tab's **The card >**) |
| `No disks on the card` | **Install the built-in disks** there [installs the built-in ones](drives.md#the-built-in-disks) |
| `No disk in drive A` | the Storage tab's Drive A row [mounts one](drives.md#mounting) |

**Change the card with the power off.** The board cannot tell that a card was
taken out or put in. One taken out, or put back, while the machine runs can
lead to unexpected results: lost writes, errors on its drives, and with
another card in its place damaged files. With CP/M stopped or at its prompt
and nothing being written, **Look at the card again** on the Storage tab looks
at the card again.

For a new card see [Setting up an SD card](new-card.md). The same list, at
any time, is on set-up's [Diagnostics tab](../terminal/setup.md#the-tabs).

If the last run ended in a [crash](../platform/troubleshooting.md#crash-reports),
its report is shown too, and again above CP/M's sign-on.

## Starting again

**F11**, or **Reset the machine** on set-up's [Machine
tab](../terminal/setup.md#the-machine-tab) (when set-up closes), is the
machine's reset button: it boots from drive A at once. With drive A empty the start screen comes back.

## When the machine stops

`BYE`, a `HALT` with the interrupts off or an instruction the Z80 does not
know stop the machine. The screen stays as it was, with the reason under it:

```
*** System halted
    F11 resets the machine, F12 is SET-UP
```

Taking its disks away resets it when set-up closes: formatting the card, or
having the Storage tab look at the card again, which may be another one.
SET-UP and set-up otherwise only hold the machine, which goes on when they
close.
