#include "telnetpanel.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

// The text starts inside the box (screen_frame).
#define LEFT 1
#define NAME_WIDTH 16
#define VALUE_COL (LEFT + 3 + NAME_WIDTH)

#define MODE_FIELD offsetof(settings_t, telnet)
#define PROTO_FIELD offsetof(settings_t, call_proto)

bool telnetpanel_ssh_sendable(const char *user, const char *password, const char *host) {
	return user[0] && host[0] && !strpbrk(user, "@:\",") && !strpbrk(password, "@\",") && !strchr(host, '"');
}

bool telnetpanel_ssh_term(const char *type, const char *fallback, char *out, size_t size) {
	const char *from = type[0] ? type : fallback;
	size_t n = strlen(from);
	if (size == 0) {
		return false;
	}
	out[0] = '\0';
	if (n >= size || strchr(from, '"')) {
		return false;
	}
	for (size_t i = 0; i <= n; ++i) {
		char c = from[i];
		out[i] = c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c;
	}
	return true;
}

static bool ssh(const telnetpanel_t *p) {
	return TELNETPANEL_SSH && p->values.call_proto == SETTINGS_PROTO_SSH;
}

// Whether a row is there (built in) and used by the protocol chosen.
static bool usable(const telnetpanel_t *p, unsigned line) {
	switch (line) {
	case TELNETPANEL_PROTO:
		return TELNETPANEL_SSH;
	case TELNETPANEL_MODE:
		return !ssh(p);
	case TELNETPANEL_USER:
	case TELNETPANEL_PASSWORD:
		return ssh(p);
	default:
		return true;
	}
}

static void select_line(telnetpanel_t *p, int dir) {
	do {
		p->line = (p->line + TELNETPANEL_LINES + (unsigned)dir) % TELNETPANEL_LINES;
	} while (!usable(p, p->line));
}

void telnetpanel_open(telnetpanel_t *p, const settings_t *values, unsigned line) {
	memset(p, 0, sizeof *p);
	p->values = *values;
	p->line = line < TELNETPANEL_LINES ? line : TELNETPANEL_PROTO;
	if (!usable(p, p->line)) {
		select_line(p, 1);
	}
}

static void change(telnetpanel_t *p, int step) {
	size_t field = p->line == TELNETPANEL_PROTO ? PROTO_FIELD : MODE_FIELD;
	if (p->line != TELNETPANEL_MODE && p->line != TELNETPANEL_PROTO) {
		return;
	}
	const settings_field_t *it = &settings_fields[field];
	uint8_t *value = settings_field(&p->values, field);
	unsigned i = 0;
	while (i < it->n_choices && it->values[i] != *value) {
		++i;
	}
	i = i < it->n_choices ? (i + it->n_choices + (unsigned)step) % it->n_choices : 0;
	*value = it->values[i];
}

static telnetpanel_action_t cursor_key(telnetpanel_t *p, uint8_t final) {
	switch (final) {
	case 'A':
		select_line(p, -1);
		return TELNETPANEL_REDRAW;
	case 'B':
		select_line(p, 1);
		return TELNETPANEL_REDRAW;
	case 'C':
	case 'D':
		change(p, final == 'C' ? 1 : -1);
		return TELNETPANEL_REDRAW;
	default:
		return TELNETPANEL_NONE;
	}
}

// A row's text and its longest, NULL for a row without one.
static char *text_of(telnetpanel_t *p, size_t *max, const char **full) {
	switch (p->line) {
	case TELNETPANEL_TYPE:
		*max = SETTINGS_TYPE_MAX;
		*full = "The terminal type is at its longest";
		return p->values.telnet_type;
	case TELNETPANEL_HOST:
		*max = SETTINGS_HOST_MAX;
		*full = "The host is at its longest";
		return p->values.telnet_host;
#if TELNETPANEL_SSH
	case TELNETPANEL_USER:
		*max = SETTINGS_SSH_USER_MAX;
		*full = "The user name is at its longest";
		return p->values.ssh_user;
	case TELNETPANEL_PASSWORD:
		*max = SETTINGS_SSH_PASSWORD_MAX;
		*full = "The password is at its longest";
		return p->values.ssh_password;
#endif
	default:
		return NULL;
	}
}

// A key on a text row: printable characters added at the end (spaces only
// in the password), Backspace takes the last off.
static telnetpanel_action_t text_key(telnetpanel_t *p, uint8_t c) {
	size_t max;
	const char *full;
	char *t = text_of(p, &max, &full);
	if (!t) {
		return TELNETPANEL_NONE;
	}
	size_t n = strlen(t);
	if (c == 0x08 || c == 0x7f) {
		if (n) {
			t[n - 1] = '\0'; // NUL-padded still
			return TELNETPANEL_REDRAW;
		}
		return TELNETPANEL_NONE;
	}
	if (c > (p->line == TELNETPANEL_PASSWORD ? 0x1f : 0x20) && c < 0x7f) {
		if (n < max) {
			t[n] = (char)c;
			return TELNETPANEL_REDRAW;
		}
		p->message = full;
		return TELNETPANEL_REDRAW;
	}
	return TELNETPANEL_NONE;
}

