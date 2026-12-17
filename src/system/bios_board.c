// The RP2350's board for set-up's platform widgets (bios_board.h, bd o62.9).
// Cold code in flash (ld/): set-up runs from the main loop, after
// nvflash_retime.
#include "bios_board.h"

#include "bios_store.h"
#include "bios_widgets.h"
#include "board.h"
#include "rtc.h"
#include "system.h"
#include "video.h"

static const system_bios_t *program;

// The widgets' values into the program's settings, and its status line drawn
// again.
static void sync(void) {
	if (program && program->settings) {
		bios_store_to_settings(program->settings, program->moved);
	}
}

static void changed(void) {
	sync();
	if (program && program->changed) {
		program->changed();
	}
}

void system_bios_init(const system_bios_t *p) {
	program = p;
	const settings_t *s = p->settings;
	if (s && (p->moved & BIOS_MOVED_DISPLAY)) {
		system_set_blank_after(s->blank_after * 60000u);
	}
	if (s && (p->moved & BIOS_MOVED_DIAG) && p->log_fs) {
		system_set_usb_log(p->log_fs, p->log_mount, s->usb_log == SETTINGS_USB_LOG_SD);
	}
}

// ---- Display

static void colors(uint8_t hue, uint8_t mono) {
	static settings_t look; // only its colors read: static, as core 0's stack is small
	look.colors = hue;
	look.palette = mono;
	system_show_palette(&look);
	changed();
}

static void set_mode(uint8_t display) {
	video_set_mode(system_display_mode(display));
	changed(); // a guest's picture is the program's to put back
}

static uint8_t mode_in_use(void) {
	return system_display_setting(video_mode());
}

static void status_line(uint8_t line) {
	(void)line; // the program's to draw, from its settings
	changed();
}

static void blank_after(uint8_t minutes) {
	system_set_blank_after(minutes * 60000u);
	sync();
}

static bool status_debug(uint8_t debug) {
	return program && program->status_debug && program->status_debug(debug);
}

// ---- Clock

static const char *clock_chip(void) {
	const rtc_state_t st = rtc_state();
	return st == RTC_NONE || st == RTC_MISSING ? NULL : rtc_chip_name();
}

static void clock_format(uint8_t clock, uint8_t seconds, uint8_t date) {
	(void)clock; // the program's status line draws it, from its settings
	(void)seconds;
	(void)date;
	changed();
}

unsigned system_status_clock(char text[DATETIME_CLOCK_MAX + 1]) {
	text[0] = '\0';
	if (!rtc_valid() || bios_clock.clock == SETTINGS_CLOCK_OFF) {
		return 0;
	}
	const datetime_clock_t format = {
		bios_clock.clock == SETTINGS_CLOCK_12H, bios_clock.seconds != 0, bios_clock.date};
	return datetime_clock_text(text, rtc_now(), rtc_fraction_us() < 500000u, &format);
}

// ---- Sound

// A program without system_sound has no sound: the widget is left out (its
// values still kept for the others).
static bool dac(void) {
	return BOARD_AUDIO_I2S != 0 && system_sound_started();
}

static void levels(uint8_t bell, uint8_t chip, uint8_t stereo, bool fitted) {
	system_sound_levels(bell, chip, stereo, fitted);
	sync();
}

// ---- Diagnostics

static void usb_log(bool on) {
	if (program && program->log_fs) {
		system_set_usb_log(program->log_fs, program->log_mount, on);
	}
	sync();
}

// ---- Line

// The WiFi modem the firmware starts and flashes (WIFI_MODEM: the frankless).
static bool managed_modem(void) {
	return WIFI_MODEM != 0;
}

static bool rtscts(void) {
	return BOARD_HAS_RTSCTS != 0;
}

const bios_board_t system_bios_board = {
	.colors = colors,
	.video_mode = set_mode,
	.video_mode_in_use = mode_in_use,
	.status_line = status_line,
	.blank_after = blank_after,
	.status_debug = status_debug,
	.time = rtc_now,
	.set_time = rtc_set,
	.clock_chip = clock_chip,
	.clock_format = clock_format,
	.dac = dac,
	.levels = levels,
	.bell = system_bell, // silent without system_sound
	.usb_log = usb_log,
	.managed_modem = managed_modem,
	.rtscts = rtscts,
	// print_job: the printer's last job, from the firmware that prints (o62.9).
};
