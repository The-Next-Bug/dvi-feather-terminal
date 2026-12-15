// The TRS-80's keyboard page (shell_page_t, K in its menu): the Model 4's
// keyboard drawn as text, each key lit while the machine's matrix has it
// down, so what a USB key becomes can be tried without the machine taking
// it. The machine stands still meanwhile; the keys go to trs80_key all the
// same, and are let go when the page closes.
//
// The layout is the Model 4's (the arrows in one cluster) with the two
// bracket keys of reproduction bezels made for MX replacement keyboards:
// Tandy's keyboard has no [ { or ] }, but the matrix has their places (row
// 3), which LS-DOS reads. The key matrix is the Model 4 Technical Reference
// Manual's (Figure 2-17). The guide's trs80/keyboard.md shows the same.
//
// Portable C; cold code (ld/program_cold.incl).
#include <stdio.h>
#include <string.h>

#include "model4.h"
#include "palette.h"
#include "trs80.h"
#include "usbname.h"

#define COLS 80
#define AT(row, bit) ((uint8_t)((row) << 4 | (bit)))
#define TOP 2 // the first key row's screen row; each takes 3
#define INFO_ROW 17
#define OFF_ROW (INFO_ROW + 2) // the matrix's keys no key cap has

typedef struct {
	uint8_t x, y, w; // column, key row (0-4), width
	uint8_t at;      // AT(row, bit) in the matrix
	const char *top, *bottom; // legends: shifted and not, or one on top
} cap_t;

#define DIGIT(d) AT(4 + (d) / 8, (d) % 8)
#define LETTER(c) AT(((c) - '@') / 8, ((c) - '@') % 8)
#define NUMBER(i, d, shifted) {(uint8_t)(4 + 4 * (i)), 0, 3, DIGIT(d), shifted, #d}
#define KEYPAD(col, y, d) {(uint8_t)(63 + 4 * (col)), y, 3, DIGIT(d), #d, ""}
#define ROW_KEY(x0, y, i, C) {(uint8_t)((x0) + 4 * (i)), y, 3, LETTER((#C)[0]), #C, ""}

static const cap_t caps[] = {
	// the main block
	NUMBER(0, 1, "!"), NUMBER(1, 2, "\""), NUMBER(2, 3, "#"), NUMBER(3, 4, "$"), NUMBER(4, 5, "%"),
	NUMBER(5, 6, "&"), NUMBER(6, 7, "'"), NUMBER(7, 8, "("), NUMBER(8, 9, ")"),
	{40, 0, 3, DIGIT(0), "\xd8", ""}, // the slashed zero, as on the key
	{44, 0, 3, AT(5, 2), "*", ":"}, {48, 0, 3, AT(5, 5), "=", "-"}, {52, 0, 7, AT(6, 2), "BREAK", ""},
	{0, 1, 4, AT(6, 3), "^", ""},
	ROW_KEY(6, 1, 0, Q), ROW_KEY(6, 1, 1, W), ROW_KEY(6, 1, 2, E), ROW_KEY(6, 1, 3, R),
	ROW_KEY(6, 1, 4, T), ROW_KEY(6, 1, 5, Y), ROW_KEY(6, 1, 6, U), ROW_KEY(6, 1, 7, I),
	ROW_KEY(6, 1, 8, O), ROW_KEY(6, 1, 9, P),
	{46, 1, 3, AT(0, 0), "@", ""}, {51, 1, 3, AT(6, 5), "<-", ""}, {55, 1, 4, AT(6, 6), "->", ""},
	{0, 2, 4, AT(6, 4), "v", ""},
	ROW_KEY(7, 2, 0, A), ROW_KEY(7, 2, 1, S), ROW_KEY(7, 2, 2, D), ROW_KEY(7, 2, 3, F),
	ROW_KEY(7, 2, 4, G), ROW_KEY(7, 2, 5, H), ROW_KEY(7, 2, 6, J), ROW_KEY(7, 2, 7, K),
	ROW_KEY(7, 2, 8, L),
	{43, 2, 3, AT(5, 3), "+", ";"}, {47, 2, 7, AT(6, 0), "ENTER", ""}, {55, 2, 7, AT(6, 1), "CLEAR", ""},
	{0, 3, 7, AT(7, 0), "SHIFT", ""},
	ROW_KEY(9, 3, 0, Z), ROW_KEY(9, 3, 1, X), ROW_KEY(9, 3, 2, C), ROW_KEY(9, 3, 3, V),
	ROW_KEY(9, 3, 4, B), ROW_KEY(9, 3, 5, N), ROW_KEY(9, 3, 6, M),
	{37, 3, 3, AT(5, 4), "<", ","}, {41, 3, 3, AT(5, 6), ">", "."}, {45, 3, 3, AT(5, 7), "?", "/"},
	{49, 3, 7, AT(7, 1), "SHIFT", ""},
	{3, 4, 3, AT(3, 3), "{", "["}, {7, 4, 6, AT(7, 2), "CTRL", ""}, {14, 4, 25, AT(6, 7), "", ""},
	{40, 4, 6, AT(7, 3), "CAPS", ""}, {47, 4, 3, AT(3, 5), "}", "]"},
	// the keypad: its digits are the same keys as the main block's
	{63, 0, 3, AT(7, 4), "F1", ""}, {67, 0, 3, AT(7, 5), "F2", ""}, {71, 0, 3, AT(7, 6), "F3", ""},
	KEYPAD(0, 1, 7), KEYPAD(1, 1, 8), KEYPAD(2, 1, 9),
	KEYPAD(0, 2, 4), KEYPAD(1, 2, 5), KEYPAD(2, 2, 6),
	KEYPAD(0, 3, 1), KEYPAD(1, 3, 2), KEYPAD(2, 3, 3),
	{63, 4, 3, DIGIT(0), "\xd8", ""}, {67, 4, 3, AT(5, 6), ".", ""}, {71, 4, 7, AT(6, 0), "ENTER", ""},
};

