// SET-UP as it runs (src/ui/setupflow.h): what the harness's terminal
// (test/harness/terminal.txt) does not show: CP/M mode, the Drives panel, a
// save that fails, the modem's panel, and what is left for the main loop.

#include <string.h>

#include "diskio_ram.h"
#include "drives.h"
#include "ff.h"
#include "palette.h"
#include "setupflow.h"
#include "test.h"
#include "test_helpers.h"

static screen_t screen;
static term_t term;
static screen_stash_t stash;
static uint8_t stash_buf[SETUPFLOW_STASH_BYTES];
static settings_t settings;
static uint8_t display; // the mode shown
static unsigned modes;
static uint32_t now;
static uint8_t registers[32];
static bool chip_attached, store_fails;
static unsigned restarts, stores, applies, closes, modem_runs, modem_unsaved;
static bool closed_reset, closed_changed, closed_restart;

static uint32_t clock_ms(void) {
	return now;
}
static void nothing(void) {
}
static void restart(void) {
	++restarts;
}
static bool store(const settings_t *s) {
	if (store_fails) {
		return false;
	}
	++stores;
	settings = *s;
	return true;
}
static void set_display(uint8_t value) {
	display = value;
	++modes;
}
static void apply(const settings_t *s) {
	(void)s;
	++applies;
}
static void demo(unsigned cols, const char *what) {
	(void)cols;
	(void)what;
}
static void palette(const settings_t *s) {
	(void)s;
}
static void level(uint8_t value) {
	(void)value;
}
static bool present(void) {
	return true;
}
static void attach(bool on) {
	chip_attached = on;
}
static void chip_write(uint8_t reg, uint8_t value) {
	registers[reg] = value;
}
static uint8_t chip_read(uint8_t reg) {
	return registers[reg];
}
static uint32_t secs(void) {
	return 1500000000;
}
static void set_secs(uint32_t value) {
	(void)value;
}

static void modem_draw(screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border) {
	screen_frame(s, top, 5, "The modem", fg, bg, border);
}
static int modem_input(uint8_t c, uint32_t now_ms) {
	(void)now_ms;
	return c == 'x' ? 2 : c == 'w' ? 3 : 0;
}
static int modem_tick(uint32_t now_ms) {
	(void)now_ms;
	return 0;
}
static void modem_run(int action) {
	++modem_runs;
	if (action == 2) {
		setupflow_main("Back");
	}
}
static void modem_open(const settings_t *edited) {
	CHECK(edited == &setupflow.ui.values);
}
static void modem_left_unsaved(void) {
	++modem_unsaved;
}
static const setupflow_panel_t modem = {
	.rows = 5, .later = 1u << 3, .draw = modem_draw, .input = modem_input, .tick = modem_tick, .run = modem_run,
};

static unsigned looks;
static void hardware_look(void) {
	++looks;
}
static bool hardware(unsigned i, char name[HWLIST_NAME_MAX + 1], char text[HWLIST_TEXT_MAX]) {
	if (i == 0) {
		strcpy(name, "CPU");
		snprintf(text, HWLIST_TEXT_MAX, "looked at %u, %u MHz", looks, now < 5000 ? 1 : 2);
	} else {
		snprintf(name, HWLIST_NAME_MAX + 1, "Part %u", i);
	}
	return i <= 30;
}

static const setupflow_config_t config = {
	.hardware = hardware, .hardware_look = hardware_look,
	.screen = &screen, .term = &term, .stash = &stash, .title = "test", .settings = &settings,
	.set_display = set_display,
	.now = clock_ms, .show = nothing, .busy = nothing, .restart = restart, .store = store, .apply = apply,
	.demo = demo, .palette = palette, .bell_level = level, .bell = nothing, .sound_level = level,
	.sound_stereo = level, .sound_present = present, .sound_attach = attach, .sound_write = chip_write,
	.sound_read = chip_read, .time = secs, .set_time = set_secs, .time_kept = present, .modem = &modem,
	.modem_open = modem_open, .modem_unsaved = modem_left_unsaved,
};

