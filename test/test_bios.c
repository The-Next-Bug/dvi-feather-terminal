// bios-ui's frame (src/bios-ui/bios.h, bd o62.1): tabs, rows, keys, the
// save model and the Exit tab, over widgets made up here.
#include "test.h"

#include <stddef.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "bios.h"
#include "bios_widgets.h"
#include "displayask.h"
#include "dvt_macros.h"
#include "screen.h"
#include "settings.h"
#include "bios_test.h"

// ---- a made-up widget on the Display tab

typedef struct {
	uint8_t mode;     // a choice, live
	uint8_t speed;    // a choice that restarts the board
	uint8_t locked;   // fixed while mode is 2
	uint8_t extra;    // shown only while mode is 1
	char name[9];     // a text of 8
	char secret[9];
	uint8_t ip[4];
	uint8_t deep;     // in the sub-pane
} demo_t;

static demo_t demo, demo_opened;
static unsigned applied, actions, saves;
static bool save_works = true;

static const bios_choice_t modes = {3, {0, 1, 2}, {"zero", "one", "two"}};
static const bios_choice_t speeds = {2, {4, 8}, {"4 MHz", "8 MHz"}};

static const bios_field_t sub_fields[] = {
	{.kind = BIOS_FIELD_CHOICE, .name = "Deep", .offset = offsetof(demo_t, deep), .choice = &modes},
};
static const bios_pane_t sub = {.title = "Deeper", .fields = sub_fields, .n = COUNT(sub_fields)};

static const bios_field_t demo_fields[] = {
	{.kind = BIOS_FIELD_CHOICE, .name = "Mode", .offset = offsetof(demo_t, mode), .choice = &modes,
		.flags = BIOS_LIVE, .help = "What the mode is."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Speed", .offset = offsetof(demo_t, speed), .choice = &speeds,
		.flags = BIOS_RESTARTS},
	{.kind = BIOS_FIELD_CHOICE, .name = "Locked", .offset = offsetof(demo_t, locked), .choice = &modes},
	{.kind = BIOS_FIELD_CHOICE, .name = "Extra", .offset = offsetof(demo_t, extra), .choice = &modes},
	{.kind = BIOS_FIELD_TEXT, .name = "Name", .offset = offsetof(demo_t, name), .max = 8},
	{.kind = BIOS_FIELD_SECRET, .name = "Secret", .offset = offsetof(demo_t, secret), .max = 8,
		.flags = BIOS_SPACES},
	{.kind = BIOS_FIELD_ADDRESS, .name = "Address", .offset = offsetof(demo_t, ip)},
	{.kind = BIOS_FIELD_PANE, .name = "More", .pane = &sub},
	{.kind = BIOS_FIELD_ACTION, .name = "Do it", .id = 7},
};
enum { ROW_MODE, ROW_SPEED, ROW_LOCKED, ROW_EXTRA, ROW_NAME, ROW_SECRET, ROW_ADDRESS, ROW_MORE, ROW_DO };

static void demo_defaults(void *work) {
	*(demo_t *)work = (demo_t){.mode = 0, .speed = 4, .name = "board", .ip = {192, 168, 1, 10}};
}

static const char *demo_fixed(const bios_t *b, const bios_widget_t *w, const bios_field_t *f, char *in_use,
	size_t n) {
	(void)b;
	const demo_t *d = w->work;
	if (f->offset == offsetof(demo_t, locked) && d->mode == 2) {
		snprintf(in_use, n, "one");
		return "mode two";
	}
	return NULL;
}

static bool demo_shown(const bios_t *b, const bios_widget_t *w, const bios_field_t *f) {
	(void)b;
	return f->offset != offsetof(demo_t, extra) || f->kind != BIOS_FIELD_CHOICE || ((demo_t *)w->work)->mode == 1;
}

static void demo_apply(bios_t *b, const bios_widget_t *w) {
	(void)b;
	(void)w;
	++applied;
}

static void demo_action(bios_t *b, const bios_widget_t *w, uint8_t id) {
	(void)w;
	CHECK_EQ(id, 7);
	++actions;
	bios_message(b, "Done it.");
}

static const bios_widget_t demo_widget = {
	.title = "Demo",
	.tab = BIOS_TAB_DISPLAY,
	.pane = {.fields = demo_fields, .n = COUNT(demo_fields)},
	.work = &demo,
	.opened = &demo_opened,
	.size = sizeof demo,
	.defaults = demo_defaults,
	.fixed = demo_fixed,
	.shown = demo_shown,
	.apply = demo_apply,
	.action = demo_action,
};

// ---- a made-up widget on the Exit tab: a sub-pane with slow work, a
// question and a wide row

static unsigned tool_opened, tool_closed, tool_polls, tool_yes;
static bool tool_busy;

