#ifndef GFX_H
#define GFX_H

// Composers for a guest's video (bd c0e.4.2, c0e.4.3): an emulated
// machine's picture made line by line from its video memory, for the
// scanout engine (video.h's video_guest_t) to show. Portable C (no
// pico-sdk), host-tested. Design notes: docs/ideas/pc-video.md.
//
//   gfx_packed  packed pixels, 1, 2, 4 or 8 bits each (CGA 320x200x4 and
//               640x200x2, Tandy/PCjr 160x200x16, 320x200x16 and 640x200x4,
//               VGA mode 13h), with memory in 1, 2 or 4 banks taken by line
//               (CGA's two, Tandy's four)
//   gfx_cells   character cells: a character and an attribute per cell (PC
//               text modes), or a character alone (TRS-80), through a
//               character generator, with 8- or 9-pixel cells, blink and a
//               cursor
// Planar modes (EGA, VGA 16-color, mode X) are not here yet.
//
// Both run on core 1, once per output line: no const tables, no switch
// statements (GCC makes tables of them, which land in flash), and memory,
// font and colors in SRAM. Their state may change at any time from core 0
// (start address, colors, cursor): each line reads it as it is then, so a
// change mid-frame splits the picture there, as on the real hardware.
// Colors are RGB565, made by the emulator from its palette registers (EGA's
// attribute controller, VGA's DAC, Tandy's palette): switch the lut
// pointer, rather than write the table core 1 reads, for a clean change.

#include <stdbool.h>
#include <stdint.h>

// Where the guest's image goes in the output and how it is scaled.
typedef struct {
	uint16_t out_w, out_h; // the output's size (video_width, video_height)
	uint16_t x0, y0;       // the image's top-left corner in the output
	uint16_t w, h;         // the image in guest pixels and lines
	uint8_t xs, ys;        // output pixels per guest pixel, lines per guest line
	uint16_t border;       // the color around it
} gfx_place_t;

// The image (w x h guest pixels at xs x ys) centered in out_w x out_h,
// clipped to it.
void gfx_place_center(gfx_place_t *p, unsigned out_w, unsigned out_h, unsigned w, unsigned h, unsigned xs,
	unsigned ys);

typedef struct {
	gfx_place_t place;
	const uint8_t *mem;  // the guest's video memory (SRAM)
	uint32_t mem_mask;   // its size - 1, a power of two: addresses wrap
	uint32_t start;      // the first line's address (CRTC start address)
	uint16_t stride;     // bytes from a line to the next in its bank
	uint16_t bank_size;  // bytes between banks
	uint8_t bpp;         // 1, 2, 4 or 8; the leftmost pixel in the high bits
	uint8_t banks;       // 1, 2 or 4: line y in bank y % banks, row y / banks
	uint16_t split;      // from this guest line on, memory from address 0 again
	                     // (VGA line compare); place.h or more: none
	const uint16_t *lut; // 1 << bpp colors
} gfx_packed_t;

// Output line y (0 to place.out_h - 1) into px (place.out_w pixels, two a
// word): video_guest_t's line function, ctx a gfx_packed_t.
void gfx_packed_line(void *ctx, uint32_t *px, const uint32_t *prev, unsigned y);

typedef struct {
	gfx_place_t place;   // place.w = cols * cell_w, place.h = rows * font_rows
	const uint8_t *mem;  // the guest's video memory (SRAM)
	uint32_t mem_mask;   // its size - 1, a power of two
	uint32_t start;      // the first row's address
	uint16_t cols, rows;
	uint16_t stride;     // bytes from a text row to the next
	uint8_t cell_bytes;  // 2: character, attribute (PC); 1: character only
	uint8_t attr;        // cell_bytes 1: every cell's attribute
	// The character generator (SRAM): glyph g's row r at font[g * font_rows
	// + r], bit 0 the leftmost pixel (src/screen/font.h's order).
	const uint16_t *font;
	uint8_t font_rows;   // glyph rows, one guest line each (8, 14, 16, 24)
	uint8_t glyph_w;     // pixels a glyph row has (up to 16)
	uint8_t cell_w;      // pixels a cell is wide: glyph_w or more
	bool line_dup;       // VGA's ninth column: glyphs C0h-DFh carry their last
	                     // column on to the cell's edge (others get background)
	bool blink_attr;     // attribute bit 7 blinks the cell; false: bright background
	bool blink_hidden;   // blink phase (core 0 toggles it): blinking glyphs hidden
	int16_t cursor_row, cursor_col; // -1: no cursor
	uint8_t cursor_top, cursor_bottom; // glyph rows the cursor covers (inclusive)
	bool cursor_hidden;  // cursor blink phase
	const uint16_t *lut; // 16 colors: the attribute's low nibble foreground, high background
} gfx_cells_t;

// As gfx_packed_line, ctx a gfx_cells_t.
void gfx_cells_line(void *ctx, uint32_t *px, const uint32_t *prev, unsigned y);

#endif
