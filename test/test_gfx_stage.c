// gfx_stage.c: a VGA's lines fetched ahead, with a copy of the test's own that
// ends when the test says so.
#include <string.h>

#include "gfx_stage.h"
#include "test.h"

#define WORDS 0x10000u

static uint32_t planes[WORDS];
static gfx_vga_t g;
static gfx_stage_t s;
static uint32_t *to;
static uint32_t from;
static unsigned words, fetches;
static bool running;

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

static void begin(void) {
	for (unsigned i = 0; i < WORDS; ++i) {
		planes[i] = i * 2654435761u;
	}
	memset(&g, 0, sizeof g);
	g.packed.mask = g.text.mask = WORDS - 1u;
	running = false;
	fetches = 0;
	gfx_stage_init(&s, busy, fetch);
}

// 800x600's picture of w x h, 640 pixels in 16 colors or 320 in 256.
static void packed(unsigned h, unsigned bpp, unsigned char_h, uint32_t bank) {
	g.packed_shown = true;
	g.packed.cols = 80;
	g.packed.stride = 80;
	g.packed.char_h = (uint8_t)char_h;
	g.packed.bpp = (uint8_t)bpp;
	g.packed.bank = bank;
	gfx_place_center(&g.packed.place, 800, 600, bpp == 8 ? 320 : 640, h, bpp == 8 ? 2 : 1, h <= 300 ? 2 : 1);
}

// A frame, `pumps` copies done between lines: the words checked. Returns the
// lines that were there.
static unsigned frame(unsigned pumps) {
	unsigned got = 0;
	++g.frames;
	for (unsigned i = 0; i < 2 * pumps; ++i) { // between the frames
		gfx_stage_pump(&s, &g);
		finish();
	}
	for (unsigned y = 0; y < 600; ++y) {
		gfx_stage_run_t run;
		const uint32_t *w = gfx_stage_line(&s, &g, y, &run);
		if (w) {
			++got;
			for (unsigned i = 0; i < run.n; ++i) {
				CHECK_EQ(w[i], planes[gfx_stage_address(&run, i)]);
			}
		}
		for (unsigned i = 0; i < pumps; ++i) {
			gfx_stage_pump(&s, &g);
			finish();
		}
	}
	return got;
}

static void test_packed(void) {
	begin();
	packed(480, 4, 1, 0);
	frame(2); // the first starts with nothing fetched
	const uint32_t missed = s.missed, late = s.late;
	fetches = 0;
	CHECK_EQ(frame(2), 480);
	CHECK_EQ(fetches, 480);
	CHECK_EQ(s.missed, missed);
	CHECK_EQ(s.late, late);
}

// 200 lines doubled: each fetched once.
static void test_doubled(void) {
	begin();
	packed(200, 8, 2, 0);
	g.packed.place.h = 200;
	frame(2);
	fetches = 0;
	CHECK_EQ(frame(1), 200);
	CHECK_EQ(fetches, 100); // char_h 2: two guest lines of the same words
}

// CGA's two banks, and a start address that makes lines wrap in their bank.
static void test_banks(void) {
	begin();
	packed(200, 1, 2, 0x2000);
	g.packed.start = 0x1fd0;
	frame(3);
	const uint32_t missed = s.missed;
	CHECK_EQ(frame(3), 200);
	CHECK_EQ(s.missed, missed);
}

// Lines past the end of the memory go on at its start.
static void test_wrap(void) {
	begin();
	packed(480, 4, 1, 0);
	g.packed.start = WORDS - 1000;
	frame(3);
	CHECK_EQ(frame(3), 480);
	CHECK_EQ(s.late, 0);
}

static void test_text(void) {
	begin();
	g.text.cols = 80;
	g.text.rows = 25;
	g.text.stride = 80;
	g.text.char_h = 16;
	g.text.cell_w = 9;
	gfx_place_center(&g.text.place, 800, 600, 720, 400, 1, 1);
	frame(1);
	fetches = 0;
	CHECK_EQ(frame(1), 400);
	CHECK_EQ(fetches, 25);
}

// A copy that does not end: its line is late, and the picture recovers.
static void test_late(void) {
	begin();
	packed(480, 4, 1, 0);
	frame(2);
	frame(2);
	const uint32_t missed = s.missed;
	CHECK_EQ(s.late, 0);
	CHECK(s.least >= 1);
	unsigned got = 0;
	++g.frames;
	for (unsigned y = 0; y < 600; ++y) {
		gfx_stage_run_t run;
		got += gfx_stage_line(&s, &g, y, &run) != NULL;
		gfx_stage_pump(&s, &g);
		if (y < 200 || y >= 230) {
			finish();
			gfx_stage_pump(&s, &g);
			finish();
		}
	}
	CHECK(s.late + s.missed - missed > 0);
	CHECK(got < 480 && got > 430);
	CHECK_EQ(s.least, 0);
	CHECK_EQ(frame(2), 480);
	CHECK(s.ready >= GFX_STAGE_SLOTS - 1u);
}

// Another page: what was fetched of the old one is not shown.
static void test_page(void) {
	begin();
	packed(480, 4, 1, 0);
	frame(2);
	frame(2);
	const uint32_t missed = s.missed;
	g.packed.start = 0x9000; // as the frame ended: nothing of it fetched yet
	CHECK_EQ(frame(2), 480); // the words are checked in frame
	CHECK_EQ(s.missed, missed);
	for (unsigned i = 0; i < 480 * 80; ++i) {
		planes[(0x9000 + i) % WORDS] ^= 0x5a5a5a5au; // drawn in: no words of the old frame
	}
	CHECK_EQ(frame(2), 480);
	// And no picture at all.
	g.packed.cols = 0;
	finish();
	CHECK_EQ(frame(2), 0);
	g.packed.cols = 80;
	frame(2);
	CHECK_EQ(frame(2), 480);
}

int main(void) {
	RUN(test_packed);
	RUN(test_doubled);
	RUN(test_banks);
	RUN(test_wrap);
	RUN(test_text);
	RUN(test_late);
	RUN(test_page);
	return tests_done();
}