static const bios_field_t tool_sub_fields[] = {
	{.kind = BIOS_FIELD_INFO, .flags = BIOS_WIDE, .id = 1},
	{.kind = BIOS_FIELD_ACTION, .name = "Ask me", .id = 2},
};
static const bios_pane_t tool_sub = {.title = "Tool pane", .fields = tool_sub_fields, .n = COUNT(tool_sub_fields)};
static const bios_field_t tool_fields[] = {
	{.kind = BIOS_FIELD_PANE, .name = "Open the tool", .pane = &tool_sub},
};

static void tool_pane_open(bios_t *bb, const bios_widget_t *w, const bios_pane_t *pane, bool open) {
	(void)bb;
	(void)w;
	CHECK(pane == &tool_sub);
	if (open) {
		++tool_opened;
		tool_busy = true;
	} else {
		++tool_closed;
		tool_busy = false;
	}
}

static bool tool_poll(bios_t *bb, const bios_widget_t *w) {
	(void)bb;
	(void)w;
	if (!tool_busy) {
		return false;
	}
	tool_busy = false;
	++tool_polls;
	return true;
}

static void tool_action(bios_t *bb, const bios_widget_t *w, uint8_t id) {
	if (id == 2) {
		bios_ask(bb, w, "Really do it, with all the words a question this long has, over everything there? Y / N", 3);
	} else if (id == 3) {
		++tool_yes;
	}
}

static void tool_info(const bios_t *bb, const bios_widget_t *w, uint8_t id, char *text, size_t n) {
	(void)bb;
	(void)w;
	(void)id;
	snprintf(text, n, "%s", tool_polls ? "A long line of text across the whole pane, from its left" : "Working...");
}

static const bios_widget_t tool_widget = {
	.title = "Tool",
	.tab = BIOS_TAB_EXIT,
	.pane = {.fields = tool_fields, .n = COUNT(tool_fields)},
	.action = tool_action,
	.info = tool_info,
	.pane_open = tool_pane_open,
	.poll = tool_poll,
};

static const bios_widget_t *const widgets[] = {&bios_main_widget, &demo_widget, &tool_widget};

static bool save(bios_t *b) {
	(void)b;
	++saves;
	return save_works;
}

static bios_config_t config = {
	.title = "test set-up",
	.widgets = widgets,
	.n = COUNT(widgets),
	.save = save,
};

static const firmware_id_t test_firmware = {.name = "testfw", .version = "v9.8.7", .board = "testboard"};
static const bios_board_t board = {.firmware = &test_firmware};

static void open_bios(unsigned cols, bool clear_all) {
	screen_init(&screen, cols, 7, 0);
	demo_defaults(&demo);
	applied = actions = saves = 0;
	tool_opened = tool_closed = tool_polls = tool_yes = 0;
	tool_busy = false;
	save_works = true;
	config.clear_all = clear_all;
	now = 1000;
	bios_open(&b, &config, &(bios_host_t){.screen = &screen, .fg = 7, .bg = 0, .dim = 8, .bar_fg = 15,
		.bar_bg = 4, .board = &board});
}

// ---- the tests

static void test_bios_tabs(void) {
	open_bios(80, false);
	CHECK_EQ(bios_tab(&b), BIOS_TAB_MAIN);
	CHECK_EQ(row_of("test set-up"), BIOS_TITLE_ROW);
	CHECK_EQ(row_of(" Main "), BIOS_TABS_ROW);
	CHECK(shows(" Display "));
	CHECK(shows(" Exit "));
	CHECK(!shows(" Line ")); // nothing on it
	CHECK(!bios_tab_shown(&b, BIOS_TAB_LINE));
	CHECK(shows("testfw"));
	CHECK(shows("v9.8.7"));
	CHECK(shows("testboard"));
	keys(TAB);
	CHECK_EQ(bios_tab(&b), BIOS_TAB_DISPLAY);
	CHECK(shows("Mode"));
	CHECK(!shows("testfw"));
	keys(TAB);
	CHECK_EQ(bios_tab(&b), BIOS_TAB_EXIT);
	keys(TAB);
	CHECK_EQ(bios_tab(&b), BIOS_TAB_MAIN); // round
	keys(BACKTAB);
	CHECK_EQ(bios_tab(&b), BIOS_TAB_EXIT);
	keys(BACKTAB BACKTAB);
	CHECK_EQ(bios_tab(&b), BIOS_TAB_MAIN);
	CHECK_EQ(escape(), BIOS_EVENT_CLOSE); // nothing changed: no question
}

