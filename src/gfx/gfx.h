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
//   gfx_vga_text  a VGA's text modes straight from its four planes, as
//               its CRTC reads them: characters and attributes from planes
//               0 and 1, glyphs from the fonts in plane 2 (gfx_vga.c)
//   gfx_vga_packed  a VGA's CGA modes (04h-06h) and its 16-color planar
//               ones (EGA's 0Dh, 0Eh, 10h, VGA's 11h, 12h) and 256-color
//               ones (13h, mode X) from the same planes
//   gfx_vga     either of the two, as core 0 says: a VGA's whole picture
//
// The line functions run on core 1, once per output line: no const
// tables, no switch statements (GCC makes tables of them, which land in
// flash), and memory, font and colors in SRAM. Core 1 has about 10,000
// cycles a line (384 MHz, 1024x600), and the work per pixel is what
// costs, so core 0 does what it can ahead (bd c0e.4, measured on a Pico 2):
//   - gfx_packed_prepare turns the colors into a table of each guest
//     byte's finished output words, so core 1 only copies words; call it
//     when the colors or the scale change, into a second table for a
//     change without tearing;
//   - gfx_cells_refresh decodes the guest's text memory into a word per
//     cell (character, colors, blink applied), so core 1 only looks up a
//     glyph row and writes words; call it often (once a frame, or each
//     time round the main loop): what the guest wrote shows from then on.
// The rest of the state may change at any time from core 0 (start
// address, split, cursor): each line reads it as it is then, so a change
// mid-frame splits the picture there, as on the real hardware. Colors are
// RGB565, made by the emulator from its palette registers (EGA's
// attribute controller, VGA's DAC, Tandy's palette).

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
	const uint16_t *lut; // 1 << bpp colors (gfx_packed_prepare's source)
	// gfx_packed_prepare's: each byte value's output words (8 bpp: each
	// color in both halves of a word). NULL: none yet, lines are border.
	const uint32_t *volatile expand;
	uint8_t expand_words; // words a byte becomes; 0 (8 bpp): see above
} gfx_packed_t;

// The largest table gfx_packed_prepare makes, in words: 256 byte values of
// up to 12 words each (1 bpp at x3, 2 bpp at x3 or 4 bpp at x6 take 12,
// 6 and 6). Scales past that draw a pixel at a time, from lut.
#define GFX_EXPAND_MAX 12
#define GFX_EXPAND_TABLE_WORDS (256 * GFX_EXPAND_MAX)

// Core 0: build g's table in table (GFX_EXPAND_TABLE_WORDS words, SRAM)
// from g->lut, bpp and place.xs, then point g->expand at it. table must
// not be the one core 1 is reading (g->expand) unless a torn frame does
// not matter.
void gfx_packed_prepare(gfx_packed_t *g, uint32_t *table);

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
	// 256 words (SRAM) of gfx_cell_word, or NULL: what each character code
	// shows, its glyph of any number and its attribute, blink not (a
	// TRS-80's second character set and inverse video). cell_bytes is then
	// only the step from a cell to the next.
	const uint32_t *codes;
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
	bool cursor_invert;  // the cursor shows the cell inverted (a terminal's);
	                     // false: all foreground (a PC's)
	// The glyph row plus one that cells with GFX_CELL_UNDERLINE show all
	// foreground (VGA's underline, CR14h); 0: none.
	uint8_t underline_row;
	const uint16_t *lut; // 16 colors: the attribute's low nibble foreground, high background
	// gfx_cells_refresh's (cols x rows words, SRAM): gfx_cell_word's, blink
	// applied; a program's own decoding may add the GFX_CELL_ flags.
	uint32_t *decoded;
	// Text row r shows decoded row row_map[r] (a terminal's slots, which
	// scrolling rotates); NULL: decoded row r.
	const uint8_t *row_map;
	uint32_t colors[16]; // lut's colors in both halves of a word (refresh's)
	// The colors the words' fg and bg index (each in both halves of a
	// word, SRAM): any number up to 256. NULL: colors.
	const uint32_t *palette;
} gfx_cells_t;

