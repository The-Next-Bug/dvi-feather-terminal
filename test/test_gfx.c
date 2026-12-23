#include <string.h>

#include "gfx.h"
#include "test.h"

#define OUT_W 1024
#define OUT_H 600
#define BORDER 0x0bad

static uint32_t line[OUT_W / 2];
static uint16_t *const px = (uint16_t *)(void *)line;
static uint8_t mem[0x10000];
static uint16_t lut[256];

// Color i is 0x100 + i: never the border, never the sentinel.
static void lut_init(void) {
	for (unsigned i = 0; i < 256; ++i) {
		lut[i] = (uint16_t)(0x100 + i);
	}
}

static void sentinel(void) {
	memset(line, 0xa5, sizeof line);
}

// The table and the decoded cells core 0 makes; the tests make them
// before every line, as a program does when anything changed.
static uint32_t table[GFX_EXPAND_TABLE_WORDS];
static uint32_t decoded[80 * 25];

static void packed_line(gfx_packed_t *g, const uint32_t *prev, unsigned y) {
	gfx_packed_prepare(g, table);
	gfx_packed_line(g, line, prev, y);
}

static void cells_line(gfx_cells_t *g, unsigned y) {
	gfx_cells_refresh(g);
	gfx_cells_line(g, line, NULL, y);
}

static bool all_written(void) {
	for (unsigned x = 0; x < OUT_W; ++x) {
		if (px[x] == 0xa5a5) {
			return false;
		}
	}
	return true;
}

static void test_place_center(void) {
	gfx_place_t p;
	gfx_place_center(&p, OUT_W, OUT_H, 320, 200, 3, 3);
	CHECK_EQ(p.x0, 32);
	CHECK_EQ(p.y0, 0);
	gfx_place_center(&p, OUT_W, OUT_H, 720, 400, 1, 1);
	CHECK_EQ(p.x0, 152);
	CHECK_EQ(p.y0, 100);
	// Too wide: clipped, the image from the left edge.
	gfx_place_center(&p, 800, OUT_H, 640, 200, 2, 3);
	CHECK_EQ(p.x0, 0);
	CHECK_EQ(p.xs, 2);
}

static gfx_packed_t cga(void) {
	gfx_packed_t g = {0};
	gfx_place_center(&g.place, OUT_W, OUT_H, 320, 200, 3, 3);
	g.place.border = BORDER;
	g.mem = mem;
	g.mem_mask = 0x3fff;
	g.stride = 80;
	g.bank_size = 0x2000;
	g.bpp = 2;
	g.banks = 2;
	g.split = 0xffff;
	g.lut = lut;
	return g;
}

// CGA 320x200x4: even lines from 0000h, odd from 2000h, 80 bytes a line,
// four pixels a byte, the leftmost in the high bits; each 3 x 3.
static void test_packed_cga_banks(void) {
	lut_init();
	memset(mem, 0, sizeof mem);
	mem[0] = 0x1b;          // line 0: pixels 0 1 2 3
	mem[0x2000] = 0xe4;     // line 1: 3 2 1 0
	mem[80] = 0xff;         // line 2: 3 3 3 3
	gfx_packed_t g = cga();
	sentinel();
	packed_line(&g, NULL, 0);
	CHECK(all_written());
	CHECK_EQ(px[31], BORDER);
	for (unsigned i = 0; i < 4; ++i) {
		for (unsigned s = 0; s < 3; ++s) {
			CHECK_EQ(px[32 + i * 3 + s], 0x100 + i);
		}
	}
	CHECK_EQ(px[32 + 12], 0x100);
	CHECK_EQ(px[32 + 959], 0x100);
	CHECK_EQ(px[32 + 960], BORDER);
	sentinel();
	packed_line(&g, NULL, 3); // guest line 1
	CHECK_EQ(px[32], 0x103);
	CHECK_EQ(px[32 + 9], 0x100);
	sentinel();
	packed_line(&g, NULL, 7); // guest line 2, its second output line
	CHECK_EQ(px[32 + 9], 0x103);
}

// A repeated line is a copy of prev; without prev it is drawn.
static void test_packed_repeat(void) {
	lut_init();
	memset(mem, 0, sizeof mem);
	gfx_packed_t g = cga();
	static uint32_t prev[OUT_W / 2];
	for (unsigned i = 0; i < OUT_W / 2; ++i) {
		prev[i] = 0x12345678;
	}
	sentinel();
	packed_line(&g, prev, 1);
	CHECK_EQ(line[100], 0x12345678);
	sentinel();
	packed_line(&g, prev, 3); // a new guest line: drawn
	CHECK_EQ(px[100], 0x100);
	sentinel();
	packed_line(&g, NULL, 1);
	CHECK_EQ(px[100], 0x100);
}

