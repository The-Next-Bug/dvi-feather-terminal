// The rows of a set-up screen and their keys (src/ui/panelrows.c, bd
// c0e.12.2), on a made-up screen with a row of every kind. The screens that
// use them have their own tests (test_setup, test_optionpanel).
#include <limits.h>
#include <stddef.h>
#include <string.h>

#include "hwlist.h"
#include "panelrows.h"
#include "test.h"
#include "test_helpers.h"

#define UP "\x1b[A"
#define DOWN "\x1b[B"
#define RIGHT "\x1b[C"
#define LEFT "\x1b[D"

enum { COLOR, SPEED, HOST, PASSWORD, RESET, DATE, GONE, ROWS };

static const settings_field_t color = {"Color", 3, {5, 7, 9}, {"red", "green", "blue"}, SETTINGS_PAGE_NONE};
static const settings_field_t speed = {"Speed", 5, {0, 1, 2, 4, 8}, {"own", "1", "2", "4", "8"}, SETTINGS_PAGE_NONE};

static struct {
	uint8_t color, speed;
	unsigned skip;
	char host[5], password[5];
	const char *speed_fixed;
	const char *speed_note;
	bool all_fixed;
} box;

static bool printable(uint8_t c) {
	return c >= 0x20 && c < 0x7f;
}

static void row_of(void *ctx, unsigned line, panel_row_t *row) {
	CHECK(ctx == &box);
	CHECK(row->kind == PANEL_ROW_GONE && !row->name && !row->fixed); // zeroed
	switch (line) {
	case COLOR:
		*row = (panel_row_t){.kind = PANEL_ROW_CHOICE, .field = &color, .value = &box.color, .skip = box.skip,
			.hint = box.color == 9 ? "a hint" : NULL};
		break;
	case SPEED:
		*row = (panel_row_t){.kind = PANEL_ROW_CHOICE, .name = "Its speed", .field = &speed, .value = &box.speed,
			.fixed = box.speed_fixed, .note = box.speed_note};
		break;
	case HOST:
		*row = (panel_row_t){.kind = PANEL_ROW_TEXT, .name = "Host", .text = box.host, .max = 4, .none = "(none)",
			.full = "The host is at its longest"};
		break;
	case PASSWORD:
		*row = (panel_row_t){.kind = PANEL_ROW_SECRET, .name = "Password", .text = box.password, .max = 4,
			.accept = printable, .none = "(none)"};
		break;
	case RESET:
		*row = (panel_row_t){.kind = PANEL_ROW_ACTION, .name = "Reset", .note = "Return: reset it"};
		break;
	case DATE:
		*row = (panel_row_t){.kind = PANEL_ROW_OWN, .name = "Date"};
		break;
	default:
		break; // gone
	}
	if (box.all_fixed) {
		row->fixed = "all are";
	}
}

static panel_rows_t rows;
static screen_t screen;

static void open(unsigned line) {
	memset(&box, 0, sizeof box);
	box.color = 5;
	box.speed = 8;
	panel_rows_open(&rows, row_of, &box, ROWS, line);
}

// The last byte's event.
static panel_rows_event_t keys(const char *bytes) {
	panel_rows_event_t e = PANEL_ROWS_NONE;
	for (; *bytes; ++bytes) {
		e = panel_rows_input(&rows, (uint8_t)*bytes, 0);
	}
	return e;
}

// Row line drawn alone, as text without the blanks at its end.
static const char *drawn(unsigned line) {
	static char text[81];
	screen_init(&screen, 80, 7, 0);
	panel_rows_draw(&rows, &screen, line, 3, 7, 0);
	unsigned n = 80;
	for (unsigned c = 0; c < 80; ++c) {
		text[c] = (char)screen_glyph(&screen, c, 3);
	}
	while (n && text[n - 1] == ' ') {
		--n;
	}
	text[n] = '\0';
	return text;
}

#define DRAWN(line, want) do { \
	const char *d_ = drawn(line); \
	if (strcmp(d_, (want))) { \
		fprintf(stderr, "%s:%d: drawn \"%s\", want \"%s\"\n", __FILE__, __LINE__, d_, (want)); \
		++test_failures; \
	} \
} while (0)

static bool reversed(unsigned col) {
	uint8_t fg, bg;
	screen_colors(&screen, col, 3, &fg, &bg);
	return fg == 0 && bg == 7;
}

static void test_selection(void) {
	open(COLOR);
	CHECK_EQ(keys(UP), PANEL_ROWS_REDRAW);
	CHECK_EQ(rows.line, DATE); // round, past the one not there
	CHECK_EQ(keys(DOWN), PANEL_ROWS_REDRAW);
	CHECK_EQ(rows.line, COLOR);
	box.speed_fixed = "why";
	keys(DOWN);
	CHECK_EQ(rows.line, HOST); // past the fixed one
	open(GONE);
	CHECK_EQ(rows.line, COLOR);
	open(99);
	CHECK_EQ(rows.line, COLOR);
	open(RESET);
	CHECK_EQ(rows.line, RESET);

	// Nothing to select: it stays, and changes nothing.
	open(COLOR);
	box.all_fixed = true;
	keys(DOWN);
	CHECK_EQ(rows.line, COLOR);
	CHECK_EQ(keys(" "), PANEL_ROWS_KEY);
	CHECK_EQ(box.color, 5);
	DRAWN(COLOR, "    Color              red  (all are)");
}

