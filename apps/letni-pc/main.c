// letni-pc (bd adn.4): the PC (src/pc, letnipc.h) in the platform's shell,
// on boards with PSRAM: the guest's memory and its ROMs are there. Its
// ROMs (BIOS.BIN and VGABIOS.BIN, SeaBIOS's) and its disk image (C:) are
// in /LETNIPC on the card, the ROMs put there from the firmware by set-up
// (letnipc_install.c). The machine's picture has the text rows above
// the status line; set-up is text rows over it.
//
// The status line has the POST code, the speed (millions of instructions
// a second, an average over the line's half second), the memory, core 1's
// longest line, and how much of core 0's stack was ever used.
#include <stdio.h>

#include "hardware/structs/xip.h"
#include "hardware/timer.h"
#include "pico/stdlib.h"

#include "audio.h"
#include "bios_board.h"
#include "bios_store.h"
#include "bios_widgets.h"
#include "board.h"
#include "crash.h"
#if LETNIPC_CYCLE_STATS
#include "cycles.h"
#endif
#include "diskcard.h"
#include "diskstats.h"
#include "dvt_macros.h"
#include "extram.h"
#include "fm.h"
#include "gfx.h"
#include "letnipc.h"
#include "palette.h"
#include "pc.h"
#include "rtc.h"
#include "screen.h"
#include "settings.h"
#include "shell_board.h"
#include "speaker.h"
#include "stackwatch.h"
#include "stage.h"
#include "system.h"
#include "textrows.h"
#include "usbkbd.h"
#include "usbmouse.h"
#include "video.h"

#ifndef LETNIPC_FM_CORE1
#define LETNIPC_FM_CORE1 1
#endif
#define COLS 80
#define STATUS_ROW SHELL_STATUS_ROW
#define ROWS_STATUS (1u << STATUS_ROW)

// The shell's text (bd adn.30.11): its cells are in the PSRAM.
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
	uint32_t rows = status_wanted() ? ROWS_STATUS : 0;
#if LETNIPC_CYCLE_STATS
	rows |= cycles_table_rows();
#endif
	video_set_text_rows(rows);
}

// Under set-up the last row is text even with the status line hidden: blank.
static void hide_status(void) {
	if (covered && !status_wanted()) {
		screen_clear_line(&screen, STATUS_ROW, PALETTE_TEXT, PALETTE_BACKGROUND);
	}
}

// ---- the status line

static uint32_t status_at, status_last; // ms
static uint64_t status_instructions;

#if LETNIPC_XIP_STATS
// The XIP cache since the last call: hits of all accesses, the flash's too, in
// tenths of a percent, and millions of accesses a second. Accesses around the
// cache count as misses. The counters stop at 2^32 - 1.
static void xip_text(char *text, size_t n, uint32_t ms) {
	const uint32_t hit = xip_ctrl_hw->ctr_hit, acc = xip_ctrl_hw->ctr_acc;
	xip_ctrl_hw->ctr_hit = 0; // any write clears them
	xip_ctrl_hw->ctr_acc = 0;
	const unsigned rate = acc ? (unsigned)((uint64_t)hit * 1000 / acc) : 0;
	const unsigned tenths = ms ? (unsigned)(acc / ms / 100) : 0; // of a million a second
	snprintf(text, n, "cached %u.%u%% of %u.%uM", rate / 10, rate % 10, tenths / 10, tenths % 10);
}
#endif

// Lines not composed in time, and those not fetched in time.
static unsigned long late_lines(const video_stats_t *st) {
	return (unsigned long)(st->late + stage_late());
}