// Tandy 160x200x16: four banks of 2000h, 80 bytes a line, two pixels a
// byte, each pixel 6 wide.
static void test_packed_tandy(void) {
	lut_init();
	memset(mem, 0, sizeof mem);
	mem[0x6000 + 80] = 0x9c; // guest line 7: bank 3, row 1
	gfx_packed_t g = {0};
	gfx_place_center(&g.place, OUT_W, OUT_H, 160, 200, 6, 3);
	g.place.border = BORDER;
	g.mem = mem;
	g.mem_mask = 0x7fff;
	g.stride = 80;
	g.bank_size = 0x2000;
	g.bpp = 4;
	g.banks = 4;
	g.split = 0xffff;
	g.lut = lut;
	sentinel();
	packed_line(&g, NULL, 7 * 3);
	CHECK(all_written());
	CHECK_EQ(px[32], 0x109);
	CHECK_EQ(px[32 + 5], 0x109);
	CHECK_EQ(px[32 + 6], 0x10c);
	CHECK_EQ(px[32 + 12], 0x100);
}

// VGA mode 13h: a byte a pixel; the start address wraps in the memory;
// line compare starts memory at 0 again.
static void test_packed_8bpp_start_split(void) {
	lut_init();
	memset(mem, 0, sizeof mem);
	mem[0xffff] = 0x42;
	mem[0] = 0x43;
	mem[320] = 0x44;
	gfx_packed_t g = {0};
	gfx_place_center(&g.place, OUT_W, OUT_H, 320, 200, 3, 3);
	g.place.border = BORDER;
	g.mem = mem;
	g.mem_mask = 0xffff;
	g.stride = 320;
	g.bpp = 8;
	g.banks = 1;
	g.start = 0xffff;
	g.split = 100;
	g.lut = lut;
	sentinel();
	packed_line(&g, NULL, 0);
	CHECK(all_written());
	CHECK_EQ(px[32], 0x142);
	CHECK_EQ(px[35], 0x143);
	sentinel();
	packed_line(&g, NULL, 101 * 3); // guest line 101: split line 1
	CHECK_EQ(px[32], 0x144);
}

// Lines above and below the image are border; so is a clipped edge.
static void test_packed_border_and_clip(void) {
	lut_init();
	memset(mem, 0x55, sizeof mem);
	gfx_packed_t g = cga();
	gfx_place_center(&g.place, OUT_W, OUT_H, 320, 200, 2, 2); // 640x400 at y 100
	g.place.border = BORDER;
	sentinel();
	packed_line(&g, NULL, 99);
	CHECK(all_written());
	CHECK_EQ(px[500], BORDER);
	sentinel();
	packed_line(&g, NULL, 500);
	CHECK_EQ(px[500], BORDER);
	sentinel();
	packed_line(&g, NULL, 100);
	CHECK_EQ(px[500], 0x101);
	// 640 pixels doubled in 800: the first 400 shown, the edge reached.
	gfx_place_center(&g.place, 800, OUT_H, 640, 200, 2, 3);
	g.bpp = 1;
	sentinel();
	packed_line(&g, NULL, 0);
	for (unsigned x = 0; x < 800; ++x) {
		CHECK(px[x] == 0x100 || px[x] == 0x101);
	}
	CHECK_EQ(px[800], 0xa5a5);
}

// Every depth and scale widens each pixel to xs output pixels, whatever
// path it takes (the table, word pairs, a pixel at a time), and fills the
// rest; an odd width ends part way through a byte.
static void test_packed_scales(void) {
	lut_init();
	for (unsigned i = 0; i < 0x10000; ++i) {
		mem[i] = (uint8_t)(i * 7 + 3);
	}
	for (unsigned bpp = 1; bpp <= 8; bpp *= 2) {
		for (unsigned xs = 1; xs <= 6; ++xs) {
			for (unsigned w = 159; w <= 160; ++w) {
				gfx_packed_t g = {0};
				gfx_place_center(&g.place, OUT_W, OUT_H, w, 200, xs, 3);
				g.place.border = BORDER;
				g.mem = mem;
				g.mem_mask = 0xffff;
				g.stride = 320;
				g.bpp = (uint8_t)bpp;
				g.banks = 1;
				g.split = 0xffff;
				g.lut = lut;
				CHECK_EQ(g.place.x0 & 1, 0);
				sentinel();
				packed_line(&g, NULL, 0);
				CHECK(all_written());
				unsigned x0 = g.place.x0, per = 8 / bpp;
				for (unsigned i = 0; i < w; ++i) {
					unsigned b = mem[i / per], sh = 8 - bpp * (i % per + 1);
					unsigned want = 0x100 + (b >> sh & ((1u << bpp) - 1));
					for (unsigned s = 0; s < xs; ++s) {
						CHECK_EQ(px[x0 + i * xs + s], want);
					}
				}
				CHECK_EQ(px[x0 + w * xs], BORDER);
				CHECK_EQ(px[x0 - 1], BORDER);
			}
		}
	}
}

