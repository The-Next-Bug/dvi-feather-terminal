// The machines the harness can run (harness.h): one entry each, saying what
// its program's main.c does on a board.
#include "harness.h"

#include <stdio.h>
#include <string.h>

#include "demobox.h"
#include "gfx.h"
#include "bios_widgets.h"
#include "keyview_bios.h"
#include "palette.h"
#include "model4.h"
#include "raster.h"
#include "trs80.h"
#include "trs80_picture.h"

static void demobox_picture(video_guest_t *guest, unsigned w, unsigned h, unsigned bottom) {
	*guest = (video_guest_t){.line = gfx_cells_line, .ctx = demobox_video(w, h, bottom)};
}

static const harness_machine_t demobox = {
	.name = "demobox",
	.machine = &demobox_machine,
	.disks = &demobox_disks,
	.files = DEMOBOX_ROMS,
	.start = demobox_start,
	.video = demobox_picture,
	.run = demobox_run,
	.key = demobox_key,
	.character = demobox_char,
	.cols = DEMOBOX_COLS,
	.rows = DEMOBOX_ROWS,
	.speaker = demobox_speaker,
};

// The TRS-80 (apps/trs80), its ROM the user's own or the test's
// (trs80_rom.py).
static uint8_t trs80_ram[128 * 1024];

static void trs80_switch_on(uint64_t (*clock_us)(void)) {
	model4_start(clock_us, trs80_ram, 128, NULL);
}

static void trs80_64_switch_on(uint64_t (*clock_us)(void)) {
	model4_start(clock_us, trs80_ram, 64, NULL);
}

static void trs80_apply(void) {
	model4_apply(raster_height(), raster_row_height());
}

// In use at once, also under the menu.
static void trs80_changed(void) {
	trs80_apply();
	trs80_picture_update();
}

static void trs80_guest(video_guest_t *guest, unsigned w, unsigned h, unsigned bottom) {
	(void)bottom; // a setting too
	trs80_apply();
	*guest = (video_guest_t){.frame = trs80_picture_frame, .line = gfx_cells_line,
		.ctx = trs80_picture_init(w, h)};
}

static void trs80_pass(uint32_t max_us) {
	trs80_run(max_us);
	trs80_picture_update();
}

static uint8_t trs80_flash[MODEL4_SETTINGS];
// The platform's settings (the terminal's), which P's panel changes: in use,
// and as saved; with the Serial port, which V's panel has not.
static settings_t trs80_platform, trs80_platform_flash;

static bool trs80_save(void) {
	memcpy(trs80_flash, model4_settings, sizeof trs80_flash);
	trs80_platform_flash = trs80_platform;
	return true;
}

static bool trs80_platform_changed(void) {
	return memcmp(&trs80_platform, &trs80_platform_flash, sizeof trs80_platform) != 0 ||
		model4_settings[MODEL4_SERIAL] != trs80_flash[MODEL4_SERIAL];
}

static void trs80_platform_put_back(void) {
	trs80_platform = trs80_platform_flash;
	model4_settings[MODEL4_SERIAL] = trs80_flash[MODEL4_SERIAL];
}

static uint8_t trs80_box_bg(void) {
	return settings_colors(&trs80_platform).status_bg;
}

static const model4_serial_program_t trs80_serial = {
	.platform = &trs80_platform, .changed = trs80_changed, .box_bg = trs80_box_bg,
};

static const shell_panel_t *const trs80_panels[] = {&model4_serial_panel};

static void trs80_display(void) {
	harness_set_display(model4_settings[MODEL4_DISPLAY]);
}

// A new board is in the script's mode, as if the terminal's Display said so.
static void trs80_power_on(bool new_board) {
	settings_t terminal;
	settings_defaults(&terminal);
	if (new_board) {
		memset(trs80_flash, 0xff, sizeof trs80_flash);
		terminal.display = harness_display();
	}
	memcpy(model4_settings, trs80_flash, sizeof trs80_flash);
	model4_settings_check(&terminal);
	memcpy(trs80_flash, model4_settings, sizeof trs80_flash); // checked: as a save would leave it
	static bool platform_saved;
	if (new_board || !platform_saved) {
		trs80_platform_flash = terminal;
		platform_saved = true;
	}
	trs80_platform = trs80_platform_flash;
	model4_serial_init(&trs80_serial);
	trs80_display();
}

