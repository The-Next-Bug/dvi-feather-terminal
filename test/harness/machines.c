// The machines the harness can run (harness.h): one entry each, saying what
// its program's main.c does on a board.
#include "harness.h"

#include <stdio.h>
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
static void trs80_switch_on(uint64_t (*clock_us)(void)) {
	static uint8_t ram[128 * 1024];
	model4_start(clock_us, ram, sizeof ram / 1024);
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

static bool trs80_save(void) {
	memcpy(trs80_flash, model4_settings, sizeof trs80_flash);
	return true;
}

static void trs80_display(void) {
	unsigned w = 0, h = 0;
	if (sscanf(settings_display_name(model4_settings[MODEL4_DISPLAY]), "%ux%u", &w, &h) == 2) {
		harness_mode(w, h);
	}
}

// A new board is in the script's mode, as if the terminal's Display said so.
static void trs80_power_on(bool new_board) {
	settings_t terminal;
	settings_defaults(&terminal);
	if (new_board) {
		memset(trs80_flash, 0xff, sizeof trs80_flash);
		const settings_field_t *display = &model4_fields[MODEL4_DISPLAY];
		char size[20];
		snprintf(size, sizeof size, "%ux%u", raster_width(), raster_height());
		for (unsigned i = 0; i < display->n_choices; ++i) {
			if (strcmp(display->labels[i], size) == 0) {
				terminal.display = display->values[i];
			}
		}
	}
	memcpy(model4_settings, trs80_flash, sizeof trs80_flash);
	model4_settings_check(&terminal);
	trs80_display();
}

static const optionpanel_program_t trs80_options = {
	.title = MODEL4_OPTIONS_TITLE,
	.menu = MODEL4_OPTIONS_MENU,
	.fields = model4_fields,
	.n = MODEL4_SETTINGS,
	.values = model4_settings,
	.display = MODEL4_DISPLAY,
	.changed = trs80_changed,
	.set_display = trs80_display,
	.save = trs80_save,
};

static const harness_machine_t trs80 = {
	.name = "trs80",
	.machine = &model4_machine,
	.disks = &model4_disks,
	.files = TRS80_ROMS,
	.start = trs80_switch_on,
	.video = trs80_guest,
	.status = model4_status_shown,
	.options = &trs80_options,
	.power_on = trs80_power_on,
	.run = trs80_pass,
	.key = trs80_key,
	.character = trs80_picture_char,
	.cols = 80,
	.rows = 24,
};

const harness_machine_t *const harness_machines[] = {&demobox, &trs80, NULL};
