#include "setup.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "palette.h"

static bool port_changed(const setup_t *u) {
	return u->values.port != u->opened.port;
}

static bool mode_changed(const setup_t *u) {
	return u->values.mode != (u->with_machine ? SETTINGS_MODE_CPM : SETTINGS_MODE_TERMINAL);
}

static void row_of(void *ctx, unsigned line, panel_row_t *row) {
	setup_t *u = ctx;
	const unsigned f = settings_main_field(line);
	panel_row_setting(row, &u->values, f);
	if (f == offsetof(settings_t, flow) && u->no_rtscts) {
		for (unsigned i = 0; i < row->field->n_choices; ++i) {
			row->skip |= row->field->values[i] == SETTINGS_FLOW_RTSCTS ? 1u << i : 0;
		}
	} else if (f == offsetof(settings_t, port)) {
		row->hint = !settings_wifi(&u->values) ? port_changed(u) ? "restarts the board" : NULL
			: port_changed(u) ? "restarts; Return: modem"
			: "Return: modem settings";
	} else if (f == offsetof(settings_t, mode) && mode_changed(u)) {
		row->hint = "restarts the board";
	}
}

void setup_open(setup_t *u, const settings_t *values) {
	memset(u, 0, sizeof *u); // no second setup_t on the stack
	u->values = u->opened = *values;
	u->leaving = SETUP_CANCEL;
	panel_rows_open(&u->rows, row_of, u, SETUP_ITEMS, 0);
}

void setup_select(setup_t *u, unsigned f) {
	for (unsigned i = 0; i < SETUP_ITEMS; ++i) {
		if (settings_main_field(i) == f) {
			u->rows.line = i;
		}
	}
}

bool setup_changed(const setup_t *u) {
	return memcmp(&u->values, &u->opened, sizeof u->values) != 0; // bytes only: no padding
}

bool setup_restarts(const setup_t *u) {
	return mode_changed(u) || port_changed(u);
}

// Leave with action, or ask first.
static setup_action_t leave(setup_t *u, setup_action_t action) {
	if (!setup_changed(u)) {
		return action;
	}
	u->asking = true;
	u->leaving = action;
	return SETUP_REDRAW;
}

setup_action_t setup_leave(setup_t *u) {
	if (u->asking) {
		const bool dialing = u->leaving == SETUP_DIAL;
		u->asking = false;
		u->leaving = SETUP_CANCEL;
		return dialing ? SETUP_HOST : SETUP_REDRAW;
	}
	return leave(u, SETUP_CANCEL);
}

setup_action_t setup_dial(setup_t *u) {
	return leave(u, SETUP_DIAL);
}

static setup_action_t answer(setup_t *u, panel_answer_t a) {
	switch (a) {
	case PANEL_ANSWER_YES:
		u->asking = false;
		return SETUP_SAVE;
	case PANEL_ANSWER_NO:
		u->asking = false;
		return u->leaving;
	case PANEL_ANSWER_BACK:
		return setup_leave(u);
	default:
		return SETUP_NONE;
	}
}

static setup_action_t enter(setup_t *u) {
	// With the WiFi modem chosen, saved or not: its network can be set before
	// the save that restarts the board (a new Port starts with the board).
	if (settings_main_field(u->rows.line) == offsetof(settings_t, port) && settings_wifi(&u->values)) {
		return SETUP_MODEM;
	}
	u->rows.message = "F10 or S saves and leaves";
	return SETUP_REDRAW;
}

// SETUP_NONE: no key of the page's.
static setup_action_t letter(setup_t *u, uint8_t c) {
	switch (c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c) {
	case 'w':
		return u->with_machine ? leave(u, SETUP_RESET) : SETUP_NONE;
	case 'd':
		return u->with_machine ? SETUP_DRIVES : SETUP_NONE;
	case 't':
		return SETUP_DEMO;
	case 'r':
		return SETUP_REBOOT; // in both modes: the last resort
	case 'u':
		return SETUP_FIRMWARE;
	case 'v':
		return SETUP_VIDEO;
	case 'c':
		return SETUP_CLOCK;
	case 'p':
		return SETUP_PRINTER;
	case 'h':
		return SETUP_HARDWARE;
	case 'n':
		return u->with_machine ? SETUP_NONE : SETUP_TELNET; // for terminal mode's host
	default:
		return SETUP_NONE;
	}
}

setup_action_t setup_input(setup_t *u, uint8_t c, uint32_t now_ms) {
	if (u->asking) {
		return answer(u, panel_answer(panel_keys_input(&u->rows.keys, c, now_ms), c));
	}
	setup_action_t action = SETUP_NONE;
	const panel_rows_event_t event = panel_rows_input(&u->rows, c, now_ms);
	switch (event) {
	case PANEL_ROWS_ENTER:
		return enter(u);
	case PANEL_ROWS_ESCAPE:
		return leave(u, SETUP_CANCEL);
	case PANEL_ROWS_KEY:
		action = panel_is_save(u->rows.key, u->rows.byte) ? SETUP_SAVE
			: u->rows.key == PANEL_KEY_BYTE ? letter(u, u->rows.byte)
			: SETUP_NONE;
		break;
	default:
		break;
	}
	return action == SETUP_NONE && panel_rows_redraw(&u->rows, event) ? SETUP_REDRAW : action;
}

setup_action_t setup_tick(setup_t *u, uint32_t now_ms) {
	return panel_rows_tick(&u->rows, now_ms) == PANEL_ROWS_ESCAPE ? setup_leave(u) : SETUP_NONE;
}

void setup_draw(const setup_t *u, screen_t *s, unsigned top, const char *title, uint8_t fg, uint8_t bg,
	uint8_t border) {
	char text[SCREEN_MAX_COLS + 1];
	snprintf(text, sizeof text, "SET-UP  %s", title);
	screen_frame(s, top, SETUP_ROWS, text, fg, bg, border);
	for (unsigned i = 0; i < SETUP_ITEMS; ++i) {
		panel_rows_draw(&u->rows, s, i, top + 1 + i, fg, bg);
	}
	const bool restarts = setup_restarts(u);
	if (setup_changed(u)) {
		screen_puts(s, PANEL_LEFT + 3, top + SETUP_ROWS - PANEL_FOOT_ROWS - 1, restarts
			? "Not saved yet: F10 or S saves and restarts the board" : "Not saved yet: F10 or S saves",
			PALETTE_BOLD_TEXT, bg);
	}
	const char *message = !u->asking ? u->rows.message
		: restarts ? "Save the changes and restart the board? Y / N, Esc: back"
		: u->leaving == SETUP_DIAL ? "Save the changes before dialing? Y / N, Esc: back"
		: PANEL_ASK_SAVE;
	panel_foot_draw(s, top, SETUP_ROWS, message, "Up/Down select  Left/Right change  F10 or S save  Esc leave  H hardware",
		u->with_machine ? "T demo  U update  R reboot  V video  C clock  P printer  D drives  W reset"
		: "T demo  U update  R reboot  V video  C clock & sound  P printer  N telnet", fg, bg);
}
