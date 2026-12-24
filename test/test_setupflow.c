// The terminal's set-up as it runs (src/ui/setupflow.h): what the harness's
// terminal (test/harness/terminal.txt) does not show: CP/M mode, the keys
// left for the main loop, the frame over the alternate screen, the demo and
// its tune from the frame, and the call window (a dialog over the terminal)
// with widgets of the test's own.

#include <string.h>

#include "palette.h"
#include "setupflow.h"
#include "test.h"
#include "test_helpers.h"

static screen_t screen = {.lines = SCREEN_LINES};
static term_t term;
static screen_stash_t stash;
static uint8_t stash_buf[SETUPFLOW_STASH_BYTES];
static settings_t settings;
static uint32_t now;
static uint8_t registers[32];
static bool chip_attached;
static unsigned restarts, closes, bios_saves, bios_closes, clears, connects;
static bool rows_back_at_close; // what the frame covered was back when bios_closed came
static bool closed_reset;

static uint32_t clock_ms(void) {
	return now;
}
static void nothing(void) {
}
static void restart(void) {
	++restarts;
}
static void demo(unsigned cols, const char *what) {
	screen_clear_line(&screen, 0, PALETTE_TEXT, PALETTE_BACKGROUND);
	screen_puts(&screen, 0, 0, what, PALETTE_TEXT, PALETTE_BACKGROUND);
	(void)cols;
}
static bool attach(bool on) {
	const bool was = chip_attached;
	chip_attached = on;
	return was;
}
static void chip_write(uint8_t reg, uint8_t value) {
	registers[reg] = value;
}
static uint8_t chip_read(uint8_t reg) {
	return registers[reg];
}
static const chip_io_t *chip(void) {
	static const chip_io_t io = {clock_ms, attach, chip_write, chip_read};
	return &io;
}
static const bios_board_t board = {.chip = chip};

static bool shows(const char *want);

// ---- the set-up frame: one widget of the test's own on the Display tab, a
// choice and an action that resets the machine when the frame closes; and on
// the Exit tab the demo.

static struct {
	uint8_t choice;
} test_work, test_opened;

enum { TEST_RESET = 1, TEST_DEMO, TEST_CONNECT };

static const bios_choice_t test_choices = {2, {0, 1}, {"off", "on"}};

static const bios_field_t test_fields[] = {
	{.kind = BIOS_FIELD_CHOICE, .name = "Test row", .offset = 0, .choice = &test_choices},
	{.kind = BIOS_FIELD_ACTION, .name = "Reset the machine", .id = TEST_RESET},
};

