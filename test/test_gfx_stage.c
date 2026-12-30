// gfx_stage.c: a VGA's picture from lines fetched ahead, with a copy of the
// test's own that ends when the test says so. Each line is compared with the
// one gfx_vga.c draws from the planes themselves.
#include <string.h>

#include "gfx_stage.h"
#include "test.h"

#define WORDS 0x10000u
#define LINE_US 26u

static uint32_t planes[WORDS];
static uint8_t fonts[2][GFX_VGA_FONT_SIZE];
static gfx_vga_t g;
static gfx_stage_t s;
static uint32_t *to;
static uint32_t from, now;
static unsigned words, fetches;
static bool running;
static unsigned out_w, out_h, blank_lines; // the output, and its lines between frames

static bool busy(void) {
	return running;
}

static void fetch(uint32_t *t, uint32_t f, unsigned n) {
	CHECK(!running);
	CHECK(n > 0 && f + n <= WORDS);
	to = t;
	from = f;
	words = n;
	running = true;
	++fetches;
}

static void finish(void) {
	if (running) {
		memcpy(to, planes + from, words * sizeof *to);
		running = false;
	}
}

static void begin(unsigned w, unsigned h, unsigned blank) {
	out_w = w;
	out_h = h;
	blank_lines = blank;
	uint32_t v = 0x2545f491;
	for (unsigned i = 0; i < WORDS; ++i) {
		v ^= v << 13;
		v ^= v >> 17;
		v ^= v << 5;
		planes[i] = v;
	}
	for (unsigned i = 0; i < sizeof fonts; ++i) {
		fonts[i / sizeof fonts[0]][i % sizeof fonts[0]] = (uint8_t)(i * 151 >> 3);
	}
	memset(&g, 0, sizeof g);
	g.packed.mask = g.text.mask = WORDS - 1u;
	g.packed.planes = g.text.planes = planes;
	for (unsigned i = 0; i < 256; ++i) {
		gfx_vga_packed_color(&g.packed, (uint8_t)i, i * 0x01010101u);
	}
	for (unsigned i = 0; i < 16; ++i) {
		g.text.colors[i] = g.packed.colors[i] = i * 0x11111111u;
	}
	running = false;
	fetches = 0;
	now = 0xfffff000u; // the clock wraps on the way
}

// h lines, 640 pixels in 16 colors (or 2) or 320 in 256.
static void packed(unsigned h, unsigned bpp, unsigned char_h, uint32_t bank) {
	g.packed_shown = true;
	g.packed.cols = 80;
	g.packed.stride = 80;
	g.packed.char_h = (uint8_t)char_h;
	g.packed.bpp = (uint8_t)bpp;
	g.packed.bank = bank;
	gfx_place_center(&g.packed.place, out_w, out_h, bpp == 8 ? 320 : 640, h, bpp == 8 ? 2 : 1, h <= 300 ? 2 : 1);
}

static void text(void) {
	g.packed_shown = false;
	g.text.cols = 80;
	g.text.rows = 25;
	g.text.stride = 80;
	g.text.char_h = 16;
	g.text.cell_w = 9;
	g.text.font_a = fonts[0];
	g.text.font_b = fonts[1];
	g.text.cursor_row = 3;
	g.text.cursor_col = 7;
	g.text.cursor_top = 13;
	g.text.cursor_bottom = 14;
	gfx_place_center(&g.text.place, out_w, out_h, 720, 400, 1, 1);
}

static void start(void) {
	gfx_stage_start(&s, &g, busy, fetch);
}

static void between(unsigned pumps) {
	for (unsigned i = 0; i < pumps; ++i) {
		gfx_stage_pump(&s, now);
		finish();
	}
	now += LINE_US;
}

static uint32_t drawn[2][512];

// Output line y; whether it is the planes'.
static bool line(unsigned y) {
	static uint32_t want[512];
	uint32_t *px = drawn[y & 1];
	memset(px, 0x55, sizeof drawn[0]);
	gfx_stage_line(&s, px, y ? drawn[~y & 1] : NULL, y, now);
	if (g.packed_shown) {
		gfx_vga_packed_line(&g.packed, want, NULL, y);
	} else {
		gfx_vga_text_line(&g.text, want, NULL, y);
	}
	return memcmp(px, want, out_w * 2) == 0;
}

