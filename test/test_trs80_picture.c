// The TRS-80's screen (src/trs80/trs80_picture.c, bd k3o.4): what its modes
// put where in the output. TRS80_SHEETS=<directory> also writes every
// character in each mode as pictures (PPM), to look at.

#include <stdio.h>
#include <string.h>

#include "gfx.h"
#include "test.h"
#include "trs80_font.h"
#include "trs80_internal.h"
#include "trs80_picture.h"

// Ports 84h and ECh and the CRTC's start address (high, low) are put there
// from this RAM, over and over.
#define REGS 0x8000
static const uint8_t program[] = {
	0x3a, 0x00, 0x80, 0xd3, 0x84,             // 0000: LD A,(8000); OUT (84),A
	0x3a, 0x01, 0x80, 0xd3, 0xec,             // LD A,(8001); OUT (EC),A
	0x3e, 0x0c, 0xd3, 0x88,                   // LD A,12; OUT (88),A
	0x3a, 0x02, 0x80, 0xd3, 0x89,             // LD A,(8002); OUT (89),A
	0x3e, 0x0d, 0xd3, 0x88,                   // LD A,13; OUT (88),A
	0x3a, 0x03, 0x80, 0xd3, 0x89,             // LD A,(8003); OUT (89),A
	0x18, 0xe2,                               // JR 0000
};

#define OPT_80 0x04
#define OPT_INVERSE 0x08
#define MODE_WIDE 0x04
#define MODE_SPECIAL 0x08

static uint8_t rom[TRS80_ROM_SIZE], ram[128 * 1024];
static uint64_t now_us;
static gfx_cells_t *picture;
static unsigned width, height;
static uint32_t line[1024 / 2];

static uint64_t clock_us(void) {
	return now_us;
}

static void update(void) {
	now_us += 1000;
	trs80_run(1000);
	trs80_picture_update();
}

static void set(unsigned options, unsigned mode, unsigned start) {
	ram[REGS] = (uint8_t)options;
	ram[REGS + 1] = (uint8_t)mode;
	ram[REGS + 2] = (uint8_t)(start >> 8);
	ram[REGS + 3] = (uint8_t)start;
	update();
	trs80_picture_frame(picture, 0);
	update();
}

static void boot(unsigned w, unsigned h, unsigned bottom) {
	memset(rom, 0xff, sizeof rom);
	memcpy(rom, program, sizeof program);
	trs80_start(&(trs80_config_t){.clock_us = clock_us, .rom = rom, .ram = ram, .ram_kb = 128});
	memset(trs80_video_ram, ' ', TRS80_VIDEO_SIZE);
	width = w;
	height = h;
	picture = trs80_picture_init(w, h, bottom);
}

static uint16_t pixel(unsigned x, unsigned y) {
	gfx_cells_line(picture, line, NULL, y);
	return (uint16_t)(line[x / 2] >> 16 * (x & 1));
}

// The cell at x0, y0 shows that glyph at xs x ys.
static bool shows(unsigned x0, unsigned y0, const uint16_t *glyph, unsigned rows, unsigned xs, unsigned ys,
	bool inverse) {
	for (unsigned y = 0; y < rows * ys; ++y) {
		gfx_cells_line(picture, line, NULL, y0 + y);
		for (unsigned x = 0; x < 8 * xs; ++x) {
			bool on = (glyph[y / ys] >> x / xs & 1) != inverse;
			uint16_t px = (uint16_t)(line[(x0 + x) / 2] >> 16 * ((x0 + x) & 1));
			if (px != (on ? 0xffff : 0)) {
				return false;
			}
		}
	}
	return true;
}

static void place(unsigned x0, unsigned y0, unsigned w, unsigned h) {
	const gfx_place_t *p = &picture->place;
	CHECK_EQ(p->x0, x0);
	CHECK_EQ(p->y0, y0);
	CHECK_EQ(p->w * p->xs, w);
	CHECK_EQ(p->h * p->ys, h);
	CHECK_EQ(p->out_w, width);
	CHECK_EQ(p->out_h, height);
}

