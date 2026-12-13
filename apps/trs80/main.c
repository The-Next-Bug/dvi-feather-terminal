// trs80 (bd k3o.6): a TRS-80 Model 4 (src/trs80, model4.h) in the platform's
// shell. So far it starts its ROM's BASIC, in its Model III mode, and has no
// disks, cassette or sound.
//
// The picture has the text rows above the status line, or in the modes of
// 480 lines all of them: the status line then shows only with the menu. It
// has the ROM, the text mode and the speed, core 1's longest line and the
// lines it was late for, and how much of core 0's stack was ever used.
#include <stdio.h>

#include "pico/stdlib.h"

#include "board.h"
#include "crash.h"
#include "gfx.h"
#include "model4.h"
#include "palette.h"
#include "raster.h"
#include "screen.h"
#include "settings.h"
#include "shell_board.h"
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
	snprintf(text, sizeof text, " %s  core 1 %u%%  late %lu  stack %u/%u", machine, pct, (unsigned long)st.late,
		stackwatch_used(), stackwatch_size());
	screen_clear_line(&screen, STATUS_ROW, PALETTE_BACKGROUND, PALETTE_TEXT);
	screen_puts(&screen, 0, STATUS_ROW, text, PALETTE_BACKGROUND, PALETTE_TEXT);
}

// ---- the machine in the shell

static bool status_shown(void) {
	return trs80_picture_status(video_height(), raster_row_height());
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

static void machine_start(void) {
	model4_start(clock_us, ram, BOARD_TRS80_RAM_KB);
	guest = (video_guest_t){.frame = trs80_picture_frame, .line = gfx_cells_line,
		.ctx = trs80_picture_init(video_width(), video_height(), status_shown() ? raster_row_height() : 0)};
	machine_uncover();
	video_set_guest(&guest);
	status_at = 0;
	running = true;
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
};

// The Display setting's mode, but 720x400 has no room for 80x24's 480 lines.
static int video_mode_wanted(void) {
	return start.settings.display == SETTINGS_DISPLAY_720X400 ? (int)VIDEO_MODE_720X480 : -1;
}

int main(void) {
	stackwatch_paint();
	// The terminal's saved Display, Colors and Palette; nothing is saved here.
	system_start(&(system_config_t){.name = "trs80", .video_mode = video_mode_wanted}, &start);
	system_show_palette(&start.settings);

	screen_init(&screen, COLS, PALETTE_TEXT, PALETTE_BACKGROUND);
	crash_set_display(&screen, STATUS_ROW, PALETTE_BACKGROUND, PALETTE_TEXT); // reversed, as the status line
	drives_init(&model4_disks);
	shell.previous_crash = start.previous_crash;
	shell.box_bg = settings_colors(&start.settings).status_bg;
	shell_init(&shell, &shell_board);
	usbkbd_init(shell_usb_key, NULL);
	video_start(&screen);

	for (;;) {
		usbkbd_poll();
		system_poll(); // the hang check, a USB stick coming or going, the LED
		if (crash_redraw_status()) {
			status_at = 0; // a hang report was over the status line
		}
		shell_mode_t mode = shell_poll();
		if (mode == SHELL_GUEST) {
			trs80_run(10000);
		}
		if (running && mode != SHELL_ROMS) { // that screen has its own
			trs80_picture_update(); // a reset from the menu too
			draw_status(to_ms_since_boot(get_absolute_time()));
		}
		video_update(&screen);
	}
}
