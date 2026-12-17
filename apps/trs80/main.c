// trs80 (bd k3o.6): a TRS-80 Model 4 (src/trs80, model4.h) in the platform's
// shell, with its disks, its ROMs from the card, and the board's serial line
// as its RS-232 port or its printer (serial_glue.c).
//
// At the start the terminal's logo (bd k3o.23), tinted by the Colors
// setting, then the shell's start screen.
//
// The picture has the text rows above the status line, or, with that hidden
// and in the modes of 480 lines, all of them: the status line then shows only
// with the menu. It has the ROM, the text mode and the speed, and what the
// printer is doing; as a debug line
// core 1's longest line and the lines it was late for, and how much of core
// 0's stack was ever used.
//
// Its settings are in set-up (model4_bios.c, the menu's B; bd o62.8): the
// platform's widgets (Display, Clock & Sound, Diagnostics, Storage) and its
// own, kept in the settings store every firmware shares; with nothing saved
// there, set-up opens before the machine starts. What has not moved there
// yet (bd o62.8.4): the Serial port's use, in its own old record, and the
// serial line, the printer and the WiFi modem's network, the terminal's old
// record: P's panel (model4_serial.c) and N's (the WiFi modem's, wifimodem.h,
// on WIFI_MODEM boards) change them, and the menu's save keeps them.
#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"

#include "bios_board.h"
#include "bios_store.h"
#include "bios_widgets.h"
#include "board.h"
#include "crash.h"
#include "diskcard.h"
#include "gfx.h"
#include "model4.h"
#include "nvflash.h"
#include "palette.h"
#include "raster.h"
#include "screen.h"
#include "serial_glue.h"
#include "settings.h"
#include "shell_board.h"
#include "splash.h"
#include "stackwatch.h"
#include "system.h"
#include "trs80.h"
#include "trs80_picture.h"
#include "usbkbd.h"
#include "usbmsc.h"
#include "video.h"
#include "wifimodem.h"
#if WIFI_MODEM
#include "modempanel.h"
#endif

#define COLS 80
#define STATUS_ROW SHELL_STATUS_ROW
#define ROWS_STATUS (1u << STATUS_ROW)
#define ROWS(top, n) (((1u << ((top) + (n))) - 1) & ~((1u << (top)) - 1))

static uint8_t ram[BOARD_TRS80_RAM_KB * 1024];
static screen_t screen;
static video_guest_t guest;
static system_start_t start;
static bool running; // the machine has started
// The terminal's settings, the platform's: in use (as edited), and as saved;
// the Serial port setting as saved, as V's panel does not have it.
static settings_t terminal, terminal_saved;
static uint8_t serial_saved;
static video_mode_t shown_mode; // the mode the machine's picture was made for

// ---- the status line

static uint32_t status_at;

static void draw_status(uint32_t now) {
	if ((int32_t)(now - status_at) < 0) {
		return;
	}
	status_at = now + 500;
	video_stats_t st = video_stats(); // the worst line since the last call
	unsigned pct = st.cycles_budget ? st.max_line_cycles * 100u / st.cycles_budget : 0;
	char machine[48], text[COLS + 1];
	model4_status(machine, sizeof machine);
	const char *printer = serial_glue_status();
	int n = snprintf(text, sizeof text, " %s%s%s", machine, printer ? "  " : "", printer ? printer : "");
	char clock[DATETIME_CLOCK_MAX + 1];
	unsigned clock_cols = 0;
	if (bios_display.status_line == SETTINGS_STATUS_DEBUG) {
		snprintf(text + n, sizeof text - (unsigned)n, "  core 1 %u%%  late %lu  stack %u/%u", pct,
			(unsigned long)st.late, stackwatch_used(), stackwatch_size());
	} else {
		clock_cols = system_status_clock(clock); // at the right, a space after it
		if (clock_cols && (unsigned)n > COLS - clock_cols - 2) {
			text[COLS - clock_cols - 2] = '\0';
		}
	}
	screen_clear_line(&screen, STATUS_ROW, PALETTE_BACKGROUND, PALETTE_TEXT);
	screen_puts(&screen, 0, STATUS_ROW, text, PALETTE_BACKGROUND, PALETTE_TEXT);
	if (clock_cols) {
		screen_puts(&screen, COLS - clock_cols - 1, STATUS_ROW, clock, PALETTE_BACKGROUND, PALETTE_TEXT);
	}
}

// ---- the machine in the shell

static bool status_shown(void) {
	return model4_status_shown(video_height(), raster_row_height());
}

static uint64_t clock_us(void) {
	return time_us_64();
}

static void machine_uncover(void) {
	video_set_text_rows(status_shown() ? ROWS_STATUS : 0);
}

static void machine_cover(unsigned top, unsigned rows) {
	status_at = 0;
	video_set_text_rows(ROWS_STATUS | ROWS(top, rows));
}