// Without a table yet (gfx_packed_prepare not called) the line is border.
static void test_packed_no_table(void) {
	gfx_packed_t g = cga();
	g.place.border = BORDER;
	sentinel();
	gfx_packed_line(&g, line, NULL, 0);
	CHECK(all_written());
	CHECK_EQ(px[500], BORDER);
}

// A line that runs past the end of the memory wraps to its start.
static void test_packed_wrap(void) {
	lut_init();
	memset(mem, 0, sizeof mem);
	mem[0x3fff] = 0x40; // the line's first byte: pixel 0 in color 1
	mem[0] = 0xc0;      // its second: pixel 4 in color 3
	gfx_packed_t g = cga();
	g.start = 0x3fff;
	sentinel();
	packed_line(&g, NULL, 0);
	CHECK_EQ(px[32], 0x101);
	CHECK_EQ(px[32 + 3], 0x100);
	CHECK_EQ(px[32 + 12], 0x103);
}

// Text cells at every scale and width path: 8 (pairs), 9 (one at a time),
// doubled.
static void test_cells_paths(void);

// An 8x2 test font: glyph g's row 0 is g's bit pattern (bit 0 leftmost),
// row 1 all set.
static uint16_t font[256 * 2];

static gfx_cells_t text_mode(void) {
	for (unsigned c = 0; c < 256; ++c) {
		font[c * 2] = (uint16_t)c;
		font[c * 2 + 1] = 0xff;
	}
	gfx_cells_t g = {0};
	gfx_place_center(&g.place, OUT_W, OUT_H, 80 * 9, 25 * 2, 1, 1);
	g.place.border = BORDER;
	g.mem = mem;
	g.mem_mask = 0x7fff;
	g.cols = 80;
	g.rows = 25;
	g.stride = 160;
	g.cell_bytes = 2;
	g.font = font;
	g.font_rows = 2;
	g.glyph_w = 8;
	g.cell_w = 9;
	g.line_dup = true;
	g.blink_attr = true;
	g.cursor_row = -1;
	g.cursor_col = -1;
	g.lut = lut;
	g.decoded = decoded;
	return g;
}

static void test_cells_attributes(void) {
	lut_init();
	memset(mem, 0, sizeof mem);
	gfx_cells_t g = text_mode();
	mem[0] = 0x81;  // pixel 0 and 7
	mem[1] = 0x1e;  // fg 14, bg 1
	mem[2] = 0xc1;  // line drawing: pixel 0, 6, 7, and 8 carried on
	mem[3] = 0x07;
	mem[4] = 0x41;  // not line drawing: the ninth pixel background
	mem[5] = 0x07;
	unsigned x0 = g.place.x0, y0 = g.place.y0;
	sentinel();
	cells_line(&g, y0);
	CHECK(all_written());
	CHECK_EQ(px[x0], 0x10e);
	CHECK_EQ(px[x0 + 1], 0x101);
	CHECK_EQ(px[x0 + 7], 0x10e);
	CHECK_EQ(px[x0 + 8], 0x101); // the ninth column
	CHECK_EQ(px[x0 + 9 + 7], 0x107);
	CHECK_EQ(px[x0 + 9 + 8], 0x107);
	CHECK_EQ(px[x0 + 18 + 6], 0x107);
	CHECK_EQ(px[x0 + 18 + 8], 0x100);
	CHECK_EQ(px[x0 - 1], BORDER);
	CHECK_EQ(px[x0 + 720], BORDER);
}

