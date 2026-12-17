// The terminal (apps/terminal) in terminal mode for the harness (bd
// c0e.12.6): its screen, its keys and set-up (src/ui/setupflow.h): the set-up
// frame (its terminal_bios.c, the harness's board hooks and settings store;
// bd o62.5), the call window (F11) and the demo, on a made-up board. What
// its main.c, input_glue.c, setup_glue.c and telnet_glue.c do on a board is
// here in short: keep them alike. Not here: the logo, CP/M mode (z80pack's
// CPU is the TRS-80's in this program), the serial line's rates, the printer
// and the WiFi modem's work.
//
// The host is made up too: it sends back what it gets, Return as CR LF, and
// what the script has it send. A call dialed is ATD"host" (or ATDS with the
// login) sent to it, so the script sees what was dialed.

#include <stdio.h>
#include <string.h>

#include "ay8910.h"
#include "bios_store.h"
#include "datetime.h"
#include "demo.h"
#include "cpmboot.h"
#include "cpmdisks.h"
#include "diskcard.h"
#include "drives.h"
#include "w_storage.h"
#include "ff.h"
#include "harness.h"
#include "old_record.h"
#include "palette.h"
#include "raster.h"
#include "settings.h"
#include "setupflow.h"
#include "terminal_bios.h"
#include "vtkeys.h"

#define TERM_ROWS (SCREEN_ROWS - 1)
#define STATUS_ROW TERM_ROWS

static screen_t *screen;
static mixer_t *mix;
static ay8910_t chip;
static term_t term;
static screen_stash_t stash;
static uint8_t stash_buf[SETUPFLOW_STASH_BYTES];
static vtkeys_t keys;
static settings_t settings;
static settings_t shown; // whose palette shows
static bool key_pressed;
static unsigned setup_requests, bells;

// ---- the flash: the old record (releases up to v0.20.3), as a board upgraded
// from it has it

static uint8_t flash[SETTINGS_RECORD_SIZE];

static void store(const settings_t *s) {
	old_settings_encode(s, 1, flash);
	settings = *s;
}

// ---- the host

static uint8_t line[4096]; // from the host, not read yet
static size_t line_used;

static void host_sends(const uint8_t *data, size_t len) {
	for (size_t i = 0; i < len && line_used < sizeof line; ++i) {
		line[line_used++] = data[i];
	}
}

static void to_host(void *ctx, const uint8_t *data, size_t len) {
	(void)ctx;
	for (size_t i = 0; i < len; ++i) {
		host_sends(&data[i], 1);
		if (data[i] == '\r') {
			host_sends((const uint8_t *)"\n", 1);
		}
	}
}

static char call[SETTINGS_HOST_MAX + 1]; // the host dialed, "": none

static const char *call_type(void) {
	return term.personality == TERM_ADM3A ? "ADM3A" : term.vt100.vt52 ? "VT52" : "VT100";
}

static const char *call_host(void) {
	return call[0] ? call : NULL;
}

// As telnet_glue.c's, the modem's answer left out.
static const char *call_dial(const terminal_call_t *c) {
	if (strchr(c->host, '!')) {
		return "Not that host";
	}
	char text[SETTINGS_HOST_MAX + SETTINGS_TYPE_MAX + SETTINGS_SSH_USER_MAX + SETTINGS_SSH_PASSWORD_MAX + 32];
	int n;
	if (c->proto == SETTINGS_PROTO_SSH) {
		if (!terminal_ssh_sendable(c->user, c->password, c->host)) {
			return "Zimodem cannot send this SSH login: F1 on SSH user says why";
		}
		char type[SETTINGS_TYPE_MAX + 1];
		terminal_ssh_term(c->type, call_type(), type, sizeof type);
		n = snprintf(text, sizeof text, "AT&S\"41=%s\" ATDS\"%s:%s@%s\"\r", type, c->user, c->password, c->host);
	} else {
		n = snprintf(text, sizeof text, "ATD\"%s\" as %s\r", c->host, c->type[0] ? c->type : call_type());
	}
	to_host(NULL, (const uint8_t *)text, (size_t)n);
	snprintf(call, sizeof call, "%s", c->host);
	return NULL;
}

