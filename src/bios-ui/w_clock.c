// The Clock widget (bios_widgets.h, bd o62.2.2): the board's time, set at
// once (the RTC chip too, as SET-UP's Clock panel does), the chip keeping it,
// and the status line's clock, the board's for every firmware (the store's
// CLOCK section, 8002h). The time itself is the board's, never in the store:
// Esc does not undo a time set. And the Main tab's Date and Time, read only.
#include <stdio.h>

#include "bios_widgets.h"
#include "datetime.h"
#include "machine_tag.h"
#include "settings.h"

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

bios_clock_t bios_clock;
static bios_clock_t opened;

enum { CLOCK_DATE = 1, CLOCK_TIME, CLOCK_CHIP, CLOCK_SAMPLE };

static const bios_choice_t clocks = {3, {SETTINGS_CLOCK_24H, SETTINGS_CLOCK_12H, SETTINGS_CLOCK_OFF},
	{"24 h", "12 h", "off"}};
static const bios_choice_t seconds = {2, {0, 1}, {"off", "on"}};
static const bios_choice_t dates = {3, {SETTINGS_DATE_NONE, SETTINGS_DATE_ISO, SETTINGS_DATE_SHORT},
	{"off", "2026-10-22", "Thu 22 Oct"}};

#define AT(m) ((uint16_t)offsetof(bios_clock_t, m))

static const bios_field_t fields[] = {
	{.kind = BIOS_FIELD_ACTION, .name = "Date", .id = CLOCK_DATE, .flags = BIOS_SHOWS,
		.help = "Return, then digits and Left/Right: Return again sets the clock at once (Esc in set-up does "
			"not undo it)."},
	{.kind = BIOS_FIELD_ACTION, .name = "Time", .id = CLOCK_TIME, .flags = BIOS_SHOWS,
		.help = "Return, then digits and Left/Right: Return again sets the clock at once (Esc in set-up does "
			"not undo it)."},
	{.kind = BIOS_FIELD_INFO, .name = "Kept by", .id = CLOCK_CHIP},
	{.kind = BIOS_FIELD_CHOICE, .name = "Status line clock", .offset = AT(clock), .key = BIOS_CLOCK_CLOCK,
		.flags = BIOS_LIVE, .choice = &clocks, .help = "The time at the status line's right end, or none."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Seconds", .offset = AT(seconds), .key = BIOS_CLOCK_SECONDS,
		.flags = BIOS_LIVE, .choice = &seconds, .help = "The status line's clock with its seconds."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Date before it", .offset = AT(date), .key = BIOS_CLOCK_DATE,
		.flags = BIOS_LIVE, .choice = &dates, .help = "The date before the status line's time, or none."},
	{.kind = BIOS_FIELD_INFO, .name = "Status line shows", .id = CLOCK_SAMPLE},
};

// The Date or Time typed: one at a time, over the frame (bios_hold).
static struct {
	uint8_t row;      // CLOCK_DATE or CLOCK_TIME
	char text[11];    // "2026-12-16" or "13:45:30"
	unsigned cursor;  // on a digit
	uint32_t shown;   // the second shown (the poll draws again on a new one)
	uint32_t main_shown;
} edit;

void bios_clock_defaults(bios_clock_t *c) {
	*c = (bios_clock_t){.clock = SETTINGS_CLOCK_24H, .seconds = 0, .date = SETTINGS_DATE_NONE};
}

static void defaults(void *work) {
	bios_clock_defaults(work);
}

static bool present(const bios_t *b) {
	return bios_board(b) && bios_board(b)->time;
}

static uint32_t now_secs(const bios_t *b) {
	return bios_board(b)->time();
}

static void date_text(uint32_t secs, char *text, size_t n) {
	datetime_t t;
	datetime_from_secs(secs, &t);
	snprintf(text, n, "%04u-%02u-%02u", t.year % 10000u, t.month % 100u, t.mday % 100u);
}

static void time_text(uint32_t secs, char *text, size_t n) {
	datetime_t t;
	datetime_from_secs(secs, &t);
	snprintf(text, n, "%02u:%02u:%02u", t.hour % 100u, t.min % 100u, t.sec % 100u);
}