// A cell in gfx_cells_t's decoded and codes: glyph g's offset in font
// (g x the glyph's rows, below GFX_CELL_OFFSET_LIMIT: 512 glyphs of 16
// rows), flags, and fg and bg as indices of the colors.
#define GFX_CELL_OFFSET_LIMIT (1u << 13)
#define GFX_CELL_DUP (1u << 13)       // VGA's ninth column (line_dup)
#define GFX_CELL_UNDERLINE (1u << 14) // underlined at underline_row
#define GFX_CELL_BOLD (1u << 15)      // emboldened: each pixel also to its right

static inline uint32_t gfx_cell_colors(unsigned glyph, unsigned font_rows, unsigned fg, unsigned bg) {
	return glyph * font_rows | (fg & 255) << 16 | (uint32_t)(bg & 255) << 24;
}

// As gfx_cell_colors, with a PC's attribute: fg its low nibble, bg its high.
static inline uint32_t gfx_cell_word(unsigned glyph, unsigned font_rows, unsigned attr) {
	return gfx_cell_colors(glyph, font_rows, attr & 15, attr >> 4 & 15);
}

// Core 0: decode the text memory (and lut) for core 1; see above.
void gfx_cells_refresh(gfx_cells_t *g);

// As gfx_packed_line, ctx a gfx_cells_t.
void gfx_cells_line(void *ctx, uint32_t *px, const uint32_t *prev, unsigned y);

// ---- A VGA's memory, line by line (gfx_vga.c)
//
// Its four planes are interleaved, a word an address (gfx_vga_text below). A
// line of the picture reads a run of addresses, at most GFX_VGA_WORDS, and is
// drawn from their words, wherever these are: gathered from the planes
// (gfx_vga_line, on a host), or fetched ahead from a memory core 1 may not
// read (gfx_stage.h, on the boards).
#define GFX_VGA_EARLY 8u // lines: gfx_vga_t's retraces
#define GFX_VGA_WORDS 161u // 1024 pixels' at 8 an address are 128; 640 at 4 (a Mac's 256 colors) 160; and one to pan

typedef struct {
	uint32_t at, bank; // the first address, and the bank bit in all of them
	uint32_t limit;    // addresses run on up to a multiple of it, then wrap
	uint32_t wrap;     // the mask they wrap by
	unsigned n;
} gfx_vga_run_t;

// Address i of a run.
static inline uint32_t gfx_vga_address(const gfx_vga_run_t *r, unsigned i) {
	return ((r->at + i) & r->wrap) | r->bank;
}

// How the CRTC and the attribute controller move an image besides its start
// address (bd adn.5.7). All 0: not at all.
typedef struct {
	uint16_t split;   // guest lines above a split screen, which shows the memory
	                  // from address 0 on (line compare + 1); 0: none
	uint8_t row;      // the line of the first row's characters shown first
	uint8_t pan;      // guest pixels to the left, less than an address has; the
	                  // only one that changes within an image
	uint8_t bytes;    // addresses the image is panned by, in its start already
	bool split_pans;  // the part below the split is panned too, by both
} gfx_vga_view_t;