static telnetpanel_action_t enter(telnetpanel_t *p) {
	if (p->line == TELNETPANEL_HOST) {
		if (!p->values.telnet_host[0]) {
			p->message = ssh(p) ? "Type the host to dial: name or address, :port if not 22"
				: "Type the host to dial: name or address, :port if not 23";
			return TELNETPANEL_REDRAW;
		}
#if TELNETPANEL_SSH
		if (ssh(p) && !telnetpanel_ssh_sendable(p->values.ssh_user, p->values.ssh_password,
			p->values.telnet_host)) {
			p->message = !p->values.ssh_user[0] ? "Type the user name first (the User row)"
				: "Zimodem cannot take @ : \" , in the user, @ \" , in the password, \" in the host";
			return TELNETPANEL_REDRAW;
		}
#endif
		return TELNETPANEL_DIAL;
	}
	if (p->line == TELNETPANEL_CALL) {
		if (!p->call) {
			p->message = "No call: dial from the Host row";
			return TELNETPANEL_REDRAW;
		}
		return TELNETPANEL_HANGUP;
	}
	return TELNETPANEL_APPLY;
}

telnetpanel_action_t telnetpanel_input(telnetpanel_t *p, uint8_t c, uint32_t now_ms) {
	bool had_message = p->message != NULL;
	p->message = NULL;
	telnetpanel_action_t action = TELNETPANEL_NONE;
	if (p->esc == 1) {
		if (c == '[' || c == 'O') {
			p->esc = 2;
			return had_message ? TELNETPANEL_REDRAW : TELNETPANEL_NONE;
		}
		p->esc = 0;
		return TELNETPANEL_CANCEL; // ESC and something else: the Escape key (or Alt+key)
	}
	if (p->esc == 2) {
		// Parameters (e.g. ESC [ 3 ~) are skipped up to the final byte.
		if (c >= 0x40 && c <= 0x7e) {
			p->esc = 0;
			action = cursor_key(p, c);
		}
	} else if (c == 0x1b) {
		p->esc = 1;
		p->esc_ms = now_ms;
	} else if (c == '\r' || c == '\n') {
		return enter(p);
	} else if (p->line == TELNETPANEL_TYPE || p->line == TELNETPANEL_HOST || p->line == TELNETPANEL_USER ||
		p->line == TELNETPANEL_PASSWORD) {
		action = text_key(p, c);
	} else if (c == ' ') {
		change(p, 1);
		action = TELNETPANEL_REDRAW;
	}
	return action == TELNETPANEL_NONE && had_message ? TELNETPANEL_REDRAW : action;
}

telnetpanel_action_t telnetpanel_tick(telnetpanel_t *p, uint32_t now_ms) {
	if (p->esc == 1 && now_ms - p->esc_ms >= TELNETPANEL_ESC_TIMEOUT_MS) {
		p->esc = 0;
		return TELNETPANEL_CANCEL;
	}
	return TELNETPANEL_NONE;
}

// A row's name, the selected one marked and in bold.
static void draw_name(screen_t *s, unsigned row, const char *name, bool selected, uint8_t fg, uint8_t bg) {
	char text[SCREEN_MAX_COLS + 1];
	snprintf(text, sizeof text, " %c %s", selected ? '>' : ' ', name);
	for (unsigned c = 0; text[c]; ++c) {
		screen_put_attr(s, LEFT + c, row, (uint8_t)text[c], fg, bg, selected ? SCREEN_ATTR_BOLD : 0);
	}
}

// A text row: the text, or what stands for none, a block cursor while
// selected.
static void draw_text(const telnetpanel_t *p, screen_t *s, unsigned row, unsigned line, const char *name,
	const char *text, const char *none, uint8_t fg, uint8_t bg) {
	bool on = p->line == line;
	draw_name(s, row, name, on, fg, bg);
	screen_puts(s, VALUE_COL + 1, row, text[0] || on ? text : none, fg, bg);
	if (on) {
		screen_put(s, VALUE_COL + 1 + (unsigned)strlen(text), row, ' ', bg, fg);
	}
}

// A choice row: the field's choices, the one set in reverse.
static void draw_choices(const telnetpanel_t *p, screen_t *s, unsigned row, size_t field, unsigned line, uint8_t fg,
	uint8_t bg) {
	const settings_field_t *it = &settings_fields[field];
	char text[SCREEN_MAX_COLS + 1];
	draw_name(s, row, it->name, p->line == line, fg, bg);
	unsigned col = VALUE_COL;
	uint8_t set = ((const uint8_t *)&p->values)[field]; // one byte per field (settings_field)
	for (unsigned c = 0; c < it->n_choices; ++c) {
		snprintf(text, sizeof text, " %s ", it->labels[c]);
		bool on = it->values[c] == set;
		screen_puts(s, col, row, text, on ? bg : fg, on ? fg : bg);
		col += (unsigned)strlen(text);
	}
}

