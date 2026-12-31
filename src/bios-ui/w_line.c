// The Line widget (bios_widgets.h, bd o62.3.1, o62.3.2, o62.3.3, o62.3.4;
// docs/agents/setup-ui.md): the serial line as one chain, UART0 -> the
// line's mode -> what the machine sees on it, the board's for every firmware
// (the store's LINE section, 8004h). The machine's uses of the line are its
// own list (bios_config_t.line), the use chosen kept in its own section.
//
// The mode and the modem's kind take effect at the next start (BIOS_RESTARTS):
// the line is set up once, before anything uses it. The rest is only kept
// here; the board's serial port and printer read it (bios_store_to_settings)
// when set-up closes.
//
// The managed modem's Network sub-pane (WIFI_MODEM builds) edits the network
// kept for it, and acts on the module at once through the board's modem
// hooks, by the network as edited, saved or not (bios.h's rule): its
// actions are only noted on a key, and done from the main loop (poll), the
// pane drawn first; the module's state is drawn again as it changes.
#include <stdio.h>
#include <string.h>

#include "bios_internal.h"
#include "bios_widgets.h"
#include "dvt_macros.h"
#include "ipv4.h"
#include "machine_tag.h"
#include "settings.h"

bios_serial_t bios_serial;
static bios_serial_t opened;
static uint8_t mode_applied; // the Mode as last applied: a new one is seen in apply
#define BIOS_JOB_MAX 64 // the last job's line, as shown

// Indexed by SETTINGS_LINE_*: a new mode is a new row, never a reused value.
static const bios_line_mode_t line_modes[] = {
	[SETTINGS_LINE_SERIAL] = {.gives = LINE_BYTES},
	[SETTINGS_LINE_MODEM] = {.gives = LINE_BYTES | LINE_DIAL | LINE_PRINT, .modem = true},
};

static const bios_choice_t modes = {2, {SETTINGS_LINE_SERIAL, SETTINGS_LINE_MODEM}, {"serial port", "WiFi modem"}};
static const bios_choice_t modems = {2, {SETTINGS_LINE_MODEM_BARE, SETTINGS_LINE_MODEM_MANAGED},
	{"bare", "managed"}};
static const bios_choice_t bauds = {SETTINGS_CHOICES_BAUD};
#if WIFI_MODEM
static const bios_choice_t modem_bauds = {SETTINGS_CHOICES_MODEM_BAUD};
#endif
static const bios_choice_t framings = {SETTINGS_CHOICES_FRAMING};
static const bios_choice_t flows = {SETTINGS_CHOICES_FLOW};
static const bios_choice_t sends = {SETTINGS_CHOICES_IPP_SENDS};
static const bios_choice_t idles = {SETTINGS_CHOICES_JOB_IDLE};
// The machine's uses: every index the store may hold (the list is each
// machine's, and may be shorter), their names filled in at opening from the
// config's list; offered only those there that the mode gives.
#define USES_MAX 16
static bios_choice_t uses = {USES_MAX, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
	{"", "", "", "", "", "", "", "", "", "", "", "", "", "", "", ""}};

#define AT(m) BIOS_AT(bios_serial_t, m)

enum {
	INFO_SEES = 1,
	INFO_JOB,
	// the Network sub-pane's (WIFI_MODEM)
	INFO_MODEM,
	INFO_JOINED,
	INFO_ADDRESS,
	INFO_FIRMWARE,
	INFO_MODULE,
	INFO_PROBLEM,
	INFO_PROGRESS,
};

#if WIFI_MODEM

// The Network sub-pane's actions; _YES: the question's Y.
enum { ACT_JOIN = 1, ACT_RESET, ACT_DEFAULTS, ACT_DEFAULTS_YES, ACT_UPDATE, ACT_UPDATE_YES };

#define BAR 40 // the firmware write's progress bar's steps

static bios_line_modem_t lm;

static const bios_choice_t addressings = {2, {SETTINGS_ADDRESSING_DHCP, SETTINGS_ADDRESSING_STATIC},
	{"DHCP", "static"}};