static void test_bios_choices(void) {
	open_bios(80, false);
	keys(TAB);
	CHECK(selected("Mode"));
	CHECK(shows("[zero]"));
	CHECK(shows("What the mode is."));
	keys(RIGHT);
	CHECK_EQ(demo.mode, 1);
	CHECK_EQ(applied, 1u); // live
	CHECK(shows("Extra")); // shown in mode one only
	keys(" ");
	CHECK_EQ(demo.mode, 2);
	CHECK(!shows("Extra"));
	CHECK(shows("one (mode two)")); // Locked, fixed: the value in use and why
	keys(LEFT LEFT LEFT);
	CHECK_EQ(demo.mode, 2); // round
	keys(DOWN);
	CHECK(selected("Speed"));
	keys(DOWN);
	CHECK(selected("Name")); // Locked skipped while fixed
	keys(UP UP);
	CHECK(selected("Mode"));
	keys(UP);
	CHECK(selected("Do it")); // round
	CHECK(bios_changed(&b));
	CHECK(shows("Changed: F10 saves"));
}

static void test_bios_leave(void) {
	open_bios(80, false);
	keys(TAB RIGHT);
	CHECK_EQ(escape(), BIOS_EVENT_NONE);
	CHECK(shows("Save the changes? Y / N"));
	CHECK_EQ(escape(), BIOS_EVENT_NONE); // back
	CHECK(!shows("Save the changes?"));
	escape();
	applied = 0;
	CHECK_EQ(keys("n"), BIOS_EVENT_CLOSE);
	CHECK_EQ(demo.mode, 0); // put back
	CHECK_EQ(applied, 1u);  // and in use
	CHECK_EQ(saves, 0u);

	open_bios(80, false);
	keys(TAB RIGHT);
	escape();
	CHECK_EQ(keys("y"), BIOS_EVENT_CLOSE);
	CHECK_EQ(saves, 1u);
	CHECK_EQ(demo.mode, 1);
}

static void test_bios_save(void) {
	open_bios(80, false);
	keys(TAB RIGHT);
	save_works = false;
	CHECK_EQ(keys(F10), BIOS_EVENT_NONE);
	CHECK(shows("Saving failed"));
	save_works = true;
	CHECK_EQ(keys(F10), BIOS_EVENT_CLOSE);
	CHECK_EQ(saves, 2u);

	// A row that restarts the board.
	open_bios(80, false);
	keys(TAB DOWN);
	CHECK(selected("Speed"));
	CHECK(shows("restarts the board"));
	keys(RIGHT);
	CHECK_EQ(demo.speed, 8);
	CHECK_EQ(keys(F10), BIOS_EVENT_RESTART);
	// Saved: nothing changed now.
	bios_open(&b, &config, &b.host);
	CHECK(!bios_changed(&b));
}

static void test_bios_defaults(void) {
	open_bios(80, false);
	demo.mode = 2;
	strcpy(demo.name, "other");
	bios_open(&b, &config, &b.host);
	CHECK(!bios_changed(&b));
	keys(F9);
	CHECK_EQ(demo.mode, 0);
	CHECK(strcmp(demo.name, "board") == 0);
	CHECK(shows("Defaults loaded"));
	CHECK(bios_changed(&b));
}

static void test_bios_texts(void) {
	open_bios(80, false);
	keys(TAB);
	select_row("Name");
	CHECK(shows("[board_]"));
	keys("\x7f\x7f\x7f");
	CHECK(strcmp(demo.name, "bo") == 0);
	keys("ard 1x");
	CHECK(strcmp(demo.name, "board1x") == 0); // no spaces in this one
	keys("yz");
	CHECK(strcmp(demo.name, "board1xy") == 0);
	CHECK(shows("as long as it can be"));
	select_row("Secret");
	keys("a b");
	CHECK(strcmp(demo.secret, "a b") == 0);
	CHECK(shows("[***_]"));
	CHECK(!shows("a b"));
}

static void test_bios_address(void) {
	open_bios(80, false);
	keys(TAB);
	select_row("Address");
	CHECK(shows("[192.168.1.10]"));
	keys("10.0.0.2");
	CHECK(shows("[10.0.0.2_]"));
	CHECK_EQ(demo.ip[0], 192); // not until it is kept
	keys("\r");
	CHECK_EQ(demo.ip[0], 10);
	CHECK_EQ(demo.ip[3], 2);
	keys("300.1.1.1" DOWN);
	CHECK(shows("Not an address"));
	CHECK(selected("Address")); // stays
	keys("\x7f\x7f\x7f\x7f\x7f\x7f\x7f\x7f\x7f" "1.2.3");
	keys("\r");
	CHECK(shows("Not an address"));
	escape(); // as it was
	CHECK(shows("[10.0.0.2]"));
	keys("\x7f"); // Backspace edits what is there
	CHECK(shows("[10.0.0._]"));
	keys("9\r");
	CHECK_EQ(demo.ip[3], 9);
}