static void test_cells_blink_and_cursor(void) {
	lut_init();
	memset(mem, 0, sizeof mem);
	gfx_cells_t g = text_mode();
	mem[160] = 0x01;  // row 1, column 0
	mem[161] = 0x9f;  // blinks; background 1 (bit 7 is blink, not bright)
	unsigned x0 = g.place.x0, y = g.place.y0 + 2;
	sentinel();
	cells_line(&g, y);
	CHECK_EQ(px[x0], 0x10f);
	CHECK_EQ(px[x0 + 1], 0x101);
	g.blink_hidden = true;
	sentinel();
	cells_line(&g, y);
	CHECK_EQ(px[x0], 0x101);
	g.blink_attr = false; // bit 7: bright background 9, no blink
	sentinel();
	cells_line(&g, y);
	CHECK_EQ(px[x0], 0x10f);
	CHECK_EQ(px[x0 + 1], 0x109);
	// The cursor on row 1, column 1, glyph row 1 only: all foreground.
	g.cursor_row = 1;
	g.cursor_col = 1;
	g.cursor_top = 1;
	g.cursor_bottom = 1;
	mem[163] = 0x07;
	sentinel();
	cells_line(&g, y);
	CHECK_EQ(px[x0 + 9 + 3], 0x100);
	sentinel();
	cells_line(&g, y + 1);
	for (unsigned i = 0; i < 9; ++i) {
		CHECK_EQ(px[x0 + 9 + i], 0x107);
	}
	g.cursor_hidden = true;
	sentinel();
	cells_line(&g, y + 1);
	CHECK_EQ(px[x0 + 9 + 8], 0x100); // row 1 of glyph 0: 8 pixels, the ninth background
}

// One byte a cell (TRS-80): every cell in the given attribute.
static void test_cells_char_only(void) {
	lut_init();
	memset(mem, 0, sizeof mem);
	gfx_cells_t g = text_mode();
	g.cell_bytes = 1;
	g.attr = 0x0a;
	g.stride = 64;
	g.cols = 64;
	g.cell_w = 8;
	g.line_dup = false;
	gfx_place_center(&g.place, OUT_W, OUT_H, 64 * 8, 16 * 2, 2, 3);
	g.place.border = BORDER;
	mem[1] = 0x03;
	unsigned x0 = g.place.x0;
	sentinel();
	cells_line(&g, g.place.y0);
	CHECK(all_written());
	CHECK_EQ(px[x0 + 16], 0x10a);
	CHECK_EQ(px[x0 + 19], 0x10a);
	CHECK_EQ(px[x0 + 20], 0x100);
}

// A table of what each code shows: another glyph, other colors; every other
// byte a cell.
static void test_cells_codes(void) {
	lut_init();
	memset(mem, 0, sizeof mem);
	gfx_cells_t g = text_mode();
	static uint32_t codes[256];
	codes[0x05] = gfx_cell_word(0x81, 2, 0x0a);
	codes[0xfe] = gfx_cell_word(0x01, 2, 0xa0); // inverse
	g.codes = codes;
	g.cell_w = 8;
	g.stride = 80;
	g.cols = 40;
	g.line_dup = false;
	mem[0] = 0x05;
	mem[1] = 0xfe; // skipped
	mem[2] = 0xfe;
	sentinel();
	cells_line(&g, g.place.y0);
	unsigned x0 = g.place.x0;
	CHECK_EQ(px[x0], 0x10a);
	CHECK_EQ(px[x0 + 1], 0x100);
	CHECK_EQ(px[x0 + 7], 0x10a);
	CHECK_EQ(px[x0 + 8], 0x100);
	CHECK_EQ(px[x0 + 9], 0x10a);
}

static void test_cells_paths(void) {
	lut_init();
	memset(mem, 0, sizeof mem);
	for (unsigned c = 0; c < 80; ++c) {
		mem[c * 2] = (uint8_t)(c * 37);
		mem[c * 2 + 1] = (uint8_t)(c * 13);
	}
	for (unsigned cw = 8; cw <= 9; ++cw) {
		for (unsigned xs = 1; xs <= 4; ++xs) {
			gfx_cells_t g = text_mode();
			g.cell_w = (uint8_t)cw;
			g.line_dup = false;
			gfx_place_center(&g.place, OUT_W, OUT_H, 80 * cw, 50, xs, 1);
			g.place.border = BORDER;
			unsigned n = OUT_W / (cw * xs) < 80 ? OUT_W / (cw * xs) : 80;
			sentinel();
			cells_line(&g, g.place.y0);
			CHECK(all_written());
			unsigned x0 = g.place.x0;
			for (unsigned c = 0; c < n; ++c) {
				unsigned ch = (uint8_t)(c * 37), at = (uint8_t)(c * 13);
				for (unsigned x = 0; x < cw; ++x) {
					bool on = x < 8 && (ch >> x & 1);
					unsigned want = 0x100 + (on ? at & 15 : at >> 4 & 7);
					for (unsigned s = 0; s < xs; ++s) {
						CHECK_EQ(px[x0 + (c * cw + x) * xs + s], want);
					}
				}
			}
		}
	}
}

