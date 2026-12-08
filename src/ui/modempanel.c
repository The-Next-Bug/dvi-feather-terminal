#include "modempanel.h"

#if WIFI_MODEM

#include <stdio.h>
#include <string.h>

// A row's text from column LEFT up to the box's right side at 80 columns.
#define MODEMPANEL_TEXT_MAX 77

// The text starts inside the box (screen_frame).
#define LEFT PANEL_LEFT
#define NAME_WIDTH 16
#define VALUE_COL (LEFT + 3 + NAME_WIDTH)

static const char *const address_names[SETTINGS_ADDRESSES] = {
	[SETTINGS_ADDR_IP] = "IP address",
	[SETTINGS_ADDR_MASK] = "Subnet mask",
	[SETTINGS_ADDR_GATEWAY] = "Gateway",
	[SETTINGS_ADDR_DNS] = "DNS server",
};

static bool is_static(const modempanel_t *p) {
	return settings_static_ip(&p->values);
}

static bool address_line(unsigned line) {
	return line >= MODEMPANEL_IP && line <= MODEMPANEL_DNS;
}

void modempanel_open(modempanel_t *p, const settings_t *values) {
	memset(p, 0, sizeof *p);
	p->values = *values;
	for (unsigned i = 0; i < SETTINGS_ADDRESSES; ++i) {
		if (!ipv4_is_zero(values->wifi_address[i])) {
			ipv4_format(values->wifi_address[i], p->address[i]);
		}
	}
}

static void flip_addressing(modempanel_t *p) {
	p->values.wifi_addressing = is_static(p) ? SETTINGS_ADDRESSING_DHCP : SETTINGS_ADDRESSING_STATIC;
}

static modempanel_action_t cursor_key(modempanel_t *p, panel_key_t key) {
	if (key == PANEL_KEY_UP || key == PANEL_KEY_DOWN) {
		// The static addresses are skipped under DHCP.
		do {
			p->line = (p->line + MODEMPANEL_LINES + (key == PANEL_KEY_UP ? -1u : 1u)) % MODEMPANEL_LINES;
		} while (address_line(p->line) && !is_static(p));
		p->confirm = p->update_ready = false;
		return MODEMPANEL_REDRAW;
	}
	if ((key == PANEL_KEY_RIGHT || key == PANEL_KEY_LEFT) && p->line == MODEMPANEL_ADDRESSING) {
		flip_addressing(p);
		return MODEMPANEL_REDRAW;
	}
	return MODEMPANEL_NONE;
}

// A key on a static address: digits and dots, Backspace.
static modempanel_action_t address_key(modempanel_t *p, uint8_t c) {
	char *t = p->address[p->line - MODEMPANEL_IP];
	return panel_text_key(t, IPV4_TEXT_MAX, c, (c >= '0' && c <= '9') || c == '.') == PANEL_TEXT_IGNORED
		? MODEMPANEL_NONE : MODEMPANEL_REDRAW; // full: nothing added, no message
}

// Before a join: a static set-up's addresses read and checked into values,
// else the message saying what is wrong (and the row moved to it).
static bool static_ok(modempanel_t *p) {
	if (!is_static(p)) {
		return true;
	}
	if (!p->values.wifi_ssid[0]) {
		p->line = MODEMPANEL_NETWORK;
		p->message = "A static address needs the network's name";
		return false;
	}
	uint8_t a[SETTINGS_ADDRESSES][4];
	for (unsigned i = 0; i < SETTINGS_ADDRESSES; ++i) {
		if (!ipv4_parse(p->address[i], a[i])) {
			static const char *const wrong[SETTINGS_ADDRESSES] = {
				[SETTINGS_ADDR_IP] = "The IP address is not four numbers 0-255: 192.168.1.20, say",
				[SETTINGS_ADDR_MASK] = "The subnet mask is not four numbers 0-255: 255.255.255.0, say",
				[SETTINGS_ADDR_GATEWAY] = "The gateway is not four numbers 0-255: 192.168.1.1, say",
				[SETTINGS_ADDR_DNS] = "The DNS server is not four numbers 0-255: 192.168.1.1, say",
			};
			p->message = wrong[i];
			p->line = MODEMPANEL_IP + i;
			return false;
		}
	}
	const char *problem = ipv4_static_problem(a[SETTINGS_ADDR_IP], a[SETTINGS_ADDR_MASK], a[SETTINGS_ADDR_GATEWAY],
		a[SETTINGS_ADDR_DNS]);
	if (problem) {
		p->message = problem;
		return false;
	}
	memcpy(p->values.wifi_address, a, sizeof a);
	return true;
}

