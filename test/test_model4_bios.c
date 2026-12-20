// The TRS-80's set-up config (apps/trs80/model4_bios.c, bd o62.8.4): the
// line's two uses kept in its TRS80_M4 section; a store another firmware
// saved (the line's, without the TRS-80's section) or one saved before the
// Line widget leaves the use, or the line, at its defaults.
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

// Its config's tables are right, and the use is kept under its key.
static void test_use_saved(void) {
	erase();
	CHECK(!bios_store_bind(&model4_bios, &slots));
	CHECK(bios_store_bound_fault() == NULL);
	CHECK(bios_serial.use == MODEL4_USE_RS232);
	bios_serial.mode = SETTINGS_LINE_MODEM;
	bios_serial.use = MODEL4_USE_PRINTER;
	model4_bios_values.speed = 4;
	CHECK(model4_bios_values.tape == 1); // heard, until set otherwise
	model4_bios_values.tape = 0;
	CHECK(bios_store_bound_save(NULL));
	bios_serial.use = MODEL4_USE_RS232;
	bios_serial.mode = SETTINGS_LINE_SERIAL;
	CHECK(bios_store_bind(&model4_bios, &slots));
	CHECK(bios_serial.use == MODEL4_USE_PRINTER);
	CHECK(bios_serial.mode == SETTINGS_LINE_MODEM);
	CHECK(model4_bios_values.speed == 4);
	CHECK(model4_bios_values.tape == 0);
	CHECK(model4_printing());
	// The printer only where the line's mode prints.
	bios_serial.mode = SETTINGS_LINE_SERIAL;
	CHECK(!model4_printing());
}

// A store saved before the Line widget: the line at its defaults.
static void test_saved_before_line(void) {
	erase();
	CHECK(!bios_store_bind(&before_line, &slots));
	bios_serial.mode = SETTINGS_LINE_MODEM; // not before_line's: not saved
	CHECK(bios_store_bound_save(NULL));
	CHECK(bios_store_bind(&model4_bios, &slots));
	CHECK(bios_serial.mode == SETTINGS_LINE_SERIAL);
	CHECK(bios_serial.use == MODEL4_USE_RS232);
	CHECK(!model4_printing());
}

// Another firmware's save: the line is its, kept; the use the TRS-80's
// default until it saves its own.
static void test_other_firmware(void) {
	erase();
	CHECK(!bios_store_bind(&other, &slots));
	bios_serial.mode = SETTINGS_LINE_MODEM;
	bios_serial.baud = 3;
	bios_serial.use = MODEL4_USE_PRINTER; // the other's use: not the TRS-80's
	CHECK(bios_store_bound_save(NULL));
	CHECK(bios_store_bind(&model4_bios, &slots));
	CHECK(bios_serial.use == MODEL4_USE_RS232);
	CHECK(bios_serial.mode == SETTINGS_LINE_MODEM);
	CHECK(bios_serial.baud == 3);
	CHECK(!model4_printing());
	// Saved by the TRS-80 now: its own from then on.
	bios_serial.use = MODEL4_USE_PRINTER;
	CHECK(bios_store_bound_save(NULL));
	CHECK(bios_store_bind(&model4_bios, &slots));
	CHECK(bios_serial.use == MODEL4_USE_PRINTER);
	CHECK(model4_printing());
}

int main(void) {
	RUN(test_use_saved);
	RUN(test_saved_before_line);
	RUN(test_other_firmware);
	return tests_done();
}