// ---- gfx_vga_text: a VGA's text modes from its planes (gfx_vga.c)
//
// The planes interleaved as Tiny386's vga.c keeps them: address a's bytes
// of planes 0-3 in planes[a], plane 0 the low byte. Nothing is decoded
// ahead: core 1 reads a cell's character (plane 0) and attribute (plane 1)
// in one word, each line, as the card does. The fonts, plane 2's on the card,
// are packed copies (bd adn.30.7): core 1 would have to read all over the
// plane for a line. Core 0 sets the rest from the registers (any time: a
// change shows from the next line).
typedef struct {
	gfx_place_t place;      // w = cols x cell_w, h = rows x char_h
	const uint32_t *planes; // the VGA's memory: gfx_vga_line's only
	uint32_t mask;          // of a cell's address (a power of two less one)
	uint32_t start;         // the first row's first cell (CRTC start address)
	uint32_t stride;        // addresses from a row to the next
	gfx_vga_view_t view;
	// The fonts for attribute bit 3 clear and set, SRAM: 256 glyphs of
	// GFX_VGA_GLYPH_ROWS bytes, bit 7 the leftmost pixel.
	const uint8_t *font_a, *font_b;
	uint16_t cols, rows;    // rows 0: nothing shown (the border)
	uint8_t char_h;         // scan lines a row (1-32)
	uint8_t cell_w;         // 8, or 9 (the ninth column blank but in line_dup)
	bool line_dup;          // C0h-DFh repeat their eighth column in the ninth
	bool blink_attr;        // attribute bit 7 blinks (else bright background)
	bool blink_hidden;      // blinking cells now show their background
	bool cursor_hidden;     // the cursor's blink phase
	uint8_t underline_row;  // scan line + 1 underlined (x001 on x000), 0: none
	int16_t cursor_row, cursor_col; // -1: none
	int16_t split_cursor_row, split_cursor_col; // the same below a split
	uint8_t cursor_top, cursor_bottom; // its scan lines
	uint32_t colors[16];    // the attribute nibbles' colors, doubled RGB565
} gfx_vga_text_t;

// Rows a glyph takes in its font, and the font's bytes.
#define GFX_VGA_GLYPH_ROWS 32u
#define GFX_VGA_FONT_SIZE (256u * GFX_VGA_GLYPH_ROWS)

// As gfx_packed_line, ctx a gfx_vga_text_t.
void gfx_vga_text_line(void *ctx, uint32_t *px, const uint32_t *prev, unsigned y);

// ---- gfx_vga_packed: a VGA's graphics modes from its planes (gfx_vga.c)
//
// The same planes, eight pixels an address: 2 bits a pixel from plane 0's
// byte, then plane 1's (320x200x4), 1 bit from plane 0 (640x200x2), or a
// bit from each plane, plane 0's the lowest (EGA's and VGA's 16 colors).
// CGA's straight from four colors: a table of finished words, as
// gfx_packed_t's, would take 4 KB of SRAM and save core 1 little. The 16
// colors go through 1 KB of finished pixel pairs, or 640 pixels would take
// core 1 most of a line. At 8 bits a pixel (mode 13h and mode X alike) an
// address has four, a plane's byte each, plane 0's the first.
//
// Or, chunky, a Macintosh's: a line's bytes in order, four an address, the
// leftmost pixel in a byte's high bits, at 1, 2 or 4 bits a pixel through a
// table of pixel pairs (8 bits a pixel are the same either way).
typedef struct {
	gfx_place_t place;      // w = cols x 8 pixels (8 bpp: 4; chunky: 32 / bpp), h the lines
	const uint32_t *planes; // the VGA's memory: gfx_vga_line's only
	uint32_t mask;          // of an address (a power of two less one)
	uint32_t start;         // the first line's address (CRTC start address)
	uint32_t stride;        // addresses from a character row to the next
	gfx_vga_view_t view;
	uint32_t bank;          // the address bit that the scan line's bit 0
	                        // replaces (CGA's two banks); 0: none
	uint16_t cols;          // addresses a line; 0: nothing shown (the border)
	uint8_t char_h;         // lines a character row (CGA: 2, one of each bank)
	uint8_t bpp;            // 1, 2, 4 or 8
	bool chunky;            // bpp 1, 2 or 4 as a Macintosh has them; place.xs 1
	bool pairs_made;        // pairs are of colors (gfx_vga_packed_colors)
	uint32_t colors[16];    // the pixel values' colors, doubled RGB565
	// bpp 4: two pixels' output word, by their bits: plane p's at 2p, the
	// left pixel's the higher (gfx_vga_packed_colors); bpp 8: the 256
	// colors, doubled (gfx_vga_packed_color)
	uint32_t pairs[256];
} gfx_vga_packed_t;

