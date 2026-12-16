// The platform's widgets in the set-up frame (src/bios-ui/w_*.c, bd o62.2):
// Clock, Sound, Diagnostics and Hardware over a made-up board, each also on a
// board without the part (the Sock has no RTC chip and no DAC).
#include "test.h"

#include <stddef.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "bios.h"
#include "bios_widgets.h"
#include "datetime.h"
#include "screen.h"
#include "settings.h"
#include "bios_test.h"

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

// ---- a made-up board

static const firmware_id_t test_firmware = {.name = "testfw", .version = "v1", .board = "testboard"};

static struct {
	uint32_t secs, sets;
	const char *chip;
	uint8_t clock, seconds, date;
	unsigned formats;
} hw;

static uint32_t hw_time(void) {
	return hw.secs;
}

static void hw_set_time(uint32_t secs) {
	hw.secs = secs;
	++hw.sets;
}

static const char *hw_chip(void) {
	return hw.chip;
}

static void hw_clock_format(uint8_t clock, uint8_t seconds, uint8_t date) {
	hw.clock = clock;
	hw.seconds = seconds;
	hw.date = date;
	++hw.formats;
}

// The frankless: everything.
static const bios_board_t full_board = {
	.firmware = &test_firmware,
	.time = hw_time, .set_time = hw_set_time, .clock_chip = hw_chip, .clock_format = hw_clock_format,
};
// A board that keeps no time.
static const bios_board_t bare_board = {.firmware = &test_firmware};

static const bios_widget_t *const widgets[] = {
	&bios_main_widget, &bios_time_widget, &bios_clock_widget,
};

static unsigned saves;

static bool save(bios_t *bb) {
	(void)bb;
	++saves;
	return true;
}

static const bios_config_t config = {
	.title = "widget set-up",
	.widgets = widgets,
	.n = COUNT(widgets),
	.save = save,
};

// 2026-01-01 12:00:00
#define NOON (DATETIME_DEFAULT_DAYS * DATETIME_DAY + 12 * 3600)

static void open_on(const bios_board_t *board, const char *chip) {
	screen_init(&screen, 80, 7, 0);
	hw = (typeof(hw)){.secs = NOON, .chip = chip};
	bios_clock_defaults(&bios_clock);
	saves = 0;
	now = 1000;
	bios_open(&b, &config, &(bios_host_t){.screen = &screen, .fg = 7, .bg = 0, .dim = 8, .bar_fg = 15,
		.bar_bg = 4, .board = board});
}

static void to_tab(bios_tab_t tab) {
	for (unsigned i = 0; i < BIOS_TABS && bios_tab(&b) != tab; ++i) {
		keys(TAB);
	}
	CHECK_EQ(bios_tab(&b), tab);
}

// ---- Clock

static void test_clock_rows(void) {
	open_on(&full_board, "DS3231");
	CHECK(shows("Date and time"));
	CHECK(shows("2026-01-01"));
	CHECK(shows("12:00:00"));
	to_tab(BIOS_TAB_CLOCK);
	CHECK(shows(" Clock & Sound "));
	CHECK(shows("[2026-01-01]"));
	CHECK(shows("[12:00:00]"));
	CHECK(shows("DS3231"));
	CHECK(shows("[24 h]"));
	CHECK(shows("Status line shows"));
	CHECK(shows("12:00"));
	CHECK(selected("Date"));
	select_row("Status line clock");
	keys(RIGHT); // 12 h: shown at once
	CHECK_EQ(bios_clock.clock, SETTINGS_CLOCK_12H);
	CHECK_EQ(hw.clock, SETTINGS_CLOCK_12H);
	CHECK(shows("12:00 PM"));
	keys(DOWN " "); // Seconds
	CHECK_EQ(hw.seconds, 1);
	CHECK(shows("12:00:00 PM"));
	keys(DOWN RIGHT RIGHT); // Thu 22 Oct
	CHECK_EQ(hw.date, SETTINGS_DATE_SHORT);
	CHECK(shows("1 Jan 12:00:00 PM"));
	CHECK_EQ(keys(F10), BIOS_EVENT_CLOSE);
	CHECK_EQ(saves, 1u);
	CHECK_EQ(bios_clock.date, SETTINGS_DATE_SHORT);
}