static void test_bios_panes(void) {
	open_bios(80, false);
	keys(TAB);
	select_row("More");
	keys("\r");
	CHECK(shows("Deeper"));
	CHECK(!shows("Speed"));
	CHECK(selected("Deep  ")); // the row, not the title
	keys(RIGHT);
	CHECK_EQ(demo.deep, 1);
	CHECK_EQ(escape(), BIOS_EVENT_NONE);
	CHECK(shows("Speed"));
	CHECK(selected("More"));
	select_row("Do it");
	keys("\r");
	CHECK_EQ(actions, 1u);
	CHECK(shows("Done it."));
}

static void test_bios_exit(void) {
	open_bios(80, false);
	keys(BACKTAB);
	CHECK_EQ(bios_tab(&b), BIOS_TAB_EXIT);
	CHECK(shows("Save changes and exit"));
	CHECK(!shows("Clear all saved settings"));
	CHECK(selected("Save changes and exit"));
	keys(DOWN DOWN);
	CHECK(selected("Load defaults"));
	demo.mode = 2;
	keys("\r");
	CHECK_EQ(demo.mode, 0);
	keys(DOWN);
	CHECK_EQ(keys("\r"), BIOS_EVENT_RESTART);
	keys(UP UP);
	CHECK(selected("Discard changes and exit"));
	demo.mode = 1;
	CHECK_EQ(keys("\r"), BIOS_EVENT_CLOSE);
	CHECK_EQ(demo.mode, 0);

	open_bios(80, true);
	keys(BACKTAB);
	select_row("Clear all saved settings");
	keys("\r");
	CHECK(shows("Clear every firmware's saved settings"));
	keys("n");
	CHECK(!shows("Clear every firmware's"));
	keys("\r");
	CHECK_EQ(keys("y"), BIOS_EVENT_NONE);
	CHECK(shows("Sure?"));
	CHECK_EQ(keys("y"), BIOS_EVENT_CLEAR_ALL);
}

static void test_bios_wide(void) {
	open_bios(132, false);
	keys(TAB);
	CHECK(shows("What the mode is."));
	char text[SCREEN_MAX_COLS + 1];
	row_text(BIOS_BOX_TOP, text);
	CHECK_EQ(strlen(text), 132u);
	keys(BACKTAB BACKTAB);
	CHECK(shows("Save changes and exit"));
}

// A row coming above the selected one while a sub-pane is open: back from
// it, the selection is still on the row it was on, not on its old line.
static void test_bios_selection_kept(void) {
	open_bios(80, false);
	keys(TAB);
	select_row("More");
	const unsigned at = (unsigned)row_of("More");
	keys("\r");
	CHECK(shows("Deeper"));
	demo.mode = 1; // Extra is shown from now on, above More
	CHECK_EQ(escape(), BIOS_EVENT_NONE);
	CHECK(shows("Extra"));
	CHECK_EQ((unsigned)row_of("More"), at + 1);
	CHECK(selected("More"));
}

// A widget's sub-pane: told when it opens and closes, its slow work from
// bios_poll, its question, its wide row; the Exit tab's own rows first.
static void test_bios_widget_hooks(void) {
	open_bios(80, false);
	keys(BACKTAB);
	CHECK(row_of("Leaving set-up") >= 0 && row_of("Leaving set-up") < row_of("Open the tool"));
	CHECK(selected("Save changes and exit"));
	select_row("Open the tool");
	keys("\r");
	CHECK_EQ(tool_opened, 1u);
	CHECK(shows("Tool pane"));
	CHECK(shows("Working..."));
	CHECK(selected("Ask me"));
	CHECK_EQ(bios_poll(&b), BIOS_EVENT_NONE);
	CHECK_EQ(tool_polls, 1u);
	CHECK_EQ(row_of("A long line of text across the whole pane"), BIOS_PANE_TOP + 1);
	char text[SCREEN_MAX_COLS + 1];
	row_text(BIOS_PANE_TOP + 1, text);
	CHECK(strncmp(text + 2, "A long line", 11) == 0); // no name before it
	// Too long for the pane at 80 columns: wrapped at a space, the rest on
	// the next row, the rows below it moved down
	CHECK(!shows("from its left"));
	row_text(BIOS_PANE_TOP + 2, text);
	CHECK(strncmp(text + 2, "left", 4) == 0);
	CHECK_EQ(row_of("Ask me"), BIOS_PANE_TOP + 3);
	bios_poll(&b);
	CHECK_EQ(tool_polls, 1u); // nothing more to do

	keys("\r");
	// Too long for the message line: cut short, its answer keys kept
	CHECK(shows("Really do it, with all"));
	CHECK(shows("...? Y / N"));
	row_text(BIOS_MESSAGE_ROW, text);
	CHECK(strcmp(text + 72, "? Y / N ") == 0); // to the last column but one
	keys("n");
	CHECK(!shows("Really do it?"));
	CHECK_EQ(tool_yes, 0u);
	keys("\r");
	CHECK_EQ(escape(), BIOS_EVENT_NONE); // Esc answers no, and stays
	CHECK_EQ(tool_yes, 0u);
	CHECK(shows("Tool pane"));
	keys("\ry");
	CHECK_EQ(tool_yes, 1u);

	CHECK_EQ(escape(), BIOS_EVENT_NONE);
	CHECK_EQ(tool_closed, 1u);
	CHECK(selected("Open the tool"));
	keys("\r");
	keys(TAB); // another tab leaves it too
	CHECK_EQ(tool_closed, 2u);
	keys(BACKTAB);
	select_row("Open the tool");
	keys("\r");
	CHECK_EQ(keys(F10), BIOS_EVENT_CLOSE); // and set-up closing
	CHECK_EQ(tool_closed, 3u);
	CHECK_EQ(tool_opened, 3u);
}

