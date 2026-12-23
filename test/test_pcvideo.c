// letni-pc's video tests (bd adn.18): the guest in test/pcvideo, which a
// person runs on a board (VIDTEST.IMG), run here through SeaBIOS and its
// VGA BIOS. As each screen comes up (its number at the POST port) its
// memory is compared with what the screen should hold, worked out here
// again, and the picture core 1 draws with that memory in the mode's
// colors, at several output sizes. A mode the renderer does not draw yet
// must be black: its memory is checked all the same, and when its picture
// comes (bd adn.5.4) its `drawn` below turns true.

#include <stdio.h>
#include <string.h>

#include "gfx.h"
#include "pc.h"
#include "pc_host.h"
#include "test.h"

#define CODE_MENU 0xf0
#define CODE_SUMMARY 0xf1

enum { KEY_1 = 0x1e, KEY_A = 0x04, KEY_N = 0x11, KEY_Y = 0x1c, KEY_ESC = 0x29, KEY_BACKSPACE = 0x2a };

enum { TEXT, CGA, PLANAR, PACKED };

typedef struct {
	uint8_t mode, kind, bpp, char_h;
	uint16_t w, h;
	bool drawn;
} pc_mode_t;

static const pc_mode_t modes[] = {
	{0x00, TEXT, 0, 16, 40, 25, true},
	{0x01, TEXT, 0, 16, 40, 25, true},
	{0x02, TEXT, 0, 16, 80, 25, true},
	{0x03, TEXT, 0, 16, 80, 25, true},
	{0x07, TEXT, 0, 16, 80, 25, true},
	{0x04, CGA, 2, 8, 320, 200, true},
	{0x05, CGA, 2, 8, 320, 200, true},
	{0x06, CGA, 1, 8, 640, 200, true},
	{0x0d, PLANAR, 4, 8, 320, 200, true},
	{0x0e, PLANAR, 4, 8, 640, 200, true},
	{0x0f, PLANAR, 4, 14, 640, 350, true}, // plane 0 alone, as SeaBIOS sets it
	{0x10, PLANAR, 4, 14, 640, 350, true},
	{0x11, PLANAR, 4, 16, 640, 480, true},
	{0x12, PLANAR, 4, 16, 640, 480, true},
	{0x13, PACKED, 8, 8, 320, 200, false},
};

static const pc_mode_t *mode_of(uint8_t mode) {
	const pc_mode_t *m = modes;
	while (m->mode != mode) {
		++m;
	}
	return m;
}

typedef enum { RAM, PAGES, CHARSET, ATTRIBUTES, COLORS, GRID, PALETTE, RAMPS, PURITY } kind_t;

// A CGA palette screen's arg: the color set, and CGA_DIM.
enum { CGA_GREEN, CGA_CYAN, CGA_CYAN_RED, CGA_DIM = 4 };

// The guest's screens[], in its order: a screen's code is its place here
// plus one. group: the menu's number.
typedef struct {
	uint8_t group, mode;
	kind_t kind;
	uint8_t arg;
} screen_t;

static const screen_t screens[] = {
	{1, 0x03, RAM, 0},
	{2, 0x03, PAGES, 0},
	{3, 0x00, CHARSET, 0}, {3, 0x01, CHARSET, 0}, {3, 0x02, CHARSET, 0}, {3, 0x03, CHARSET, 0},
	{3, 0x07, CHARSET, 0},
	{4, 0x00, ATTRIBUTES, 0}, {4, 0x01, ATTRIBUTES, 0}, {4, 0x02, ATTRIBUTES, 0}, {4, 0x03, ATTRIBUTES, 0},
	{4, 0x07, ATTRIBUTES, 0},
	{5, 0x01, COLORS, 0}, {5, 0x03, COLORS, 0},
	{6, 0x04, GRID, 0}, {6, 0x05, GRID, 0}, {6, 0x06, GRID, 0}, {6, 0x0d, GRID, 0}, {6, 0x0e, GRID, 0},
	{6, 0x0f, GRID, 0}, {6, 0x10, GRID, 0}, {6, 0x11, GRID, 0}, {6, 0x12, GRID, 0}, {6, 0x13, GRID, 0},
	{7, 0x04, PALETTE, CGA_CYAN}, {7, 0x04, PALETTE, CGA_GREEN}, {7, 0x05, PALETTE, CGA_CYAN_RED},
	{7, 0x04, PALETTE, CGA_CYAN | CGA_DIM}, {7, 0x04, PALETTE, CGA_GREEN | CGA_DIM},
	{7, 0x05, PALETTE, CGA_CYAN_RED | CGA_DIM}, {7, 0x0d, PALETTE, 0}, {7, 0x0e, PALETTE, 0},
	{7, 0x10, PALETTE, 0}, {7, 0x12, PALETTE, 0}, {7, 0x13, PALETTE, 0}, {7, 0x13, RAMPS, 0},
	{8, 0x03, PURITY, 1}, {8, 0x03, PURITY, 2}, {8, 0x03, PURITY, 4}, {8, 0x03, PURITY, 7},
};
#define SCREENS (sizeof screens / sizeof screens[0])

