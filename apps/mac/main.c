// mac (bd isx.4): the Macintosh LC (src/mac, maclc.h) in the platform's shell, on
// boards with PSRAM: its memory, its ROM and its picture are there. Its ROM
// (MACLC.ROM, Apple's: the user's to provide) and its disks are in /MAC on the
// card. The program is letni-pc's (apps/letni-pc), its stage.c too.
//
// The status line has the speed (millions of instructions a second, over the
// line's half second), the memory, core 1's longest line, the lines shown
// late, and how much of core 0's stack was ever used.
#include <stdio.h>

#include "pico/stdlib.h"

#include "bios_board.h"
#include "bios_store.h"
#include "bios_widgets.h"
#include "board.h"
#include "crash.h"
#include "diskcard.h"
#include "dvt_macros.h"
#include "extram.h"
#include "gfx.h"
#include "line_glue.h"
#include "mac.h"
#include "maclc.h"
#include "palette.h"
#include "rtc.h"
#include "screen.h"
#include "settings.h"
#include "shell_board.h"
#include "stackwatch.h"
#include "stage.h"
#include "statusfields.h"
#include "system.h"
#include "textrows.h"
#include "usbkbd.h"
#include "usbmouse.h"
#include "video.h"

#define COLS 80
#define STATUS_ROW SHELL_STATUS_ROW
#define ROWS_STATUS (1u << STATUS_ROW)

// The shell's text: its cells are in the PSRAM.
static screen_line_t screen_lines[SCREEN_ROWS] DVT_PSRAM_BSS(main);
static screen_t screen = {.lines = screen_lines};
static bool covered; // set-up, or the ROMs' screen, is over the guest
static video_guest_t guest;
static bool running; // the machine has started
static video_mode_t shown_mode; // the mode the machine's picture was made for
static bool shown_status;       // and whether with the status line under it

// The status line, unless set-up's Display tab hides it: then the row is
// the picture's.
static bool status_wanted(void) {
	return bios_display.status_line != 0;
}

static void show_text_rows(void) {
	video_set_text_rows(status_wanted() ? ROWS_STATUS : 0);
}

// Under set-up the last row is text even with the status line hidden: blank.
static void hide_status(void) {
	if (covered && !status_wanted()) {
		screen_clear_line(&screen, STATUS_ROW, PALETTE_TEXT, PALETTE_BACKGROUND);
	}
}

// ---- the status line

static unsigned kips; // thousands of instructions a second

static void field_speed(void) {
	char text[32];
	snprintf(text, sizeof text, "%u.%02u MIPS%s", kips / 1000, kips % 1000 / 10, mac_halted() ? " (halted)" : "");
	statusline_put(text, false);
}

static void field_memory(void) {
	char text[16];
	snprintf(text, sizeof text, "%lu KB", (unsigned long)(maclc_ram_size() >> 10));
	statusline_put(text, false);
}

static void field_line(void) {
	const char *line = line_glue_status();
	statusline_put(line ? line : "", false);
}

static bool debug_on(void) {
	return bios_display.status_line == SETTINGS_STATUS_DEBUG;
}

static statusline_field_t *const *status_fields(void) {
	static statusline_field_t *const normal[] = {statusline_drives, statusline_usb, field_speed, field_memory,
		field_line, NULL};
	static statusline_field_t *const debug[] = {statusline_drives, statusline_usb, field_speed,
		system_status_video, field_line, NULL};
	return !status_wanted() ? NULL : debug_on() ? debug : normal;
}