static void info(const bios_t *b, const bios_widget_t *w, uint8_t id, char *text, size_t n) {
	(void)w;
	const uint32_t secs = now_secs(b);
	char v[24];
	switch (id) {
	case CLOCK_DATE:
	case CLOCK_TIME:
		(id == CLOCK_DATE ? date_text : time_text)(secs, v, sizeof v);
		snprintf(text, n, "[%s]", v);
		break;
	case CLOCK_CHIP: {
		const char *chip = bios_board(b)->clock_chip ? bios_board(b)->clock_chip() : NULL;
		snprintf(text, n, "%s", chip ? chip : "no RTC: lost at power-off");
		break;
	}
	case CLOCK_SAMPLE:
		if (bios_clock.clock == SETTINGS_CLOCK_OFF) {
			snprintf(text, n, "no clock");
		} else {
			char clock[DATETIME_CLOCK_MAX + 1];
			const datetime_clock_t format = {bios_clock.clock == SETTINGS_CLOCK_12H, bios_clock.seconds != 0,
				bios_clock.date};
			datetime_clock_text(clock, secs, true, &format);
			snprintf(text, n, "%s", clock[0] == ' ' ? clock + 1 : clock);
		}
		break;
	default:
		text[0] = '\0';
		break;
	}
}

static const char *fixed(const bios_t *b, const bios_widget_t *w, const bios_field_t *f, char *in_use, size_t n) {
	(void)b;
	(void)w;
	(void)in_use;
	(void)n;
	if ((f->offset == AT(seconds) || f->offset == AT(date)) && f->kind == BIOS_FIELD_CHOICE &&
		bios_clock.clock == SETTINGS_CLOCK_OFF) {
		return "no clock shown";
	}
	return NULL;
}

static void apply(bios_t *b, const bios_widget_t *w) {
	(void)w;
	const bios_board_t *board = bios_board(b);
	if (board && board->clock_format) {
		board->clock_format(bios_clock.clock, bios_clock.seconds, bios_clock.date);
	}
}

static void action(bios_t *b, const bios_widget_t *w, uint8_t id) {
	if (id != CLOCK_DATE && id != CLOCK_TIME) {
		return;
	}
	if (!bios_board(b)->set_time) {
		bios_message(b, "This board's clock cannot be set here.");
		return;
	}
	edit.row = id;
	edit.cursor = 0;
	(id == CLOCK_DATE ? date_text : time_text)(now_secs(b), edit.text, sizeof edit.text);
	bios_message(b, id == CLOCK_DATE ? "Type the date: digits, Left/Right. Return sets the clock, Esc leaves it."
		: "Type the time: digits, Left/Right. Return sets the clock, Esc leaves it.");
	bios_hold(b, w);
}

static bool is_digit(char c) {
	return c >= '0' && c <= '9';
}

// The cursor to the next (dir 1) or previous digit, staying put at the ends.
static void move_cursor(int dir) {
	int at = (int)edit.cursor;
	do {
		at += dir;
	} while (at >= 0 && edit.text[at] && !is_digit(edit.text[at]));
	if (at >= 0 && edit.text[at]) {
		edit.cursor = (unsigned)at;
	}
}

// The n digits at text. No sscanf: newlib's costs ~20 KB of SRAM.
static unsigned digits(const char *text, unsigned n) {
	unsigned v = 0;
	for (unsigned i = 0; i < n; ++i) {
		v = v * 10 + (unsigned)(text[i] - '0');
	}
	return v;
}

// The text typed with the other half of now, as seconds; false: no time.
static bool typed(uint32_t now, uint32_t *secs) {
	datetime_t t;
	datetime_from_secs(now, &t);
	if (edit.row == CLOCK_DATE) {
		t.year = (uint16_t)digits(edit.text, 4);
		t.month = (uint8_t)digits(edit.text + 5, 2);
		t.mday = (uint8_t)digits(edit.text + 8, 2);
	} else {
		t.hour = (uint8_t)digits(edit.text, 2);
		t.min = (uint8_t)digits(edit.text + 3, 2);
		t.sec = (uint8_t)digits(edit.text + 6, 2);
	}
	return datetime_to_secs(&t, secs);
}

