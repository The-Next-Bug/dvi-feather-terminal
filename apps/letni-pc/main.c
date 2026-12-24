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
#include <string.h>

#include "hardware/structs/xip.h"
#include "hardware/sync.h"
#include "hardware/timer.h"
#include "hardware/xip_cache.h"
#include "pico/stdlib.h"

#include "audio.h"
#include "bios_board.h"
#include "bios_store.h"
#include "bios_widgets.h"
#include "board.h"
#include "crash.h"
#include "diskcard.h"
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
#include "textcells.h"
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

// The shell's text (bd adn.30.11): its cells in the PSRAM, and its renderer's
// memory in the VGA's while the guest does not run, so before it has started
// and under set-up.
static screen_line_t screen_lines[SCREEN_ROWS] DVT_PSRAM_BSS(main);
static screen_t screen = {.lines = screen_lines};
static bool covered; // set-up, or the ROMs' screen, is over the guest
_Static_assert(sizeof(textcells_memory_t) <= LETNIPC_LEND_MAX, "the text fits in what the VGA lends");

// textcells.h's: what the renderer starts with. The VGA's memory is of no use
// before the guest's start; video_init calls this before the PSRAM is there.
textcells_memory_t *textcells_memory(void) {
	return (textcells_memory_t *)(void *)letnipc_vram;
}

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
	snprintf(text, n, "%s %u.%u%% of %u.%uM", LETNIPC_RAM_UNCACHED ? "UNCACHED" : LETNIPC_VRAM_SIZE < 0x40000u ? "CORE" : "cached", rate / 10, rate % 10,
		tenths / 10, tenths % 10);
}
#endif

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
	char text[COLS + 1];
#if LETNIPC_STAGE
	char ring[48];
	stage_text(ring, sizeof ring);
	snprintf(text, sizeof text, " %u.%02u MIPS%s  %s  core 1 %u%% late %lu", kips / 1000, kips % 1000 / 10,
		pc_halted() ? " (HLT)" : "", ring, pct, (unsigned long)st.late);
#elif LETNIPC_XIP_STATS
	char xip[32];
	xip_text(xip, sizeof xip, ms);
	snprintf(text, sizeof text, " POST %02X  %u.%02u MIPS%s  %s  core 1 %u%%  late %lu", pc_post_code(), kips / 1000,
		kips % 1000 / 10, pc_halted() ? " (HLT)" : "", xip, pct, (unsigned long)st.late);
#else
	snprintf(text, sizeof text, " POST %02X  %u.%02u MIPS%s  %lu KB  core 1 %u%%  late %lu  stack %u/%u",
		pc_post_code(), kips / 1000, kips % 1000 / 10, pc_halted() ? " (HLT)" : "",
		(unsigned long)(letnipc_ram_size() >> 10), pct, (unsigned long)st.late, stackwatch_used(),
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
	gfx_vga_t *picture = letnipc_video(video_width(), video_height(), shown_status ? text_row_height() : 0);
#if LETNIPC_STAGE
	guest = (video_guest_t){.line = stage_line, .ctx = picture};
	stage_on(picture);
#else
	guest = (video_guest_t){.line = gfx_vga_line, .ctx = picture};
#endif
	show_text_rows();
	video_set_guest(&guest);
	status_at = 0;
}

#if BOARD_AUDIO_I2S
static fm_t fm;

// The FM chip plays on core 1, a sample at a time while no line of the
// picture is due (bd adn.6.2), or with LETNIPC_FM_CORE1=0 in the main loop.
static void __not_in_flash_func(fm_idle)(void) {
	fm_play(&fm, timer_hw->timerawl);
#if LETNIPC_STAGE
	stage_idle();
#endif
}
#endif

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
	if (LETNIPC_FM_CORE1) {
		video_set_idle(fm_idle);
	}
#endif
}

static void machine_start(void) {
	video_text_last_row(); // the VGA's memory is the guest's from here
	memset(letnipc_vram, 0, sizeof(textcells_memory_t)); // as at power-on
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
	video_set_guest(NULL); // core 1 off the VGA's memory
#if LETNIPC_STAGE
	stage_off();
#endif
	video_text_memory(letnipc_vram_lend(sizeof(textcells_memory_t)));
	hide_status();
}

static void machine_uncover(void) {
	if (!covered) {
		return;
	}
	video_text_last_row(); // core 1 off it again
	letnipc_vram_reclaim();
	covered = false;
	show_machine();
}

static shell_config_t shell = {
	.screen = &screen,
	.title = "letni-pc: a PC on " DVT_BOARD,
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

// The PSRAM: the ROM space, then the guest's RAM, all that is left in
// whole 64 KB, 16 MB at most.
static void take_memory(void) {
#if LETNIPC_STAGE
	uint8_t *planes = extram_take(LETNIPC_VRAM_SIZE);
	if (!planes) {
		panic("no PSRAM for the VGA's memory");
	}
	planes = stage_init(planes, LETNIPC_VRAM_SIZE);
#if LETNIPC_STAGE > 1
	vga_mirror = planes;
#endif
#endif
	uint8_t *rom_space = extram_take(LETNIPC_ROM_SPACE);
	size_t left = extram_left();
	uint32_t ram_size = (uint32_t)(left > PC_RAM_MAX ? PC_RAM_MAX : left) & ~0xffffu;
	uint8_t *ram = ram_size >= PC_RAM_MIN ? extram_take(ram_size) : NULL;
	if (!rom_space || !ram) {
		panic("letni-pc needs 2 MB of PSRAM");
	}
#if LETNIPC_RAM_UNCACHED
	// The same memory around the cache (bd adn.30.4). The CPU and the DMA
	// controllers have this pointer only, so nothing mixes the two views; what
	// the cache still holds of it goes out first (that empties the cache too).
	const uint32_t irq = save_and_disable_interrupts();
	xip_cache_clean_all();
	restore_interrupts(irq);
	ram += XIP_NOCACHE_NOALLOC_BASE - XIP_BASE;
#endif
	letnipc_memory(ram, ram_size, rom_space);
}

int main(void) {
	stackwatch_paint();
	system_start(&(system_config_t){.name = "letni-pc", .rtc = system_rtc, .sound = system_sound,
		.bios = &letnipc_bios, .bios_moved = BIOS_MOVED_PLATFORM}, &start);
	system_show_palette(&start.settings);

	if (!extram_size()) { // for system_need_psram: past the renderer's memory
		screen.lines = (screen_line_t *)(void *)&letnipc_vram[sizeof(textcells_memory_t)];
	}
	screen_init(&screen, COLS, PALETTE_TEXT, PALETTE_BACKGROUND);
	crash_set_display(&screen, STATUS_ROW, PALETTE_BACKGROUND, PALETTE_TEXT);
	system_need_psram(&screen);
	take_memory();
	drives_init(&letnipc_disks);
	sound_start();
#if LETNIPC_STAGE && !BOARD_AUDIO_I2S
	video_set_idle(stage_idle); // else with the FM chip (fm_idle)
#endif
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
