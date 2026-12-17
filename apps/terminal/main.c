// DVI serial terminal for the Raspberry Pi Pico 2 (RP2350) with the Pico DVI Sock.
//
// Core 1 renders the screen over DVI (video.c). Core 0 receives UART0 into
// a ring buffer (serial.c), feeds it to the VT100 emulator (term.c) that
// owns rows 0-23, queues its replies back on UART0 TX, and rasterizes changed
// lines; row 24 is a status line. The Flow control setting picks RTS/CTS
// (the board's pins) or XON/XOFF. A USB keyboard on the native USB port (usbkbd.c) types to the host through
// UART0 TX.
//
// At power-on/reset, with STARTUP_LOGO (the default), the logo (splash.h)
// shows for LOGO_MS; with STARTUP_DEMO (opt-in), the demo screen then
// alternates between 80 and 132 columns every SETUPFLOW_DEMO_MS. Either ends
// early when the first byte arrives on UART0 or a key is pressed; then the
// terminal starts, with that byte.
//
// Set-up (the set-up frame, setupflow.h, terminal_bios.c) opens over the
// text rows on the USB keyboard's F12 or Pause key, or when the host sends
// CSI ? 999 ~ (then keys come from UART0 RX too, so it can be driven from the
// host's keyboard). The settings are kept in flash (nvflash.c, the settings
// store); the saved width is the power-on one. F11 in terminal mode opens the
// call window, to dial a host through a WiFi modem (telnet_glue.c).
//
// With the Mode setting at "CP/M machine", the screen and keyboard are
// instead the console of a Z80 CP/M machine (machine.c, z80pack's CPU core)
// run on core 0 between the other work, with its disks on a microSD card
// (sdcard.c, drives.c) and UART0 as its second serial port or its printer.
// cpmboot.c boots it; set-up's Storage tab manages the disks. Changing Mode
// restarts the board.
//
// The program's files: terminal.h.

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"
#include "hardware/clocks.h"

#include "audio.h"
#include "bell.h"
#include "bios_board.h"
#include "bios_store.h"
#include "board.h"
#include "diag.h"
#include "diskcard.h"
#include "extram.h"
#include "palette.h"
#include "rtc.h"
#include "serial.h"
#include "splash.h"
#include "system.h"
#include "term_build.h"
#include "terminal.h"
#include "terminal_bios.h"
#include "usbkbd.h"
#include "video.h"

#ifndef STARTUP_LOGO
#define STARTUP_LOGO 1
#endif

#ifndef STARTUP_DEMO
#define STARTUP_DEMO 0
#endif

#define TERM_COLS 80
#ifndef LOGO_MS
#define LOGO_MS 10000
#endif

screen_t screen;
term_t term;
static uint8_t stash_buf[SETUPFLOW_STASH_BYTES];
screen_stash_t stash;
bool term_started;
bool key_pressed;

settings_t settings;
settings_colors_t colors;
unsigned default_columns;

// With VIDEO_DIAG, report core 1's timing on UART0 TX twice a second.
static void diag_poll(void) {
	static absolute_time_t next;
	if (!VIDEO_DIAG || !time_reached(next)) {
		return;
	}
	next = make_timeout_time_ms(500);
	video_stats_t st = video_stats();
	char text[160];
	snprintf(text, sizeof text,
		"video: core1 stage %lu  frames %lu  max encode %lu of %lu cycles/line (%lu%%)  late %lu  clk %lu kHz\r\n",
		(unsigned long)st.core1_stage, (unsigned long)st.frames, (unsigned long)st.max_line_cycles, (unsigned long)st.cycles_budget,
		(unsigned long)(st.max_line_cycles * 100 / st.cycles_budget), (unsigned long)st.late,
		(unsigned long)(clock_get_hz(clk_sys) / 1000));
	uart_puts(BOARD_UART_INST, text);
	diag_heartbeat();
}

bool line_rate(unsigned rate) {
	if (!rate) {
		system_serial_apply(&settings);
		return true;
	}
	if (settings_wifi(&settings) || !serial_baud_possible(rate)) { // the modem's rate is fixed
		return false;
	}
	unsigned data_bits, stop_bits;
	char parity;
	settings_framing(&settings, &data_bits, &parity, &stop_bits);
	serial_configure(rate, data_bits, parity, stop_bits);
	return true;
}