// ---- the Display widget (w_display.c) over a made-up board

static struct shown_board {
	uint8_t mode, colors, palette, blank;
	uint8_t status;
	bool has_mode;
	unsigned mode_calls, color_calls;
} shown_board;

static void board_colors(uint8_t colors, uint8_t palette) {
	shown_board.colors = colors;
	shown_board.palette = palette;
	++shown_board.color_calls;
}

static void board_mode(uint8_t display) {
	shown_board.mode = display;
	++shown_board.mode_calls;
}

static uint8_t board_mode_in_use(void) {
	return shown_board.mode;
}

static void board_status(uint8_t line) {
	shown_board.status = line;
}

static void board_blank(uint8_t minutes) {
	shown_board.blank = minutes;
}

static const bios_board_t display_board = {
	.firmware = &test_firmware, .colors = board_colors, .video_mode = board_mode,
	.video_mode_in_use = board_mode_in_use, .status_line = board_status, .blank_after = board_blank,
};

static const bios_widget_t *const display_widgets[] = {&bios_main_widget, &bios_display_widget};
static bios_display_t display_saved;

static bool display_save(bios_t *bb) {
	(void)bb;
	display_saved = bios_display;
	++saves;
	return true;
}

static bios_config_t display_config = {
	.title = "display set-up",
	.widgets = display_widgets,
	.n = COUNT(display_widgets),
	.save = display_save,
};

// The Display tab open with the defaults but mode, the board showing in_use.
static void open_display(uint8_t mode, uint8_t in_use, uint32_t without, bool board_can) {
	screen_init(&screen, 80, 7, 0);
	bios_display_defaults(&bios_display);
	bios_display.display = mode;
	display_saved = (bios_display_t){0};
	shown_board = (struct shown_board){.mode = in_use, .status = true};
	saves = 0;
	now = 1000;
	display_config.display_without = without;
	static bios_board_t without_mode;
	without_mode = display_board;
	without_mode.video_mode = NULL;
	without_mode.video_mode_in_use = NULL;
	bios_open(&b, &display_config, &(bios_host_t){.screen = &screen, .fg = 7, .bg = 0, .dim = 8, .bar_fg = 15,
		.bar_bg = 4, .board = board_can ? &display_board : &without_mode});
	keys(TAB);
	CHECK_EQ(bios_tab(&b), BIOS_TAB_DISPLAY);
}

static void test_display_rows(void) {
	open_display(SETTINGS_DISPLAY_1024, SETTINGS_DISPLAY_1024, 0, true);
	CHECK(shows("Display mode"));
	CHECK(shows("[1024x600]"));
	CHECK(shows("[white]"));
	CHECK(shows("[color]"));
	CHECK(shows("[never]"));
	CHECK(shows("[shown]"));
	CHECK(selected("Display mode"));
	keys(DOWN RIGHT); // Colors: shown at once, the bars too
	CHECK_EQ(bios_display.colors, 1);
	CHECK_EQ(shown_board.colors, 1);
	CHECK_EQ(b.host.bar_bg, settings_colors_of(1, 0).status_bg);
	CHECK_EQ(b.host.bar_fg, settings_colors_of(1, 0).status_fg);
	keys(DOWN " "); // Palette
	CHECK_EQ(shown_board.palette, 1);
	keys(DOWN RIGHT RIGHT); // Blank after
	CHECK_EQ(bios_display.blank_after, 5);
	CHECK_EQ(shown_board.blank, 5);
	keys(DOWN RIGHT); // Status line
	CHECK_EQ(bios_display.status_line, 0);
	CHECK(!shown_board.status);
	CHECK_EQ(shown_board.mode_calls, 0u);
	CHECK_EQ(keys(F10), BIOS_EVENT_CLOSE);
	CHECK_EQ(display_saved.colors, 1);
	CHECK_EQ(display_saved.palette, 1);
	CHECK_EQ(display_saved.blank_after, 5);
	CHECK_EQ(display_saved.status_line, 0);
	CHECK_EQ(display_saved.display, SETTINGS_DISPLAY_1024);
}

