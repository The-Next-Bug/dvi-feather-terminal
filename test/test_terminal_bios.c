// The terminal's set-up config (apps/terminal/terminal_bios.c, bd o62.5.3):
// the line's uses in each mode, CP/M mode's printer as TTY2's use, the old
// record's line carried over, and the call window: opened with the Line
// tab's defaults, dialing what is typed in it, never changing them.
#include "test.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "bios.h"
#include "bios_store.h"
#include "bios_widgets.h"
#include "palette.h"
#include "screen.h"
#include "settings.h"
#include "terminal_bios.h"
#include "bios_test.h"

// ---- the store in RAM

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

// ---- the calls: what was dialed

static terminal_call_t dialed;
static unsigned dials, hang_ups;
static bool up;

static const char *call_type(void) {
	return "VT100";
}

static const char *call_now(void) {
	return up ? dialed.host : NULL;
}

static const char *dial(const terminal_call_t *c) {
	if (strchr(c->host, '!')) {
		return "Not that host";
	}
	dialed = *c;
	++dials;
	up = true;
	return NULL;
}

static const char *hang_up(void) {
	++hang_ups;
	up = false;
	return "Hanging up";
}

static const terminal_calls_t calls = {call_type, call_now, dial, hang_up};

static settings_t settings;

static void start(bool cpm) {
	settings_defaults(&settings);
	terminal_bios_init(&(terminal_bios_board_t){.settings = &settings, .cpm = cpm, .calls = &calls});
}

static const bios_host_t host = {.screen = &screen, .fg = PALETTE_TEXT, .bg = PALETTE_BACKGROUND,
	.dim = PALETTE_DIM, .bar_fg = 1, .bar_bg = 4};

static void defaults(void) {
	for (unsigned i = 0; i < terminal_bios.n; ++i) {
		const bios_widget_t *w = terminal_bios.widgets[i];
		if (w->defaults && w->work) {
			w->defaults(w->work);
		}
	}
}

static void to_line_tab(void) {
	for (unsigned i = 0; i < BIOS_TABS && bios_tab(&b) != BIOS_TAB_LINE; ++i) {
		keys(TAB);
	}
	CHECK_EQ(bios_tab(&b), BIOS_TAB_LINE);
}

// CP/M mode's printer is TTY2's use where the mode prints; terminal mode
// has no printer. The settings' printer follows.
static void test_printer_use(void) {
	defaults();
	start(true);
	screen_init(&screen, 80, PALETTE_TEXT, PALETTE_BACKGROUND);
	terminal_bios_values.mode = SETTINGS_MODE_CPM; // the Machine tab's Mode
	bios_serial.use = TERMINAL_USE_PRINTER;
	bios_store_to_settings(&settings, BIOS_MOVED_LINE);
	terminal_bios_to_settings(&settings);
	CHECK_EQ(settings.printer, SETTINGS_PRINTER_OFF); // the serial port does not print
	bios_serial.mode = SETTINGS_LINE_MODEM;
	bios_store_to_settings(&settings, BIOS_MOVED_LINE);
	terminal_bios_to_settings(&settings);
	CHECK_EQ(settings.printer, SETTINGS_PRINTER_IPP);
	terminal_bios_values.mode = SETTINGS_MODE_TERMINAL;
	terminal_bios_to_settings(&settings);
	CHECK_EQ(settings.printer, SETTINGS_PRINTER_OFF);

	// The Line tab in CP/M mode: both uses, the printer's rows with it.
	terminal_bios_values.mode = SETTINGS_MODE_CPM;
	bios_open(&b, &terminal_bios, &host);
	to_line_tab();
	CHECK(shows("[TTY2 printer]"));
	CHECK(!shows("The terminal's host"));
	CHECK(!bios_changed(&b));
	select_row("Use");
	keys(RIGHT);
	CHECK(shows("[TTY2 serial port]"));
	CHECK(bios_changed(&b));
	escape();
	keys("n");

	// On the serial port it is not offered: TTY2's port as set-up opens,
	// not a change.
	bios_serial.mode = SETTINGS_LINE_SERIAL;
	bios_serial.use = TERMINAL_USE_PRINTER;
	bios_open(&b, &terminal_bios, &host);
	to_line_tab();
	CHECK(shows("[TTY2 serial port]"));
	CHECK(!bios_changed(&b));
	escape();
}

// Terminal mode: one use, the host's rows under it; a save there keeps CP/M
// mode's use as it was.
static void test_terminal_uses(void) {
	defaults();
	memset(flash, 0xff, sizeof flash);
	CHECK(!bios_store_bind(&terminal_bios, &slots));
	bios_serial.mode = SETTINGS_LINE_MODEM;
	bios_serial.use = TERMINAL_USE_PRINTER; // as CP/M mode saved it
	start(false);
	screen_init(&screen, 80, PALETTE_TEXT, PALETTE_BACKGROUND);
	bios_open(&b, &terminal_bios, &host);
	to_line_tab();
	CHECK(shows("[the terminal's host]"));
	CHECK(shows("The terminal's host") && shows("Host to call") && shows("Telnet"));
	CHECK(!shows("TTY2"));
	CHECK(!bios_changed(&b));
	CHECK_EQ(bios_serial.use, 0);
	select_row("Host to call");
	keys("bbs");
	CHECK_EQ(keys(F10), BIOS_EVENT_CLOSE);
	CHECK_EQ(bios_serial.use, 0);
	// Read back: CP/M mode's use, and the host.
	defaults();
	CHECK(bios_store_bind(&terminal_bios, &slots));
	CHECK_EQ(bios_serial.use, TERMINAL_USE_PRINTER);
	CHECK(!strcmp(terminal_bios_host.host, "bbs"));
	// On the serial port the host's rows are the telnet ones only.
	bios_serial.mode = SETTINGS_LINE_SERIAL;
	bios_open(&b, &terminal_bios, &host);
	to_line_tab();
	CHECK(shows("Telnet") && !shows("Host to call") && !shows("Protocol"));
	escape();
}

