#include "optionpanel.h"

#include <string.h>

bool optionpanel_offered(const optionpanel_field_t *f, uint8_t value) {
	if (value < 32 && f->without & 1u << value) {
		return false;
	}
	for (unsigned i = 0; i < f->field->n_choices; ++i) {
		if (f->field->values[i] == value) {
			return true;
		}
	}
	return false;
}

// The video mode's row says what it takes, until it is asked about.
static void row_of(void *ctx, unsigned line, panel_row_t *row) {
	const optionpanel_t *p = ctx;
	const optionpanel_program_t *o = p->program;
	*row = (panel_row_t){.kind = PANEL_ROW_CHOICE, .field = o->fields[line].field, .value = &o->values[line]};
	for (unsigned i = 0; i < row->field->n_choices; ++i) {
		row->skip |= optionpanel_offered(&o->fields[line], row->field->values[i]) ? 0 : 1u << i;
	}
	if (line == o->display && o->values[line] != p->before[line] && !p->asking) {
		row->hint = "Return changes to it";
	}
}

void optionpanel_open(optionpanel_t *p, const optionpanel_program_t *program) {
	*p = (optionpanel_t){.program = program};
	memcpy(p->before, program->values, program->n);
	panel_rows_open(&p->rows, row_of, p, program->n, 0);
}

static void changed(const optionpanel_t *p) {
	if (p->program->changed) {
		p->program->changed();
	}
}

static bool has_display(const optionpanel_t *p) {
	return p->program->display < p->program->n;
}

static optionpanel_action_t cancel(optionpanel_t *p) {
	memcpy(p->program->values, p->before, p->program->n);
	changed(p);
	return OPTIONPANEL_CLOSE;
}

static optionpanel_action_t enter(optionpanel_t *p, uint32_t now_ms) {
	const optionpanel_program_t *o = p->program;
	if (!has_display(p) || o->values[o->display] == p->before[o->display]) {
		return OPTIONPANEL_CLOSE;
	}
	const settings_field_t *f = o->fields[o->display].field;
	o->set_display();
	p->asking = true;
	displayask_open(&p->ask, settings_field_label(f, o->values[o->display]),
		settings_field_label(f, p->before[o->display]), now_ms);
	displayask_poll(&p->ask, false, now_ms); // the seconds
	return OPTIONPANEL_MODE;
}

optionpanel_action_t optionpanel_input(optionpanel_t *p, uint8_t c, uint32_t now_ms) {
	if (p->asking) { // any key, once it is whole: the picture is there
		return panel_keys_input(&p->rows.keys, c, now_ms) == PANEL_KEY_NONE ? OPTIONPANEL_NONE : OPTIONPANEL_CLOSE;
	}
	switch (panel_rows_input(&p->rows, c, now_ms)) {
	case PANEL_ROWS_CHANGED:
		if (p->rows.line != p->program->display) {
			changed(p);
		}
		return OPTIONPANEL_REDRAW;
	case PANEL_ROWS_REDRAW:
		return OPTIONPANEL_REDRAW;
	case PANEL_ROWS_ENTER:
		return enter(p, now_ms);
	case PANEL_ROWS_ESCAPE:
		return cancel(p);
	default:
		return panel_rows_stale(&p->rows) ? OPTIONPANEL_REDRAW : OPTIONPANEL_NONE;
	}
}

optionpanel_action_t optionpanel_tick(optionpanel_t *p, uint32_t now_ms) {
	if (panel_rows_tick(&p->rows, now_ms) == PANEL_ROWS_ESCAPE) {
		return p->asking ? OPTIONPANEL_CLOSE : cancel(p);
	}
	if (!p->asking) {
		return OPTIONPANEL_NONE;
	}
	switch (displayask_poll(&p->ask, false, now_ms)) {
	case DISPLAYASK_BACK: {
		const optionpanel_program_t *o = p->program;
		o->values[o->display] = p->before[o->display];
		o->set_display();
		p->asking = false;
		p->rows.message = "No key came: back in the display mode before.";
		return OPTIONPANEL_MODE;
	}
	case DISPLAYASK_REDRAW:
		return OPTIONPANEL_REDRAW;
	default:
		return OPTIONPANEL_NONE;
	}
}

optionpanel_action_t optionpanel_other_key(optionpanel_t *p) {
	return p->asking ? OPTIONPANEL_CLOSE : OPTIONPANEL_NONE;
}

void optionpanel_draw(const optionpanel_t *p, screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border) {
	const optionpanel_program_t *o = p->program;
	const unsigned rows = OPTIONPANEL_ROWS(o->n);
	if (p->asking) {
		displayask_draw(&p->ask, s, fg, bg, border);
		return;
	}
	screen_frame(s, top, rows, o->title, fg, bg, border);
	for (unsigned i = 0; i < o->n; ++i) {
		panel_rows_draw(&p->rows, s, i, top + 1 + i, fg, bg);
	}
	panel_foot_draw(s, top, rows, p->rows.message, "Up/Down row   Left/Right/Space choice",
		"Return keep the choices (the menu's F10 or S saves them)   Esc back", fg, bg);
}