// A frame, the lines without a signal first, `pumps` copies done in each
// line's time. Returns the lines that are not the planes'.
static unsigned frame(unsigned pumps) {
	unsigned bad = 0;
	for (unsigned i = 0; i < blank_lines; ++i) {
		between(pumps);
	}
	for (unsigned y = 0; y < out_h; ++y) {
		bad += !line(y);
		between(pumps);
	}
	return bad;
}

static void test_packed(void) {
	begin(800, 600, 28);
	packed(480, 4, 1, 0);
	start();
	CHECK_EQ(frame(2), 0); // the first too
	fetches = 0;
	CHECK_EQ(frame(2), 0);
	CHECK_EQ(fetches, 480);
	CHECK_EQ(s.late + s.missed, 0);
}

// 200 lines doubled: each fetched once.
static void test_doubled(void) {
	begin(800, 600, 28);
	packed(200, 8, 2, 0);
	start();
	CHECK_EQ(frame(2), 0);
	fetches = 0;
	CHECK_EQ(frame(1), 0);
	CHECK_EQ(fetches, 100); // char_h 2: two guest lines of the same words
}

// CGA's two banks, and a start address that makes lines wrap in their bank.
static void test_banks(void) {
	begin(800, 600, 28);
	packed(200, 1, 2, 0x2000);
	g.next_start = 0x1fd0;
	start();
	CHECK_EQ(frame(3), 0);
	CHECK_EQ(g.packed.start, 0x1fd0);
	CHECK_EQ(s.late + s.missed, 0);
}

// Lines past the end of the memory go on at its start, one of them within it.
static void test_wrap(void) {
	begin(800, 600, 28);
	packed(480, 4, 1, 0);
	g.next_start = WORDS - 1000;
	start();
	CHECK_EQ(frame(3), 0);
	text();
	CHECK(frame(3) <= 400); // the change shows
	g.next_start = WORDS - 120;
	frame(3);
	CHECK_EQ(frame(3), 0);
	CHECK_EQ(s.late, 0);
}

static void test_text(void) {
	begin(800, 600, 28);
	text();
	start();
	CHECK_EQ(frame(1), 0);
	fetches = 0;
	CHECK_EQ(frame(1), 0);
	CHECK_EQ(fetches, 25);
}

// No border above: the image begins between the frames, as soon as the first,
// and takes an address set early in the retrace.
static void test_full_height(void) {
	static const struct {
		uint16_t w, h, blank, lines;
	} outputs[] = {{640, 480, 45, 480}, {800, 600, 28, 600}, {720, 400, 49, 480}, {640, 480, 45, 470}};
	for (unsigned i = 0; i < sizeof outputs / sizeof outputs[0]; ++i) {
		begin(outputs[i].w, outputs[i].h, outputs[i].blank);
		packed(outputs[i].lines, 4, 1, 0);
		start();
		for (unsigned f = 0; f < 6; ++f) {
			const uint32_t ended = g.ended;
			g.next_start = f * 0x1230;
			CHECK_EQ(frame(2), 0);
			CHECK_EQ(g.ended, ended + 1);
			CHECK_EQ(g.packed.start, f ? f * 0x1230 : 0);
		}
		CHECK_EQ(g.begun, 6);
		CHECK_EQ(s.late + s.missed, 0);
		CHECK(s.least >= 6);
	}
}

// A copy that does not end: its lines show the one above, and the picture
// recovers.
static void test_late(void) {
	begin(800, 600, 28);
	packed(480, 4, 1, 0);
	start();
	CHECK_EQ(frame(2), 0);
	CHECK(s.least >= 1);
	unsigned bad = 0;
	for (unsigned i = 0; i < blank_lines; ++i) {
		between(2);
	}
	for (unsigned y = 0; y < 600; ++y) {
		const uint32_t late = s.late;
		const bool good = line(y);
		CHECK_EQ(s.late, late + !good);
		if (!good) {
			++bad;
			CHECK_EQ(memcmp(drawn[0], drawn[1], out_w * 2), 0);
		}
		if (y < 200 || y >= 230) {
			between(2);
		}
	}
	CHECK(bad > 0 && bad < 50);
	CHECK_EQ(s.least, 0);
	CHECK_EQ(frame(2), 0);
	CHECK(s.ready >= GFX_STAGE_SLOTS - 1u);
}

