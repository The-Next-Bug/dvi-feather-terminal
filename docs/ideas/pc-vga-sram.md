# letni-pc's VGA memory: where 256 KB of SRAM would come from

Status: analysis (2026-12-22, at e9119cd, after bd adn.5's first cut:
Tiny386's VGA, text modes from its planes). No code changed. Background:
[x86.md](x86.md) (the machine, its SRAM table) and
[pc-video.md](pc-video.md) (the composers).

The question: a stock VGA has 256 KB of video memory. What would it take
to give letni-pc all of it, can it live in the PSRAM instead, and how does
frank-386 do it?

Since then: lever 1 is done (bd adn.20), VRAM is 188 KB (adn.5.1), and
lever 2 took 60 KB out of SRAM (adn.22, 2026-12-23): Tiny386's rare
instructions, protected-mode calls and interrupts and ATAPI's commands run
from flash. With the core at -O2 (18 KB for 2% of its speed) VRAM is all
256 KB (adn.5.6), and since adn.30.8 (2026-12-24) in the PSRAM
([pc-psram.md](pc-psram.md)); with what that freed the core is back in SRAM, at
-O3 (adn.30.9). The whole core in flash was tried: 1.5 to 1.6 times as
slow with the flash at 96 MHz, twice at 48.

## The memory as built

`lib/tiny386/vga.c` keeps the four planes interleaved: address a's byte of
plane p at `vram[a * 4 + p]`. Their size is the program's
(`pc_config_t.vram_size`, `LETNIPC_VRAM_SIZE`, 64 KB now); past it reads
FFh (`src/pc/pc.h`). So growing it changes no VGA code, only the SRAM
budget. The interleaving suits the composers:

- chain 4 (mode 13h) puts a CPU address straight in: linear 8 bpp;
- mode X (unchained 256 colors) is linear too: pixel x of a line is plane
  x & 3 at address x >> 2, which is `vram[x]`;
- the 16-color planar modes give a 32-bit word of four plane bytes for 8
  pixels;
- odd/even (text, CGA's modes on a VGA) puts CPU byte a at
  `vram[(a & ~1) * 2 + (a & 1)]`: two bytes of every four.

What each size holds (planes = vram_size / 4 each):

- 64 KB: text with fonts in slots 0 and 1, mode 13h, one 320x200 page of
  mode X.
- 160 KB: 640x480x16 (mode 12h, 37.5 KB a plane).
- about 208 KB: Wolfenstein 3D's three mode X pages (up to dword 49920 a
  plane: frank-386's note in its `pc.c`).
- 256 KB: all of it (four mode X pages, two EGA 640x350 pages, 8 fonts).

## SRAM now

`build/frankless/letni-pc.elf.map`, our toolchain, at e9119cd:
`__end__` 0x2007ead4, **3.4 KB** under 0x2007f800 (33.4 KB before the
64 KB vram); the PSRAM Feather 14.5 KB (44.4 KB before).

- Tiny386: 183 KB. i386.c 161 KB, of it `cpu_exec1` 131 KB (adn.13's
  inlining, paused for this budget); ide.c 10 KB; vga.c 2.3 KB; 8042,
  8254, 8259 9.5 KB.
- The terminal's renderer: 113 KB (`raster` 85 KB, `font_copy` 25 KB,
  code 3 KB), for the shell's rows only: status line and set-up.
- vram: 64 KB.
- src/pc's text picture: 35 KB (`decoded` 16 KB, the font as gfx_cells
  takes it 8 KB, code). These stay at any vram size: core 0 decodes ahead
  so core 1 only copies (gfx.h).
- The shell's `screen`: 13 KB.
- The video engine: 15 KB (line buffers 8 KB, palette, code); stays.
- USB host: 24 KB (hcd_rp2040 13 KB).
- Platform, UI, disks, libc, printf, stacks: about 50 KB.

## What a size costs

- 160 KB: +96 KB; to free ~93 KB on the frankless, ~82 KB on the Feather.
- 208 KB: +144 KB; ~141 KB, ~130 KB.
- 256 KB: +192 KB; ~189 KB, ~178 KB.

Where it can come from:

1. **The terminal's renderer, about 95-110 KB net.** Either the shell's
   rows drawn by a gfx_cells-style composer from the screen's cells with a
   small SRAM font, or the renderer's memory lent to the guest and the
   lent part of the planes parked in the PSRAM while set-up is open (the
   guest is stopped then; a copy takes milliseconds). pc_vga.c already
   expects the lending ("once the shell's raster lends its memory"). The
   status line while the guest runs must then come from gfx (pc_video's
   `bottom`). The TRS-80 and later machines would gain too.
2. **Tiny386's cold code, a guess of 25-45 KB.** `call_isr`, `pmcall`,
   `pmret`, `task_switch` (about 10 KB) are functions of their own already;
   IDE's ATAPI 2.3 KB. More means splitting rare opcodes out of
   `cpu_exec1`, against adn.13's speed work.
3. **Other cold code, about 10-20 KB:** USB outside its interrupt, printf,
   time, parts of disks and storage, each checked by check_sram_only.