static void test_choices(void) {
	open(COLOR);
	CHECK_EQ(keys(RIGHT), PANEL_ROWS_CHANGED);
	CHECK_EQ(box.color, 7);
	CHECK_EQ(keys(" "), PANEL_ROWS_CHANGED);
	CHECK_EQ(box.color, 9);
	DRAWN(COLOR, "  > Color              red   green   blue   a hint");
	CHECK(reversed(PANEL_VALUE_COL + 14) && !reversed(PANEL_VALUE_COL + 1));
	keys(" ");
	CHECK_EQ(box.color, 5); // round
	box.skip = 1u << 1; // no green
	DRAWN(COLOR, "  > Color              red   blue");
	keys(RIGHT);
	CHECK_EQ(box.color, 9);
	keys(LEFT);
	CHECK_EQ(box.color, 5);
	box.skip = 6; // only red
	CHECK_EQ(keys(RIGHT), PANEL_ROWS_REDRAW);
	CHECK_EQ(box.color, 5);
	CHECK_EQ(keys("x"), PANEL_ROWS_KEY);
	CHECK(rows.key == PANEL_KEY_BYTE && rows.byte == 'x');

	DRAWN(SPEED, "    Its speed          < 8 >");
	box.speed_fixed = "why";
	DRAWN(SPEED, "    Its speed          8  (why)");
	box.speed_note = "full";
	DRAWN(SPEED, "    Its speed          full  (why)");
}

static void test_texts(void) {
	open(HOST);
	DRAWN(HOST, "  > Host");
	CHECK(reversed(PANEL_VALUE_COL + 1)); // the cursor
	CHECK_EQ(keys("\x7f"), PANEL_ROWS_KEY); // nothing to take off
	CHECK_EQ(keys("ab"), PANEL_ROWS_CHANGED);
	CHECK_EQ(keys(" "), PANEL_ROWS_KEY); // no spaces
	CHECK_EQ(keys("cd"), PANEL_ROWS_CHANGED);
	CHECK_EQ(keys("e"), PANEL_ROWS_REDRAW);
	CHECK(rows.message && strstr(rows.message, "at its longest"));
	CHECK(!strcmp(box.host, "abcd"));
	// The message goes with the next whole key, whatever that is.
	CHECK_EQ(keys("\x1b[5"), PANEL_ROWS_NONE);
	CHECK(rows.message && !panel_rows_redraw(&rows, PANEL_ROWS_NONE));
	CHECK_EQ(keys("~"), PANEL_ROWS_KEY);
	CHECK(!rows.message && panel_rows_redraw(&rows, PANEL_ROWS_NONE));
	CHECK_EQ(rows.key, PANEL_KEY_PAGE_UP);
	keys(RIGHT);
	CHECK(!panel_rows_redraw(&rows, PANEL_ROWS_NONE));
	CHECK_EQ(keys("\x08"), PANEL_ROWS_CHANGED);
	DRAWN(HOST, "  > Host               abc");

	DRAWN(PASSWORD, "    Password           (none)");
	keys(DOWN "a b");
	CHECK(!strcmp(box.password, "a b"));
	DRAWN(PASSWORD, "  > Password           ***");
	CHECK(reversed(PANEL_VALUE_COL + 4));
	keys("cd"); // full, and nothing to say
	CHECK(!rows.message);
	keys(DOWN);
	DRAWN(PASSWORD, "    Password           ****");
}

static void test_other_rows(void) {
	open(RESET);
	DRAWN(RESET, "  > Reset              Return: reset it");
	CHECK_EQ(keys("\r"), PANEL_ROWS_ENTER);
	CHECK_EQ(keys(" "), PANEL_ROWS_KEY);
	DRAWN(GONE, "");

	open(DATE);
	DRAWN(DATE, "  > Date");
	CHECK_EQ(keys(LEFT), PANEL_ROWS_KEY); // its own cursor
	CHECK_EQ(rows.key, PANEL_KEY_LEFT);
	CHECK_EQ(keys("\x1b[21~"), PANEL_ROWS_KEY);
	CHECK_EQ(rows.key, PANEL_KEY_F10);
	CHECK_EQ(keys("7"), PANEL_ROWS_KEY);
	CHECK_EQ(rows.byte, '7');
}

static void test_escape(void) {
	open(COLOR);
	CHECK_EQ(panel_rows_input(&rows, 0x1b, 100), PANEL_ROWS_NONE);
	CHECK_EQ(panel_rows_tick(&rows, 120), PANEL_ROWS_NONE);
	CHECK_EQ(panel_rows_tick(&rows, 100 + PANEL_ESC_TIMEOUT_MS), PANEL_ROWS_ESCAPE);
	CHECK_EQ(keys("\x1bx"), PANEL_ROWS_ESCAPE);
}

