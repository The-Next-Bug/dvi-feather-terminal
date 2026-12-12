#include "setup.h"

#include <stddef.h>
#include <stdio.h>

// The panel's text starts inside its box (screen_frame).
#define LEFT PANEL_LEFT

// Whether field f's value is offered on this board.
static bool offered(const setup_t *u, unsigned f, uint8_t value) {
	return !(u->no_rtscts && f == offsetof(settings_t, flow) && value == SETTINGS_FLOW_RTSCTS);
}

static void change(setup_t *u, int step) {
	unsigned f = settings_main_field(u->item);
	if (settings_field_fixed(&u->values, f)) {
		return;
	}
	do {
		panel_step_choice(&u->values, f, step);
	} while (!offered(u, f, *settings_field(&u->values, f)));
}

// Select the next setting in direction step (1 or -1) that can be changed.
static void select_next(setup_t *u, int step) {
	for (unsigned n = 0; n < SETUP_ITEMS; ++n) {
		u->item = (u->item + SETUP_ITEMS + (unsigned)step) % SETUP_ITEMS;
		if (!settings_field_fixed(&u->values, settings_main_field(u->item))) {
			return;
		}
	}
}

void setup_open(setup_t *u, const settings_t *values) {
	*u = (setup_t){.values = *values, .saved_port = values->port, .saved_display = values->display};
	if (settings_field_fixed(&u->values, settings_main_field(u->item))) {
		select_next(u, 1);
	}
}

void setup_select(setup_t *u, unsigned f) {
	for (unsigned i = 0; i < SETUP_ITEMS; ++i) {
		if (settings_main_field(i) == f) {
			u->item = i;
		}
	}
}

setup_action_t setup_input(setup_t *u, uint8_t c, uint32_t now_ms) {
	bool had_message = u->message != NULL;
	u->message = NULL;
	setup_action_t action = SETUP_NONE;

	switch (panel_keys_input(&u->keys, c, now_ms)) {
	case PANEL_KEY_ESCAPE:
		return SETUP_CANCEL;
	case PANEL_KEY_UP:
		select_next(u, -1);
		return SETUP_REDRAW;
	case PANEL_KEY_DOWN:
		select_next(u, 1);
		return SETUP_REDRAW;
	case PANEL_KEY_RIGHT:
		change(u, 1);
		return SETUP_REDRAW;
	case PANEL_KEY_LEFT:
		change(u, -1);
		return SETUP_REDRAW;
	case PANEL_KEY_BYTE:
		break;
	default:
		return had_message ? SETUP_REDRAW : SETUP_NONE;
	}

	switch (c) {
	case ' ':
		change(u, 1);
		action = SETUP_REDRAW;
		break;
	case '\r':
	case '\n':
		// On the Port row with the WiFi modem in use (not just chosen: a
		// new Port is saved, then the board restarts): its settings.
		if (settings_main_field(u->item) == offsetof(settings_t, port) && settings_wifi(&u->values) &&
			u->saved_port == u->values.port) {
			return SETUP_MODEM;
		}
		// Likewise on the Display row: the video settings.
		if (settings_main_field(u->item) == offsetof(settings_t, display) && u->saved_display == u->values.display) {
			return SETUP_VIDEO;
		}
		return SETUP_SAVE;
	case 'm':
	case 'M':
		if (u->machine_menu) {
			return SETUP_MACHINE;
		}
		break;
	case 'd':
	case 'D':
		if (u->machine_menu) {
			return SETUP_DRIVES;
		}
		break;
	case 't':
	case 'T':
		return SETUP_DEMO;
	case 'r':
	case 'R':
		return SETUP_REBOOT; // in both modes: the last resort
	case 'u':
	case 'U':
		return SETUP_FIRMWARE;
	case 'v':
	case 'V':
		return SETUP_VIDEO;
	case 'c':
	case 'C':
		return SETUP_CLOCK;
	case 'p':
	case 'P':
		return SETUP_PRINTER;
	case 'n':
	case 'N':
		if (!u->machine_menu) { // telnet is for terminal mode's host
			return SETUP_TELNET;
		}
		break;
	default:
		break;
	}
	return action == SETUP_NONE && had_message ? SETUP_REDRAW : action;
}

setup_action_t setup_tick(setup_t *u, uint32_t now_ms) {
	return panel_keys_tick(&u->keys, now_ms) ? SETUP_CANCEL : SETUP_NONE;
}

void setup_draw(const setup_t *u, screen_t *s, unsigned top, const char *title, uint8_t fg, uint8_t bg,
	uint8_t border) {
	char text[SCREEN_MAX_COLS + 1];
	snprintf(text, sizeof text, "SET-UP  %s", title);
	screen_frame(s, top, SETUP_ROWS, text, fg, bg, border);

	const settings_t *values = &u->values;
	for (unsigned i = 0; i < SETUP_ITEMS; ++i) {
		unsigned f = settings_main_field(i), row = top + 1 + i, skip = 0;
		for (unsigned c = 0; c < settings_fields[f].n_choices; ++c) {
			skip |= offered(u, f, settings_fields[f].values[c]) ? 0 : 1u << c;
		}
		unsigned col = panel_draw_setting(s, row, values, f, i == u->item, skip, fg, bg);
		const char *hint = "";
		if (f == offsetof(settings_t, port)) {
			hint = values->port != u->saved_port ? "Return saves and restarts"
				: settings_wifi(values) ? "Return: modem settings" : "";
		} else if (f == offsetof(settings_t, display)) {
			hint = values->display != u->saved_display ? "Return saves and restarts" : "Return: video settings";
		}
		screen_puts(s, col + 1, row, hint, fg, bg);
	}

	if (u->message) {
		screen_puts(s, LEFT + 3, top + SETUP_ROWS - 4, u->message, fg, bg);
	}
	screen_puts(s, LEFT, top + SETUP_ROWS - 3, " Up/Down select  Left/Right change  Return save  Esc cancel",
		fg, bg);
	screen_puts(s, LEFT, top + SETUP_ROWS - 2, u->machine_menu
		? " T demo  U update  R reboot  V video  C clock  P printer  D drives  M monitor"
		: " T demo  U update  R reboot  V video  C clock & sound  P printer  N telnet", fg, bg);
}
