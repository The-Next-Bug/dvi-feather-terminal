// The Line widget (src/bios-ui/w_line.c, bd o62.3.1, o62.3.3, o62.3.4): the
// line's modes and what each shows, the modem's kind fixed by the board, the
// managed modem fixing the line, RTS/CTS where the board has the pins, the
// machine's uses offered by the mode, the printer's rows by the use, a use's
// own widget; its section in the store, the use in the machine's, and the
// old settings both ways.
#include "test.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "bios.h"
#include "bios_store.h"
#include "bios_widgets.h"
#include "dvt_macros.h"
#include "machine_tag.h"
#include "screen.h"
#include "settings.h"
#include "bios_test.h"

// ---- made-up boards

static const char *job; // the printer's last job (NULL: none yet)

static bool yes(void) {
	return true;
}

static const char *last_job(void) {
	return job;
}

// The frankless: the managed modem, RTS/CTS, a printer that took a job.
static const bios_board_t full_board = {.managed_modem = yes, .rtscts = yes, .print_job = last_job};
// The Sock: RTS/CTS, no managed modem.
static const bios_board_t sock_board = {.rtscts = yes};
// The Adalogger Feathers: neither.
static const bios_board_t bare_board = {0};

// ---- a machine's uses: bytes, dialing out (with rows of its own), printing

typedef struct {
	uint8_t level;
} own_t;
static own_t own, own_opened;
static const bios_choice_t own_levels = {2, {0, 1}, {"low", "high"}};
static const bios_field_t own_fields[] = {
	{.kind = BIOS_FIELD_CHOICE, .name = "Call level", .offset = BIOS_AT(own_t, level), .choice = &own_levels},
};
static const bios_widget_t own_widget;
static bool own_present(const bios_t *bb) {
	return bios_line_own_shown(bb, &own_widget);
}
static const bios_widget_t own_widget = {.title = "The call", .tab = BIOS_TAB_LINE,
	.pane = {.fields = own_fields, .n = COUNT(own_fields)}, .work = &own, .opened = &own_opened,
	.size = sizeof own, .present = own_present};

static const line_use_t uses[] = {
	{.name = "serial port", .sees = "Bytes on ports 1 and 2.", .needs = LINE_BYTES},
	{.name = "dial out", .sees = "A host called.", .needs = LINE_BYTES | LINE_DIAL, .own = &own_widget},
	{.name = "printer", .sees = "Pages printed.", .needs = LINE_PRINT},
};
#define USE_KEY 0x09
static const bios_line_uses_t line = {.uses = uses, .n = COUNT(uses), .key = USE_KEY};

static const bios_widget_t *const widgets[] = {&bios_line_widget, &own_widget};

static unsigned saves;

static bool save(bios_t *bb) {
	(void)bb;
	++saves;
	return true;
}

static const bios_config_t config = {.title = "line set-up", .widgets = widgets, .n = COUNT(widgets),
	.save = save, .machine = MACHINE_TAG_Z80_CPM, .line = &line};
// A firmware without uses (gfxtest): the line and the modem only.
static const bios_config_t plain_config = {.title = "plain set-up", .widgets = widgets, .n = 1, .save = save,
	.machine = MACHINE_TAG_GFXTEST};

static void open_with(const bios_config_t *c, const bios_board_t *board) {
	screen_init(&screen, 80, 7, 0);
	saves = 0;
	now = 1000;
	bios_open(&b, c, &(bios_host_t){.screen = &screen, .fg = 7, .bg = 0, .dim = 8, .bar_fg = 15, .bar_bg = 4,
		.board = board});
}

static void open_on(const bios_board_t *board) {
	bios_serial_defaults(&bios_serial);
	own = (own_t){0};
	job = "1234 bytes, printed";
	open_with(&config, board);
}

// ---- the rows