static void test_foot(void) {
	screen_init(&screen, 80, 7, 0);
	panel_foot_draw(&screen, 2, 10, "A message", "keys", "more", 7, 0);
	CHECK_EQ(screen_glyph(&screen, PANEL_LEFT + 3, 8), 'A');
	CHECK_EQ(screen_glyph(&screen, PANEL_LEFT + 1, 9), 'k');
	CHECK_EQ(screen_glyph(&screen, PANEL_LEFT + 1, 10), 'm');
	screen_init(&screen, 80, 7, 0);
	panel_foot_draw(&screen, 2, 10, NULL, "", "", 7, 0);
	CHECK_EQ(screen_glyph(&screen, PANEL_LEFT + 3, 8), ' ');
}

// A row of the terminal's settings: fixed, and the value in use, where
// another setting decides it.
static void test_setting(void) {
	settings_t v;
	settings_defaults(&v);
	panel_row_t row = {0};
	panel_row_setting(&row, &v, offsetof(settings_t, columns));
	CHECK(row.kind == PANEL_ROW_CHOICE && row.value == &v.columns && !row.fixed);
	v.columns = 132;
	v.term_type = SETTINGS_TERM_ADM3A;
	row = (panel_row_t){0};
	panel_row_setting(&row, &v, offsetof(settings_t, columns));
	CHECK(row.fixed && row.note && !strcmp(row.note, "80"));
}

// The hardware's list: a long text's second row only where there is room.
static unsigned long_rows;
static bool hardware(unsigned i, char name[HWLIST_NAME_MAX + 1], char text[HWLIST_TEXT_MAX]) {
	if (i != 1) { // 1: nothing in it
		snprintf(name, HWLIST_NAME_MAX + 1, "Row %u", i);
		strcpy(text, i < long_rows ? "words that go on and on until they need the second row for the last" : "short");
	}
	return i < 4;
}

static bool row_has(unsigned row, const char *want) {
	char text[81] = "";
	for (unsigned c = 0; c < 80; ++c) {
		const uint8_t g = screen_glyph(&screen, c, row);
		text[c] = (char)(g ? g : ' ');
	}
	return strstr(text, want) != NULL;
}

static void test_hardware(void) {
	screen_init(&screen, 80, 7, 0);
	long_rows = 0;
	CHECK_EQ(hwlist_draw(&screen, hardware, 2, 6, 7, 0), 3);
	CHECK(row_has(2, "Row 0") && row_has(3, "Row 2") && row_has(4, "Row 3"));
	long_rows = 4;
	CHECK_EQ(hwlist_draw(&screen, hardware, 2, 6, 7, 0), 6);
	CHECK(row_has(3, "last") && !row_has(3, "Row") && row_has(6, "Row 3") && row_has(7, "last"));
	CHECK_EQ(hwlist_draw(&screen, hardware, 2, 4, 7, 0), 4);
	CHECK(row_has(3, "last") && row_has(4, "Row 2") && !row_has(4, "last") && row_has(5, "Row 3"));
	CHECK_EQ(hwlist_draw(&screen, hardware, 2, 2, 7, 0), 2);
}

// A page of it: every text whole, the rest by scrolling.
static void test_hardware_page(void) {
	screen_init(&screen, 80, 7, 0);
	long_rows = 4; // 6 rows
	unsigned first = 0;
	hwlist_draw_page(&screen, hardware, &first, 2, 3, 7, 0);
	CHECK(row_has(2, "Row 0") && row_has(3, "last") && row_has(4, "Row 2") && !row_has(5, "last"));
	CHECK(screen_glyph(&screen, 1, 2) != '^' && screen_glyph(&screen, 1, 4) == 'v');
	first = 1;
	hwlist_draw_page(&screen, hardware, &first, 2, 3, 7, 0);
	CHECK(row_has(2, "last") && !row_has(2, "Row") && row_has(3, "Row 2"));
	CHECK(screen_glyph(&screen, 1, 2) == '^' && screen_glyph(&screen, 1, 4) == 'v');
	first = UINT_MAX;
	hwlist_draw_page(&screen, hardware, &first, 2, 3, 7, 0);
	CHECK_EQ(first, 3);
	CHECK(row_has(3, "Row 3") && row_has(4, "last") && screen_glyph(&screen, 1, 4) != 'v');
	// With room for all the rest is clear, and it does not scroll.
	long_rows = 0;
	hwlist_draw_page(&screen, hardware, &first, 2, 5, 7, 0);
	CHECK_EQ(first, 0);
	CHECK(row_has(2, "Row 0") && row_has(4, "Row 3") && !row_has(5, "Row") && !row_has(6, "last"));
}

int main(void) {
	RUN(test_selection);
	RUN(test_choices);
	RUN(test_texts);
	RUN(test_other_rows);
	RUN(test_escape);
	RUN(test_foot);
	RUN(test_setting);
	RUN(test_hardware);
	RUN(test_hardware_page);
	return tests_done();
}
