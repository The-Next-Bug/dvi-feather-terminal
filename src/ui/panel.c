#include "panel.h"

#include <stdio.h>
#include <string.h>

bool panel_is_save(panel_key_t key, uint8_t c) {
	return key == PANEL_KEY_F10 || (key == PANEL_KEY_BYTE && (c == 's' || c == 'S'));
}

panel_answer_t panel_answer(panel_key_t key, uint8_t c) {
	if (key == PANEL_KEY_ESCAPE) {
		return PANEL_ANSWER_BACK;
	}
	return key != PANEL_KEY_BYTE ? PANEL_ANSWER_NONE
		: c == 'y' || c == 'Y' ? PANEL_ANSWER_YES
		: c == 'n' || c == 'N' ? PANEL_ANSWER_NO
		: PANEL_ANSWER_NONE;
}

panel_text_t panel_text_key(char *text, size_t max, uint8_t c, bool accept) {
	size_t n = strlen(text);
	if (panel_is_backspace(c)) {
		if (n == 0) {
			return PANEL_TEXT_IGNORED;
		}
		text[n - 1] = '\0';
		return PANEL_TEXT_CHANGED;
	}
	if (!accept) {
		return PANEL_TEXT_IGNORED;
	}
	if (n >= max) {
		return PANEL_TEXT_FULL;
	}
	text[n] = (char)c;
	text[n + 1] = '\0';
	return PANEL_TEXT_CHANGED;
}

void panel_step_value(const settings_field_t *it, uint8_t *value, int step) {
	unsigned i = 0;
	while (i < it->n_choices && it->values[i] != *value) {
		++i;
	}
	i = i < it->n_choices ? (i + it->n_choices + (unsigned)step) % it->n_choices : 0;
	*value = it->values[i];
}

void panel_draw_name(screen_t *s, unsigned row, const char *name, bool selected, uint8_t fg, uint8_t bg) {
	char text[SCREEN_MAX_COLS + 1];
	snprintf(text, sizeof text, " %c %s", selected ? '>' : ' ', name);
	for (unsigned c = 0; text[c]; ++c) {
		screen_put_attr(s, PANEL_LEFT + c, row, (uint8_t)text[c], fg, bg, selected ? SCREEN_ATTR_BOLD : 0);
	}
}

void panel_foot_draw(screen_t *s, unsigned top, unsigned rows, const char *message, const char *keys1,
	const char *keys2, uint8_t fg, uint8_t bg) {
	const unsigned at = top + rows - PANEL_FOOT_ROWS;
	if (message) {
		screen_puts(s, PANEL_LEFT + 3, at, message, fg, bg);
	}
	screen_puts(s, PANEL_LEFT + 1, at + 1, keys1, fg, bg);
	screen_puts(s, PANEL_LEFT + 1, at + 2, keys2, fg, bg);
}
