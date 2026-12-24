#ifndef BIOS_TEST_H
#define BIOS_TEST_H

// What the set-up frame's tests share (test_bios.c, test_bios_widgets.c): a
// frame b on screen, keys typed into it at the time now, and looks at what
// it drew. Include after test.h.

#include <stdint.h>
#include <string.h>

#include "bios.h"
#include "screen.h"

static screen_t screen = {.lines = SCREEN_LINES};
static uint32_t now;
static bios_t b;

static inline bios_event_t keys(const char *bytes) {
	bios_event_t e = BIOS_EVENT_NONE;
	for (const char *p = bytes; *p; ++p) {
		bios_event_t got = bios_input(&b, (uint8_t)*p, now);
		if (got != BIOS_EVENT_NONE) {
			e = got;
		}
	}
	return e;
}

static inline bios_event_t escape(void) {
	keys("\x1b");
	now += BIOS_ESC_TIMEOUT_MS;
	return bios_tick(&b, now);
}

#define TAB "\t"
#define BACKTAB "\x1b[Z"
#define UP "\x1b[A"
#define DOWN "\x1b[B"
#define RIGHT "\x1b[C"
#define LEFT "\x1b[D"
#define F9 "\x1b[20~"
#define F10 "\x1b[21~"

static inline void row_text(unsigned row, char *text) {
	for (unsigned c = 0; c < screen.cols; ++c) {
		uint8_t g = screen_line(&screen, row)->glyph[c];
		text[c] = (char)(g < 32 || g > 126 ? ' ' : g);
	}
	text[screen.cols] = '\0';
}

static inline bool shows(const char *want) {
	char text[SCREEN_MAX_COLS + 1];
	for (unsigned r = 0; r < SCREEN_ROWS; ++r) {
		row_text(r, text);
		if (strstr(text, want)) {
			return true;
		}
	}
	return false;
}

// The row of the screen that has want, or -1.
static inline int row_of(const char *want) {
	char text[SCREEN_MAX_COLS + 1];
	for (unsigned r = 0; r < SCREEN_ROWS; ++r) {
		row_text(r, text);
		if (strstr(text, want)) {
			return (int)r;
		}
	}
	return -1;
}

// Whether a row is drawn selected (the bar's colors at its name).
static inline bool selected(const char *name) {
	int r = row_of(name);
	return r >= 0 && screen_line(&screen, (unsigned)r)->bg[2] == 4;
}

// Down to a row of the Display tab.
static inline void select_row(const char *name) {
	for (unsigned i = 0; i < 20 && !selected(name); ++i) {
		keys(DOWN);
	}
	CHECK(selected(name));
}

#endif
