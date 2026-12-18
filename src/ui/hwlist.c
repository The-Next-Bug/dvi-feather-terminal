#include "hwlist.h"

#include <string.h>

// Inside a box's side: the name, then what was found.
#define LEFT 1
#define NAME_COL (LEFT + 3)
#define TEXT_COL (NAME_COL + HWLIST_NAME_MAX + 1)
#define RIGHT 78 // the text's end, inside a box of 80 columns

// How much of text goes in the first row: all, or up to a space.
static unsigned first_part(const char *text) {
	const unsigned room = RIGHT - TEXT_COL;
	unsigned n = (unsigned)strlen(text);
	if (n <= room) {
		return n;
	}
	for (n = room; n && text[n] != ' '; --n) {
	}
	return n ? n : room;
}

static void put(screen_t *s, unsigned col, unsigned row, const char *text, unsigned n, uint8_t fg, uint8_t bg) {
	for (unsigned i = 0; i < n && text[i] && col + i < RIGHT; ++i) {
		screen_put(s, col + i, row, (uint8_t)text[i], fg, bg);
	}
}

static void clear(screen_t *s, unsigned row, uint8_t fg, uint8_t bg) {
	for (unsigned c = LEFT; c < RIGHT; ++c) {
		screen_put(s, c, row, ' ', fg, bg);
	}
}

static void draw_row(screen_t *s, unsigned row, const char *name, const char *text, uint8_t fg, uint8_t bg) {
	clear(s, row, fg, bg);
	put(s, NAME_COL, row, name, HWLIST_NAME_MAX, fg, bg);
	put(s, TEXT_COL, row, text, HWLIST_TEXT_MAX, fg, bg);
}

unsigned hwlist_draw(screen_t *s, hwlist_fn row, unsigned top, unsigned rows, uint8_t fg, uint8_t bg) {
	char name[HWLIST_NAME_MAX + 1], text[HWLIST_TEXT_MAX];
	unsigned used = 0, count = 0;
	for (unsigned i = 0; name[0] = text[0] = '\0', row(i, name, text); ++i) {
		count += name[0] != '\0';
	}
	unsigned spare = rows > count ? rows - count : 0; // for second rows, in the list's order
	for (unsigned i = 0; name[0] = text[0] = '\0', row(i, name, text) && used < rows; ++i) {
		if (!name[0]) {
			continue;
		}
		const unsigned n = spare ? first_part(text) : HWLIST_TEXT_MAX;
		const char *rest = spare && text[n] ? text + n + (text[n] == ' ') : NULL;
		spare -= rest != NULL;
		clear(s, top + used, fg, bg);
		put(s, NAME_COL, top + used, name, HWLIST_NAME_MAX, fg, bg);
		put(s, TEXT_COL, top + used++, text, n, fg, bg);
		if (rest) {
			draw_row(s, top + used++, "", rest, fg, bg);
		}
	}
	return used;
}
