// The platform's widgets in the set-up frame (src/bios-ui/w_*.c, bd o62.2):
// Clock, Sound, Diagnostics and Hardware over a made-up board, each also on a
// board without the part (the Sock has no RTC chip and no DAC).
#include "test.h"

#include <stddef.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "ay8910.h"
#include "bios.h"
#include "bios_widgets.h"
#include "datetime.h"
#include "dvt_macros.h"
#include "screen.h"
#include "settings.h"
#include "bios_test.h"

// ---- a made-up board

static const firmware_id_t test_firmware = {.name = "testfw", .version = "v1", .board = "testboard"};

static struct {
	uint32_t secs, sets;
	const char *chip;
	uint8_t clock, seconds, date;
	unsigned formats;
	bool dac;
	uint8_t bell, level, stereo;
	bool fitted;
	unsigned rings, chimes;
	uint32_t ms;
	bool attached;        // the sound chip heard
	uint8_t regs[AY_STEREO_REG + 1];
	uint8_t debug;
	bool usb_log;
	unsigned rows; // the hardware list's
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

static bool hw_dac(void) {
	return hw.dac;
}

static void hw_levels(uint8_t bell, uint8_t chip, uint8_t stereo, bool fitted) {
	hw.bell = bell;
	hw.level = chip;
	hw.stereo = stereo;
	hw.fitted = fitted;
}

static void hw_bell(void) {
	++hw.rings;
}

// The sound chip: each chime starts with the mixer's register.
static uint32_t chip_ms(void) {
	return hw.ms;
}
static bool chip_attach(bool on) {
	const bool was = hw.attached;
	hw.attached = on;
	return was;
}
static void chip_write(uint8_t reg, uint8_t value) {
	hw.chimes += reg == AY_MIXER && value != 0;
	hw.regs[reg] = value;
}
static uint8_t chip_read(uint8_t reg) {
	return hw.regs[reg];
}
static const chip_io_t *hw_sound_chip(void) {
	static const chip_io_t io = {chip_ms, chip_attach, chip_write, chip_read};
	return &io;
}

static void hw_status(uint8_t line) {
	hw.debug = line;
}

// The debug lines but the serial one.
static bool hw_debug(uint8_t debug) {
	return debug != SETTINGS_STATUS_DEBUG_SERIAL;
}

static void hw_usb_log(bool on) {
	hw.usb_log = on;
}

// rows rows: Board, an empty one (no PSRAM), CPU with a text that takes
// more than one line, PSRAM, then Device 4 ...
static bool hw_hardware(unsigned i, char name[BIOS_HW_NAME_MAX + 1], char text[BIOS_HW_TEXT_MAX]) {
	if (i >= hw.rows) {
		return false;
	}
	switch (i) {
	case 0:
		strcpy(name, "Board");
		strcpy(text, "testboard");
		break;
	case 1:
		break; // nothing in this one
	case 2:
		strcpy(name, "CPU");
		strcpy(text, "RP2350 at 384 MHz, 1.30 V, and more on a second line");
		break;
	case 3:
		strcpy(name, "PSRAM");
		strcpy(text, "8192 KB");
		break;
	default:
		snprintf(name, BIOS_HW_NAME_MAX + 1, "Device %u", i);
		snprintf(text, BIOS_HW_TEXT_MAX, "found as number %u", i);
		break;
	}
	return true;
}

static unsigned hw_keyboards(void) {
	return 2;
}

static bool hw_stick(void) {
	return true;
}

// The frankless: everything (the Sock: hw.dac false, no chip).
static const bios_board_t full_board = {
	.firmware = &test_firmware,
	.time = hw_time, .set_time = hw_set_time, .clock_chip = hw_chip, .clock_format = hw_clock_format,
	.dac = hw_dac, .levels = hw_levels, .bell = hw_bell, .chip = hw_sound_chip,
	.status_line = hw_status, .status_debug = hw_debug, .usb_log = hw_usb_log,
	.hardware = hw_hardware, .keyboards = hw_keyboards, .stick = hw_stick,
};
// A board that keeps no time.
static const bios_board_t bare_board = {.firmware = &test_firmware};

static const bios_widget_t *const widgets[] = {
	&bios_main_widget, &bios_time_widget, &bios_summary_widget, &bios_display_widget, &bios_clock_widget,
	&bios_sound_widget, &bios_diag_widget, &bios_hardware_widget,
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

static void open_on(const bios_board_t *board, const char *chip, bool dac) {
	screen_init(&screen, 80, 7, 0);
	hw = (typeof(hw)){.secs = NOON, .chip = chip, .dac = dac, .rows = 4};
	bios_clock_defaults(&bios_clock);
	bios_sound_defaults(&bios_sound);
	bios_display_defaults(&bios_display);
	bios_diag_defaults(&bios_diag);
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
	open_on(&full_board, "DS3231", true);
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
	open_on(&full_board, "DS3231", true);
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
	open_on(&full_board, "DS3231", true);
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
	open_on(&full_board, NULL, false);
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
	open_on(&full_board, "DS3231", true);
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
	open_on(&bare_board, NULL, false);
	CHECK(!shows("Date and time"));
	CHECK(!bios_tab_shown(&b, BIOS_TAB_CLOCK));
	CHECK(!shows("Clock & Sound"));
}

// ---- Sound

static void test_sound_rows(void) {
	open_on(&full_board, "DS3231", true);
	to_tab(BIOS_TAB_CLOCK);
	CHECK(shows("Sound"));
	CHECK(shows("[3]"));
	CHECK(shows("[7]"));
	CHECK(shows("[fitted]"));
	CHECK(shows("[mono]"));
	select_row("Bell");
	keys(RIGHT); // heard at once
	CHECK_EQ(bios_sound.bell, 4);
	CHECK_EQ(hw.bell, 4);
	CHECK_EQ(hw.rings, 1u);
	CHECK_EQ(hw.chimes, 0u);
	keys(DOWN LEFT); // Sound chip
	CHECK_EQ(hw.level, 6);
	CHECK_EQ(hw.chimes, 1u);
	CHECK(hw.attached); // heard, with no machine on it
	bios_poll(&b);
	CHECK_EQ(hw.regs[AY_AMPLITUDE_A], AY_AMPLITUDE_ENVELOPE);
	hw.ms += 9 * 80; // over: given back
	bios_poll(&b);
	CHECK(!hw.attached);
	CHECK_EQ(hw.regs[AY_AMPLITUDE_A], 0);
	keys(DOWN DOWN RIGHT); // Stereo
	CHECK_EQ(hw.stereo, SETTINGS_STEREO_ABC);
	CHECK_EQ(hw.chimes, 2u);
	keys(UP UP LEFT LEFT LEFT LEFT LEFT LEFT); // the chip down to off: no chime at that
	CHECK_EQ(hw.level, 0);
	CHECK_EQ(hw.chimes, 7u); // 5 to 1, not 0
	CHECK(hw.attached); // the last one still sounding: closing ends it
	CHECK_EQ(keys(F10), BIOS_EVENT_CLOSE);
	CHECK(!hw.attached);
	CHECK_EQ(hw.regs[AY_AMPLITUDE_A], 0);
	CHECK_EQ(bios_sound.bell, 4);
	CHECK_EQ(bios_sound.chip, 0);
	CHECK_EQ(bios_sound.stereo, SETTINGS_STEREO_ABC);
}

// Not fitted: nothing sounds, and the levels say why they cannot change.
static void test_sound_not_fitted(void) {
	open_on(&full_board, "DS3231", true);
	to_tab(BIOS_TAB_CLOCK);
	select_row("Sound DAC");
	keys(" ");
	CHECK_EQ(bios_sound.dac, 0);
	CHECK(!hw.fitted);
	CHECK(shows("(the DAC is not fitted)"));
	keys(UP);
	CHECK(selected("Sound DAC") == false);
	CHECK(selected("Status line clock") || selected("Date before it") || selected("Seconds"));
	CHECK_EQ(hw.rings, 0u);
}

// Leaving without saving puts the levels back, quietly.
static void test_sound_put_back(void) {
	open_on(&full_board, "DS3231", true);
	to_tab(BIOS_TAB_CLOCK);
	select_row("Bell");
	keys(RIGHT RIGHT);
	CHECK_EQ(hw.rings, 2u);
	CHECK_EQ(hw.bell, 5);
	escape();
	CHECK_EQ(keys("n"), BIOS_EVENT_CLOSE);
	CHECK_EQ(hw.bell, 3);
	CHECK_EQ(bios_sound.bell, 3);
	CHECK_EQ(hw.rings, 2u);
}

// The Sock: no DAC, no Sound; the clock alone on its tab.
static void test_sound_absent(void) {
	open_on(&full_board, NULL, false);
	to_tab(BIOS_TAB_CLOCK);
	CHECK(shows("Status line clock"));
	CHECK(!shows("Sound DAC"));
	CHECK(!shows("Bell"));
}

// ---- Diagnostics, and the status line's debug lines on Display

static void test_diag_rows(void) {
	open_on(&full_board, "DS3231", true);
	to_tab(BIOS_TAB_DIAG);
	CHECK(shows("Diagnostics"));
	CHECK(!shows("Status line"));
	CHECK(selected("USB log"));
	CHECK(shows("[off]"));
	keys(" ");
	CHECK(shows("[SD card USBLOG.TXT]"));
	CHECK(hw.usb_log);
	CHECK_EQ(keys(F10), BIOS_EVENT_CLOSE);
	CHECK_EQ(bios_diag.usb_log, SETTINGS_USB_LOG_SD);
}

// The Status line offers the debug lines the board has, shown at once.
static void test_status_debug(void) {
	open_on(&full_board, "DS3231", true);
	to_tab(BIOS_TAB_DISPLAY);
	select_row("Status line");
	CHECK(shows("[shown]"));
	keys(RIGHT RIGHT);
	CHECK(shows("[timing debug]"));
	CHECK_EQ(bios_display.status_line, SETTINGS_STATUS_DEBUG);
	CHECK_EQ(hw.debug, SETTINGS_STATUS_DEBUG);
	keys(RIGHT);
	CHECK(shows("[USB debug]"));
	keys(RIGHT); // no serial one on this board: round
	CHECK(shows("[shown]"));
	keys(LEFT);
	CHECK_EQ(bios_display.status_line, SETTINGS_STATUS_DEBUG_USB);
	escape();
	CHECK_EQ(keys("n"), BIOS_EVENT_CLOSE);
	CHECK_EQ(hw.debug, 1);
	CHECK_EQ(bios_display.status_line, 1);
}

// A board without debug lines: shown or hidden only.
static void test_status_plain(void) {
	open_on(&bare_board, NULL, false);
	to_tab(BIOS_TAB_DISPLAY);
	select_row("Status line");
	keys(RIGHT);
	CHECK(shows("[hidden]"));
	keys(RIGHT);
	CHECK(shows("[shown]"));
}

// ---- Hardware

static void test_hardware_summary(void) {
	open_on(&full_board, "DS3231", true);
	CHECK(shows("RP2350 at 384 MHz"));
	CHECK(shows("8192 KB"));
	CHECK(shows("2 keyboards, stick in"));
	CHECK(row_of("RTC") >= 0 && shows("DS3231"));
	CHECK(!shows("SD card")); // not in the list
}

static void test_hardware_list(void) {
	open_on(&full_board, "DS3231", true);
	to_tab(BIOS_TAB_DIAG);
	select_row("Hardware found");
	keys("\r");
	CHECK(shows("Board               testboard"));
	CHECK(shows("CPU                 RP2350 at 384 MHz"));
	CHECK(shows("                    more on a second line")); // went on, broken at a space
	CHECK(shows("PSRAM               8192 KB"));
	CHECK_EQ(row_of("PSRAM"), row_of("CPU") + 2);
	escape();
	CHECK(selected("Hardware found"));
}

// More than the pane holds: Up/Down scroll it.
static void test_hardware_scrolls(void) {
	open_on(&full_board, "DS3231", true);
	hw.rows = 30;
	to_tab(BIOS_TAB_DIAG);
	select_row("Hardware found");
	keys("\r");
	CHECK(shows("Board"));
	CHECK(!shows("Device 29"));
	keys(DOWN DOWN DOWN);
	CHECK(!shows("Board"));
	keys("\x1b[F"); // End
	CHECK(shows("Device 29"));
	CHECK(!shows("Device 10 "));
	keys(UP);
	CHECK(!shows("Device 29"));
	keys("\x1b[H"); // Home
	CHECK(shows("Board"));
	keys(UP);
	CHECK(shows("Board"));
	escape();
	CHECK_EQ(bios_tab(&b), BIOS_TAB_DIAG);
}

// A board that lists nothing: neither, and Main has its own rows only.
static void test_hardware_absent(void) {
	open_on(&bare_board, NULL, false);
	CHECK(!shows("keyboard"));
	CHECK(!shows("CPU"));
	CHECK(!shows("Hardware"));
	to_tab(BIOS_TAB_DIAG);
	CHECK(shows("USB log"));
	CHECK(!shows("Hardware found"));
}

int main(void) {
	RUN(test_clock_rows);
	RUN(test_clock_off);
	RUN(test_clock_set);
	RUN(test_clock_bad);
	RUN(test_clock_ticks);
	RUN(test_clock_absent);
	RUN(test_sound_rows);
	RUN(test_sound_not_fitted);
	RUN(test_sound_put_back);
	RUN(test_sound_absent);
	RUN(test_diag_rows);
	RUN(test_status_debug);
	RUN(test_status_plain);
	RUN(test_hardware_summary);
	RUN(test_hardware_list);
	RUN(test_hardware_scrolls);
	RUN(test_hardware_absent);
	return tests_done();
}