static void closed(bool reset, bool changed, bool disks_gone) {
	++closes;
	closed_reset = reset;
	closed_changed = changed;
	closed_restart = disks_gone;
}

static const drivepanel_program_t drives_text = {.drives_title = "The drives", .disks_title = "The disks",
	.no_disks = "None yet: N makes one"};
static const setupflow_machine_t machine = {.drives = &drives_text, .closed = closed};

static void start(const setupflow_machine_t *m) {
	settings_defaults(&settings);
	settings.mode = m ? SETTINGS_MODE_CPM : SETTINGS_MODE_TERMINAL;
	display = settings.display;
	now = 1000;
	memset(registers, 0, sizeof registers);
	chip_attached = m != NULL;
	store_fails = false;
	restarts = stores = applies = closes = modem_runs = modem_unsaved = modes = 0;
	term = (term_t){0};
	screen_init(&screen, 80, PALETTE_TEXT, PALETTE_BACKGROUND);
	term_init(&term, &screen, 0, SCREEN_ROWS - 1);
	screen_stash_init(&stash, stash_buf, sizeof stash_buf);
	term_set_stash(&term, &stash);
	setupflow_init(&config, m);
	setupflow_setup_key();
	CHECK(setupflow_due() && !setupflow.active);
	setupflow_poll();
	CHECK(setupflow.active);
}

static void keys(const char *text) {
	setupflow_feed((const uint8_t *)text, strlen(text));
}

static void key(const char *text) {
	keys(text);
	setupflow_poll();
	now += PANEL_ESC_TIMEOUT_MS;
	setupflow_poll();
}

static bool shows(const char *want) {
	for (unsigned r = 0; r < SCREEN_ROWS; ++r) {
		char text[SCREEN_MAX_COLS + 1] = "";
		for (unsigned c = 0; c < screen.cols; ++c) {
			uint8_t g = screen_glyph(&screen, c, r);
			text[c] = (char)(g ? g : ' ');
		}
		if (strstr(text, want)) {
			return true;
		}
	}
	return false;
}

// Keys come from inside the USB stack: a save waits for the main loop, and
// the keys after it are dropped.
static void test_later(void) {
	start(NULL);
	keys("sv");
	CHECK_EQ(stores, 0);
	CHECK(setupflow.active && setupflow.panel == SETUPFLOW_MAIN);
	setupflow_poll();
	CHECK_EQ(stores, 1);
	CHECK_EQ(applies, 1);
	CHECK(!setupflow.active && !setupflow_due());
	// The SET-UP key wins over work that waits.
	start(NULL);
	keys("s");
	setupflow_setup_key();
	setupflow_poll();
	CHECK(!setupflow.active);
	CHECK_EQ(stores, 0);
}

static void setup_key(void) {
	setupflow_setup_key();
	setupflow_poll();
}