// The 386 keeps the memory busy: a copy ends only while it is held, which is
// asked for soon enough for the first line too (bd adn.30.13).
static void test_short(void) {
	static const struct {
		uint16_t w, h, blank, lines;
	} outputs[] = {{800, 600, 28, 480}, {640, 480, 45, 480}, {640, 480, 45, 400}, {720, 400, 49, 400}};
	for (unsigned i = 0; i < sizeof outputs / sizeof outputs[0]; ++i) {
		begin(outputs[i].w, outputs[i].h, outputs[i].blank);
		packed(outputs[i].lines, 4, 1, 0);
		start();
		CHECK_EQ(frame(2), 0);
		CHECK_EQ(frame(2), 0);
		unsigned bad = 0, held = 0;
		for (unsigned l = 0; l < 3 * (blank_lines + out_h); ++l) {
			const unsigned at = l % (blank_lines + out_h);
			if (at >= blank_lines) {
				bad += !line(at - blank_lines);
			}
			for (unsigned p = 0; p < 4; ++p) {
				gfx_stage_pump(&s, now);
				if (gfx_stage_short(&s, now)) {
					finish();
					++held;
				}
			}
			now += LINE_US;
		}
		CHECK_EQ(bad, 0);
		CHECK_EQ(s.late, 0);
		CHECK(held > 0);
		// And with a memory in time for it, never.
		CHECK_EQ(frame(2), 0);
		for (unsigned l = 0; l < blank_lines + out_h; ++l) {
			if (l >= blank_lines) {
				line(l - blank_lines);
			}
			for (unsigned p = 0; p < 2; ++p) {
				gfx_stage_pump(&s, now);
				CHECK(!gfx_stage_short(&s, now));
				finish();
			}
			now += LINE_US;
		}
	}
}

// As video.c draws: two lines ahead, so a frame's first two come right after
// the last frame's end and the blanking after them (bd adn.30.15). The memory
// is kept busy: a copy ends only while the 386 is held.
static void test_ahead(void) {
	static const struct {
		uint16_t w, h, blank, lines;
	} outputs[] = {{800, 600, 28, 480}, {640, 480, 45, 480}, {640, 480, 45, 400}, {720, 400, 49, 400}};
	for (unsigned i = 0; i < sizeof outputs / sizeof outputs[0]; ++i) {
		begin(outputs[i].w, outputs[i].h, outputs[i].blank);
		packed(outputs[i].lines, 4, 1, 0);
		start();
		unsigned bad = 0;
		for (unsigned f = 0; f < 5; ++f) {
			if (f == 2) { // the gap is known, the picture settled
				bad = 0;
				s.late = 0;
			}
			for (unsigned y = 0; y < out_h; ++y) {
				bad += !line(y);
				for (unsigned p = 0; p < (y == 1 ? blank_lines + 1u : 1u) * 8u; ++p) {
					now += LINE_US / 8u;
					gfx_stage_pump(&s, now);
					if (gfx_stage_short(&s, now)) {
						finish();
					}
				}
			}
		}
		CHECK_EQ(bad, 0);
		CHECK_EQ(s.late, 0);
	}
}

// Late the first time a doubled line is drawn, there the second: drawn then.
static void test_late_doubled(void) {
	begin(800, 600, 28);
	packed(200, 8, 1, 0);
	start();
	frame(2);
	for (unsigned y = 0; y < 300; ++y) {
		CHECK(line(y));
		between(2);
	}
	unsigned y = 300;
	while (line(y) || (y - g.packed.place.y0) % 2) { // nothing comes
		CHECK(++y < 400);
	}
	for (unsigned i = 0; i < 3; ++i) { // the copy on its way, and the next
		finish();
		gfx_stage_pump(&s, now);
	}
	const uint32_t late = s.late;
	CHECK(late > 0);
	CHECK(line(y + 1));
	CHECK_EQ(s.late, late);
	unsigned bad = 0;
	for (y += 2; y < 600; ++y) {
		between(2);
		bad += !line(y);
	}
	CHECK(bad <= 2);
	CHECK_EQ(frame(2), 0);
}