// The outputs looked at: the lines at the bottom are the status line's.
static const struct {
	uint16_t w, h, bottom;
} outputs[] = {{800, 600, 24}, {640, 480, 19}, {1024, 600, 24}};
#define OUTPUTS (sizeof outputs / sizeof outputs[0])

// Run until the guest says code; what it was doing if it never does.
static bool wait_code(uint8_t code) {
	const uint64_t end = pc_now_us + 60000000u;
	while (pc_post_code() != code) {
		if (pc_now_us > end) {
			pc_screen(pc_text);
			fprintf(stderr, "no code %02x, still %02x:\n%s", code, pc_post_code(), pc_text);
			CHECK(!"the guest's code");
			return false;
		}
		pc_run(10000);
		if (pc_halted()) {
			pc_now_us += 500;
		}
	}
	return true;
}

static bool boot(uint32_t vram_size) {
	if (!pc_card_image(PC_VIDTEST_IMG, "VIDTEST")) {
		CHECK(!"VIDTEST.IMG");
		return false;
	}
	pc_start_vram(0, vram_size);
	return wait_code(CODE_MENU);
}

// ---- what a screen should be

static uint16_t rgb(unsigned r, unsigned g, unsigned b) { // the DAC's 0-63 as RGB565
	return (uint16_t)((r >> 1) << 11 | g << 5 | b >> 1);
}

// The sixteen colors of a CGA, an EGA and a VGA.
static uint16_t sixteen(unsigned c) {
	const unsigned low = c & 8 ? 0x15 : 0, on = c & 8 ? 0x3f : 0x2a;
	return c == 6 ? rgb(0x2a, 0x15, 0) : rgb(c & 4 ? on : low, c & 2 ? on : low, c & 1 ? on : low);
}

// Pixel value v's color on screen s. known false: not worked out here (most
// of 13h's 256 defaults).
static uint16_t color_of(const screen_t *s, unsigned v, bool *known) {
	*known = true;
	switch (s->mode) {
	case 0x04:
	case 0x05: {
		// The default in both, as on a VGA: bright cyan, magenta, white.
		static const uint8_t sets[3][4] = {{0, 2, 4, 6}, {0, 3, 5, 7}, {0, 3, 4, 7}};
		const unsigned set = s->kind == PALETTE ? s->arg : CGA_CYAN;
		return v ? sixteen(sets[set & 3][v] + (set & CGA_DIM ? 0 : 8)) : 0;
	}
	case 0x06:
	case 0x11:
		return v ? 0xffff : 0;
	case 0x0f:
		return v & 1 ? sixteen(7) : 0;
	case 0x13:
		if (s->kind == RAMPS) {
			const unsigned l = v & 63, band = v >> 6;
			return band == 3 ? rgb(l, l, l) : rgb(band == 0 ? l : 0, band == 1 ? l : 0, band == 2 ? l : 0);
		}
		*known = v < 16;
		return *known ? sixteen(v) : 0;
	default:
		return sixteen(v);
	}
}

// The pixel at (x, y) as the mode keeps it in the planes (vga.c's layout:
// address a's byte of plane p at a * 4 + p).
static unsigned pixel(const pc_mode_t *m, unsigned x, unsigned y) {
	if (m->kind == PACKED) {
		return pc_vram[y * 320 + x];
	}
	if (m->kind == PLANAR) {
		const uint32_t a = y * (m->w / 8) + x / 8;
		unsigned v = 0;
		for (unsigned p = 0; p < 4; ++p) {
			v |= (unsigned)(pc_vram[a * 4 + p] >> (7 - x % 8) & 1) << p;
		}
		return v;
	}
	// CGA's byte: 2 bits a pixel, odd and even bytes in planes 1 and 0;
	// 1 bit, all in plane 0.
	const unsigned per = 8 / m->bpp;
	const uint32_t o = (y & 1) * 0x2000 + y / 2 * 80 + x / per;
	const uint8_t b = m->bpp == 2 ? pc_vram[(o & ~1u) * 2 + (o & 1)] : pc_vram[o * 4];
	return b >> (m->bpp * (per - 1 - x % per)) & ((1u << m->bpp) - 1);
}