// With changes each way out asks: N drops them, Y saves them, Escape or the
// key again is back. What an open panel changed is dropped by the key.
static void test_leaving(void) {
	start(NULL);
	key(" ");
	CHECK(shows("Not saved yet"));
	setup_key();
	CHECK(setupflow.active && shows("Save the changes? Y / N"));
	setup_key();
	CHECK(setupflow.active && !shows("Save the changes?") && shows("Not saved yet"));
	key("\x1b");
	CHECK(shows("Save the changes?"));
	key("\x1b");
	CHECK(setupflow.active && !shows("Save the changes?"));
	key("\x1b");
	key("n");
	CHECK(!setupflow.active);
	CHECK_EQ(stores + applies, 0);

	start(NULL);
	key("\x1b[B "); // Local echo
	key("v");
	key("\x1b[B\x1b[B\x1b[C"); // another color
	setup_key();
	CHECK(setupflow.active && setupflow.panel == SETUPFLOW_MAIN && shows("Save the changes?"));
	keys("y");
	CHECK_EQ(stores, 0); // the main loop's
	setupflow_poll();
	CHECK(!setupflow.active);
	CHECK_EQ(stores, 1);
	CHECK_EQ(applies, 1);
	CHECK_EQ(settings.local_echo, 1);
	CHECK_EQ(settings.colors, 0);

	// Only the panel's changes: nothing to ask.
	start(NULL);
	key("v");
	key("\x1b[B\x1b[B\x1b[C");
	setup_key();
	CHECK(!setupflow.active);

	// What the host set is saved by F10, but is no change.
	start(NULL);
	key("\x1b");
	term_puts(&term, "\x1b[20h");
	setupflow_open(false);
	CHECK(!shows("Not saved"));
	key("\x1b[21~");
	CHECK(!setupflow.active);
	CHECK_EQ(settings.newline, 1);

	// W, in CP/M mode.
	for (unsigned yes = 0; yes < 2; ++yes) {
		start(&machine);
		key(" ");
		key("w");
		CHECK(setupflow.active && shows("Save the changes?"));
		key(yes ? "y" : "n");
		CHECK(!setupflow.active);
		CHECK_EQ(stores, yes);
		CHECK_EQ(closes, 1);
		CHECK(closed_reset);
	}
	// Not after a save that failed on the way there.
	start(&machine);
	key(" ");
	key("w");
	store_fails = true;
	key("y");
	CHECK(shows("Saving to flash failed") && shows("Not saved yet"));
	store_fails = false;
	key("s");
	CHECK_EQ(closes, 1);
	CHECK(!closed_reset);
}

static void test_save_fails(void) {
	start(NULL);
	store_fails = true;
	key("s");
	CHECK(setupflow.active);
	CHECK(shows("Saving to flash failed"));
	CHECK_EQ(applies, 0);
	store_fails = false;
	key("s");
	CHECK(!setupflow.active);
}

// What starts from power-on only: the mode and the port.
static void test_restarts(void) {
	start(NULL);
	setupflow.ui.values.mode = SETTINGS_MODE_CPM;
	key("s");
	CHECK_EQ(stores, 1);
	CHECK_EQ(restarts, 1);
	CHECK_EQ(applies, 0);
	CHECK_EQ(settings.display_was, SETTINGS_DISPLAY_NONE);
	start(NULL);
	setupflow.ui.values.port = SETTINGS_PORT_WIFI;
	key("s");
	CHECK_EQ(restarts, 1);
	// R saves nothing.
	start(NULL);
	key("r");
	CHECK_EQ(restarts, 1);
	CHECK_EQ(stores, 0);
}

// Choose a display mode in the Video panel, up to its Return.
static void choose(uint8_t value) {
	key("v");
	setupflow.video.values.display = value;
	keys("\r");
}