// A serial port: the line's rows and the use, no modem, no printer.
static void test_line_serial(void) {
	open_on(&full_board);
	CHECK_EQ(bios_tab(&b), BIOS_TAB_LINE);
	CHECK(shows("Serial line"));
	CHECK(shows("Mode                     [serial port]"));
	CHECK(shows("Baud rate                [115200]"));
	CHECK(shows("Data/parity/stop         [8N1]"));
	CHECK(shows("Flow control             [none]"));
	CHECK(shows("Use                      [serial port]"));
	CHECK(shows("Bytes on ports 1 and 2."));
	CHECK(!shows("Modem "));
	CHECK(!shows("IPP sends"));
	CHECK(!shows("Last job"));
	CHECK(!shows("The call"));
	CHECK(selected("Mode"));
	// The line's own: every rate, framing and flow
	select_row("Baud rate");
	keys(RIGHT);
	CHECK(shows("[230400]"));
	CHECK_EQ(bios_serial.baud, 9);
	keys(LEFT LEFT);
	CHECK(shows("[74880]"));
	CHECK_EQ(bios_serial.baud, 12);
	keys(DOWN RIGHT);
	CHECK_EQ(bios_serial.framing, 1);
	CHECK(shows("[8E1]"));
	keys(DOWN RIGHT);
	CHECK_EQ(bios_serial.flow, SETTINGS_FLOW_RTSCTS);
	keys(RIGHT);
	CHECK_EQ(bios_serial.flow, SETTINGS_FLOW_XONXOFF);
	CHECK_EQ(keys(F10), BIOS_EVENT_CLOSE); // nothing that restarts
	CHECK_EQ(saves, 1u);
}

// The modem's mode: the Modem row, restarting when saved; the dial use with
// its own widget, the printing use with the printer's rows.
static void test_line_modem(void) {
	open_on(&full_board);
	keys(RIGHT);
	CHECK_EQ(bios_serial.mode, SETTINGS_LINE_MODEM);
	CHECK(shows("Mode                     [WiFi modem]"));
	CHECK(shows("Modem                    [bare]"));
	CHECK(shows("restarts the board"));
	CHECK(!shows("IPP sends"));
	select_row("Use");
	keys(RIGHT);
	CHECK_EQ(bios_serial.use, 1);
	CHECK(shows("A host called."));
	CHECK(shows("The call"));
	CHECK(shows("Call level"));
	CHECK(!shows("IPP sends"));
	keys(RIGHT);
	CHECK_EQ(bios_serial.use, 2);
	CHECK(!shows("The call"));
	CHECK(shows("Pages printed."));
	CHECK(shows("IPP sends                [text (AT+PRINTA)]"));
	CHECK(shows("Job ends after           [30 s idle]"));
	CHECK(shows("Printer                  []"));
	CHECK(shows("Last job                 1234 bytes, printed"));
	keys(DOWN RIGHT);
	CHECK_EQ(bios_serial.printer_text, 0);
	keys(DOWN LEFT);
	CHECK_EQ(bios_serial.printer_idle, 10);
	keys(DOWN "pr:631/ipp");
	CHECK(strcmp(bios_serial.printer_target, "pr:631/ipp") == 0);
	keys(DOWN); // Last job is not a row to stop on: round to Mode
	CHECK(selected("Mode"));
	CHECK_EQ(keys(F10), BIOS_EVENT_RESTART);
}

// No job yet: no Last job row; nor on a board that does not say.
static void test_line_no_job(void) {
	open_on(&full_board);
	job = NULL;
	bios_serial.mode = SETTINGS_LINE_MODEM;
	bios_serial.use = 2;
	bios_draw(&b);
	CHECK(shows("IPP sends"));
	CHECK(!shows("Last job"));
	open_on(&sock_board);
	bios_serial.mode = SETTINGS_LINE_MODEM;
	bios_serial.use = 2;
	bios_draw(&b);
	CHECK(shows("Printer "));
	CHECK(!shows("Last job"));
}

