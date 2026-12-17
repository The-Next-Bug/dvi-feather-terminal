#include "displayask.h"

#include <stdio.h>
#include <string.h>

#include "font.h"
#include "palette.h"

void displayask_open(displayask_t *a, const char *name, const char *previous, uint32_t now_ms) {
	*a = (displayask_t){.name = name, .previous = previous, .end_ms = now_ms + DISPLAYASK_MS};
}

displayask_action_t displayask_poll(displayask_t *a, bool key, uint32_t now_ms) {
	if (key) {
		return DISPLAYASK_KEEP;
	}
	const int32_t left_ms = (int32_t)(a->end_ms - now_ms);
	if (left_ms <= 0) {
		return DISPLAYASK_BACK;
	}
	const unsigned seconds = ((unsigned)left_ms + 999) / 1000;
	if (seconds == a->seconds) {
		return DISPLAYASK_NONE;
	}
	a->seconds = seconds;
	return DISPLAYASK_REDRAW;
}

// A row of the box: between its corners or sides, fill.
static void box_row(screen_t *s, unsigned row, uint8_t left, uint8_t fill, uint8_t right, uint8_t border, uint8_t bg) {
	const unsigned col = (s->cols - DISPLAYASK_COLS) / 2;
	screen_put(s, col, row, left, border, bg);
	for (unsigned c = 1; c < DISPLAYASK_COLS - 1; ++c) {
		screen_put(s, col + c, row, fill, border, bg);
	}
	screen_put(s, col + DISPLAYASK_COLS - 1, row, right, border, bg);
}

static void centered(screen_t *s, unsigned row, const char *text, uint8_t fg, uint8_t bg) {
	screen_puts(s, (s->cols - (unsigned)strlen(text)) / 2, row, text, fg, bg);
}

void displayask_draw(const displayask_t *a, screen_t *s, uint8_t fg, uint8_t bg, uint8_t border) {
	const uint8_t line = GLYPH_DEC_GRAPHICS('q'), side = GLYPH_DEC_GRAPHICS('x');
	char text[DISPLAYASK_COLS - 1];
	box_row(s, DISPLAYASK_TOP, GLYPH_DEC_GRAPHICS('l'), line, GLYPH_DEC_GRAPHICS('k'), border, bg);
	for (unsigned r = 1; r < DISPLAYASK_ROWS - 1; ++r) {
		box_row(s, DISPLAYASK_TOP + r, side, ' ', side, border, bg);
	}
	box_row(s, DISPLAYASK_TOP + DISPLAYASK_ROWS - 1, GLYPH_DEC_GRAPHICS('m'), line, GLYPH_DEC_GRAPHICS('j'), border, bg);
	snprintf(text, sizeof text, "Display: %s", a->name);
	centered(s, DISPLAYASK_TOP + 1, text, PALETTE_BOLD_TEXT, bg);
	centered(s, DISPLAYASK_TOP + 3, "Press any key to keep it.", fg, bg);
	snprintf(text, sizeof text, "Back to %s in %2u s", a->previous, a->seconds);
	centered(s, DISPLAYASK_TOP + 4, text, fg, bg);
}