// The shell's use (bd adn.20): words made by the program, not refresh;
// colors from a 256-entry table; rows through row_map; bold cells and an
// inverted cursor. 10-pixel cells of an 8-pixel glyph.
static void test_cells_own_words(void) {
	static uint32_t palette[256];
	for (unsigned i = 0; i < 256; ++i) {
		palette[i] = (0x200u + i) * 0x10001u;
	}
	static const uint8_t map[25] = {3, 0, 1, 2}; // text row 0 shows decoded row 3
	gfx_cells_t g = text_mode();
	g.cell_w = 10;
	g.line_dup = false;
	g.blink_attr = false;
	g.palette = palette;
	g.row_map = map;
	gfx_place_center(&g.place, OUT_W, OUT_H, 80 * 10, 25 * 2, 1, 1);
	g.place.border = BORDER;
	memset(decoded, 0, sizeof decoded);
	decoded[3 * 80 + 0] = gfx_cell_colors(0x01, 2, 200, 17);                 // pixel 0
	decoded[3 * 80 + 1] = gfx_cell_colors(0x81, 2, 201, 18) | GFX_CELL_BOLD; // pixels 0, 7 -> 0, 1, 7, 8
	decoded[3 * 80 + 2] = gfx_cell_colors(0x05, 2, 202, 19);                 // pixels 0, 2
	unsigned x0 = g.place.x0, y = g.place.y0;
	sentinel();
	gfx_cells_line(&g, line, NULL, y);
	CHECK(all_written());
	CHECK_EQ(px[x0], 0x200 + 200);
	CHECK_EQ(px[x0 + 1], 0x200 + 17);
	// Not in bold_rows: the bold flag is not looked at.
	CHECK_EQ(px[x0 + 10 + 1], 0x200 + 18);
	g.bold_rows = 1u << 3;
	sentinel();
	gfx_cells_line(&g, line, NULL, y);
	CHECK_EQ(px[x0 + 10 + 0], 0x200 + 201);
	CHECK_EQ(px[x0 + 10 + 1], 0x200 + 201);
	CHECK_EQ(px[x0 + 10 + 2], 0x200 + 18);
	CHECK_EQ(px[x0 + 10 + 7], 0x200 + 201);
	CHECK_EQ(px[x0 + 10 + 8], 0x200 + 201);
	CHECK_EQ(px[x0 + 10 + 9], 0x200 + 18);
	CHECK_EQ(px[x0 + 20 + 1], 0x200 + 19); // the next cell untouched
	// The cursor on the bold cell, inverted: bold bits background.
	g.cursor_row = 0;
	g.cursor_col = 1;
	g.cursor_top = 0;
	g.cursor_bottom = 1;
	g.cursor_invert = true;
	sentinel();
	gfx_cells_line(&g, line, NULL, y);
	CHECK_EQ(px[x0 + 10 + 0], 0x200 + 18);
	CHECK_EQ(px[x0 + 10 + 1], 0x200 + 18);
	CHECK_EQ(px[x0 + 10 + 2], 0x200 + 201);
	CHECK_EQ(px[x0 + 10 + 9], 0x200 + 201);
	CHECK_EQ(px[x0 + 20 + 0], 0x200 + 202);
	// Text row 1 shows decoded row 0: blank cells in color 0.
	sentinel();
	gfx_cells_line(&g, line, NULL, y + 2);
	CHECK_EQ(px[x0 + 5], 0x200);
}

int main(void) {
	RUN(test_place_center);
	RUN(test_packed_cga_banks);
	RUN(test_packed_repeat);
	RUN(test_packed_tandy);
	RUN(test_packed_8bpp_start_split);
	RUN(test_packed_border_and_clip);
	RUN(test_packed_scales);
	RUN(test_packed_no_table);
	RUN(test_packed_wrap);
	RUN(test_cells_codes);
	RUN(test_cells_paths);
	RUN(test_cells_attributes);
	RUN(test_cells_blink_and_cursor);
	RUN(test_cells_char_only);
	RUN(test_cells_own_words);
	return tests_done();
}