// The managed modem fixes the line at 921600 8N1 RTS/CTS, saying so; the
// stored values stay for when it counts again.
static void test_line_managed(void) {
	open_on(&full_board);
	keys(RIGHT DOWN RIGHT);
	CHECK_EQ(bios_serial.modem, SETTINGS_LINE_MODEM_MANAGED);
	CHECK(shows("Modem                    [managed]"));
	CHECK(shows("Baud rate                921600 (managed modem)"));
	CHECK(shows("Data/parity/stop         8N1 (managed modem)"));
	CHECK(shows("Flow control             RTS/CTS (managed modem)"));
	keys(DOWN); // past the fixed rows
	CHECK(selected("Use"));
	CHECK_EQ(bios_serial.baud, SETTINGS_BAUD_DEFAULT);
	CHECK_EQ(bios_serial.flow, SETTINGS_FLOW_NONE);
	// Bare: the line the user's again
	keys(UP LEFT);
	CHECK(shows("Baud rate                [115200]"));
}

// A board without the managed modem: the Modem row fixed at bare, saying why,
// and a managed one stored (another board's) fixes nothing.
static void test_line_modem_fixed(void) {
	open_on(&sock_board);
	keys(RIGHT);
	CHECK(shows("Modem                    bare (no managed modem)"));
	keys(DOWN);
	CHECK(selected("Baud rate"));
	bios_serial.modem = SETTINGS_LINE_MODEM_MANAGED;
	bios_draw(&b);
	CHECK(shows("Modem                    bare (no managed modem)"));
	CHECK(shows("Baud rate                [115200]"));
}

// No RTS/CTS pins: not offered; one stored says it is not in use.
static void test_line_no_rtscts(void) {
	open_on(&bare_board);
	select_row("Flow control");
	keys(RIGHT);
	CHECK_EQ(bios_serial.flow, SETTINGS_FLOW_XONXOFF);
	keys(RIGHT);
	CHECK_EQ(bios_serial.flow, SETTINGS_FLOW_NONE);
	keys(LEFT);
	CHECK_EQ(bios_serial.flow, SETTINGS_FLOW_XONXOFF);
	bios_serial.flow = SETTINGS_FLOW_RTSCTS;
	bios_draw(&b);
	CHECK(shows("[RTS/CTS] (no pins: none)"));
	keys(RIGHT);
	CHECK_EQ(bios_serial.flow, SETTINGS_FLOW_XONXOFF);
	// The managed modem's RTS/CTS is fixed, whatever the pins (a board with
	// it has them)
	open_on(&sock_board);
	select_row("Flow control");
	keys(RIGHT);
	CHECK_EQ(bios_serial.flow, SETTINGS_FLOW_RTSCTS);
}

// The uses by mode: the serial port gives bytes only; leaving the modem's
// mode with the printing use chosen chooses one it gives.
static void test_line_uses_by_mode(void) {
	open_on(&full_board);
	select_row("Use");
	keys(RIGHT);
	CHECK_EQ(bios_serial.use, 0); // dial out and the printer need the modem
	keys(LEFT);
	CHECK_EQ(bios_serial.use, 0);
	select_row("Mode");
	keys(RIGHT);
	select_row("Use");
	keys(LEFT);
	CHECK_EQ(bios_serial.use, 2);
	select_row("Mode");
	keys(LEFT);
	CHECK_EQ(bios_serial.mode, SETTINGS_LINE_SERIAL);
	CHECK_EQ(bios_serial.use, 0);
	CHECK(shows("Use                      [serial port]"));
	CHECK(!shows("IPP sends"));
}

// A firmware whose only use needs what the mode does not give: the Use row
// fixed at none, saying why.
static const line_use_t print_only[] = {{.name = "printer", .sees = "Pages.", .needs = LINE_PRINT}};
static const bios_line_uses_t print_line = {.uses = print_only, .n = 1, .key = USE_KEY};
static const bios_config_t print_config = {.title = "print set-up", .widgets = widgets, .n = 1, .save = save,
	.machine = MACHINE_TAG_Z80_CPM, .line = &print_line};

