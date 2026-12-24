// demobox (bd c0e.10.3): the demo machine (demobox.h) in the platform's
// shell, the first program with an emulated machine outside the terminal,
// for development: the shell's card, ROM screen and set-up (demobox_bios:
// the Storage tab, the reset and cold boot on the Machine tab, bd o62.12.1) on
// a board. The machine's picture has the text rows above the status line;
// set-up is text rows over it, as in gfxtest.
//
// The status line has the ROM loaded, core 1's longest line and the lines
// it was late for, what the audio takes of core 0 (with a DAC), and how much
// of core 0's stack was ever used: loading a ROM and formatting a card go
// deep, and its 2 KB (4 KB before it meets anything) are watched here.
#include <stdio.h>

#include "pico/stdlib.h"

#include "audio.h"
#include "bell.h"
#include "bios_board.h"
#include "bios_store.h"
#include "crash.h"
#include "demobox.h"
#include "diskcard.h"
#include "gfx.h"
#include "palette.h"
#include "screen.h"
#include "settings.h"
#include "shell_board.h"
#include "stackwatch.h"
#include "system.h"
#include "textrows.h"
#include "usbkbd.h"
#include "video.h"

#define COLS 80
#define STATUS_ROW SHELL_STATUS_ROW
#define ROWS_STATUS (1u << STATUS_ROW)
#define ROWS(top, n) (((1u << ((top) + (n))) - 1) & ~((1u << (top)) - 1))

static screen_t screen = {.lines = SCREEN_LINES};
static video_guest_t guest;
static bool running; // the machine has started
static video_mode_t shown_mode; // the mode the machine's picture was made for

// ---- the status line

static uint32_t status_at;
static uint32_t status_last, audio_last; // ms, us of audio, when it was drawn

static void draw_status(uint32_t now) {
	if ((int32_t)(now - status_at) < 0) {
		return;
	}
	status_at = now + 500;
	video_stats_t st = video_stats(); // the worst line since the last call
	unsigned pct = st.cycles_budget ? st.max_line_cycles * 100u / st.cycles_budget : 0;
	uint32_t audio = audio_busy_us(), ms = now - status_last;
	unsigned per_mille = ms ? (audio - audio_last) / ms : 0; // us a ms
	status_last = now;
	audio_last = audio;
	char sound[24] = "";
	if (bell_present()) {
		snprintf(sound, sizeof sound, "  sound %u.%u%%", per_mille / 10, per_mille % 10);
	}
	const rom_report_t *rom = &romslots_state(0)->report;
	char text[COLS + 1];
	snprintf(text, sizeof text, " %s (%s)  core 1 %u%%  late %lu%s  stack %u/%u", rom->rom ? rom->rom->name : "ROM not known",
		rom->file, pct, (unsigned long)st.late, sound, stackwatch_used(),
		stackwatch_size());
	screen_clear_line(&screen, STATUS_ROW, PALETTE_BACKGROUND, PALETTE_TEXT);
	screen_puts(&screen, 0, STATUS_ROW, text, PALETTE_BACKGROUND, PALETTE_TEXT);
}

// ---- the machine in the shell

static uint64_t clock_us(void) {
	return time_us_64();
}

// The machine's picture for the video mode in use (again after set-up
// changes the mode, which takes it off the screen).
static void show_machine(void) {
	shown_mode = video_mode();
	guest = (video_guest_t){.line = gfx_cells_line,
		.ctx = demobox_video(video_width(), video_height(), text_row_height())};
	video_set_text_rows(ROWS_STATUS);
	video_set_guest(&guest);
	status_at = 0;
}

static void machine_start(void) {
	demobox_start(clock_us);
	audio_attach_speaker(demobox_speaker());
	show_machine();
	running = true;
}

static void machine_cover(unsigned top, unsigned rows) {
	video_set_text_rows(ROWS_STATUS | ROWS(top, rows));
}

static void machine_uncover(void) {
	video_set_text_rows(ROWS_STATUS);
}

static shell_config_t shell = {
	.screen = &screen,
	.title = "demobox: a made-up machine on " DVT_BOARD,
	.starts_now = "Any other key starts the machine now.",
	.countdown = "The machine starts in %u s.",
	.guest_key = demobox_key,
	.guest_start = machine_start,
	.cover = machine_cover,
	.uncover = machine_uncover,
	.machine = &demobox_machine,
	.bios = &demobox_bios,
};

static system_start_t start;

// Set-up changed something: a new video mode took the picture off.
static void setup_changed(void) {
	status_at = 0;
	if (running && video_mode() != shown_mode) {
		show_machine();
	}
}

// Its settings are the store's platform sections, every firmware's (bd
// o62.12.1); with nothing saved, set-up opens before the machine starts.
static system_bios_t bios_program = {
	.settings = &start.settings,
	.moved = BIOS_MOVED_PLATFORM,
	.changed = setup_changed,
	.log_fs = NULL, // set in main: the shell's card
};

// A key while the screen is blanked only wakes it.
static void on_usb_key(void *ctx, const key_event_t *ev) {
	if (!ev->down || !system_wake()) {
		shell_usb_key(ctx, ev);
	}
}

int main(void) {
	stackwatch_paint();
	system_start(&(system_config_t){.name = "demobox", .sound = system_sound, .rtc = system_rtc,
		.bios = &demobox_bios, .bios_moved = BIOS_MOVED_PLATFORM}, &start);
	system_show_palette(&start.settings);

	screen_init(&screen, COLS, PALETTE_TEXT, PALETTE_BACKGROUND);
	crash_set_display(&screen, STATUS_ROW, PALETTE_BACKGROUND, PALETTE_TEXT); // reversed, as the status line
	system_need_psram(&screen);
	drives_init(&demobox_disks);
	shell.previous_crash = start.previous_crash;
	shell.bios_unsaved = !start.bios_saved; // nothing saved: set-up first
	shell.box_bg = settings_colors(&start.settings).status_bg;
	shell.box_fg = settings_colors(&start.settings).status_fg;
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
		shell_mode_t mode = shell_poll();
		if (mode == SHELL_GUEST) {
			demobox_run(10000);
		}
		if (running && mode != SHELL_ROMS) { // that screen has its own
			draw_status(to_ms_since_boot(get_absolute_time()));
		}
		video_update(&screen);
	}
}