static void test_places(void) {
	CHECK(trs80_picture_status(600, 24));
	CHECK(!trs80_picture_status(480, 19));
	CHECK(trs80_picture_status(576, 24));
	boot(1024, 600, 24);
	place(0, 0, 1024, 576);
	set(OPT_80, MODE_SPECIAL, 0);
	place(192, 48, 640, 480);
	set(0, MODE_SPECIAL, 0);
	place(0, 0, 1024, 576);
	boot(800, 600, 24);
	place(144, 96, 512, 384);
	set(OPT_80, MODE_SPECIAL, 0);
	place(80, 48, 640, 480);
	boot(640, 480, 0);
	place(64, 48, 512, 384);
	set(OPT_80, MODE_SPECIAL, 0);
	place(0, 0, 640, 480);
	set(OPT_80, MODE_SPECIAL | MODE_WIDE, 0);
	place(0, 0, 640, 480);
	boot(720, 576, 24);
	set(OPT_80, MODE_SPECIAL, 0);
	place(40, 36, 640, 480);
}

static void test_characters(void) {
	boot(1024, 600, 24);
	for (unsigned c = 0; c < 256; ++c) {
		trs80_video_ram[c] = (uint8_t)c;
	}
	for (unsigned special = 0; special < 2; ++special) {
		set(0, special ? MODE_SPECIAL : 0, 0);
		for (unsigned c = 0; c < 256; ++c) {
			unsigned g = c >= 0xc0 && !special ? c + 64 : c;
			CHECK(shows(c % 64 * 16, c / 64 * 36, trs80_font_12 + g * 12, 12, 2, 3, false));
		}
		set(OPT_80, special ? MODE_SPECIAL : 0, 0);
		for (unsigned c = 0; c < 256; ++c) {
			unsigned g = c >= 0xc0 && !special ? c + 64 : c;
			CHECK(shows(192 + c % 80 * 8, 48 + c / 80 * 20, trs80_font_10 + g * 10, 10, 1, 2, false));
		}
	}
	set(OPT_80 | OPT_INVERSE, 0, 0); // and the other set does not matter
	for (unsigned c = 0; c < 256; ++c) {
		CHECK(shows(192 + c % 80 * 8, 48 + c / 80 * 20, trs80_font_10 + c % 128 * 10, 10, 1, 2, c >= 128));
	}
}

// Every other cell, twice as wide.
static void test_wide(void) {
	boot(1024, 600, 24);
	memcpy(trs80_video_ram, "AxBx", 4);
	memcpy(trs80_video_ram + 64, "C", 1);
	set(0, MODE_SPECIAL | MODE_WIDE, 0);
	CHECK(shows(0, 0, trs80_font_12 + 'A' * 12, 12, 4, 3, false));
	CHECK(shows(32, 0, trs80_font_12 + 'B' * 12, 12, 4, 3, false));
	CHECK(shows(0, 36, trs80_font_12 + 'C' * 12, 12, 4, 3, false));
	memcpy(trs80_video_ram + 80, "D", 1);
	set(OPT_80, MODE_SPECIAL | MODE_WIDE, 0);
	CHECK(shows(192 + 16, 48, trs80_font_10 + 'B' * 10, 10, 2, 2, false));
	CHECK(shows(192, 48 + 20, trs80_font_10 + 'D' * 10, 10, 2, 2, false));
}

// The second page, and the end of the memory running on into its start.
static void test_start(void) {
	boot(1024, 600, 24);
	trs80_video_ram[0] = 'A';
	trs80_video_ram[0x400] = 'B';
	trs80_video_ram[0x3ff] = 'C';
	set(0, MODE_SPECIAL, 0x400);
	CHECK(shows(0, 0, trs80_font_12 + 'B' * 12, 12, 2, 3, false));
	CHECK_EQ(trs80_picture_char(0, 0), 'B');
	set(0, MODE_SPECIAL, 0x7c0);
	CHECK(shows(0, 36, trs80_font_12 + 'A' * 12, 12, 2, 3, false));
	CHECK_EQ(trs80_picture_char(0, 1), 'A');
	set(0, MODE_SPECIAL, 0);
	CHECK(shows(63 * 16, 15 * 36, trs80_font_12 + 'C' * 12, 12, 2, 3, false));
	CHECK_EQ(trs80_picture_char(64, 0), 0);
	CHECK_EQ(trs80_picture_char(0, 16), 0);
}

