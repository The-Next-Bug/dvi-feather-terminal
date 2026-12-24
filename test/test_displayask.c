// The question after a change of the video mode (src/ui/displayask.h).

#include <string.h>

#include "displayask.h"
#include "font.h"
#include "palette.h"
#include "screen.h"
#include "test.h"
#include "test_helpers.h"

static screen_t screen = {.lines = SCREEN_LINES};

static bool row_has(unsigned row, const char *want) {
	char text[SCREEN_MAX_COLS + 1];
	for (unsigned c = 0; c < screen.cols; ++c) {
		uint8_t g = screen_glyph(&screen, c, row);
		text[c] = (char)(g ? g : ' ');
	}
	text[screen.cols] = '\0';
	return strstr(text, want) != NULL;
}

static void test_key(void) {
	displayask_t a;
	displayask_open(&a, "800x600", "1024x600", 5000);
	CHECK_EQ(displayask_poll(&a, false, 5000), DISPLAYASK_REDRAW);
	CHECK_EQ(a.seconds, 20);
	CHECK_EQ(displayask_poll(&a, false, 5999), DISPLAYASK_NONE);
	CHECK_EQ(displayask_poll(&a, false, 6000), DISPLAYASK_REDRAW);
	CHECK_EQ(a.seconds, 19);
	CHECK_EQ(displayask_poll(&a, true, 6001), DISPLAYASK_KEEP);
}

static void test_time(void) {
	displayask_t a;
	displayask_open(&a, "800x600", "1024x600", UINT32_MAX - 1000); // the clock wraps
	CHECK_EQ(displayask_poll(&a, false, 5000), DISPLAYASK_REDRAW);
	CHECK_EQ(displayask_poll(&a, false, DISPLAYASK_MS - 1002), DISPLAYASK_REDRAW);
	CHECK_EQ(a.seconds, 1);
	CHECK_EQ(displayask_poll(&a, false, DISPLAYASK_MS - 1001), DISPLAYASK_BACK);
}

static void test_draw(void) {
	for (unsigned cols = 80; cols <= 132; cols += 52) {
		displayask_t a;
		screen_init(&screen, cols, 7, 0);
		for (unsigned r = 0; r < SCREEN_ROWS; ++r) {
			for (unsigned c = 0; c < cols; ++c) {
				screen_put(&screen, c, r, '#', 7, 0);
			}
		}
		displayask_open(&a, "640x480", "1024x600", 0);
		displayask_poll(&a, false, 11000);
		displayask_draw(&a, &screen, 7, 0, 4);
		CHECK(row_has(DISPLAYASK_TOP + 1, "  Display: 640x480  "));
		CHECK(row_has(DISPLAYASK_TOP + 3, "  Press any key to keep it.  "));
		CHECK(row_has(DISPLAYASK_TOP + 4, "  Back to 1024x600 in  9 s  "));
		// A box in the middle, with the same margin all round, and no more.
		const unsigned left = (cols - 40) / 2, bottom = DISPLAYASK_TOP + DISPLAYASK_ROWS - 1;
		CHECK_EQ(DISPLAYASK_TOP, SCREEN_ROWS - 1 - 1 - bottom);
		CHECK_EQ(screen_glyph(&screen, left, DISPLAYASK_TOP), GLYPH_DEC_GRAPHICS('l'));
		CHECK_EQ(screen_glyph(&screen, left + 39, bottom), GLYPH_DEC_GRAPHICS('j'));
		for (unsigned r = 0; r < SCREEN_ROWS; ++r) {
			const bool in = r >= DISPLAYASK_TOP && r <= bottom;
			CHECK_EQ(screen_glyph(&screen, left - 1, r), '#');
			CHECK_EQ(screen_glyph(&screen, left + 40, r), '#');
			CHECK_EQ(screen_glyph(&screen, left + 2, r) == '#', !in);
		}
	}
}

int main(void) {
	RUN(test_key);
	RUN(test_time);
	RUN(test_draw);
	return tests_done();
}