// A new display mode: shown from the main loop, kept only with a key, and
// saved from SET-UP's page, without a restart (the rest is in the harness's script).
static void test_display(void) {
	start(NULL);
	settings.display_was = SETTINGS_DISPLAY_800; // as if an old record's were left
	setupflow_open(false);
	choose(SETTINGS_DISPLAY_640X480);
	CHECK_EQ(modes, 0);
	setupflow_poll();
	CHECK_EQ(modes, 1);
	CHECK_EQ(display, SETTINGS_DISPLAY_640X480);
	CHECK_EQ(setupflow.panel, SETUPFLOW_ASK);
	CHECK(shows("Display: 640x480") && shows("Back to 1024x600 in 20 s") && !shows("SET-UP"));
	CHECK_EQ(stores, 0);
	keys("\x1b[");
	setupflow_poll();
	CHECK_EQ(setupflow.panel, SETUPFLOW_ASK); // half a key
	keys("A");
	setupflow_poll();
	CHECK_EQ(setupflow.panel, SETUPFLOW_MAIN);
	CHECK(shows("Not saved yet"));
	CHECK_EQ(stores, 0);
	key("s");
	CHECK(!setupflow.active);
	CHECK_EQ(stores, 1);
	CHECK_EQ(applies, 1);
	CHECK_EQ(restarts, 0);
	CHECK_EQ(modes, 1);
	CHECK_EQ(settings.display, SETTINGS_DISPLAY_640X480);
	CHECK_EQ(settings.display_was, SETTINGS_DISPLAY_NONE);

	// Escape, the SET-UP key and F11 are keys too.
	for (unsigned k = 0; k < 3; ++k) {
		start(&machine);
		choose(SETTINGS_DISPLAY_800);
		setupflow_poll();
		CHECK_EQ(setupflow.panel, SETUPFLOW_ASK);
		if (k == 0) {
			key("\x1b");
		} else {
			(k == 1 ? setupflow_setup_key : setupflow_dial_key)();
			setupflow_poll();
		}
		CHECK(setupflow.active && setupflow.panel == SETUPFLOW_MAIN);
		key("s");
		CHECK(!setupflow.active);
		CHECK_EQ(settings.display, SETTINGS_DISPLAY_800);
		CHECK_EQ(closes, 1);
	}

	// No key: the old mode, the panel with its other choices, and SET-UP as
	// it was.
	start(NULL);
	setupflow.ui.values.backspace = 0x08;
	choose(SETTINGS_DISPLAY_800);
	setupflow.video.values.colors = 2;
	setupflow_poll();
	now += DISPLAYASK_MS;
	setupflow_poll();
	CHECK_EQ(display, SETTINGS_DISPLAY_DEFAULT);
	CHECK_EQ(setupflow.panel, SETUPFLOW_VIDEO);
	CHECK_EQ(setupflow.video.values.display, SETTINGS_DISPLAY_DEFAULT);
	CHECK_EQ(setupflow.video.values.colors, 2);
	CHECK_EQ(setupflow.ui.values.display, SETTINGS_DISPLAY_DEFAULT);
	CHECK_EQ(setupflow.ui.values.backspace, 0x08);
	CHECK(shows("No key came"));
	CHECK_EQ(stores, 0);

	// Kept, but not saved: each way out but the save's goes back.
	for (unsigned k = 0; k < 3; ++k) {
		start(&machine);
		key("v");
		key("\x1b[C\r");
		CHECK_EQ(setupflow.panel, SETUPFLOW_ASK);
		key("x");
		CHECK(shows("Not saved yet"));
		CHECK(display != SETTINGS_DISPLAY_DEFAULT);
		CHECK_EQ(display, setupflow.ui.values.display);
		if (k < 2) {
			key(k ? "w" : "\x1b");
		} else {
			setup_key();
		}
		CHECK(setupflow.active && shows("Save the changes?"));
		CHECK(display != SETTINGS_DISPLAY_DEFAULT);
		key("n");
		CHECK(!setupflow.active);
		CHECK_EQ(display, SETTINGS_DISPLAY_DEFAULT);
		CHECK_EQ(modes, 2);
		CHECK_EQ(stores, 0);
	}

	// A save that fails leaves the mode, asked about once.
	start(NULL);
	choose(SETTINGS_DISPLAY_800);
	setupflow_poll();
	key("x");
	store_fails = true;
	key("s");
	CHECK(shows("Saving to flash failed"));
	CHECK_EQ(display, SETTINGS_DISPLAY_800);
	store_fails = false;
	key("s");
	CHECK(!setupflow.active);
	CHECK_EQ(modes, 1);

	// Together with a setting that restarts.
	start(NULL);
	setupflow.ui.values.mode = SETTINGS_MODE_CPM;
	choose(SETTINGS_DISPLAY_800);
	setupflow_poll();
	key("x");
	CHECK_EQ(restarts, 0);
	key("s");
	CHECK_EQ(restarts, 1);
	CHECK_EQ(settings.display, SETTINGS_DISPLAY_800);
}

