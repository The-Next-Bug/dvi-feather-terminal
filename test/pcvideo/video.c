// letni-pc's video tests (bd adn.18): a guest that boots by itself
// (build.sh makes VIDTEST.IMG) and shows a known screen for each thing a
// VGA does, in the modes the BIOS sets (INT 10h). What they cover follows
// the video tests of CheckIt 3 (TouchStone, 1990), as seen from outside;
// the program and its screens are our own.
//
// By hand, on a board or any PC: a menu picks a group; each screen says
// what it should look like, Y or N says whether it does (Backspace: the
// one before, Esc: enough), and a summary lists the wrong ones. By the
// build, test/test_pcvideo.c: once a screen is up its number (its place in
// screens[] below plus one) goes to the POST port, 80h; the test compares
// memory and picture with what it works out for itself, then types Y.
//
// 16-bit real-mode code (gcc -m16), code, data and stack in one segment;
// video memory through GS.

#include <stdbool.h>
#include <stdint.h>

#define COUNT(a) (sizeof(a) / sizeof(a)[0])
#define CODE_MENU 0xf0
#define CODE_SUMMARY 0xf1

void video_main(void);

// ---- the machine

static void outb(uint16_t port, uint8_t v) {
	__asm__ volatile("outb %0, %1" : : "a"(v), "Nd"(port));
}

static uint16_t int10(uint16_t ax, uint16_t bx, uint16_t cx, uint16_t dx) {
	__asm__ volatile("int $0x10" : "+a"(ax), "+b"(bx), "+c"(cx), "+d"(dx) : : "cc", "memory");
	return ax;
}

// The next key: its character, or 0 for one without.
static uint8_t key(void) {
	uint16_t ax = 0;
	__asm__ volatile("int $0x16" : "+a"(ax) : : "cc", "memory");
	return (uint8_t)ax;
}

static void video_segment(uint16_t seg) {
	__asm__ volatile("movw %0, %%gs" : : "r"(seg));
}

#define VMEM8(off) (*(volatile uint8_t __seg_gs *)(uint32_t)(off))
#define VMEM16(off) (*(volatile uint16_t __seg_gs *)(uint32_t)(off))
#define VMEM32(off) (*(volatile uint32_t __seg_gs *)(uint32_t)(off))

static void sequencer(uint8_t i, uint8_t v) {
	outb(0x3c4, i);
	outb(0x3c5, v);
}

static void graphics(uint8_t i, uint8_t v) {
	outb(0x3ce, i);
	outb(0x3cf, v);
}

static void dac(uint8_t i, uint8_t r, uint8_t g, uint8_t b) { // 0-63 each
	int10(0x1010, i, (uint16_t)(g << 8 | b), (uint16_t)(r << 8));
}

// ---- the modes

enum { TEXT, CGA, PLANAR, PACKED };

typedef struct {
	uint8_t mode, kind;
	uint8_t bpp;    // graphics
	uint8_t char_h; // graphics: the BIOS's font
	uint16_t w, h;  // columns and rows, or pixels
	const char *name;
} mode_t;

static const mode_t modes[] = {
	{0x00, TEXT, 0, 0, 40, 25, "00h, 40x25"},
	{0x01, TEXT, 0, 0, 40, 25, "01h, 40x25"},
	{0x02, TEXT, 0, 0, 80, 25, "02h, 80x25"},
	{0x03, TEXT, 0, 0, 80, 25, "03h, 80x25"},
	{0x07, TEXT, 0, 0, 80, 25, "07h, 80x25 mono"},
	{0x04, CGA, 2, 8, 320, 200, "04h, 320x200, 4"},
	{0x05, CGA, 2, 8, 320, 200, "05h, 320x200, 4"},
	{0x06, CGA, 1, 8, 640, 200, "06h, 640x200, 2"},
	{0x0d, PLANAR, 4, 8, 320, 200, "0Dh, 320x200, 16"},
	{0x0e, PLANAR, 4, 8, 640, 200, "0Eh, 640x200, 16"},
	{0x0f, PLANAR, 4, 14, 640, 350, "0Fh, 640x350 mono"},
	{0x10, PLANAR, 4, 14, 640, 350, "10h, 640x350, 16"},
	{0x11, PLANAR, 4, 16, 640, 480, "11h, 640x480, 2"},
	{0x12, PLANAR, 4, 16, 640, 480, "12h, 640x480, 16"},
	{0x13, PACKED, 8, 8, 320, 200, "13h, 320x200, 256"},
};