static const optionpanel_program_t trs80_options = {
	.title = MODEL4_OPTIONS_TITLE,
	.menu = MODEL4_OPTIONS_MENU,
	.fields = model4_fields,
	.n = MODEL4_OPTIONS,
	.values = model4_settings,
	.display = MODEL4_DISPLAY,
	.changed = trs80_changed,
	.set_display = trs80_display,
	.save = trs80_save,
};

// As its RAM is BOARD_TRS80_RAM_KB.
#define TRS80_MACHINE(NAME, START) { \
	.name = NAME, \
	.machine = &model4_machine, \
	.disks = &model4_disks, \
	.files = TRS80_ROMS, \
	.start = START, \
	.video = trs80_guest, \
	.status = model4_status_shown, \
	.options = &trs80_options, \
	.page = &model4_keys_page, \
	.panels = trs80_panels, \
	.n_panels = 1, \
	.changed = trs80_platform_changed, \
	.put_back = trs80_platform_put_back, \
	.power_on = trs80_power_on, \
	.run = trs80_pass, \
	.key = trs80_key, \
	.character = trs80_picture_char, \
	.cols = 80, \
	.rows = 24, \
}
static const harness_machine_t trs80 = TRS80_MACHINE("trs80", trs80_switch_on);
static const harness_machine_t trs80_64 = TRS80_MACHINE("trs80-64k", trs80_64_switch_on);

static const harness_machine_t terminal = {.name = "terminal", .program = &terminal_program, .files = "."};

// keyview (apps/keyview), the set-up frame's test bed (bd o62.1): its key
// events as lines in the screen's rows, as keyview.c draws them, and its
// set-up (keyview_bios.c, the same as on a board).
#define KEYVIEW_FIRST_ROW 3
#define KEYVIEW_LAST_ROW (SCREEN_ROWS - 2)

static void keyview_head(void) {
	screen_t *s = harness_screen();
	screen_puts(s, 0, 0, "keyview: USB key events on the host", PALETTE_BOLD_TEXT, PALETTE_BACKGROUND);
	screen_puts(s, 0, 2, "   Hold Ctrl+Alt+Del for 2 s for set-up (a short press is an event).", PALETTE_DIM,
		PALETTE_BACKGROUND);
}

// What keyview reads at its start: nothing is stored yet (bd o62.7.2), so the
// defaults, in the mode the board has.
static void keyview_power_on(bool new_board) {
	(void)new_board;
	bios_display_defaults(&bios_display);
	bios_display.display = harness_display();
	bios_clock_defaults(&bios_clock);
	bios_sound_defaults(&bios_sound);
	bios_diag_defaults(&bios_diag);
}

static void keyview_switch_on(uint64_t (*clock_us)(void)) {
	(void)clock_us;
	keyview_head();
}

static void keyview_run(uint32_t max_us) {
	(void)max_us;
}

static void keyview_key(void *ctx, const key_event_t *ev) {
	(void)ctx;
	screen_t *s = harness_screen();
	char line[48];
	snprintf(line, sizeof line, "%10lu  %-4s  %02Xh", (unsigned long)ev->time_ms, ev->down ? "down" : "up",
		ev->usage);
	screen_scroll_up(s, KEYVIEW_FIRST_ROW, KEYVIEW_LAST_ROW, PALETTE_TEXT, PALETTE_BACKGROUND);
	screen_puts(s, 0, KEYVIEW_LAST_ROW, line, PALETTE_TEXT, PALETTE_BACKGROUND);
}

static const harness_machine_t keyview = {
	.name = "keyview",
	.files = HARNESS_FILES, // the firmware files (FW*.UF2)
	.power_on = keyview_power_on,
	.start = keyview_switch_on,
	.run = keyview_run,
	.key = keyview_key,
	.text = true,
	.uncover = keyview_head,
	.bios = &keyview_bios,
};

const harness_machine_t *const harness_machines[] = {&demobox, &trs80, &trs80_64, &terminal, &keyview, NULL};
