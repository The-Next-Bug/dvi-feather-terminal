# Idea: CGA, EGA, Tandy and VGA graphics at the output layer

Status: built (2026-12-23) as `src/gfx/gfx_vga.c` and `src/pc/pc_vga.c`: text,
CGA, EGA and VGA with mode X, but split screens and panning (bd adn.5.7) and
Tandy. What follows are the notes from before (2026-12-09), branch scanout. The goal for the x86
firmware's video is CGA, EGA, Tandy (TGA/PCjr) and perhaps VGA modes,
or as close as the output layer can come. This compares that goal with
bd c0e.4 (P4: scanout core, composers, overlay; children c0e.4.1-.5)
as filed on 2026-12-09. The tickets are deliberately left as they are;
this is the list to come back to. Background: `multi-firmware.md`.

## What frank-386 has

`../frank-386/drivers/vga/vga_hw.c` composes each line from the guest's
state: text, CGA 4-color and 2-color, EGA planar 16-color (320 and 640
wide), VGA mode 13h and mode X (unchained 256-color), an OSD that takes
over the whole screen, and the EGA 16-color palette loaded from the
attribute controller's registers. No Tandy video: its `tandy` setting is
the SN76489 sound only. Its HDMI path (`drivers/hdmi/hdmi_hstx.c`, from
our hstx_dvi.c) asks for each line as 320 bytes of two palette indices
and expands them through a palette. We take the idea, not the build
(user, 2026-12-07).

## What the c0e.4 tickets already cover

| Need | Ticket |
|---|---|
| CGA 320x200x4, 640x200x2, its two interleaved banks | c0e.4.2 packed-pixel |
| VGA mode 13h (320x200x256, packed) | c0e.4.2 (8 bpp) |
| MDA, CGA 40/80-column, EGA/VGA text | c0e.4.3 character-cell |
| SET-UP, status line, crash reports over the guest image | c0e.4.4 overlay |
| core 1's cost per line, measured | c0e.4.1 |

## Gaps

1. **Planar modes.** EGA's 16-color modes (320x200, 640x200,
   640x350), VGA 640x480x16 and mode X keep a pixel's bits in four
   planes. c0e.4.2 says "planar later", but no ticket holds it, and it
   is most of EGA. A planar composer (its own ticket) is needed.
2. **Tandy/PCjr memory layout.** 160x200x16, 320x200x16 and 640x200x4
   are packed pixels, so the packed composer can draw them, but their
   memory is four banks chosen by line % 4 (CGA: two, line % 2), and
   160-pixel modes need x4 horizontal scaling. The packed composer
   should take the bank count (and bank size) as parameters rather than
   hard-code CGA's two.
3. **Register state per line.** Split screens (line compare), smooth
   scrolling (start address, horizontal panning) and palette changes
   per line depend on the registers' values when each line is drawn.
   The composer interface should hand a line's state to the composer
   from the start rather than gain it later.
4. **Palette in its final form.** EGA maps 16 attribute registers onto
   64 colors, VGA adds the DAC (256 x 18 bits), Tandy has its own
   palette registers. The emulator should flatten those on core 0 into
   one ready lookup table (up to 256 RGB565 entries); the composer only
   indexes it. The engine's palette is already 256 entries
   (`PALETTE_SIZE`, `src/screen/palette.h`) and double-buffered.
   RGB565 drops the lowest bit of the DAC's 6-bit red and blue; the
   HSTX can take 8 bits a lane if that ever matters (twice the line
   buffer memory).
5. **Text-mode details** for c0e.4.3: VGA's 9-pixel cells (720x400,
   the ninth column copied for the line-drawing characters C0h-DFh),
   8x8, 8x14 and 8x16 fonts, the attribute bit as blink or bright
   background, the cursor's start and end lines.

## Outside c0e.4

- **Native PC timings**: c0e.5 (640x480, 720x400, ...). Until then
  everything fits 1024x600 at 1:1 or doubled, letterboxed: 640x480 and
  640x350 as they are, 320x200 x3 = 960x600.
- **Video memory**: core 1 never touches the PSRAM, so the guest's video
  memory must sit in SRAM (VGA's 256 KB leaves little else there): the
  x86 firmware's budget, not P4's.
- **Retrace (port 3DAh) timing**: the emulated CPU's idea of the beam,
  the machine runner's (c0e.7).
- Optional later: CGA composite artifact colors, the 160x100 16-color
  tweaked text mode.

## What c0e.4.1 must get right for all of this

The composers (c0e.4.2-.4 and a planar one) are additive: each can be
written, or widened as above, later without touching the others. The
engine's interface (c0e.4.1) is the part that is expensive to change
afterwards. Today (`src/video/video.c`) core 1 latches state once a
frame (`start_frame`), calls `raster_compose` for each line, takes
width and height from the terminal's raster (`raster_width`,
`RASTER_ACTIVE_HEIGHT`), and composes into a ring of 4 RGB565 buffers
whose pointer `next_line` gives the DMA. For the PC modes the split
should:

- **Call the composer per line with the line number**, and let it
  latch what it needs at that moment (start address, line compare,
  panning, palette), besides a per-frame hook (cursor blink, frame-level
  latches as now).
- **Take the active width and height from the mode, not the raster**,
  so c0e.5's timings and letterboxing need no engine change. The
  composer writes the whole output line, its borders included, so it
  owns scaling and centering.
- **Let a line repeat the previous one** without composing it again:
  `next_line` already returns a pointer, so a doubled line (320x200 at
  x2 or x3, 400-line text from 200 lines) can hand the DMA the same
  buffer. That halves or thirds core 1's work in the costly modes
  (planar 640 wide most of all), where a per-pixel budget of ~17-19
  cycles is tight.
- **Run the overlay after the composer on the same buffer**, for the
  rows it covers (c0e.4.4), so no guest composer knows about it.
- **Keep the palette generic**: a table of up to 256 entries chosen by
  the composer, not the terminal's.
- **List each composer as a root for check_sram_only**: it does not
  follow indirect calls (it reports them), so composers reached through
  a function pointer must be named in the program's `sram_check.txt`.