// What the program writes shows, and a new mode at the next frame.
static void test_changes(void) {
	boot(1024, 600, 24);
	set(0, MODE_SPECIAL, 0);
	CHECK_EQ(pixel(0, 0), 0);
	trs80_video_ram[0] = 0xbf;
	CHECK_EQ(pixel(0, 0), 0);
	trs80_picture_update();
	CHECK_EQ(pixel(0, 0), 0xffff);
	ram[REGS] = OPT_80;
	update();
	update();
	CHECK_EQ(picture->cols, 64);
	ram[REGS] = 0; // and back before core 1 has seen it
	update();
	CHECK_EQ(picture->cols, 64);
	trs80_picture_frame(picture, 1);
	CHECK_EQ(picture->cols, 80);
	update();
	trs80_picture_frame(picture, 2);
	CHECK_EQ(picture->cols, 64);
	CHECK_EQ(pixel(0, 0), 0xffff);
}

// The font itself: no character empty but the spaces and the first block, the
// blocks join, and none lost its top in the lower cells.
static void test_font(void) {
	for (unsigned g = 0; g < TRS80_GLYPHS; ++g) {
		unsigned high = 0, low = 0;
		for (unsigned r = 0; r < 12; ++r) {
			high += (unsigned)__builtin_popcount(trs80_font_12[g * 12 + r]);
			CHECK(trs80_font_12[g * 12 + r] < 0x100);
		}
		for (unsigned r = 0; r < 10; ++r) {
			low += (unsigned)__builtin_popcount(trs80_font_10[g * 10 + r]);
		}
		CHECK_EQ(high == 0, g == ' ' || g == 0x80);
		CHECK_EQ(low == 0, g == ' ' || g == 0x80);
		if (g < 0x80 || g >= 0xc0) {
			CHECK(low >= high * 3 / 4);
		}
	}
	for (unsigned r = 0; r < 12; ++r) {
		CHECK_EQ(trs80_font_12[0xbf * 12 + r], 0xff);
		CHECK_EQ(trs80_font_12[0x95 * 12 + r], 0x0f);              // the left half
		CHECK_EQ(trs80_font_12[0x84 * 12 + r], r / 4 == 1 ? 0x0f : 0); // the middle left
	}
}

static void sheet(const char *dir, const char *name) {
	char path[512];
	snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
	FILE *f = fopen(path, "wb");
	CHECK(f != NULL);
	if (!f) {
		return;
	}
	fprintf(f, "P6\n%u %u\n255\n", width, height);
	for (unsigned y = 0; y < height; ++y) {
		gfx_cells_line(picture, line, NULL, y);
		for (unsigned x = 0; x < width; ++x) {
			int v = (line[x / 2] >> 16 * (x & 1) & 0xffff) ? 255 : 0;
			fputc(v, f);
			fputc(v, f);
			fputc(v, f);
		}
	}
	fclose(f);
}

// Every character, spaced, and some text.
static void test_sheets(void) {
	const char *dir = getenv("TRS80_SHEETS");
	if (!dir || !*dir) {
		return;
	}
	boot(1024, 600, 24);
	for (unsigned cols = 64; cols <= 80; cols += 16) {
		memset(trs80_video_ram, ' ', TRS80_VIDEO_SIZE);
		for (unsigned c = 0; c < 256; ++c) {
			trs80_video_ram[c / 32 * cols + c % 32 * 2] = (uint8_t)c;
		}
		static const char *const text[] = {
			"Cass ?  Memory Size?  Radio Shack Model III Basic  (c) '80 Tandy", "READY",
			">10 PRINT \"The quick brown fox jumps over 1,234 lazy dogs\"", ">20 FOR I=128 TO 191:PRINT CHR$(I);:NEXT",
		};
		for (unsigned i = 0; i < 4; ++i) {
			memcpy(trs80_video_ram + (9 + i) * cols, text[i], strlen(text[i]));
		}
		for (unsigned c = 0; c < 64; ++c) {
			trs80_video_ram[14 * cols + c] = (uint8_t)(0x80 + c);
		}
		const unsigned options = cols == 80 ? OPT_80 : 0;
		set(options, MODE_SPECIAL, 0);
		sheet(dir, cols == 80 ? "80x24" : "64x16");
		set(options, 0, 0);
		sheet(dir, cols == 80 ? "80x24-alternate" : "64x16-alternate");
	}
	set(OPT_80 | OPT_INVERSE, MODE_SPECIAL, 0);
	sheet(dir, "80x24-inverse");
}

int main(void) {
	RUN(test_places);
	RUN(test_characters);
	RUN(test_wide);
	RUN(test_start);
	RUN(test_changes);
	RUN(test_font);
	RUN(test_sheets);
	return tests_done();
}