The three give roughly 130-175 KB: 160 KB comfortably (lever 1 alone),
208 KB with almost nothing to spare, 256 KB short on both boards unless
much more of the CPU core goes to flash (frank-386's way) or `cpu_exec1`
gets smaller and slower.

Suggested order: lever 1 and 160 KB; 208 KB if Wolfenstein-class programs
matter; the last 48 KB when something needs it.

## How frank-386 does it

At 8aae240 (`~/fz80/frank-386`, its own build's map):

- A flash binary (`PICO_COPY_TO_RAM=OFF`): the CPU core (about 133 KB) and
  hot drivers `__not_in_flash_func`, about 173 KB of SRAM code and data in
  all; everything else runs through XIP, sharing the 16 KB cache with the
  guest's PSRAM memory.
- `gfx_buffer[256 KB]` (`drivers/vga/vga_hw.c:107`) in SRAM at
  0x2002b278; 66 KB free after it.
- Core 1 composes lines from it (HDMI: 320 bytes of palette indices a
  line, expanded); `vga_refresh` does nothing on the RP2350. No separate
  text renderer; its OSD reuses the text buffer.
- 378-504 MHz at high core voltage. Its notes measure a PSRAM read at 182
  cycles against SRAM's 7 (504 MHz, `src/remote_mem.h`).

Our cold-object lists (`ld/`, `apps/<name>/ld/`) are the same lever; we
use far less of it.

## The PSRAM instead

Taken further in [pc-psram.md](pc-psram.md) (2026-12-24, bd adn.30).

Bandwidth is not the limit: mode 12h needs about 9 MB/s, mode 13h 4.5
MB/s (each guest line read once), against about 50-60 MB/s at 128 MHz
QPI. Core 1 cannot read it itself (latency, cache pollution). The design
that could work: a DMA channel streams the next guest line or two (320
bytes at most) from the PSRAM's uncached window into a small SRAM ring
ahead of core 1, which composes from it as now; a late line stays stale,
as today. Its costs:

- The QMI is shared: a 320-byte burst holds it about 5 us, 10-20% of the
  time, and core 0's guest memory waits behind it. frank-386 found DMA
  bus priority starving the CPU's PSRAM writes.
- The guest's writes to video memory must bypass the XIP cache, or the
  DMA reads stale data: uncached accesses at ~180 cycles make VGA writes
  some 2-4 MB/s (about an ISA card's), the latched reads too.
- Erasing or programming flash stops the QMI: the picture freezes or
  blanks while settings are saved and during an update.
- It changes a rule: "core 1 never touches the PSRAM" becomes "only a DMA
  channel does" (the user's decision).

Keeping only the shown page in SRAM, the rest in PSRAM, needs a copy at
each page flip (tearing) and is not worth it. If the PSRAM way stays of
interest, a gfxtest page measures it first: core 1's time and late lines,
and core 0's slowdown.

## The output: planes to TMDS

The HSTX's TMDS encoder never sees the planes. It encodes the line
buffers, RGB565 two pixels a word (`src/video/hstx_dvi.c`,
`expand_tmds`), which core 1's composer for the guest fills
(`video_guest_t`). The planes reach the screen correctly only through a
composer that reads them; today pc_vga.c shows graphics modes black
(`update`, `vga.gr[6] & 1`). What each mode needs:

- **Mode 13h and mode X:** `gfx_packed` at 8 bpp as it is, on `vram`, the
  start address times 4 (the CRTC counts in plane addresses), the row
  offset as the stride (CR13h x 8 bytes). The table of finished words
  (`gfx_packed_prepare`) comes from the DAC through the PEL mask.
- **16-color planar (EGA modes, mode 12h):** a new planar composer (gap 1
  of pc-video.md): each 32-bit word, four plane bytes, becomes 8 pixel
  indices (four 1 KB tables, one a plane, ORed: 4 KB of SRAM), then
  through the attribute controller and the DAC to RGB565 (16 entries,
  core 0's). The color plane enable (AR12h) and the horizontal panning
  (AR13h) belong in it. To be measured against core 1's budget at
  640 wide, as gfxtest did for the packed modes (40-45% of a line).
- **CGA modes on the VGA (04h-06h):** odd/even with CGA's two banks: two
  bytes of every four. `gfx_packed` takes a step between bytes, or a
  variant reads pairs.
- **Text:** as now, gfx_cells from planes 0, 1 and 2.

What else the output layer must get right:

- **Colors:** RGB565 drops the lowest bit of the DAC's 6-bit red and blue
  (32 of 64 levels): gray ramps and palette fades step unevenly. The HSTX
  can take 6 or 8 bits a lane from a 32-bit pixel, at one pixel a word:
  twice the line buffers (8 KB more) and twice core 1's writes.
- **Page flips:** a VGA latches the start address at vertical retrace;
  gfx reads `start` at each line, so a flip mid-frame tears. A VGA
  composer should latch the start address and panning in its `frame` hook,
  and line compare (CR18h, with CR07h and CR09h's bits) is the existing
  `split`.
- **Rates:** the guest's 70 Hz modes show on a 60 Hz output, its
  retraces timed by `vga_step`, not by the output: a frame now and then is
  never shown. Smooth scrolling at 70 Hz will judder a little.
- **Sizes:** 320x200 is x2 (640x400) on the default 800x600, x3 (960x600)
  on 1024x600; 640x480 is 1:1 on every output, with room for the status
  line below it at 600 lines; on the 640x480 output the status line goes
  over it, as text does now.