static void test_line_use_none(void) {
	bios_serial_defaults(&bios_serial);
	open_with(&print_config, &full_board);
	CHECK(shows("Use                      none (the mode gives none)"));
	CHECK(shows("The machine sees nothing on the line"));
	keys(RIGHT);
	CHECK(shows("Use                      [printer]"));
	CHECK(shows("Pages."));
	CHECK(shows("IPP sends"));
}

// Without uses: the line and the modem only.
static void test_line_no_uses(void) {
	bios_serial_defaults(&bios_serial);
	open_with(&plain_config, &full_board);
	CHECK(shows("Flow control"));
	CHECK(!shows("Use "));
	CHECK(!shows("sees"));
	keys(RIGHT);
	CHECK(shows("Modem"));
	CHECK(!shows("IPP sends"));
}

// A saved use the mode does not give (a list that changed): the first it
// gives at opening, not a change to ask about.
static void test_line_use_opened(void) {
	bios_serial_defaults(&bios_serial);
	bios_serial.use = 2;
	open_with(&config, &full_board);
	CHECK_EQ(bios_serial.use, 0);
	CHECK(!bios_changed(&b));
	bios_serial.use = 7; // past the list
	open_with(&config, &full_board);
	CHECK_EQ(bios_serial.use, 0);
	CHECK(!bios_changed(&b));
}

// F9's defaults, and Esc putting everything back.
static void test_line_defaults_put_back(void) {
	open_on(&full_board);
	keys(RIGHT DOWN RIGHT);
	select_row("Use");
	keys(LEFT);
	CHECK_EQ(bios_serial.use, 2);
	keys(F9);
	bios_serial_t d;
	bios_serial_defaults(&d);
	CHECK(memcmp(&bios_serial, &d, sizeof d) == 0);
	select_row("Mode");
	keys(RIGHT);
	select_row("Use");
	keys(LEFT);
	CHECK_EQ(bios_serial.use, 2);
	escape();
	CHECK(shows("Save the changes?"));
	CHECK_EQ(keys("n"), BIOS_EVENT_CLOSE);
	CHECK(memcmp(&bios_serial, &d, sizeof d) == 0);
}

// ---- the store

static uint8_t flash[SETTINGS_STORE_SLOTS][SETTINGS_RECORD_MAX];

static const uint8_t *slot_read(void *ctx, unsigned slot) {
	(void)ctx;
	return flash[slot];
}

static bool slot_write(void *ctx, unsigned slot, const uint8_t *rec) {
	(void)ctx;
	memcpy(flash[slot], rec, SETTINGS_RECORD_MAX);
	return true;
}

static const settings_slots_t slots = {.read = slot_read, .write = slot_write};

