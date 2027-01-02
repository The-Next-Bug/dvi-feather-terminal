# ROMs

The machine starts from a ROM file in `/TRS80` on the SD card. Installing
the [built-in disks](disks.md#the-built-in-disks) puts seven there:

| File | What it is | Starts in |
|---|---|---|
| `MODEL4.ROM` | the Model 4's first ROM, the one in use on a card where none was picked | BASIC, or the system in drive 0 |
| `MODEL4G2.ROM` | the second generation of the Model 4's ROM, the one of the starter drive sets, and in use after the disks are installed on a new card | the same |
| `XDROM.ROM` | XDROM 3.33 (1990), Frank Durda's (M.A.D. Software) replacement for a part of the second generation's, for the gate-array Model 4 and the 4D | the same |
| `XROM.ROM` | XROM 3.33, the same for the Model 4 without the gate array: it differs in five bytes that are never used | the same |
| `MODEL3.ROM` | the Model III's | the same, in Model III mode only |
| `XDIAG.ROM` | the XDROM Diagnostic 1.1 (1989, M.A.D. Software) | its menu of tests |
| `DIAG4P.ROM` | the Adrian Black diagnostic ROM for the Model 4P, a memory test [he made with Dave Giller KI3V and Frank IZ8DWF](https://github.com/misterblack1/trs80-diagnosticrom) | its tests |

LS-DOS and LDOS both start with each of the Model 4's four.

Sources: `apps/trs80/model4.c` (the ROM slot and the ROMs it knows),
`src/trs80/roms/` (the second generation's, XDROM, XROM and the XDROM
Diagnostic, assembled in the build), `lib/trs80-roms/` (the Model 4's and
the Model III's), `lib/trs80-diagnosticrom/` (the Adrian Black diagnostic).

## Choosing one

**F12** opens [set-up](settings.md); on its Storage tab, Left and Right on
**The Model 4's ROM** step through the files, with the name of each ROM it
knows, and **Return** takes the one shown. The machine starts with it when
set-up closes, and at every start from then on
([ROMs](../platform/roms.md#the-rom-rows)).

To go back, pick `MODEL4G2.ROM` again, or one of the starter
[drive sets](disks.md#the-built-in-disks) (`LSDOS`, `LDOS`, `GAMES`, `LSGAMES`, `LSUTIL`, `LDUTIL`), which
bring it back with their disks. Sets an earlier version wrote bring back
`MODEL4.ROM`, and installing the disks again keeps them as they are: to
change one, put it in, pick `MODEL4G2.ROM` and
[save the set again](../platform/drives.md#drive-sets).

A card from an earlier version has only `MODEL4.ROM` and `MODEL3.ROM`.
**Install the built-in disks** adds the others, but it also **replaces the
disks LSDOS, LDOS, GAMES, LSGAMES, LSUTIL and LDUTIL, with what was saved on them**: rename those you
want to keep first.

## The diagnostics

Neither needs a disk, and neither comes back to BASIC: pick another ROM when
done.

- `XDIAG.ROM` shows a menu and waits for a key: **M** memory, **D** disk,
  **V** video, **B** start from the disk in drive 0, **P** printer, **S**
  start over the RS-232 port. **F11** comes back to the menu. Its disk test
  is made for a real drive: give it a blank disk, not one with anything to
  keep.
- `DIAG4P.ROM`, the Adrian Black diagnostic, tests the video memory, then the RAM again and again, each
  line ending in `--OK--`. Its beeps go to the cassette
  output, so a board with a DAC plays them.

They were written to find faults in real machines. On this one they are for
a look, and for checking the emulation.