// Panned and split images: the words fetched are those their lines read, the
// split from its first line on, and a change waits for the next image.
static void test_view(void) {
	static const struct {
		unsigned kind; // 0: 640x480x16, 1: 320x200x256 doubled, 2: text
		gfx_vga_view_t view;
	} cases[] = {
		{0, {.split = 300, .pan = 5}}, {0, {.split = 1, .pan = 1, .split_pans = true, .bytes = 2}},
		{0, {.split = 479}}, {1, {.split = 77, .pan = 3}}, {1, {.pan = 2}}, {2, {.split = 201, .row = 9, .pan = 4}},
		{2, {.row = 15, .split = 1}}, {2, {.pan = 7, .split_pans = true, .split = 399}},
	};
	for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
		begin(800, 600, 28);
		if (cases[i].kind == 2) {
			text();
		} else {
			packed(cases[i].kind ? 200 : 480, cases[i].kind ? 8 : 4, 1, 0);
		}
		start();
		CHECK_EQ(frame(2), 0);
		for (unsigned y = 0; y < out_h; ++y) {
			if (y == 250) { // in an image: not in it yet
				g.next_start = 0x1234;
				g.next_view.split = cases[i].view.split;
				g.next_view.row = cases[i].view.row;
				g.next_view.pan = cases[i].view.pan;
				g.next_view.bytes = cases[i].view.bytes;
				g.next_view.split_pans = cases[i].view.split_pans;
			}
			CHECK(line(y));
			between(2);
			if (y == 300) {
				CHECK_EQ(g.text.view.split, 0);
				CHECK_EQ(g.text.view.pan, cases[i].view.pan); // but this at once
			}
		}
		CHECK_EQ(frame(2), 0);
		CHECK_EQ(g.text.view.split, cases[i].view.split);
		CHECK_EQ(g.text.start, 0x1234);
		CHECK_EQ(frame(2), 0);
		CHECK_EQ(s.late, 0);
	}
}

// A smooth scroll as games do it: the start address set while an image is shown,
// the pan or the first row's line once its retrace has begun, for the next one,
// all of it (bd ctn). In a picture as high as the output that image begins with
// no time between: the retrace begins before the last one's end.
static void test_scroll(void) {
	static const struct {
		uint16_t w, h, blank, lines;
	} outputs[] = {{640, 480, 45, 480}, {720, 400, 49, 200}, {800, 600, 28, 480}};
	for (unsigned i = 0; i < 2 * sizeof outputs / sizeof outputs[0]; ++i) {
		const bool rows = i & 1; // up, by lines of rows of 8; else to the left
		begin(outputs[i / 2].w, outputs[i / 2].h, outputs[i / 2].blank);
		packed(outputs[i / 2].lines, 4, rows ? 8 : 1, 0);
		start();
		unsigned at = 0, bad = 0, worst = 0;
		uint32_t retraces = g.retraces;
		unsigned react = 0;
		for (unsigned f = 0; f < 40; ++f) {
			unsigned off = 0;
			if (f == 3) { // the gap between the frames is known
				bad = 0;
				s.late = 0;
			}
			for (unsigned y = 0; y < out_h; ++y) {
				if (y == out_h / 2) {
					++at; // one pixel further
					g.next_start = at / 8 * (rows ? 80 : 1);
				}
				bad += !line(y);
				const gfx_place_t *p = &g.packed.place;
				if (y >= p->y0 && y < p->y0 + (unsigned)p->h * p->ys) {
					// Moved by a pixel a frame, whatever the address: at's, or the last
					off += (rows ? g.packed.start / 80 * 8 + g.packed.view.row :
						g.packed.start * 8 + g.packed.view.pan) != (y < out_h / 2 ? at : at - 1);
				}
				for (unsigned k = 0; k < (y == 1 ? blank_lines + 1u : 1u) * 8u; ++k) {
					now += LINE_US / 8u;
					if (g.retraces != retraces) {
						retraces = g.retraces;
						react = 32; // four lines' time until the program sees it
					}
					if (react && !--react) {
						*(rows ? &g.next_view.row : &g.next_view.pan) = at % 8;
					}
					gfx_stage_pump(&s, now);
					finish();
				}
			}
			if (f > 2) {
				worst = off > worst ? off : worst;
			}
		}
		CHECK_EQ(bad, 0);
		CHECK_EQ(s.late, 0);
		CHECK_EQ(worst, 0);
		if (worst) {
			fprintf(stderr, "  %ux%u: %u lines of an image off, %s\n", out_w, out_h, worst, rows ? "rows" : "pan");
		}
	}
}