static void draw_status(uint32_t now) {
	if (!status_wanted() || (int32_t)(now - status_at) < 0) {
		return;
	}
	status_at = now + 500;
	video_stats_t st = video_stats(); // the worst line since the last call
	unsigned pct = st.cycles_budget ? st.max_line_cycles * 100u / st.cycles_budget : 0;
	uint64_t n = pc_instructions();
	uint32_t ms = now - status_last;
	unsigned kips = ms ? (unsigned)((n - status_instructions) / ms) : 0; // thousands a second
	status_last = now;
	status_instructions = n;
#if LETNIPC_CYCLE_STATS
	char text[COLS + 40]; // cut at the screen's edge
	static char cycles[COLS + 20];
	status_at = now + 2000; // steadier
	cycles_text(cycles, sizeof cycles);
	(void)pct;
	snprintf(text, sizeof text, " %u.%02u %s late %lu", kips / 1000, kips % 1000 / 10, cycles, late_lines(&st));
#elif LETNIPC_STAGE_STATS
	char text[COLS + 1];
	char ring[COLS];
	stage_text(ring, sizeof ring);
	snprintf(text, sizeof text, " %u.%02u %s  %u%% late %lu", kips / 1000, kips % 1000 / 10, ring, pct,
		(unsigned long)st.late);
#elif LETNIPC_DISK_STATS
	char text[COLS + 1];
	char disk[COLS + 20];
	status_at = now + 1000;
	(void)pct;
	diskstats_text(disk, sizeof disk, ms);
	snprintf(text, sizeof text, " %u.%02u  %s", kips / 1000, kips % 1000 / 10, disk);
#elif LETNIPC_XIP_STATS
	char text[COLS + 1];
	char xip[32];
	xip_text(xip, sizeof xip, ms);
	snprintf(text, sizeof text, " POST %02X  %u.%02u MIPS%s  %s  core 1 %u%%  late %lu", pc_post_code(), kips / 1000,
		kips % 1000 / 10, pc_halted() ? " (HLT)" : "", xip, pct, late_lines(&st));
#else
	char text[COLS + 1];
	snprintf(text, sizeof text, " POST %02X  %u.%02u MIPS%s  %lu KB  core 1 %u%%  late %lu  stack %u/%u",
		pc_post_code(), kips / 1000, kips % 1000 / 10, pc_halted() ? " (HLT)" : "",
		(unsigned long)(letnipc_ram_size() >> 10), pct, late_lines(&st), stackwatch_used(),
		stackwatch_size());
#endif
	screen_clear_line(&screen, STATUS_ROW, PALETTE_BACKGROUND, PALETTE_TEXT);
	screen_puts(&screen, 0, STATUS_ROW, text, PALETTE_BACKGROUND, PALETTE_TEXT);
}

// ---- the machine in the shell

static uint64_t clock_us(void) {
	return time_us_64();
}

// The machine's picture for the video mode in use (again after set-up
// changes the mode, which takes it off the screen, or the status line).
static void show_machine(void) {
	shown_mode = video_mode();
	shown_status = status_wanted();
	// To the output's end: at 480 lines the last text row ends before it.
	const unsigned under = shown_status ? video_height() - STATUS_ROW * text_row_height() : 0;
	gfx_vga_t *picture = letnipc_video(video_width(), video_height(), under);
	guest = (video_guest_t){.line = stage_line, .ctx = picture};
	show_text_rows();
	stage_on(picture);
	video_set_guest(&guest);
	status_at = 0;
}

#if LETNIPC_CYCLE_STATS
// BENCH's phases with the picture and without, and its table (cycles.h).
static void cycles_poll(uint32_t now) {
	static bool off;
	static uint32_t rows;
	const bool wanted = cycles_picture_off(now);
	if (covered) {
		off = false; // machine_uncover shows the picture
		return;
	}
	if (wanted != off) {
		off = wanted;
		if (off) {
			static video_guest_t none;
			none = (video_guest_t){.line = cycles_no_line, .ctx = guest.ctx};
			video_set_guest(&none);
			stage_off();
		} else {
			stage_on(guest.ctx);
			video_set_guest(&guest);
		}
	}
	if (cycles_table_rows() != rows) {
		rows = cycles_table_rows();
		if (rows) {
			cycles_table(&screen);
		}
		show_text_rows();
	}
}
#endif

#if BOARD_AUDIO_I2S
static fm_t fm;

#endif

// Core 1 between the picture's lines: the next ones are fetched, and the FM chip
// plays, a sample at a time (bd adn.6.2; with LETNIPC_FM_CORE1=0 it does in
// the main loop).
static void __not_in_flash_func(core1_idle)(void) {
#if LETNIPC_CYCLE_STATS
	if (cycles_no_idle()) {
		return;
	}
#endif
#if BOARD_AUDIO_I2S
	if (LETNIPC_FM_CORE1) {
		fm_play(&fm, timer_hw->timerawl);
	}
#endif
	stage_idle();
}

