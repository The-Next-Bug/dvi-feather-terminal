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
#include "letnipc.h"
#include "maclc.h"
#include "model4.h"
#include "pc.h"
#include "textrows.h"
#include "speaker.h"
#include "trs80.h"
#include "trs80_picture.h"

static void demobox_picture(video_guest_t *guest, unsigned w, unsigned h, unsigned bottom) {
	*guest = (video_guest_t){.line = gfx_cells_line, .ctx = demobox_video(w, h, bottom)};
}

// Its set-up (demobox_bios, bd o62.12.1) and the settings store, as main.c
// has them: the platform's sections only; with nothing saved, set-up first.
static bool demobox_power_on(bool new_board) {
	if (new_board) {
		harness_store_clear();
	}
	const uint8_t mode = harness_display(); // a new board in the script's mode
	const bool saved = bios_store_bind(&demobox_bios, &harness_store_slots);
	if (!saved) {
		bios_display.display = mode;
	}
	const bios_board_t *board = harness_bios_board();
	board->video_mode(bios_display.display);
	board->colors(bios_display.colors, bios_display.palette);
	board->status_line(bios_display.status_line);
	return saved;
}

static const harness_machine_t demobox = {
	.name = "demobox",
	.machine = &demobox_machine,
	.power_on = demobox_power_on,
	.clear_settings = harness_store_clear,
	.bios = &demobox_bios,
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

// Its printer, when the Line tab has it: always ready.
static bool trs80_printer_ready(void) {
	return true;
}
static const trs80_printer_t trs80_printer = {.ready = trs80_printer_ready, .put = harness_printer};

// Its RS-232 port, when the Line tab has that: the script's send and sent.
static uint8_t trs80_line[256];
static size_t trs80_line_len, trs80_line_at;

static void trs80_host(const uint8_t *data, size_t len) {
	if (trs80_line_at == trs80_line_len) {
		trs80_line_at = trs80_line_len = 0;
	}
	for (size_t i = 0; i < len && trs80_line_len < sizeof trs80_line; ++i) {
		trs80_line[trs80_line_len++] = data[i];
	}
}
static bool trs80_line_get(uint8_t *c) {
	if (trs80_line_at == trs80_line_len) {
		return false;
	}
	*c = trs80_line[trs80_line_at++];
	return true;
}
static bool trs80_line_put(uint8_t c) {
	harness_sent(c);
	return true;
}
static const trs80_serial_t trs80_serial = {.get = trs80_line_get, .put = trs80_line_put};

static speaker_t trs80_sound;

static speaker_t *trs80_speaker(void) {
	return &trs80_sound;
}

static void trs80_sound_on(void) {
	speaker_init(&trs80_sound);
	trs80_set_speaker(&trs80_sound);
	trs80_set_clock(harness_clock);
}

static const model4_io_t trs80_io = {.serial = &trs80_serial, .printer = &trs80_printer};

static void trs80_switch_on(uint64_t (*clock_us)(void)) {
	trs80_sound_on();
	model4_start(clock_us, trs80_ram, 128, &trs80_io);
}

static void trs80_64_switch_on(uint64_t (*clock_us)(void)) {
	trs80_sound_on();
	model4_start(clock_us, trs80_ram, 64, &trs80_io);
}

static void trs80_apply(void) {
	model4_apply(text_height(), text_row_height());
}

// In use at once, also under set-up.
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

// Its set-up (model4_bios.c) and the settings store, as main.c has them: read
// at the start; the board's display as set there. A board with nothing saved
// starts from the defaults.
static bool trs80_power_on(bool new_board) {
	if (new_board) {
		harness_store_clear();
	}
	// A new board in the script's mode, as the monitor had it.
	const uint8_t mode = harness_display();
	const bool saved = bios_store_bind(&model4_bios, &harness_store_slots);
	if (!saved) {
		bios_display.display = mode;
	}
	model4_bios_changed = trs80_changed;
	const bios_board_t *board = harness_bios_board();
	board->video_mode(model4_display(bios_display.display));
	board->colors(bios_display.colors, bios_display.palette);
	board->status_line(bios_display.status_line);
	return saved;
}

// As its RAM is BOARD_TRS80_RAM_KB.
#define TRS80_MACHINE(NAME, START) { \
	.name = NAME, \
	.machine = &model4_machine, \
	.disks = &model4_disks, \
	.files = TRS80_ROMS, \
	.start = START, \
	.video = trs80_guest, \
	.status = model4_status_shown, \
	.page = &model4_keys_page, \
	.power_on = trs80_power_on, \
	.clear_settings = harness_store_clear, \
	.bios = &model4_bios, \
	.bios_changed = trs80_changed, \
	.bios_closed = trs80_changed, \
	.run = trs80_pass, \
	.host = trs80_host, \
	.key = trs80_key, \
	.character = trs80_picture_char, \
	.cols = 80, \
	.rows = 24, \
	.speaker = trs80_speaker, \
}
static const harness_machine_t trs80 = TRS80_MACHINE("trs80", trs80_switch_on);
static const harness_machine_t trs80_64 = TRS80_MACHINE("trs80-64k", trs80_64_switch_on);

