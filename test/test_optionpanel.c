// A program's settings panel (src/ui/optionpanel.c, bd k3o.13): choices in
// effect at once, kept or put back, and the video mode that only a key keeps.
#include <string.h>

#include "optionpanel.h"
#include "test.h"
#include "test_helpers.h"

static uint8_t values[3];
static unsigned changes, modes;
static uint8_t mode_shown;

static void changed(void) {
	++changes;
}
static void set_display(void) {
	++modes;
	mode_shown = values[1];
}

static const settings_field_t color = {"Color", 2, {5, 7}, {"red", "blue"}, SETTINGS_PAGE_NONE};
static const settings_field_t display = {"Display", 4, {1, 4, 2, 3}, {"low", "odd", "middle", "high"}, SETTINGS_PAGE_NONE};
static const settings_field_t speed = {"Speed", 5, {0, 1, 2, 4, 64}, {"own", "1", "2", "4", "8"}, SETTINGS_PAGE_NONE};
static const optionpanel_field_t fields[] = {{&color, 0}, {&display, .without = 1u << 4}, {&speed, 0}};
static optionpanel_program_t program = {
	.title = "The settings", .menu = "the settings", .fields = fields, .n = 3, .values = values, .display = 1,
	.changed = changed, .set_display = set_display,
};

static optionpanel_t panel;
static screen_t screen;

static void open(void) {
	memcpy(values, (uint8_t[]){5, 1, 64}, sizeof values);
	changes = modes = 0;
	mode_shown = 1;
	optionpanel_open(&panel, &program);
}

// The last byte's answer, at now_ms.
static optionpanel_action_t keys(const char *bytes, uint32_t now_ms) {
	optionpanel_action_t a = OPTIONPANEL_NONE;
	for (; *bytes; ++bytes) {
		a = optionpanel_input(&panel, (uint8_t)*bytes, now_ms);
	}
	return a;
}

#define UP "\x1b[A"
#define DOWN "\x1b[B"
#define RIGHT "\x1b[C"
#define LEFT "\x1b[D"

static bool shown(const char *want) {
	screen_init(&screen, 80, 7, 0);
	optionpanel_draw(&panel, &screen, 10, 7, 0, 4);
	for (unsigned r = 0; r < SCREEN_ROWS; ++r) {
		char line[81] = "";
		for (unsigned c = 0; c < 80; ++c) {
			line[c] = (char)screen_glyph(&screen, c, r);
		}
		if (strstr(line, want)) {
			return true;
		}
	}
	return false;
}

static void test_choices(void) {
	open();
	CHECK(shown("The settings") && shown("> Color") && shown(" red   blue ") && shown("< 8 >"));
	CHECK_EQ(keys(RIGHT, 0), OPTIONPANEL_REDRAW);
	CHECK_EQ(values[0], 7);
	CHECK_EQ(changes, 1);
	CHECK_EQ(keys(" ", 0), OPTIONPANEL_REDRAW); // round
	CHECK_EQ(values[0], 5);
	keys(UP RIGHT, 0); // round to the last row, and its first choice
	CHECK_EQ(values[2], 0);
	keys(LEFT LEFT, 0);
	CHECK_EQ(values[2], 4);
	CHECK(shown("> Speed") && shown("< 4 >"));
	CHECK_EQ(keys("x", 0), OPTIONPANEL_NONE);
	CHECK_EQ(keys("\r", 0), OPTIONPANEL_CLOSE);
	CHECK_EQ(values[2], 4);
	CHECK_EQ(modes, 0);
}

// A choice the program is without: stepped over, not shown, not valid.
static void test_without(void) {
	open();
	CHECK(shown("> Color") && shown(" low   middle   high ") && !shown("odd"));
	keys(DOWN RIGHT, 0);
	CHECK_EQ(values[1], 2);
	keys(LEFT, 0);
	CHECK_EQ(values[1], 1);
	CHECK(optionpanel_offered(&fields[1], 3) && !optionpanel_offered(&fields[1], 4));
	CHECK(optionpanel_offered(&fields[2], 64) && !optionpanel_offered(&fields[2], 3));
}

