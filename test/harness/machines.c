// The machines the harness can run (harness.h): one entry each, saying what
// its program's main.c does on a board.
#include "harness.h"

#include <stdio.h>
#include <string.h>

#include "demobox.h"
#include "gfx.h"
#include "bios_store.h"
#include "bios_widgets.h"
#include "keyview_bios.h"
#include "keyview_storage.h"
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

// The settings store every firmware shares (bd o62.7): its two flash slots,
// in RAM, kept across a restart, erased on a new board and by Clear all.
static uint8_t store_flash[SETTINGS_STORE_SLOTS][SETTINGS_RECORD_MAX];

static const uint8_t *store_read(void *ctx, unsigned slot) {
	(void)ctx;
	return store_flash[slot];
}

static bool store_write(void *ctx, unsigned slot, const uint8_t *rec) {
	(void)ctx;
	memcpy(store_flash[slot], rec, SETTINGS_RECORD_MAX);
	return true;
}

const settings_slots_t harness_store_slots = {.read = store_read, .write = store_write};

void harness_store_clear(void) {
	memset(store_flash, 0xff, sizeof store_flash);
}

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
// The platform's settings (the terminal's old record), which P's panel
// changes: in use, and as saved; with the Serial port.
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

// Clear all: the store and its old record.
static void trs80_clear(void) {
	harness_store_clear();
	memset(trs80_flash, 0xff, sizeof trs80_flash);
}

// Its set-up (model4_bios.c) and the settings store, as main.c has them: read
// at the start; the board's display as set there.
static bool trs80_power_on(bool new_board) {
	settings_t terminal;
	settings_defaults(&terminal);
	if (new_board) {
		memset(trs80_flash, 0xff, sizeof trs80_flash);
		harness_store_clear();
	}
	// A new board in the script's mode, as the monitor had it.
	const uint8_t mode = harness_display();
	const bool saved = bios_store_bind(&model4_bios, &harness_store_slots);
	if (!saved) {
		bios_display.display = mode;
	}
	model4_bios_changed = trs80_changed;
	memcpy(model4_settings, trs80_flash, sizeof trs80_flash);
	model4_settings_check();
	memcpy(trs80_flash, model4_settings, sizeof trs80_flash); // checked: as a save would leave it
	static bool platform_saved;
	if (new_board || !platform_saved) {
		trs80_platform_flash = terminal;
		platform_saved = true;
	}
	trs80_platform = trs80_platform_flash;
	model4_serial_init(&trs80_serial);
	const bios_board_t *board = harness_bios_board();
	board->video_mode(model4_display(bios_display.display));
	board->colors(bios_display.colors, bios_display.palette);
	board->status_line(bios_display.status_line);
	return saved;
}

static const optionpanel_program_t trs80_options = {
	.title = MODEL4_OPTIONS_TITLE,
	.menu = MODEL4_OPTIONS_MENU,
	.fields = model4_fields,
	.n = MODEL4_OPTIONS,
	.values = model4_settings,
	.display = MODEL4_SETTINGS, // none: the Display is set-up's
	.changed = trs80_changed,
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
	.clear_settings = trs80_clear, \
	.bios = &model4_bios, \
	.bios_in_menu = true, \
	.bios_changed = trs80_changed, \
	.run = trs80_pass, \
	.key = trs80_key, \
	.character = trs80_picture_char, \
	.cols = 80, \
	.rows = 24, \
}
static const harness_machine_t trs80 = TRS80_MACHINE("trs80", trs80_switch_on);
static const harness_machine_t trs80_64 = TRS80_MACHINE("trs80-64k", trs80_64_switch_on);

static const harness_machine_t terminal = {
	.name = "terminal", .program = &terminal_program, .files = ".", .bios_changed = terminal_bios_changed,
};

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

// What keyview reads at its start, as on a board (apps/keyview/keyview.c):
// its record, else the defaults (800x600), and set-up opens first; then its
// Display shown.
static bool keyview_power_on(bool new_board) {
	if (new_board) {
		harness_store_clear();
	}
	const bool saved = bios_store_bind(&keyview_bios, &harness_store_slots);
	const bios_board_t *board = harness_bios_board();
	board->video_mode(bios_display.display);
	board->colors(bios_display.colors, bios_display.palette);
	board->status_line(bios_display.status_line);
	return saved;
}

// What the demo machine would have done, as a line among the events.
static void keyview_said(const char *what) {
	screen_t *s = harness_screen();
	screen_scroll_up(s, KEYVIEW_FIRST_ROW, KEYVIEW_LAST_ROW, PALETTE_TEXT, PALETTE_BACKGROUND);
	screen_puts(s, 0, KEYVIEW_LAST_ROW, what, PALETTE_TEXT, PALETTE_BACKGROUND);
}

static void keyview_switch_on(uint64_t (*clock_us)(void)) {
	(void)clock_us;
	keyview_machine_said = keyview_said;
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
	.files = HARNESS_FILES, // the firmware files (FW*.UF2), the ROM
	.machine = &keyview_machine, // its demo drives and ROMs (keyview_storage.h)
	.disks = &keyview_disks,
	.power_on = keyview_power_on,
	.clear_settings = harness_store_clear,
	.start = keyview_switch_on,
	.run = keyview_run,
	.key = keyview_key,
	.text = true,
	.uncover = keyview_head,
	.bios = &keyview_bios,
};

const harness_machine_t *const harness_machines[] = {&demobox, &trs80, &trs80_64, &terminal, &keyview, NULL};
