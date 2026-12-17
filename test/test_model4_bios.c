// The TRS-80's set-up config (apps/trs80/model4_bios.c, bd o62.8.4): the
// line's two uses kept in its TRS80_M4 section, and carried over from the old
// records on a board whose store has not got them yet: an empty store (the
// line from the terminal's record, a printer putting the modem's mode on
// it), one saved before the Line widget, and one another firmware saved
// (the line's, without the TRS-80's section). The harness cannot reach these:
// it has no old records.
#include "test.h"

#include <stdint.h>
#include <string.h>

#include "bios.h"
#include "bios_store.h"
#include "bios_widgets.h"
#include "dvt_macros.h"
#include "machine_tag.h"
#include "model4.h"
#include "settings.h"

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

static void erase(void) {
	memset(flash, 0xff, sizeof flash);
}

// Another firmware's set-up: the platform's widgets and the Line, under
// another machine's tag (the terminal's, whose save leaves out the TRS-80's
// section).
static const bios_widget_t *const other_widgets[] = {BIOS_PLATFORM_WIDGETS, &bios_line_widget};
static const bios_config_t other = {
	.title = "another firmware",
	.widgets = other_widgets,
	.n = COUNT(other_widgets),
	.save = bios_store_bound_save,
	.machine = MACHINE_TAG_Z80_CPM,
};

// The same platform without the Line: a store saved before it.
static const bios_widget_t *const before_line_widgets[] = {BIOS_PLATFORM_WIDGETS};
static const bios_config_t before_line = {
	.title = "a firmware before the Line",
	.widgets = before_line_widgets,
	.n = COUNT(before_line_widgets),
	.save = bios_store_bound_save,
	.machine = MACHINE_TAG_TRS80_M4,
};

// The terminal's old record: a printer target and the given port.
static settings_t old_record(uint8_t port) {
	settings_t s;
	settings_defaults(&s);
	s.port = port;
	s.baud = 5;
	settings_set_target(&s, "printer:631/ipp/print");
	return s;
}

// Its config's tables are right, and the use is kept under its key.
static void test_use_saved(void) {
	erase();
	CHECK(!bios_store_bind(&model4_bios, &slots));
	CHECK(bios_store_bound_fault() == NULL);
	CHECK(bios_serial.use == MODEL4_SERIAL_RS232);
	bios_serial.mode = SETTINGS_LINE_MODEM;
	bios_serial.use = MODEL4_SERIAL_PRINTER;
	model4_bios_values.speed = 4;
	CHECK(bios_store_bound_save(NULL));
	bios_serial.use = MODEL4_SERIAL_RS232;
	bios_serial.mode = SETTINGS_LINE_SERIAL;
	CHECK(bios_store_bind(&model4_bios, &slots));
	CHECK(bios_serial.use == MODEL4_SERIAL_PRINTER);
	CHECK(bios_serial.mode == SETTINGS_LINE_MODEM);
	CHECK(model4_bios_values.speed == 4);
	CHECK(model4_printing());
	CHECK(!model4_bios_use_missing(true));
	// The printer only where the line's mode prints.
	bios_serial.mode = SETTINGS_LINE_SERIAL;
	CHECK(!model4_printing());
}

