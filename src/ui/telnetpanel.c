#include "telnetpanel.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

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

// The personality's name, without an override; SSH's pty takes it in lower
// case (terminfo's names).
static const char *by_type(telnetpanel_t *p) {
	const char *type = p->type_default ? p->type_default : "VT100";
	char shown[SETTINGS_TYPE_MAX + 1];
	if (!ssh(p) || !telnetpanel_ssh_term("", type, shown, sizeof shown)) {
		snprintf(shown, sizeof shown, "%s", type);
	}
	snprintf(p->by_type, sizeof p->by_type, "%s (Terminal type's)", shown);
	return p->by_type;
}

static const char *call_text(telnetpanel_t *p) {
	if (!p->call) {
		return "none";
	}
	snprintf(p->call_text, sizeof p->call_text, "%.24s (Return hangs up)", p->call);
	return p->call_text;
}

#if TELNETPANEL_SSH
static bool spaces_too(uint8_t c) {
	return c >= 0x20 && c < 0x7f;
}

static void login_row(telnetpanel_t *p, bool user, panel_row_t *row) {
	if (!ssh(p)) {
		*row = (panel_row_t){.kind = PANEL_ROW_OWN, .fixed = "(SSH only)"};
	} else if (user) {
		*row = (panel_row_t){.kind = PANEL_ROW_TEXT, .text = p->values.ssh_user, .max = SETTINGS_SSH_USER_MAX,
			.full = "The user name is at its longest"};
	} else {
		*row = (panel_row_t){.kind = PANEL_ROW_SECRET, .text = p->values.ssh_password,
			.max = SETTINGS_SSH_PASSWORD_MAX, .accept = spaces_too, .full = "The password is at its longest"};
	}
	row->name = user ? "User" : "Password";
	row->none = "(none)";
}
#endif

static void row_of(void *ctx, unsigned line, panel_row_t *row) {
	telnetpanel_t *p = ctx;
	switch (line) {
	case TELNETPANEL_PROTO:
		if (TELNETPANEL_SSH) {
			panel_row_setting(row, &p->values, offsetof(settings_t, call_proto));
		}
		break;
	case TELNETPANEL_MODE:
		panel_row_setting(row, &p->values, offsetof(settings_t, telnet));
		if (ssh(p)) {
			row->kind = PANEL_ROW_OWN;
			row->fixed = "off (SSH)";
		}
		break;
	case TELNETPANEL_TYPE:
		*row = (panel_row_t){.kind = PANEL_ROW_TEXT, .name = "Terminal type", .text = p->values.telnet_type,
			.max = SETTINGS_TYPE_MAX, .none = by_type(p), .full = "The terminal type is at its longest"};
		break;
	case TELNETPANEL_HOST:
		*row = (panel_row_t){.kind = PANEL_ROW_TEXT, .name = "Host", .text = p->values.telnet_host,
			.max = SETTINGS_HOST_MAX, .none = "(none)", .full = "The host is at its longest"};
		break;
#if TELNETPANEL_SSH
	case TELNETPANEL_USER:
	case TELNETPANEL_PASSWORD:
		login_row(p, line == TELNETPANEL_USER, row);
		break;
#endif
	case TELNETPANEL_CALL:
		*row = (panel_row_t){.kind = PANEL_ROW_ACTION, .name = "Call", .note = call_text(p)};
		break;
	default:
		break;
	}
}

void telnetpanel_open(telnetpanel_t *p, const settings_t *values, unsigned line) {
	memset(p, 0, sizeof *p);
	p->values = *values;
	panel_rows_open(&p->rows, row_of, p, TELNETPANEL_LINES, line);
}

