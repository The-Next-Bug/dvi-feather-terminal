// The Hardware widget (bios_widgets.h, bd o62.2.5): the hardware found, as
// SET-UP's H and the shell's start screen list it (hwlist.h's rows: the
// board's, then the machine's), read only, in a sub-pane of the Diagnostics
// tab that scrolls; and a summary on the Main tab. Nothing stored.
#include <stdio.h>
#include <string.h>

#include "bios_widgets.h"

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
#define LINES_MAX 32 // of the list, long texts going on over more than one
#define ROWS_MAX 64  // asked for at most

// The list's lines, each one of these (its number the line's).
#define LINE(k) {.kind = BIOS_FIELD_INFO, .flags = BIOS_WIDE, .id = (k)}
static const bios_field_t list_fields[LINES_MAX] = {
	LINE(0), LINE(1), LINE(2), LINE(3), LINE(4), LINE(5), LINE(6), LINE(7),
	LINE(8), LINE(9), LINE(10), LINE(11), LINE(12), LINE(13), LINE(14), LINE(15),
	LINE(16), LINE(17), LINE(18), LINE(19), LINE(20), LINE(21), LINE(22), LINE(23),
	LINE(24), LINE(25), LINE(26), LINE(27), LINE(28), LINE(29), LINE(30), LINE(31),
};
static const bios_pane_t list = {.title = "Hardware found", .fields = list_fields, .n = LINES_MAX};

static const bios_field_t fields[] = {
	{.kind = BIOS_FIELD_PANE, .name = "Hardware found", .pane = &list,
		.help = "Everything the board found at its start and since: Return lists it, Up/Down scroll."},
};

static unsigned lines; // in the list, counted when it opens

static bool present(const bios_t *b) {
	return bios_board(b) && bios_board(b)->hardware;
}

// Where a text breaks to fit width: at the last space within it, else at
// width.
static size_t fit(const char *text, size_t width) {
	size_t n = strlen(text);
	if (n <= width) {
		return n;
	}
	for (size_t i = width; i > width / 2; --i) {
		if (text[i] == ' ') {
			return i;
		}
	}
	return width;
}

// Line k of the list into text (n bytes), or false past its end; the lines
// counted in *total when k is ~0u.
static bool list_line(const bios_t *b, unsigned k, char *text, size_t n, unsigned *total) {
	const unsigned width = bios_pane_width(b);
	const size_t text_width = width > BIOS_HW_NAME_MAX + 2 ? width - BIOS_HW_NAME_MAX - 2 : 1;
	char name[BIOS_HW_NAME_MAX + 1], row[BIOS_HW_TEXT_MAX];
	unsigned line = 0;
	for (unsigned i = 0; i < ROWS_MAX; ++i) {
		name[0] = row[0] = '\0';
		if (!bios_board(b)->hardware(i, name, row)) {
			break;
		}
		if (!name[0]) {
			continue;
		}
		const char *rest = row;
		bool first = true;
		do { // a line at least, if the text is empty
			const size_t len = fit(rest, text_width);
			if (line == k) {
				snprintf(text, n, "%-*s  %.*s", BIOS_HW_NAME_MAX, first ? name : "", (int)len, rest);
				return true;
			}
			++line;
			rest += len;
			while (*rest == ' ') {
				++rest;
			}
			first = false;
		} while (*rest && line < LINES_MAX);
	}
	if (total) {
		*total = line < LINES_MAX ? line : LINES_MAX;
	}
	return false;
}

static void info(const bios_t *b, const bios_widget_t *w, uint8_t id, char *text, size_t n) {
	(void)w;
	if (!list_line(b, id, text, n, NULL)) {
		text[0] = '\0';
	}
}

static bool shown(const bios_t *b, const bios_widget_t *w, const bios_field_t *f) {
	(void)b;
	(void)w;
	return f->kind != BIOS_FIELD_INFO || f->id < lines;
}

static void count(const bios_t *b) {
	char text[2];
	lines = 0;
	list_line(b, ~0u, text, sizeof text, &lines);
}

static void pane_open(bios_t *b, const bios_widget_t *w, const bios_pane_t *pane, bool open) {
	(void)w;
	(void)pane;
	if (open) {
		count(b); // sticks and cards come and go: looked at again each time
	}
}

const bios_widget_t bios_hardware_widget = {
	.title = "Hardware",
	.tab = BIOS_TAB_DIAG,
	.pane = {.fields = fields, .n = COUNT(fields)},
	.present = present,
	.shown = shown,
	.info = info,
	.pane_open = pane_open,
};

// ---- the Main tab's summary: a few of the list's rows, the RTC, USB

enum { SUM_CPU, SUM_FLASH, SUM_PSRAM, SUM_CARD, SUM_RTC, SUM_USB };

static const char *const summary_names[] = {"CPU", "Flash", "PSRAM", "SD card"};

static const bios_field_t summary_fields[] = {
	{.kind = BIOS_FIELD_INFO, .name = "CPU", .id = SUM_CPU},
	{.kind = BIOS_FIELD_INFO, .name = "Flash", .id = SUM_FLASH},
	{.kind = BIOS_FIELD_INFO, .name = "PSRAM", .id = SUM_PSRAM},
	{.kind = BIOS_FIELD_INFO, .name = "SD card", .id = SUM_CARD},
	{.kind = BIOS_FIELD_INFO, .name = "RTC", .id = SUM_RTC},
	{.kind = BIOS_FIELD_INFO, .name = "USB", .id = SUM_USB},
};

// The list's row so named, its text into text; false: none.
static bool named(const bios_t *b, const char *want, char *text, size_t n) {
	const bios_board_t *board = bios_board(b);
	char name[BIOS_HW_NAME_MAX + 1], row[BIOS_HW_TEXT_MAX];
	for (unsigned i = 0; board && board->hardware && i < ROWS_MAX; ++i) {
		name[0] = row[0] = '\0';
		if (!board->hardware(i, name, row)) {
			break;
		}
		if (strcmp(name, want) == 0) {
			snprintf(text, n, "%s", row);
			return true;
		}
	}
	return false;
}

static void summary_info(const bios_t *b, const bios_widget_t *w, uint8_t id, char *text, size_t n) {
	(void)w;
	const bios_board_t *board = bios_board(b);
	text[0] = '\0';
	if (id < COUNT(summary_names)) {
		named(b, summary_names[id], text, n);
	} else if (id == SUM_RTC) {
		const char *chip = board->clock_chip ? board->clock_chip() : NULL;
		snprintf(text, n, "%s", chip ? chip : "none");
	} else if (id == SUM_USB) {
		const unsigned k = board->keyboards();
		snprintf(text, n, "%u keyboard%s, %s", k, k == 1 ? "" : "s",
			board->stick && board->stick() ? "stick in" : "no stick");
	}
}

static bool summary_shown(const bios_t *b, const bios_widget_t *w, const bios_field_t *f) {
	(void)w;
	const bios_board_t *board = bios_board(b);
	char text[2];
	if (f->id < COUNT(summary_names)) {
		return named(b, summary_names[f->id], text, sizeof text);
	}
	return f->id == SUM_RTC ? board->time != NULL : board->keyboards != NULL;
}

static bool summary_present(const bios_t *b) {
	const bios_board_t *board = bios_board(b);
	return board && (board->hardware || board->keyboards);
}

const bios_widget_t bios_summary_widget = {
	.title = "Hardware",
	.tab = BIOS_TAB_MAIN,
	.pane = {.fields = summary_fields, .n = COUNT(summary_fields)},
	.present = summary_present,
	.shown = summary_shown,
	.info = summary_info,
};