// An empty store: the line from the terminal's old record, the use from the
// TRS-80's; a printer on a serial port had a bare Zimodem there.
static void test_empty_store(void) {
	erase();
	CHECK(!bios_store_bind(&model4_bios, &slots));
	const settings_t s = old_record(SETTINGS_PORT_SERIAL);
	bios_store_from_settings(&s, BIOS_MOVED_PLATFORM | BIOS_MOVED_LINE);
	CHECK(bios_serial.mode == SETTINGS_LINE_SERIAL);
	model4_bios_line_from_record(MODEL4_SERIAL_PRINTER);
	CHECK(bios_serial.use == MODEL4_SERIAL_PRINTER);
	CHECK(bios_serial.mode == SETTINGS_LINE_MODEM);
	CHECK(bios_serial.modem == SETTINGS_LINE_MODEM_BARE);
	CHECK(bios_serial.baud == 5);
	CHECK(strcmp(bios_serial.printer_target, "printer:631/ipp/print") == 0);
	CHECK(model4_printing());
	settings_t back;
	settings_defaults(&back);
	bios_store_to_settings(&back, BIOS_MOVED_LINE);
	CHECK(back.port == SETTINGS_PORT_SERIAL);
	CHECK(strcmp(back.printer_target, "printer:631/ipp/print") == 0);

	// The RS-232 port: the line as it was.
	CHECK(!bios_store_bind(&model4_bios, &slots));
	bios_store_from_settings(&s, BIOS_MOVED_LINE);
	model4_bios_line_from_record(MODEL4_SERIAL_RS232);
	CHECK(bios_serial.use == MODEL4_SERIAL_RS232);
	CHECK(bios_serial.mode == SETTINGS_LINE_SERIAL);
	CHECK(!model4_printing());

	// The managed modem's port: its mode already; nothing saved, or a
	// value no build wrote, leaves the default use.
	CHECK(!bios_store_bind(&model4_bios, &slots));
	const settings_t wifi = old_record(SETTINGS_PORT_WIFI);
	bios_store_from_settings(&wifi, BIOS_MOVED_LINE);
	model4_bios_line_from_record(0xff);
	CHECK(bios_serial.use == MODEL4_SERIAL_RS232);
	CHECK(bios_serial.mode == SETTINGS_LINE_MODEM);
	CHECK(bios_serial.modem == SETTINGS_LINE_MODEM_MANAGED);
	model4_bios_line_from_record(7);
	CHECK(bios_serial.use == MODEL4_SERIAL_RS232);
}

// A store the TRS-80 saved before the Line widget: system_start takes the
// line from the terminal's record (no LINE section), the use from its own.
static void test_saved_before_line(void) {
	erase();
	CHECK(!bios_store_bind(&before_line, &slots));
	CHECK(bios_store_bound_save(NULL));
	CHECK(bios_store_bind(&model4_bios, &slots));
	CHECK(bios_store_bound_found(SETTINGS_SECTION_MACHINE(MACHINE_TAG_TRS80_M4)));
	CHECK(!bios_store_bound_found(SETTINGS_SECTION_LINE));
	CHECK(!model4_bios_use_missing(true)); // system_start's bios_line_from_record has it
	const settings_t s = old_record(SETTINGS_PORT_SERIAL);
	bios_store_from_settings(&s, BIOS_MOVED_LINE);
	model4_bios_line_from_record(MODEL4_SERIAL_PRINTER);
	CHECK(bios_serial.use == MODEL4_SERIAL_PRINTER);
	CHECK(bios_serial.mode == SETTINGS_LINE_MODEM);
}

// Another firmware's save: the line is its, kept; the use from the TRS-80's
// old record, where its mode gives it.
static void test_other_firmware(void) {
	erase();
	CHECK(!bios_store_bind(&other, &slots));
	bios_serial.mode = SETTINGS_LINE_MODEM;
	bios_serial.baud = 3;
	CHECK(bios_store_bound_save(NULL));
	CHECK(bios_store_bind(&model4_bios, &slots));
	CHECK(model4_bios_use_missing(true));
	CHECK(!model4_bios_use_missing(false));
	CHECK(bios_serial.use == MODEL4_SERIAL_RS232);
	model4_bios_use_from_record(MODEL4_SERIAL_PRINTER);
	CHECK(bios_serial.use == MODEL4_SERIAL_PRINTER);
	CHECK(bios_serial.mode == SETTINGS_LINE_MODEM);
	CHECK(bios_serial.baud == 3);
	CHECK(model4_printing());
	// Saved by the TRS-80 now: its own from then on.
	CHECK(bios_store_bound_save(NULL));
	CHECK(bios_store_bind(&model4_bios, &slots));
	CHECK(!model4_bios_use_missing(true));
	CHECK(bios_serial.use == MODEL4_SERIAL_PRINTER);

	// On a serial port the use is kept, the line too: the printer waits for
	// the modem's mode.
	erase();
	CHECK(!bios_store_bind(&other, &slots));
	bios_serial.mode = SETTINGS_LINE_SERIAL;
	CHECK(bios_store_bound_save(NULL));
	CHECK(bios_store_bind(&model4_bios, &slots));
	model4_bios_use_from_record(MODEL4_SERIAL_PRINTER);
	CHECK(bios_serial.mode == SETTINGS_LINE_SERIAL);
	CHECK(!model4_printing());
}

int main(void) {
	RUN(test_use_saved);
	RUN(test_empty_store);
	RUN(test_saved_before_line);
	RUN(test_other_firmware);
	return tests_done();
}