// Its picture in the output there is; no guest is shown.
static void show_machine(void) {
	shown_mode = video_mode();
	model4_apply(video_height(), raster_row_height());
	guest = (video_guest_t){.frame = trs80_picture_frame, .line = gfx_cells_line,
		.ctx = trs80_picture_init(video_width(), video_height())};
	video_set_guest(&guest);
	status_at = 0;
}

static shell_config_t shell;

static void machine_start(void) {
	model4_start(clock_us, ram, BOARD_TRS80_RAM_KB, &serial_glue_io);
	machine_uncover();
	show_machine();
	running = true;
}

// ---- the settings

static const system_record_t saved_record = {.pair = NVFLASH_PAIR_TRS80,
	.kind = {.magic = {'T', 'R', 'S', '8'}, .version = 1}, .data = model4_settings, .len = sizeof model4_settings};

// The board's share: the palette of the text over the picture (set-up's
// Colors and Palette, the platform's: start.settings, kept in step by
// bios_board.c).
static void settings_show(void) {
	system_show_palette(&start.settings);
	shell.box_bg = settings_colors(&start.settings).status_bg;
	shell.box_fg = settings_colors(&start.settings).status_fg;
}

static void settings_changed(void) {
	settings_show();
	model4_apply(video_height(), raster_row_height());
	serial_glue_apply(model4_settings[MODEL4_SERIAL]);
	status_at = 0;
}

// Set-up changed something (bios_board.h's changed, model4_bios_changed): in
// use at once; a new video mode takes the picture off, so it is put back.
static void setup_changed(void) {
	settings_changed();
	if (running && video_mode() != shown_mode) {
		show_machine();
	}
}

static bool status_debug(uint8_t debug) {
	return debug == SETTINGS_STATUS_DEBUG; // its timing; it has no USB or serial lines of its own
}

static system_bios_t bios_program = {
	.settings = &start.settings,
	.moved = BIOS_MOVED_PLATFORM,
	.changed = setup_changed,
	.status_debug = status_debug,
	.print_job = serial_glue_print_job,
	.log_fs = NULL, // set in main: the shell's card
};

// The platform's settings and the Serial port, which V's panel has not.
static bool platform_changed(void) {
	return memcmp(&terminal, &terminal_saved, sizeof terminal) != 0 || model4_settings[MODEL4_SERIAL] != serial_saved;
}

// As saved again (the menu left without saving); the shell then calls
// settings_changed.
static void platform_put_back(void) {
	terminal = terminal_saved;
	model4_settings[MODEL4_SERIAL] = serial_saved;
	wifimodem_unsaved(&terminal_saved); // a network joined but not saved: the saved one again
}

// The menu's F10 or S: the TRS-80's record, and the terminal's where the
// platform's settings changed. A new Port takes the board's start (the
// modem's start-up), as in the terminal: it restarts.
static bool settings_save(void) {
	if (!system_record_store()) {
		return false;
	}
	serial_saved = model4_settings[MODEL4_SERIAL];
	if (memcmp(&terminal, &terminal_saved, sizeof terminal) == 0) {
		return true;
	}
	if (!system_settings_store(&terminal)) {
		return false;
	}
	const bool port = terminal.port != terminal_saved.port;
	terminal_saved = terminal;
	if (port) {
		diskcard_unmount(); // the disks written back first
		shell_board.restart();
	}
	return true;
}

// ---- P: the serial port and printer; N: the WiFi modem

static uint8_t box_bg(void) {
	return shell.box_bg;
}

static const model4_serial_program_t serial_program = {
	.platform = &terminal, .changed = settings_changed, .last_job = serial_glue_last_job, .box_bg = box_bg,
};

#if WIFI_MODEM
static void modem_open(void) {
	wifimodem_panel_open(&terminal);
}

static bool saved(void) {
	return !platform_changed();
}

static shell_panel_action_t modem_action(int action) {
	if (action == MODEMPANEL_CANCEL) {
		return SHELL_PANEL_CLOSE;
	}
	if (action != MODEMPANEL_NONE && action != MODEMPANEL_REDRAW) {
		wifimodem_panel_run(action, &terminal, saved);
	}
	return action == MODEMPANEL_NONE ? SHELL_PANEL_NONE : SHELL_PANEL_REDRAW;
}

static shell_panel_action_t modem_input(uint8_t c, uint32_t now) {
	return modem_action(wifimodem_panel_input(c, now));
}

static shell_panel_action_t modem_tick(uint32_t now) {
	return modem_action(wifimodem_panel_tick(now));
}

static void modem_draw(screen_t *s, unsigned top) {
	wifimodem_panel_draw(s, top, PALETTE_TEXT, PALETTE_BACKGROUND, shell.box_bg);
}
#endif

#if WIFI_MODEM
static const shell_panel_t modem_panel = {.letter = 'n', .line = " N  the WiFi modem: its network, a reset, its firmware",
	.rows = MODEMPANEL_ROWS, .open = modem_open, .input = modem_input, .tick = modem_tick, .draw = modem_draw};