// A key on Network or Password: printable characters (spaces too) added at
// the end, Backspace takes the last off.
static modempanel_action_t text_key(modempanel_t *p, uint8_t c) {
	bool ssid = p->line == MODEMPANEL_NETWORK;
	char *t = ssid ? p->values.wifi_ssid : p->values.wifi_password;
	size_t max = ssid ? SETTINGS_SSID_MAX : SETTINGS_PASSWORD_MAX;
	switch (panel_text_key(t, max, c, c >= 0x20 && c < 0x7f)) {
	case PANEL_TEXT_CHANGED:
		return MODEMPANEL_REDRAW;
	case PANEL_TEXT_FULL:
		p->message = ssid ? "The network's name is at its longest" : "The password is at its longest";
		return MODEMPANEL_REDRAW;
	default:
		return MODEMPANEL_NONE;
	}
}

static modempanel_action_t enter(modempanel_t *p) {
	switch (p->line) {
	case MODEMPANEL_RESET_LINE:
		return MODEMPANEL_RESET;
	case MODEMPANEL_DEFAULTS_LINE:
		if (!p->confirm) {
			p->confirm = true;
			p->message = "Return again: the module's factory settings, then ours";
			return MODEMPANEL_REDRAW;
		}
		p->confirm = false;
		return MODEMPANEL_DEFAULTS;
	case MODEMPANEL_UPDATE_LINE:
		if (p->update_ready) {
			p->update_ready = false;
			return MODEMPANEL_FLASH;
		}
		return MODEMPANEL_UPDATE;
	default:
		if (!static_ok(p)) {
			return MODEMPANEL_REDRAW;
		}
		return MODEMPANEL_JOIN;
	}
}

modempanel_action_t modempanel_input(modempanel_t *p, uint8_t c, uint32_t now_ms) {
	if (p->flashing) {
		return MODEMPANEL_NONE; // nothing stops it halfway
	}
	bool had_message = p->message != NULL;
	p->message = NULL;
	modempanel_action_t action = MODEMPANEL_NONE;
	panel_key_t key = panel_keys_input(&p->keys, c, now_ms);
	if (key == PANEL_KEY_ESCAPE) {
		return MODEMPANEL_CANCEL;
	}
	if (key != PANEL_KEY_BYTE) {
		action = cursor_key(p, key);
	} else if (panel_is_enter(c)) {
		return enter(p);
	} else if (p->line == MODEMPANEL_NETWORK || p->line == MODEMPANEL_PASSWORD) {
		action = text_key(p, c);
	} else if (p->line == MODEMPANEL_ADDRESSING && c == ' ') {
		flip_addressing(p);
		action = MODEMPANEL_REDRAW;
	} else if (address_line(p->line)) {
		action = address_key(p, c);
	}
	if (p->confirm && p->message == NULL && action != MODEMPANEL_NONE) {
		p->confirm = false;
	}
	return action == MODEMPANEL_NONE && had_message ? MODEMPANEL_REDRAW : action;
}

modempanel_action_t modempanel_tick(modempanel_t *p, uint32_t now_ms) {
	if (!p->flashing && panel_keys_tick(&p->keys, now_ms)) {
		return MODEMPANEL_CANCEL;
	}
	return MODEMPANEL_NONE;
}

static const char *or_none(const char *t, const char *none) {
	return t && t[0] ? t : none;
}