static const mode_t *m; // the one set
static uint8_t ink; // the text's color in a graphics mode: its white

static void set_mode(uint8_t mode) {
	for (unsigned i = 0; i < COUNT(modes); ++i) {
		if (modes[i].mode == mode) {
			m = &modes[i];
		}
	}
	ink = m->kind >= PLANAR ? 15 : (uint8_t)((1u << m->bpp) - 1u);
	int10(mode, 0, 0, 0);
	video_segment(mode == 0x07 ? 0xb000 : m->kind <= CGA ? 0xb800 : 0xa000);
}

// ---- text, in any mode through the BIOS

static void at(unsigned col, unsigned row) {
	int10(0x0200, 0, 0, (uint16_t)(row << 8 | col));
}

static void put(const char *s) {
	// A graphics mode's color; text modes keep the cells' attributes.
	for (; *s; ++s) {
		int10((uint16_t)(0x0e00 | (uint8_t)*s), ink, 0, 0);
	}
}

static void put_number(uint32_t n) {
	char d[11];
	unsigned i = sizeof d - 1;
	d[i] = 0;
	do {
		d[--i] = (char)('0' + n % 10);
		n /= 10;
	} while (n);
	put(d + i);
}

static void put_hex(uint32_t n, unsigned digits) {
	while (digits--) {
		const char c[2] = {"0123456789ABCDEF"[n >> (digits * 4) & 15], 0};
		put(c);
	}
}

static unsigned text_rows(void) {
	return m->kind == TEXT ? m->h : m->h / m->char_h;
}

// What the screen is, on its first row, and what to answer, on its last.
static void frame(const char *what, const char *question) {
	at(0, 0);
	put(m->name);
	put(": ");
	put(what);
	at(0, text_rows() - 1);
	put(question);
}

#define ASK "Right? Y / N, Backspace, Esc"

static void cell(unsigned col, unsigned row, uint8_t ch, uint8_t attr) {
	VMEM16((row * m->w + col) * 2) = (uint16_t)(attr << 8 | ch);
}

static void cells(unsigned col, unsigned row, const char *s, uint8_t attr) {
	while (*s) {
		cell(col++, row, (uint8_t)*s++, attr);
	}
}

// ---- drawing, straight to the video memory

// Pixels x to end (exclusive) of line y. Planar modes in the graphics
// controller's write mode 2, the bit mask at the ends.
static void span(unsigned x, unsigned end, unsigned y, uint8_t color) {
	if (m->kind == PACKED) {
		for (; x < end; ++x) {
			VMEM8(y * 320 + x) = color;
		}
		return;
	}
	const unsigned bpp = m->kind == CGA ? m->bpp : 1, per = 8 / bpp;
	uint32_t a = m->kind == CGA ? (y & 1) * 0x2000 + y / 2 * 80 : y * (m->w / 8);
	a += x / per;
	if (m->kind == PLANAR) {
		graphics(5, 0x02);
	}
	while (x < end) {
		const unsigned first = x % per, left = end - x, n = left < per - first ? left : per - first;
		const uint8_t mask = (uint8_t)((0xffu >> first * bpp) & ~(0xffu >> (first + n) * bpp));
		if (m->kind == PLANAR) {
			graphics(8, mask);
			(void)VMEM8(a); // the latches: the pixels the mask leaves
			VMEM8(a) = color;
		} else {
			const uint8_t all = (uint8_t)(bpp == 2 ? (color & 3) * 0x55 : (color & 1) * 0xff);
			VMEM8(a) = (uint8_t)((VMEM8(a) & ~mask) | (all & mask));
		}
		x += n;
		++a;
	}
	if (m->kind == PLANAR) {
		graphics(5, 0x00);
		graphics(8, 0xff);
	}
}

// One pixel. Planar modes in write mode 0 with set/reset.
static void dot(unsigned x, unsigned y, uint8_t color) {
	if (m->kind != PLANAR) {
		span(x, x + 1, y, color);
		return;
	}
	const uint32_t a = y * (m->w / 8) + x / 8;
	graphics(0, color);
	graphics(1, 0x0f);
	graphics(8, (uint8_t)(0x80 >> (x & 7)));
	(void)VMEM8(a);
	VMEM8(a) = 0;
	graphics(1, 0x00);
	graphics(8, 0xff);
}

