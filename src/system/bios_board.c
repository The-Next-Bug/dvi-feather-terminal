// The RP2350's board for set-up's platform widgets (bios_board.h, bd o62.9).
// Cold code in flash (ld/): set-up runs from the main loop, after
// nvflash_retime.
#include "bios_board.h"

#include <stdio.h>

#include "bios_store.h"
#include "bios_widgets.h"
#include "board.h"
#include "rtc.h"
#include "system.h"
#include "video.h"
#include "wifimodem.h"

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
	changed(); // a guest's picture: the shell has it made again (shell.h)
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

static bool print_job(char *text, size_t n) {
	return program && program->print_job && program->print_job(text, n);
}

#if WIFI_MODEM

// The managed modem (wifimodem.c), the program's from power-on in its mode:
// the modem's work, by the Network sub-pane's network.

static void modem(bios_modem_t *m) {
	uint32_t done, total;
	wifimodem_writing(&done, &total);
	static char ready[24];
	snprintf(ready, sizeof ready, "ready at %u", wifimodem_baud());
	const modem_status_t status = wifimodem_status();
	const bool is_ready = status == MODEM_STATUS_WIFI || status == MODEM_STATUS_NO_WIFI;
	*m = (bios_modem_t){
		.started = wifimodem_started(),
		.busy = wifimodem_owns_line,
		.state = is_ready ? ready : wifimodem_step(),
		.joined = wifimodem_joined(),
		.ssid = wifimodem_ssid(),
		.ip = wifimodem_ip(),
		.fixed = wifimodem_fixed(),
		.version = wifimodem_version(),
		.module = wifimodem_module(),
		.problem = wifimodem_problem(),
		.message = wifimodem_message(),
		.done = done,
		.total = total,
	};
}

static wifimodem_network_t network(const bios_network_t *n) {
	return (wifimodem_network_t){.ssid = n->ssid, .password = n->password, .fixed = n->fixed, .address = n->address};
}

static const char *modem_join(const bios_network_t *n) {
	const wifimodem_network_t w = network(n);
	return wifimodem_join(&w);
}

static const char *modem_reset(const bios_network_t *n) {
	const wifimodem_network_t w = network(n);
	return wifimodem_reset(&w);
}

static const char *modem_defaults(const bios_network_t *n) {
	const wifimodem_network_t w = network(n);
	return wifimodem_defaults(&w);
}

static void modem_put_back(const bios_network_t *saved) {
	const wifimodem_network_t w = network(saved);
	wifimodem_put_back(&w);
}

#endif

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
	.chip = system_chip,
	.usb_log = usb_log,
	.managed_modem = managed_modem,
	.rtscts = rtscts,
	.print_job = print_job,
#if WIFI_MODEM
	.modem = modem,
	.modem_join = modem_join,
	.modem_reset = modem_reset,
	.modem_defaults = modem_defaults,
	.modem_update_check = wifimodem_update_check,
	.modem_update = wifimodem_update,
	.modem_put_back = modem_put_back,
#endif
};
