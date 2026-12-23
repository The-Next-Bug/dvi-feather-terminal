# The shell's rows without the raster (bd adn.20): design for review

Status: plan (2026-12-22, branch pc-sram after adn.21). Done so far: the
splash out of video.c (adn.23).
Background: [pc-vga-sram.md](pc-vga-sram.md) (lever 1), the user's
decisions in adn.20 (option A; screen_t is the contract; bios-ui, src/ui
and the shell unchanged; the renderer chosen per program at link time).

## Goal and budget

letni-pc today: `raster[25]` 84.6 KB, `font_copy` 24.6 KB, raster code
~3 KB = ~112 KB, for the status line and set-up. The replacement costs:

| | bytes |
|---|---|
| decoded cell words, 25 slots x 80 x 4 | 8,000 |
| one baked font, 256 glyphs x up to 24 scanlines x 16 bits | 12,288 |
| code (decode, bake, gfx_cells additions) | ~1,500 |

Net **about 90 KB** in letni-pc. frankless: 17.6 KB headroom now, about
108 KB after; 160 KB of VGA memory (+96 KB) leaves about 12 KB.

## Design: one composer, gfx_cells, for the guest's text and the shell's

The shell's rows become a second `gfx_cells_t`, owned by the renderer,
whose `decoded` words core 0 makes from `screen_t`. Core 1 runs the same
`gfx_cells_line` that draws PC and TRS-80 text: no new composer in SRAM,
and its fast paths (8, 9, 10, 12-pixel cells at x1) are already measured.
What gfx_cells needs for that:

1. **Word layout** (all users): glyph offset bits 0-12 (the largest
   today: the PC's 512 x 16 = 8192, the TRS-80's 320 x 12, the shell's
   256 x 24; static asserts guard them), flags 13-15 (ninth-column dup,
   underline, bold), fg bits 16-23, bg 24-31. No multiply: core 1's
   per-cell loops are as long as before (done, step 1).
2. **`colors` a pointer** to doubled RGB565 words: the PC's and TRS-80's
   16 (refresh fills them, as now), the shell's video.c's
   `palette_words[256]`, swapped by core 1 at each frame. No second
   palette table.
3. **`row_map`** (NULL: identity): the shell's slots, as the raster takes
   them, so a scroll re-decodes only the recycled slot. One load a line.
4. **`cursor_invert`**: the cursor cell drawn with its bits inverted (the
   terminal's cursor) instead of all foreground; once a line, as now.
5. **Bold**: a second pass, like underline's, on rows whose bit core 0
   set in `bold_rows`: bold cells drawn again with `bits | bits << 1`
   (masked to the cell). Set-up uses bold in its title, tabs and key help,
   so this runs on a few rows only. It looks unlike the terminal's
   Terminus bold face: the user's choice in adn.20.

Step 1's object code: every per-cell loop the same length but one
(32 to 33 instructions); gfx_cells_line 536 bytes larger (the bold
pass). Check gfxtest's text pages and the PC's status line (core 1 %) on
hardware all the same.

## The font, baked per output size

At `video_init` and each `video_set_mode`, core 0 copies the size's
**normal** face from flash into one static SRAM table with **every
scanline of the text row** baked in: padding rows blank, or the edge row
repeated for `glyph_is_connector` glyphs, as the raster does. Core 1 then
reads `font[g * row_height + sy]` with nothing to decide per cell.
`font_rows` = `text_row_height()` (16 to 24), `ys` 1.

| width | face | cell | table |
|---|---|---|---|
| 640 | 8x16 | 8 | 256 x rh x 2 |
| 720 | 9x16 | 9 (dup off: the face has its 9th column) | |
| 800 | 10x20 | 10 | |
| 1024 | 12x24 | 12, 960 px centered | at most 12 KB |

80 columns only: guest programs set no 132 (letni-pc's screen is 80); a
132-column screen would show its first 80, as at 640 now.

## Decoding (core 0, `video_update`)

Dirty slots only, as the raster: per cell the glyph, fg and bg (reverse
rows swapped, blink phase applied by hiding the glyph), underline and
bold flags, and the slot's bit in `bold_rows`. The recycle hook fills the
slot's words with blanks in the row's color at once. Blink re-decodes the
slots that blink, every 500 ms, as now.

## Where the code goes

- **`src/render/textrows.c`** (done, step 2; portable): the size and row height,
  out of raster.c, so a program that asks for the row height does not
  link raster.c's `font_copy`. `text_set_size`, `text_width()`,
  `text_row_height()` become `text_set_size`, `text_width()`,
  `text_row_height()` (6 call sites in apps, splash.c, the tests);
  raster.c uses them.
- **`src/render/textcells.c`** (done, step 3; portable, host-tested): bake the
  font for a size, decode a slot, blank a slot, the `gfx_cells_t` setup.
- **`src/video/`**: video.c keeps the engine (line ring, core 1 loop,
  palette, blank, mode changes, guest, text rows) and calls a small text
  renderer interface (`video_text.h`: size, start, frame latch, line,
  update, recycle). Two implementations, each an OBJECT library so the
  link needs no group: **`video_raster.c`** (raster[]) and
  **`video_cells.c`**. `dvt_program(... TEXT cells)` picks one; raster is
  the default. The splash is out of video.c already (adn.23,
  `video_splash.c`): it asks the renderer for memory
  (`video_text_lend`). The raster lends its text rows; the cells renderer
  gives a static buffer of the logo's size (about 19 KB), which
  --gc-sections drops from programs that never show the logo (letni-pc).
- **`test/picture.c`** takes the same choice, and the harness gets a
  script command to draw through cells, so the terminal's and the
  TRS-80's set-up pictures can be drawn both ways (letni-pc is not in
  the harness: its set-up is the same bios-ui).

## Steps (a commit each)

1. gfx_cells: word layout, colors pointer, row_map, cursor_invert, bold
   pass; users and test_gfx updated (done).
2. textrows.c: the geometry out of raster.c, renamed (done).
3. textcells.c and its tests (done): every screen of test_raster's kind drawn
   both ways at 640, 720, 800 and 1024, **pixel-identical but for bold
   cells**; connectors joined, cursor, blink, reverse rows, underline.
4. The engine split, video_raster.c (no change for the terminal, TRS-80,
   keyview), video_cells.c; letni-pc on cells; the harness command
   (done). Measured 2026-12-23: letni-pc 17,584 -> 108,380 bytes free on
   the frankless, 25,736 -> 116,388 on the PSRAM Feather (90.6 KB); the
   raster programs 16-96 bytes less (the renderer calls). The harness's
   set-up pictures through cells differ from the raster's only on rows
   with bold text (128-286 pixels).
5. Figures: `__end__` on the frankless and both PSRAM Feathers,
   check_sram_only (core 1 roots in letni-pc's sram_check.txt: the
   renderer's line and frame), core 1 % on a full set-up screen at 1024
   and 720, the guide's memory page. Your hardware check (done,
   2026-12-23: the terminal, the TRS-80 and letni-pc look right; a mode
   change with the PC running hid set-up behind its picture, a bug of
   letni-pc's own since adn.5, fixed in 2f7b9c7).

Then adn.5's step 3 (LETNIPC_VRAM_SIZE to 160 KB) is its own ticket.

## Left for later

- The TRS-80 on cells: its logo then takes the cells renderer's static
  buffer (it has the SRAM to spare: user, 2026-12-22).
- 132 columns in the cells renderer: not needed by any guest program.