// ---- the screens

// How a screen ended: not seen, right, wrong, or less memory than a VGA's
// but no fault in it.
enum { UNSEEN, RIGHT, WRONG, SHORT };

typedef struct {
	uint8_t group, mode;
	uint8_t (*draw)(uint8_t arg); // UNSEEN: ask; else what it found
	uint8_t arg;
} screen_t;

static uint32_t ram_good; // the RAM test's: bytes good from address 0

// The four planes' 64 KB each, written and read back a word (four bytes) at
// a time, twice: a pattern that differs from word to word and plane to
// plane, then its inverse. A card with less memory fails from an address
// on in every plane; anything good after that is a fault.
static uint32_t pattern(uint32_t a, unsigned plane, unsigned pass) {
	const uint32_t p = (a + 1) * 0x9e3779b1u + plane * 0x5bd1e995u;
	return pass ? ~p : p;
}

static uint8_t draw_ram(uint8_t arg) {
	(void)arg;
	uint32_t first_bad = 0x10000, good_after = 0;
	set_mode(0x12);
	for (unsigned pass = 0; pass < 2; ++pass) {
		for (unsigned p = 0; p < 4; ++p) {
			sequencer(2, (uint8_t)(1u << p));
			for (uint32_t a = 0; a < 0x10000; a += 4) {
				VMEM32(a) = pattern(a, p, pass);
			}
		}
		for (unsigned p = 0; p < 4; ++p) {
			graphics(4, (uint8_t)p);
			for (uint32_t a = 0; a < 0x10000; a += 4) {
				if (VMEM32(a) != pattern(a, p, pass)) {
					first_bad = a < first_bad ? a : first_bad;
				} else if (a >= first_bad) {
					++good_after;
				}
			}
		}
	}
	sequencer(2, 0x0f);
	graphics(4, 0);
	ram_good = first_bad * 4;
	set_mode(0x03);
	frame("video memory", "Any key goes on, Esc: enough");
	at(4, 4);
	put_number(ram_good / 1024);
	put(" KB good of a VGA's 256 KB.");
	if (first_bad == 0x10000) {
		at(4, 6);
		put("PASS: all of it.");
		return RIGHT;
	}
	at(4, 5);
	put("The first bad address, in 64 KB of four planes: ");
	put_hex(0xa0000 + first_bad, 5);
	put("h");
	at(4, 6);
	if (!first_bad || good_after) {
		put("FAIL: ");
		put_number(good_after * 4);
		put(" bytes good past it, so it is not where the memory ends.");
		return WRONG;
	}
	put("SHORT: no fault, the memory ends there.");
	return SHORT;
}

static void pause_ticks(unsigned n) {
	for (uint32_t last = 0, now; n; --n, last = now) {
		do {
			__asm__ volatile("hlt");
			uint16_t dx, ax = 0;
			__asm__ volatile("int $0x1a" : "+a"(ax), "=d"(dx) : : "cc", "cx", "memory");
			now = dx;
		} while (now == last);
	}
}

// Mode 03h's eight pages of 4 KB: each filled with its own number, checked
// once all are written, and shown for a moment.
static uint8_t draw_pages(uint8_t arg) {
	(void)arg;
	set_mode(0x03);
	unsigned bad = 0;
	for (unsigned p = 0; p < 8; ++p) {
		for (unsigned i = 0; i < 2000; ++i) {
			VMEM16(p * 0x1000 + i * 2) = (uint16_t)((0x11 + p * 0x10) << 8 | ('0' + p));
		}
	}
	for (unsigned p = 0; p < 8; ++p) {
		int10((uint16_t)(0x0500 | p), 0, 0, 0);
		pause_ticks(3);
		for (unsigned i = 0; i < 2000; ++i) {
			bad += VMEM16(p * 0x1000 + i * 2) != (uint16_t)((0x11 + p * 0x10) << 8 | ('0' + p));
		}
	}
	// The result on the last page, over its sevens, shown as page 7.
	static const char *const said[] = {" PASS: pages 0 to 7 kept their contents.     ",
		" FAIL: a page lost its contents.             "};
	const char *s = said[bad != 0];
	for (unsigned i = 0; s[i]; ++i) {
		VMEM16(0x7000 + (4 * 80 + 4 + i) * 2) = (uint16_t)(0x0700 | (uint8_t)s[i]);
	}
	s = " The rest: 7s, page 7. Any key goes on.      ";
	for (unsigned i = 0; s[i]; ++i) {
		VMEM16(0x7000 + (5 * 80 + 4 + i) * 2) = (uint16_t)(0x0700 | (uint8_t)s[i]);
	}
	return bad ? WRONG : RIGHT;
}

