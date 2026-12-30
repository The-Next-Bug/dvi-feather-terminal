// trs80 (bd k3o.6): a TRS-80 Model 4 (src/trs80, model4.h) in the platform's
// shell, with its disks, its ROMs from the card, and the board's serial line
// as its RS-232 port or its printer (serial_glue.c).
//
// At the start the terminal's logo (bd k3o.23), tinted by the Colors
// setting, then the shell's start screen.
//
// The picture has the text rows above the status line, or, with that hidden
// and in the modes of 480 lines, all of them: the status line then shows only
// with set-up. It has the ROM, the text mode and the speed, and what the
// printer is doing; as a debug line
// core 1's longest line and the lines it was late for, and how much of core
// 0's stack was ever used.
//
// Its settings are in set-up (model4_bios.c, opened by F12; bd o62.8): the
// platform's widgets (Display, Clock & Sound, the Line, Diagnostics,
// Storage) and its own, kept in the settings store every firmware shares;
// with nothing saved there, set-up opens before the machine starts. The
// Line tab has the serial line, the printer, the WiFi modem's network and
// the line's use, the RS-232 port or the printer (bd o62.8.4).
#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"

#include "audio.h"
#include "bios_board.h"
#include "bios_store.h"
#include "bios_widgets.h"
#include "board.h"
#include "crash.h"
#include "diskcard.h"
#include "gfx.h"
#include "model4.h"
#include "palette.h"
#include "rtc.h"
#include "screen.h"
#include "serial_glue.h"
#include "settings.h"
#include "shell_board.h"
#include "speaker.h"
#include "splash.h"
#include "stackwatch.h"
#include "statusfields.h"
#include "system.h"
#include "textrows.h"
#include "trs80.h"
#include "trs80_picture.h"
#include "usbkbd.h"
#include "usbmsc.h"
#include "video.h"
#include "wifimodem.h"

#define COLS 80
#define STATUS_ROW SHELL_STATUS_ROW
#define ROWS_STATUS (1u << STATUS_ROW)
#define ROWS(top, n) (((1u << ((top) + (n))) - 1) & ~((1u << (top)) - 1))

static uint8_t ram[BOARD_TRS80_RAM_KB * 1024];
static screen_t screen = {.lines = SCREEN_LINES};
static video_guest_t guest;
static system_start_t start;
static bool running; // the machine has started
static video_mode_t shown_mode; // the mode the machine's picture was made for

// ---- the status line

static void field_rom(void) {
	char text[48];
	model4_rom_text(text, sizeof text);
	statusline_put(text, false);
}

static void field_mode(void) {
	char text[32];
	model4_mode_text(text, sizeof text);
	statusline_put(text, false);
}

static void field_printer(void) {
	const char *printer = serial_glue_status();
	statusline_put(printer ? printer : "", false);
}

static bool debug_on(void) {
	return bios_display.status_line == SETTINGS_STATUS_DEBUG;
}

static statusline_field_t *const *status_fields(void) {
	static statusline_field_t *const normal[] = {statusline_drives, statusline_usb, field_rom, field_mode,
		field_printer, NULL};
	static statusline_field_t *const debug[] = {statusline_drives, statusline_usb, field_mode, field_printer,
		system_status_video, NULL};
	return debug_on() ? debug : normal;
}

static void status_measure(uint32_t now) {
	(void)now;
	system_status_measure(0);
}

// The debug figures have the clock's place.
static unsigned status_clock(char text[DATETIME_CLOCK_MAX + 1]) {
	text[0] = '\0';
	return debug_on() ? 0 : system_status_clock(text);
}

static const statusline_config_t status_line = {
	.screen = &screen, .row = STATUS_ROW, .between = "  ", .refresh_ms = 500, .fields = status_fields,
	.measure = status_measure, .clock = status_clock, .usb = system_status_usb,
};

// ---- the machine in the shell

static bool status_shown(void) {
	return model4_status_shown(video_height(), text_row_height());
}

static uint64_t clock_us(void) {
	return time_us_64();
}

static void machine_uncover(void) {
	video_set_text_rows(status_shown() ? ROWS_STATUS : 0);
}

static void machine_cover(unsigned top, unsigned rows) {
	statusline_redraw();
	video_set_text_rows(ROWS_STATUS | ROWS(top, rows));
}