// Core 0: g->colors, and g->pairs from them if they changed. A frame being
// drawn meanwhile shows some of each.
void gfx_vga_packed_colors(gfx_vga_packed_t *g, const uint32_t colors[16]);

// Core 0, chunky: g->pairs for g->bpp from its 1 << bpp colors (RGB565), two
// pixels' output word by their bits, the left one's the higher; bpp 8: doubled.
void gfx_vga_packed_chunky(gfx_vga_packed_t *g, const uint16_t *colors);

// Core 0, bpp 8: pixel value v's color, doubled RGB565.
void gfx_vga_packed_color(gfx_vga_packed_t *g, uint8_t v, uint32_t color);

// As gfx_packed_line, ctx a gfx_vga_packed_t.
void gfx_vga_packed_line(void *ctx, uint32_t *px, const uint32_t *prev, unsigned y);

// A VGA's picture, whichever kind its mode is.
typedef struct {
	volatile bool packed_shown; // packed; else text
	gfx_vga_text_t text;
	gfx_vga_packed_t packed;
	// The CRTC's start address changes between images only, as on the card:
	// core 0 sets next_start, and core 1 takes it for both just before the
	// image's first line. Programs wait for the retrace to begin, set the
	// address of the page just drawn and draw in the other at once: so the
	// retrace is to begin as an image ends (core 1 counts retraces), and an
	// address set in it is still for the next image. next_view goes with it.
	volatile uint32_t next_start;
	volatile gfx_vga_view_t next_view;
	// The output's last lines that something else draws (the status line): an
	// image reaching into them ends above them, and those left to draw here
	// (below a status line that ends early) are border (bd bgk).
	uint16_t covered;
	volatile uint32_t ended; // images whose last line has been drawn
	// Images whose retrace is to begin: as they end, but GFX_VGA_EARLY lines
	// before if the next one follows at once, so that what a program sets in
	// the retrace is there when it begins (bd ctn). Its pan waits until then.
	volatile uint32_t retraces;
	bool retraced; // core 1's: this image's is counted
	volatile uint32_t begun; // images whose start address has been taken
	uint16_t last_y;         // core 1's: the line drawn last,
	bool drawing;            // begun and not ended
} gfx_vga_t;

// Lines before the image's first that its start address is taken (or at the
// top, unless gfx_vga_begin came first): time to fetch the first ones
// (gfx_stage.h).
#define GFX_VGA_LEAD 8u

// As gfx_packed_line, ctx a gfx_vga_t; every line of a frame in order.
void gfx_vga_line(void *ctx, uint32_t *px, const uint32_t *prev, unsigned y);

// Its parts, for a user with words of its own. Core 1's, once a line:
// gfx_vga_enter before it (it may begin an image), gfx_vga_draw, and
// gfx_vga_leave after it (it may end one).
void gfx_vga_enter(gfx_vga_t *g, unsigned y);
void gfx_vga_leave(gfx_vga_t *g, unsigned y);
// words: those of gfx_vga_run's addresses for y's guest line. NULL: not there,
// and prev is shown again, or the border without one.
void gfx_vga_draw(const gfx_vga_t *g, const uint32_t *words, uint32_t *px, const uint32_t *prev, unsigned y);
// Begin the next image between two frames, for one that starts too near the
// top. Nothing if one is begun.
void gfx_vga_begin(gfx_vga_t *g);

// Whether line y is one of the covered: then it is drawn, as border.
bool gfx_vga_covered(const gfx_vga_t *g, uint32_t *px, unsigned y);

const gfx_place_t *gfx_vga_place(const gfx_vga_t *g);
// What guest line gy reads. Returns how many lines from it on read the same;
// 0: it reads nothing.
unsigned gfx_vga_run(const gfx_vga_t *g, unsigned gy, gfx_vga_run_t *run);

#endif