// Use settings s: the line, the modes RIS resets to (also set now) and the
// palette (the status line follows at its next redraw). In CP/M mode LNM stays off: CP/M wants Return as CR alone (a
// following LF waits as a key, which stops DIR and TYPE early) and sends
// CR LF itself. The width is used at power-on, by SET-UP and by F11 (RIS
// keeps the current one); local echo is read from `settings` as keys are sent.
void apply_settings(const settings_t *s) {
	system_serial_apply(s);
	term_set_defaults(&term, &(term_defaults_t){.backspace_bs = s->backspace == 0x08,
		.newline_mode = s->newline && !cpm.on, .vt52 = s->term_type == SETTINGS_TERM_VT52,
		.utf8 = settings_utf8(s) && !cpm.on,
		.personality = s->term_type == SETTINGS_TERM_ADM3A ? TERM_ADM3A : TERM_VT100});
	default_columns = settings_columns(s);
	system_set_blank_after(s->blank_after * 60000u);
	// In CP/M mode the monitor mounts the card; in terminal mode nothing
	// else does, so the log does.
	system_set_usb_log(diskcard_fs(), !cpm.on, s->usb_log == SETTINGS_USB_LOG_SD);
	colors = settings_colors(s);
	system_show_palette(s);
	crash_set_display(&screen, STATUS_ROW, colors.status_fg, colors.status_bg);
	bell_set_level(s->bell);
	audio_set_ay_level(s->sound_level);
	audio_set_stereo(s->sound_stereo);
	audio_set_fitted(s->sound_dac != 0);
	machine_set_speed(s->cpu_speed * 1000u); // CP/M mode's Z80
	printer_configure(s);
	telnet_glue_apply();
}

// Set-up's frame (terminal_bios.c, bd o62.5) changed something through the
// board's hooks (bios_board.h): `settings` has it already. The status line
// and SET-UP's colors follow; a Display mode with room for 80 columns only
// shows the first 80 of a wider terminal until the frame closes
// (setup_glue.c's bios_closed).
static void terminal_changed(void) {
	colors = settings_colors(&settings);
	crash_set_display(&screen, STATUS_ROW, colors.status_fg, colors.status_bg);
	if (!term_started) {
		return;
	}
	// Columns as edited, not the width set-up found: a new Display mode
	// kept 132 columns at 80 till the frame closed otherwise.
	unsigned cols = term.screen->cols;
	if (setupflow.active) {
		settings_t v = settings;
		terminal_bios_to_settings(&v);
		cols = setupflow_columns(&v);
	} else if (settings_display_only_80(settings.display)) {
		cols = 80;
	}
	if (cols != term.screen->cols) {
		term_show_columns(&term, cols);
		// At the width shown, by the next pass: this runs inside a key's
		// handling (the Display widget's), too deep for the whole frame's
		// drawing on core 0's stack.
		setupflow.redraw = setupflow.active && setupflow.panel == SETUPFLOW_BIOS;
	}
}

// The debug lines its status line has (status.c).
static bool status_debug(uint8_t debug) {
	return debug == SETTINGS_STATUS_DEBUG || debug == SETTINGS_STATUS_DEBUG_USB
		|| debug == SETTINGS_STATUS_DEBUG_SERIAL;
}

static system_bios_t bios_program = {
	.settings = &settings,
	.moved = BIOS_MOVED_PLATFORM | BIOS_MOVED_LINE,
	.changed = terminal_changed,
	.status_debug = status_debug,
	.print_job = printer_job,
};

// The logo's status line: the build, and the WiFi modem while it starts
// (bd xir.17.2), so a long start-up does not look like a hang. Redrawn when
// the modem's step changes.
static const char *logo_status;

