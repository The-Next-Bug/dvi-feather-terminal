#include "displayask.h"

#include <stdio.h>
#include <string.h>

#include "palette.h"
#include "settings.h"

#define ROWS 4
#define TOP ((SCREEN_ROWS - 1) / 2 - 2)

void displayask_open(displayask_t *a, uint8_t display, uint8_t previous, uint32_t now_ms) {
	*a = (displayask_t){.display = display, .previous = previous, .end_ms = now_ms + DISPLAYASK_MS};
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

static void centered(screen_t *s, unsigned row, const char *text, uint8_t fg) {
	screen_puts(s, (s->cols - (unsigned)strlen(text)) / 2, row, text, fg, PALETTE_BACKGROUND);
}

void displayask_draw(const displayask_t *a, screen_t *s) {
	char text[40];
	for (unsigned r = TOP; r < TOP + ROWS; ++r) {
		screen_clear_line(s, r, PALETTE_TEXT, PALETTE_BACKGROUND);
	}
	snprintf(text, sizeof text, "Display: %s", settings_display_name(a->display));
	centered(s, TOP, text, PALETTE_BOLD_TEXT);
	centered(s, TOP + 2, "Press any key to keep it.", PALETTE_TEXT);
	snprintf(text, sizeof text, "Back to %s in %2u s", settings_display_name(a->previous), a->seconds);
	centered(s, TOP + 3, text, PALETTE_TEXT);
}
