# The RP2350's memory

What the firmware keeps where, for hacking on it (see
[How it works](how-it-works.md#memory)). As every map in this guide, the
tables put the highest address at the top; the Z80's own address space is
on the CP/M machine's [Memory maps](../cpm/reference/memory-map.md) page.

## Flash

Mapped at 10000000h; offsets below are from the start of the flash. The
size comes from the board: 4 MB on the Pico 2, 8 MB on the Feather, 16 MB
on the Frankless.

| Area | 4 MB | 8 MB | 16 MB |
|---|---|---|---|
| left blank (flashing a UF2 file erases it) | 3FF000h-3FFFFFh | 7FF000h-7FFFFFh | FFF000h-FFFFFFh |
| the old settings records of releases up to v0.20.3, three pairs of sectors: reserved, not used | 3F9000h-3FEFFFh | 7F9000h-7FEFFFh | FF9000h-FFEFFFh |
| the settings, one record every firmware shares, two sectors used in turn | 3F7000h-3F8FFFh | 7F7000h-7F8FFFh | FF7000h-FF8FFFh |
| the firmware update's staging area (used only during an update) | 200000h-3F6FFFh | 400000h-7F6FFFh | 800000h-FF6FFFh |
| free: the firmware's room to grow | the firmware's end-1FFFFFh | the firmware's end-3FFFFFh | the firmware's end-7FFFFFh |
| the firmware ([its size](#each-boards-figures): code, fonts, the logo, the built-in disk images) | from 000000h | from 000000h | from 000000h |

The staging area is the upper half of the flash less the top 36 KB, and
it caps the firmware's size: an image must fit in it to be updated.

## SRAM

520 KB at 20000000h-20081FFFh: 512 KB of main SRAM and two 4 KB scratch
banks.

| Range | What |
|---|---|
| 20081000h-20081FFFh | scratch Y: core 0's stack (2 KB) |
| 20080000h-20080FFFh | scratch X (core 1's stack is in .bss) |
| `__end__`-2007F7FFh | free |
| 2007F800h-2007FFFFh | the 2 KB `.heap` the link sets aside (nothing calls malloc) |
| 20000000h-`__end__` | the code (it runs from SRAM), data and .bss: the Z80's memory (bank 0 and the SRAM banks), the raster, the fonts in use, the screen |

`__end__` is in the build's `.elf.map`, and must stay at or below
2007F800h. The boards without PSRAM, with two Z80 banks in SRAM, have the
least free.

letni-pc draws the screen's rows (the status line, set-up) as character
cells through the composer of the PC's own text, with one font for the
display mode (`src/video/video_cells.c`), instead of the terminal's
raster: about 20 KB where the raster takes 113. The PC's video memory is in
the PSRAM ([below](#psram)); in SRAM are only copies of the two fonts its text
shows (16 KB) and a ring of 16 lines, about 9 KB, which a DMA channel fills
ahead of core 1 (`src/gfx/gfx_stage.c`, `apps/letni-pc/stage.c`). The PC's
CPU (`lib/tiny386/i386.c`) is all in SRAM, its rare instructions too. The Macintosh draws
its rows and reads its picture in the same way; of its CPU the rare instructions are
in flash.

## Each board's figures

The size of the firmware's image in the flash, and the free SRAM between
`__end__` and 2007F800h, from the builds this guide was made with
(`docs/guide/gen/gen_memory.py`, which prints them on its own too):

{{#include ../generated/memory.md}}

## PSRAM

On the PSRAM boards, 8 MB at 11000000h. At the bottom, in every mode,
some of set-up's data that would otherwise take SRAM: the Storage tab's
state and the text of the drive set files being read or written
(`DVT_PSRAM_BSS` in `src/common/dvt_macros.h`, zeroed at each start).
The rest is given out after it in CP/M mode (`src/platform/extram.c`).

| Range | What |
|---|---|
| 114A6000h-117FFFFFh | free (3.4 MB) |
| 110AA000h-114A5FFFh | the RAM disk: a 4 MB disk image (the largest format that fits), blank at every power-on |
| 11002000h-110A9FFFh | Z80 banks 2-15, 48 KB (C000h bytes) each: bank n at 11002000h + (n − 2) × C000h; bank 1 is in SRAM |
| 11000000h-11001FFFh | set-up's data (about 5 KB, rounded up to 8 KB) |

letni-pc's is laid out in its own way: after set-up's data and the disk
controller's buffers, a VGA's whole 256 KB of video memory
(`LETNIPC_VRAM_SIZE`), 256 KB for the PC's ROMs (C0000h-FFFFFh), then the PC's
memory, all that is left in whole 64 KB (`take_memory` in
`apps/letni-pc/main.c`). The Macintosh's likewise: 512 KB for its picture, 512 KB
for its ROM, then its 6 MB of memory (`apps/mac/main.c`). The video memory is only ever reached around the XIP
cache, 04000000h higher, where the DMA reads it too; the PC's memory only
through the cache.

A firmware built for a board with PSRAM stops at start-up, with a message
on the screen, on a board without the chip: install the build without
PSRAM there.
