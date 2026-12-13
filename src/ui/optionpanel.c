#include "optionpanel.h"

#include <stdio.h>
#include <string.h>

void optionpanel_open(optionpanel_t *p, const optionpanel_program_t *program) {
	*p = (optionpanel_t){.program = program};
	memcpy(p->before, program->values, program->n);
}

static void changed(const optionpanel_t *p) {
	if (p->program->changed) {
		p->program->changed();
	}
}

static bool has_display(const optionpanel_t *p) {
	return p->program->display < p->program->n;
}

static optionpanel_action_t step(optionpanel_t *p, int by) {
	panel_step_value(&p->program->fields[p->line], &p->program->values[p->line], by);
	if (p->line != p->program->display) {
		changed(p);
	}
	return OPTIONPANEL_REDRAW;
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
	const panel_key_t key = panel_keys_input(&p->keys, c, now_ms);
	if (key == PANEL_KEY_NONE) {
		return OPTIONPANEL_NONE;
	}
	if (p->asking) {
		return save(p); // any key, once it is whole: the picture is there
	}
	p->went_back = false;
	const unsigned n = p->program->n;
	switch (key) {
	case PANEL_KEY_ESCAPE:
		return cancel(p);
	case PANEL_KEY_UP:
		p->line = (p->line + n - 1) % n;
		return OPTIONPANEL_REDRAW;
	case PANEL_KEY_DOWN:
		p->line = (p->line + 1) % n;
		return OPTIONPANEL_REDRAW;
	case PANEL_KEY_RIGHT:
		return step(p, 1);
	case PANEL_KEY_LEFT:
		return step(p, -1);
	case PANEL_KEY_BYTE:
		break;
	default:
		return OPTIONPANEL_NONE;
	}
	if (panel_is_enter(c)) {
		return enter(p, now_ms);
	}
	return c == ' ' ? step(p, 1) : OPTIONPANEL_NONE;
}

optionpanel_action_t optionpanel_tick(optionpanel_t *p, uint32_t now_ms) {
	if (panel_keys_tick(&p->keys, now_ms)) { // the Escape key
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
		p->went_back = true;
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
	char text[SCREEN_MAX_COLS + 1] = "";
	screen_frame(s, top, rows, o->title, fg, bg, border);
	for (unsigned i = 0; i < o->n; ++i) {
		unsigned col = panel_draw_field(s, top + 1 + i, &o->fields[i], o->values[i], i == p->line, 0, fg, bg);
		if (i == o->display && o->values[i] != p->before[i] && !p->asking) {
			screen_puts(s, col + 1, top + 1 + i, "Return changes to it", fg, bg);
		}
	}
	if (p->asking) {
		snprintf(text, sizeof text, " Any key keeps this display mode, else back to the last one in %u s.", p->seconds);
	} else if (p->went_back) {
		snprintf(text, sizeof text, " No key came: back in the display mode before.");
	}
	screen_puts(s, PANEL_LEFT, top + rows - 4, text, fg, bg);
	if (p->asking) {
		return;
	}
	screen_puts(s, PANEL_LEFT, top + rows - 3, " Up/Down row   Left/Right/Space choice", fg, bg);
	screen_puts(s, PANEL_LEFT, top + rows - 2, " Return save   Esc back without saving", fg, bg);
}
