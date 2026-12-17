// The terminal's set-up (terminal_bios.h, bd o62.5): the platform's widgets,
// kept in the settings store every firmware shares; the Line widget with the
// machine's uses of the line, and in terminal mode the terminal's host's rows
// under it (bd o62.5.3); the drives (the Storage widget over the CP/M
// machine's mount program); the terminal's own widget on the Machine tab
// (Z80_CPM's section, C001): the mode, the Z80's speed, the width and the
// terminal's power-on modes, and in CP/M mode the machine's reset; the demo
// on the Exit tab (bd o62.5.5). And the call window, a dialog over the
// terminal (bios_dialog_open), whose values are its own: opened with the
// host's rows, used for one call, never saved.
#include "terminal_bios.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "bios_store.h"
#include "bios_widgets.h"
#include "dvt_macros.h"
#include "machine_tag.h"
#include "w_storage.h"

terminal_bios_t terminal_bios_values;
static terminal_bios_t opened;
terminal_call_t terminal_bios_host;
static terminal_call_t host_opened;
static terminal_call_t call; // the call window's
static terminal_bios_board_t board;
// Terminal mode: CP/M mode's use as stored, written back by every save (the
// terminal's list has one use, which the Line widget chooses while open).
static uint8_t cpm_use;

enum { ACTION_RESET, ACTION_DEMO, ACTION_CONNECT, ACTION_HANG_UP };
enum { INFO_CALL = 1, INFO_WHY, INFO_DEFAULTS };

// settings_fields' lists (settings.h), so the two cannot drift apart.
static const bios_choice_t modes = {SETTINGS_CHOICES_MODE};
static const bios_choice_t speeds = {SETTINGS_CHOICES_SPEED};
static const bios_choice_t columns = {SETTINGS_CHOICES_COLUMNS};
static const bios_choice_t backspaces = {SETTINGS_CHOICES_BACKSPACE};
static const bios_choice_t off_on = {SETTINGS_CHOICES_OFF_ON};
static const bios_choice_t types = {SETTINGS_CHOICES_TERM_TYPE};
static const bios_choice_t charsets = {SETTINGS_CHOICES_CHARSET};
static const bios_choice_t telnets = {3, {SETTINGS_TELNET_OFF, SETTINGS_TELNET_AUTO, SETTINGS_TELNET_ON},
	{"off", "auto", "on"}};
#if WIFI_MODEM
static const bios_choice_t protos = {2, {SETTINGS_PROTO_TELNET, SETTINGS_PROTO_SSH}, {"telnet", "SSH"}};
#endif

// Each byte's settings_t field, in terminal_bios_t's order.
static const uint8_t setting_of[sizeof(terminal_bios_t)] = {
	offsetof(settings_t, mode), offsetof(settings_t, cpu_speed), offsetof(settings_t, columns),
	offsetof(settings_t, backspace), offsetof(settings_t, local_echo), offsetof(settings_t, newline),
	offsetof(settings_t, term_type), offsetof(settings_t, charset),
};

bool terminal_ssh_sendable(const char *user, const char *password, const char *host) {
	return user[0] && host[0] && !strpbrk(user, "@:\",") && !strpbrk(password, "@\",") && !strchr(host, '"');
}