// The pixel screen s should have at (x, y), between its text rows.
static unsigned want_pixel(const screen_t *s, const pc_mode_t *m, unsigned x, unsigned y) {
	const unsigned top = m->char_h, high = m->h - 2 * m->char_h, r = y - top;
	if (s->kind == RAMPS) {
		return r * 4 / high * 64 + x / 5;
	}
	if (s->kind == PALETTE) {
		return m->kind == CGA ? x / 80 : (m->kind == PACKED ? r * 16 / high * 16 : 0) + x / (m->w / 16);
	}
	const unsigned white = m->kind == PACKED ? 15 : (1u << m->bpp) - 1;
	bool on = r == 0 || r == high - 1 || x == 0 || x == m->w - 1u;
	if (r % 20 == 0) {
		on |= x % 2 == 0; // a dotted line across
	} else if (r % 2 == 0) {
		on |= x % (m->w / 16) == 0; // the dots of those down
	}
	return on ? white : 0;
}

// ---- the checks

static void check_graphics(const screen_t *s, const pc_mode_t *m) {
	unsigned bad = 0, lit[2] = {0};
	for (unsigned y = 0; y < m->h; ++y) {
		for (unsigned x = 0; x < m->w; ++x) {
			const unsigned v = pixel(m, x, y);
			if (y < m->char_h || y >= (unsigned)(m->h - m->char_h)) {
				lit[y >= m->char_h] += v != 0; // its title and question
			} else if (v != want_pixel(s, m, x, y) && bad++ < 4) {
				fprintf(stderr, "  mode %02x: (%u, %u) holds %u, not %u\n", m->mode, x, y, v, want_pixel(s, m, x, y));
			}
		}
	}
	CHECK_EQ(bad, 0);
	CHECK(lit[0] > 100);
	CHECK(lit[1] > 100);
	CHECK_EQ(pc_char(0, 0), 0);
	for (unsigned o = 0; o < OUTPUTS; ++o) {
		static uint32_t lines[2][512];
		const unsigned w = outputs[o].w, h = outputs[o].h;
		const unsigned xs = m->w == 320 ? 2 : 1, ys = m->h == 200 ? 2 : 1;
		// Above the status line, or over it if it does not fit.
		const unsigned room = m->h * ys > h - outputs[o].bottom ? h : h - outputs[o].bottom;
		const unsigned x0 = (w - m->w * xs) / 2, y0 = (room - m->h * ys) / 2;
		gfx_vga_t *v = pc_video(w, h, outputs[o].bottom);
		bad = 0;
		for (unsigned y = 0; y < h; ++y) {
			uint32_t *line = lines[y & 1];
			memset(line, 0x55, sizeof lines[0]);
			gfx_vga_line(v, line, y ? lines[~y & 1] : NULL, y);
			for (unsigned x = 0; x < w; ++x) {
				const uint16_t got = (uint16_t)(line[x / 2] >> (x & 1) * 16);
				uint16_t want = 0;
				bool known = true;
				if (m->drawn && x >= x0 && x < x0 + m->w * xs && y >= y0 && y < y0 + m->h * ys) {
					want = color_of(s, pixel(m, (x - x0) / xs, (y - y0) / ys), &known);
				}
				if (known && got != want && bad++ < 4) {
					fprintf(stderr, "  mode %02x at %ux%u: (%u, %u) shows %04x, not %04x%s\n", m->mode, w, h, x, y,
						got, want, m->drawn ? "" : " (drawn now? say so in modes[])");
				}
			}
		}
		CHECK_EQ(bad, 0);
	}
}

// Cell (col, row) of the page shown: its character and attribute << 8.
static unsigned cell(const gfx_vga_text_t *t, unsigned col, unsigned row) {
	const uint32_t a = (t->start + row * t->stride + col) & t->mask;
	return pc_vram[a * 4] | (unsigned)pc_vram[a * 4 + 1] << 8;
}