static void status_measure(uint32_t now) {
	static uint32_t last;
	static uint64_t instructions;
	const uint64_t n = mac_instructions();
	const uint32_t ms = now - last;
	kips = ms ? (unsigned)((n - instructions) / ms) : 0;
	last = now;
	instructions = n;
	system_status_measure(stage_late()); // and the lines not fetched in time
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

static uint64_t clock_us(void) {
	return time_us_64();
}

// The machine's picture for the video mode in use (again after set-up
// changes the mode, which takes it off the screen, or the status line).
static void show_machine(void) {
	shown_mode = video_mode();
	shown_status = status_wanted();
	gfx_vga_t *picture = maclc_video(video_width(), video_height(), shown_status ? text_row_height() : 0);
	guest = (video_guest_t){.line = stage_line, .ctx = picture};
	show_text_rows();
	stage_on(picture);
	video_set_guest(&guest);
	statusline_redraw();
}

static void machine_start(void) {
	line_glue_apply(); // the settings are all there now
	maclc_start(clock_us, rtc_now);
	show_machine();
	running = true;
}

static void machine_cover(unsigned top, unsigned rows) {
	(void)top;
	(void)rows; // always all but the status line's: the picture goes altogether
	if (covered) {
		return; // set-up from the ROMs' screen, or that after set-up
	}
	covered = true;
	video_set_guest(NULL);
	stage_off();
	hide_status();
}

static void machine_uncover(void) {
	if (!covered) {
		return;
	}
	covered = false;
	show_machine();
}

static void setup_closed(void);
static system_start_t start;

static shell_config_t shell = {
	.screen = &screen,
	.title = "mac: a Macintosh LC on " DVT_BOARD,
	.starts_now = "Any other key starts the machine now.",
	.countdown = "The machine starts in %u s.",
	.guest_key = maclc_key,
	.escape = &maclc_escape,
	.guest_start = machine_start,
	.cover = machine_cover,
	.uncover = machine_uncover,
	.machine = &maclc_machine,
	.bios = &maclc_bios,
	.bios_closed = setup_closed,
};


// Set-up changed something: a new video mode took the picture off, or the
// status line came or went.
static void setup_changed(void) {
	line_glue_apply();
	statusline_redraw();
	hide_status();
	if (running && !covered && (video_mode() != shown_mode || status_wanted() != shown_status)) {
		show_machine();
	}
}

// Set-up closed: the line as it has it now, saved or put back, in use.
static void setup_closed(void) {
	bios_store_to_settings(&start.settings, BIOS_MOVED_LINE);
	line_glue_apply();
}

static bool status_debug(uint8_t debug) {
	return debug == SETTINGS_STATUS_DEBUG; // the figures; no USB or serial lines
}

static system_bios_t bios_program = {
	.settings = &start.settings,
	.moved = BIOS_MOVED_PLATFORM | BIOS_MOVED_LINE,
	.changed = setup_changed,
	.status_debug = status_debug,
	.log_fs = NULL, // set in main: the shell's card
};

// A key while the screen is blanked only wakes it.
static void on_usb_key(void *ctx, const key_event_t *ev) {
	if (!ev->down || !system_wake()) {
		shell_usb_key(ctx, ev);
	}
}

// The mouse, while the machine has the keys: it wakes the screen as they do.
static void on_usb_mouse(void *ctx, const mouse_event_t *ev) {
	if (running && !system_wake()) {
		maclc_mouse(ctx, ev);
	}
}

// The PSRAM: the picture's memory, the ROM, then the Mac's RAM.
static void take_memory(void) {
	uint8_t *vram = extram_take(MAC_VRAM_SIZE);
	uint8_t *rom = extram_take(MAC_ROM_SIZE);
	const size_t left = extram_left();
	const uint32_t ram_size = left >= MACLC_RAM_MAX ? MACLC_RAM_MAX : left >= MACLC_RAM_MIN ? MACLC_RAM_MIN : 0;
	uint8_t *ram = ram_size ? extram_take(ram_size) : NULL;
	if (!vram || !rom || !ram) {
		panic("mac needs 8 MB of PSRAM");
	}
	maclc_memory(ram, ram_size, rom, stage_init(vram, MAC_VRAM_SIZE));
}

int main(void) {
	stackwatch_paint();
	system_start(&(system_config_t){.name = "mac", .serial = system_serial, .modem = system_modem,
		.rtc = system_rtc, .bios = &maclc_bios, .bios_moved = BIOS_MOVED_PLATFORM | BIOS_MOVED_LINE}, &start);
	system_show_palette(&start.settings);
	line_glue_init(&start.settings);
	maclc_serial(&line_glue_port);
	maclc_localtalk(&line_glue_localtalk);

	if (!extram_size()) { // for system_need_psram
		static screen_line_t spare[SCREEN_ROWS];
		screen.lines = spare;
	}
	screen_init(&screen, COLS, PALETTE_TEXT, PALETTE_BACKGROUND);
	crash_set_display(&screen, STATUS_ROW, PALETTE_BACKGROUND, PALETTE_TEXT);
	system_need_psram(&screen);
	take_memory();
	drives_init(&maclc_disks);
	statusline_init(&status_line);
	video_set_idle(stage_idle);
	shell.previous_crash = start.previous_crash;
	shell.bios_unsaved = !start.bios_saved; // nothing saved: set-up first
	shell.box_bg = settings_colors(&start.settings).status_bg;
	shell.box_fg = settings_colors(&start.settings).status_fg;
	static shell_platform_t board;
	board = shell_board;
	board.bios = &system_bios_board;
	bios_program.log_fs = diskcard_fs();
	system_bios_init(&bios_program);
	shell_init(&shell, &board);
	usbmouse_init(on_usb_mouse, NULL); // before the host starts: the mice already attached too
	usbkbd_init(on_usb_key, NULL);
	video_start(&screen);

	for (;;) {
		usbkbd_poll();
		system_poll();
		if (crash_redraw_status()) {
			statusline_redraw();
		}
		line_glue_poll();
		shell_mode_t mode = shell_poll();
		usbmouse_enable(mode == SHELL_GUEST);
		if (mode == SHELL_GUEST) {
			maclc_run(10000);
		}
		if (running && mode != SHELL_ROMS) {
			statusline_poll(to_ms_since_boot(get_absolute_time()));
		}
		video_update(&screen);
	}
}