bool terminal_ssh_term(const char *type, const char *fallback, char *out, size_t size) {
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

// ---- the Machine tab: the terminal

#define AT(m) BIOS_AT(terminal_bios_t, m)

static const bios_field_t fields[] = {
	{.kind = BIOS_FIELD_CHOICE, .name = "Mode", .offset = AT(mode), .key = TERMINAL_BIOS_MODE,
		.flags = BIOS_RESTARTS, .choice = &modes,
		.help = "A serial terminal, or the console of the Z80 CP/M machine. Saving a new one restarts "
			"the board."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Z80 speed", .offset = AT(speed), .key = TERMINAL_BIOS_SPEED,
		.choice = &speeds,
		.help = "The CP/M machine's Z80: free running, or held to a speed. Set as set-up closes."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Columns", .offset = AT(columns), .key = TERMINAL_BIOS_COLUMNS,
		.flags = BIOS_LIVE, .choice = &columns,
		.help = "Set at once, clearing the screen as the host's DECCOLM does. "
			"The ADM-3A and the modes with room for 80 only keep 80."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Terminal type", .offset = AT(type), .key = TERMINAL_BIOS_TYPE,
		.choice = &types,
		.help = "At power-on and after a reset. A change resets the terminal as set-up closes; to or "
			"from the ADM-3A it clears the screen."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Character set", .offset = AT(charset), .key = TERMINAL_BIOS_CHARSET,
		.choice = &charsets,
		.help = "What the host's bytes from 80h mean, for the VT100 in terminal mode."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Backspace sends", .offset = AT(backspace),
		.key = TERMINAL_BIOS_BACKSPACE, .choice = &backspaces,
		.help = "At power-on and after a reset; the host can switch it (DECBKM) meanwhile."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Local echo", .offset = AT(echo), .key = TERMINAL_BIOS_ECHO,
		.choice = &off_on, .help = "Show the keys typed, for a host that does not echo them."},
	{.kind = BIOS_FIELD_CHOICE, .name = "New line (LNM)", .offset = AT(newline), .key = TERMINAL_BIOS_NEWLINE,
		.choice = &off_on,
		.help = "At power-on and after a reset: Return sends CR LF, and LF also returns the cursor. "
			"Not used in CP/M mode."},
	{.kind = BIOS_FIELD_ACTION, .name = "Reset the machine", .id = ACTION_RESET,
		.help = "The CP/M machine starts again from drive A when set-up closes (F11 does it without "
			"set-up)."},
};

#undef AT

static void defaults(void *work) {
	settings_t d;
	settings_defaults(&d);
	terminal_bios_t *t = work;
	for (unsigned i = 0; i < sizeof *t; ++i) {
		((uint8_t *)t)[i] = *settings_field(&d, setting_of[i]);
	}
}

// What fixes a row (settings_field_fixed): the terminal type, the mode, or
// the display mode as the frame shows it now; in_use is the value used then.
static const char *fixed(const bios_t *b, const bios_widget_t *w, const bios_field_t *f, char *in_use, size_t n) {
	(void)b;
	(void)w;
	if (!board.settings || f->offset >= sizeof(terminal_bios_t)) {
		return NULL;
	}
	settings_t v = *board.settings;
	terminal_bios_to_settings(&v);
	const unsigned i = setting_of[f->offset];
	const char *why = settings_field_fixed(&v, i);
	if (why) {
		settings_use(&v); // in place: one settings_t on the stack, not two (this is deep in a draw)
		snprintf(in_use, n, "%s", settings_field_label(&settings_fields[i], *settings_field(&v, i)));
	}
	return why;
}

// The reset is the running machine's: CP/M mode's only.
static bool shown(const bios_t *b, const bios_widget_t *w, const bios_field_t *f) {
	(void)b;
	(void)w;
	return f->kind != BIOS_FIELD_ACTION || board.cpm;
}

static void action(bios_t *b, const bios_widget_t *w, uint8_t id) {
	(void)w;
	if (id == ACTION_RESET) {
		bios_after(b, BIOS_AFTER_RESET);
		bios_message(b, "Done: the machine resets when set-up closes.");
	}
}

// A row shown as it changes (Columns, or every row put back): the width.
static void apply(bios_t *b, const bios_widget_t *w) {
	(void)b;
	(void)w;
	if (board.settings && board.width) {
		settings_t v = *board.settings;
		terminal_bios_to_settings(&v);
		board.width(&v);
	}
}

static const bios_widget_t terminal_widget = {
	.title = "The terminal",
	.tab = BIOS_TAB_MACHINE,
	.pane = {.fields = fields, .n = COUNT(fields)},
	.section = SETTINGS_SECTION_MACHINE(MACHINE_TAG_Z80_CPM),
	.work = &terminal_bios_values,
	.opened = &opened,
	.size = sizeof terminal_bios_values,
	.defaults = defaults,
	.fixed = fixed,
	.shown = shown,
	.action = action,
	.apply = apply,
};

// ---- the terminal's host: its own rows on the Line tab (the call's
// defaults), and the call window, both over terminal_call_t

#define AT(m) BIOS_AT(terminal_call_t, m)

static const char type_help[] = "The name telnet's TTYPE sends when the server asks (TERM there), and SSH's pty "
	"type in lower case. Empty: the Terminal type's (VT100, VT52, ADM3A). No spaces.";

static const bios_field_t host_fields[] = {
	{.kind = BIOS_FIELD_INFO, .id = INFO_DEFAULTS, .flags = BIOS_WIDE},
	{.kind = BIOS_FIELD_TEXT, .name = "Host to call", .offset = AT(host), .max = SETTINGS_HOST_MAX,
		.key = TERMINAL_BIOS_HOST,
		.help = "The host F11's call window starts with: a name or an address, with :port if it is not 23."},
#if WIFI_MODEM
	{.kind = BIOS_FIELD_CHOICE, .name = "Protocol", .offset = AT(proto), .key = TERMINAL_BIOS_PROTOCOL,
		.choice = &protos,
		.help = "telnet dials ATD\"host\"; SSH dials ATDS\"user:password@host\" (the XH-C3F's Zimodem "
			"only)."},
	{.kind = BIOS_FIELD_TEXT, .name = "SSH user", .offset = AT(user), .max = SETTINGS_SSH_USER_MAX,
		.key = TERMINAL_BIOS_SSH_USER, .help = "The SSH login's user: no @, :, \" or comma."},
	{.kind = BIOS_FIELD_SECRET, .name = "SSH password", .offset = AT(password), .max = SETTINGS_SSH_PASSWORD_MAX,
		.key = TERMINAL_BIOS_SSH_PASSWORD, .flags = BIOS_SPACES,
		.help = "Shown as stars, kept in flash as typed: no @, \" or comma."},
#endif
	{.kind = BIOS_FIELD_CHOICE, .name = "Telnet", .offset = AT(telnet), .key = TERMINAL_BIOS_TELNET,
		.choice = &telnets,
		.help = "The host's bytes outside a call F11 dialed (which has telnet on, or off under SSH): off as "
			"they come; auto, telnet from the first command the host sends; on, every FFh starts one."},
	{.kind = BIOS_FIELD_TEXT, .name = "Telnet terminal type", .offset = AT(type), .max = SETTINGS_TYPE_MAX,
		.key = TERMINAL_BIOS_TELNET_TYPE, .help = type_help},
};

static bool ssh(const terminal_call_t *c) {
	return WIFI_MODEM && c->proto == SETTINGS_PROTO_SSH;
}

static void host_defaults(void *work) {
	*(terminal_call_t *)work = (terminal_call_t){.telnet = SETTINGS_TELNET_OFF, .proto = SETTINGS_PROTO_TELNET};
}

// The call's rows only where the mode dials; the login only for SSH.
// Telnet and its terminal type are the host's bytes', in any mode.
static bool host_shown(const bios_t *b, const bios_widget_t *w, const bios_field_t *f) {
	(void)b;
	(void)w;
	if (f->kind == BIOS_FIELD_INFO) {
		return bios_line_gives(LINE_DIAL);
	}
	switch (f->offset) {
	case AT(host):
	case AT(proto):
		return bios_line_gives(LINE_DIAL);
#if WIFI_MODEM
	case AT(user):
	case AT(password):
		return bios_line_gives(LINE_DIAL) && ssh(w->work);
#endif
	default:
		return true;
	}
}

static void host_info(const bios_t *b, const bios_widget_t *w, uint8_t id, char *text, size_t n) {
	(void)b;
	(void)w;
	(void)id;
	snprintf(text, n, "F11 calls a host from the terminal in a window that starts with these; what is "
		"changed there is for that call only.");
}

// An empty type: whose it is then.
static const char *type_note(const bios_t *b, const bios_widget_t *w, const bios_field_t *f) {
	(void)b;
	static char note[SETTINGS_TYPE_MAX + 12];
	const terminal_call_t *c = w->work;
	if (f->offset != AT(type) || f->kind != BIOS_FIELD_TEXT || c->type[0]) {
		return NULL;
	}
	const char *type = board.calls && board.calls->type ? board.calls->type() : "VT100";
	char shown[SETTINGS_TYPE_MAX + 1];
	if (!ssh(c) || !terminal_ssh_term("", type, shown, sizeof shown)) {
		snprintf(shown, sizeof shown, "%s", type);
	}
	snprintf(note, sizeof note, "(empty: %s)", shown);
	return note;
}

static const bios_widget_t host_widget;

static bool host_is_chosen(const bios_t *b) {
	return bios_line_own_shown(b, &host_widget);
}

static const bios_widget_t host_widget = {
	.title = "The terminal's host",
	.tab = BIOS_TAB_LINE,
	.pane = {.fields = host_fields, .n = COUNT(host_fields)},
	.section = SETTINGS_SECTION_MACHINE(MACHINE_TAG_Z80_CPM),
	.work = &terminal_bios_host,
	.opened = &host_opened,
	.size = sizeof terminal_bios_host,
	.present = host_is_chosen,
	.defaults = host_defaults,
	.shown = host_shown,
	.info = host_info,
	.note = type_note,
};

// The call window: the call's rows, Connect; with a call up, the call and
// Hang up; where the line's mode does not dial, why.
static const bios_field_t call_fields[] = {
	{.kind = BIOS_FIELD_TEXT, .name = "Host", .offset = AT(host), .max = SETTINGS_HOST_MAX,
		.flags = BIOS_ENTER, .id = ACTION_CONNECT,
		.help = "A name or an address, with :port if it is not 23. Return connects."},
#if WIFI_MODEM
	{.kind = BIOS_FIELD_CHOICE, .name = "Protocol", .offset = AT(proto), .choice = &protos,
		.flags = BIOS_ENTER, .id = ACTION_CONNECT,
		.help = "telnet dials ATD\"host\", telnet on for the call; SSH dials ATDS\"user:password@host\" "
			"(the XH-C3F's Zimodem only)."},
	{.kind = BIOS_FIELD_TEXT, .name = "SSH user", .offset = AT(user), .max = SETTINGS_SSH_USER_MAX,
		.flags = BIOS_ENTER, .id = ACTION_CONNECT, .help = "The SSH login's user: no @, :, \" or comma."},
	{.kind = BIOS_FIELD_SECRET, .name = "SSH password", .offset = AT(password), .max = SETTINGS_SSH_PASSWORD_MAX,
		.flags = BIOS_ENTER | BIOS_SPACES, .id = ACTION_CONNECT,
		.help = "Shown as stars: no @, \" or comma."},
#endif
	{.kind = BIOS_FIELD_TEXT, .name = "Terminal type", .offset = AT(type), .max = SETTINGS_TYPE_MAX,
		.flags = BIOS_ENTER, .id = ACTION_CONNECT, .help = type_help},
	{.kind = BIOS_FIELD_ACTION, .name = "Connect", .id = ACTION_CONNECT,
		.help = "Dial the host through the modem; the modem's answer shows on the screen. Nothing here is "
			"saved: set-up's Line tab has the defaults."},
	{.kind = BIOS_FIELD_INFO, .name = "Call", .id = INFO_CALL},
	{.kind = BIOS_FIELD_ACTION, .name = "Hang up", .id = ACTION_HANG_UP,
		.help = "End the call: the modem's DTR, or +++ and ATH after 1.5 s of quiet each side."},
	{.kind = BIOS_FIELD_INFO, .id = INFO_WHY, .flags = BIOS_WIDE},
};

static const char *call_up(void) {
	return board.calls && board.calls->call ? board.calls->call() : NULL;
}

static bool dials(void) {
	return board.calls && bios_line_gives(LINE_DIAL);
}

static bool call_shown(const bios_t *b, const bios_widget_t *w, const bios_field_t *f) {
	(void)b;
	(void)w;
	if (f->kind == BIOS_FIELD_INFO && f->id == INFO_WHY) {
		return !dials();
	}
	if (!dials()) {
		return false;
	}
	if ((f->kind == BIOS_FIELD_INFO && f->id == INFO_CALL) ||
		(f->kind == BIOS_FIELD_ACTION && f->id == ACTION_HANG_UP)) {
		return call_up() != NULL;
	}
	if (call_up()) {
		return false; // one call at a time
	}
#if WIFI_MODEM
	if (f->kind != BIOS_FIELD_ACTION && (f->offset == AT(user) || f->offset == AT(password))) {
		return ssh(&call);
	}
#endif
	return true;
}

static void call_info(const bios_t *b, const bios_widget_t *w, uint8_t id, char *text, size_t n) {
	(void)b;
	(void)w;
	if (id == INFO_CALL) {
		snprintf(text, n, "%s", call_up() ? call_up() : "none");
	} else {
		snprintf(text, n, "Calling a host needs the WiFi modem on the line: set-up's Line tab, Mode (F12).");
	}
}

// Opened: the defaults, saved or as the frame left them.
static void call_open(bios_t *b, const bios_widget_t *w) {
	(void)b;
	(void)w;
	call = terminal_bios_host;
}

static void call_action(bios_t *b, const bios_widget_t *w, uint8_t id) {
	(void)w;
	if (!dials()) {
		return;
	}
	if (id == ACTION_HANG_UP) {
		if (call_up()) {
			board.calls->hang_up();
			bios_close(b);
		}
		return;
	}
	if (call_up()) {
		return;
	}
	if (!call.host[0]) {
		bios_message(b, "Type the host to call first.");
		return;
	}
	const char *why = board.calls->dial(&call);
	if (why) {
		bios_message(b, why);
	} else {
		bios_close(b);
	}
}

static const bios_widget_t call_widget = {
	.title = "Call a host",
	.tab = BIOS_TAB_LINE,
	.pane = {.fields = call_fields, .n = COUNT(call_fields)},
	.work = &call,
	.size = sizeof call,
	.shown = call_shown,
	.info = call_info,
	.open = call_open,
	.action = call_action,
	.note = type_note,
};

static const bios_widget_t *const call_widgets[] = {&call_widget};

const bios_config_t terminal_call = {
	.title = "Call a host",
	.widgets = call_widgets,
	.n = COUNT(call_widgets),
	.foot = "Return connects  Left/Right change  F1 help  Esc cancels",
};

#undef AT

// ---- the line's uses (bios_widgets.h's line_use_t)

static const line_use_t host_uses[] = {
	{.name = "the terminal's host", .needs = LINE_BYTES, .own = &host_widget,
		.sees = "The screen and keyboard as a terminal on the line: the host's bytes shown, the keys sent."},
};

static const line_use_t cpm_uses[] = {
	[TERMINAL_USE_TTY2] = {.name = "TTY2 serial port", .needs = LINE_BYTES,
		.sees = "The line is TTY2: AUX: in CP/M, console 1 in MP/M."},
	[TERMINAL_USE_PRINTER] = {.name = "TTY2 printer", .needs = LINE_PRINT,
		.sees = "LST: (ports 5 and 6) printed through the modem's AT+PRINT to the printer below; AUX: gets "
			"nothing."},
};

// Each mode's list, given at terminal_bios_init; its key from the start, for
// the store.
static bios_line_uses_t line_uses = {.key = TERMINAL_BIOS_USE};

// ---- the Exit tab: the demo

static const bios_field_t demo_fields[] = {
	{.kind = BIOS_FIELD_ACTION, .name = "Show the demo screen", .id = ACTION_DEMO,
		.help = "Every color, the fonts, both widths in turn and a tune, until a key. The terminal's screen "
			"comes back cleared."},
};

static bool demo_present(const bios_t *b) {
	(void)b;
	return board.demo != NULL;
}

static void demo_action(bios_t *b, const bios_widget_t *w, uint8_t id) {
	(void)b;
	(void)w;
	if (id == ACTION_DEMO && board.demo) {
		board.demo();
	}
}

static const bios_widget_t demo_widget = {
	.title = "The demo",
	.tab = BIOS_TAB_EXIT,
	.pane = {.fields = demo_fields, .n = COUNT(demo_fields)},
	.present = demo_present,
	.action = demo_action,
};

// ---- the config

// Terminal mode: CP/M mode's use is saved as it was.
static bool save(bios_t *b) {
	if (board.cpm) {
		return bios_store_bound_save(b);
	}
	const uint8_t use = bios_serial.use;
	bios_serial.use = cpm_use;
	const bool ok = bios_store_bound_save(b);
	bios_serial.use = use;
	return ok;
}

static const bios_widget_t *const widgets[] = {
	BIOS_PLATFORM_WIDGETS,
	&bios_line_widget,
	&host_widget,         // terminal mode's use's own rows, under the Line's
	&bios_storage_widget, // CP/M mode's drives (bios_storage_init)
	&terminal_widget,
	&demo_widget,
};

void terminal_bios_init(const terminal_bios_board_t *b) {
	board = *b;
	line_uses.uses = board.cpm ? cpm_uses : host_uses;
	line_uses.n = board.cpm ? (uint8_t)COUNT(cpm_uses) : (uint8_t)COUNT(host_uses);
	cpm_use = bios_serial.use;
}

void terminal_bios_to_settings(settings_t *s) {
	const uint8_t *v = (const uint8_t *)&terminal_bios_values;
	for (unsigned i = 0; i < sizeof terminal_bios_values; ++i) {
		*settings_field(s, setting_of[i]) = v[i];
	}
	const terminal_call_t *h = &terminal_bios_host;
	s->telnet = h->telnet;
	s->call_proto = h->proto;
	settings_set_telnet_type(s, h->type);
	settings_set_telnet_host(s, h->host);
#if WIFI_MODEM
	settings_set_ssh_user(s, h->user);
	settings_set_ssh_password(s, h->password);
#endif
	// CP/M mode's printer: TTY2's use, where the mode prints (its list is
	// the use's meaning only in CP/M mode).
	s->printer = s->mode == SETTINGS_MODE_CPM && s->line_mode == SETTINGS_LINE_MODEM &&
			bios_serial.use == TERMINAL_USE_PRINTER ? SETTINGS_PRINTER_IPP : SETTINGS_PRINTER_OFF;
}

void terminal_bios_from_record(const settings_t *s) {
	uint8_t *v = (uint8_t *)&terminal_bios_values;
	for (unsigned i = 0; i < sizeof terminal_bios_values; ++i) {
		v[i] = ((const uint8_t *)s)[setting_of[i]];
	}
	terminal_bios_line_from_record(s);
}

void terminal_bios_line_from_record(const settings_t *s) {
	terminal_call_t *h = &terminal_bios_host;
	h->telnet = s->telnet;
	h->proto = s->call_proto;
	snprintf(h->type, sizeof h->type, "%s", s->telnet_type);
	snprintf(h->host, sizeof h->host, "%s", s->telnet_host);
#if WIFI_MODEM
	snprintf(h->user, sizeof h->user, "%s", s->ssh_user);
	snprintf(h->password, sizeof h->password, "%s", s->ssh_password);
#endif
	bios_serial.use = s->printer == SETTINGS_PRINTER_IPP ? TERMINAL_USE_PRINTER : TERMINAL_USE_TTY2;
}

const bios_config_t terminal_bios = {
	.title = "DVI Terminal set-up",
	.widgets = widgets,
	.n = COUNT(widgets),
	.save = save,
	.clear_all = true,
	.machine = MACHINE_TAG_Z80_CPM,
	.line = &line_uses,
};