static void check_cells(const gfx_vga_text_t *t, unsigned col, unsigned row, const char *s, unsigned attr) {
	unsigned bad = 0;
	for (; *s; ++s, ++col) {
		bad += cell(t, col, row) != ((uint8_t)*s | attr << 8);
	}
	CHECK_EQ(bad, 0);
}

static void check_text(const screen_t *s, const pc_mode_t *m) {
	const gfx_vga_text_t *t = &pc_video(800, 600, 24)->text;
	CHECK_EQ(t->cols, m->w);
	CHECK_EQ(t->rows, m->h);
	CHECK_EQ(t->char_h, m->char_h);
	CHECK_EQ(t->place.xs, m->w == 40 ? 2 : 1);
	const unsigned left = (m->w - 32) / 2;
	unsigned bad = 0;
	if (s->kind == CHARSET) {
		for (unsigned c = 0; c < 256; ++c) {
			bad += cell(t, left + c % 32, 5 + c / 32) != (c | 0x700);
		}
	} else if (s->kind == ATTRIBUTES) {
		check_cells(t, left, 5, "Normal", 0x07);
		check_cells(t, left, 6, "Blinking", 0x87);
		check_cells(t, left, 7, "Bright", 0x0f);
		check_cells(t, left, 8, "Bright, blinking", 0x8f);
		check_cells(t, left, 9, "Reverse", 0x70);
		check_cells(t, left, 10, "Reverse, blinking", 0xf0);
		if (m->mode == 0x07) {
			check_cells(t, left, 11, "Underlined", 0x01);
			check_cells(t, left, 12, "Underlined, blinking", 0x81);
			check_cells(t, left, 13, "Underlined, bright", 0x09);
			check_cells(t, left, 14, "Underlined, bright, blinking", 0x89);
			CHECK_EQ(t->underline_row, 16);
		}
		CHECK(t->blink_attr);
	} else if (s->kind == COLORS) {
		for (unsigned a = 0; a < 256; ++a) {
			bad += cell(t, left + a % 16 * 2, 5 + a / 16) != ((uint8_t)"0123456789ABCDEF"[a / 16] | a << 8);
			bad += cell(t, left + a % 16 * 2 + 1, 5 + a / 16) != ((uint8_t)"0123456789ABCDEF"[a % 16] | a << 8);
		}
	} else if (s->kind == PURITY) {
		const char *name = s->arg == 1 ? "RED" : s->arg == 2 ? "GREEN" : s->arg == 4 ? "BLUE" : "WHITE";
		const unsigned ink = s->arg & 2 ? 0x10 : 0x1f;
		check_cells(t, 0, 0, "The whole screen is pure", ink);
		check_cells(t, 25, 0, name, ink);
		check_cells(t, 0, 24, "Right?", ink);
		for (unsigned i = 0; i < 2000; ++i) { // and the color behind it all
			const unsigned c = cell(t, i % 80, i / 80);
			bad += c >> 12 != 1 || (i >= 80 && i < 1920 && c != 0x1020);
		}
		CHECK_EQ((uint16_t)t->colors[1], rgb(s->arg & 1 ? 63 : 0, s->arg & 2 ? 63 : 0, s->arg & 4 ? 63 : 0));
		CHECK_EQ(t->cursor_row, -1);
	}
	CHECK_EQ(bad, 0);
	// The colors: the standard sixteen, or three brightnesses.
	if (m->mode == 0x07) {
		CHECK_EQ((uint16_t)t->colors[0], 0);
		CHECK_EQ((uint16_t)t->colors[7], sixteen(7));
		CHECK_EQ((uint16_t)t->colors[15], 0xffff);
	} else {
		for (unsigned c = s->kind == PURITY ? 2 : 0; c < 16; ++c) {
			CHECK_EQ((uint16_t)t->colors[c], sixteen(c));
		}
	}
	// The picture, both blink phases.
	for (unsigned o = 0; o < OUTPUTS; ++o) {
		gfx_vga_t *v = pc_video(outputs[o].w, outputs[o].h, outputs[o].bottom);
		CHECK(!v->packed_shown);
		v->text.blink_hidden = false;
		CHECK_EQ(pc_text_diffs(&v->text), 0);
		v->text.blink_hidden = true;
		CHECK_EQ(pc_text_diffs(&v->text), 0);
	}
}