// The output's last lines are the status line's, and any below it border: an
// image that reaches into them ends above, and the next is in time (bd bgk).
static void test_covered(void) {
	static const struct {
		uint16_t w, h, blank, lines, covered, below; // the last: under the status line
	} outputs[] = {{720, 400, 49, 400, 16, 0}, {800, 600, 28, 600, 24, 0}, {640, 480, 45, 480, 24, 5}};
	for (unsigned i = 0; i < sizeof outputs / sizeof outputs[0]; ++i) {
		begin(outputs[i].w, outputs[i].h, outputs[i].blank);
		packed(outputs[i].lines, 4, 1, 0);
		g.covered = outputs[i].covered;
		start();
		unsigned bad = 0;
		for (unsigned f = 0; f < 5; ++f) {
			const uint32_t ended = g.ended;
			if (f == 2) {
				bad = 0;
				s.late = s.missed = 0;
			}
			for (unsigned y = 0; y < out_h; ++y) {
				if (y < out_h - g.covered) {
					bad += !line(y);
				} else if (y >= out_h - outputs[i].below) {
					static uint32_t black[512];
					gfx_stage_line(&s, drawn[y & 1], NULL, y, now);
					bad += memcmp(drawn[y & 1], black, out_w * 2u) != 0;
				}
				for (unsigned p = 0; p < (y == 1 ? blank_lines + 1u : 1u) * 8u; ++p) {
					now += LINE_US / 8u;
					gfx_stage_pump(&s, now);
					if (gfx_stage_short(&s, now)) {
						finish();
					}
				}
			}
			CHECK_EQ(g.ended, ended + 1);
		}
		CHECK_EQ(bad, 0);
		CHECK_EQ(s.late, 0);
		CHECK_EQ(s.missed, 0);
	}
}

// Another page: nothing fetched of the old one is shown.
static void test_page(void) {
	begin(800, 600, 28);
	packed(480, 4, 1, 0);
	start();
	frame(2);
	g.next_start = 0x9000;
	CHECK_EQ(frame(2), 0);
	CHECK_EQ(g.packed.start, 0x9000);
	for (unsigned i = 0; i < 480 * 80; ++i) {
		planes[(0x9000 + i) % WORDS] ^= 0x5a5a5a5au; // drawn in: no words of the old frame
	}
	CHECK_EQ(frame(2), 0);
	// And no picture at all.
	g.packed.cols = 0;
	finish();
	CHECK_EQ(frame(2), 0);
	g.packed.cols = 80;
	frame(2);
	CHECK_EQ(frame(2), 0);
	CHECK_EQ(s.late + s.missed, 0);
}

