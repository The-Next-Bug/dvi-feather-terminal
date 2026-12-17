// The Line widget (bios_widgets.h, bd o62.3.1, o62.3.3, o62.3.4;
// docs/ideas/bios-setup.md 2b): the serial line as one chain, UART0 -> the
// line's mode -> what the machine sees on it, the board's for every firmware
// (the store's LINE section, 8004h). The machine's uses of the line are its
// own list (bios_config_t.line), the use chosen kept in its own section.
//
// The mode and the modem's kind take effect at the next start (BIOS_RESTARTS):
// the line is set up once, before anything uses it. The rest is only kept
// here; the board's serial port and printer read it (bios_store_to_settings)
// when set-up closes, as SET-UP's rows today.
#include <stdio.h>
#include <string.h>

#include "bios_internal.h"
#include "bios_widgets.h"
#include "dvt_macros.h"
#include "machine_tag.h"
#include "settings.h"

bios_serial_t bios_serial;
static bios_serial_t opened;

// Indexed by SETTINGS_LINE_*: a new mode is a new row, never a reused value.
static const bios_line_mode_t line_modes[] = {
	[SETTINGS_LINE_SERIAL] = {.gives = LINE_BYTES},
	[SETTINGS_LINE_MODEM] = {.gives = LINE_BYTES | LINE_DIAL | LINE_PRINT, .modem = true},
};

static const bios_choice_t modes = {2, {SETTINGS_LINE_SERIAL, SETTINGS_LINE_MODEM}, {"serial port", "WiFi modem"}};
static const bios_choice_t modems = {2, {SETTINGS_LINE_MODEM_BARE, SETTINGS_LINE_MODEM_MANAGED},
	{"bare", "managed"}};
static const bios_choice_t bauds = {SETTINGS_CHOICES_BAUD};
static const bios_choice_t framings = {SETTINGS_CHOICES_FRAMING};
static const bios_choice_t flows = {SETTINGS_CHOICES_FLOW};
static const bios_choice_t sends = {SETTINGS_CHOICES_IPP_SENDS};
static const bios_choice_t idles = {SETTINGS_CHOICES_JOB_IDLE};
// The machine's uses: every index the store may hold (the list is each
// machine's, and may be shorter), their names filled in at opening from the
// config's list; offered only those there that the mode gives.
static bios_choice_t uses = {BIOS_CHOICES_MAX, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
	{"", "", "", "", "", "", "", "", "", "", "", "", "", "", "", ""}};

#define AT(m) BIOS_AT(bios_serial_t, m)

enum { INFO_SEES = 1, INFO_JOB };

static const bios_field_t fields[] = {
	{.kind = BIOS_FIELD_CHOICE, .name = "Mode", .offset = AT(mode), .key = BIOS_LINE_MODE,
		.flags = BIOS_RESTARTS | BIOS_LIVE, .choice = &modes,
		.help = "A plain serial port, or a WiFi modem (Zimodem) on it, which dials out and prints."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Modem", .offset = AT(modem), .key = BIOS_LINE_MODEM,
		.flags = BIOS_RESTARTS, .choice = &modems,
		.help = "Which Zimodem: a bare one on the serial port's pins, set up on itself; or the board's own, "
			"which the firmware starts and updates (921600 8N1 RTS/CTS)."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Baud rate", .offset = AT(baud), .key = BIOS_LINE_BAUD, .choice = &bauds,
		.help = "The line's speed. 230400 and up want RTS/CTS: without it a full screen sent at once "
			"comes too fast."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Data/parity/stop", .offset = AT(framing), .key = BIOS_LINE_FRAMING,
		.choice = &framings, .help = "Data bits, parity (None, Even, Odd) and stop bits."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Flow control", .offset = AT(flow), .key = BIOS_LINE_FLOW, .choice = &flows,
		.help = "RTS/CTS holds the other end on the board's CTS and RTS pins, where it has them. XON/XOFF "
			"takes Ctrl+Q and Ctrl+S out of the bytes received."},
	// The Network sub-pane goes here (managed modem; o62.3.2).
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
		.key = BIOS_LINE_TARGET,
		.help = "The IPP printer, as host:port/path (printer:631/ipp). The modem sends it each job."},
	{.kind = BIOS_FIELD_INFO, .name = "Last job", .id = INFO_JOB},
};

void bios_serial_defaults(bios_serial_t *s) {
	*s = (bios_serial_t){.mode = SETTINGS_LINE_SERIAL, .baud = SETTINGS_BAUD_DEFAULT, .framing = 0,
		.flow = SETTINGS_FLOW_NONE, .modem = SETTINGS_LINE_MODEM_BARE, .printer_text = 1,
		.printer_idle = SETTINGS_PRINTER_IDLE_DEFAULT, .use = 0};
}

static void defaults(void *work) {
	bios_serial_defaults(work);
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
	return l && use < l->n && use < BIOS_CHOICES_MAX &&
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

static bool prints(const bios_t *b) {
	const line_use_t *u = chosen(b);
	return mode_of(bios_serial.mode)->modem && u && (u->needs & LINE_PRINT);
}

static const char *last_job(const bios_t *b) {
	const bios_board_t *board = bios_board(b);
	return board && board->print_job ? board->print_job() : NULL;
}

static bool shown(const bios_t *b, const bios_widget_t *w, const bios_field_t *f) {
	(void)w;
	if (f->kind == BIOS_FIELD_INFO) {
		return f->id == INFO_SEES ? line_uses(b) != NULL : prints(b) && last_job(b);
	}
	switch (f->offset) {
	case AT(modem):
		return mode_of(bios_serial.mode)->modem;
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
			snprintf(in_use, n, "%u", SETTINGS_MODEM_BAUD);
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
	if (id == INFO_JOB) {
		const char *job = last_job(b);
		snprintf(text, n, "%s", job ? job : "");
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
	for (unsigned i = 0; i < BIOS_CHOICES_MAX; ++i) {
		uses.labels[i] = l && i < l->n ? l->uses[i].name : "";
	}
	// A use the mode does not give (a shorter list than the one saved): the
	// first it gives, as set-up opened, not a change to ask about.
	use_given(b);
	opened.use = bios_serial.use;
}

// A new mode: a use it gives. Nothing else is applied at once: the line is
// set up at the start (BIOS_RESTARTS).
static void apply(bios_t *b, const bios_widget_t *w) {
	(void)w;
	use_given(b);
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
};
