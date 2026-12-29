// mactrial (bd isx.1): Musashi's 68000 and 68020 timed on a board, before a
// Mac is built on them. Six 68k programs (m68k_bench.h) run for a second
// each, on the 68020 and then the 68000, over and over, with the Mac's RAM in
// the PSRAM and the picture, 640x480 of 256 colors, coming from there too.
//
// The rows under it have each CPU's last whole round: millions of instructions
// a second in each program and the harmonic mean (equal numbers of each); then
// where the opcodes' table is, core 1's longest line, lines it drew late, and
// the picture's ring (stage.h's stage_text, a round's; hold: us of its 6 s).
// "!" after a figure: the program computed something wrong.
#include <stdio.h>
#include <string.h>

#include "hardware/timer.h"
#include "pico/stdlib.h"

#include "bios_board.h"
#include "bios_store.h"
#include "bios_widgets.h"
#include "crash.h"
#include "dvt_macros.h"
#include "extram.h"
#include "gfx.h"
#include "m68k_bench.h"
#include "machine_tag.h"
#include "palette.h"
#include "screen.h"
#include "settings.h"
#include "shell_board.h"
#include "stage.h"
#include "system.h"
#include "textrows.h"
#include "usbkbd.h"
#include "video.h"

#define COLS 80
#define STATUS_ROW SHELL_STATUS_ROW
#define REPORT_ROWS 3u
#define REPORT_TOP (STATUS_ROW + 1u - REPORT_ROWS)
#define PICTURE_W 640u
#define PICTURE_H 480u
#define PROGRAM_US 1000000u
#define SLICE_CYCLES 20000

static screen_line_t screen_lines[SCREEN_ROWS] DVT_PSRAM_BSS(main);
static screen_t screen = {.lines = screen_lines};
static gfx_vga_t picture;
static video_guest_t guest;
static bool running, covered;
static system_start_t start;

// ---- the picture

static void show_picture(void) {
	gfx_vga_packed_t *g = &picture.packed;
	unsigned h = video_height() - REPORT_ROWS * text_row_height();
	gfx_place_center(&g->place, video_width(), h, PICTURE_W, PICTURE_H, 1, 1);
	g->place.out_h = (uint16_t)video_height();
	g->mask = M68K_BENCH_VRAM_SIZE / 4u - 1u;
	g->stride = PICTURE_W / 4u;
	g->cols = PICTURE_W / 4u;
	g->char_h = 1;
	g->bpp = 8;
	picture.text.place = g->place;
	picture.packed_shown = true;
	guest = (video_guest_t){.line = stage_line, .ctx = &picture};
	video_set_text_rows(((1u << REPORT_ROWS) - 1u) << REPORT_TOP);
	stage_on(&picture);
	video_set_guest(&guest);
}

// Red, green and blue ramps after another.
static void make_colors(void) {
	for (unsigned v = 0; v < 256; ++v) {
		const unsigned up = v % 86u * 3u;
		const uint32_t c = v < 86 ? up >> 3 << 11 : v < 172 ? up >> 2 << 5 : up >> 3;
		gfx_vga_packed_color(&picture.packed, (uint8_t)v, c | c << 16);
	}
}

// ---- the programs in turn

static unsigned program;
static bool cpu020 = true;
static uint32_t program_us, program_instructions; // of its running time so far
static struct {
	uint32_t kips; // thousands a second
	bool ok;
} results[M68K_BENCHES];
// The rows under the picture: the 68020's last whole round, the 68000's, and
// the rest.
enum { REPORT_020, REPORT_000, REPORT_BOARD };
static char report[REPORT_ROWS][COLS + 1];
static bool report_new;

static void make_report(void) {
	char *text = report[cpu020 ? REPORT_020 : REPORT_000];
	const size_t size = sizeof report[0];
	int n = snprintf(text, size, "68%s0", cpu020 ? "02" : "00");
	uint32_t ns = 0; // for one instruction of each
	for (unsigned i = 0; i < M68K_BENCHES; ++i) {
		const uint32_t kips = results[i].kips;
		ns += 1000000u / (kips ? kips : 1u);
		n += snprintf(text + n, size - (size_t)n, " %s %lu.%02lu%s", m68k_bench_name(i),
			(unsigned long)(kips / 1000u), (unsigned long)(kips % 1000u / 10u), results[i].ok ? "" : "!");
	}
	const uint32_t mean = M68K_BENCHES * 100000u / (ns ? ns : 1u); // hundredths of a MIPS
	snprintf(text + n, size - (size_t)n, " mean %lu.%02lu", (unsigned long)(mean / 100u), (unsigned long)(mean % 100u));
	video_stats_t st = video_stats(); // the worst line since the last call
	const unsigned pct = st.cycles_budget ? st.max_line_cycles * 100u / st.cycles_budget : 0;
	char ring[COLS];
	stage_text(ring, sizeof ring);
	snprintf(report[REPORT_BOARD], size, "%s core 1 %u%% late %lu  %s", M68K_OPCODES_IN_PSRAM ? "PSRAM" : "SRAM", pct,
		(unsigned long)st.late, ring);
	report_new = true;
}

