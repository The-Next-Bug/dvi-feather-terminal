#include "modempanel.h"

#if WIFI_MODEM

#include <stdio.h>
#include <string.h>

// A row's text from PANEL_LEFT up to the box's right side at 80 columns.
#define MODEMPANEL_TEXT_MAX 77

static const settings_field_t addressing = {"Address", 2, {SETTINGS_ADDRESSING_DHCP, SETTINGS_ADDRESSING_STATIC},
	{"DHCP", "static"}, SETTINGS_PAGE_NONE};

static const char *const address_names[SETTINGS_ADDRESSES] = {
	[SETTINGS_ADDR_IP] = "IP address",
	[SETTINGS_ADDR_MASK] = "Subnet mask",
	[SETTINGS_ADDR_GATEWAY] = "Gateway",
	[SETTINGS_ADDR_DNS] = "DNS server",
};

static bool is_static(const modempanel_t *p) {
	return settings_static_ip(&p->values);
}

static bool printable(uint8_t c) {
	return c >= 0x20 && c < 0x7f;
}

static bool digit_or_dot(uint8_t c) {
	return (c >= '0' && c <= '9') || c == '.';
}

static void row_of(void *ctx, unsigned line, panel_row_t *row) {
	modempanel_t *p = ctx;
	switch (line) {
	case MODEMPANEL_NETWORK:
		*row = (panel_row_t){.kind = PANEL_ROW_TEXT, .name = "Network", .text = p->values.wifi_ssid,
			.max = SETTINGS_SSID_MAX, .accept = printable, .none = "(the module's own)",
			.full = "The network's name is at its longest"};
		break;
	case MODEMPANEL_PASSWORD:
		*row = (panel_row_t){.kind = PANEL_ROW_SECRET, .name = "Password", .text = p->values.wifi_password,
			.max = SETTINGS_PASSWORD_MAX, .accept = printable, .none = "(none)",
			.full = "The password is at its longest"};
		break;
	case MODEMPANEL_ADDRESSING:
		*row = (panel_row_t){.kind = PANEL_ROW_CHOICE, .field = &addressing, .value = &p->values.wifi_addressing};
		break;
	case MODEMPANEL_RESET_LINE:
		*row = (panel_row_t){.kind = PANEL_ROW_ACTION, .name = "Reset modem",
			.note = "Return: reset it and set it up again"};
		break;
	case MODEMPANEL_DEFAULTS_LINE:
		*row = (panel_row_t){.kind = PANEL_ROW_ACTION, .name = "Defaults",
			.note = "Return twice: its factory settings, then ours"};
		break;
	case MODEMPANEL_UPDATE_LINE:
		*row = (panel_row_t){.kind = PANEL_ROW_ACTION, .name = "Update firmware",
			.note = "Return: ZIMODEM.ZMI from the SD card or a stick"};
		break;
	default: // the static addresses
		*row = (panel_row_t){.kind = is_static(p) ? PANEL_ROW_TEXT : PANEL_ROW_OWN,
			.name = address_names[line - MODEMPANEL_IP], .fixed = is_static(p) ? NULL : "-",
			.text = p->address[line - MODEMPANEL_IP], .max = IPV4_TEXT_MAX, .accept = digit_or_dot};
		break;
	}
}

void modempanel_open(modempanel_t *p, const settings_t *values) {
	memset(p, 0, sizeof *p);
	p->values = *values;
	for (unsigned i = 0; i < SETTINGS_ADDRESSES; ++i) {
		if (!ipv4_is_zero(values->wifi_address[i])) {
			ipv4_format(values->wifi_address[i], p->address[i]);
		}
	}
	panel_rows_open(&p->rows, row_of, p, MODEMPANEL_LINES, MODEMPANEL_NETWORK);
}

// Before a join: a static set-up's addresses read and checked into values,
// else the message saying what is wrong (and the row moved to it).
static bool static_ok(modempanel_t *p) {
	if (!is_static(p)) {
		return true;
	}
	if (!p->values.wifi_ssid[0]) {
		p->rows.line = MODEMPANEL_NETWORK;
		p->rows.message = "A static address needs the network's name";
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
			p->rows.message = wrong[i];
			p->rows.line = MODEMPANEL_IP + i;
			return false;
		}
	}
	const char *problem = ipv4_static_problem(a[SETTINGS_ADDR_IP], a[SETTINGS_ADDR_MASK], a[SETTINGS_ADDR_GATEWAY],
		a[SETTINGS_ADDR_DNS]);
	if (problem) {
		p->rows.message = problem;
		return false;
	}
	memcpy(p->values.wifi_address, a, sizeof a);
	return true;
}

static modempanel_action_t enter(modempanel_t *p) {
	switch (p->rows.line) {
	case MODEMPANEL_RESET_LINE:
		return MODEMPANEL_RESET;
	case MODEMPANEL_DEFAULTS_LINE:
		if (!p->confirm) {
			p->confirm = true;
			p->rows.message = "Return again: the module's factory settings, then ours";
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
	const unsigned line = p->rows.line;
	const panel_rows_event_t event = panel_rows_input(&p->rows, c, now_ms);
	if (event == PANEL_ROWS_ESCAPE) {
		return MODEMPANEL_CANCEL;
	}
	if (event == PANEL_ROWS_ENTER) {
		return enter(p);
	}
	if (event != PANEL_ROWS_NONE) {
		p->confirm = false; // its message is gone too
	}
	if (p->rows.line != line) {
		p->update_ready = false;
	}
	return panel_rows_redraw(&p->rows, event) ? MODEMPANEL_REDRAW : MODEMPANEL_NONE;
}

modempanel_action_t modempanel_tick(modempanel_t *p, uint32_t now_ms) {
	return !p->flashing && panel_rows_tick(&p->rows, now_ms) == PANEL_ROWS_ESCAPE ? MODEMPANEL_CANCEL : MODEMPANEL_NONE;
}

static const char *or_none(const char *t, const char *none) {
	return t && t[0] ? t : none;
}

void modempanel_draw(const modempanel_t *p, screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border) {
	screen_frame(s, top, MODEMPANEL_ROWS, "SET-UP  WiFi modem", fg, bg, border);
	char text[SCREEN_MAX_COLS + 1];

	for (unsigned line = 0; line < MODEMPANEL_LINES; ++line) {
		panel_rows_draw(&p->rows, s, line, top + 1 + line, fg, bg);
	}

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
	screen_puts(s, PANEL_LEFT, top + 12, text, fg, bg);
	// The module (bd xir.17.12.3), then the boot text when there is one
	// (the ESP8266's; the C3's ROM talks at another rate): cut to the box.
	snprintf(text, sizeof text, "   Firmware  %.24s on %.24s%s%.32s", or_none(st->version, "?"),
		or_none(st->module, "?"), st->rom && st->rom[0] ? ", boot: " : "", st->rom ? st->rom : "");
	text[MODEMPANEL_TEXT_MAX] = '\0';
	screen_puts(s, PANEL_LEFT, top + 13, text, fg, bg);
	snprintf(text, sizeof text, "   Problem   %.60s", or_none(st->problem, "none"));
	screen_puts(s, PANEL_LEFT, top + 14, text, fg, bg);

	panel_foot_draw(s, top, MODEMPANEL_ROWS, p->rows.message,
		"Up/Down row   Left/Right/Space choice   texts: type, Backspace",
		p->flashing ? "Writing the module: wait (about a minute)"
		: "Return: Network to DNS server keep and join; the rest as shown   Esc back", fg, bg);
}

#endif