// Leaving without saving, or F9, puts the colors back on the board.
static void test_display_put_back(void) {
	open_display(SETTINGS_DISPLAY_800, SETTINGS_DISPLAY_800, 0, true); // the default's: F9 keeps it
	keys(DOWN RIGHT RIGHT DOWN DOWN RIGHT DOWN RIGHT);
	CHECK_EQ(shown_board.colors, 2);
	CHECK(!shown_board.status);
	keys(F9);
	CHECK_EQ(bios_display.colors, 0);
	CHECK_EQ(shown_board.colors, 0);
	CHECK(shown_board.status);
	keys(UP UP UP RIGHT);
	CHECK_EQ(shown_board.colors, 1);
	CHECK_EQ(escape(), BIOS_EVENT_NONE);
	CHECK(shows("Save the changes?"));
	CHECK_EQ(keys("n"), BIOS_EVENT_CLOSE);
	CHECK_EQ(shown_board.colors, 0);
	CHECK_EQ(bios_display.colors, 0);
	CHECK_EQ(saves, 0u);
}

// A new mode is shown at once (bd o62, user 2026-12-17), then asked about:
// a key keeps it.
static void test_display_try_keep(void) {
	open_display(SETTINGS_DISPLAY_1024, SETTINGS_DISPLAY_1024, 0, true);
	CHECK(!shows("Apply now"));
	keys(RIGHT); // picked, not shown yet
	CHECK_EQ(bios_display.display, SETTINGS_DISPLAY_800);
	CHECK_EQ(shown_board.mode_calls, 0u);
	CHECK(shows("Return: show it"));
	CHECK(bios_changed(&b));
	CHECK_EQ(keys(F10), BIOS_EVENT_NONE); // not saved while not shown
	CHECK(shows("Return shows it (or set it back) before saving"));
	keys("\r");
	CHECK_EQ(shown_board.mode, SETTINGS_DISPLAY_800);
	CHECK_EQ(shown_board.mode_calls, 1u);
	bios_tick(&b, now);
	CHECK(shows("Display: 800x600"));
	CHECK(shows("Back to 1024x600 in 20 s"));
	now += 1500;
	bios_tick(&b, now);
	CHECK(shows("in 19 s"));
	keys(" "); // any key keeps it, and does nothing else: Space too
	CHECK_EQ(bios_display.display, SETTINGS_DISPLAY_800);
	CHECK_EQ(shown_board.mode_calls, 1u);
	CHECK(shows("Kept: F10 saves it."));
	CHECK(!shows("Display: 800x600"));
	CHECK(selected("Display mode"));
	now += 30000;
	bios_tick(&b, now);
	CHECK_EQ(shown_board.mode, SETTINGS_DISPLAY_800);
	CHECK_EQ(keys(F10), BIOS_EVENT_CLOSE);
	CHECK_EQ(display_saved.display, SETTINGS_DISPLAY_800);
}

// Without a key in time, the mode before comes back.
static void test_display_try_back(void) {
	open_display(SETTINGS_DISPLAY_1024, SETTINGS_DISPLAY_1024, 0, true);
	keys(LEFT); // 720x576, round
	CHECK_EQ(bios_display.display, SETTINGS_DISPLAY_720X576);
	keys("\r");
	bios_tick(&b, now);
	CHECK_EQ(shown_board.mode, SETTINGS_DISPLAY_720X576);
	now += DISPLAYASK_MS;
	bios_tick(&b, now);
	CHECK_EQ(shown_board.mode, SETTINGS_DISPLAY_1024);
	CHECK_EQ(bios_display.display, SETTINGS_DISPLAY_1024);
	CHECK(shows("No key came"));
	CHECK(selected("Display mode"));
	CHECK(!bios_changed(&b));
	CHECK_EQ(escape(), BIOS_EVENT_CLOSE);
}