static void test_action(bios_t *b, const bios_widget_t *w, uint8_t id) {
	(void)w;
	if (id == TEST_RESET) {
		bios_after(b, BIOS_AFTER_RESET);
	} else if (id == TEST_DEMO) {
		setupflow_demo();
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

static const bios_field_t demo_fields[] = {
	{.kind = BIOS_FIELD_ACTION, .name = "Show the demo", .id = TEST_DEMO},
};

static const bios_widget_t demo_widget = {
	.title = "Demo",
	.tab = BIOS_TAB_EXIT,
	.pane = {.fields = demo_fields, .n = 1},
	.action = test_action,
};

static const bios_widget_t *const test_widgets[] = {&test_widget, &demo_widget};

static bool bios_save(bios_t *b) {
	(void)b;
	++bios_saves;
	return true;
}

static const bios_config_t test_bios = {
	.title = "Test set-up", .widgets = test_widgets, .n = 2, .save = bios_save, .clear_all = true,
};

static void bios_closed(void) {
	++bios_closes;
	rows_back_at_close = shows("TOPLINE") && !shows("Test set-up");
}

static void clear_settings(void) {
	++clears;
}

// ---- the call window: a host typed, Connect closes it

static struct {
	char host[16];
} call_work;

static const bios_field_t call_fields[] = {
	{.kind = BIOS_FIELD_TEXT, .name = "Host", .offset = 0, .max = 15, .flags = BIOS_ENTER, .id = TEST_CONNECT},
	{.kind = BIOS_FIELD_ACTION, .name = "Connect", .id = TEST_CONNECT},
};

static void call_open(bios_t *b, const bios_widget_t *w) {
	(void)b;
	(void)w;
	snprintf(call_work.host, sizeof call_work.host, "bbs");
}

static void call_action(bios_t *b, const bios_widget_t *w, uint8_t id) {
	(void)w;
	if (id == TEST_CONNECT) {
		++connects;
		bios_close(b);
	}
}

static const bios_widget_t call_widget = {
	.title = "Call",
	.tab = BIOS_TAB_LINE,
	.pane = {.fields = call_fields, .n = 2},
	.work = &call_work,
	.size = sizeof call_work,
	.open = call_open,
	.action = call_action,
};

static const bios_widget_t *const call_widgets[] = {&call_widget};
static const bios_config_t call_config = {.title = "Call a host", .widgets = call_widgets, .n = 1};

static const setupflow_config_t config = {
	.screen = &screen, .term = &term, .stash = &stash, .settings = &settings, .now = clock_ms, .show = nothing,
	.restart = restart, .demo = demo, .bios_board = &board, .bios = &test_bios, .bios_closed = bios_closed,
	.clear_settings = clear_settings, .call = &call_config,
};

static void closed(bool reset) {
	++closes;
	closed_reset = reset;
}

static const setupflow_machine_t machine = {.closed = closed};

// Closed, the terminal showing TOPLINE and LOWLINE.
static void ready(const setupflow_machine_t *m) {
	settings_defaults(&settings);
	settings.mode = m ? SETTINGS_MODE_CPM : SETTINGS_MODE_TERMINAL;
	now = 1000;
	memset(registers, 0, sizeof registers);
	chip_attached = m != NULL;
	restarts = closes = bios_saves = bios_closes = clears = connects = 0;
	test_work.choice = 0;
	term = (term_t){0};
	screen_init(&screen, 80, PALETTE_TEXT, PALETTE_BACKGROUND);
	term_init(&term, &screen, 0, SCREEN_ROWS - 1);
	screen_stash_init(&stash, stash_buf, sizeof stash_buf);
	term_set_stash(&term, &stash);
	term_puts(&term, "\x1b[2;1HTOPLINE\x1b[20;1HLOWLINE");
	setupflow_init(&config, m);
}

static void setup_key(void) {
	setupflow_setup_key();
	setupflow_poll();
}

// The SET-UP key, from closed: the frame (bd o62.5.5), opened by the main
// loop.
static void start(const setupflow_machine_t *m) {
	ready(m);
	setupflow_setup_key();
	CHECK(setupflow_due() && !setupflow.active);
	setupflow_poll();
	CHECK(setupflow.active && setupflow.panel == SETUPFLOW_BIOS);
}

static void keys(const char *text) {
	setupflow_feed((const uint8_t *)text, strlen(text));
}

static void key(const char *text) {
	keys(text);
	setupflow_poll();
	now += BIOS_ESC_TIMEOUT_MS;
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

// The SET-UP key opens the frame over every row but the status line. Its
// keys wait in a queue for the main loop; the SET-UP key is its Escape;
// closing it leaves set-up, the rows back before the program is told; Exit's
// restart and Clear all are the board's.
static void test_bios_frame(void) {
	start(NULL);
	CHECK(shows("Test set-up") && shows("Test row") && shows("[off]"));
	CHECK(!shows("TOPLINE") && !shows("LOWLINE"));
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

	// F10 saves it and leaves; nothing before the main loop.
	setup_key();
	keys(" \x1b[21~");
	CHECK_EQ(bios_saves, 0);
	setupflow_poll();
	CHECK_EQ(bios_saves, 1);
	CHECK_EQ(test_work.choice, 1);
	CHECK(!setupflow.active);
	CHECK_EQ(bios_closes, 2);

	// Esc with nothing changed: closed at once, no question.
	setup_key();
	key("\x1b");
	CHECK(!setupflow.active);
	CHECK_EQ(bios_closes, 3);

	// The Exit tab (Shift+Tab, round): Restart the board, the fourth row.
	setup_key();
	key("\x1b[Z");
	CHECK(shows("Restart the board"));
	key("\x1b[B\x1b[B\x1b[B\r");
	CHECK_EQ(restarts, 1);
	CHECK(shows("Restarting..."));
	CHECK_EQ(clears, 0);
	// Clear all saved settings, the fifth, asked twice.
	start(NULL);
	key("\x1b[Z");
	key("\x1b[B\x1b[B\x1b[B\x1b[B\r");
	CHECK_EQ(clears, 0);
	key("y");
	CHECK_EQ(clears, 0);
	key("y");
	CHECK_EQ(clears, 1);
	CHECK_EQ(restarts, 1);
}

// Opened by the host (CSI ? 999 ~) or the program, the frame is the same;
// opened with a message it says it; a second open does nothing.
static void test_bios_open(void) {
	ready(NULL);
	setupflow_open(true);
	CHECK(setupflow.active && setupflow.from_host && setupflow.panel == SETUPFLOW_BIOS);
	CHECK(shows("Test set-up"));
	key("\x1b");
	CHECK(!setupflow.active);
	setupflow_open_bios("Nothing saved");
	CHECK(setupflow.active && !setupflow.from_host && shows("Nothing saved"));
	setupflow_open_bios("Again");
	CHECK(!shows("Again"));
	key("\x1b");
	CHECK(!setupflow.active);
	CHECK(shows("TOPLINE") && shows("LOWLINE"));
}

// The rows under the frame with the alternate screen up: at 80 columns the
// stash holds the main screen and every row the frame covers, so both come
// back; at 132 the frame's have no room and come back blank.
static void test_bios_alternate(void) {
	ready(NULL);
	term_puts(&term, "\x1b[1;1HMAIN\x1b[?1049h\x1b[1;1HALTERNATE");
	setupflow_open(false);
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
	setup_key();
	CHECK(!setupflow.active);
	CHECK(!shows("ALTERNATE")); // no room to keep it
	CHECK_EQ(screen.cols, 132);
	term_puts(&term, "\x1b[?1049l");
	CHECK(shows("MAIN"));
}

// The demo, from the frame's Exit tab: the whole screen until a key, the
// tune on the stopped program's chip, whose registers are back after it (it
// stays attached in CP/M mode only); then the frame again as it was left.
static void test_demo(void) {
	for (unsigned cpm = 0; cpm < 2; ++cpm) {
		start(cpm ? &machine : NULL);
		for (unsigned r = 0; r < 17; ++r) {
			registers[r] = (uint8_t)(r + 1);
		}
		key(" "); // a change, kept through the demo
		key("\x1b[Z");
		CHECK(shows("Show the demo"));
		key("\x1b[E"); // nothing: an unknown key
		key("\x1b[F"); // End: the last row, the demo
		key("\r");
		CHECK_EQ(setupflow.panel, SETUPFLOW_DEMO);
		CHECK(shows("any key: back to set-up"));
		CHECK(chip_attached);
		CHECK(registers[8] != 9 || registers[7] != 8);
		now += SETUPFLOW_DEMO_MS;
		setupflow_poll(); // the other width
		CHECK_EQ(setupflow.panel, SETUPFLOW_DEMO);
		keys("x");
		setupflow_poll();
		CHECK(setupflow.active && setupflow.panel == SETUPFLOW_BIOS);
		CHECK(shows("Test set-up") && shows("Changed"));
		for (unsigned r = 0; r < 17; ++r) {
			CHECK_EQ(registers[r], r + 1);
		}
		CHECK_EQ(chip_attached, cpm);
		// The SET-UP key ends it too.
		key("\r");
		CHECK_EQ(setupflow.panel, SETUPFLOW_DEMO);
		setup_key();
		CHECK(setupflow.active && setupflow.panel == SETUPFLOW_BIOS);
		key("\x1b");
		key("n");
		CHECK(!setupflow.active);
		// The terminal comes back cleared: there is no copy of it.
		CHECK(!shows("TOPLINE"));
	}
}

// In CP/M mode the machine is told when the frame closes: reset where a
// widget asked for it (bios_after).
static void test_bios_machine(void) {
	start(&machine);
	key("\x1b");
	CHECK_EQ(closes, 1);
	CHECK(!closed_reset);
	setupflow_open(false);
	key("\x1b[B\r"); // Reset the machine
	key("\x1b");
	CHECK(!setupflow.active);
	CHECK_EQ(closes, 2);
	CHECK(closed_reset);
	CHECK_EQ(bios_closes, 2);
}

// F11 in terminal mode: the call window, a dialog over the terminal, which
// shows around it. Its keys are queued as the frame's; Esc closes it with
// nothing saved and without the frame's close; its action closes it.
static void test_call(void) {
	ready(NULL);
	setupflow_dial_key();
	CHECK(!setupflow.active);
	setupflow_poll();
	CHECK(setupflow.active && setupflow.panel == SETUPFLOW_CALL);
	CHECK(shows("Call a host") && shows("[bbs_]"));
	CHECK(shows("TOPLINE") && !shows("Test set-up"));
	keys("x");
	CHECK(shows("[bbs_]"));
	setupflow_poll();
	CHECK(shows("[bbsx_]"));
	// F11 again, the SET-UP key's request: nothing while it is open.
	setupflow_dial_key();
	setupflow_poll();
	CHECK_EQ(setupflow.panel, SETUPFLOW_CALL);
	key("\x1b");
	CHECK(!setupflow.active);
	CHECK(shows("TOPLINE") && shows("LOWLINE") && !shows("Call a host"));
	CHECK_EQ(bios_closes + bios_saves + connects, 0);
	// Opened again: as its widget fills it, the edit gone. Return connects.
	setupflow_dial_key();
	setupflow_poll();
	CHECK(shows("[bbs_]"));
	key("\r");
	CHECK_EQ(connects, 1);
	CHECK(!setupflow.active);
	CHECK(shows("LOWLINE"));
	// The SET-UP key is its Escape.
	setupflow_dial_key();
	setupflow_poll();
	setup_key();
	CHECK(!setupflow.active);
	CHECK_EQ(bios_closes + bios_saves, 0);
	// Not over the frame.
	setup_key();
	setupflow_dial_key();
	setupflow_poll();
	CHECK_EQ(setupflow.panel, SETUPFLOW_BIOS);
	key("\x1b");
	// Not in CP/M mode, whose F11 is the machine's reset.
	ready(&machine);
	setupflow_dial_key();
	setupflow_poll();
	CHECK(!setupflow.active);
}

int main(void) {
	RUN(test_bios_frame);
	RUN(test_bios_open);
	RUN(test_bios_alternate);
	RUN(test_demo);
	RUN(test_bios_machine);
	RUN(test_call);
	return tests_done();
}