static telnetpanel_action_t enter(telnetpanel_t *p) {
	if (p->rows.line == TELNETPANEL_HOST) {
		if (!p->values.telnet_host[0]) {
			p->rows.message = ssh(p) ? "Type the host to dial: name or address, :port if not 22"
				: "Type the host to dial: name or address, :port if not 23";
			return TELNETPANEL_REDRAW;
		}
#if TELNETPANEL_SSH
		if (ssh(p) && !telnetpanel_ssh_sendable(p->values.ssh_user, p->values.ssh_password,
			p->values.telnet_host)) {
			p->rows.message = !p->values.ssh_user[0] ? "Type the user name first (the User row)"
				: "Zimodem cannot take @ : \" , in the user, @ \" , in the password, \" in the host";
			return TELNETPANEL_REDRAW;
		}
#endif
		return TELNETPANEL_DIAL;
	}
	if (p->rows.line == TELNETPANEL_CALL) {
		if (!p->call) {
			p->rows.message = "No call: dial from the Host row";
			return TELNETPANEL_REDRAW;
		}
		return TELNETPANEL_HANGUP;
	}
	return TELNETPANEL_APPLY;
}

telnetpanel_action_t telnetpanel_input(telnetpanel_t *p, uint8_t c, uint32_t now_ms) {
	const panel_rows_event_t event = panel_rows_input(&p->rows, c, now_ms);
	if (event == PANEL_ROWS_ESCAPE) {
		return TELNETPANEL_CANCEL;
	}
	if (event == PANEL_ROWS_ENTER) {
		return enter(p);
	}
	return panel_rows_redraw(&p->rows, event) ? TELNETPANEL_REDRAW : TELNETPANEL_NONE;
}

telnetpanel_action_t telnetpanel_tick(telnetpanel_t *p, uint32_t now_ms) {
	return panel_rows_tick(&p->rows, now_ms) == PANEL_ROWS_ESCAPE ? TELNETPANEL_CANCEL : TELNETPANEL_NONE;
}

void telnetpanel_draw(const telnetpanel_t *p, screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border) {
	screen_frame(s, top, TELNETPANEL_ROWS,
		TELNETPANEL_SSH ? "SET-UP  Telnet and SSH (through a Zimodem)" : "SET-UP  Telnet (through a Zimodem)", fg, bg,
		border);
	unsigned row = top + 1;
	for (unsigned line = 0; line < TELNETPANEL_LINES; ++line) {
		const bool login = line == TELNETPANEL_PROTO || line == TELNETPANEL_USER || line == TELNETPANEL_PASSWORD;
		if (TELNETPANEL_SSH || !login) {
			panel_rows_draw(&p->rows, s, line, row++, fg, bg);
		}
	}
	++row;
	if (ssh(p)) {
		screen_puts(s, PANEL_LEFT + 3, row++, "Return on Host: AT&S\"41=type\", AT&S\"43=COLSx24\", ATDS\"user:pass@host\":",
			fg, bg);
		screen_puts(s, PANEL_LEFT + 3, row++, "SSH to port 22 unless host:port, a pty of the Terminal type (lower", fg,
			bg);
		screen_puts(s, PANEL_LEFT + 3, row++, "case) and size. XH-C3F only (the ESP-12F's has none). F11 comes here.", fg,
			bg);
	} else {
		screen_puts(s, PANEL_LEFT + 3, row++, "Return on Host: ATD\"host\" from the modem's AT prompt, raw TCP,", fg, bg);
		screen_puts(s, PANEL_LEFT + 3, row++, "telnet on for the call (window size, terminal type). F11 comes here.", fg,
			bg);
		screen_puts(s, PANEL_LEFT + 3, row++,
			p->values.telnet == SETTINGS_TELNET_AUTO ? "Auto: telnet once the host negotiates; a plain host is unchanged"
			: p->values.telnet == SETTINGS_TELNET_ON ? "On: every 0xFF from the host starts a telnet command"
			: "Off: the host's bytes as they come, except during a call dialed here", fg, bg);
	}
	panel_foot_draw(s, top, TELNETPANEL_ROWS, p->rows.message,
		"Up/Down row   Left/Right/Space choice   Text rows: type, Backspace",
		"Return keep the choices (Host: and dial; Call: hang up)   Esc back", fg, bg);
}