static const bios_field_t network_fields[] = {
	{.kind = BIOS_FIELD_TEXT, .name = "Network", .offset = AT(ssid), .max = SETTINGS_SSID_MAX,
		.key = BIOS_LINE_SSID, .flags = BIOS_SPACES,
		.help = "The WiFi network's name (SSID) the modem joins. Empty: the module keeps the one it has."},
	{.kind = BIOS_FIELD_SECRET, .name = "Password", .offset = AT(password), .max = SETTINGS_PASSWORD_MAX,
		.key = BIOS_LINE_PASSWORD, .flags = BIOS_SPACES,
		.help = "The network's passphrase, shown as stars. Kept in flash as typed."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Addressing", .offset = AT(addressing), .key = BIOS_LINE_ADDRESSING,
		.choice = &addressings,
		.help = "DHCP: the network gives the modem its address. Static: the four addresses below."},
	{.kind = BIOS_FIELD_ADDRESS, .name = "IP address", .offset = AT(address[SETTINGS_ADDR_IP]),
		.key = BIOS_LINE_IP, .help = "The modem's own address, as 192.168.1.20."},
	{.kind = BIOS_FIELD_ADDRESS, .name = "Subnet mask", .offset = AT(address[SETTINGS_ADDR_MASK]),
		.key = BIOS_LINE_MASK, .help = "Which addresses are on the network, as 255.255.255.0."},
	{.kind = BIOS_FIELD_ADDRESS, .name = "Gateway", .offset = AT(address[SETTINGS_ADDR_GATEWAY]),
		.key = BIOS_LINE_GATEWAY, .help = "The router to everything else, on the same network."},
	{.kind = BIOS_FIELD_ADDRESS, .name = "DNS server", .offset = AT(address[SETTINGS_ADDR_DNS]),
		.key = BIOS_LINE_DNS, .help = "Where host names are looked up: often the gateway."},
	{.kind = BIOS_FIELD_ACTION, .name = "Join the network", .id = ACT_JOIN,
		.help = "Give the modem the network above now, saved or not. F10 keeps it; leaving without saving "
			"gives it the saved one again."},
	{.kind = BIOS_FIELD_ACTION, .name = "Reset the modem", .id = ACT_RESET,
		.help = "Reset the module and set it up again, with the network above. The line is the modem's "
			"meanwhile."},
	{.kind = BIOS_FIELD_ACTION, .name = "Modem defaults", .id = ACT_DEFAULTS,
		.help = "Give the module its factory settings, then ours and the network above. Asks first."},
	{.kind = BIOS_FIELD_ACTION, .name = "Update its firmware", .id = ACT_UPDATE,
		.help = "Write ZIMODEM.ZMI from the root of the SD card or a USB stick into the module, once it is "
			"checked to be for the module fitted. Asks first. Do not power off meanwhile. A module without "
			"Zimodem: wait for \"no answer\" first, some 80 seconds after the start."},
	{.kind = BIOS_FIELD_INFO, .name = "Modem", .id = INFO_MODEM},
	{.kind = BIOS_FIELD_INFO, .name = "Joined", .id = INFO_JOINED},
	{.kind = BIOS_FIELD_INFO, .name = "Its address", .id = INFO_ADDRESS},
	{.kind = BIOS_FIELD_INFO, .name = "Firmware", .id = INFO_FIRMWARE},
	{.kind = BIOS_FIELD_INFO, .name = "Module", .id = INFO_MODULE},
	{.kind = BIOS_FIELD_INFO, .name = "Problem", .id = INFO_PROBLEM},
	{.kind = BIOS_FIELD_INFO, .flags = BIOS_WIDE, .id = INFO_PROGRESS},
};

static const bios_pane_t network_pane = {
	.title = "WiFi modem",
	.fields = network_fields,
	.n = COUNT(network_fields),
};

#endif