// Left and Right only pick, however many; Return on the mode in use says
// so. A mode kept is put back on leaving without saving.
static void test_display_steps(void) {
	open_display(SETTINGS_DISPLAY_1024, SETTINGS_DISPLAY_1024, 0, true);
	keys(RIGHT);
	keys(RIGHT);
	keys(" ");
	CHECK_EQ(bios_display.display, SETTINGS_DISPLAY_720X400);
	CHECK_EQ(shown_board.mode_calls, 0u);
	keys(LEFT);
	keys(LEFT);
	keys(LEFT);
	CHECK_EQ(bios_display.display, SETTINGS_DISPLAY_1024);
	CHECK(!shows("Return: show it"));
	keys("\r");
	CHECK(shows("In use already."));
	CHECK_EQ(shown_board.mode_calls, 0u);
	CHECK(!bios_changed(&b));
	CHECK_EQ(escape(), BIOS_EVENT_CLOSE);

	open_display(SETTINGS_DISPLAY_1024, SETTINGS_DISPLAY_1024, 0, true);
	keys(RIGHT);
	keys("\r");
	bios_tick(&b, now);
	keys("\r");
	CHECK_EQ(shown_board.mode, SETTINGS_DISPLAY_800);
	escape();
	CHECK_EQ(keys("n"), BIOS_EVENT_CLOSE);
	CHECK_EQ(shown_board.mode, SETTINGS_DISPLAY_1024); // shown before: no question
	CHECK_EQ(bios_display.display, SETTINGS_DISPLAY_1024);
}

// A machine without a mode: not offered, and one another firmware set is
// shown with the mode the machine uses.
static void test_display_without(void) {
	open_display(SETTINGS_DISPLAY_720X400, SETTINGS_DISPLAY_720X480, 1u << SETTINGS_DISPLAY_720X400, true);
	CHECK(shows("[720x400] uses 720x480"));
	keys(LEFT);
	CHECK_EQ(bios_display.display, SETTINGS_DISPLAY_640X480);
	keys(RIGHT); // past 720x400, to 720x480, the mode in use
	CHECK_EQ(bios_display.display, SETTINGS_DISPLAY_720X480);
	CHECK(!shows("Return: show it"));
	keys(RIGHT);
	CHECK_EQ(bios_display.display, SETTINGS_DISPLAY_720X576);
	keys("\r");
	CHECK_EQ(shown_board.mode, SETTINGS_DISPLAY_720X576);
}

// A board that cannot change the mode while running keeps it for the next
// start.
static void test_display_no_board(void) {
	open_display(SETTINGS_DISPLAY_1024, SETTINGS_DISPLAY_1024, 0, false);
	CHECK(!shows("[1024x600] next"));
	keys(RIGHT);
	CHECK(!shows("Apply now"));
	CHECK(shows("[800x600] next start"));
	CHECK_EQ(keys(F10), BIOS_EVENT_CLOSE);
	CHECK_EQ(display_saved.display, SETTINGS_DISPLAY_800);
}

// ---- a list row (BIOS_FIELD_LIST: the widget's own choices), a row's label
// from the widget, and what the machine needs once set-up closes (bd o62.4)

static const char *const fruits[] = {"apple", "banana", "cherry"};
static unsigned fruit, picked;
static uint8_t after_pick;

static void pick_step(bios_t *bb, const bios_widget_t *w, const bios_field_t *f, int step) {
	(void)bb;
	(void)w;
	(void)f;
	const unsigned n = (unsigned)COUNT(fruits);
	fruit = (fruit + n + (unsigned)step) % n;
}

static void pick_info(const bios_t *bb, const bios_widget_t *w, uint8_t id, char *text, size_t n) {
	(void)bb;
	(void)w;
	(void)id;
	snprintf(text, n, "%s", fruits[fruit]);
}

static void pick_label(const bios_t *bb, const bios_widget_t *w, const bios_field_t *f, char *text, size_t n) {
	(void)bb;
	(void)w;
	(void)f;
	snprintf(text, n, "Pick %c", 'A' + (int)picked);
}

static struct {
	char name[9];
} pick_work;
static char named[9];

static void pick_action(bios_t *bb, const bios_widget_t *w, uint8_t id) {
	(void)w;
	if (id == 6) { // Return on the text row
		strcpy(named, pick_work.name);
		return;
	}
	CHECK_EQ(id, 5);
	++picked;
	bios_after(bb, after_pick);
}

static const bios_field_t pick_fields[] = {
	{.kind = BIOS_FIELD_LIST, .name = "Pick", .id = 5,
		.help = "Pick a fruit. Apples, bananas and cherries are all there is, in that order, and Left goes "
			"back round to the cherries. Return keeps the fruit picked and names the row again, as the drives "
			"are named, and that is all of it."},
	{.kind = BIOS_FIELD_TEXT, .name = "Name it", .offset = 0, .max = 8, .flags = BIOS_ENTER, .id = 6},
};
static const bios_widget_t pick_widget = {
	.title = "Picker",
	.tab = BIOS_TAB_STORAGE,
	.pane = {.fields = pick_fields, .n = COUNT(pick_fields)},
	.step = pick_step,
	.info = pick_info,
	.label = pick_label,
	.action = pick_action,
	.work = &pick_work, // not compared (size 0)
};
static const bios_widget_t *const pick_widgets[] = {&pick_widget};
static bios_config_t pick_config = {.title = "pick set-up", .widgets = pick_widgets, .n = 1};

