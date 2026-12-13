// The question after a change of the video mode (src/ui/displayask.h).

#include <string.h>

#include "displayask.h"
#include "screen.h"
#include "settings.h"
#include "test.h"
#include "test_helpers.h"

static screen_t screen;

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
	displayask_open(&a, SETTINGS_DISPLAY_800, SETTINGS_DISPLAY_1024, 5000);
	CHECK_EQ(displayask_poll(&a, false, 5000), DISPLAYASK_REDRAW);
	CHECK_EQ(a.seconds, 20);
	CHECK_EQ(displayask_poll(&a, false, 5999), DISPLAYASK_NONE);
	CHECK_EQ(displayask_poll(&a, false, 6000), DISPLAYASK_REDRAW);
	CHECK_EQ(a.seconds, 19);
	CHECK_EQ(displayask_poll(&a, true, 6001), DISPLAYASK_KEEP);
}

static void test_time(void) {
	displayask_t a;
	displayask_open(&a, SETTINGS_DISPLAY_800, SETTINGS_DISPLAY_1024, UINT32_MAX - 1000); // the clock wraps
	CHECK_EQ(displayask_poll(&a, false, 5000), DISPLAYASK_REDRAW);
	CHECK_EQ(displayask_poll(&a, false, DISPLAYASK_MS - 1002), DISPLAYASK_REDRAW);
	CHECK_EQ(a.seconds, 1);
	CHECK_EQ(displayask_poll(&a, false, DISPLAYASK_MS - 1001), DISPLAYASK_BACK);
}

static void test_draw(void) {
	displayask_t a;
	screen_init(&screen, 80, 7, 0);
	displayask_open(&a, SETTINGS_DISPLAY_640X480, SETTINGS_DISPLAY_1024, 0);
	displayask_poll(&a, false, 11000);
	displayask_draw(&a, &screen);
	CHECK(row_has(10, "Display: 640x480"));
	CHECK(row_has(12, "Press any key to keep it."));
	CHECK(row_has(13, "Back to 1024x600 in  9 s"));
}

int main(void) {
	RUN(test_key);
	RUN(test_time);
	RUN(test_draw);
	return tests_done();
}
