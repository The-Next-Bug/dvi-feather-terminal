// demobox (bd c0e.10.3): the demo machine (demobox.h) in the platform's
// shell, the first program with an emulated machine outside the terminal,
// for development: the shell's disks, reset, cold boot and ROM screen on a
// board. The machine's picture has the text rows above the status line; the
// shell's menu and panels are text rows over it, as in gfxtest.
//
// The status line has the ROM loaded, core 1's longest line and the lines
// it was late for, what the audio takes of core 0 (with a DAC), and how much
// of core 0's stack was ever used: loading a ROM and formatting a card go
// deep, and its 2 KB (4 KB before it meets anything) are watched here.
#include <stdio.h>

#include "pico/stdlib.h"

#include "audio.h"
#include "bell.h"
#include "crash.h"
#include "demobox.h"
#include "gfx.h"
#include "palette.h"
#include "raster.h"
#include "screen.h"
#include "settings.h"
#include "shell_board.h"
#include "system.h"
#include "usbkbd.h"
#include "video.h"

#define COLS 80
#define STATUS_ROW SHELL_STATUS_ROW
#define ROWS_STATUS (1u << STATUS_ROW)
#define ROWS(top, n) (((1u << ((top) + (n))) - 1) & ~((1u << (top)) - 1))

static screen_t screen;
static video_guest_t guest;
static bool running; // the machine has started

// ---- core 0's stack: painted at the start, looked at for the status line

#define STACK_PAINT 0x5ac3a55au
extern uint32_t __scratch_y_end__[], __StackTop[]; // the linker's: free memory, the stack's top

static void __attribute__((noinline)) stack_paint(void) {
	uint32_t *end = (uint32_t *)__builtin_frame_address(0) - 32; // below this function's own use
	for (volatile uint32_t *p = __scratch_y_end__; p < end; ++p) {
		*p = STACK_PAINT;
	}
}

static unsigned stack_used(void) {
	const uint32_t *p = __scratch_y_end__;
	while (p < __StackTop && *p == STACK_PAINT) {
		++p;
	}
	return (unsigned)((uintptr_t)__StackTop - (uintptr_t)p);
}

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
		rom->file, pct, (unsigned long)st.late, sound, stack_used(),
		(unsigned)((uintptr_t)__StackTop - (uintptr_t)__scratch_y_end__));
	screen_clear_line(&screen, STATUS_ROW, PALETTE_BACKGROUND, PALETTE_TEXT);
	screen_puts(&screen, 0, STATUS_ROW, text, PALETTE_BACKGROUND, PALETTE_TEXT);
}

// ---- the machine in the shell

static uint64_t clock_us(void) {
	return time_us_64();
}

static void machine_start(void) {
	demobox_start(clock_us);
	audio_attach_speaker(demobox_speaker());
	guest = (video_guest_t){.line = gfx_cells_line,
		.ctx = demobox_video(video_width(), video_height(), raster_row_height())};
	video_set_text_rows(ROWS_STATUS);
	video_set_guest(&guest);
	status_at = 0;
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
	.menu_title = "demobox menu",
	.menu_note = " The machine stands still while this is open.",
	.starts_now = "Any other key starts the machine now.",
	.countdown = "The machine starts in %u s.",
	.guest_key = demobox_key,
	.guest_start = machine_start,
	.cover = machine_cover,
	.uncover = machine_uncover,
	.machine = &demobox_machine,
};

int main(void) {
	stack_paint();
	// The terminal's saved Display, Colors and Palette; nothing is saved here.
	system_start_t start;
	system_start(&(system_config_t){.name = "demobox", .sound = system_sound}, &start);
	system_show_palette(&start.settings);

	screen_init(&screen, COLS, PALETTE_TEXT, PALETTE_BACKGROUND);
	crash_set_display(&screen, STATUS_ROW, PALETTE_BACKGROUND, PALETTE_TEXT); // reversed, as the status line
	drives_init(&demobox_disks);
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
			demobox_run(10000);
		}
		if (running && mode != SHELL_ROMS) { // that screen has its own
			draw_status(to_ms_since_boot(get_absolute_time()));
		}
		video_update(&screen);
	}
}
