#include "printpanel.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

// The text starts inside the box (screen_frame).
#define LEFT PANEL_LEFT
#define NAME_WIDTH 16
#define VALUE_COL (LEFT + 3 + NAME_WIDTH)

// The settings field of a line before the Target.
static unsigned field_of(unsigned line) {
	static const uint8_t fields[PRINTPANEL_TARGET] = {
		offsetof(settings_t, printer), offsetof(settings_t, printer_text), offsetof(settings_t, printer_idle),
	};
	return fields[line];
}

void printpanel_open(printpanel_t *p, const settings_t *values) {
	memset(p, 0, sizeof *p);
	p->values = *values;
}

static void change(printpanel_t *p, int step) {
	if (p->line >= PRINTPANEL_TARGET) {
		return;
	}
	panel_step_choice(&p->values, field_of(p->line), step);
}

static void select_line(printpanel_t *p, int dir) {
	p->line = (p->line + PRINTPANEL_LINES + (unsigned)dir) % PRINTPANEL_LINES;
}

static printpanel_action_t cursor_key(printpanel_t *p, panel_key_t key) {
	switch (key) {
	case PANEL_KEY_UP:
		select_line(p, -1);
		return PRINTPANEL_REDRAW;
	case PANEL_KEY_DOWN:
		select_line(p, 1);
		return PRINTPANEL_REDRAW;
	case PANEL_KEY_RIGHT:
	case PANEL_KEY_LEFT:
		change(p, key == PANEL_KEY_RIGHT ? 1 : -1);
		return PRINTPANEL_REDRAW;
	default:
		return PRINTPANEL_NONE;
	}
}

// A key on the Target row: printable characters added at the end (no
// spaces: no target has one), Backspace takes the last off.
static printpanel_action_t target_key(printpanel_t *p, uint8_t c) {
	switch (panel_text_key(p->values.printer_target, SETTINGS_TARGET_MAX, c, c > 0x20 && c < 0x7f)) {
	case PANEL_TEXT_CHANGED:
		return PRINTPANEL_REDRAW;
	case PANEL_TEXT_FULL:
		p->message = "The target is at its longest";
		return PRINTPANEL_REDRAW;
	default:
		return PRINTPANEL_NONE;
	}
}

printpanel_action_t printpanel_input(printpanel_t *p, uint8_t c, uint32_t now_ms) {
	bool had_message = p->message != NULL;
	p->message = NULL;
	printpanel_action_t action = PRINTPANEL_NONE;
	panel_key_t key = panel_keys_input(&p->keys, c, now_ms);
	if (key == PANEL_KEY_ESCAPE) {
		return PRINTPANEL_CANCEL;
	}
	if (key != PANEL_KEY_BYTE) {
		action = cursor_key(p, key);
	} else if (panel_is_enter(c)) {
		if (p->values.printer != SETTINGS_PRINTER_OFF && !p->values.printer_target[0]) {
			p->message = "A printer needs a target: host:port/path";
			return PRINTPANEL_REDRAW;
		}
		return PRINTPANEL_APPLY;
	} else if (p->line == PRINTPANEL_TARGET) {
		action = target_key(p, c);
	} else if (c == ' ') {
		change(p, 1);
		action = PRINTPANEL_REDRAW;
	}
	return action == PRINTPANEL_NONE && had_message ? PRINTPANEL_REDRAW : action;
}

printpanel_action_t printpanel_tick(printpanel_t *p, uint32_t now_ms) {
	return panel_keys_tick(&p->keys, now_ms) ? PRINTPANEL_CANCEL : PRINTPANEL_NONE;
}

// A setting: every choice, the current one reversed (as SET-UP).
static void draw_choices(const printpanel_t *p, screen_t *s, unsigned row, unsigned line, uint8_t fg, uint8_t bg) {
	unsigned f = field_of(line);
	const settings_field_t *it = &settings_fields[f];
	settings_t values = p->values;
	uint8_t value = *settings_field(&values, f);
	panel_draw_name(s, row, it->name, p->line == line, fg, bg);
	unsigned col = VALUE_COL;
	for (unsigned c = 0; c < it->n_choices; ++c) {
		if (col + (unsigned)strlen(it->labels[c]) + 2 > SCREEN_MAX_COLS) {
			break;
		}
		col = panel_draw_choice(s, col, row, it->labels[c], it->values[c] == value, fg, bg);
	}
}

void printpanel_draw(const printpanel_t *p, screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border) {
	screen_frame(s, top, PRINTPANEL_ROWS, "SET-UP  Printer (Zimodem on TTY2)", fg, bg, border);
	for (unsigned line = 0; line < PRINTPANEL_TARGET; ++line) {
		draw_choices(p, s, top + 1 + line, line, fg, bg);
	}
	unsigned row = top + 1 + PRINTPANEL_TARGET;
	bool on_target = p->line == PRINTPANEL_TARGET;
	panel_draw_name(s, row, "Target", on_target, fg, bg);
	panel_draw_text(s, VALUE_COL + 1, row, p->values.printer_target, "(none)", on_target, fg, bg);
	screen_puts(s, LEFT, row + 2, "   e.g. 192.168.1.10:631/ipp/print; the modem's AT+PRINT per job", fg, bg);
	screen_puts(s, LEFT, row + 3,
		p->values.printer == SETTINGS_PRINTER_OFF ? "   Off: TTY2 is the serial port (AUX:, MP/M console 1)"
		: "   In CP/M mode TTY2 is then the printer's: LST: prints, AUX: gets nothing", fg, bg);
	char text[SCREEN_MAX_COLS + 1];
	snprintf(text, sizeof text, "   Last job: %s", p->last_job ? p->last_job : "none since power-on");
	screen_puts(s, LEFT, row + 4, text, fg, bg);
	if (p->message) {
		screen_puts(s, LEFT + 3, top + PRINTPANEL_ROWS - 4, p->message, fg, bg);
	}
	screen_puts(s, LEFT, top + PRINTPANEL_ROWS - 3,
		" Up/Down row   Left/Right/Space choice   Target: type, Backspace", fg, bg);
	screen_puts(s, LEFT, top + PRINTPANEL_ROWS - 2, " Return keep the choices (Return in SET-UP saves)   Esc back",
		fg, bg);
}
