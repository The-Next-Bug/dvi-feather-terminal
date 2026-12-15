#include "printpanel.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

static void row_of(void *ctx, unsigned line, panel_row_t *row) {
	static const uint8_t fields[PRINTPANEL_TARGET] = {
		offsetof(settings_t, printer), offsetof(settings_t, printer_text), offsetof(settings_t, printer_idle),
	};
	printpanel_t *p = ctx;
	if (line < PRINTPANEL_TARGET) {
		panel_row_setting(row, &p->values, fields[line]);
		return;
	}
	*row = (panel_row_t){.kind = PANEL_ROW_TEXT, .name = "Target", .text = p->values.printer_target,
		.max = SETTINGS_TARGET_MAX, .none = "(none)", .full = "The target is at its longest"};
}

void printpanel_open(printpanel_t *p, const settings_t *values) {
	memset(p, 0, sizeof *p);
	p->values = *values;
	panel_rows_open(&p->rows, row_of, p, PRINTPANEL_LINES, 0);
}

printpanel_action_t printpanel_input(printpanel_t *p, uint8_t c, uint32_t now_ms) {
	const panel_rows_event_t event = panel_rows_input(&p->rows, c, now_ms);
	if (event == PANEL_ROWS_ESCAPE) {
		return PRINTPANEL_CANCEL;
	}
	if (event == PANEL_ROWS_ENTER) {
		if (p->values.printer == SETTINGS_PRINTER_OFF || p->values.printer_target[0]) {
			return PRINTPANEL_APPLY;
		}
		p->rows.message = "A printer needs a target: host:port/path";
		return PRINTPANEL_REDRAW;
	}
	return panel_rows_redraw(&p->rows, event) ? PRINTPANEL_REDRAW : PRINTPANEL_NONE;
}

printpanel_action_t printpanel_tick(printpanel_t *p, uint32_t now_ms) {
	return panel_rows_tick(&p->rows, now_ms) == PANEL_ROWS_ESCAPE ? PRINTPANEL_CANCEL : PRINTPANEL_NONE;
}

void printpanel_draw(const printpanel_t *p, screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border) {
	screen_frame(s, top, PRINTPANEL_ROWS, "SET-UP  Printer (Zimodem on TTY2)", fg, bg, border);
	for (unsigned line = 0; line < PRINTPANEL_LINES; ++line) {
		panel_rows_draw(&p->rows, s, line, top + 1 + line, fg, bg);
	}
	const unsigned row = top + 1 + PRINTPANEL_LINES + 1;
	screen_puts(s, PANEL_LEFT + 3, row, "e.g. 192.168.1.10:631/ipp/print; the modem's AT+PRINT per job", fg, bg);
	screen_puts(s, PANEL_LEFT + 3, row + 1,
		p->values.printer == SETTINGS_PRINTER_OFF ? "Off: TTY2 is the serial port (AUX:, MP/M console 1)"
		: "In CP/M mode TTY2 is then the printer's: LST: prints, AUX: gets nothing", fg, bg);
	char text[SCREEN_MAX_COLS + 1];
	snprintf(text, sizeof text, "Last job: %s", p->last_job ? p->last_job : "none since power-on");
	screen_puts(s, PANEL_LEFT + 3, row + 2, text, fg, bg);
	panel_foot_draw(s, top, PRINTPANEL_ROWS, p->rows.message,
		"Up/Down row   Left/Right/Space choice   Target: type, Backspace", PANEL_KEYS_KEEP, fg, bg);
}