// The LINE section's rows by their keys; the use in the machine's section
// under the machine's key; read back.
static void test_line_store(void) {
	static bios_store_t s;
	CHECK(bios_store_init(&s, &config) == NULL);
	CHECK_EQ(s.schema.n, 2);
	CHECK_EQ(s.sections[0].tag, SETTINGS_SECTION_LINE);
	CHECK_EQ(s.sections[0].n, 8);
	static const uint16_t keys_wanted[] = {BIOS_LINE_MODE, BIOS_LINE_MODEM, BIOS_LINE_BAUD, BIOS_LINE_FRAMING,
		BIOS_LINE_FLOW, BIOS_LINE_IPP_SENDS, BIOS_LINE_JOB_IDLE, BIOS_LINE_TARGET};
	for (unsigned i = 0; i < COUNT(keys_wanted) && i < s.sections[0].n; ++i) {
		CHECK_EQ(s.sections[0].fields[i].key, keys_wanted[i]);
	}
	CHECK_EQ(s.sections[1].tag, SETTINGS_SECTION_MACHINE(MACHINE_TAG_Z80_CPM));
	CHECK_EQ(s.sections[1].n, 1);
	CHECK_EQ(s.sections[1].fields[0].key, USE_KEY);
	CHECK(s.sections[1].fields[0].data == &bios_serial);
	CHECK_EQ(s.sections[1].fields[0].offset, offsetof(bios_serial_t, use));

	memset(flash, 0xff, sizeof flash);
	CHECK(!bios_store_load(&s, &slots));
	bios_serial = (bios_serial_t){.mode = SETTINGS_LINE_MODEM, .baud = 12, .framing = 7,
		.flow = SETTINGS_FLOW_XONXOFF, .modem = SETTINGS_LINE_MODEM_MANAGED, .printer_text = 0,
		.printer_idle = 120, .printer_target = "host:631/x", .use = 2};
	const bios_serial_t saved = bios_serial;
	CHECK(bios_store_save(&s, &slots));
	bios_serial_defaults(&bios_serial);
	CHECK(bios_store_load(&s, &slots));
	CHECK(memcmp(&bios_serial, &saved, sizeof saved) == 0);

	// Without uses, or a machine, the use is not stored; with a key of its
	// own it is refused.
	CHECK(bios_store_init(&s, &plain_config) == NULL);
	CHECK_EQ(s.schema.n, 2);
	CHECK_EQ(s.sections[1].n, 0);
	static const bios_config_t no_machine = {.title = "x", .widgets = widgets, .n = 1, .line = &line};
	CHECK(bios_store_init(&s, &no_machine) == NULL);
	CHECK_EQ(s.schema.n, 1);
	static const bios_field_t keyed[] = {
		{.kind = BIOS_FIELD_CHOICE, .name = "Use", .offset = 0, .flags = BIOS_MACHINE, .key = 0x02,
			.choice = &own_levels},
	};
	static const bios_widget_t keyed_widget = {.title = "k", .tab = BIOS_TAB_LINE,
		.pane = {.fields = keyed, .n = 1}, .section = SETTINGS_SECTION_LINE, .work = &own, .size = sizeof own};
	static const bios_widget_t *const keyed_list[] = {&keyed_widget};
	static const bios_config_t keyed_config = {.title = "k", .widgets = keyed_list, .n = 1,
		.machine = MACHINE_TAG_Z80_CPM, .line = &line};
	CHECK(bios_store_init(&s, &keyed_config) != NULL);
}

// ---- the old settings

static void test_line_to_settings(void) {
	settings_t s;
	settings_defaults(&s);
	bios_serial = (bios_serial_t){.mode = SETTINGS_LINE_MODEM, .baud = 10, .framing = 3,
		.flow = SETTINGS_FLOW_RTSCTS, .modem = SETTINGS_LINE_MODEM_MANAGED, .printer_text = 0,
		.printer_idle = 5, .printer_target = "pr:631/ipp"};
	bios_store_to_settings(&s, BIOS_MOVED_LINE);
	CHECK_EQ(s.line_mode, SETTINGS_LINE_MODEM);
	CHECK_EQ(s.line_modem, SETTINGS_LINE_MODEM_MANAGED);
	CHECK_EQ(s.port, SETTINGS_PORT_WIFI);
	CHECK_EQ(s.baud, 10);
	CHECK_EQ(s.framing, 3);
	CHECK_EQ(s.flow, SETTINGS_FLOW_RTSCTS);
	CHECK_EQ(s.printer_text, 0);
	CHECK_EQ(s.printer_idle, 5);
	CHECK(strcmp(s.printer_target, "pr:631/ipp") == 0);
	// The port is the WiFi modem exactly when the mode's modem is managed
	bios_serial.modem = SETTINGS_LINE_MODEM_BARE;
	bios_store_to_settings(&s, BIOS_MOVED_LINE);
	CHECK_EQ(s.port, SETTINGS_PORT_SERIAL);
	bios_serial.modem = SETTINGS_LINE_MODEM_MANAGED;
	bios_serial.mode = SETTINGS_LINE_SERIAL;
	bios_store_to_settings(&s, BIOS_MOVED_LINE);
	CHECK_EQ(s.port, SETTINGS_PORT_SERIAL);
	CHECK_EQ(s.line_mode, SETTINGS_LINE_SERIAL);
	// Not moved (the terminal and the TRS-80 for now): the line as it was
	settings_defaults(&s);
	bios_store_to_settings(&s, BIOS_MOVED_PLATFORM);
	CHECK_EQ(s.line_mode, SETTINGS_LINE_SERIAL);
	CHECK_EQ(s.port, SETTINGS_PORT_SERIAL);
	CHECK_EQ(s.baud, SETTINGS_BAUD_DEFAULT);
	CHECK_EQ(s.flow, SETTINGS_FLOW_NONE);
	CHECK_EQ(s.printer_target[0], '\0');
}