// The old record's line and host come over to the store's widgets.
static void test_from_record(void) {
	defaults();
	settings_defaults(&settings);
	settings.mode = SETTINGS_MODE_CPM;
	settings.port = SETTINGS_PORT_WIFI;
	settings.printer = SETTINGS_PRINTER_IPP;
	settings.telnet = SETTINGS_TELNET_ON;
	settings.call_proto = SETTINGS_PROTO_SSH;
	settings_set_telnet_host(&settings, "old.example:2323");
	settings_set_telnet_type(&settings, "ANSI");
	settings_set_ssh_user(&settings, "me");
	bios_store_from_settings(&settings, BIOS_MOVED_PLATFORM | BIOS_MOVED_LINE);
	terminal_bios_from_record(&settings);
	CHECK_EQ(bios_serial.mode, SETTINGS_LINE_MODEM);
	CHECK_EQ(terminal_bios_values.mode, SETTINGS_MODE_CPM);
	CHECK_EQ(bios_serial.use, TERMINAL_USE_PRINTER);
	CHECK_EQ(terminal_bios_host.telnet, SETTINGS_TELNET_ON);
	CHECK_EQ(terminal_bios_host.proto, SETTINGS_PROTO_SSH);
	CHECK(!strcmp(terminal_bios_host.host, "old.example:2323"));
	CHECK(!strcmp(terminal_bios_host.type, "ANSI"));
	CHECK(!strcmp(terminal_bios_host.user, "me"));
	// And back into the settings as the board starts.
	settings_t s;
	settings_defaults(&s);
	bios_store_to_settings(&s, BIOS_MOVED_PLATFORM | BIOS_MOVED_LINE);
	terminal_bios_to_settings(&s);
	CHECK_EQ(s.printer, SETTINGS_PRINTER_IPP);
	CHECK(!strcmp(s.telnet_host, "old.example:2323"));
	CHECK_EQ(s.telnet, SETTINGS_TELNET_ON);
}

// The call window: the defaults, edited for the call only.
static void test_call_window(void) {
	defaults();
	start(false);
	up = false;
	dials = hang_ups = 0;
	bios_serial.mode = SETTINGS_LINE_MODEM;
	snprintf(terminal_bios_host.host, sizeof terminal_bios_host.host, "bbs.example");
	terminal_bios_host.telnet = SETTINGS_TELNET_AUTO;
	screen_init(&screen, 80, PALETTE_TEXT, PALETTE_BACKGROUND);
	bios_dialog_open(&b, &terminal_call, &host);
	CHECK(shows("Call a host") && shows("[bbs.example_]") && shows("Connect"));
	CHECK(!shows("Hang up"));
	keys(":99");
	CHECK_EQ(keys("\r"), BIOS_EVENT_CLOSE);
	CHECK_EQ(dials, 1);
	CHECK(!strcmp(dialed.host, "bbs.example:99"));
	CHECK_EQ(dialed.telnet, SETTINGS_TELNET_AUTO);
	CHECK(!strcmp(terminal_bios_host.host, "bbs.example")); // the default as it was
	// With the call up: the call and Hang up only.
	bios_dialog_open(&b, &terminal_call, &host);
	CHECK(shows("bbs.example:99") && shows("Hang up"));
	CHECK(!shows("Connect") && !shows("[bbs"));
	CHECK_EQ(keys("\r"), BIOS_EVENT_CLOSE);
	CHECK_EQ(hang_ups, 1);
	// Not dialed: the reason, the window open. Empty: asked for a host.
	bios_dialog_open(&b, &terminal_call, &host);
	keys("!");
	CHECK_EQ(keys("\r"), BIOS_EVENT_NONE);
	CHECK(shows("Not that host"));
	for (unsigned i = 0; i < 12; ++i) {
		keys("\x7f");
	}
	CHECK_EQ(keys("\r"), BIOS_EVENT_NONE);
	CHECK(shows("Type the host to call first."));
	CHECK_EQ(escape(), BIOS_EVENT_CLOSE);
	CHECK_EQ(dials, 1);
	// On the serial port: why it cannot, nothing to dial.
	bios_serial.mode = SETTINGS_LINE_SERIAL;
	bios_dialog_open(&b, &terminal_call, &host);
	CHECK(shows("needs the WiFi modem"));
	CHECK(!shows("Connect") && !shows("[bbs"));
	CHECK_EQ(keys("\r"), BIOS_EVENT_NONE);
	CHECK_EQ(dials, 1);
	CHECK_EQ(escape(), BIOS_EVENT_CLOSE);
}

int main(void) {
	RUN(test_printer_use);
	RUN(test_terminal_uses);
	RUN(test_from_record);
	RUN(test_call_window);
	return tests_done();
}