static void test_escape(void) {
	open();
	keys(RIGHT DOWN RIGHT DOWN RIGHT, 100);
	CHECK_EQ(changes, 2); // not the video mode's
	CHECK_EQ(keys("\x1b", 100), OPTIONPANEL_NONE);
	CHECK_EQ(optionpanel_tick(&panel, 120), OPTIONPANEL_NONE);
	CHECK_EQ(optionpanel_tick(&panel, 100 + PANEL_ESC_TIMEOUT_MS), OPTIONPANEL_CLOSE);
	CHECK_EQ(values[0], 5);
	CHECK_EQ(values[1], 1);
	CHECK_EQ(values[2], 64);
	CHECK_EQ(changes, 3);
	CHECK_EQ(modes, 0);
}

static void test_display(void) {
	open();
	keys(DOWN RIGHT, 0);
	CHECK_EQ(modes, 0);
	CHECK(shown("Return changes to it"));
	CHECK_EQ(keys("\r", 1000), OPTIONPANEL_MODE);
	CHECK_EQ(mode_shown, 2);
	CHECK(shown("Display: middle") && shown("Press any key to keep it.") && shown("Back to low in 20 s"));
	CHECK(!shown("The settings")); // over the program's picture alone
	CHECK_EQ(optionpanel_tick(&panel, 1000), OPTIONPANEL_NONE);
	CHECK_EQ(optionpanel_tick(&panel, 1000 + DISPLAYASK_MS - 1), OPTIONPANEL_REDRAW);
	CHECK(shown("in  1 s"));
	CHECK_EQ(optionpanel_tick(&panel, 1000 + DISPLAYASK_MS), OPTIONPANEL_MODE); // no key
	CHECK_EQ(mode_shown, 1);
	CHECK_EQ(values[1], 1);
	CHECK(shown("No key came"));

	CHECK_EQ(optionpanel_other_key(&panel), OPTIONPANEL_NONE);

	// Any key, whole: none of its bytes are left for whoever is next.
	keys(RIGHT "\r", 20000);
	CHECK_EQ(keys("\x1b[", 21000), OPTIONPANEL_NONE);
	CHECK_EQ(keys("C", 21000), OPTIONPANEL_CLOSE);
	CHECK_EQ(values[1], 2);
	CHECK_EQ(mode_shown, 2);

	// Escape too: the picture is there.
	open();
	keys(DOWN RIGHT "\r", 0);
	keys("\x1b", 500);
	CHECK_EQ(optionpanel_tick(&panel, 500 + PANEL_ESC_TIMEOUT_MS), OPTIONPANEL_CLOSE);
	CHECK_EQ(values[1], 2);

	// One without bytes (the shell's F12).
	open();
	keys(DOWN RIGHT "\r", 0);
	CHECK_EQ(optionpanel_other_key(&panel), OPTIONPANEL_CLOSE);
	CHECK_EQ(values[1], 2);

	// Changed and back: nothing to ask.
	open();
	CHECK_EQ(keys(DOWN RIGHT LEFT "\r", 0), OPTIONPANEL_CLOSE);
	CHECK_EQ(modes, 0);
}

// A program without one: every row as any other.
static void test_no_display(void) {
	program.display = program.n;
	open();
	keys(DOWN RIGHT, 0);
	CHECK_EQ(changes, 1);
	CHECK(!shown("Return changes"));
	CHECK_EQ(keys("\r", 0), OPTIONPANEL_CLOSE);
	CHECK_EQ(modes, 0);
	program.display = 1;
}

int main(void) {
	RUN(test_choices);
	RUN(test_without);
	RUN(test_escape);
	RUN(test_display);
	RUN(test_no_display);
	return tests_done();
}