static void programs_run(void) {
	const uint32_t instructions = m68k_bench_instructions(), us = time_us_32();
	m68k_bench_run(SLICE_CYCLES);
	program_us += time_us_32() - us;
	program_instructions += m68k_bench_instructions() - instructions;
	if (program_us < PROGRAM_US) {
		return;
	}
	results[program].kips = (uint32_t)((uint64_t)program_instructions * 1000u / program_us);
	results[program].ok = m68k_bench_ok() && m68k_bench_rounds() > 0;
	if (++program == M68K_BENCHES) {
		program = 0;
		make_report();
		cpu020 = !cpu020;
	}
	program_us = program_instructions = 0;
	m68k_bench_start(program, cpu020);
}

static void draw_status(void) {
	for (unsigned i = 0; i < REPORT_ROWS; ++i) {
		screen_clear_line(&screen, REPORT_TOP + i, PALETTE_BACKGROUND, PALETTE_TEXT);
		screen_puts(&screen, 0, REPORT_TOP + i, report[i], PALETTE_BACKGROUND, PALETTE_TEXT);
	}
}

// ---- in the shell

static void on_key(void *ctx, const key_event_t *ev) {
	(void)ctx;
	(void)ev;
}

static void trial_start(void) {
	m68k_bench_start(program, cpu020);
	snprintf(report[REPORT_020], sizeof report[0], "mactrial: figures in %u s, both CPUs' in %u s", M68K_BENCHES,
		2u * M68K_BENCHES);
	report_new = true;
	show_picture();
	running = true;
}

static void trial_cover(unsigned top, unsigned rows) {
	(void)top;
	(void)rows;
	if (!covered) {
		covered = true;
		video_set_guest(NULL);
		stage_off();
	}
}

static void trial_uncover(void) {
	if (covered) {
		covered = false;
		report_new = true;
		show_picture();
	}
}

static const bios_widget_t *const widgets[] = {
	BIOS_PLATFORM_WIDGETS,
};

// Nothing of its own to save: gfxtest's tag, whose section is empty too.
static const bios_config_t trial_bios = {
	.title = "mactrial set-up",
	.widgets = widgets,
	.n = COUNT(widgets),
	.save = bios_store_bound_save,
	.clear_all = true,
	.machine = MACHINE_TAG_GFXTEST,
};

static shell_config_t shell = {
	.screen = &screen,
	.title = "mactrial: a 68020's speed on " DVT_BOARD,
	.starts_now = "Any other key starts the trial now.",
	.countdown = "The trial starts in %u s.",
	.guest_key = on_key,
	.guest_start = trial_start,
	.cover = trial_cover,
	.uncover = trial_uncover,
	.bios = &trial_bios,
};

static void setup_changed(void) {
	report_new = true;
}

static system_bios_t bios_program = {
	.settings = &start.settings,
	.moved = BIOS_MOVED_PLATFORM,
	.changed = setup_changed,
};

// A key while the screen is blanked only wakes it.
static void on_usb_key(void *ctx, const key_event_t *ev) {
	if (!ev->down || !system_wake()) {
		shell_usb_key(ctx, ev);
	}
}

int main(void) {
	system_start(&(system_config_t){.name = "mactrial", .rtc = system_rtc, .bios = &trial_bios,
		.bios_moved = BIOS_MOVED_PLATFORM}, &start);
	system_show_palette(&start.settings);

	if (!extram_size()) { // for system_need_psram
		static screen_line_t spare[SCREEN_ROWS];
		screen.lines = spare;
	}
	screen_init(&screen, COLS, PALETTE_TEXT, PALETTE_BACKGROUND);
	crash_set_display(&screen, STATUS_ROW, PALETTE_BACKGROUND, PALETTE_TEXT);
	system_need_psram(&screen);
	uint8_t *vram = extram_take(M68K_BENCH_VRAM_SIZE);
	uint8_t *ram = extram_take(M68K_BENCH_RAM_SIZE);
	if (!vram || !ram) {
		panic("mactrial needs 8 MB of PSRAM");
	}
	m68k_bench_init(ram, stage_init(vram, M68K_BENCH_VRAM_SIZE));
	make_colors();
	video_set_idle(stage_idle);
	shell.previous_crash = start.previous_crash;
	shell.bios_unsaved = !start.bios_saved;
	shell.box_bg = settings_colors(&start.settings).status_bg;
	shell.box_fg = settings_colors(&start.settings).status_fg;
	static shell_platform_t board;
	board = shell_board;
	board.bios = &system_bios_board;
	system_bios_init(&bios_program);
	shell_init(&shell, &board);
	usbkbd_init(on_usb_key, NULL);
	video_start(&screen);

	for (;;) {
		usbkbd_poll();
		system_poll();
		if (crash_redraw_status()) {
			report_new = true;
		}
		if (shell_poll() == SHELL_GUEST) {
			programs_run();
			if (running && report_new) {
				report_new = false;
				draw_status();
			}
		}
		video_update(&screen);
	}
}