static bool held(bios_t *b, const bios_widget_t *w, panel_key_t key, uint8_t c, uint32_t now_ms) {
	(void)w;
	(void)now_ms;
	uint32_t secs;
	switch (key) {
	case PANEL_KEY_LEFT:
	case PANEL_KEY_RIGHT:
		move_cursor(key == PANEL_KEY_RIGHT ? 1 : -1);
		return true;
	case PANEL_KEY_ESCAPE:
		bios_release(b);
		bios_message(b, "The clock is as it was.");
		return true;
	case PANEL_KEY_BYTE:
		break;
	default:
		return false;
	}
	if (is_digit((char)c)) {
		edit.text[edit.cursor] = (char)c;
		move_cursor(1);
	} else if (c == 0x08 || c == 0x7f) {
		move_cursor(-1);
	} else if (c == '\r' || c == '\n') {
		if (!typed(now_secs(b), &secs)) {
			bios_message(b, "That is not a date and time from 1978 to 2114.");
			return true;
		}
		bios_board(b)->set_time(secs);
		bios_release(b);
		bios_message(b, "The clock is set: that is not undone by leaving without saving.");
	} else {
		return false;
	}
	return true;
}

// The text typed in place of the row's value, the cursor's digit reversed.
static void draw_held(const bios_t *b, const bios_widget_t *w) {
	(void)w;
	screen_t *s = b->host.screen;
	const unsigned row = bios_selected_row(b);
	const uint8_t fg = b->host.bar_fg, bg = b->host.bar_bg;
	unsigned col = BIOS_VALUE_COL;
	screen_put(s, col++, row, '[', fg, bg);
	for (unsigned i = 0; edit.text[i]; ++i) {
		const bool cursor = i == edit.cursor;
		screen_put(s, col++, row, (uint8_t)edit.text[i], cursor ? bg : fg, cursor ? fg : bg);
	}
	screen_put(s, col, row, ']', fg, bg);
}

// A new second: drawn again while its tab is in sight.
static bool ticked(const bios_t *b, const bios_widget_t *w, uint32_t *shown) {
	const uint32_t secs = now_secs(b);
	if (secs == *shown || bios_tab(b) != w->tab || b->depth || b->holder) {
		return false;
	}
	*shown = secs;
	return true;
}

static bool poll(bios_t *b, const bios_widget_t *w) {
	return ticked(b, w, &edit.shown);
}

const bios_widget_t bios_clock_widget = {
	.title = "Clock",
	.tab = BIOS_TAB_CLOCK,
	.pane = {.fields = fields, .n = COUNT(fields)},
	.section = SETTINGS_SECTION_CLOCK,
	.work = &bios_clock,
	.opened = &opened,
	.size = sizeof bios_clock,
	.present = present,
	.defaults = defaults,
	.fixed = fixed,
	.apply = apply,
	.action = action,
	.info = info,
	.held = held,
	.draw_held = draw_held,
	.poll = poll,
};

// ---- the Main tab's Date and Time

static const bios_field_t main_fields[] = {
	{.kind = BIOS_FIELD_INFO, .name = "Date", .id = CLOCK_DATE},
	{.kind = BIOS_FIELD_INFO, .name = "Time", .id = CLOCK_TIME},
};

static void main_info(const bios_t *b, const bios_widget_t *w, uint8_t id, char *text, size_t n) {
	(void)w;
	(id == CLOCK_DATE ? date_text : time_text)(now_secs(b), text, n);
}

static bool main_poll(bios_t *b, const bios_widget_t *w) {
	return ticked(b, w, &edit.main_shown);
}

const bios_widget_t bios_time_widget = {
	.title = "Date and time",
	.tab = BIOS_TAB_MAIN,
	.pane = {.fields = main_fields, .n = COUNT(main_fields)},
	.present = present,
	.info = main_info,
	.poll = main_poll,
};
