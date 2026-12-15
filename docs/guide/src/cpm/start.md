# Starting and stopping

At power-on in CP/M mode, after the logo, the start screen shows what the
board found, as a PC's BIOS does: the processor and its memory, the display
mode, the serial port, what is on the USB port, the SD card and the disks on
the drives. After 3 seconds CP/M boots from drive A. **P** stops the
countdown, to read it all, and starts it again; any other key boots at once.

![The start screen](../images/generated/card-ready.png)

**F12** opens SET-UP there as everywhere: **D** is the
[Drives panel](../platform/drives.md#the-drives-panel) for the disks and the card. When
SET-UP closes the start screen has the drives as they are now, and its 3
seconds begin again.

With nothing to boot it waits, and says what to do:

| It says | Then |
|---|---|
| `No SD card` | best switch off and put one in. Put in with the power on, it is found by **F12**, **D** and **C** |
| `The SD card cannot be read` | it answers, but with errors: switch off and put it in again |
| `No FAT file system on the card` | **F12**, **D**, **F** [formats it](../platform/drives.md#formatting-the-card-f) |
| `No disks on the card` | **F12**, **D**, **I** [installs the built-in ones](drives.md#the-built-in-disks-i) |
| `No disk in drive A` | **F12**, **D** [mounts one](drives.md#mounting) |

**Change the card with the power off.** The board cannot tell that a card was
taken out or put in. One taken out, or put back, while the machine runs can
lead to unexpected results: lost writes, errors on its drives, and with
another card in its place damaged files. With CP/M stopped or at its prompt
and nothing being written, **C** in the Drives panel looks at the card again.

For a new card see [Setting up an SD card](new-card.md). The same list, at
any time, is SET-UP's [**H**](../terminal/setup.md#keys).

If the last run ended in a [crash](../platform/troubleshooting.md#crash-reports),
its report is shown too, and again above CP/M's sign-on.

## Starting again

**F11**, or **W** in SET-UP, is the machine's reset button: it boots from
drive A at once. With drive A empty the start screen comes back.

## When the machine stops

`BYE`, a `HALT` with the interrupts off or an instruction the Z80 does not
know stop the machine. The screen stays as it was, with the reason under it:

```
*** System halted
    F11 resets the machine, F12 is SET-UP
```

So does taking its disks away: replacing the built-in disks, formatting the
card, or having the Drives panel look at the card again (**C**), which may be
another one. SET-UP otherwise only holds the machine, which goes on when it
closes.