// Its picture in the output there is; no guest is shown.
static void show_machine(void) {
	shown_mode = video_mode();
	model4_apply(video_height(), text_row_height());
	guest = (video_guest_t){.frame = trs80_picture_frame, .line = gfx_cells_line,
		.ctx = trs80_picture_init(video_width(), video_height())};
	video_set_guest(&guest);
	statusline_redraw();
}

static shell_config_t shell;

// The machine's speaker, on a board with a DAC.
static void speaker_start(void) {
#if BOARD_AUDIO_I2S
	static speaker_t speaker;
	speaker_init(&speaker);
	trs80_set_speaker(&speaker);
	audio_attach_speaker(&speaker);
#endif
}

// The board's clock, once its time is real.
static bool wall_clock(uint32_t *secs) {
	*secs = rtc_now();
	return rtc_valid();
}

static void machine_start(void) {
	trs80_set_clock(wall_clock);
	model4_start(clock_us, ram, BOARD_TRS80_RAM_KB, &serial_glue_io);
	machine_uncover();
	show_machine();
	running = true;
}

// ---- the settings

// The board's share: the palette of the text over the picture (set-up's
// Colors and Palette, the platform's: start.settings, kept in step by
// bios_board.c, as are the line's settings serial_glue.c reads).
static void settings_show(void) {
	system_show_palette(&start.settings);
	shell.box_bg = settings_colors(&start.settings).status_bg;
	shell.box_fg = settings_colors(&start.settings).status_fg;
}

static void settings_changed(void) {
	settings_show();
	model4_apply(video_height(), text_row_height());
	serial_glue_apply(model4_printing(), model4_rs232());
	statusline_redraw();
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
	.moved = BIOS_MOVED_PLATFORM | BIOS_MOVED_LINE,
	.changed = setup_changed,
	.status_debug = status_debug,
	.print_job = serial_glue_print_job,
	.log_fs = NULL, // set in main: the shell's card
};

// Set-up closed (shell_config_t's bios_closed): the line as it has it now,
// saved or put back, in use; a new mode or modem restarted the board instead.
static void setup_closed(void) {
	bios_store_to_settings(&start.settings, BIOS_MOVED_LINE);
	settings_changed();
}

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
	.starts_now = "Any other key starts the machine now. Then F12 is set-up, F11 the reset button.",
	.countdown = "The machine starts in %u s.",
	.guest_key = trs80_key,
	.guest_start = machine_start,
	.cover = machine_cover,
	.uncover = machine_uncover,
	.machine = &model4_machine,
	.page = &model4_keys_page,
	.logo = logo_show,
	.logo_end = video_splash_end,
	.bios = &model4_bios,
	.bios_closed = setup_closed,
};

// Once the settings are read: the Display setting's mode, as it can use it.
static int video_mode_wanted(void) {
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
	system_start(&(system_config_t){.name = "trs80", .video_mode = video_mode_wanted,
		.serial = system_serial, .modem = system_modem, .rtc = system_rtc, .sound = system_sound, .bios = &model4_bios,
		.bios_moved = BIOS_MOVED_PLATFORM | BIOS_MOVED_LINE}, &start);
	model4_bios_changed = setup_changed;
	speaker_start();
	settings_show();
	serial_glue_init(&start.settings);
	serial_glue_apply(model4_printing(), model4_rs232());
	wifimodem_start(&start.settings, true, &modem_files); // Hayes's echo and codes, for the machine's programs

	screen_init(&screen, COLS, PALETTE_TEXT, PALETTE_BACKGROUND);
	crash_set_display(&screen, STATUS_ROW, PALETTE_BACKGROUND, PALETTE_TEXT); // reversed, as the status line
	system_need_psram(&screen);
	drives_init(&model4_disks);
	statusline_init(&status_line);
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
			statusline_redraw(); // a hang report was over the status line
		}
		serial_glue_poll();
		shell_mode_t mode = shell_poll();
		if (mode == SHELL_GUEST) {
			trs80_run(10000);
		}
		if (running && mode != SHELL_ROMS) { // that screen has its own
			trs80_picture_update(); // a reset as set-up closed too
			statusline_poll(to_ms_since_boot(get_absolute_time()));
		}
		video_update(&screen);
	}
}