// The machine's sound, on a board with a DAC.
static void sound_start(void) {
#if BOARD_AUDIO_I2S
	static speaker_t left, right;
	speaker_init(&left);
	speaker_init(&right);
	pc_set_sound(&left, &right);
	audio_attach_speakers(&left, &right);
	fm_init(&fm);
	pc_set_fm(&fm, audio_set_fm_gain);
	audio_attach_fm(&fm.out);
#endif
}

static void machine_start(void) {
	letnipc_start(clock_us, rtc_now);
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
#if LETNIPC_CYCLE_STATS
	if (cycles_table_rows()) {
		cycles_table(&screen); // set-up wrote over it
	}
#endif
	show_machine();
}

static shell_config_t shell = {
	.screen = &screen,
#if LETNIPC_CYCLE_STATS
	.title = "letni-pc CYCLES (measuring): a PC on " DVT_BOARD,
#else
	.title = "letni-pc: a PC on " DVT_BOARD,
#endif
	.starts_now = "Any other key starts the machine now.",
	.countdown = "The machine starts in %u s.",
	.guest_key = letnipc_key,
	.escape = &letnipc_escape,
	.guest_start = machine_start,
	.cover = machine_cover,
	.uncover = machine_uncover,
	.machine = &letnipc_machine,
	.bios = &letnipc_bios,
};

static system_start_t start;

// Set-up changed something: a new video mode took the picture off, or the
// status line came or went.
static void setup_changed(void) {
	status_at = 0;
	hide_status();
	if (running && !covered && (video_mode() != shown_mode || status_wanted() != shown_status)) {
		show_machine();
	}
}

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

// The mouse, while the machine has the keys: it wakes the screen as they do.
static void on_usb_mouse(void *ctx, const mouse_event_t *ev) {
	if (running && !system_wake()) {
		letnipc_mouse(ctx, ev);
	}
}

// The PSRAM: the VGA's memory, the ROM space, then the guest's RAM, all that
// is left in whole 64 KB, 16 MB at most.
static void take_memory(void) {
	uint8_t *vram = extram_take(LETNIPC_VRAM_SIZE);
	uint8_t *rom_space = extram_take(LETNIPC_ROM_SPACE);
	size_t left = extram_left();
	uint32_t ram_size = (uint32_t)(left > PC_RAM_MAX ? PC_RAM_MAX : left) & ~0xffffu;
	uint8_t *ram = ram_size >= PC_RAM_MIN ? extram_take(ram_size) : NULL;
	if (!vram || !rom_space || !ram) {
		panic("letni-pc needs 2 MB of PSRAM");
	}
	letnipc_memory(ram, ram_size, rom_space, stage_init(vram, LETNIPC_VRAM_SIZE));
}

int main(void) {
	stackwatch_paint();
	system_start(&(system_config_t){.name = "letni-pc", .rtc = system_rtc, .sound = system_sound,
		.bios = &letnipc_bios, .bios_moved = BIOS_MOVED_PLATFORM}, &start);
	system_show_palette(&start.settings);

	if (!extram_size()) { // for system_need_psram
		_Static_assert(sizeof screen_lines <= sizeof letnipc_fonts, "the screen's cells fit");
		screen.lines = (screen_line_t *)(void *)letnipc_fonts;
	}
	screen_init(&screen, COLS, PALETTE_TEXT, PALETTE_BACKGROUND);
	crash_set_display(&screen, STATUS_ROW, PALETTE_BACKGROUND, PALETTE_TEXT);
	system_need_psram(&screen);
	take_memory();
	drives_init(&letnipc_disks);
	sound_start();
#if LETNIPC_CYCLE_STATS
	cycles_init();
#endif
	video_set_idle(core1_idle);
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
			status_at = 0;
		}
		shell_mode_t mode = shell_poll();
		usbmouse_enable(mode == SHELL_GUEST);
		if (mode == SHELL_GUEST) {
			letnipc_run(10000);
		}
#if LETNIPC_CYCLE_STATS
		if (running) {
			cycles_poll(to_ms_since_boot(get_absolute_time()));
		}
#endif
#if BOARD_AUDIO_I2S
		while (!LETNIPC_FM_CORE1 && fm_play(&fm, time_us_32())) {
		}
#endif
		if (running && mode != SHELL_ROMS) {
			draw_status(to_ms_since_boot(get_absolute_time()));
		}
		video_update(&screen);
	}
}