static unsigned left(void) { // the column a 32-column block starts at
	return (m->w - 32) / 2;
}

static uint8_t draw_charset(uint8_t arg) {
	(void)arg;
	frame("characters", ASK);
	at(0, 2);
	put("256 different ones, 32 a row.");
	for (unsigned c = 0; c < 256; ++c) {
		cell(left() + c % 32, 5 + c / 32, (uint8_t)c, 0x07);
	}
	return UNSEEN;
}

static uint8_t draw_attributes(uint8_t arg) {
	(void)arg;
	static const struct {
		const char *text;
		uint8_t attr;
	} lines[] = {
		{"Normal", 0x07}, {"Blinking", 0x87}, {"Bright", 0x0f}, {"Bright, blinking", 0x8f}, {"Reverse", 0x70},
		{"Reverse, blinking", 0xf0},
		// Monochrome's own: colors elsewhere.
		{"Underlined", 0x01}, {"Underlined, blinking", 0x81}, {"Underlined, bright", 0x09},
		{"Underlined, bright, blinking", 0x89},
	};
	frame("attributes", ASK);
	at(0, 2);
	put("Each line looks as it says.");
	for (unsigned i = 0; i < (m->mode == 0x07 ? COUNT(lines) : 6u); ++i) {
		cells(left(), 5 + i, lines[i].text, lines[i].attr);
	}
	return UNSEEN;
}

static uint8_t draw_colors(uint8_t arg) {
	(void)arg;
	frame("colors", ASK);
	at(0, 2);
	put("Background down, text across;");
	at(0, 3);
	put("rows 8 to F blink.");
	for (unsigned a = 0; a < 256; ++a) {
		cell(left() + (a & 15) * 2, 5 + (a >> 4), (uint8_t)"0123456789ABCDEF"[a >> 4], (uint8_t)a);
		cell(left() + (a & 15) * 2 + 1, 5 + (a >> 4), (uint8_t)"0123456789ABCDEF"[a & 15], (uint8_t)a);
	}
	return UNSEEN;
}

// Graphics screens draw between the first and the last text row.
static unsigned top(void) {
	return m->char_h;
}

static unsigned bottom(void) {
	return m->h - m->char_h;
}

// A box, and in it dotted lines every 20 (or 40) pixels across and 20 down.
static uint8_t draw_grid(uint8_t arg) {
	(void)arg;
	const unsigned y0 = top(), y1 = bottom(), step = m->w / 16;
	const uint8_t white = (uint8_t)(m->kind == PACKED ? 15 : (1u << m->bpp) - 1u);
	frame("grid", ASK);
	for (unsigned y = y0; y < y1; ++y) {
		if (y == y0 || y == y1 - 1) {
			span(0, m->w, y, white);
			continue;
		}
		dot(0, y, white);
		dot(m->w - 1, y, white);
		if ((y - y0) % 20 == 0) {
			for (unsigned x = 2; x < m->w - 1u; x += 2) {
				dot(x, y, white);
			}
		} else if (!((y - y0) & 1)) {
			for (unsigned x = step; x < m->w; x += step) {
				dot(x, y, white);
			}
		}
	}
	return UNSEEN;
}

// Every color of the mode: bars side by side, or 13h's 256 in 16 rows.
static void bars(void) {
	const unsigned y0 = top(), y1 = bottom(), n = m->kind == CGA ? 4 : 16, w = m->w / n;
	for (unsigned y = y0; y < y1; ++y) {
		const unsigned row = m->kind == PACKED ? (y - y0) * 16 / (y1 - y0) : 0;
		for (unsigned c = 0; c < n; ++c) {
			span(c * w, (c + 1) * w, y, (uint8_t)(row * 16 + c));
		}
	}
}