// Off: its seconds and date cannot be changed, and Esc puts the clock back.
static void test_clock_off(void) {
	open_on(&full_board, "DS3231");
	to_tab(BIOS_TAB_CLOCK);
	select_row("Status line clock");
	keys(LEFT);
	CHECK_EQ(bios_clock.clock, SETTINGS_CLOCK_OFF);
	CHECK(shows("no clock shown"));
	CHECK(shows("no clock"));
	keys(DOWN); // the others are fixed: round to Date
	CHECK(!selected("Seconds"));
	keys(UP);
	CHECK(selected("Status line clock"));
	escape();
	CHECK(shows("Save the changes?"));
	CHECK_EQ(keys("n"), BIOS_EVENT_CLOSE);
	CHECK_EQ(bios_clock.clock, SETTINGS_CLOCK_24H);
	CHECK_EQ(hw.clock, SETTINGS_CLOCK_24H);
}

// The time set at once, not a change to save.
static void test_clock_set(void) {
	open_on(&full_board, "DS3231");
	to_tab(BIOS_TAB_CLOCK);
	keys("\r");
	CHECK(shows("Type the date"));
	keys("202703");
	keys("\r");
	CHECK_EQ(hw.sets, 1u);
	datetime_t t;
	datetime_from_secs(hw.secs, &t);
	CHECK_EQ(t.year, 2027);
	CHECK_EQ(t.month, 3);
	CHECK_EQ(t.mday, 1);
	CHECK_EQ(t.hour, 12);
	CHECK(shows("The clock is set"));
	CHECK(shows("[2027-03-01]"));
	CHECK(!bios_changed(&b));
	keys(DOWN "\r");
	CHECK(shows("Type the time"));
	keys("0930");
	keys("\x7f\x7f" "45" "\r"); // back over 30, then 45
	datetime_from_secs(hw.secs, &t);
	CHECK_EQ(t.hour, 9);
	CHECK_EQ(t.min, 45);
	CHECK_EQ(t.sec, 0);
	CHECK_EQ(escape(), BIOS_EVENT_CLOSE); // nothing to ask
}

static void test_clock_bad(void) {
	open_on(&full_board, NULL);
	to_tab(BIOS_TAB_CLOCK);
	CHECK(shows("no RTC: lost at power-off"));
	keys("\r" "20260230" "\r");
	CHECK(shows("That is not a date and time"));
	CHECK_EQ(hw.sets, 0u);
	escape();
	CHECK(shows("The clock is as it was."));
	CHECK_EQ(hw.secs, (uint32_t)NOON);
	CHECK_EQ(bios_tab(&b), BIOS_TAB_CLOCK); // that Esc was the edit's
}

// A new second is drawn while the clock is in sight.
static void test_clock_ticks(void) {
	open_on(&full_board, "DS3231");
	bios_poll(&b);
	hw.secs += 5;
	bios_poll(&b);
	CHECK(shows("12:00:05"));
	to_tab(BIOS_TAB_CLOCK);
	hw.secs += 5;
	bios_poll(&b);
	CHECK(shows("[12:00:10]"));
}

// A board without a clock (none at all, not even the CPU's): no widget.
static void test_clock_absent(void) {
	open_on(&bare_board, NULL);
	CHECK(!shows("Date and time"));
	CHECK(!bios_tab_shown(&b, BIOS_TAB_CLOCK));
	CHECK(!shows("Clock & Sound"));
}

int main(void) {
	RUN(test_clock_rows);
	RUN(test_clock_off);
	RUN(test_clock_set);
	RUN(test_clock_bad);
	RUN(test_clock_ticks);
	RUN(test_clock_absent);
	return tests_done();
}