static const bios_field_t fields[] = {
	{.kind = BIOS_FIELD_CHOICE, .name = "Mode", .offset = AT(mode), .key = BIOS_LINE_MODE,
		.flags = BIOS_RESTARTS | BIOS_LIVE, .choice = &modes,
		.help = "A plain serial port, or a WiFi modem (Zimodem) on it, which dials out and prints."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Modem", .offset = AT(modem), .key = BIOS_LINE_MODEM,
		.flags = BIOS_RESTARTS, .choice = &modems,
		.help = "Which Zimodem: a bare one on the serial port's pins, set up on itself; or the board's own, "
			"which the firmware starts and updates (8N1 RTS/CTS)."},
#if WIFI_MODEM
	{.kind = BIOS_FIELD_CHOICE, .name = "Modem rate", .offset = AT(modem_baud), .key = BIOS_LINE_MODEM_BAUD,
		.flags = BIOS_RESTARTS, .choice = &modem_bauds,
		.help = "The managed modem's line. Over 921600 wants this release's Zimodem in it; a rate "
			"that fails goes back to 921600."},
#endif
	{.kind = BIOS_FIELD_CHOICE, .name = "Baud rate", .offset = AT(baud), .key = BIOS_LINE_BAUD, .choice = &bauds,
		.help = "The line's speed. 230400 and up want RTS/CTS: without it a full screen sent at once "
			"comes too fast."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Data/parity/stop", .offset = AT(framing), .key = BIOS_LINE_FRAMING,
		.choice = &framings, .help = "Data bits, parity (None, Even, Odd) and stop bits."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Flow control", .offset = AT(flow), .key = BIOS_LINE_FLOW, .choice = &flows,
		.help = "RTS/CTS holds the other end on the board's CTS and RTS pins, where it has them. XON/XOFF "
			"takes Ctrl+Q and Ctrl+S out of the bytes received."},
#if WIFI_MODEM
	{.kind = BIOS_FIELD_PANE, .name = "WiFi network", .pane = &network_pane,
		.help = "The managed modem's network and addresses, its state, a reset, its defaults and its "
			"firmware."},
#endif
	{.kind = BIOS_FIELD_CHOICE, .name = "Use", .offset = AT(use), .flags = BIOS_MACHINE, .choice = &uses,
		.help = "What the machine puts on the line. Only the uses the mode gives are offered: dialing out "
			"and printing need the WiFi modem."},
	{.kind = BIOS_FIELD_INFO, .name = "Sees", .id = INFO_SEES, .flags = BIOS_WIDE},
	{.kind = BIOS_FIELD_CHOICE, .name = "IPP sends", .offset = AT(printer_text), .key = BIOS_LINE_IPP_SENDS,
		.choice = &sends,
		.help = "Text: the printer gets plain text, line ends made CR LF (AT+PRINTA). Raw: the bytes as they "
			"come, for a printer that takes its own language (AT+PRINTR)."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Job ends after", .offset = AT(printer_idle), .key = BIOS_LINE_JOB_IDLE,
		.choice = &idles, .help = "A job is sent to the printer once no byte came for this long."},
	{.kind = BIOS_FIELD_TEXT, .name = "Printer", .offset = AT(printer_target), .max = SETTINGS_TARGET_MAX,
		.key = BIOS_LINE_TARGET, .flags = BIOS_WIDE,
		.help = "The IPP printer, as host:port/path (printer:631/ipp). The modem sends it each job."},
	{.kind = BIOS_FIELD_INFO, .name = "Last job", .id = INFO_JOB},
};

void bios_serial_defaults(bios_serial_t *s) {
	*s = (bios_serial_t){.mode = SETTINGS_LINE_SERIAL, .baud = SETTINGS_BAUD_DEFAULT, .framing = 0,
		.flow = SETTINGS_FLOW_NONE, .modem = SETTINGS_LINE_MODEM_BARE, .printer_text = 1,
		.printer_idle = SETTINGS_PRINTER_IDLE_DEFAULT, .use = 0};
#if WIFI_MODEM
	s->modem_baud = SETTINGS_MODEM_BAUD_DEFAULT;
#endif
}

static void defaults(void *work) {
	bios_serial_defaults(work);
	mode_applied = bios_serial.mode; // the defaults whole: not a mode gone back to
}

static const bios_line_mode_t *mode_of(uint8_t mode) {
	return &line_modes[mode < COUNT(line_modes) ? mode : SETTINGS_LINE_SERIAL];
}

static const bios_line_uses_t *line_uses(const bios_t *b) {
	const bios_line_uses_t *l = bios_config(b)->line;
	return l && l->n ? l : NULL;
}

static bool managed_here(const bios_t *b) {
	const bios_board_t *board = bios_board(b);
	return board && board->managed_modem && board->managed_modem();
}

// The managed modem is on the line: it fixes the line's rows.
static bool managed(const bios_t *b) {
	return mode_of(bios_serial.mode)->modem && bios_serial.modem == SETTINGS_LINE_MODEM_MANAGED && managed_here(b);
}