// CGA's three color sets, a CGA_DIM one in the darker colors. The BIOS
// call chooses between the first two. The third is a CGA's mode 05h, which
// an EGA and a VGA show in mode 04h's colors: there it takes the palette
// registers, as here.
enum { CGA_GREEN, CGA_CYAN, CGA_CYAN_RED, CGA_DIM = 4 };

static uint8_t draw_palette(uint8_t arg) {
	if (m->kind == CGA) {
		static const char *const names[] = {
			[CGA_GREEN] = "green red yellow", [CGA_CYAN] = "cyan magenta white", [CGA_CYAN_RED] = "cyan red white",
			[CGA_DIM | CGA_GREEN] = "dim green red brown", [CGA_DIM | CGA_CYAN] = "dim cyan magenta gray",
			[CGA_DIM | CGA_CYAN_RED] = "dim cyan red gray"};
		int10(0x0b00, (uint16_t)(0x0100 | (arg & 3 ? 1 : 0)), 0, 0);
		int10(0x0b00, arg & CGA_DIM ? 0x00 : 0x10, 0, 0); // black behind, dim or bright
		if ((arg & 3) == CGA_CYAN_RED) {
			int10(0x1000, arg & CGA_DIM ? 0x0402 : 0x1402, 0, 0); // color 2 red
		}
		frame(names[arg], ASK);
	} else {
		frame("colors", ASK);
	}
	bars();
	return UNSEEN;
}

// The DAC's 64 levels of red, green, blue and gray, one band each.
static uint8_t draw_ramps(uint8_t arg) {
	(void)arg;
	for (unsigned i = 0; i < 64; ++i) {
		const uint8_t v = (uint8_t)i;
		dac(v, v, 0, 0);
		dac((uint8_t)(64 + i), 0, v, 0);
		dac((uint8_t)(128 + i), 0, 0, v);
		dac((uint8_t)(192 + i), v, v, v);
	}
	ink = 255; // white now
	frame("even ramps", ASK);
	const unsigned y0 = top(), y1 = bottom();
	for (unsigned y = y0; y < y1; ++y) {
		const unsigned band = (y - y0) * 4 / (y1 - y0);
		for (unsigned i = 0; i < 64; ++i) {
			span(i * 5, i * 5 + 5, y, (uint8_t)(band * 64 + i));
		}
	}
	return UNSEEN;
}

// The whole screen in one pure color: background 1, its DAC entry set. Its
// name and the question on it, in black or white, whichever shows.
static uint8_t draw_purity(uint8_t arg) {
	int10(0x0100, 0, 0x2000, 0); // no cursor
	dac(1, arg & 1 ? 63 : 0, arg & 2 ? 63 : 0, arg & 4 ? 63 : 0);
	for (unsigned i = 0; i < 2000; ++i) {
		cell(i % 80, i / 80, ' ', 0x10);
	}
	static const char *const names[8] = {[1] = "RED", [2] = "GREEN", [4] = "BLUE", [7] = "WHITE"};
	const uint8_t ink = arg & 2 ? 0x10 : 0x1f;
	cells(0, 0, "The whole screen is pure", ink);
	cells(25, 0, names[arg], ink);
	cells(0, 24, ASK, ink);
	return UNSEEN;
}

static const char *const groups[] = {"Video memory", "Pages", "Character sets", "Character attributes",
	"Text colors", "Graphics grids", "Color palettes", "Color purity (one color all over)"};

