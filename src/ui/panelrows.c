#include "panelrows.h"

#include <string.h>

static panel_row_t row_at(const panel_rows_t *r, unsigned line) {
	panel_row_t row = {0};
	r->row(r->ctx, line, &row);
	if (!row.name && row.field) {
		row.name = row.field->name;
	}
	return row;
}

static bool selectable(const panel_rows_t *r, unsigned line) {
	const panel_row_t row = row_at(r, line);
	return row.kind != PANEL_ROW_GONE && !row.fixed;
}

// The next row in direction step (1 or -1) that can be changed, round; the
// same one if there is no other.
static void select_next(panel_rows_t *r, int step) {
	unsigned line = r->line;
	for (unsigned i = 0; i < r->n; ++i) {
		line = (line + r->n + (unsigned)step) % r->n;
		if (selectable(r, line)) {
			r->line = line;
			return;
		}
	}
}

void panel_rows_open(panel_rows_t *r, panel_rows_fn row, void *ctx, unsigned n, unsigned line) {
	*r = (panel_rows_t){.row = row, .ctx = ctx, .n = n, .line = line < n ? line : 0};
	if (!selectable(r, r->line)) {
		select_next(r, 1);
	}
}

// Whether the value is one of those not offered.
static bool skipped(const panel_row_t *row) {
	for (unsigned i = 0; i < row->field->n_choices; ++i) {
		if (row->field->values[i] == *row->value) {
			return row->skip & 1u << i;
		}
	}
	return false;
}

static panel_rows_event_t step(const panel_row_t *row, int by) {
	const uint8_t was = *row->value;
	for (unsigned i = 0; i < row->field->n_choices; ++i) {
		panel_step_value(row->field, row->value, by);
		if (!skipped(row)) {
			break;
		}
	}
	return *row->value == was ? PANEL_ROWS_REDRAW : PANEL_ROWS_CHANGED;
}

static bool no_spaces(uint8_t c) {
	return c > 0x20 && c < 0x7f;
}

static panel_rows_event_t not_ours(panel_rows_t *r, panel_key_t key, uint8_t c) {
	r->key = key;
	r->byte = c;
	return PANEL_ROWS_KEY;
}

static panel_rows_event_t text_key(panel_rows_t *r, const panel_row_t *row, uint8_t c) {
	const bool accept = (row->accept ? row->accept : no_spaces)(c);
	switch (panel_text_key(row->text, row->max, c, accept)) {
	case PANEL_TEXT_CHANGED:
		return PANEL_ROWS_CHANGED;
	case PANEL_TEXT_FULL:
		r->message = row->full;
		return PANEL_ROWS_REDRAW;
	default:
		return not_ours(r, PANEL_KEY_BYTE, c);
	}
}

panel_rows_event_t panel_rows_input(panel_rows_t *r, uint8_t c, uint32_t now_ms) {
	const panel_key_t key = panel_keys_input(&r->keys, c, now_ms);
	r->cleared = false;
	if (key == PANEL_KEY_NONE) {
		return PANEL_ROWS_NONE; // not whole yet
	}
	r->cleared = r->message != NULL;
	r->message = NULL;
	if (key == PANEL_KEY_ESCAPE) {
		return PANEL_ROWS_ESCAPE;
	}
	if (key == PANEL_KEY_UP || key == PANEL_KEY_DOWN) {
		select_next(r, key == PANEL_KEY_UP ? -1 : 1);
		return PANEL_ROWS_REDRAW;
	}
	if (key == PANEL_KEY_BYTE && panel_is_enter(c)) {
		return PANEL_ROWS_ENTER;
	}
	const panel_row_t row = row_at(r, r->line);
	if (row.fixed) { // no row can be changed
		return not_ours(r, key, c);
	}
	if (row.kind == PANEL_ROW_CHOICE) {
		const bool space = key == PANEL_KEY_BYTE && c == ' ';
		if (space || key == PANEL_KEY_RIGHT) {
			return step(&row, 1);
		}
		if (key == PANEL_KEY_LEFT) {
			return step(&row, -1);
		}
	} else if ((row.kind == PANEL_ROW_TEXT || row.kind == PANEL_ROW_SECRET) && key == PANEL_KEY_BYTE) {
		return text_key(r, &row, c);
	}
	return not_ours(r, key, c);
}