// Another mode in the middle of an image: soon right, and no line late.
static void test_mode(void) {
	begin(800, 600, 28);
	packed(200, 8, 2, 0);
	start();
	frame(2);
	for (unsigned y = 0; y < 300; ++y) {
		line(y);
		between(2);
	}
	text();
	unsigned bad = 0;
	for (unsigned y = 300; y < 600; ++y) {
		bad += !line(y);
		between(2);
	}
	CHECK(bad > 0 && bad < 40);
	CHECK_EQ(frame(2), 0);
	packed(480, 4, 1, 0);
	CHECK_EQ(frame(2), 0);
	CHECK(s.missed > 0);
	// Too few lines for a moment, as while a program sets the registers.
	for (unsigned y = 0; y < 600; ++y) {
		g.packed.place.h = y >= 200 && y < 260 ? 10 : 480;
		line(y);
		between(2);
	}
	CHECK_EQ(frame(2), 0);
	CHECK_EQ(s.late, 0);
	// Blank for some lines, as while a program loads the palette.
	for (unsigned y = 0; y < 600; ++y) {
		g.packed.cols = y >= 200 && y < 260 ? 0 : 80;
		line(y);
		between(2);
	}
	CHECK_EQ(frame(2), 0);
	CHECK_EQ(s.late, 0);
}

// A Mac's 640x480 of 256 colors (bd isx.1): 160 words a line, pixels chunky,
// its colors those of gfx_vga_packed_color, one by one.
static void test_chunky(void) {
	begin(800, 600, 28);
	packed(480, 8, 1, 0);
	g.packed.cols = g.packed.stride = 160;
	g.packed.mask = 0x1ffffu;
	gfx_place_center(&g.packed.place, out_w, out_h, 640, 480, 1, 1);
	for (unsigned i = 0; i < 256; ++i) {
		gfx_vga_packed_color(&g.packed, (uint8_t)i, (i * 257u ^ 0x5a5au) * 0x10001u);
	}
	const unsigned lines = WORDS / 160u; // what the planes here have
	unsigned wrong = 0;
	for (unsigned y = 0; y < lines; ++y) {
		uint32_t px[400];
		gfx_vga_packed_line(&g.packed, px, NULL, g.packed.place.y0 + y);
		const uint16_t *o = (const uint16_t *)(const void *)px;
		for (unsigned x = 0; x < 640; ++x) {
			const unsigned v = ((const uint8_t *)planes)[y * 640u + x];
			wrong += o[g.packed.place.x0 + x] != (uint16_t)(v * 257u ^ 0x5a5au);
		}
		wrong += o[g.packed.place.x0 - 1u] != 0 || o[g.packed.place.x0 + 640u] != 0;
	}
	CHECK_EQ(wrong, 0);
	// The other depths, the leftmost pixel in a byte's high bits.
	for (unsigned bpp = 1; bpp <= 4; bpp *= 2) {
		uint16_t colors[16];
		for (unsigned i = 0; i < 16; ++i) {
			colors[i] = (uint16_t)(i * 4369u ^ 0x1234u);
		}
		g.packed.bpp = (uint8_t)bpp;
		g.packed.chunky = true;
		g.packed.cols = (uint16_t)(20u * bpp);
		gfx_vga_packed_chunky(&g.packed, colors);
		wrong = 0;
		for (unsigned y = 0; y < lines; ++y) {
			uint32_t px[400];
			gfx_vga_packed_line(&g.packed, px, NULL, g.packed.place.y0 + y);
			const uint16_t *o = (const uint16_t *)(const void *)px;
			for (unsigned x = 0; x < 640; ++x) {
				const uint8_t byte = ((const uint8_t *)planes)[y * 640u + x * bpp / 8u];
				const unsigned v = byte >> (8u - bpp - x * bpp % 8u) & ((1u << bpp) - 1u);
				wrong += o[g.packed.place.x0 + x] != colors[v];
			}
			wrong += o[g.packed.place.x0 - 1u] != 0 || o[g.packed.place.x0 + 640u] != 0;
		}
		CHECK_EQ(wrong, 0);
	}
	g.packed.chunky = false;
}

int main(void) {
	RUN(test_chunky);
	RUN(test_packed);
	RUN(test_doubled);
	RUN(test_banks);
	RUN(test_wrap);
	RUN(test_text);
	RUN(test_full_height);
	RUN(test_late);
	RUN(test_short);
	RUN(test_ahead);
	RUN(test_late_doubled);
	RUN(test_view);
	RUN(test_scroll);
	RUN(test_covered);
	RUN(test_page);
	RUN(test_mode);
	return tests_done();
}