void modempanel_draw(const modempanel_t *p, screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border) {
	screen_frame(s, top, MODEMPANEL_ROWS, "SET-UP  WiFi modem", fg, bg, border);
	char text[SCREEN_MAX_COLS + 1];

	// Network and Password: the text, a block cursor while selected; the
	// password as stars.
	const char *ssid = p->values.wifi_ssid;
	bool on = p->line == MODEMPANEL_NETWORK;
	panel_draw_name(s, top + 1, "Network", on, fg, bg);
	panel_draw_text(s, VALUE_COL + 1, top + 1, ssid, "(the module's own)", on, fg, bg);
	on = p->line == MODEMPANEL_PASSWORD;
	size_t n = strlen(p->values.wifi_password);
	memset(text, '*', n);
	text[n] = '\0';
	panel_draw_name(s, top + 2, "Password", on, fg, bg);
	panel_draw_text(s, VALUE_COL + 1, top + 2, text, "(none)", on, fg, bg);
	// Address: both choices, the current one reversed (as SET-UP's rows).
	bool fixed = is_static(p);
	panel_draw_name(s, top + 3, "Address", p->line == MODEMPANEL_ADDRESSING, fg, bg);
	static const char *const addressing[] = {"DHCP", "static"};
	unsigned col = VALUE_COL;
	for (unsigned c = 0; c < 2; ++c) {
		col = panel_draw_choice(s, col, top + 3, addressing[c], (c == 1) == fixed, fg, bg);
	}
	// The static addresses: shown (and selectable) only when static.
	for (unsigned i = 0; i < SETTINGS_ADDRESSES; ++i) {
		unsigned row = top + 4 + i;
		on = p->line == MODEMPANEL_IP + i;
		panel_draw_name(s, row, address_names[i], on, fg, bg);
		if (fixed) {
			panel_draw_text(s, VALUE_COL + 1, row, p->address[i], "", on, fg, bg);
		} else {
			screen_puts(s, VALUE_COL + 1, row, "-", fg, bg);
		}
	}
	panel_draw_name(s, top + 8, "Reset modem", p->line == MODEMPANEL_RESET_LINE, fg, bg);
	screen_puts(s, VALUE_COL + 1, top + 8, "Return: reset it and set it up again", fg, bg);
	panel_draw_name(s, top + 9, "Defaults", p->line == MODEMPANEL_DEFAULTS_LINE, fg, bg);
	screen_puts(s, VALUE_COL + 1, top + 9, "Return twice: its factory settings, then ours", fg, bg);
	panel_draw_name(s, top + 10, "Update firmware", p->line == MODEMPANEL_UPDATE_LINE, fg, bg);
	screen_puts(s, VALUE_COL + 1, top + 10, "Return: ZIMODEM.ZMI from the SD card or a stick", fg, bg);

	// The modem as it is.
	const modempanel_status_t *st = &p->status;
	if (st->busy) {
		snprintf(text, sizeof text, "   Status    %s...", or_none(st->state, "starting"));
	} else if (st->joined) {
		snprintf(text, sizeof text, "   Status    %s, on %.32s, %s%s", or_none(st->state, "ready"), or_none(st->ssid, "?"),
			or_none(st->ip, "?"), st->fixed ? " (static)" : "");
		text[MODEMPANEL_TEXT_MAX] = '\0';
	} else {
		snprintf(text, sizeof text, "   Status    %s, no network%s%.32s", or_none(st->state, "?"),
			st->ssid && st->ssid[0] ? ": set to " : "", st->ssid ? st->ssid : "");
	}
	screen_puts(s, LEFT, top + 12, text, fg, bg);
	// The module (bd xir.17.12.3), then the boot text when there is one
	// (the ESP8266's; the C3's ROM talks at another rate): cut to the box.
	snprintf(text, sizeof text, "   Firmware  %.24s on %.24s%s%.32s", or_none(st->version, "?"),
		or_none(st->module, "?"), st->rom && st->rom[0] ? ", boot: " : "", st->rom ? st->rom : "");
	text[MODEMPANEL_TEXT_MAX] = '\0';
	screen_puts(s, LEFT, top + 13, text, fg, bg);
	snprintf(text, sizeof text, "   Problem   %.60s", or_none(st->problem, "none"));
	screen_puts(s, LEFT, top + 14, text, fg, bg);

	if (p->message) {
		screen_puts(s, LEFT + 3, top + MODEMPANEL_ROWS - 4, p->message, fg, bg);
	}
	screen_puts(s, LEFT, top + MODEMPANEL_ROWS - 3,
		" Up/Down row   Left/Right/Space choice   texts: type, Backspace", fg, bg);
	screen_puts(s, LEFT, top + MODEMPANEL_ROWS - 2,
		p->flashing ? " Writing the module: wait (about a minute)" :
		" Return: Network to DNS server save and join; the rest as shown   Esc back", fg, bg);
}

#endif