panel_rows_event_t panel_rows_tick(panel_rows_t *r, uint32_t now_ms) {
	return panel_keys_tick(&r->keys, now_ms) ? PANEL_ROWS_ESCAPE : PANEL_ROWS_NONE;
}

static const char *label_of(const panel_row_t *row) {
	for (unsigned i = 0; i < row->field->n_choices; ++i) {
		if (row->field->values[i] == *row->value) {
			return row->field->labels[i];
		}
	}
	return row->field->labels[0];
}

// The longest text shown beside its cursor in 80 columns.
#define TEXT_SHOWN (80 - 2 - (PANEL_VALUE_COL + 1) - 1)

// A text, or the end of a long one, and, selected, its cursor; returns the
// column after both.
static unsigned draw_text(const panel_row_t *row, screen_t *s, unsigned at, bool selected, uint8_t fg, uint8_t bg) {
	const unsigned col = PANEL_VALUE_COL + 1;
	unsigned n = (unsigned)strlen(row->text);
	const unsigned cut = n > TEXT_SHOWN ? n - TEXT_SHOWN : 0;
	n -= cut;
	const char *none = row->none ? row->none : "";
	if (row->kind == PANEL_ROW_TEXT || !n) {
		panel_draw_text(s, col, at, row->text + cut, none, selected, fg, bg);
	} else {
		for (unsigned i = 0; i < n; ++i) {
			screen_put(s, col + i, at, '*', fg, bg);
		}
		if (selected) {
			screen_put(s, col + n, at, ' ', bg, fg);
		}
	}
	return col + (n || selected ? n + 1 : (unsigned)strlen(none));
}

static unsigned draw_value(const panel_row_t *row, screen_t *s, unsigned at, bool selected, uint8_t fg, uint8_t bg) {
	const char *note = row->note;
	if (row->fixed) {
		if (!note && row->kind == PANEL_ROW_CHOICE) {
			note = label_of(row);
		}
		if (note) {
			panel_draw_fixed(s, PANEL_VALUE_COL, at, note, row->fixed, fg, bg);
			return PANEL_VALUE_COL + (unsigned)(strlen(note) + strlen(row->fixed)) + 5;
		}
		note = row->fixed;
	} else if (row->kind == PANEL_ROW_CHOICE) {
		return panel_draw_field(s, at, row->field, *row->value, selected, row->skip, row->all, fg, bg);
	} else if (row->kind != PANEL_ROW_ACTION) {
		return row->kind == PANEL_ROW_OWN ? PANEL_VALUE_COL : draw_text(row, s, at, selected, fg, bg);
	}
	note = note ? note : "";
	screen_puts(s, PANEL_VALUE_COL + 1, at, note, fg, bg);
	return PANEL_VALUE_COL + 1 + (unsigned)strlen(note);
}

unsigned panel_rows_draw(const panel_rows_t *r, screen_t *s, unsigned line, unsigned row, uint8_t fg, uint8_t bg) {
	const panel_row_t it = row_at(r, line);
	if (it.kind == PANEL_ROW_GONE) {
		return PANEL_LEFT;
	}
	const bool selected = line == r->line && !it.fixed;
	const unsigned col = draw_value(&it, s, row, selected, fg, bg);
	panel_draw_name(s, row, it.name, selected, fg, bg);
	if (!it.hint) {
		return col;
	}
	screen_puts(s, col + 1, row, it.hint, fg, bg);
	return col + 1 + (unsigned)strlen(it.hint);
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

// The label of the value in use where other settings decide field f. Apart,
// for the stack: the copies are gone before anything else is called.
static const char *__attribute__((noinline)) used_label(const settings_t *v, unsigned f) {
	settings_t used = settings_in_use(v);
	const panel_row_t row = {.field = &settings_fields[f], .value = settings_field(&used, f)};
	return label_of(&row);
}

void panel_row_setting(panel_row_t *row, settings_t *v, unsigned f) {
	row->kind = PANEL_ROW_CHOICE;
	row->field = &settings_fields[f];
	row->value = settings_field(v, f);
	row->fixed = settings_field_fixed(v, f);
	if (row->fixed) {
		row->note = used_label(v, f);
	}
}