// The matrix's places that no key cap has, which LS-DOS reads all the same:
// a US keyboard's \ ^ _ type them.
static const cap_t off_caps[] = {
	{50, OFF_ROW, 3, AT(3, 4), "\\", ""},
	{54, OFF_ROW, 3, AT(3, 6), "^", ""},
	{58, OFF_ROW, 3, AT(3, 7), "_", ""},
};

static const char *const help[] = {
	" CLEAR: Home, Num Lock or Alt   BREAK: Esc   <- Backspace   -> Tab   CTRL: Ctrl",
	" PC keys type what they say: the machine's Shift is let go or held for them.",
	" F12 or Pause: back to the menu (Esc is BREAK here). The machine stands still.",
};

static struct {
	uint8_t shown[8]; // the matrix as drawn
	bool all;         // everything to draw
	bool event;       // a key event since the last draw
	key_event_t last;
} page;

static bool down(const uint8_t rows[8], uint8_t at) {
	return rows[at >> 4] >> (at & 15) & 1;
}

static void put_centered(screen_t *s, const cap_t *c, unsigned row, const char *text, uint8_t fg, uint8_t bg) {
	char cell[COLS + 1];
	const size_t len = strlen(text);
	memset(cell, ' ', c->w);
	cell[c->w] = '\0';
	memcpy(cell + (c->w - len) / 2, text, len);
	screen_puts(s, c->x, row, cell, fg, bg);
}

// Lit: dark on bright, else light on dark gray; two rows high, or one.
static void draw_cap(screen_t *s, const cap_t *c, unsigned row, bool lit, bool tall) {
	const uint8_t fg = lit ? PALETTE_BLACK : PALETTE_TEXT;
	const uint8_t bg = lit ? PALETTE_BOLD_TEXT : PALETTE_DIM;
	put_centered(s, c, row, c->top, fg, bg);
	if (tall) {
		put_centered(s, c, row + 1, c->bottom, fg, bg);
	}
}

static void draw_info(screen_t *s) {
	char text[COLS + 1], mods[48];
	if (page.last.usage) {
		usbname_modifiers(page.last.modifiers, mods, sizeof mods);
		snprintf(text, sizeof text, " USB key: %s (%02Xh) %s%s%s", usbname_key(page.last.usage), page.last.usage,
			page.last.down ? "down" : "up", mods[0] ? ", with " : "", mods);
	} else {
		snprintf(text, sizeof text, " Type on the USB keyboard: the keys the machine sees light up.");
	}
	screen_clear_line(s, INFO_ROW, PALETTE_TEXT, PALETTE_BACKGROUND);
	screen_puts(s, 0, INFO_ROW, text, PALETTE_TEXT, PALETTE_BACKGROUND);
	int n = snprintf(text, sizeof text, " Its matrix, rows 0-7:");
	for (unsigned r = 0; r < 8; ++r) {
		n += snprintf(text + n, sizeof text - (unsigned)n, " %02X", page.shown[r]);
	}
	screen_clear_line(s, INFO_ROW + 1, PALETTE_TEXT, PALETTE_BACKGROUND);
	screen_puts(s, 0, INFO_ROW + 1, text, PALETTE_TEXT, PALETTE_BACKGROUND);
}

static void keys_open(void) {
	trs80_keyboard_clear();
	memset(&page, 0, sizeof page);
	page.all = true;
}

static void keys_key(const key_event_t *ev) {
	trs80_key(NULL, ev);
	page.last = *ev;
	page.event = true;
}

static void keys_draw(screen_t *s, unsigned rows) {
	uint8_t now[8];
	trs80_keyboard_keys(now);
	const bool changed = memcmp(now, page.shown, sizeof now) != 0;
	if (!page.all && !changed && !page.event) {
		return;
	}
	const bool all = page.all;
	page.all = page.event = false;
	if (all) {
		screen_puts(s, 0, 0, " The TRS-80 Model 4's keyboard: keys light up as the machine sees them.",
			PALETTE_BOLD_TEXT, PALETTE_BACKGROUND);
		screen_puts(s, 0, OFF_ROW, " Not on the keyboard, read all the same (row 3):", PALETTE_TEXT,
			PALETTE_BACKGROUND);
		for (unsigned i = 0; i < sizeof help / sizeof help[0] && OFF_ROW + 1 + i < rows; ++i) {
			screen_puts(s, 0, OFF_ROW + 1 + i, help[i], PALETTE_TEXT, PALETTE_BACKGROUND);
		}
	}
	for (unsigned i = 0; i < sizeof caps / sizeof caps[0]; ++i) {
		const cap_t *c = &caps[i];
		if (all || down(now, c->at) != down(page.shown, c->at)) {
			draw_cap(s, c, TOP + 3u * c->y, down(now, c->at), true);
		}
	}
	for (unsigned i = 0; i < sizeof off_caps / sizeof off_caps[0]; ++i) {
		const cap_t *c = &off_caps[i];
		if (all || down(now, c->at) != down(page.shown, c->at)) {
			draw_cap(s, c, c->y, down(now, c->at), false);
		}
	}
	memcpy(page.shown, now, sizeof now);
	draw_info(s);
}

static void keys_close(void) {
	trs80_keyboard_clear();
}

const shell_page_t model4_keys_page = {
	.letter = 'k',
	.line = " K  the keyboard: try which keys the machine sees",
	.open = keys_open,
	.key = keys_key,
	.draw = keys_draw,
	.close = keys_close,
};
