#include "panel.h"

#include <stdio.h>
#include <string.h>

void panel_keys_reset(panel_keys_t *k) {
	k->state = 0;
	k->param = 0;
	k->more = false;
}

// The key a sequence's final byte (and first parameter, for ~) names.
static panel_key_t final_key(uint8_t final, uint8_t param) {
	switch (final) {
	case 'A':
		return PANEL_KEY_UP;
	case 'B':
		return PANEL_KEY_DOWN;
	case 'C':
		return PANEL_KEY_RIGHT;
	case 'D':
		return PANEL_KEY_LEFT;
	case 'H':
		return PANEL_KEY_HOME;
	case 'F':
		return PANEL_KEY_END;
	case '~':
		switch (param) {
		case 1:
		case 7:
			return PANEL_KEY_HOME;
		case 2:
			return PANEL_KEY_INSERT;
		case 3:
			return PANEL_KEY_DELETE;
		case 4:
		case 8:
			return PANEL_KEY_END;
		case 5:
			return PANEL_KEY_PAGE_UP;
		case 6:
			return PANEL_KEY_PAGE_DOWN;
		case 21:
			return PANEL_KEY_F10;
		default:
			return PANEL_KEY_OTHER;
		}
	default:
		return PANEL_KEY_OTHER;
	}
}

panel_key_t panel_keys_input(panel_keys_t *k, uint8_t c, uint32_t now_ms) {
	if (k->state == 1) {
		if (c == '[' || c == 'O') {
			k->state = 2;
			k->param = 0;
			k->more = false;
			return PANEL_KEY_NONE;
		}
		k->state = 0;
		// ESC and something else: the Escape key (or Alt+key), unless the
		// ESC already counted as one.
		if (!k->escape_at_once) {
			return PANEL_KEY_ESCAPE;
		}
	} else if (k->state == 2) {
		// Parameters (ESC [ 2 ~, ESC [ 1 ; 5 A) up to the final byte.
		if (c >= 0x40 && c <= 0x7e) {
			k->state = 0;
			return final_key(c, k->param);
		}
		if (c >= '0' && c <= '9' && !k->more) {
			unsigned v = k->param * 10u + (unsigned)(c - '0');
			k->param = (uint8_t)(v > 255 ? 255 : v);
		} else if (c == ';') {
			k->more = true; // only the first parameter counts
		}
		return PANEL_KEY_NONE;
	}
	if (c == 0x1b) {
		k->state = 1;
		k->esc_ms = now_ms;
		return k->escape_at_once ? PANEL_KEY_ESCAPE : PANEL_KEY_NONE;
	}
	return PANEL_KEY_BYTE;
}

bool panel_keys_tick(panel_keys_t *k, uint32_t now_ms) {
	if (k->state == 1 && !k->escape_at_once && now_ms - k->esc_ms >= PANEL_ESC_TIMEOUT_MS) {
		k->state = 0;
		return true;
	}
	return false;
}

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