static bool rtscts_here(const bios_t *b) {
	const bios_board_t *board = bios_board(b);
	return board && board->rtscts && board->rtscts();
}

static bool use_offered(const bios_t *b, uint8_t use) {
	const bios_line_uses_t *l = line_uses(b);
	return l && use < l->n && use < USES_MAX &&
		!(l->uses[use].needs & ~mode_of(bios_serial.mode)->gives);
}

// The use chosen, if the mode gives it; NULL: none.
static const line_use_t *chosen(const bios_t *b) {
	return use_offered(b, bios_serial.use) ? &line_uses(b)->uses[bios_serial.use] : NULL;
}

// The first use the mode gives (the chosen one when it does), so a new mode
// never leaves a use it cannot give chosen.
static void use_given(const bios_t *b) {
	if (!line_uses(b) || use_offered(b, bios_serial.use)) {
		return;
	}
	for (uint8_t i = 0; i < line_uses(b)->n; ++i) {
		if (use_offered(b, i)) {
			bios_serial.use = i;
			return;
		}
	}
}

bool bios_line_own_shown(const bios_t *b, const bios_widget_t *own) {
	const line_use_t *u = chosen(b);
	return u && u->own == own;
}

bool bios_line_gives(uint8_t what) {
	return (mode_of(bios_serial.mode)->gives & what) == what;
}

static bool prints(const bios_t *b) {
	const line_use_t *u = chosen(b);
	return mode_of(bios_serial.mode)->modem && u && (u->needs & LINE_PRINT);
}

// The printer's last job into text; false: none yet.
static bool last_job(const bios_t *b, char *text, size_t n) {
	const bios_board_t *board = bios_board(b);
	text[0] = '\0';
	return board && board->print_job && board->print_job(text, n);
}

#if WIFI_MODEM

// The managed modem is on the line, and the board shows it: the Network
// sub-pane.
static bool modem_shown(const bios_t *b) {
	return managed(b) && bios_board(b)->modem;
}

static void modem_state(const bios_t *b, bios_modem_t *m) {
	*m = (bios_modem_t){0};
	if (modem_shown(b)) {
		bios_board(b)->modem(m);
	}
}

static bool is_static(void) {
	return bios_serial.addressing == SETTINGS_ADDRESSING_STATIC;
}

// The network as edited, for the board's hooks.
static bios_network_t network(void) {
	return (bios_network_t){.ssid = bios_serial.ssid, .password = bios_serial.password, .fixed = is_static(),
		.address = (const uint8_t (*)[4])bios_serial.address};
}

static bool has_text(const char *t) {
	return t && t[0];
}

// The sub-pane's info rows: a problem and the work's progress only when
// there is one.
static bool modem_info_shown(const bios_t *b, uint8_t id) {
	bios_modem_t m;
	modem_state(b, &m);
	switch (id) {
	case INFO_ADDRESS:
		return m.joined;
	case INFO_MODULE:
		return has_text(m.module);
	case INFO_PROBLEM:
		return has_text(m.problem);
	case INFO_PROGRESS:
		return m.total || has_text(m.message);
	default:
		return true;
	}
}

static void modem_info(const bios_t *b, uint8_t id, char *text, size_t n) {
	bios_modem_t m;
	modem_state(b, &m);
	text[0] = '\0';
	switch (id) {
	case INFO_MODEM:
		snprintf(text, n, "%s", !m.started ? "not started: it starts with the board, in this mode"
			: has_text(m.state) ? m.state : "?");
		break;
	case INFO_JOINED:
		if (m.joined) {
			snprintf(text, n, "%s", has_text(m.ssid) ? m.ssid : "?");
		} else {
			snprintf(text, n, "%s", m.started && !m.busy ? "no network" : "-");
		}
		break;
	case INFO_FIRMWARE:
		if (has_text(m.version)) {
			snprintf(text, n, "Zimodem %s", m.version);
		} else {
			snprintf(text, n, "not known yet");
		}
		break;
	case INFO_ADDRESS:
		snprintf(text, n, "%s%s", has_text(m.ip) ? m.ip : "?", m.fixed ? " (static)" : " (DHCP)");
		break;
	case INFO_MODULE:
		snprintf(text, n, "%s", has_text(m.module) ? m.module : "");
		break;
	case INFO_PROBLEM:
		snprintf(text, n, "%s", has_text(m.problem) ? m.problem : "");
		break;
	case INFO_PROGRESS:
		if (m.total && n > BAR + 8) {
			const uint32_t done = m.done < m.total ? m.done : m.total;
			const unsigned steps = (unsigned)((uint64_t)done * BAR / m.total);
			text[0] = '[';
			for (unsigned i = 0; i < BAR; ++i) {
				text[1 + i] = i < steps ? '#' : '.';
			}
			snprintf(text + 1 + BAR, n - 1 - BAR, "] %3u%%", (unsigned)((uint64_t)done * 100 / m.total));
		} else {
			snprintf(text, n, "%s", has_text(m.message) ? m.message : "");
		}
		break;
	default:
		break;
	}
}