static const harness_machine_t terminal = {
	.name = "terminal", .program = &terminal_program, .files = ".", .bios_changed = terminal_bios_changed,
};

// letni-pc (apps/letni-pc), as its main.c has it: the memory in the PSRAM
// there, less of it here.
#define PC_RAM_SIZE (2u << 20)

// A machine whose set-up is in the settings store: its settings and display as
// saved. Returns whether they were.
static bool shell_power_on(const bios_config_t *bios, bool new_board) {
	if (new_board) {
		harness_store_clear();
	}
	const uint8_t mode = harness_display();
	const bool saved = bios_store_bind(bios, &harness_store_slots);
	if (!saved) {
		bios_display.display = mode;
	}
	const bios_board_t *board = harness_bios_board();
	board->video_mode(bios_display.display);
	board->colors(bios_display.colors, bios_display.palette);
	board->status_line(bios_display.status_line);
	return saved;
}

static bool pc_power_on(bool new_board) {
	static uint8_t ram[PC_RAM_SIZE], rom_space[LETNIPC_ROM_SPACE];
	_Alignas(uint32_t) static uint8_t vram[LETNIPC_VRAM_SIZE];
	letnipc_memory(ram, sizeof ram, rom_space, vram);
	return shell_power_on(&letnipc_bios, new_board);
}

static void pc_switch_on(uint64_t (*clock_us)(void)) {
	letnipc_start(clock_us, NULL);
}

static void pc_picture(video_guest_t *guest, unsigned w, unsigned h, unsigned bottom) {
	*guest = (video_guest_t){.line = gfx_vga_line, .ctx = letnipc_video(w, h, bottom)};
}

static const harness_machine_t letnipc = {
	.name = "letni-pc",
	.machine = &letnipc_machine,
	.disks = &letnipc_disks,
	.files = HARNESS_FILES,
	.power_on = pc_power_on,
	.clear_settings = harness_store_clear,
	.start = pc_switch_on,
	.video = pc_picture,
	.run = letnipc_run,
	.key = letnipc_key,
	.escape = &letnipc_escape,
	.character = pc_char,
	.cols = 80,
	.rows = 25,
	.bios = &letnipc_bios,
};

// The Macintosh LC (apps/mac). Its ROM is only where the user has put it.
static bool mac_power_on(bool new_board) {
	static uint8_t ram[MACLC_RAM_MAX], rom[MAC_ROM_SIZE];
	_Alignas(uint32_t) static uint8_t vram[MAC_VRAM_SIZE];
	maclc_memory(ram, sizeof ram, rom, vram);
	return shell_power_on(&maclc_bios, new_board);
}

static speaker_t mac_sound;

static speaker_t *mac_speaker(void) {
	return &mac_sound;
}

static uint32_t mac_wall_secs(void) {
	return 1546125600u; // 28 December 2026
}

static void mac_switch_on(uint64_t (*clock_us)(void)) {
	speaker_init(&mac_sound);
	mac_set_sound(&mac_sound);
	maclc_start(clock_us, mac_wall_secs);
}

static void mac_guest_picture(video_guest_t *guest, unsigned w, unsigned h, unsigned bottom) {
	*guest = (video_guest_t){.line = gfx_vga_line, .ctx = maclc_video(w, h, bottom)};
}

static const harness_machine_t mac = {
	.name = "mac",
	.machine = &maclc_machine,
	.disks = &maclc_disks,
	.files = HARNESS_FILES,
	.power_on = mac_power_on,
	.clear_settings = harness_store_clear,
	.start = mac_switch_on,
	.video = mac_guest_picture,
	.run = maclc_run,
	.key = maclc_key,
	.escape = &maclc_escape,
	.bios = &maclc_bios,
	.speaker = mac_speaker,
};

// keyview (apps/keyview), the set-up frame's test bed (bd o62.1): its key
// events as lines in the screen's rows, as keyview.c draws them, and its
// set-up (keyview_bios.c, the same as on a board).
#define KEYVIEW_FIRST_ROW 4 // under its mouse line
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

const harness_machine_t *const harness_machines[] = {&demobox, &trs80, &trs80_64, &terminal, &keyview, &letnipc, &mac, NULL};