// A row the protocol does not use: its name and why.
static void draw_unused(screen_t *s, unsigned row, const char *name, const char *why, uint8_t fg, uint8_t bg) {
	draw_name(s, row, name, false, fg, bg);
	screen_puts(s, VALUE_COL + 1, row, why, fg, bg);
}

void telnetpanel_draw(const telnetpanel_t *p, screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border) {
	screen_frame(s, top, TELNETPANEL_ROWS,
		TELNETPANEL_SSH ? "SET-UP  Telnet and SSH (through a Zimodem)" : "SET-UP  Telnet (through a Zimodem)", fg, bg,
		border);
	char text[SCREEN_MAX_COLS + 1];
	bool is_ssh = ssh(p);
	unsigned row = top + 1;

	if (TELNETPANEL_SSH) {
		draw_choices(p, s, row++, PROTO_FIELD, TELNETPANEL_PROTO, fg, bg);
	}
	// The personality's name when there is no override; SSH's pty takes
	// it in lower case (terminfo's names).
	const char *type_default = p->type_default ? p->type_default : "VT100";
	char shown[SETTINGS_TYPE_MAX + 1];
	if (!is_ssh || !telnetpanel_ssh_term("", type_default, shown, sizeof shown)) {
		snprintf(shown, sizeof shown, "%s", type_default);
	}
	char by_type[SETTINGS_TYPE_MAX + 24];
	snprintf(by_type, sizeof by_type, "%s (Terminal type's)", shown);
	if (is_ssh) {
		draw_unused(s, row++, settings_fields[MODE_FIELD].name, "off (SSH)", fg, bg);
	} else {
		draw_choices(p, s, row++, MODE_FIELD, TELNETPANEL_MODE, fg, bg);
	}
	draw_text(p, s, row++, TELNETPANEL_TYPE, "Terminal type", p->values.telnet_type, by_type, fg, bg);
	draw_text(p, s, row++, TELNETPANEL_HOST, "Host", p->values.telnet_host, "(none)", fg, bg);
#if TELNETPANEL_SSH
	if (is_ssh) {
		draw_text(p, s, row++, TELNETPANEL_USER, "User", p->values.ssh_user, "(none)", fg, bg);
		char stars[SETTINGS_SSH_PASSWORD_MAX + 1];
		size_t n = strlen(p->values.ssh_password);
		memset(stars, '*', n);
		stars[n] = '\0';
		draw_text(p, s, row++, TELNETPANEL_PASSWORD, "Password", stars, "(none)", fg, bg);
	} else {
		draw_unused(s, row++, "User", "(SSH only)", fg, bg);
		draw_unused(s, row++, "Password", "(SSH only)", fg, bg);
	}
#endif
	draw_name(s, row, "Call", p->line == TELNETPANEL_CALL, fg, bg);
	if (p->call) {
		snprintf(text, sizeof text, "%.24s (Return hangs up)", p->call);
	} else {
		snprintf(text, sizeof text, "none");
	}
	screen_puts(s, VALUE_COL + 1, row, text, fg, bg);

	row += 2;
	if (is_ssh) {
		screen_puts(s, LEFT, row++, "   Return on Host: AT&S\"41=type\", AT&S\"43=COLSx24\", ATDS\"user:pass@host\":", fg,
			bg);
		screen_puts(s, LEFT, row++, "   SSH to port 22 unless host:port, a pty of the Terminal type (lower", fg, bg);
		screen_puts(s, LEFT, row++, "   case) and size. XH-C3F only (the ESP-12F's has none). F11 comes here.", fg, bg);
	} else {
		screen_puts(s, LEFT, row++, "   Return on Host: ATD\"host\" from the modem's AT prompt, raw TCP,", fg, bg);
		screen_puts(s, LEFT, row++, "   telnet on for the call (window size, terminal type). F11 comes here.", fg,
			bg);
		screen_puts(s, LEFT, row++,
			p->values.telnet == SETTINGS_TELNET_AUTO ? "   Auto: telnet once the host negotiates; a plain host is unchanged"
			: p->values.telnet == SETTINGS_TELNET_ON ? "   On: every 0xFF from the host starts a telnet command"
			: "   Off: the host's bytes as they come, except during a call dialed here", fg, bg);
	}
	if (p->message) {
		screen_puts(s, LEFT + 3, top + TELNETPANEL_ROWS - 4, p->message, fg, bg);
	}
	screen_puts(s, LEFT, top + TELNETPANEL_ROWS - 3,
		" Up/Down row   Left/Right/Space choice   Text rows: type, Backspace", fg, bg);
	screen_puts(s, LEFT, top + TELNETPANEL_ROWS - 2,
		" Return keep (Host: save and dial; Call: hang up)   Esc back", fg, bg);
}