// A hash of what the pane shows of the modem: drawn again when it changes.
static uint32_t hash_text(uint32_t h, const char *t) {
	for (; t && *t; ++t) {
		h = (h ^ (uint8_t)*t) * 16777619u;
	}
	return (h ^ 0xffu) * 16777619u;
}

static uint32_t modem_hash(const bios_t *b) {
	bios_modem_t m;
	modem_state(b, &m);
	uint32_t h = 2166136261u;
	h = hash_text(h, m.state);
	h = hash_text(h, m.ssid);
	h = hash_text(h, m.ip);
	h = hash_text(h, m.version);
	h = hash_text(h, m.module);
	h = hash_text(h, m.problem);
	h = hash_text(h, m.message);
	const uint32_t flags = (uint32_t)m.started | (uint32_t)m.busy << 1 | (uint32_t)m.joined << 2 |
		(uint32_t)m.fixed << 3;
	h = (h ^ flags) * 16777619u;
	h = (h ^ m.done) * 16777619u;
	return (h ^ m.total) * 16777619u;
}

// A static set-up is a sound one: false, the message says what is wrong.
static bool static_ok(bios_t *b) {
	if (!is_static()) {
		return true;
	}
	if (!bios_serial.ssid[0]) {
		bios_message(b, "A static address needs the network's name.");
		return false;
	}
	const char *problem = ipv4_static_problem(bios_serial.address[SETTINGS_ADDR_IP],
		bios_serial.address[SETTINGS_ADDR_MASK], bios_serial.address[SETTINGS_ADDR_GATEWAY],
		bios_serial.address[SETTINGS_ADDR_DNS]);
	if (problem) {
		bios_message(b, problem);
		return false;
	}
	return true;
}

// Return on an action: only noted; the poll does it.
static void action(bios_t *b, const bios_widget_t *w, uint8_t id) {
	bios_modem_t m;
	modem_state(b, &m);
	if (!modem_shown(b)) {
		return;
	}
	switch (id) {
	case ACT_JOIN:
		if (static_ok(b)) {
			lm.work = id;
		}
		break;
	case ACT_RESET:
		lm.work = id;
		break;
	case ACT_DEFAULTS:
		bios_ask(b, w, "The module's factory settings, then ours and this network? Y / N", ACT_DEFAULTS_YES);
		break;
	case ACT_DEFAULTS_YES:
		lm.work = id;
		break;
	case ACT_UPDATE:
		if (m.busy) {
			bios_message(b, "The modem is busy: wait for \"ready\" or \"no answer\" below.");
		} else {
			bios_message(b, "Looking for ZIMODEM.ZMI on the SD card and the USB stick...");
			lm.work = id;
		}
		break;
	case ACT_UPDATE_YES:
		lm.work = id;
		break;
	default:
		break;
	}
}