// test/test_pcvideo.c has this list too: the numbers must match.
static const screen_t screens[] = {
	{0, 0x03, draw_ram, 0},
	{1, 0x03, draw_pages, 0},
	{2, 0x00, draw_charset, 0},
	{2, 0x01, draw_charset, 0},
	{2, 0x02, draw_charset, 0},
	{2, 0x03, draw_charset, 0},
	{2, 0x07, draw_charset, 0},
	{3, 0x00, draw_attributes, 0},
	{3, 0x01, draw_attributes, 0},
	{3, 0x02, draw_attributes, 0},
	{3, 0x03, draw_attributes, 0},
	{3, 0x07, draw_attributes, 0},
	{4, 0x01, draw_colors, 0},
	{4, 0x03, draw_colors, 0},
	{5, 0x04, draw_grid, 0},
	{5, 0x05, draw_grid, 0},
	{5, 0x06, draw_grid, 0},
	{5, 0x0d, draw_grid, 0},
	{5, 0x0e, draw_grid, 0},
	{5, 0x0f, draw_grid, 0},
	{5, 0x10, draw_grid, 0},
	{5, 0x11, draw_grid, 0},
	{5, 0x12, draw_grid, 0},
	{5, 0x13, draw_grid, 0},
	{6, 0x04, draw_palette, CGA_CYAN},
	{6, 0x04, draw_palette, CGA_GREEN},
	{6, 0x05, draw_palette, CGA_CYAN_RED},
	{6, 0x04, draw_palette, CGA_CYAN | CGA_DIM},
	{6, 0x04, draw_palette, CGA_GREEN | CGA_DIM},
	{6, 0x05, draw_palette, CGA_CYAN_RED | CGA_DIM},
	{6, 0x0d, draw_palette, 0},
	{6, 0x0e, draw_palette, 0},
	{6, 0x10, draw_palette, 0},
	{6, 0x12, draw_palette, 0},
	{6, 0x13, draw_palette, 0},
	{6, 0x13, draw_ramps, 0},
	{7, 0x03, draw_purity, 1},
	{7, 0x03, draw_purity, 2},
	{7, 0x03, draw_purity, 4},
	{7, 0x03, draw_purity, 7},
};
static uint8_t verdict[COUNT(screens)];

// The screens of group (-1: all), in order.
static void run(int group) {
	unsigned i = 0;
	while (i < COUNT(screens)) {
		const screen_t *s = &screens[i];
		if (group >= 0 && s->group != group) {
			++i;
			continue;
		}
		set_mode(s->mode);
		const uint8_t found = s->draw(s->arg);
		verdict[i] = found ? found : verdict[i];
		outb(0x80, (uint8_t)(i + 1));
		for (;;) {
			const uint8_t k = key();
			if (k == 0x1b) {
				return;
			}
			if (k == '\b') {
				unsigned back = i;
				while (back && group >= 0 && screens[back - 1].group != group) {
					--back;
				}
				i = back ? back - 1 : i;
				break;
			}
			if (found || k == 'y' || k == 'Y' || k == 'n' || k == 'N') {
				if (!found) {
					verdict[i] = k == 'y' || k == 'Y' ? RIGHT : WRONG;
				}
				++i;
				break;
			}
		}
	}
}

static void summary(void) {
	unsigned n[4] = {0}, row = 5;
	set_mode(0x03);
	at(0, 0);
	put("Video tests: the results so far");
	at(4, 4);
	for (unsigned i = 0; i < COUNT(screens); ++i) {
		++n[verdict[i]];
		if (verdict[i] == WRONG && row < 22) {
			for (unsigned k = 0; k < COUNT(modes); ++k) {
				if (modes[k].mode == screens[i].mode) {
					at(4, ++row);
					put("Wrong: ");
					put(groups[screens[i].group]);
					put(", mode ");
					put(modes[k].name);
				}
			}
		}
	}
	at(4, 3);
	put_number(n[RIGHT]);
	put(" right, ");
	put_number(n[WRONG]);
	put(" wrong, ");
	put_number(n[UNSEEN]);
	put(" not judged");
	if (n[SHORT]) {
		put("; video memory short: ");
		put_number(ram_good / 1024);
		put(" KB of 256");
	}
	at(0, 24);
	put("Any key: the menu");
	outb(0x80, CODE_SUMMARY);
	(void)key();
}

void video_main(void) {
	for (;;) {
		set_mode(0x03);
		at(0, 0);
		put("letni-pc's video tests");
		for (unsigned g = 0; g < COUNT(groups); ++g) {
			at(4, 3 + g);
			put_number(g + 1);
			put("  ");
			put(groups[g]);
		}
		at(4, 4 + COUNT(groups));
		put("A  All of them, in order");
		at(4, 5 + COUNT(groups));
		put("R  The results so far");
		at(0, 20);
		put("Each screen says what it is. Y: it looks right, N: it does not,");
		at(0, 21);
		put("Backspace: the one before, Esc: enough. The results come at the end.");
		outb(0x80, CODE_MENU);
		const uint8_t k = key();
		if (k >= '1' && k < '1' + COUNT(groups)) {
			run(k - '1');
		} else if (k == 'a' || k == 'A') {
			run(-1);
		} else if (k != 'r' && k != 'R') {
			continue;
		}
		summary();
	}
}
