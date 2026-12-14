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

void panel_step_choice(settings_t *v, unsigned f, int step) {
	panel_step_value(&settings_fields[f], settings_field(v, f), step);
}

void panel_draw_name(screen_t *s, unsigned row, const char *name, bool selected, uint8_t fg, uint8_t bg) {
	char text[SCREEN_MAX_COLS + 1];
	snprintf(text, sizeof text, " %c %s", selected ? '>' : ' ', name);
	for (unsigned c = 0; text[c]; ++c) {
		screen_put_attr(s, PANEL_LEFT + c, row, (uint8_t)text[c], fg, bg, selected ? SCREEN_ATTR_BOLD : 0);
	}
}

void panel_draw_text(screen_t *s, unsigned col, unsigned row, const char *text, const char *none, bool selected,
	uint8_t fg, uint8_t bg) {
	screen_puts(s, col, row, text[0] || selected ? text : none, fg, bg);
	if (selected) {
		screen_put(s, col + (unsigned)strlen(text), row, ' ', bg, fg);
	}
}

unsigned panel_draw_choice(screen_t *s, unsigned col, unsigned row, const char *label, bool on, uint8_t fg,
	uint8_t bg) {
	char text[SCREEN_MAX_COLS + 1];
	snprintf(text, sizeof text, " %s ", label);
	screen_puts(s, col, row, text, on ? bg : fg, on ? fg : bg);
	return col + (unsigned)strlen(text);
}

void panel_draw_fixed(screen_t *s, unsigned col, unsigned row, const char *label, const char *why, uint8_t fg,
	uint8_t bg) {
	char text[SCREEN_MAX_COLS + 1];
	snprintf(text, sizeof text, " %s ", label);
	screen_puts(s, col, row, text, bg, fg);
	snprintf(text, sizeof text, "(%s)", why);
	screen_puts(s, col + (unsigned)strlen(label) + 3, row, text, fg, bg);
}

// Index of a field's value (the first choice if it is none).
static unsigned choice_index(const settings_field_t *it, uint8_t value) {
	for (unsigned i = 0; i < it->n_choices; ++i) {
		if (it->values[i] == value) {
			return i;
		}
	}
	return 0;
}

// The label of the value in use where other settings decide field f. Apart,
// for the stack: the copies are gone before anything is drawn.
static const char *__attribute__((noinline)) used_label(const settings_t *values, unsigned f) {
	settings_t used = settings_in_use(values);
	return settings_fields[f].labels[choice_index(&settings_fields[f], settings_value(&used, f))];
}

unsigned panel_draw_setting(screen_t *s, unsigned row, const settings_t *values, unsigned f, bool selected,
	unsigned skip, uint8_t fg, uint8_t bg) {
	const char *fixed = settings_field_fixed(values, f);
	if (fixed) {
		const char *label = used_label(values, f);
		panel_draw_name(s, row, settings_fields[f].name, selected, fg, bg);
		panel_draw_fixed(s, PANEL_VALUE_COL, row, label, fixed, fg, bg);
		return PANEL_VALUE_COL + (unsigned)(strlen(label) + strlen(fixed)) + 5;
	}
	return panel_draw_field(s, row, &settings_fields[f], settings_value(values, f), selected, skip, false, fg, bg);
}

unsigned panel_draw_field(screen_t *s, unsigned row, const settings_field_t *it, uint8_t value, bool selected,
	unsigned skip, bool all, uint8_t fg, uint8_t bg) {
	panel_draw_name(s, row, it->name, selected, fg, bg);
	unsigned col = PANEL_VALUE_COL;
	unsigned current = choice_index(it, value);
	if (it->n_choices > PANEL_INLINE_CHOICES && !all) {
		char text[SCREEN_MAX_COLS + 1];
		snprintf(text, sizeof text, "< %s >", it->labels[current]);
		screen_puts(s, col + 1, row, text, bg, fg);
		return col + 1 + (unsigned)strlen(text);
	}
	for (unsigned c = 0; c < it->n_choices; ++c) {
		if (!(skip & 1u << c)) {
			col = panel_draw_choice(s, col, row, it->labels[c], c == current, fg, bg) + 1; // a gap between
		}
	}
	return col;
}