// The work an action noted, from the main loop: the pane is shown first, as
// finding and checking the file takes a while.
static void modem_work(bios_t *b, const bios_widget_t *w) {
	const bios_board_t *board = bios_board(b);
	const uint8_t id = lm.work;
	lm.work = 0;
	if (board->show) {
		bios_draw(b);
		board->show();
	}
	const bios_network_t net = network();
	const char *why = NULL;
	switch (id) {
	case ACT_JOIN:
		why = board->modem_join ? board->modem_join(&net) : "The board cannot do that.";
		if (!why) {
			lm.sent = true;
			bios_message(b, !bios_serial.ssid[0] ? "The module keeps its own network."
				: bios_changed(b) ? "Joining the network: F10 keeps it, leaving unsaved goes back."
				: "Joining the network.");
		}
		break;
	case ACT_RESET:
		why = board->modem_reset ? board->modem_reset(&net) : "The board cannot do that.";
		if (!why) {
			lm.sent = true;
			bios_message(b, "Resetting it: the line is the modem's until it is set up.");
		}
		break;
	case ACT_DEFAULTS_YES:
		why = board->modem_defaults ? board->modem_defaults(&net) : "The board cannot do that.";
		if (!why) {
			lm.sent = true;
			bios_message(b, "Its factory settings, then ours: this takes a while.");
		}
		break;
	case ACT_UPDATE:
		if (!board->modem_update_check || !board->modem_update) {
			why = "The board cannot do that.";
		} else if (board->modem_update_check(lm.text, sizeof lm.text)) {
			snprintf(lm.question, sizeof lm.question, "%.90s. Write it into the module? Y / N", lm.text);
			bios_ask(b, w, lm.question, ACT_UPDATE_YES);
		} else {
			why = lm.text;
		}
		break;
	case ACT_UPDATE_YES:
		why = board->modem_update();
		if (!why) {
			bios_message(b, "Writing it: do not power off.");
		}
		break;
	default:
		break;
	}
	if (why) {
		bios_message(b, why);
	}
}

static void pane_open(bios_t *b, const bios_widget_t *w, const bios_pane_t *pane, bool open) {
	(void)w;
	lm.open = open && pane == &network_pane;
	lm.work = 0;
	lm.shown = lm.open ? modem_hash(b) : 0;
}

static bool poll(bios_t *b, const bios_widget_t *w) {
	if (!lm.open) {
		return false;
	}
	if (lm.work) {
		modem_work(b, w);
		lm.shown = modem_hash(b);
		return true;
	}
	const uint32_t h = modem_hash(b);
	if (h == lm.shown) {
		return false;
	}
	lm.shown = h;
	return true;
}

#endif

static bool shown(const bios_t *b, const bios_widget_t *w, const bios_field_t *f) {
	(void)w;
#if WIFI_MODEM
	if (f->kind == BIOS_FIELD_PANE) {
		return modem_shown(b);
	}
	// The sub-pane's: the static addresses only under static (kept under
	// DHCP too), the rest but some info rows always.
	if (f->kind == BIOS_FIELD_ADDRESS) {
		return is_static();
	}
	if (f->kind == BIOS_FIELD_INFO && f->id >= INFO_MODEM) {
		return modem_info_shown(b, f->id);
	}
#endif
	if (f->kind == BIOS_FIELD_INFO) {
		char job[BIOS_JOB_MAX];
		return f->id == INFO_SEES ? line_uses(b) != NULL : prints(b) && last_job(b, job, sizeof job);
	}
	switch (f->offset) {
	case AT(modem):
		return mode_of(bios_serial.mode)->modem;
#if WIFI_MODEM
	case AT(modem_baud):
		return managed(b);
#endif
	case AT(use):
		return line_uses(b) != NULL;
	case AT(printer_text):
	case AT(printer_idle):
	case AT(printer_target):
		return prints(b);
	default:
		return true;
	}
}

static const char *fixed(const bios_t *b, const bios_widget_t *w, const bios_field_t *f, char *in_use, size_t n) {
	(void)w;
	if (f->kind != BIOS_FIELD_CHOICE) {
		return NULL;
	}
	switch (f->offset) {
	case AT(modem):
		if (!managed_here(b)) {
			snprintf(in_use, n, "%s", bios_choice_label(&modems, SETTINGS_LINE_MODEM_BARE));
			return "no managed modem";
		}
		return NULL;
	case AT(baud):
		if (managed(b)) {
#if WIFI_MODEM
			snprintf(in_use, n, "%s", bios_choice_label(&modem_bauds, bios_serial.modem_baud));
#else
			snprintf(in_use, n, "%u", SETTINGS_MODEM_BAUD);
#endif
			return "managed modem";
		}
		return NULL;
	case AT(framing):
		if (managed(b)) {
			snprintf(in_use, n, "8N1");
			return "managed modem";
		}
		return NULL;
	case AT(flow):
		if (managed(b)) {
			snprintf(in_use, n, "RTS/CTS");
			return "managed modem";
		}
		return NULL;
	case AT(use):
		if (!chosen(b)) {
			snprintf(in_use, n, "none");
			return "the mode gives none";
		}
		return NULL;
	default:
		return NULL;
	}
}