// Group n's screens in order, each checked and called right, then the
// summary.
static void run_group(unsigned n) {
	if (!boot(256 * 1024)) { // letni-pc's; 640x480 needs addresses past 32K
		return;
	}
	pc_press((uint8_t)(KEY_1 + n - 1));
	unsigned seen = 0;
	for (unsigned i = 0; i < SCREENS; ++i) {
		const screen_t *s = &screens[i];
		if (s->group != n) {
			continue;
		}
		if (!wait_code((uint8_t)(i + 1))) {
			return;
		}
		const int before = test_failures;
		const pc_mode_t *m = mode_of(s->mode);
		if (m->kind == TEXT) {
			check_text(s, m);
		} else {
			check_graphics(s, m);
		}
		if (test_failures != before) {
			fprintf(stderr, "  ^ screen %u: group %u, mode %02x\n", i + 1, n, s->mode);
		}
		++seen;
		pc_press(KEY_Y);
	}
	CHECK(seen);
	if (wait_code(CODE_SUMMARY)) {
		char want[64];
		snprintf(want, sizeof want, "%u right, 0 wrong, %u not judged", seen, (unsigned)SCREENS - seen);
		CHECK(pc_run_until(want, 2));
	}
}

// The video memory's end found where it is, and all of a VGA's 256 KB.
static void memory(uint32_t size, const char *const *want) {
	if (!boot(size)) {
		return;
	}
	pc_press(KEY_1);
	if (wait_code(1)) {
		for (; *want; ++want) {
			CHECK(pc_run_until(*want, 1));
		}
	}
}

static void test_memory_160(void) {
	memory(160 * 1024, (const char *const[]){"160 KB good of a VGA's 256 KB.", "four planes: AA000h", "SHORT", NULL});
}

static void test_memory_188(void) { // planes that are no power of two
	memory(188 * 1024, (const char *const[]){"188 KB good of a VGA's 256 KB.", "four planes: ABC00h", "SHORT", NULL});
}

static void test_memory_256(void) { // letni-pc's (LETNIPC_VRAM_SIZE)
	memory(256 * 1024, (const char *const[]){"256 KB good of a VGA's 256 KB.", "PASS: all of it.", NULL});
}

// The eight pages, the last of them shown with the result.
static void test_pages(void) {
	run_group(2);
	if (!boot(160 * 1024)) {
		return;
	}
	pc_press(KEY_1 + 1);
	if (wait_code(2)) {
		CHECK(pc_run_until("PASS: pages 0 to 7 kept their contents.", 1));
		const gfx_vga_text_t *t = &pc_video(800, 600, 24)->text;
		CHECK_EQ(cell(t, 0, 0), '7' | 0x8100);
		for (unsigned p = 0; p < 7; ++p) { // the pages not shown: 4 KB each
			CHECK_EQ(pc_vram[p * 0x800 * 4], '0' + p);
		}
	}
}

static void test_charset(void) {
	run_group(3);
}

static void test_attributes(void) {
	run_group(4);
}

static void test_colors(void) {
	run_group(5);
}

static void test_grid(void) {
	run_group(6);
}

static void test_palette(void) {
	run_group(7);
}

static void test_purity(void) {
	run_group(8);
}

// The answers: wrong, back to say right, wrong again, and enough.
static void test_answers(void) {
	if (!boot(160 * 1024)) {
		return;
	}
	pc_press(KEY_1 + 2);
	if (!wait_code(3)) {
		return;
	}
	pc_press(KEY_N);
	if (!wait_code(4)) {
		return;
	}
	pc_press(KEY_BACKSPACE);
	if (!wait_code(3)) {
		return;
	}
	pc_press(KEY_Y);
	if (!wait_code(4)) {
		return;
	}
	pc_press(KEY_N);
	if (!wait_code(5)) {
		return;
	}
	pc_press(KEY_ESC);
	if (!wait_code(CODE_SUMMARY)) {
		return;
	}
	CHECK(pc_run_until("1 right, 1 wrong, 38 not judged", 2));
	CHECK(pc_run_until("Wrong: Character sets, mode 01h", 2));
	pc_press(KEY_Y);
	CHECK(wait_code(CODE_MENU));
	pc_press(KEY_A); // all of them: from the first
	CHECK(wait_code(1));
}

int main(void) {
	if (!pc_host_begin()) {
		return 1;
	}
	RUN(test_memory_160);
	RUN(test_memory_188);
	RUN(test_memory_256);
	RUN(test_pages);
	RUN(test_charset);
	RUN(test_attributes);
	RUN(test_colors);
	RUN(test_grid);
	RUN(test_palette);
	RUN(test_purity);
	RUN(test_answers);
	pc_host_end();
	return tests_done();
}
