#include "optionpanel.h"

#include <stdio.h>
#include <string.h>

// The video mode's row says what it takes, until it is asked about.
static void row_of(void *ctx, unsigned line, panel_row_t *row) {
	const optionpanel_t *p = ctx;
	const optionpanel_program_t *o = p->program;
	*row = (panel_row_t){.kind = PANEL_ROW_CHOICE, .field = &o->fields[line], .value = &o->values[line]};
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

static optionpanel_action_t save(optionpanel_t *p) {
	p->result = p->program->save() ? " Settings saved." : " The settings could not be saved: in use until the next start.";
	return OPTIONPANEL_CLOSE;
}

static optionpanel_action_t cancel(optionpanel_t *p) {
	memcpy(p->program->values, p->before, p->program->n);
	changed(p);
	return OPTIONPANEL_CLOSE;
}

static unsigned seconds_left(const optionpanel_t *p, uint32_t now_ms) {
	const int32_t left = (int32_t)(p->deadline_ms - now_ms);
	return left > 0 ? ((unsigned)left + 999) / 1000 : 0;
}

static optionpanel_action_t enter(optionpanel_t *p, uint32_t now_ms) {
	const optionpanel_program_t *o = p->program;
	if (!has_display(p) || o->values[o->display] == p->before[o->display]) {
		return save(p);
	}
	o->set_display();
	p->asking = true;
	p->deadline_ms = now_ms + OPTIONPANEL_KEEP_MS;
	p->seconds = seconds_left(p, now_ms);
	return OPTIONPANEL_MODE;
}

optionpanel_action_t optionpanel_input(optionpanel_t *p, uint8_t c, uint32_t now_ms) {
	if (p->asking) { // any key, once it is whole: the picture is there
		return panel_keys_input(&p->rows.keys, c, now_ms) == PANEL_KEY_NONE ? OPTIONPANEL_NONE : save(p);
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
		return p->asking ? save(p) : cancel(p);
	}
	if (!p->asking) {
		return OPTIONPANEL_NONE;
	}
	const unsigned left = seconds_left(p, now_ms);
	if (!left) {
		const optionpanel_program_t *o = p->program;
		o->values[o->display] = p->before[o->display];
		o->set_display();
		p->asking = false;
		p->rows.message = "No key came: back in the display mode before.";
		return OPTIONPANEL_MODE;
	}
	if (left != p->seconds) {
		p->seconds = left;
		return OPTIONPANEL_REDRAW;
	}
	return OPTIONPANEL_NONE;
}

void optionpanel_draw(const optionpanel_t *p, screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border) {
	const optionpanel_program_t *o = p->program;
	const unsigned rows = OPTIONPANEL_ROWS(o->n);
	screen_frame(s, top, rows, o->title, fg, bg, border);
	for (unsigned i = 0; i < o->n; ++i) {
		panel_rows_draw(&p->rows, s, i, top + 1 + i, fg, bg);
	}
	if (p->asking) {
		char text[SCREEN_MAX_COLS + 1];
		snprintf(text, sizeof text, "Any key keeps this display mode, else back to the last one in %u s.", p->seconds);
		panel_foot_draw(s, top, rows, text, "", "", fg, bg);
	} else {
		panel_foot_draw(s, top, rows, p->rows.message, "Up/Down row   Left/Right/Space choice",
			"Return save   Esc back without saving", fg, bg);
	}
}