// The alternate screen at 132 columns through a mode with room for 80, and
// the demo in it.
static void test_display_columns(void) {
	start(NULL);
	key("\x1b");
	term_set_columns(&term, 132);
	term_puts(&term, "\x1b[1;120HMAIN\x1b[?1049h\x1b[1;120HALTERNATE");
	settings.columns = 132;
	setupflow_open(false);
	choose(SETTINGS_DISPLAY_720X480);
	setupflow_poll();
	CHECK_EQ(setupflow.panel, SETUPFLOW_ASK);
	CHECK_EQ(screen.cols, 80);
	key("x");
	key("\x1b");
	key("n");
	CHECK_EQ(screen.cols, 132);
	CHECK(shows("ALTERNATE"));
	term_puts(&term, "\x1b[?1049l");
	CHECK(shows("MAIN") && !shows("ALTERNATE"));

	setupflow_open(false);
	choose(SETTINGS_DISPLAY_720X480);
	setupflow_poll();
	key("x");
	key("t");
	key("x");
	CHECK_EQ(setupflow.panel, SETUPFLOW_MAIN);
	CHECK_EQ(screen.cols, 80);
	key("\x1b");
	key("n");
	CHECK_EQ(screen.cols, 132);
	CHECK(!shows("MAIN")); // the demo cleared it
}

// The program's own panel.
static void test_modem(void) {
	start(NULL);
	settings.port = SETTINGS_PORT_WIFI;
	setupflow_open(false);
	setup_select(&setupflow.ui, offsetof(settings_t, port));
	key("\r");
	CHECK_EQ(setupflow.panel, SETUPFLOW_MODEM);
	CHECK(shows("The modem"));
	CHECK(!shows("SET-UP"));
	keys("wx"); // w for the main loop, so x is dropped
	CHECK_EQ(modem_runs, 0);
	setupflow_poll();
	CHECK_EQ(modem_runs, 1);
	keys("x"); // at once
	CHECK_EQ(modem_runs, 2);
	CHECK(shows("SET-UP") && shows("Back"));

	// Left without saving, the modem is told (to undo a network the panel
	// joined); saved, it is not.
	CHECK_EQ(modem_unsaved, 0);
	key("\x1b");
	CHECK(!setupflow.active);
	CHECK_EQ(modem_unsaved, 1);
	setupflow_open(false);
	key("\x1b[21~"); // F10
	CHECK(!setupflow.active);
	CHECK_EQ(stores, 1);
	CHECK_EQ(modem_unsaved, 1);
}

// The chip is the stopped program's: its registers are back after the chime
// and the demo, and it stays attached in CP/M mode only.
static void test_chip(void) {
	for (unsigned cpm = 0; cpm < 2; ++cpm) {
		start(cpm ? &machine : NULL);
		for (unsigned r = 0; r < 17; ++r) {
			registers[r] = (uint8_t)(r + 1);
		}
		key("t");
		CHECK_EQ(setupflow.panel, SETUPFLOW_DEMO);
		CHECK(chip_attached);
		CHECK(registers[8] != 9 || registers[7] != 8);
		setupflow_setup_key();
		setupflow_poll();
		CHECK(setupflow.active && setupflow.panel == SETUPFLOW_MAIN);
		for (unsigned r = 0; r < 17; ++r) {
			CHECK_EQ(registers[r], r + 1);
		}
		CHECK_EQ(chip_attached, cpm);
	}
}

