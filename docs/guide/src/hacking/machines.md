# Adding a machine

A machine is a firmware of its own on the [platform](../platform/index.md):
an emulated computer that has the board's display, keyboard, SD card and
sound as its hardware, and the platform's start screen, set-up (its Storage
tab for the drives and ROMs) and firmware update around it. The [TRS-80](../trs80/overview.md)
is one; `demobox` ([Building from source](building.md#demobox)) is the
shortest example, a made-up machine with nothing of a real one in it, to
copy from. The Z80 CP/M machine came first and is built differently: it
has SET-UP and a start screen of its own, not the shell (see
[What is not shared yet](#what-is-not-shared-yet)).

## The parts

| Part | Where | What it does | Described in |
|---|---|---|---|
| the machine | `src/<name>/` (portable) | the CPU, its memory, ports and devices, run by the runner at the machine's speed | [How it works](how-it-works.md#core-0) |
| its picture | the machine's library, `src/gfx` | its video memory as scanlines, through the guest composers | [Displays: graphics for machines](../platform/displays.md#graphics-for-machines) |
| its disks | `drives_init` | the directory on the card, the formats, the drives | [A program's disks and ROMs](building.md#a-programs-disks-and-roms) |
| its ROMs | `romslots` | the slots, their default files | [A program's disks and ROMs](building.md#a-programs-disks-and-roms), [ROMs](../platform/roms.md) |
| the shell | `shell_machine_t` | the start screen, the card, the ROMs' screen, reset and cold boot; its drives and ROMs on set-up's Storage tab | [A machine in the shell](building.md#a-machine-in-the-shell) |
| its settings | `bios_config_t` (`src/bios-ui`) | set-up's Machine tab, kept in the settings store every firmware shares, in a section of its own | [A machine in the shell](building.md#a-machine-in-the-shell) |
| its sound | `src/sound/speaker.h` | a speaker or a small DAC, as samples | [A machine's speaker](building.md#a-machines-speaker) |
| the program | `apps/<name>/` | `main.c`: `system_start`, the main loop, the board | [A program's start-up](building.md#a-programs-start-up) |

## Steps

1. **The machine**, portable, in a library of its own under `src/`, listed
   in `src/CMakeLists.txt`, with host tests in `test/`. A second build of
   z80pack's core has globals of the same names as the CP/M machine's: a
   program links one or the other (as `dvt_trs80`, first in its list).
2. **The program**, `apps/<name>/`, made with `dvt_program` (`COLD_CODE` for
   its cold objects in `apps/<name>/ld/program_cold.incl`), with its
   `sram_check.txt` naming its roots for `scripts/check_sram_only.py`: the
   composer core 1 calls, its interrupt handlers. Its name is its
   [identity](how-it-works.md#which-firmware-an-image-is): never rename it.
3. **Its settings**: its set-up widgets (`bios_config_t`) and a section of
   its own in the record every firmware shares (a tag in
   `src/settings/machine_tag.h`; its keys never reused or given another
   meaning). The flash pairs in `src/platform/nvflash.h` are the shared
   record's and the old records' (reserved): never move or reuse one.
4. **Its disks and ROMs**: a directory on the card (`/TRS80`), the formats,
   built-in disks packed by `src/disks/diskimg_gen.py`, ROM slots. ROMs that
   cannot be shipped are the user's to put on the card.
5. **The harness**: an entry in `test/harness/machines.c` runs it in the
   real shell from a script, with pictures and sound
   ([A machine run by a script](tests.md#a-machine-run-by-a-script)); its
   scripts are tests, and the guide's pictures of it.
6. **The release**: `scripts/package.sh` and the CI decide which programs
   are released, and in which ZIP ([CI and releases](ci.md)).
7. **The guide**: a chapter of its own in the Machines part, with an
   overview, getting started, its disks, settings, keyboard and
   troubleshooting, linking to the platform's pages rather than repeating
   them.

## What is not shared yet

The Z80 CP/M machine and the shell's machines still set up differently:
SET-UP with its panels, and the set-up frame (`src/bios-ui`) that every
firmware is moving to, a tab at a time. The TRS-80 has moved its settings
there (the menu's **B**), but not yet its serial line, printer and WiFi
modem, which are still the menu's panels. The terminal has moved all of
its settings there (F12 opens it; its line on the Line tab, bd o62.5.3).