static void draw_logo_status(void) {
	static char shown[WIFI_MODEM ? SCREEN_MAX_COLS + 1 : 1];
	if (!logo_status || !status_shown() || (!WIFI_MODEM && shown[0])) {
		return;
	}
	if (!WIFI_MODEM) { // drawn once
		shown[0] = 1;
		screen_clear_line(&screen, STATUS_ROW, colors.status_fg, colors.status_bg);
		screen_puts(&screen, 0, STATUS_ROW, logo_status, colors.status_fg, colors.status_bg);
		return;
	}
	char text[SCREEN_MAX_COLS + 1];
	const char *modem = modem_glue_notice();
	// The modem first: the build's text may not all fit.
	snprintf(text, sizeof text, "%s%s%s", modem ? " " : "", modem ? modem : "", modem ? " |" : "");
	snprintf(text + strlen(text), sizeof text - strlen(text), "%s", logo_status);
	if (strcmp(text, shown) != 0) {
		snprintf(shown, sizeof shown, "%s", text);
		screen_clear_line(&screen, STATUS_ROW, colors.status_fg, colors.status_bg);
		screen_puts(&screen, 0, STATUS_ROW, text, colors.status_fg, colors.status_bg);
		video_update(&screen);
	}
}

// Wait until `until`, UART0 receiving something (copied into buf) or a key
// press. Returns whether either happened; *n is what arrived.
static bool wait_for_input(absolute_time_t until, uint8_t *buf, size_t max, size_t *n) {
	while (!time_reached(until)) {
		if (modem_glue_busy()) {
			modem_glue_poll(); // the WiFi modem starting: the line is its own
		}
		draw_logo_status(); // only when the modem's step changed
		*n = modem_glue_busy() ? 0 : serial_read(buf, max);
		if (*n || key_pressed) {
			return true;
		}
		keyboard_poll();
		serial_poll();
		diag_poll();
	}
	*n = 0;
	return false;
}

#if STARTUP_LOGO
// Show the logo for LOGO_MS, with the build on the status line. Returns
// whether input ended it; *n is what arrived.
static bool show_logo(uint8_t *buf, size_t max, size_t *n) {
	char status[SCREEN_MAX_COLS + 1];
	snprintf(status, sizeof status, " build %s (%s, %s)",
		TERM_BUILD_ID, TERM_BUILD_COMMIT, TERM_BUILD_DATE);
	logo_status = status;
	draw_logo_status();
	video_update(&screen);
	*n = 0;
	// In the hue of the Colors setting (white keeps the logo's own colors,
	// or with the mono palette shows it gray).
	splash_tint_t tint = splash_tint(&splash_logo, colors.logo_fg, settings.palette);
	if (!video_splash(&splash_logo, &tint)) {
		logo_status = NULL;
		return false; // too tall for the 480-line modes and their like: no logo
	}
	bool input = wait_for_input(make_timeout_time_ms(LOGO_MS), buf, max, n);
	logo_status = NULL;
	video_splash_end();
	return input;
}
#endif

// Cycle the demo until UART0 receives something or a key is pressed; return
// what arrived.
static size_t run_demo(uint8_t *buf, size_t max) {
	for (unsigned cols = 80;; cols = cols == 80 ? 132 : 80) {
		draw_demo(cols, "data or a key: start");
		video_update(&screen);

		size_t n;
		if (wait_for_input(make_timeout_time_ms(SETUPFLOW_DEMO_MS), buf, max, &n)) {
			return n;
		}
	}
}

// Replies to the host (device attributes, cursor position reports).
static void send_reply(void *ctx, const uint8_t *data, size_t len) {
	(void)ctx;
	if (cpm.on) {
		for (size_t i = 0; i < len; ++i) {
			machine_key(data[i]);
		}
	} else {
		telnet_glue_send(data, len);
	}
}

// What main keeps of the start-up (system_start_t).
typedef struct {
	size_t psram;
	const char *previous_crash;
	bool unsaved; // neither the store nor the old record: set-up opens first
} started_t;

// The board up (system.h): the saved settings, the clocks, the flash and
// PSRAM timed for them, the RTC, the audio, UART0 at the saved line. A
// function of its own, not inlined, so system_start_t (a settings_t and
// more) is off core 0's 2 KB stack before the main loop: set-up's drawing
// runs on top of main's frame.
static void __attribute__((noinline)) start_board(started_t *out) {
	system_start_t start;
	system_start(&(system_config_t){.name = TERM_BUILD_ID " (" TERM_BUILD_COMMIT ")",
		.serial = system_serial, .rtc = system_rtc, .sound = system_sound, .modem = system_modem,
		.bios = &terminal_bios, .bios_moved = BIOS_MOVED_PLATFORM | BIOS_MOVED_LINE,
		.bios_from_record = terminal_bios_from_record, .bios_line_from_record = terminal_bios_line_from_record},
		&start);
	settings = start.settings;
	out->psram = start.psram;
	out->previous_crash = start.previous_crash;
	out->unsaved = !start.bios_saved && !start.record_found;
}

