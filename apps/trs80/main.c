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
// Its settings (model4.h) are its own record in flash; until one is saved the
// Display, Colors and Blank after are the terminal's. The serial line and the
// printer's target are the terminal's settings.
#include <stdio.h>

#include "pico/stdlib.h"

#include "board.h"
#include "crash.h"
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
#include "video.h"

#define COLS 80
#define STATUS_ROW SHELL_STATUS_ROW
#define ROWS_STATUS (1u << STATUS_ROW)
#define ROWS(top, n) (((1u << ((top) + (n))) - 1) & ~((1u << (top)) - 1))

static uint8_t ram[BOARD_TRS80_RAM_KB * 1024];
static screen_t screen;
static video_guest_t guest;
static system_start_t start;
static bool running; // the machine has started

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
	if (model4_settings[MODEL4_STATUS] == SETTINGS_STATUS_DEBUG) {
		snprintf(text + n, sizeof text - (unsigned)n, "  core 1 %u%%  late %lu  stack %u/%u", pct,
			(unsigned long)st.late, stackwatch_used(), stackwatch_size());
	}
	screen_clear_line(&screen, STATUS_ROW, PALETTE_BACKGROUND, PALETTE_TEXT);
	screen_puts(&screen, 0, STATUS_ROW, text, PALETTE_BACKGROUND, PALETTE_TEXT);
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

// The board's share: the palette of the text over the picture, and blanking.
static void settings_show(void) {
	start.settings.colors = model4_settings[MODEL4_COLORS];
	system_show_palette(&start.settings);
	shell.box_bg = settings_colors(&start.settings).status_bg;
	system_set_blank_after(model4_settings[MODEL4_BLANK] * 60000u);
}

static void settings_changed(void) {
	settings_show();
	model4_apply(video_height(), raster_row_height());
	serial_glue_apply(model4_settings[MODEL4_SERIAL]);
	status_at = 0;
}

static void display_changed(void) {
	video_set_mode(system_display_mode(model4_settings[MODEL4_DISPLAY])); // takes the picture off
	show_machine();
}

static const optionpanel_program_t options = {
	.title = MODEL4_OPTIONS_TITLE,
	.menu = MODEL4_OPTIONS_MENU,
	.fields = model4_fields,
	.n = MODEL4_SETTINGS,
	.values = model4_settings,
	.display = MODEL4_DISPLAY,
	.changed = settings_changed,
	.set_display = display_changed,
	.save = system_record_store,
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
	.logo = logo_show,
	.logo_end = video_splash_end,
};

// Once both records are read.
static int video_mode_wanted(void) {
	model4_settings_check(&start.settings);
	return (int)system_display_mode(model4_settings[MODEL4_DISPLAY]);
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
		.serial = system_serial, .modem = system_modem}, &start);
	settings_show();
	serial_glue_init(&start.settings);
	serial_glue_apply(model4_settings[MODEL4_SERIAL]);

	screen_init(&screen, COLS, PALETTE_TEXT, PALETTE_BACKGROUND);
	crash_set_display(&screen, STATUS_ROW, PALETTE_BACKGROUND, PALETTE_TEXT); // reversed, as the status line
	drives_init(&model4_disks);
	shell.previous_crash = start.previous_crash;
	shell_init(&shell, &shell_board);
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
