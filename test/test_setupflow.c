// SET-UP as it runs (src/ui/setupflow.h): what the harness's terminal
// (test/harness/terminal.txt) does not show: CP/M mode, the Drives panel, a
// save that fails, the modem's panel, what is left for the main loop, and the
// set-up frame it hosts (bd o62.5) with a widget of the test's own.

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
static uint32_t now;
static uint8_t registers[32];
static bool chip_attached, store_fails;
static unsigned restarts, stores, applies, closes, modem_runs, modem_unsaved;
static unsigned bios_saves, bios_closes, clears;
static bool rows_back_at_close; // what the frame covered was back when bios_closed came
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
static void apply(const settings_t *s) {
	(void)s;
	++applies;
}
static void demo(unsigned cols, const char *what) {
	(void)cols;
	(void)what;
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

static bool shows(const char *want);

// ---- the set-up frame: one widget of the test's own on the Display tab, a
// choice and an action that resets the machine when the frame closes.

static struct {
	uint8_t choice;
} test_work, test_opened;

enum { TEST_RESET = 1 };

static const bios_choice_t test_choices = {2, {0, 1}, {"off", "on"}};

static const bios_field_t test_fields[] = {
	{.kind = BIOS_FIELD_CHOICE, .name = "Test row", .offset = 0, .choice = &test_choices},
	{.kind = BIOS_FIELD_ACTION, .name = "Reset the machine", .id = TEST_RESET},
};

static void test_action(bios_t *b, const bios_widget_t *w, uint8_t id) {
	(void)w;
	if (id == TEST_RESET) {
		bios_after(b, BIOS_AFTER_RESET);
	}
}

static const bios_widget_t test_widget = {
	.title = "Test widget",
	.tab = BIOS_TAB_DISPLAY,
	.pane = {.fields = test_fields, .n = 2},
	.work = &test_work,
	.opened = &test_opened,
	.size = sizeof test_work,
	.action = test_action,
};

static const bios_widget_t *const test_widgets[] = {&test_widget};

static bool bios_save(bios_t *b) {
	(void)b;
	++bios_saves;
	return true;
}

static const bios_config_t test_bios = {
	.title = "Test set-up", .widgets = test_widgets, .n = 1, .save = bios_save, .clear_all = true,
};

static void bios_closed(void) {
	++bios_closes;
	rows_back_at_close = shows("TOPLINE") && !shows("Test set-up");
}

static void clear_settings(void) {
	++clears;
}

static const setupflow_config_t config = {
	.screen = &screen, .term = &term, .stash = &stash, .title = "test", .settings = &settings,
	.now = clock_ms, .show = nothing, .busy = nothing, .restart = restart, .store = store, .apply = apply,
	.demo = demo, .sound_present = present, .sound_attach = attach, .sound_write = chip_write,
	.sound_read = chip_read, .modem = &modem, .modem_open = modem_open, .modem_unsaved = modem_left_unsaved,
	.bios = &test_bios, .bios_closed = bios_closed, .clear_settings = clear_settings,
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
	now = 1000;
	memset(registers, 0, sizeof registers);
	chip_attached = m != NULL;
	store_fails = false;
	restarts = stores = applies = closes = modem_runs = modem_unsaved = 0;
	bios_saves = bios_closes = clears = 0;
	test_work.choice = 0;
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

// A change on the page that restarts nothing: the Baud rate's next (the
// first row is the Port, which does).
#define CHANGE "\x1b[B "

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
	key(CHANGE);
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
	key("\x1b[B\x1b[B "); // Data/parity/stop
	setup_key();
	CHECK(setupflow.active && setupflow.panel == SETUPFLOW_MAIN && shows("Save the changes?"));
	keys("y");
	CHECK_EQ(stores, 0); // the main loop's
	setupflow_poll();
	CHECK(!setupflow.active);
	CHECK_EQ(stores, 1);
	CHECK_EQ(applies, 1);
	CHECK_EQ(settings.framing, 1);

	// What the host set stays in use through the page's F10 (whose apply
	// sets the terminal's modes), and is no change; it is the set-up frame's
	// to keep for power-on.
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
		key(CHANGE);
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
	key(CHANGE);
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

// What starts from power-on only, of the page's: the Port (the Mode is the
// set-up frame's, which restarts by itself).
static void test_restarts(void) {
	start(NULL);
	setupflow.ui.values.port = SETTINGS_PORT_WIFI;
	key("s");
	CHECK_EQ(stores, 1);
	CHECK_EQ(restarts, 1);
	CHECK_EQ(applies, 0);
	// R is the set-up frame's now (its Exit tab): nothing here.
	start(NULL);
	key("r");
	CHECK_EQ(restarts, 0);
	CHECK(setupflow.active);
}

// The rows under the frame with the alternate screen up: at 80 columns the
// stash holds the main screen and every row the frame covers, so both come
// back; at 132 the frame's have no room and come back blank.
static void test_bios_alternate(void) {
	start(NULL);
	key("\x1b");
	term_puts(&term, "\x1b[1;1HMAIN\x1b[?1049h\x1b[1;1HALTERNATE");
	setupflow_open(false);
	key("b");
	CHECK_EQ(setupflow.panel, SETUPFLOW_BIOS);
	CHECK(!shows("ALTERNATE"));
	setup_key(); // as Esc: nothing changed, so it closes
	CHECK(!setupflow.active);
	CHECK(shows("ALTERNATE"));
	term_puts(&term, "\x1b[?1049l");
	CHECK(shows("MAIN") && !shows("ALTERNATE"));

	term_set_columns(&term, 132);
	term_puts(&term, "\x1b[1;120HMAIN\x1b[?1049h\x1b[1;120HALTERNATE");
	setupflow_open(false);
	key("b");
	CHECK_EQ(setupflow.panel, SETUPFLOW_BIOS);
	setup_key();
	CHECK(!setupflow.active);
	CHECK(!shows("ALTERNATE")); // no room to keep it
	CHECK_EQ(screen.cols, 132);
	term_puts(&term, "\x1b[?1049l");
	CHECK(shows("MAIN"));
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

// B: the set-up frame over every row but the status line. Its keys wait in
// a queue for the main loop; the SET-UP key is its Escape; closing it leaves
// SET-UP, the rows back before the program is told; Exit's restart and Clear
// all are the board's.
static void test_bios_frame(void) {
	start(NULL);
	key("\x1b");
	term_puts(&term, "\x1b[2;1HTOPLINE\x1b[20;1HLOWLINE");
	setupflow_open(false);
	CHECK(shows("TOPLINE") && !shows("LOWLINE")); // the page covers the bottom rows
	keys("b");
	CHECK_EQ(setupflow.panel, SETUPFLOW_MAIN); // the main loop's
	setupflow_poll();
	CHECK_EQ(setupflow.panel, SETUPFLOW_BIOS);
	CHECK(shows("Test set-up") && shows("Test row") && shows("[off]"));
	CHECK(!shows("TOPLINE") && !shows("LOWLINE") && !shows("SET-UP"));
	// Queued: a change only in the main loop.
	keys(" ");
	CHECK_EQ(test_work.choice, 0);
	setupflow_poll();
	CHECK_EQ(test_work.choice, 1);
	CHECK(shows("[on]"));
	// The SET-UP key is its Escape: with a change it asks; N drops it.
	setup_key();
	CHECK(setupflow.active && shows("Save the changes?"));
	keys("n");
	setupflow_poll();
	CHECK(!setupflow.active);
	CHECK_EQ(test_work.choice, 0);
	CHECK_EQ(bios_saves, 0);
	CHECK_EQ(bios_closes, 1);
	CHECK(rows_back_at_close);
	CHECK(shows("TOPLINE") && shows("LOWLINE"));
	CHECK_EQ(stores + applies + restarts, 0); // not the page's save

	// F10 saves it and leaves; nothing before the main loop.
	setupflow_open(false);
	key("b");
	keys(" \x1b[21~");
	CHECK_EQ(bios_saves, 0);
	setupflow_poll();
	CHECK_EQ(bios_saves, 1);
	CHECK_EQ(test_work.choice, 1);
	CHECK(!setupflow.active);
	CHECK_EQ(bios_closes, 2);

	// Esc with nothing changed: closed at once, no question.
	setupflow_open(false);
	key("b");
	key("\x1b");
	CHECK(!setupflow.active);
	CHECK_EQ(bios_closes, 3);

	// The Exit tab (Shift+Tab, round): Restart the board, the fourth row.
	setupflow_open(false);
	key("b");
	key("\x1b[Z");
	CHECK(shows("Restart the board"));
	key("\x1b[B\x1b[B\x1b[B\r");
	CHECK_EQ(restarts, 1);
	CHECK(shows("Restarting..."));
	CHECK_EQ(clears, 0);
	// Clear all saved settings, the fifth, asked twice.
	start(NULL);
	key("b");
	key("\x1b[Z");
	key("\x1b[B\x1b[B\x1b[B\x1b[B\r");
	CHECK_EQ(clears, 0);
	key("y");
	CHECK_EQ(clears, 0);
	key("y");
	CHECK_EQ(clears, 1);
	CHECK_EQ(restarts, 1);

	// Not with changes on the page: they are saved (F10) or undone first.
	start(NULL);
	key(" ");
	key("b");
	CHECK_EQ(setupflow.panel, SETUPFLOW_MAIN);
	CHECK(shows("Save (F10) or undo the changes here first"));
	key(" ");
	key("b");
	CHECK_EQ(setupflow.panel, SETUPFLOW_BIOS);
	key("\x1b");
	CHECK(!setupflow.active);
}

// In CP/M mode the machine is told when the frame closes: reset where a
// widget asked for it (bios_after).
static void test_bios_machine(void) {
	start(&machine);
	key("b");
	key("\x1b");
	CHECK_EQ(closes, 1);
	CHECK(!closed_reset);
	setupflow_open(false);
	key("b");
	key("\x1b[B\r"); // Reset the machine
	key("\x1b");
	CHECK(!setupflow.active);
	CHECK_EQ(closes, 2);
	CHECK(closed_reset);
	CHECK_EQ(bios_closes, 2);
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
	RUN(test_bios_alternate);
	RUN(test_modem);
	RUN(test_chip);
	RUN(test_bios_frame);
	RUN(test_bios_machine);
	RUN(test_machine);
	return tests_done();
}