int main(void) {
	started_t started;
	start_board(&started);
	terminal_bios_to_settings(&settings); // the terminal's rows are the store's (or the old record's, seeded)
	size_t psram = started.psram;
	const char *previous_crash = started.previous_crash;
	colors = settings_colors(&settings);
	crash_set_display(&screen, STATUS_ROW, colors.status_fg, colors.status_bg);
	system_show_palette(&settings);
	// Before the keyboard: send_key goes through telnet_glue_send from the
	// first key (one during the logo jumped to tn.send == NULL).
	telnet_glue_init();
	// The WiFi modem (the Line tab's managed modem, bd xir.17.2): reset and
	// set up while the logo shows; the line is the start-up's until it is
	// done.
	modem_glue_start();
	keys_init();
	diag_mark("usbkbd_init done");

	screen_init(&screen, TERM_COLS, PALETTE_TEXT, PALETTE_BACKGROUND);
	video_start(&screen);
	diag_mark("video_start done (core 1 launched)");

	uint8_t buf[256];
	size_t pending = 0;
	bool input = false;
#if STARTUP_LOGO
	if (!input) {
		input = show_logo(buf, sizeof buf, &pending);
	}
#endif
	if (STARTUP_DEMO && !input) {
		pending = run_demo(buf, sizeof buf);
	}

	cpm.on = settings.mode == SETTINGS_MODE_CPM;
	drives_init(&cpm_disks);
	screen_init(&screen, settings_columns(&settings), PALETTE_TEXT, PALETTE_BACKGROUND);
	term_init(&term, &screen, 0, TERM_ROWS);
	screen_stash_init(&stash, stash_buf, sizeof stash_buf);
	term_set_stash(&term, &stash);
	term_set_max_columns(&term, settings_display_only_80(settings.display) ? 80 : 132);
	apply_settings(&settings);
	// The USB log's card: in CP/M mode the monitor mounts it, in terminal
	// mode nothing else does, so the log does (as apply_settings).
	bios_program.log_fs = diskcard_fs();
	bios_program.log_mount = !cpm.on;
	system_bios_init(&bios_program);
	term_set_reply(&term, send_reply, NULL);
	setup_glue_init();
	term_started = true;
	status_t shown = status_now();
	unsigned shown_resets = term.screen_resets;
	unsigned setup_requests = term.setup_requests;
	unsigned bells = term.bells;
	if (cpm.on) {
		draw_cpm_status();
	} else {
		draw_status(&shown);
	}

	static char banner[SCREEN_MAX_COLS + 1];
	snprintf(banner, sizeof banner, "DVI Feather Terminal build %s (%s, %s)",
		TERM_BUILD_ID, TERM_BUILD_COMMIT, TERM_BUILD_DATE);
	if (cpm.on) {
		// UART input before now was for the terminal, not the Z80.
#if PSRAM_BANKS
		// The banks in the PSRAM: as many as fit, at most 15.
		unsigned banks = (unsigned)(psram / MACHINE_BANK_SIZE);
		if (banks > MACHINE_MAX_BANKS) {
			banks = MACHINE_MAX_BANKS;
		}
		machine_set_banks(extram_take(banks * MACHINE_BANK_SIZE), banks);
		// The RAM disk last (extram.h): the largest format in what is left.
		// Blanking it takes a moment, so the new screen is drawn first: till
		// then core 1 shows the raster as the logo left it (color blocks).
		video_update(&screen);
		drives_format_t ramdisk = drives_format_fit(extram_left());
		drives_set_ramdisk(ramdisk ? extram_take(drives_geometry(ramdisk)->size) : NULL, ramdisk);
#else
		(void)psram;
#endif
		machine_init(&cpm_platform);
		audio_attach_ay(true);
		keys_set_reset_key(reset_key);
		cpm_start.title = banner;
		cpm_start.crash = previous_crash;
		cpmboot_init(&cpm_start, to_ms_since_boot(get_absolute_time()));
	} else {
		term_puts(&term, banner);
		term_puts(&term, "\r\n");
		if (previous_crash) {
			term_puts(&term, "The last run ended with: ");
			term_puts(&term, previous_crash);
			term_puts(&term, "\r\n");
		}
		keys_set_reset_key(dial_key); // F11: the call window (bd o62.5.3)
		term_puts(&term, BOARD_UART_PINS_TEXT);
#if BOARD_HAS_RTSCTS
		if (serial_flow() == SERIAL_FLOW_RTSCTS) {
			term_puts(&term, BOARD_UART_FLOW_TEXT);
		}
#endif
		if (serial_flow() == SERIAL_FLOW_XONXOFF) {
			term_puts(&term, ", XON/XOFF");
		}
		term_puts(&term, "\r\n\r\n");
		if (pending) {
			term_write(&term, buf, pending);
		}
	}
	// Nothing saved anywhere (a new board, or after Clear all): set-up first,
	// as the shell opens it for its guests (bios_unsaved), until a save.
	if (started.unsaved) {
		setupflow_open_bios(BIOS_UNSAVED_MESSAGE);
	}
	video_update(&screen);

	absolute_time_t next_status = make_timeout_time_ms(STATUS_INTERVAL_MS);
	debug_status_start();
	while (true) {
		if (cpm.on) {
			cpm_step();
			// A drive light changed: show it now, not at the next status update.
			if (drive_lights(to_ms_since_boot(get_absolute_time())) != cpm.lit) {
				draw_cpm_status();
			}
			// So does the printer's PRN (a job started, ended, failed).
			static printer_status_t prn_shown;
			if (printer_status() != prn_shown) {
				prn_shown = printer_status();
				draw_cpm_status();
			}
			// The Z80's output asked for SET-UP (CSI ? 999 ~).
			if (term.setup_requests != setup_requests) {
				setup_requests = term.setup_requests;
				if (!setupflow.active) {
					setupflow_open(false);
				}
			}
		} else {
			// While SET-UP is open from the keyboard, host data waits in the
			// receive buffer; opened by the host, what it sends are keys.
			// Telnet commands come out first (telnet_glue.c).
			static uint8_t data[sizeof buf + 1];
			size_t got = (setupflow.active && !setupflow.from_host) || modem_glue_busy() ? 0 : serial_read(buf, sizeof buf);
			size_t n = got ? telnet_glue_filter(buf, got, data) : 0;
			if (setupflow.active) {
				setup_feed(data, n);
			} else {
				size_t used = n ? term_write(&term, data, n) : 0;
				if (term.setup_requests != setup_requests) {
					setup_requests = term.setup_requests;
					setupflow_open(true);
					setup_feed(data + used, n - used);
				}
			}
		}
		keyboard_poll();
		if (modem_glue_busy()) {
			modem_glue_poll();
		}
		printer_poll();
		telnet_glue_poll();
		if (setupflow_due()) {
			setupflow_poll();
		}
		serial_poll();
		if (setupflow.active) {
			system_keep_lit(); // not idle while SET-UP is open
		}
		system_poll(); // a stick, the USB log, the LED, blanking

		// DECCOLM re-initializes the whole screen, status line included,
		// whether or not the width changes.
		if (term.screen_resets != shown_resets) {
			shown_resets = term.screen_resets;
			if (cpm.on) {
				draw_cpm_status();
			} else {
				draw_status(&shown);
			}
		}
		if (crash_redraw_status()) { // a hang report was over it
			if (cpm.on) {
				draw_cpm_status();
			} else {
				draw_status(&shown);
			}
		}
		if (time_reached(next_status)) {
			next_status = make_timeout_time_ms(STATUS_INTERVAL_MS);
			if (debug_status_on()) {
				debug_status_refresh();
			}
			if (cpm.on) {
				draw_cpm_status();
			} else {
				status_t st = status_now();
				if (debug_status_on() || !status_equal(&st, &shown)) {
					shown = st;
					draw_status(&shown);
				}
			}
		}
		// BEL from the host or the CP/M console.
		if (term.bells != bells) {
			bells = term.bells;
			bell_ring();
		}
		status_clock_poll();
		status_flow_poll();
		video_update(&screen);
		diag_poll();
		debug_status_pass();
	}
}
