# TRS-80 Model 4: the prior art, and what we take from it

Status: study (2026-12-13, bd k3o.2), now the design reference of the
machine as built (`src/trs80`, `apps/trs80`; 2026-12-20): it runs on the
boards with disks, sound, the printer and RS-232; what is left is under bd
k3o, and the guide's TRS-80 pages say how it is used. The target is a
Model 4 that starts in its Model III mode (user, 2026-12-13); where this
fits is in [multi-firmware.md](multi-firmware.md). Sizes are estimates
unless it says measured; measure again before relying on them.

What it settled:

- **128 KB of RAM should fit every board**, the Sock included, with some
  30-40 KB of SRAM left.
- **The disk image is DMK**, not one of our own: a flat image cannot work
  (LS-DOS fails on it), and with DMK the controller is simpler.
- The floppy controller needs no real timing, only the right order of
  events.
- The picture uses our own font; the character generator's dump is
  nobody's to give us.
- LDOS 5.3.1 and LS-DOS 6.3.1 may be redistributed: we have systems to
  test with, and perhaps to ship.

## Sources

| Source | At | License | Use |
|---|---|---|---|
| [xtrs](https://github.com/TimothyPMann/xtrs) (Tim Mann) | 3a2180c0 | Clarendon Hill Software 1992 (permissive, notice kept) and Mann's MIT-style 1996-2020; both texts are in its `LICENSE` | Code and logic, with both notices |
| [sdltrs](https://gitlab.com/jengun/sdltrs) (Jens Guenther), fork of xtrs | 265bf57b | xtrs's in the files from xtrs; BSD-2-Clause (Mark Grebe, Jens Guenther) in the SDL front end and state saving; some files (`trs_chars.c`, `trs_clones.c`, `trs_cp500.c`, `crc.c`) name none | Fixes over xtrs; code only from files with a notice |
| [lkesteloot/trs80](https://github.com/lkesteloot/trs80) (Lawrence Kesteloot), TypeScript | 88ff0bef | MIT | A second opinion that does not descend from xtrs in all parts; its Model 4 cites Tandy's hardware manual, and its tests say what is expected. JV1/JV3 to DMK in `trs80-base` |
| [kiwisincebirth/TRS-80-ROMS](https://github.com/kiwisincebirth/TRS-80-ROMS) | 2627767a | none given | To read only |
| [trs-80.com's ROM pages](https://www.trs-80.com/main-internal-rom-related.htm) | | | To read only: sums, disassemblies, bugs, entry points |
| [trs-80.com's LS-DOS page](https://www.trs-80.com/sub-reference-dos-lsdos-main.htm) | | | To read only: LS-DOS 6.3 and 6.3.1, its levels, manuals, a disassembly file by file, known bugs, and which sources there are |
| [Tim Mann's Misosys page](http://www.tim-mann.org/misosys.html) | | see Systems below | LDOS, LS-DOS, their manuals and source |
| [trs-80.com's CP/M page](https://www.trs-80.com/sub-reference-dos-cpm.htm) | | | To read only: the CP/Ms for the TRS-80 (Lifeboat 1.4, Omikron 2.21 and TPM on the Model I; Radio Shack's CP/M Plus and Montezuma Micro's on the Model 4), the Montezuma disk formats for 22DISK, DPBs |
| [TRS-80 Archives' CP/M disks](https://electrickery.hosting.philpem.me.uk/comp/trs80-4p/trs80Archives_cpm/index.html) (Frits Kraan's mirror) | | none given | To test with: about 70 zips of CP/M programs, many as DMK; Montezuma Micro's Model 4 BIOS and utilities, WordStar, MultiPlan, Zork |
| [David Keil's images](https://electrickery.hosting.philpem.me.uk/comp/trs80-4p/dmkeilImages/index.html) (mirror) | | none given | To test with: cassettes, DOSes (LDOS 5.3.1 and LS-DOS 6.3.1 hard disk drivers, NewDOS, TRSDOS, DOSPLUS), utilities, games; WinAce archives; his DMK/JV1/JV3 notes (`trstech.htm`) |
| [manmrk.net's TRS-80 CP/M](http://www.manmrk.net/tutorials/TRS80/Software/cpm/index.htm) | | | CP/M for the TRS-80; not read yet (the site refused the dev host, 2026-12-15) |
| [cpmarchives' TRS-80 CP/M](http://cpmarchives.classiccmp.org/trs80/Software/cpm/2006/trs80-cp.htm) | | | CP/M for the TRS-80; not read yet (the site refused the dev host, 2026-12-15) |

Whatever becomes code of ours gets CLAUDE.md's treatment: the file's
header, `docs/THIRD-PARTY.md`, the guide's license page, the license's
text. The disk image formats and the machine's ports are facts and need
none, but crediting `dskspec.html` costs nothing.

The checkouts are on the dev host in `~/fz80/trs80-ref`, outside any
repository. `headless/` there is **a reference machine**: xtrs with a
stub in place of its X11 front end (`stub.c`, `build.sh`), driven by a
script, its time that of the emulated CPU, which logs the controller's
commands and the ports. All the measurements below are from it. It can be
run beside ours when the two should agree.

## 1. Memory and ports

Port 84h, bits 0-1, chooses the map:

| Map | 0000-37FF | 3800-3BFF | 3C00-3FFF | 4000-F3FF | F400-F7FF | F800-FFFF |
|---|---|---|---|---|---|---|
| 0: Model III | ROM (writes lost) | keyboard | video page | RAM | RAM | RAM |
| 1 | RAM | keyboard | video page | RAM | RAM | RAM |
| 2: LS-DOS's | RAM | RAM | RAM | RAM | keyboard | video, both pages |
| 3 | RAM | RAM | RAM | RAM | RAM | RAM |

In map 0 the printer's status is read at 37E8 and 37E9. The RAM under
the ROM, keyboard and video is there and appears in the other maps.

| Port | Out | In |
|---|---|---|
| 84 (-87) | bits 0-1 map, 2 80x24, 3 inverse video, 4-6 banks, 7 video page | FF |
| 88-8B | the CRTC's address (even) and data (odd) | |
| 90 (-93) | bit 0: the speaker | |
| E0 | interrupts let through: 0-1 cassette edges, 2 timer, 3 I/O bus, 4-6 serial port | the latch, active low: 0 is pending |
| E4 (-E7) | NMIs let through: 7 controller's INTRQ, 6 motor off | the same, active low; bit 5 the reset button |
| EC (-EF) | 1 cassette motor, 2 wide characters, 3 the special characters at C0-FF (0: the alternate ones), 4 I/O bus, 5 video waits, 6 4 MHz | any read takes back the timer's interrupt |
| F0-F3 | the controller: command, track, sector, data | status, track, sector, data |
| F4 (-F7) | 0-3 drive, 4 side, 5 precompensation, 6 wait, 7 double density | |
| F8 (-FB) | the printer's data | its status (30h: ready) |
| FC-FF | 0-1 cassette output | bit 7 cassette; 1-6 as last written to EC |

Not there at first, and read as FF: the serial port (E8-EB), the hard
disk (C0-CF), the hi-res board (80-83, 8C-8E), the Orchestra.

What matters, and what does not:

- **Port 84h must be cheap.** LS-DOS changes between maps 2 and 3 all the
  time to reach the screen: 94,000 writes from its start to the end of a
  DIR. A write that changes nothing does nothing, and one between those
  two maps changes 3 pages of 64, not the table.
- The banks (bits 4-6): with bit 5 set, 32 KB of the second 64 KB (bit 4
  says which half) stand in for the RAM at 0000-7FFF (bit 6 set) or
  8000-FFFF. The ROM, keyboard and video stay on top.
- The video page (bit 7) chooses what is at 3C00 in maps 0 and 1. In map
  2 it swaps the two pages: the straight order is that with bit 7 set, as
  LS-DOS always does (86h, 87h). Kesteloot has it so; xtrs and sdltrs have
  the pages in order whatever the bit says. Settled by the [schematic](https://electrickery.hosting.philpem.me.uk/comp/trs80-4p/doc/Model_4_Technical_Reference_Manual_1985_Tandy.pdf)
  in Tandy's *Model 4 and 4P Technical Reference Manual* (1985), figure
  2-16: the video RAM's A10 is the CPU's XORed (U21, an LS86) with the
  page bit inverted.
- The timer interrupts at 30 Hz at 2 MHz and 60 Hz at 4 MHz (60 Hz
  machines; the European and Australian ones 25 and 50). The clocks are
  2.02752 and 4.05504 MHz: `runner_set_speed` 2028 and 4055. The interrupt
  stands until EC is read: both the ROM and the DOSes read E0 and EC once
  in each.
- The CRTC is programmed (by the Model 4's ROM, which a Model III's does
  not do, and again by LS-DOS) with ordinary values, which can be ignored
  but for registers 12 and 13: where in the 2 KB the picture starts, so
  a program can show one page while it writes the other (`gfx_cells_t`'s
  `start`; of the emulators for a Model 4, only Kesteloot's has it). The
  ROMs and DOSes draw their own cursor as a character.
- A 64 KB machine needs nothing special: bits 4-6 do nothing there.
  Measured: LS-DOS's MEMORY says `32K Banks avail = 01/01` on it and
  `03/03` with 128 KB, and runs on both.
- Video waits, the I/O bus's interrupt and the exact length of the reset
  pulse are not in any of the emulators, and nobody seems to miss them.

## 2. The floppy controller

The WD1793 (on the Model III and 4 the same to software as a WD1791).
Logged while LS-DOS 6.3.1 (4 MHz, 80x24) and LDOS 5.3.1 (Model III mode)
booted, listed a disk, formatted one and (LS-DOS) backed one up:

| Command | Who |
|---|---|
| Force interrupt (D0), restore (08-0B), read (80) | the ROM, which loads track 0's sector 1 |
| Seek (18-1F, with and without verify), step in (58), read with side compare (82) | both |
| Write (A2), **write with the deleted-data mark (A3)** | both: the directory |
| Write track (F0) | both: FORMAT |

Read address, read track and multiple sectors were not used; copy and
repair programs (Super Utility) want the first two. xtrs has no multiple
sectors, and neither has sdltrs ("not implemented"), so few can have
missed them; Kesteloot has, and ours, as they cost little.

**Timing**: xtrs and Kesteloot both make a seek take 2000 cycles whatever
the distance, the first byte come 64 after the command, and each next one
at once when the last was taken; that runs every system they know of.
What must be right is the order: busy, DRQ, the last byte, then INTRQ;
lost data if nobody reads for long (xtrs: half a second); the index hole
passing in the status (200 ms a turn, 1% of it), which is how software
sees a disk is there; the motor off 2 s after the last select, with its
NMI if let through.

**The wait bit** (F4 bit 6) holds the CPU until DRQ or INTRQ. The DOSes'
loop writes F4 for every byte of a transfer (16,576 times from LS-DOS's
start to the end of a DIR), so this is the hot path: if the controller has
something due, make it happen now and add the cycles to the CPU's time.
The end of the transfer is the NMI, which breaks the loop.

**The NMI** is edge-triggered to the CPU, but the latch is a level:
reading F0 (or a new command) takes INTRQ back, and only then can there
be another (`nmi_seen` in xtrs).

**No disk**: xtrs answers FF on F0 if drive 0 is empty at reset, and the
ROM goes on to BASIC (`Cass?`) at once instead of waiting for a disk. Ours
too; it is also all the first version needs, without a controller.

### The image: DMK

The directory's sectors have the deleted-data mark, and systems check it.
Measured: LS-DOS's own disk with the 18 marks on track 20 cleared boots,
and then answers `Error 11H` without end to the first DIR. So a flat
image, which has no marks, is out, and the choice was between a richer
one of our own, JV3 and DMK:

| | JV3 | DMK |
|---|---|---|
| What it is | a table of 2901 sectors (track, number, flags), then their data, anywhere | 16 bytes, then each track as the controller writes it, a fixed length, after a table of where its sectors' headers are |
| Finding a sector | through the table: 8.7 KB a drive in SRAM, or read from the card | the track's own 128-byte table |
| Formatting | a state machine that takes the track apart, frees and adds sectors, changes the file's length | writes the bytes as they come, at a fixed place |
| Keeps | no false track numbers, no odd gaps, few protections | all the controller can do |
| File, 40 tracks one side | 189 KB | 250 KB |

A mounted image must not grow or be moved (FatFs's fast seek), which JV3
does and DMK, created whole, does not. The DMK half of xtrs's `search`,
`trs_disk_data_write` and write track is also the shorter one. It costs
about 1 KB of SRAM (the current track's table and 512 bytes of data), not
a track's 6.4 KB.

Tried on the reference machine: LS-DOS formatted a blank DMK disk, backed
its system up to it, and booted from the copy. LDOS formatted one too.

What this asks of `src/disks`: images told by their header and not by
their size alone (two sides of 40 tracks and one side of 80 are the same
size), and reading and writing a piece of a track, behind calls of their
own beside `drives_read_sector`. A blank image as other emulators make it
is 16 bytes long and grows: such a file is refused, or made whole, when
mounted. Ours have tracks of 1900h bytes (double density).

The converter (bd k3o.1) is `tools/trs80disk.py`: JV1 and JV3 to DMK and
back, on the host, told apart by their contents: most images on the net are
JV3 under the name `.DSK`, as are the two below. Both, converted, boot on
the reference machine, and converted back are the same bytes as before.
Whether the firmware should also convert them itself, when they are copied
to the card, can wait (k3o.15).

## 3. The keyboard

Eight rows of eight keys; address bits 0-7 choose the rows, any number of
them, and their keys are ORed together:

| Row (address bit) | Bits 0-7 |
|---|---|
| 0, 1, 2, 3 | @ A-G; H-O; P-W; X Y Z and five that are not on the keyboard |
| 4, 5 | 0-7; 8 9 : ; , - . / |
| 6 | Enter, Clear, Break, up, down, left, right, space |
| 7 | left Shift, right Shift, Ctrl, Caps, F1, F2, F3 (the last five Model 4 only) |

- **Symbols**: where a PC's Shift+2 is @, the machine's is ". So a key is
  looked up by the character it makes, and the Shift the program sees is
  forced down or up while it is held; letters and the keys of row 6 leave
  Shift alone. xtrs's table (`ascii_key_table`) has every case. As in
  keyview, the layout is the US one.
- **Nothing lost, nothing at once**: the drivers scan 30 or 60 times a
  second, look twice to be sure, and some go wrong when two keys change
  together. So key events wait in a queue, and each change is held until
  the program has read that row, and then some time longer: Kesteloot
  found TRSDOS 2.8 looking again 38,000 and 70,000 cycles later, and
  holds a press 100,000 cycles of 4 MHz (25 ms) and a release 20,000.
  xtrs's 4000 cycles count from any read, a Break check included. Ours
  as Kesteloot's, in the machine's time (free running it would be
  shorter: in cycles).
- A change nobody looks at must not wait forever (games that never read a
  row): xtrs gives up after 3 timer interrupts, and so do we. Shift and
  Ctrl, which the ROM looks at only with another key down, are not waited
  for: they come 20,000 cycles (10 ms at 2 MHz) before the key.
- Chosen here: Esc is Break, Home (and the keypad's Num Lock/Clear) is
  Clear, Backspace is left, Tab right. F11 is the reset button and F12 or Pause the menu, as in the
  terminal (user, 2026-12-13): no TRS-80 has those keys. The menu is on
  Ctrl+Alt+Del held as well. The
  Model 4's ROM passes over the characters the keyboard has no key for
  ([ \ ] ^ _ and their shifted ones); LS-DOS is said to take them.

## 4. The picture

- 64x16 cells of 8x12 (512x192), or 80x24 of 8x10 (640x240), the lines
  doubled. In both the wide mode (EC bit 2) shows every other cell at
  twice the width.
- Codes 80-BF are the 2x3 blocks, bit 0 the top left. C0-FF are special
  characters, or with EC bit 3 at 0 the alternate set (Japanese on older
  generators, accents on newer). With inverse video on (84h bit 3), 80-FF
  are 00-7F inverted instead.
  (Tandy's manual says it the other way round; both emulators have it so,
  and the ROM, which starts with the special characters, sets the bit.)
- `gfx_cells` does this (k3o.4), with a table of what each code shows
  (glyph and attribute, for inverse video and the sets); wide characters
  are a step of two bytes and twice the scale. Video memory
  is plain RAM to the CPU; the refresh reads it, as the CP/M machine's.
  Core 1 sees no difference.
- The machine's own picture is 640x240 at 80x24 and 512x192 at 64x16, both
  equally wide on its tube: pixels of 1:2 and 5:8. So 80x24 is shown as
  640x480, the lines doubled, which is exact, and at 64x16 1024x576 (x2, x3
  lines) is close. Where the output is larger the picture is centered.
- **No status line in the modes of 480 lines** (640x480; user, 2026-12-13;
  720x480 for the same reason): the picture has all of them, in both text
  modes, so that nothing moves when a program changes between them. What
  the status line says is then in the menu. The larger modes have one
  below the picture. 720x400 has no room for 480 lines and is not offered.
- **The font is ours**: misc-fixed 6x12, public domain and in the tree
  already (`assets/fonts`, the 132-column font), one column in from the
  left of the 8x12 cell, its codes put in the Model 4's order. (Terminus
  has no 12-line size 8 pixels wide.) Measured: of the Model 4's 256
  characters and the 64 of the international alternate set, the 64 blocks
  are computed, and misc-fixed has all the rest but 12: 18, 1C, 1D, EE,
  F4-F6 and FB-FF, most of them pieces of small figures that join across
  cells, which we draw. The katakana set of the Model III and the
  first Model 4s is not counted: the international one is ours, katakana
  an option for later (user, 2026-12-13; k3o.12).
- Stretched (user, 2026-12-13: 80x24 in a letterbox at 1024x600, with 64x16
  filling it, is odd; integer scaling only; k3o.13): twice 640 fits no
  output, but the letters are 6 pixels wide, so 80 cells of 6x12 at x2 x2
  are 960x576. 9x10 and 10x12 cells fill the smaller modes; the blocks are
  computed for each width, the 12 drawn characters drawn twice. The hi-res
  board's picture cannot be stretched so: with it on, the machine's cells.
- At 80x24 the cell has 10 lines: the 8x12 font's top two are left out.
  Text loses nothing; 27 characters (accented capitals, fractions, a
  few signs) are pressed into it: an empty line or a repeated one goes
  (`src/trs80/font_gen.py`). A trial picture of both sizes is in
  `~/fz80/trs80-ref/font` (`sheet.png`, `sheet.py`).
- What we do not take: xtrs's
  `trs_chars.c` is partly dumps of the generator ROMs ("exact dumps of two
  different Model III character generator ROMs"), so its license cannot
  be relied on for them. Who wants the real look can have a slot for the
  generator's ROM, optional, later (`romslot_t` as any other ROM).
- **[Another Man's Treasure](https://www.kreativekorp.com/software/fonts/trs80/)**
  (Kreative Software; found by the user, 2026-12-13): TrueType fonts of
  every model's generator. Not usable as they are: their license (Relay
  Fonts Free Use License 1.2f, condition 2) allows no modifying, reverse
  engineering or derivative works, and bitmaps made from them would be
  that; nor may copies be sold, which our MIT license cannot promise.
  With the author's written permission they would be the best source. The
  page's list of what is at each code is a good check of ours: accented
  letters at 00-1F, Greek and technical signs at C0-FF, and as the
  alternate set katakana (first Model 4s) or accented letters (the
  international one).
- Fairfax, by the same author but under the SIL OFL 1.1
  ([open-relay](https://github.com/kreativekorp/open-relay)), 6x12 too, has
  all 12 of the missing ones, 6 wide where ours must be 8 to join: a model
  to look at, or to use with its license. The codes in Unicode are in the
  same author's [charsets](https://github.com/kreativekorp/charsets)
  (`x-trs80m4a-video.ucm` and `-alt-video.ucm`).

## 5. The Z80

z80pack's core, a second library with its own `simmem.h`. Memory goes
through a table of 64 pages of 1 KB, one for reads and one for writes,
each pointer less its address, so that `page[a >> 10][a]` is the byte.
Measured on simz80 and its parts, at the firmware's options:

| Memory | Core's code | `LD A,(HL)` |
|---|---|---|
| The CP/M machine's (`selbnk`, two compares) | 91.0 KB | 17-18 instructions |
| Page table | 77.3 KB | 14 |
| The same, a NULL page going to a function | 80.4 KB | 15, and a push and pop |

So devices in memory cost less than the CP/M machine's banks did; that
machine has a table too now, of four 16 KB pages (bd jey.6). Only reads of the keyboard
need the function: its queue has to know what was looked at. Writes to
ROM go to a 1 KB page nobody reads; the printer's status at 37E8 is two
bytes put into the ROM's copy; the video is RAM.

The speed is no concern: the CP/M machine's core does 40-50 MHz, this one
must do 4.

What the core does differently from what is needed:

- It drops `int_int` when it takes an interrupt; the machine's line stays
  until EC is read. Built as an option of the core (`INT_LEVEL`), so that
  the interrupt is there again right after the next EI.
- HALT with interrupts off stops it (`OPHALT`); here an NMI can end that.
  An option too (`HALT_WAITS`): HALT always ends the run, and `cpu_run`
  goes on once there is an NMI, or an interrupt that is let through.
- `int_nmi` is taken once and cleared: the edge, as wanted.

## 6. The ROMs

Develop against `model4.rom` (CRC-32 1a92d54d; sums 9639 407C 1591, the
first generation, 60 Hz). Measured: without a disk both it and
`model3.rom` (bddbf843; 2EF8) reach `READY` with the same ports, but for
the CRTC.

It comes from `var/rom` in [apuder/TRS-80](https://github.com/apuder/TRS-80)
(Arno Puder and others: sdltrs as an app; its own code Apache-2.0), chosen
by the user. Of the others there, `model2.rom` is the Model I's Level II
1.2 and no Model II's, `model3.rom` a web page saved by mistake, and
`model4p.rom` looks like xtrs's free one. The real `model3.rom` is in
Kesteloot's repository.

For romslots' table, the CRC-32 of those two. The other versions are
known only by the 16-bit sums of their three chips (first generation:
Australia 1587; second, ROM A 8F46: 48BC, French 8F65 and 43AD, German
3080, Australian 48B2; Model III: 2B91, 2F84, German 10E4): they need a
file to be named by. Such a sum could be computed too, but a file we do
not know loads all the same, so it is not worth code now.

One slot, needed: `ROM`, 0000, 3800h bytes, `MODEL4.ROM`. The 4P's boot
ROM and MODELA/III from disk are another machine's.

**kiwisincebirth's source** changes nothing about the copyright: it is a
disassembly that assembles to the same bytes, and the repository gives no
license even for its own part.

Where they are: `lib/trs80-roms/` (`model4.rom`, `model3.rom`, its
`UPSTREAM.md`), in the repository since 2026-12-15 (the user: abandoned and
widely distributed, taken down on request as the vintage disks); before
that they were kept out of the repository, the releases, the tickets and
CI. The tests use them, CI too; the program installs them with its disks
(the Drives panel's I, also from the screen that says a ROM is missing)
and loads them from the card. MODELA/III is back on LS-DOS's disk. A 4P's
boot ROM perhaps later.
What they cover must not be only that:
the machine's own tests run small programs of ours in place of the ROM,
and those CI runs. Pictures of its screen for the guide are then made by
hand, or with a ROM of ours.

## 7. Systems to test with

From Tim Mann's page, each with the same statement in its zip: "Roy
Soltoff and William Schroeder each individually grant free permission to
everyone to download and use this software and documentation and to
redistribute it to others, provided this notice is retained."

| Zip | System | For |
|---|---|---|
| `ld3-531` | LDOS 5.3.1, Model III | disks in Model III mode |
| `ld4-631` | LS-DOS 6.3.1H, Model 4 | 80x24, 4 MHz, the banks |

Both are JV3, 40 tracks, one side, double density. So they could be built
in as the CP/M disks are, with that notice, and CI could have them: but
not boot them, without a ROM. One reservation: LS-DOS's BASIC is an
enhanced Microsoft one, under the same statement "as a convenience"; if we
ever ship the disk, leave BASIC off it or ask. TRSDOS 1.3 and 6.2, NEWDOS
and the rest have no such permission: the user's own copies.

## RAM by board

The program as it would be, from demobox's builds of 2026-12-13 (the
shell, USB, card, sound, video and no machine), less demobox's ROM space,
video memory and font, plus: the core 83 KB (with its tables), ROM 14 KB,
video 2 KB, font 8 KB, the lost writes' page 1 KB, the machine's own code
6 KB:

| Board | demobox's `__end__` | Left with 128 KB | With 64 KB |
|---|---|---|---|
| pico2-dvi-sock | 0x20045208 | ~40 KB | ~104 KB |
| feather-rp2350-hstx (and -adalogger) | 0x20045238 | ~40 KB | ~104 KB |
| feather-rp2350-hstx-psram (and -adalogger) | 0x2004571c | ~38 KB | ~102 KB |
| frankless | 0x2004780c | ~30 KB | ~94 KB |

Built (k3o.6, 2026-12-13, 128 KB), `__end__` is 0x20071d04 on the Sock,
0x2007221c at most on the Feathers and 0x20072d08 on the frankless: 51-55 KB
left, more than estimated.

So 128 KB everywhere, in SRAM, the PSRAM boards too, and 64 KB is the way
out if something does not fit. The setting (user, 2026-12-13: in the
board's header): `BOARD_TRS80_RAM_KB`, 128 or 64, anything else an
`#error` in board.h; 128 where a header says nothing. The hi-res board's
32 KB would just fit, or not: another reason to leave it for last.

## The hard disks (bd k3o.20)

Storage is `src/disks`, as every machine's; FreHD (Frederic Vecoven,
[FreHDv1](https://github.com/fvecoven/FreHDv1), GPL-3.0, looked at 7238011)
is only what the machine's programs see of it, by ports C0-CF.

- **Images** (k3o.20.1): `.HDV` files in `/TRS80`, as FreHD, xtrs and sdltrs
  have them: 256 bytes of header (Matthew Reed's: xtrs's `reed.h`), then
  sectors of 256 bytes. FreHD's additions to the header are read: cylinders
  over 255 (byte 27) and the heads (byte 26). Else a track has 32 sectors.
- Other emulators make an image short and let it grow as it is formatted.
  Mounted files do not grow here (their clusters are mapped for quick
  seeks), so it is made as long as its header says when it is mounted.
- Four drives beside the floppies, labeled 4 to 7: the numbers they have in
  LDOS and LS-DOS.
- **The controller** (k3o.20.2, `trs80_hard.c`): a WD1010 as xtrs has it, and
  as FreHD where that does otherwise: cylinders of 10 bits, the data request
  gone after a sector's last byte, the WD1002's test command. FreHD ignores
  the bit for several sectors in a read and refuses it in a write; both are
  refused here, as by xtrs. FreHD's other sector sizes (128, 512, 1024, for
  CP/M) are not there. Every command is done within its OUT, so the busy bit is
  never seen. Without a hard disk the ports read FF, as before.
- **FreHD's commands** (k3o.20.4, `trs80_frehd.c`, ports C2-C5), for its
  programs (VHDUTL, IMPORT2, EXPORT2). Files are `/XFER`'s, by the code that
  CP/M's XLS and XPIP use (`src/disks/xferfile.c`); "1:" before a name is the
  USB stick's. The rest of the card is out of reach. A listing of the root,
  which VHDUTL shows, has the images in `/TRS80` and then `/XFER`'s files.
  Mounting is `drives_mount`; a new image (VHDUTL's CREATE) is the largest in
  the machine's table, its sectors whatever was on the card. What is mounted
  so is not saved: set-up does that. Setting the time is taken and ignored,
  and its disk images in files (command 0D) are refused. The status register
  answers after the first such command without a hard disk too.
- **The driver** (k3o.20.3, `src/trs80/dos/hd.asm`): one file, HD/DCT, for both
  systems, after xtrs's XTRSHARD/DCT. It runs as a command, from AUTO, and then
  gives the rest of its line to the DOS. It asks for the disk's size and its
  directory's cylinder at every RSLCT: FORMAT puts an older drive table back, and
  LDOS's CKDRV takes the cylinders from the GAT, even a blank disk's.
- A blank image is "no disk" to RSLCT unless the last seek was a restore, as
  FORMAT does: LS-DOS's DEVICE stops with "GAT read error" at a disk that is
  there but has no directory.
- LDOS's FORMAT locks out every cylinder of a disk of 203: its loop after the
  last one wraps around. So it is told 202; LS-DOS gets all 203.
- **Starting from it** (k3o.20.5, `src/trs80/dos/hdboot*.asm`): with drive 0
  empty and a system on hard disk 0, the floppy disk controller shows the ROM's
  code, and only that, a disk of one sector (`wd1793_board_t.boot_track`), which
  any ROM starts. It fetches the loader through FreHD's ports C5/C4, where a ROM
  patched for FreHD gets the same sector (not tried with one). The loader does
  what the system's boot sector does, and has the driver in place before SYS0
  runs. Whether there is a system is looked up on the disk; FreHD's auto-boot
  mark in the image's header is not needed, and not looked at. Checks on the
  systems' code refuse versions it does not know.
- **New ones are formatted** (k3o.20.8, `trs80_format.c`) as both FORMATs do it:
  two boot sectors, GAT, HIT, BOOT/SYS's and DIR/SYS's entries; 202 cylinders of
  203, for LDOS. Another system's FORMAT (CP/M's) writes over it, so there is no
  choice of a blank one. LDOS's BACKUP does not copy the boot sector, LS-DOS's
  does: the start tells LS-DOS by it and takes anything else with a SYS0 for LDOS.
- FreHD's VHDUTL 2.05, IMPORT2 and EXPORT2, assembled from its source, ran here
  on both systems (harness, 2027-01-01): DIR, MNT, CREATE, VER, a file out and back
  the same.
- No partitions (user, 2027-01-01): one image is one drive, 13 MB at most.
- **Commands for files** (k3o.39, `src/trs80/dos/x*.asm`), named after the
  system's own (user, 2027-01-01). XBACKUP reads a disk's files by their directory
  entries, not by the DOS: so system files and those with a password copy too.
  A file to replace is removed first, so that the new one has no room or length
  left of the old. Command 40h (ours) erases; after it the program looks whether
  the file is gone, for a real FreHD ignores it. LDOS's @TIME is the ROM's 3036H
  (446DH is a file call). LDOS takes command lines of 63 characters.

## Sound

Port 90h, bit 0: `speaker_level` at `runner_time`. The Model III has no
speaker of its own: its games play through the cassette output (FF, bits
0-1: 0 and 3 the middle, 1 high, 2 low) into an amplifier, so that goes to
the same speaker (bd k3o.34); with the cassette's motor on, as CSAVE has
it, if set-up's Tape sound says so (bd k3o.35). Left out at
first (user, 2026-12-15: nothing on any board could read a cassette written
that way back), then wanted as sound only (user, 2026-12-20). The bits add
up, so a game has a voice on each: Cornsoft's Frogger does.

## The work, in order

Split into bd k3o's tickets:

1. The machine without a screen: the core's second configuration, the
   maps, the ports, the interrupts and the timer, tested by programs of
   our own (`src/trs80`, portable; k3o.3).
2. The picture: `gfx_cells`' two additions, the font (k3o.4).
3. The keyboard (k3o.5).
4. The program, `apps/trs80`, from demobox: ROM slot, menu, the RAM
   setting, the harness. **It boots to ROM BASIC**: the first one to try
   on hardware (k3o.6).
5. The machine's settings (k3o.13), then sound (k3o.7).
6. DMK images in `src/disks`; the converter beside it (k3o.8, k3o.1).
7. The controller, `src/trs80/wd1793.c`. LDOS boots, formats and copies
   (k3o.9).
8. LS-DOS: 80x24, 4 MHz, the banks, all of it under a real system
   (k3o.10): `test/harness/trs80-lsdos.txt`.
9. The guide, the release (k3o.11).

LDOS and LS-DOS are built-in disks too (k3o.14, `lib/misosys`).

Later, if wanted, each a deferred ticket: JV1 and JV3 turned into DMK on the board (k3o.15), the clock for
the DOSes' date (k3o.16), the serial port (k3o.17), the printer (k3o.18),
cassette files (k3o.19), a hard disk (k3o.20), the hi-res board (k3o.21),
the generator's ROM from the card (k3o.22), katakana (k3o.12).
