// The machines the harness can run (harness.h): one entry each, saying what
// its program's main.c does on a board.
#include "harness.h"

#include <string.h>

#include "demobox.h"
#include "gfx.h"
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

const harness_machine_t *const harness_machines[] = {&demobox, &trs80, &trs80_64, &terminal, NULL};