static bool offered(const bios_t *b, const bios_widget_t *w, const bios_field_t *f, uint8_t value) {
	(void)w;
	if (f->offset == AT(flow)) {
		return value != SETTINGS_FLOW_RTSCTS || rtscts_here(b);
	}
	if (f->offset == AT(use)) {
		return use_offered(b, value);
	}
	return true;
}

static const char *note(const bios_t *b, const bios_widget_t *w, const bios_field_t *f) {
	(void)w;
	if (f->offset == AT(flow) && bios_serial.flow == SETTINGS_FLOW_RTSCTS && !rtscts_here(b)) {
		return "(no pins: none)";
	}
	return NULL;
}

static void info(const bios_t *b, const bios_widget_t *w, uint8_t id, char *text, size_t n) {
	(void)w;
#if WIFI_MODEM
	if (id >= INFO_MODEM) {
		modem_info(b, id, text, n);
		return;
	}
#endif
	if (id == INFO_JOB) {
		last_job(b, text, n);
		return;
	}
	const line_use_t *u = chosen(b);
	snprintf(text, n, "%s", u && u->sees ? u->sees : "The machine sees nothing on the line: the mode gives none "
		"of its uses.");
}

// The names of the config's uses on the Use row.
static void opening(bios_t *b, const bios_widget_t *w) {
	(void)w;
	const bios_line_uses_t *l = line_uses(b);
	for (unsigned i = 0; i < USES_MAX; ++i) {
		uses.labels[i] = l && i < l->n ? l->uses[i].name : "";
	}
	// A use the mode does not give (a shorter list than the one saved): the
	// first it gives, as set-up opened, not a change to ask about.
	use_given(b);
	opened.use = bios_serial.use;
	mode_applied = bios_serial.mode;
#if WIFI_MODEM
	lm = (bios_line_modem_t){0};
#endif
}

// A new mode: a use it gives; the WiFi modem's, on a board with the managed
// modem, starts at that one (the defaults know no board). Back at the mode
// set-up opened with, its modem and use are back too: looking at another mode
// is not a change to ask about. Nothing else is applied at once: the line is
// set up at the start (BIOS_RESTARTS).
static void apply(bios_t *b, const bios_widget_t *w) {
	(void)w;
	if (bios_serial.mode != mode_applied && bios_serial.mode == opened.mode) {
		bios_serial.modem = opened.modem;
		bios_serial.use = opened.use;
	} else if (bios_serial.mode != mode_applied && mode_of(bios_serial.mode)->modem &&
		!mode_of(mode_applied)->modem && managed_here(b)) {
		bios_serial.modem = SETTINGS_LINE_MODEM_MANAGED;
	}
	mode_applied = bios_serial.mode;
	use_given(b);
}

// Left without saving: the values as opened are not a new mode; a module
// given another network since joins the saved one again.
static void put_back(bios_t *b, const bios_widget_t *w) {
	(void)w;
	mode_applied = bios_serial.mode;
#if WIFI_MODEM
	const bios_board_t *board = bios_board(b);
	if (lm.sent && board && board->modem_put_back) {
		const bios_network_t net = network();
		board->modem_put_back(&net);
	}
	lm.sent = false;
#else
	(void)b;
#endif
}

const bios_widget_t bios_line_widget = {
	.title = "Serial line",
	.tab = BIOS_TAB_LINE,
	.pane = {.fields = fields, .n = COUNT(fields)},
	.section = SETTINGS_SECTION_LINE,
	.work = &bios_serial,
	.opened = &opened,
	.size = sizeof bios_serial,
	.defaults = defaults,
	.fixed = fixed,
	.shown = shown,
	.offered = offered,
	.note = note,
	.info = info,
	.open = opening,
	.apply = apply,
	.put_back = put_back,
#if WIFI_MODEM
	.action = action,
	.pane_open = pane_open,
	.poll = poll,
#endif
};