#endif

static const shell_panel_t *const panels[] = {
	&model4_serial_panel,
#if WIFI_MODEM
	&modem_panel,
#endif
};

// ZIMODEM.ZMI for the modem's firmware: the card is the shell's, mounted
// while the machine runs; else a USB stick.
static bool files_mount(char *info, size_t n) {
	if (diskcard_mounted() || diskcard_mount()) {
		return true;
	}
	snprintf(info, n, "no SD card");
	return false;
}

static void files_unmount(void) {
}

static bool files_stick(void) {
	return usbmsc_status().mounted;
}

static const wifimodem_files_t modem_files = {.mount = files_mount, .unmount = files_unmount, .stick = files_stick};

static const optionpanel_program_t options = {
	.title = MODEL4_OPTIONS_TITLE,
	.menu = MODEL4_OPTIONS_MENU,
	.fields = model4_fields,
	.n = MODEL4_OPTIONS,
	.values = model4_settings,
	.display = MODEL4_SETTINGS, // none: the Display is set-up's
	.changed = settings_changed,
	.save = settings_save,
};

// The logo, as the terminal's: the Colors setting's hue (white keeps its own,
// the mono palette shows it gray). Not in the modes of 480 lines.
static bool logo_show(void) {
	const splash_tint_t tint = splash_tint(&splash_logo, settings_colors(&start.settings).logo_fg,
		start.settings.palette);
	return video_splash(&splash_logo, &tint);
}

static shell_config_t shell = {
	.screen = &screen,
	.title = "trs80: a TRS-80 Model 4 on " DVT_BOARD,
	.menu_title = "TRS-80 menu",
	.menu_note = " The machine stands still while this is open.",
	.starts_now = "Any other key starts the machine now. Then F12 is the menu, F11 the reset button.",
	.countdown = "The machine starts in %u s.",
	.guest_key = trs80_key,
	.guest_start = machine_start,
	.cover = machine_cover,
	.uncover = machine_uncover,
	.machine = &model4_machine,
	.options = &options,
	.page = &model4_keys_page,
	.panels = panels,
	.n_panels = sizeof panels / sizeof panels[0],
	.changed = platform_changed,
	.put_back = platform_put_back,
	.logo = logo_show,
	.logo_end = video_splash_end,
	.bios = &model4_bios,
	.bios_in_menu = true, // B, beside what has not moved yet (bd o62.8)
};

// Once the records are read: the Display setting's mode, as it can use it.
static int video_mode_wanted(void) {
	model4_settings_check();
	return (int)system_display_mode(model4_display(start.settings.display));
}

// A key while the screen is blanked only wakes it.
static void on_usb_key(void *ctx, const key_event_t *ev) {
	if (!ev->down || !system_wake()) {
		shell_usb_key(ctx, ev);
	}
}

int main(void) {
	stackwatch_paint();
	system_start(&(system_config_t){.name = "trs80", .record = &saved_record, .video_mode = video_mode_wanted,
		.serial = system_serial, .modem = system_modem, .rtc = system_rtc, .bios = &model4_bios,
		.bios_moved = BIOS_MOVED_PLATFORM}, &start);
	model4_bios_changed = setup_changed;
	terminal = terminal_saved = start.settings;
	serial_saved = model4_settings[MODEL4_SERIAL];
	settings_show();
	serial_glue_init(&terminal);
	serial_glue_apply(model4_settings[MODEL4_SERIAL]);
	model4_serial_init(&serial_program);
	wifimodem_start(&terminal, true, &modem_files); // Hayes's echo and codes, for the machine's programs

	screen_init(&screen, COLS, PALETTE_TEXT, PALETTE_BACKGROUND);
	crash_set_display(&screen, STATUS_ROW, PALETTE_BACKGROUND, PALETTE_TEXT); // reversed, as the status line
	drives_init(&model4_disks);
	shell.previous_crash = start.previous_crash;
	shell.bios_unsaved = !start.bios_saved; // nothing saved: set-up first
	static shell_platform_t board;
	board = shell_board;
	board.bios = &system_bios_board;
	bios_program.log_fs = diskcard_fs(); // mounted by the shell, for its disks
	system_bios_init(&bios_program);
	shell_init(&shell, &board);
	usbkbd_init(on_usb_key, NULL);
	video_start(&screen);

	for (;;) {
		usbkbd_poll();
		system_poll(); // the hang check, a USB stick coming or going, the LED
		if (crash_redraw_status()) {
			status_at = 0; // a hang report was over the status line
		}
		serial_glue_poll();
		shell_mode_t mode = shell_poll();
		if (mode == SHELL_GUEST) {
			trs80_run(10000);
		} else {
			system_keep_lit();
		}
		if (running && mode != SHELL_ROMS) { // that screen has its own
			trs80_picture_update(); // a reset from the menu too
			draw_status(to_ms_since_boot(get_absolute_time()));
		}
		video_update(&screen);
	}
}