static const char *call_hang_up(void) {
	call[0] = '\0';
	to_host(NULL, (const uint8_t *)"ATH\r", 4);
	return "Hanging up: +++ and ATH";
}

static const terminal_calls_t calls = {call_type, call_host, call_dial, call_hang_up};

// ---- the board for SET-UP

static void nothing(void) {
}

static void chip_level(uint8_t level);
static void chip_stereo(uint8_t layout);

static void apply(const settings_t *s) {
	term_set_defaults(&term, &(term_defaults_t){.backspace_bs = s->backspace == 0x08,
		.newline_mode = s->newline, .vt52 = s->term_type == SETTINGS_TERM_VT52, .utf8 = settings_utf8(s),
		.personality = s->term_type == SETTINGS_TERM_ADM3A ? TERM_ADM3A : TERM_VT100});
	shown = *s;
}

// The frame's widgets changed something through the board's hooks
// (harness_bios_board): into the settings, as bios_board.c does, and what
// main.c's terminal_changed does.
void terminal_bios_changed(void) {
	bios_store_to_settings(&settings, BIOS_MOVED_PLATFORM | BIOS_MOVED_LINE);
	shown = settings;
	chip_level(settings.sound_level);
	chip_stereo(settings.sound_stereo);
	if (!term.screen) {
		return;
	}
	unsigned cols = term.screen->cols;
	if (setupflow.active) { // Columns as edited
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

// Clear all: every record, the old one too.
static void clear_settings(void) {
	memset(flash, 0xff, sizeof flash);
	harness_store_clear();
}

// As setup_glue.c's.
static void bios_closed(void) {
	const settings_t before = settings;
	bios_store_to_settings(&settings, BIOS_MOVED_LINE);
	terminal_bios_to_settings(&settings);
	if (memcmp(&before, &settings, sizeof settings) != 0) {
		apply(&settings);
	}
	shown = settings;
	setupflow_width(&settings);
	diskcard_unmount(); // bios_opening's
}

// The card for the Storage tab while the frame is open, as main.c's in
// terminal mode.
static void bios_opening(void) {
	if (harness_card_in()) {
		diskcard_mount();
	}
}

static const char *card_info(void) {
	return harness_card_in() ? "the host's card" : NULL;
}

static cpmboot_config_t cpm_start = {.card_info = card_info};

static void demo(unsigned cols, const char *what) {
	char status[SCREEN_MAX_COLS + 1], mode[24];
	cols = raster_layouts() > RASTER_132 ? cols : 80;
	snprintf(status, sizeof status, " demo | %u x 24 | %s", cols, what);
	snprintf(mode, sizeof mode, "%ux%u", raster_width(), raster_height());
	demo_draw(screen, cols, mode, raster_font_name(raster_layout(cols)), raster_layouts() > RASTER_132, status);
}

static void bell(void) {
	mixer_ring(mix);
}

static void chip_level(uint8_t level) {
	mix->ay_gain = (uint16_t)(level * 3276);
}

static void chip_stereo(uint8_t layout) {
	chip.stereo = layout;
}

static bool chip_present(void) {
	return true;
}

static void chip_attach(bool on) {
	mix->ay = on ? &chip : NULL;
}

static void chip_write(uint8_t reg, uint8_t value) {
	ay_write(&chip, reg, value);
}

static uint8_t chip_read(uint8_t reg) {
	return ay_read(&chip, reg);
}

// ---- the firmware update: up to the file's check

static const firmware_id_t identity = {.name = "dvi_terminal", .version = "v0", .board = "host"};

static bool fw_mount(char *info, size_t n) {
	if (diskcard_mounted()) {
		return true; // set-up's
	}
	if (harness_card_in() && f_mount(diskcard_fs(), "", 1) == FR_OK) {
		return true;
	}
	snprintf(info, n, "none found (the host)");
	return false;
}

static bool fw_check(const char *path, firmware_id_t *id, char *info, size_t n) {
	(void)path;
	(void)id;
	snprintf(info, n, "The host cannot be updated");
	return false;
}

static bool fw_stage(const char *path, void (*progress)(void *ctx, uint32_t done, uint32_t total), void *ctx,
	char *info, size_t n) {
	(void)progress;
	(void)ctx;
	return fw_check(path, NULL, info, n);
}

static void fw_unmount(bool commit) {
	(void)commit;
	f_unmount("");
}

static const fwpanel_platform_t firmware = {
	.mount = fw_mount, .stick = harness_stick_in, .check = fw_check, .running = &identity, .stage = fw_stage,
	.unmount = fw_unmount, .commit = nothing, .show = setupflow_show_firmware,
};

// ---- the terminal

static void on_key_bytes(void *ctx, const uint8_t *data, size_t len) {
	(void)ctx;
	key_pressed = true;
	if (setupflow.active) {
		setupflow_feed(data, len);
		return;
	}
	to_host(NULL, data, len);
	if (settings.local_echo && !call[0]) {
		term_write(&term, data, len);
	}
}

static void on_setup_key(void *ctx) {
	(void)ctx;
	key_pressed = true;
	setupflow_setup_key();
}

static void on_dial_key(void *ctx) {
	(void)ctx;
	key_pressed = true;
	setupflow_dial_key();
}

static vtkeys_modes_t key_modes(void) {
	vtkeys_modes_t m = {.newline_mode = term.newline_mode, .backspace_bs = term.backspace_bs};
	if (setupflow.active) {
		m.backtab = true; // VT100 keys for SET-UP, Shift+Tab the frame's previous tab
	} else if (term.personality == TERM_ADM3A) {
		m.adm3a = true;
	} else {
		m.cursor_keys_app = term.vt100.cursor_keys_app;
		m.keypad_app = term.vt100.keypad_app;
		m.vt52 = term.vt100.vt52;
	}
	return m;
}

static void on_key(void *ctx, const key_event_t *ev) {
	(void)ctx;
	const vtkeys_modes_t modes = key_modes();
	vtkeys_key(&keys, ev, &modes);
}

static void draw_status(void) {
	if (setupflow.panel == SETUPFLOW_DEMO) {
		return;
	}
	const settings_colors_t c = settings_colors(&settings);
	if (!settings.status_line) {
		screen_clear_line(screen, STATUS_ROW, PALETTE_TEXT, PALETTE_BACKGROUND);
		return;
	}
	char text[81];
	const uint32_t ms = harness_ms();
	snprintf(text, sizeof text, " %s on the host  %ux%u  %u x 24  %lu.%lu s", call_type(), raster_width(),
		raster_height(), screen->cols, (unsigned long)(ms / 1000), (unsigned long)(ms / 100 % 10));
	screen_clear_line(screen, STATUS_ROW, c.status_fg, c.status_bg);
	screen_puts(screen, 0, STATUS_ROW, text, c.status_fg, c.status_bg);
}

static void start_terminal(void) {
	screen_init(screen, settings_columns(&settings), PALETTE_TEXT, PALETTE_BACKGROUND);
	term_init(&term, screen, 0, TERM_ROWS);
	screen_stash_init(&stash, stash_buf, sizeof stash_buf);
	term_set_stash(&term, &stash);
	term_set_max_columns(&term, settings_display_only_80(settings.display) ? 80 : 132);
	apply(&settings);
	term_set_reply(&term, to_host, NULL);
	setup_requests = term.setup_requests;
	bells = term.bells;
	term_puts(&term, settings.mode == SETTINGS_MODE_CPM ? "CP/M mode is not in the harness: the terminal\r\n\r\n"
		: "DVI Feather Terminal on the host\r\n\r\n");
}

static void power_on(screen_t *the_screen, mixer_t *the_mix, bool new_board) {
	static setupflow_config_t config = {
		.term = &term, .stash = &stash, .settings = &settings, .now = harness_ms, .show = nothing,
		.busy = nothing, .restart = harness_restart, .demo = demo, .sound_present = chip_present,
		.sound_attach = chip_attach, .sound_write = chip_write, .sound_read = chip_read, .bios = &terminal_bios,
		.hardware = harness_hardware, .firmware = &firmware, .stick = harness_stick_in, .bios_closed = bios_closed,
		.bios_opening = bios_opening, .clear_settings = clear_settings, .call = &terminal_call,
	};
	screen = the_screen;
	mix = the_mix;
	config.screen = screen;
	config.bios_board = harness_bios_board();
	setupflow_init(&config, NULL);
	uint32_t seq;
	if (new_board) { // its old record in the script's mode, as if it had been saved; the store empty
		settings_defaults(&settings);
		settings.display = harness_display();
		store(&settings);
		harness_store_clear();
	}
	const bool found = settings_decode(flash, &settings, &seq);
	// The settings store, as system_start reads it: an empty one takes the
	// old record's values.
	const bool saved = bios_store_bind(&terminal_bios, &harness_store_slots);
	if (!saved && found) {
		bios_store_from_settings(&settings, BIOS_MOVED_PLATFORM | BIOS_MOVED_LINE);
		terminal_bios_from_record(&settings);
	} else if (saved && found && !bios_store_bound_found(SETTINGS_SECTION_LINE)) {
		bios_store_from_settings(&settings, BIOS_MOVED_LINE); // saved before the Line widget
		terminal_bios_line_from_record(&settings);
	}
	bios_store_to_settings(&settings, BIOS_MOVED_PLATFORM | BIOS_MOVED_LINE);
	terminal_bios_init(&(terminal_bios_board_t){.settings = &settings, .cpm = false, .width = setupflow_width,
		.calls = &calls, .demo = setupflow_demo});
	drives_init(&cpm_disks);
	cpmboot_card(&cpm_start);
	bios_storage_init(&cpm_drivepanel, NULL);
	terminal_bios_to_settings(&settings);
	const bios_board_t *board = harness_bios_board();
	board->video_mode(settings.display);
	board->colors(settings.colors, settings.palette);
	board->status_line(settings.status_line);
	shown = settings;
	line_used = 0;
	call[0] = '\0';
	vtkeys_init(&keys, on_key_bytes, NULL);
	vtkeys_set_setup_key(&keys, on_setup_key);
	vtkeys_set_reset_key(&keys, on_dial_key);
	ay_init(&chip, AY_CLOCK_RC2014, MIXER_RATE);
	mix->ay = NULL;
	board->levels(settings.bell, settings.sound_level, settings.sound_stereo, settings.sound_dac != 0);
	chip_level(settings.sound_level);
	chip_stereo(settings.sound_stereo);
	term = (term_t){0};
	start_terminal();
	// As main.c: nothing saved anywhere, set-up first.
	if (!saved && !found) {
		setupflow_open_bios(BIOS_UNSAVED_MESSAGE);
	}
}

// What the host sent: to the terminal, or as keys to a SET-UP it opened;
// while the keyboard has it open it waits.
static void read_line(void) {
	uint8_t data[sizeof line];
	const size_t n = line_used;
	if (!n || (setupflow.active && !setupflow.from_host)) {
		return;
	}
	memcpy(data, line, n);
	line_used = 0;
	if (setupflow.active) {
		setupflow_feed(data, n);
		return;
	}
	const size_t used = term_write(&term, data, n);
	if (term.setup_requests != setup_requests) {
		setup_requests = term.setup_requests;
		setupflow_open(true);
		setupflow_feed(data + used, n - used);
	}
}

static void pass(void) {
	read_line();
	const vtkeys_modes_t modes = key_modes();
	vtkeys_tick(&keys, &modes, harness_ms());
	if (setupflow_due()) {
		setupflow_poll();
	}
	if (term.bells != bells) {
		bells = term.bells;
		bell();
	}
	draw_status();
}

static void look(picture_t *picture) {
	picture->hue = shown.colors;
	picture->mono = shown.palette;
}

const harness_program_t terminal_program = {
	.power_on = power_on, .pass = pass, .key = on_key, .host = host_sends, .look = look,
};