static void open_pick(uint8_t after) {
	screen_init(&screen, 80, 7, 0);
	fruit = picked = 0;
	after_pick = after;
	memset(&pick_work, 0, sizeof pick_work);
	named[0] = '\0';
	bios_open(&b, &pick_config, &(bios_host_t){.screen = &screen, .fg = 7, .bg = 0, .dim = 8, .bar_fg = 15,
		.bar_bg = 4, .board = &board});
}

static void test_bios_list(void) {
	open_pick(0);
	CHECK_EQ(bios_tab(&b), BIOS_TAB_STORAGE);
	CHECK(selected("Pick A"));
	CHECK(shows("[apple]"));
	keys(RIGHT);
	CHECK(shows("[banana]"));
	keys(" ");
	CHECK(shows("[cherry]"));
	keys(LEFT);
	CHECK(shows("[banana]"));
	keys(LEFT);
	CHECK(shows("[apple]"));
	keys(LEFT);
	CHECK(shows("[cherry]"));
	CHECK(!bios_changed(&b)); // the widget's own: nothing the frame compares
	keys("\r");
	CHECK_EQ(picked, 1u);
	CHECK(shows("Pick B"));
	keys(DOWN "kiwi");
	CHECK(shows("[kiwi_]"));
	CHECK_EQ(named[0], '\0'); // typing is not Return
	keys("\r");
	CHECK(strcmp(named, "kiwi") == 0); // BIOS_ENTER: Return is the action
	CHECK_EQ(picked, 1u);
	CHECK_EQ(escape(), BIOS_EVENT_CLOSE); // nothing for the machine

	open_pick(BIOS_AFTER_RESET);
	keys("\r");
	CHECK_EQ(escape(), BIOS_EVENT_RESET);
	open_pick(BIOS_AFTER_RESET);
	keys("\r");
	CHECK_EQ(keys(F10), BIOS_EVENT_RESET); // saved too
	open_pick(BIOS_AFTER_COLD_BOOT);
	keys("\r");
	after_pick = BIOS_AFTER_RESET;
	keys("\r");
	CHECK_EQ(escape(), BIOS_EVENT_COLD_BOOT); // which covers the reset
	open_pick(BIOS_AFTER_COLD_BOOT);
	keys("\r");
	keys(BACKTAB);
	select_row("Restart the board");
	CHECK_EQ(keys("\r"), BIOS_EVENT_RESTART); // which covers both
	open_pick(0);
	CHECK_EQ(escape(), BIOS_EVENT_CLOSE); // a new opening starts with nothing
}

// F1: the row's whole help in a box, and no more than that.
static void test_bios_help_key(void) {
	open_pick(0);
	CHECK(shows("Pick a fruit."));
	CHECK(shows("... more: F1")); // too long for its column
	CHECK(!shows("that is all of it"));
	CHECK(shows("F1         help"));
	keys("\x1bOP"); // PF1, as the keyboard sends F1
	CHECK(shows("Any key closes this."));
	CHECK(shows("all of it."));
	CHECK(shows(" Pick ")); // its title
	keys(RIGHT); // closes it, and does nothing else
	CHECK(!shows("Any key closes this."));
	CHECK(shows("[apple]"));
	keys("\x1b[11~"); // ESC [ 11 ~ too
	CHECK(shows("Any key closes this."));
	CHECK_EQ(escape(), BIOS_EVENT_NONE); // Esc only closes it
	CHECK(!shows("Any key closes this."));
	CHECK(shows("Pick a fruit."));
	keys(DOWN); // a row without help
	keys("\x1bOP");
	CHECK(!shows("Any key closes this."));
	CHECK(shows("No help for this row."));
	CHECK_EQ(escape(), BIOS_EVENT_CLOSE);
}

int main(void) {
	RUN(test_bios_tabs);
	RUN(test_bios_choices);
	RUN(test_bios_leave);
	RUN(test_bios_save);
	RUN(test_bios_defaults);
	RUN(test_bios_texts);
	RUN(test_bios_address);
	RUN(test_bios_panes);
	RUN(test_bios_exit);
	RUN(test_bios_wide);
	RUN(test_bios_selection_kept);
	RUN(test_bios_widget_hooks);
	RUN(test_bios_list);
	RUN(test_bios_help_key);
	RUN(test_display_rows);
	RUN(test_display_put_back);
	RUN(test_display_try_keep);
	RUN(test_display_try_back);
	RUN(test_display_steps);
	RUN(test_display_without);
	RUN(test_display_no_board);
	return tests_done();
}