static void test_line_from_settings(void) {
	settings_t s;
	settings_defaults(&s);
	s.baud = 11;
	s.framing = 6;
	s.flow = SETTINGS_FLOW_XONXOFF;
	s.printer_text = 0;
	s.printer_idle = 60;
	settings_set_target(&s, "a:1/b");
	bios_serial_defaults(&bios_serial);
	bios_store_from_settings(&s, BIOS_MOVED_LINE);
	CHECK_EQ(bios_serial.mode, SETTINGS_LINE_SERIAL); // nothing on the modem
	CHECK_EQ(bios_serial.modem, SETTINGS_LINE_MODEM_BARE);
	CHECK_EQ(bios_serial.baud, 11);
	CHECK_EQ(bios_serial.framing, 6);
	CHECK_EQ(bios_serial.flow, SETTINGS_FLOW_XONXOFF);
	CHECK_EQ(bios_serial.printer_text, 0);
	CHECK_EQ(bios_serial.printer_idle, 60);
	CHECK(strcmp(bios_serial.printer_target, "a:1/b") == 0);
	// The CP/M printer on: a bare Zimodem
	s.printer = SETTINGS_PRINTER_IPP;
	bios_store_from_settings(&s, BIOS_MOVED_LINE);
	CHECK_EQ(bios_serial.mode, SETTINGS_LINE_MODEM);
	CHECK_EQ(bios_serial.modem, SETTINGS_LINE_MODEM_BARE);
	// A host dialed: the same
	s.printer = SETTINGS_PRINTER_OFF;
	settings_set_telnet_host(&s, "bbs.example:23");
	bios_store_from_settings(&s, BIOS_MOVED_LINE);
	CHECK_EQ(bios_serial.mode, SETTINGS_LINE_MODEM);
	CHECK_EQ(bios_serial.modem, SETTINGS_LINE_MODEM_BARE);
	// The port the WiFi modem: the managed one
	settings_set_telnet_host(&s, "");
	s.port = SETTINGS_PORT_WIFI;
	bios_store_from_settings(&s, BIOS_MOVED_LINE);
	CHECK_EQ(bios_serial.mode, SETTINGS_LINE_MODEM);
	CHECK_EQ(bios_serial.modem, SETTINGS_LINE_MODEM_MANAGED);
	// And back: the same port
	settings_t back;
	settings_defaults(&back);
	bios_store_to_settings(&back, BIOS_MOVED_LINE);
	CHECK_EQ(back.port, SETTINGS_PORT_WIFI);
	// Not moved: kept
	bios_serial_defaults(&bios_serial);
	bios_store_from_settings(&s, BIOS_MOVED_PLATFORM);
	CHECK_EQ(bios_serial.mode, SETTINGS_LINE_SERIAL);
	CHECK_EQ(bios_serial.baud, SETTINGS_BAUD_DEFAULT);
}

int main(void) {
	RUN(test_line_serial);
	RUN(test_line_modem);
	RUN(test_line_no_job);
	RUN(test_line_managed);
	RUN(test_line_modem_fixed);
	RUN(test_line_no_rtscts);
	RUN(test_line_uses_by_mode);
	RUN(test_line_use_none);
	RUN(test_line_no_uses);
	RUN(test_line_use_opened);
	RUN(test_line_defaults_put_back);
	RUN(test_line_store);
	RUN(test_line_to_settings);
	RUN(test_line_from_settings);
	return tests_done();
}