// What the machine is told when it closes.
// H: the hardware found, looked at once and listed again now and then.
static void test_hardware_page(void) {
	start(NULL);
	looks = 0;
	now = 1000;
	keys("h");
	setupflow_poll();
	CHECK_EQ(setupflow.panel, SETUPFLOW_HARDWARE);
	CHECK(shows("looked at 1, 1 MHz"));
	now = 5000;
	CHECK(setupflow_due());
	setupflow_poll();
	CHECK(shows("looked at 1, 2 MHz"));
	// More than the box has rows: it scrolls, and only Escape leaves.
	keys("x\r");
	setupflow_poll();
	CHECK_EQ(setupflow.panel, SETUPFLOW_HARDWARE);
	CHECK(shows("2 MHz") && !shows("Part 30"));
	keys("\x1b[B");
	CHECK(!shows("2 MHz") && shows("Part 1 "));
	keys("\x1b[A\x1b[A");
	CHECK(shows("2 MHz"));
	keys("\x1b[4~");
	CHECK(shows("Part 30"));
	keys("\x1b[5~");
	CHECK(!shows("Part 30"));
	keys("\x1b[6~\x1b[B");
	CHECK(shows("Part 30"));
	keys("\x1b[1~");
	CHECK(shows("2 MHz"));
	keys("\x1b");
	now += PANEL_ESC_TIMEOUT_MS;
	setupflow_poll();
	CHECK_EQ(setupflow.panel, SETUPFLOW_MAIN);
	CHECK(setupflow.active && !shows("2 MHz"));
}

static void test_machine(void) {
	start(&machine);
	key("n"); // telnet is terminal mode's
	CHECK_EQ(setupflow.panel, SETUPFLOW_MAIN);
	key("\x1b");
	CHECK_EQ(closes, 1);
	CHECK(!closed_reset && !closed_changed && !closed_restart);
	start(&machine);
	key("w");
	CHECK_EQ(closes, 1);
	CHECK(closed_reset && !closed_changed && !closed_restart);

	static const drives_geometry_t geometry[] = {DRIVES_GEOMETRY("360 KB floppy", "360", 40, 2, 9, 512, 1, true)};
	static const drives_slot_t slots[] = {{"A", DRIVES_TAKES(1), .unit = 0}};
	static const drives_config_t disks = {.dir = "/PC", .ext = "IMG", .drives = 1, .formats = 1, .blank = 0xf6,
		.geometry = geometry, .slots = slots};
	static FATFS fs;
	static uint8_t buf[4096];
	diskio_ram_init(64u * 1024 * 1024 / 512);
	const MKFS_PARM opt = {.fmt = FM_FAT32, .au_size = 512};
	CHECK_EQ(f_mkfs("", &opt, buf, sizeof buf), FR_OK);
	CHECK_EQ(f_mount(&fs, "", 1), FR_OK);
	drives_init(&disks);
	CHECK_EQ(drives_create("DOS", 1, buf, sizeof buf, NULL, NULL), DRIVES_OK);
	start(&machine);
	key("d");
	CHECK(shows("The drives"));
	key("\x1b");
	CHECK_EQ(setupflow.panel, SETUPFLOW_MAIN);
	key("d");
	key("\x1b[C"); // DOS in A
	keys("\r");
	CHECK(drives_name(0) == NULL); // not from inside the USB stack
	setupflow_poll();
	CHECK(drives_name(0) && strcmp(drives_name(0), "DOS") == 0);
	setupflow_setup_key();
	setupflow_poll();
	CHECK_EQ(closes, 1);
	CHECK(!closed_reset && closed_changed && !closed_restart);
	// Forgotten by the next time.
	setupflow_open(false);
	key("\x1b");
	CHECK_EQ(closes, 2);
	CHECK(!closed_changed);
	drives_unmount_all();
	f_unmount("");
	diskio_ram_free();
}

int main(void) {
	RUN(test_later);
	RUN(test_leaving);
	RUN(test_save_fails);
	RUN(test_restarts);
	RUN(test_display);
	RUN(test_display_columns);
	RUN(test_modem);
	RUN(test_chip);
	RUN(test_hardware_page);
	RUN(test_machine);
	return tests_done();
}
