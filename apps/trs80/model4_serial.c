// The TRS-80's serial port and printer panel (P in its menu, bd k3o.17,
// k3o.18): what the board's one serial line is to the machine (its Serial
// port setting, model4.h), and the line and printer settings it shares with
// the terminal (settings_t's, the platform's: its rate, framing and flow
// control, the Port, how print jobs go). The rows are panelrows.h's, as in
// SET-UP's Printer panel; Return keeps them, in use at once, and the menu's
// F10 or S saves them; Escape goes back without them.
//
// Portable: the board is model4_serial_program_t (apps/trs80/main.c), the
// harness has the panel too. Cold on the board (ld/).

#include "model4.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "palette.h"
#include "panelrows.h"

enum { USE, PORT, BAUD, FRAMING, FLOW, IPP_SENDS, JOB_ENDS, TARGET, LINES };

// In a box: the title line, the rows, a gap, three lines of what they mean,
// then the foot.
#define INFO_LINES 3
#define ROWS (1 + LINES + 1 + INFO_LINES + PANEL_FOOT_ROWS)
_Static_assert(ROWS <= SHELL_STATUS_ROW, "the panel fits above the status line");

static const model4_serial_program_t *program;
static struct {
	settings_t values; // the platform's, edited here
	uint8_t use;       // MODEL4_SERIAL_*
	panel_rows_t rows;
	uint8_t box_bg;
} p;

static void row_of(void *ctx, unsigned line, panel_row_t *row) {
	(void)ctx;
	static const uint8_t fields[LINES] = {
		[PORT] = offsetof(settings_t, port), [BAUD] = offsetof(settings_t, baud),
		[FRAMING] = offsetof(settings_t, framing), [FLOW] = offsetof(settings_t, flow),
		[IPP_SENDS] = offsetof(settings_t, printer_text), [JOB_ENDS] = offsetof(settings_t, printer_idle),
	};
	if (line == USE) {
		*row = (panel_row_t){.kind = PANEL_ROW_CHOICE, .field = model4_fields[MODEL4_SERIAL].field, .value = &p.use};
	} else if (line == TARGET) {
		*row = (panel_row_t){.kind = PANEL_ROW_TEXT, .name = "Printer target", .text = p.values.printer_target,
			.max = SETTINGS_TARGET_MAX, .none = "(none)", .full = "The target is at its longest"};
	} else if (line == PORT && !WIFI_MODEM) {
		row->kind = PANEL_ROW_GONE;
	} else {
		panel_row_setting(row, &p.values, fields[line]);
	}
}

void model4_serial_init(const model4_serial_program_t *board) {
	program = board;
}

static void open_panel(void) {
	p.values = *program->platform;
	p.use = model4_settings[MODEL4_SERIAL];
	panel_rows_open(&p.rows, row_of, NULL, LINES, 0);
}

static shell_panel_action_t input(uint8_t c, uint32_t now_ms) {
	const panel_rows_event_t event = panel_rows_input(&p.rows, c, now_ms);
	if (event == PANEL_ROWS_ESCAPE) {
		return SHELL_PANEL_CLOSE;
	}
	if (event != PANEL_ROWS_ENTER) {
		return panel_rows_redraw(&p.rows, event) ? SHELL_PANEL_REDRAW : SHELL_PANEL_NONE;
	}
	if (p.use == MODEL4_SERIAL_PRINTER && !p.values.printer_target[0]) {
		p.rows.message = "A printer needs a target: host:port/path";
		return SHELL_PANEL_REDRAW;
	}
	const bool port = p.values.port != program->platform->port;
	*program->platform = p.values;
	model4_settings[MODEL4_SERIAL] = p.use;
	program->changed();
	if (port) { // the modem starts, or stops, only at the board's start
		p.rows.message = "Kept: F10 or S in the menu saves it and restarts the board";
		return SHELL_PANEL_REDRAW;
	}
	return SHELL_PANEL_CLOSE;
}

static shell_panel_action_t tick(uint32_t now_ms) {
	return panel_rows_tick(&p.rows, now_ms) == PANEL_ROWS_ESCAPE ? SHELL_PANEL_CLOSE : SHELL_PANEL_NONE;
}

static void draw(screen_t *s, unsigned top) {
	const uint8_t fg = PALETTE_TEXT, bg = PALETTE_BACKGROUND;
	screen_frame(s, top, ROWS, "TRS-80  Serial port and printer", fg, bg, program->box_bg());
	for (unsigned line = 0; line < LINES; ++line) {
		panel_rows_draw(&p.rows, s, line, top + 1 + line, fg, bg);
	}
	const unsigned row = top + 1 + LINES + 1;
	const bool printer = p.use == MODEL4_SERIAL_PRINTER;
	screen_puts(s, PANEL_LEFT + 3, row,
		printer ? "Port F8h prints through a Zimodem on the line (IPP); no RS-232 board"
		: "Ports E8h-EBh; the rate and framing are where the line starts", fg, bg);
	screen_puts(s, PANEL_LEFT + 3, row + 1,
		printer ? "Target e.g. 192.168.1.10:631/ipp/print; shared with the terminal"
		: "until a program sets its own; no printer (it prints nothing)", fg, bg);
	char text[SCREEN_MAX_COLS + 1];
	const char *last = program->last_job ? program->last_job() : NULL;
	snprintf(text, sizeof text, "Last print job: %s", last ? last : "none since power-on");
	screen_puts(s, PANEL_LEFT + 3, row + 2, text, fg, bg);
	panel_foot_draw(s, top, ROWS, p.rows.message, "Up/Down row   Left/Right/Space choice   Target: type, Backspace",
		"Return keep them (F10 or S in the menu saves)   Esc back", fg, bg);
}

const shell_panel_t model4_serial_panel = {
	.letter = 'p',
	.line = " P  the serial port and printer: RS-232 or printer, rate, print target",
	.rows = ROWS,
	.open = open_panel,
	.input = input,
	.tick = tick,
	.draw = draw,
};
