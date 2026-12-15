#include <stddef.h>
#include <string.h>

#include "setup.h"
#include "clockpanel.h"
#include "printpanel.h"
#include "modempanel.h"
#include "telnetpanel.h"
#include "videopanel.h"
#include "datetime.h"
#include "font.h"
#include "palette.h"
#include "test.h"
#include "test_helpers.h"

#define FG RGB222(3, 3, 3)
#define BG RGB222(0, 0, 2)
#define BORDER RGB222(0, 3, 0)

static setup_t u;

// SET-UP's row for field f.
static unsigned row_of(unsigned f) {
	unsigned row = 0;
	while (settings_main_field(row) != f) {
		++row;
	}
	return row;
}

static void open_with(unsigned columns) {
	settings_t s;
	settings_defaults(&s);
	s.columns = (uint8_t)columns;
	setup_open(&u, &s);
}

static setup_action_t send(const char *keys, uint32_t now) {
	setup_action_t last = SETUP_NONE;
	for (const char *p = keys; *p; ++p) {
		setup_action_t a = setup_input(&u, (uint8_t)*p, now);
		if (a != SETUP_NONE) {
			last = a;
		}
	}
	return last;
}

static void test_space_and_arrows_change(void) {
	open_with(80);
	CHECK_EQ(u.values.backspace, 0x08); // the first row
	CHECK_EQ(send(" ", 0), SETUP_REDRAW);
	CHECK_EQ(u.values.backspace, 0x7f);
	CHECK_EQ(send(" ", 0), SETUP_REDRAW);
	CHECK_EQ(u.values.backspace, 0x08);
	CHECK_EQ(send("\x1b[C", 0), SETUP_REDRAW); // Right, wraps round
	CHECK_EQ(u.values.backspace, 0x7f);
	CHECK_EQ(send("\x1bOD", 0), SETUP_REDRAW); // Left, DECCKM form
	CHECK_EQ(u.values.backspace, 0x08);
	CHECK_EQ(send("\x1b[D", 0), SETUP_REDRAW);
	CHECK_EQ(u.values.backspace, 0x7f);
}

// Down moves to the next setting, whose choices Space then cycles.
static void test_down_selects_next_setting(void) {
	open_with(80);
	u.values.mode = SETTINGS_MODE_CPM; // so that the Z80's speed is a stop
	u.values.charset = SETTINGS_CHARSET_LATIN1;
	CHECK_EQ(send("\x1b[B", 0), SETUP_REDRAW);
	CHECK_EQ(u.rows.line, 1);
	send(" ", 0); // Local echo on
	CHECK_EQ(u.values.local_echo, 1);
	CHECK_EQ(u.values.backspace, 0x08);
	for (unsigned i = 1; i < SETUP_ITEMS - 1; ++i) { // all but Character set (CP/M)
		send("\x1b[B", 0);
	}
	CHECK_EQ(u.rows.line, 0); // round to the first
	send("\x1b[A", 0);
	CHECK_EQ(u.rows.line, SETUP_ITEMS - 1);
}

#define F10 "\x1b[21~"

// F10 and S save, changed or not; Return on a row without a panel says so.
static void test_save_keys(void) {
	open_with(80);
	CHECK_EQ(send(F10, 0), SETUP_SAVE);
	send(" ", 0);
	CHECK_EQ(send(F10, 0), SETUP_SAVE);
	CHECK_EQ(send("s", 0), SETUP_SAVE);
	CHECK_EQ(send("S", 0), SETUP_SAVE);
	CHECK_EQ(u.values.backspace, 0x7f);
	CHECK_EQ(u.leaving, SETUP_CANCEL);
	CHECK_EQ(send("\r", 0), SETUP_REDRAW);
	CHECK(u.rows.message && strstr(u.rows.message, "F10 or S saves"));
}

static bool row_contains(const screen_t *s, unsigned row, const char *text);

static bool page_shows(const char *text) {
	static screen_t s;
	screen_init(&s, 80, FG, BG);
	setup_draw(&u, &s, 0, "", FG, BG, BORDER);
	for (unsigned r = 0; r < SETUP_ROWS; ++r) {
		if (row_contains(&s, r, text)) {
			return true;
		}
	}
	return false;
}

// With changes the page says so, and asks before it is left.
static void test_leaving_asks(void) {
	open_with(80);
	CHECK(!page_shows("Not saved"));
	send(" ", 0);
	CHECK(setup_changed(&u) && page_shows("Not saved yet: F10 or S saves"));
	send(" ", 0); // and back: no change
	CHECK(!setup_changed(&u) && !page_shows("Not saved"));
	CHECK_EQ(setup_leave(&u), SETUP_CANCEL);

	// A text is one too.
	settings_set_target(&u.values, "10.0.0.1");
	CHECK(setup_changed(&u));
	CHECK_EQ(send("\x1b", 1000), SETUP_NONE);
	CHECK_EQ(setup_tick(&u, 1000 + SETUP_ESC_TIMEOUT_MS), SETUP_REDRAW);
	CHECK(u.asking && page_shows("Save the changes? Y / N, Esc: back") && page_shows("Not saved yet"));
	// Neither answer: no key does anything else, the arrows' letters neither.
	CHECK_EQ(send("v\r \x1b[B" F10 "s", 2000), SETUP_NONE);
	CHECK(u.asking);
	CHECK_EQ(u.rows.line, 0);
	CHECK_EQ(send("\x1b", 3000), SETUP_NONE);
	CHECK_EQ(setup_tick(&u, 3000 + SETUP_ESC_TIMEOUT_MS), SETUP_REDRAW);
	CHECK(!u.asking && !page_shows("Save the changes?"));
	CHECK_EQ(setup_leave(&u), SETUP_REDRAW); // the SET-UP key asks, and again is back
	CHECK(u.asking);
	CHECK_EQ(setup_leave(&u), SETUP_REDRAW);
	CHECK(!u.asking);
	setup_leave(&u);
	CHECK_EQ(send("n", 4000), SETUP_CANCEL);
	setup_leave(&u);
	CHECK_EQ(send("Y", 4000), SETUP_SAVE);
	CHECK_EQ(u.leaving, SETUP_CANCEL);

	// W leaves too.
	open_with(80);
	u.with_machine = true;
	u.opened.mode = u.values.mode = SETTINGS_MODE_CPM;
	send(" ", 0);
	CHECK_EQ(send("w", 0), SETUP_REDRAW);
	CHECK(u.asking);
	CHECK_EQ(send("n", 0), SETUP_RESET);
	send("w", 0);
	CHECK_EQ(send("y", 0), SETUP_SAVE);
	CHECK_EQ(u.leaving, SETUP_RESET);
	send("w", 0);
	setup_leave(&u);
	CHECK_EQ(u.leaving, SETUP_CANCEL);
	setup_leave(&u);
	CHECK_EQ(send("n", 0), SETUP_CANCEL);
}

// To dial, for the Telnet panel: at once, or asked first; N dials too, and
// Escape is back at the host.
static void test_dialing_asks(void) {
	open_with(80);
	CHECK_EQ(setup_dial(&u), SETUP_DIAL);
	send(" ", 0);
	CHECK_EQ(setup_dial(&u), SETUP_REDRAW);
	CHECK(u.asking);
	static screen_t s;
	screen_init(&s, 80, FG, BG);
	setup_draw(&u, &s, SCREEN_ROWS - 1 - SETUP_ROWS, "", FG, BG, BORDER);
	CHECK(row_contains(&s, SCREEN_ROWS - 5, "Save the changes before dialing? Y / N"));
	CHECK_EQ(send("n", 0), SETUP_DIAL);
	CHECK_EQ(setup_dial(&u), SETUP_REDRAW);
	CHECK_EQ(send("y", 0), SETUP_SAVE);
	CHECK_EQ(u.leaving, SETUP_DIAL);
	CHECK_EQ(setup_dial(&u), SETUP_REDRAW);
	CHECK_EQ(setup_leave(&u), SETUP_HOST);
	CHECK(!u.asking);
	CHECK_EQ(u.leaving, SETUP_CANCEL);
}

// A setting that restarts the board says so: its row, the page, the question.
static void test_restart_said(void) {
	open_with(80);
	CHECK(!setup_restarts(&u) && !page_shows("restarts"));
	setup_select(&u, offsetof(settings_t, mode));
	send(" ", 0);
	CHECK(setup_restarts(&u));
	static screen_t s;
	screen_init(&s, 80, FG, BG);
	setup_draw(&u, &s, 0, "", FG, BG, BORDER);
	CHECK(row_contains(&s, 1 + row_of(offsetof(settings_t, mode)), "restarts the board"));
	CHECK(page_shows("F10 or S saves and restarts the board"));
	setup_leave(&u);
	CHECK(page_shows("Save the changes and restart the board? Y / N, Esc: back"));
	setup_leave(&u);
	send(" ", 0);
	CHECK(!setup_restarts(&u) && !page_shows("restarts"));
}

static void test_lone_escape_cancels_after_timeout(void) {
	open_with(80);
	CHECK_EQ(send("\x1b", 1000), SETUP_NONE);
	CHECK_EQ(setup_tick(&u, 1000 + SETUP_ESC_TIMEOUT_MS - 1), SETUP_NONE);
	CHECK_EQ(setup_tick(&u, 1000 + SETUP_ESC_TIMEOUT_MS), SETUP_CANCEL);
	CHECK_EQ(setup_tick(&u, 5000), SETUP_NONE); // only once
}

static void test_escape_then_other_key_cancels(void) {
	open_with(80);
	CHECK_EQ(send("\x1bx", 0), SETUP_CANCEL);
}

static void test_other_sequences_are_ignored(void) {
	open_with(80);
	CHECK_EQ(send("\x1b[2~", 0), SETUP_NONE); // Insert
	CHECK_EQ(send("a", 0), SETUP_NONE);
	CHECK_EQ(u.values.backspace, 0x08);
	CHECK_EQ(setup_tick(&u, 10000), SETUP_NONE);
}

static void test_message_cleared_by_next_key(void) {
	open_with(80);
	u.rows.message = "Saving to flash failed";
	CHECK_EQ(send("a", 0), SETUP_REDRAW);
	CHECK(u.rows.message == NULL);
}

static bool row_contains(const screen_t *s, unsigned row, const char *text) {
	char line[SCREEN_MAX_COLS + 1];
	for (unsigned c = 0; c < s->cols; ++c) {
		line[c] = (char)screen_glyph(s, c, row);
	}
	line[s->cols] = 0;
	return strstr(line, text) != NULL;
}

static void test_draw_marks_current_choice(void) {
	static screen_t s;
	screen_init(&s, 80, RGB222(2, 2, 2), 0);
	open_with(132);
	const unsigned top = SCREEN_ROWS - 1 - SETUP_ROWS; // above the status line
	setup_draw(&u, &s, top, "build x", FG, BG, BORDER);
	CHECK(row_contains(&s, top, "SET-UP"));
	CHECK(row_contains(&s, top, "build x"));
	CHECK(row_contains(&s, top + 1, "> Backspace sends"));
	CHECK(row_contains(&s, top + 2, "  Local echo"));
	const unsigned baud = top + 1 + row_of(offsetof(settings_t, baud));
	CHECK(row_contains(&s, baud, "< 115200 >")); // long lists: current only
	CHECK(row_contains(&s, baud + 1, "< 8N1 >"));
	CHECK(row_contains(&s, baud + 2, "  Flow control")); // the line's settings together
	CHECK(row_contains(&s, baud + 2, " none   RTS/CTS   XON/XOFF ")); // short lists: all
	CHECK(row_contains(&s, top + SETUP_ROWS - 3, "F10 or S save"));
	for (unsigned r = top; r < top + SETUP_ROWS; ++r) { // the Video panel's
		CHECK(!row_contains(&s, r, "Columns") && !row_contains(&s, r, "Palette"));
	}
	// " BS " is drawn reversed, " DEL " normal.
	char line[81];
	for (unsigned c = 0; c < 80; ++c) {
		line[c] = (char)screen_glyph(&s, c, top + 1);
	}
	line[80] = 0;
	unsigned at_del = (unsigned)(strstr(line, " DEL ") - line) + 1;
	unsigned at_bs = (unsigned)(strstr(line, " BS ") - line) + 1;
	uint8_t fg, bg;
	screen_colors(&s, at_del, top + 1, &fg, &bg);
	CHECK_EQ(fg, FG);
	screen_colors(&s, at_bs, top + 1, &fg, &bg);
	CHECK_EQ(fg, BG);
	CHECK_EQ(bg, FG);
	// RTS/CTS is not offered on a board without the pins.
	u.no_rtscts = true;
	setup_draw(&u, &s, top, "build x", FG, BG, BORDER);
	CHECK(row_contains(&s, baud + 2, " none   XON/XOFF "));
	setup_select(&u, offsetof(settings_t, flow));
	send(" ", 0);
	CHECK_EQ(u.values.flow, SETTINGS_FLOW_XONXOFF);
}

// The Z80's speed: shown fixed and skipped in terminal mode, free once Mode
// is the CP/M machine.
static void test_speed_row(void) {
	static screen_t s;
	screen_init(&s, 80, FG, BG);
	open_with(80);
	const unsigned mode = row_of(offsetof(settings_t, mode));
	setup_draw(&u, &s, 0, "", FG, BG, BORDER);
	CHECK(row_contains(&s, mode + 2, "Z80 speed"));
	CHECK(row_contains(&s, mode + 2, " free running  (CP/M machine only)"));
	setup_select(&u, offsetof(settings_t, mode));
	CHECK_EQ(u.rows.line, mode);
	send("\x1b[B", 0);
	CHECK_EQ(u.rows.line, mode + 2); // past it
	send("\x1b[A", 0);
	CHECK_EQ(u.rows.line, mode);
	send(" \x1b[B", 0); // CP/M machine, then down
	CHECK_EQ(u.rows.line, mode + 1);
	send("\x1b[C", 0);
	CHECK_EQ(u.values.cpu_speed, 2);
	send("\x1b[D\x1b[D", 0);
	CHECK_EQ(u.values.cpu_speed, 15);
	setup_draw(&u, &s, 0, "", FG, BG, BORDER);
	CHECK(row_contains(&s, mode + 2, "> Z80 speed") && row_contains(&s, mode + 2, "< 15 MHz >"));
}

// ---- the Video panel (videopanel.h, bd c0e.7) ----

static videopanel_t vp;

static videopanel_action_t video_send(const char *keys) {
	videopanel_action_t last = VIDEOPANEL_NONE;
	for (const char *k = keys; *k; ++k) {
		videopanel_action_t a = videopanel_input(&vp, (uint8_t)*k, 0);
		if (a != VIDEOPANEL_NONE) {
			last = a;
		}
	}
	return last;
}

// The Video panel with SET-UP's edited settings v, 1024x600 in use.
static void video_open(const settings_t *v) {
	videopanel_open(&vp, v, SETTINGS_DISPLAY_1024);
}

static void video_select(unsigned f) {
	vp.rows.line = 0;
	while (videopanel_field(vp.rows.line) != f) {
		++vp.rows.line;
	}
}

// V opens it, in either mode. SET-UP's page has none of its rows.
static void test_video_key(void) {
	for (int machine = 0; machine <= 1; ++machine) {
		open_with(80);
		u.with_machine = machine;
		CHECK_EQ(send("v", 0), SETUP_VIDEO);
		CHECK_EQ(send("V", 0), SETUP_VIDEO);
		static screen_t s;
		screen_init(&s, 80, FG, BG);
		setup_draw(&u, &s, SCREEN_ROWS - 1 - SETUP_ROWS, "", FG, BG, BORDER);
		CHECK(row_contains(&s, SCREEN_ROWS - 3, "V video"));
		for (unsigned row = 0; row < SCREEN_ROWS; ++row) {
			CHECK(!row_contains(&s, row, "Display"));
		}
	}
}

// Its rows step their choices; Return keeps them, and only them, in
// SET-UP's settings; Escape is the owner's to drop them.
static void test_video_panel(void) {
	settings_t v;
	settings_defaults(&v);
	video_open(&v);
	CHECK(!videopanel_keep(&vp, &v)); // nothing changed
	CHECK_EQ(videopanel_field(vp.rows.line), offsetof(settings_t, display));
	CHECK_EQ(video_send("\x1b[B "), VIDEOPANEL_REDRAW);
	CHECK_EQ(vp.values.columns, 132);
	video_send("\x1b[B\x1b[D"); // Colors: white -> blue (wraps)
	video_send("\x1b[B\x1b[C"); // Palette: mono
	video_send("\x1b[B\x1b[C"); // Blank after: 1 min
	video_send("\x1b[B"); // round to Display
	CHECK_EQ(vp.rows.line, 0);
	CHECK_EQ(video_send("\x1b[A"), VIDEOPANEL_REDRAW);
	CHECK_EQ(vp.rows.line, VIDEOPANEL_LINES - 1);
	CHECK_EQ(video_send("x"), VIDEOPANEL_NONE);
	CHECK_EQ(video_send("\r"), VIDEOPANEL_APPLY);
	v.baud = 4; // not the panel's
	CHECK(videopanel_keep(&vp, &v));
	CHECK(v.columns == 132 && v.colors == 3 && v.palette == 1 && v.blank_after == 1);
	CHECK_EQ(v.display, SETTINGS_DISPLAY_1024);
	CHECK_EQ(v.baud, 4);
	CHECK_EQ(video_send("\x1b"), VIDEOPANEL_NONE);
	CHECK_EQ(videopanel_tick(&vp, VIDEOPANEL_ESC_TIMEOUT_MS), VIDEOPANEL_CANCEL);

	static screen_t s;
	screen_init(&s, 80, FG, BG);
	video_open(&v);
	videopanel_draw(&vp, &s, 0, FG, BG, BORDER);
	CHECK(row_contains(&s, 0, " SET-UP  Video "));
	CHECK(row_contains(&s, 1, "> Display") && row_contains(&s, 1, "< 1024x600 >"));
	CHECK(row_contains(&s, 2, "  Columns") && row_contains(&s, 2, " 80   132 "));
	CHECK(row_contains(&s, 3, "white   green   amber   blue"));
	CHECK(row_contains(&s, 7, "Blank after") && row_contains(&s, 7, "< 1 min >"));
	CHECK(row_contains(&s, VIDEOPANEL_ROWS - 2, "Esc back"));
	CHECK_EQ(screen_glyph(&s, 79, VIDEOPANEL_ROWS - 2), GLYPH_DEC_GRAPHICS('x')); // inside the box
	CHECK_EQ(screen_glyph(&s, 0, VIDEOPANEL_ROWS - 1), GLYPH_DEC_GRAPHICS('m'));
	video_send(" ");
	videopanel_draw(&vp, &s, 0, FG, BG, BORDER);
	CHECK(row_contains(&s, 1, "< 800x600 >") && row_contains(&s, 1, "Return changes to it"));
	CHECK(VIDEOPANEL_ROWS <= SETUP_ROWS && MODEMPANEL_ROWS <= SETUP_ROWS && CLOCKPANEL_ROWS <= SETUP_ROWS);
}

// Under Colors and Palette, two rows preview the choice: default text,
// bold, status line, and each ANSI color as text (first row) and as a
// background (second row, same column).
static void test_colors_preview(void) {
	static screen_t s;
	screen_init(&s, 80, RGB222(2, 2, 2), 0);
	settings_t v;
	settings_defaults(&v);
	video_open(&v);
	const unsigned palette = 4;
	const unsigned preview = palette + 1; // under Palette
	videopanel_draw(&vp, &s, 0, FG, BG, BORDER);
	CHECK(row_contains(&s, palette - 1, "Colors"));
	CHECK(row_contains(&s, palette, "Palette"));
	CHECK(row_contains(&s, preview, " Text Bold  Status "));
	CHECK(row_contains(&s, preview, "0 1 2 3 4 5 6 7 8 9 A B C D E F"));
	CHECK(row_contains(&s, preview + 1, "0 1 2 3 4 5 6 7 8 9 A B C D E F"));

	unsigned text_col = 0, digits = 0;
	for (unsigned c = 0; c < 80; ++c) {
		if (!text_col && screen_glyph(&s, c, preview) == 'T') {
			text_col = c;
		}
		if (!digits && screen_glyph(&s, c, preview) == '0') {
			digits = c;
		}
	}
	// Palette indices: the palette on screen shows what they look like.
	uint8_t fg, bg;
	screen_colors(&s, text_col, preview, &fg, &bg);
	CHECK_EQ(fg, PALETTE_TEXT);
	CHECK_EQ(bg, PALETTE_BACKGROUND);
	screen_colors(&s, text_col + 5, preview, &fg, &bg); // "Bold"
	CHECK_EQ(fg, PALETTE_BOLD_TEXT);
	CHECK(screen_attr(&s, text_col + 5, preview) & SCREEN_ATTR_BOLD);
	unsigned status_col = text_col + 12; // " Status "
	screen_colors(&s, status_col, preview, &fg, &bg);
	CHECK(fg == PALETTE_BOLD_TEXT && bg == PALETTE_BLUE); // white, color
	for (unsigned i = 0; i < 16; ++i) {
		unsigned col = digits + 2 * i;
		screen_colors(&s, col, preview, &fg, &bg);
		CHECK_EQ(fg, i); // as text
		CHECK_EQ(bg, PALETTE_BACKGROUND);
		screen_colors(&s, col, preview + 1, &fg, &bg);
		CHECK_EQ(bg, i); // as background
		CHECK(fg != bg);
		screen_colors(&s, col + 1, preview + 1, &fg, &bg);
		CHECK_EQ(bg, PALETTE_BACKGROUND); // spaced out with the default background
	}

	// Colors -> blue and Palette -> mono: the samples keep their indices
	// (the owner shows the edited palette); the status sample follows.
	video_select(offsetof(settings_t, colors));
	video_send("\x1b[D"); // white -> blue (wraps)
	video_send("\x1b[B "); // Palette: mono
	CHECK_EQ(vp.values.colors, 3);
	CHECK_EQ(vp.values.palette, 1);
	videopanel_draw(&vp, &s, 0, FG, BG, BORDER);
	screen_colors(&s, digits + 2, preview, &fg, &bg); // red as text
	CHECK(fg == 1 && bg == PALETTE_BACKGROUND);
	screen_colors(&s, status_col, preview, &fg, &bg);
	CHECK(fg == PALETTE_BACKGROUND && bg == PALETTE_TEXT);
}

static void test_reset_key(void) {
	open_with(80);
	CHECK_EQ(send("w", 0), SETUP_NONE); // terminal mode: not offered
	u.with_machine = true;
	CHECK_EQ(send("W", 0), SETUP_RESET);
	CHECK_EQ(send("w", 0), SETUP_RESET);
	CHECK_EQ(send("D", 0), SETUP_DRIVES);

	screen_t s;
	screen_init(&s, 80, FG, BG);
	setup_draw(&u, &s, SCREEN_ROWS - 1 - SETUP_ROWS, "", FG, BG, BORDER);
	char help[81] = "";
	for (unsigned c = 0; c < 80; ++c) {
		help[c] = (char)screen_glyph(&s, c, SCREEN_ROWS - 3);
	}
	CHECK(strstr(help, "R reboot  V video  C clock  P printer  D drives  W reset") != NULL);
}

// T shows the demo screen, in either mode.
static void test_demo_key(void) {
	open_with(80);
	CHECK_EQ(send("t", 0), SETUP_DEMO);
	CHECK_EQ(send("T", 0), SETUP_DEMO);
	screen_t s;
	screen_init(&s, 80, FG, BG);
	setup_draw(&u, &s, SCREEN_ROWS - 1 - SETUP_ROWS, "", FG, BG, BORDER);
	CHECK(row_contains(&s, SCREEN_ROWS - 3, "T demo"));
}

// R reboots, in either mode; the help line says so and still fits 80
// columns.
static void test_reboot_key(void) {
	for (int machine = 0; machine <= 1; ++machine) {
		open_with(80);
		u.with_machine = machine;
		CHECK_EQ(send("r", 0), SETUP_REBOOT);
		CHECK_EQ(send("R", 0), SETUP_REBOOT);
		screen_t s;
		screen_init(&s, 80, FG, BG);
		setup_draw(&u, &s, SCREEN_ROWS - 1 - SETUP_ROWS, "", FG, BG, BORDER);
		CHECK(row_contains(&s, SCREEN_ROWS - 3, "R reboot"));
		CHECK(row_contains(&s, SCREEN_ROWS - 4, "F10 or S save"));
		CHECK(row_contains(&s, SCREEN_ROWS - 4, "Esc leave"));
		// Inside the box: the right-hand line is still there.
		CHECK_EQ(screen_glyph(&s, 79, SCREEN_ROWS - 3), GLYPH_DEC_GRAPHICS('x'));
	}
	// Alt+R (ESC r) is still the Escape key, not a reboot.
	open_with(80);
	CHECK_EQ(send("\x1br", 0), SETUP_CANCEL);
}

// U opens the firmware update, in either mode; the help line says so.
static void test_firmware_key(void) {
	for (int machine = 0; machine <= 1; ++machine) {
		open_with(80);
		u.with_machine = machine;
		CHECK_EQ(send("u", 0), SETUP_FIRMWARE);
		CHECK_EQ(send("U", 0), SETUP_FIRMWARE);
		static screen_t s;
		screen_init(&s, 80, FG, BG);
		setup_draw(&u, &s, SCREEN_ROWS - 1 - SETUP_ROWS, "", FG, BG, BORDER);
		CHECK(row_contains(&s, SCREEN_ROWS - 3, "U update"));
	}
}

// C opens the Clock panel, in either mode; the help line says so.
static void test_clock_key(void) {
	for (int machine = 0; machine <= 1; ++machine) {
		open_with(80);
		u.with_machine = machine;
		CHECK_EQ(send("c", 0), SETUP_CLOCK);
		CHECK_EQ(send("C", 0), SETUP_CLOCK);
		static screen_t s;
		screen_init(&s, 80, FG, BG);
		setup_draw(&u, &s, SCREEN_ROWS - 1 - SETUP_ROWS, "", FG, BG, BORDER);
		CHECK(row_contains(&s, SCREEN_ROWS - 3, "C clock"));
		// SET-UP's own rows stop before the clock's settings.
		CHECK(!row_contains(&s, SCREEN_ROWS - 1 - SETUP_ROWS + 1 + SETUP_ITEMS, "Status line clock"));
	}
}

// ---- the Printer panel (printpanel.h, bd wt6.5) ----

static printpanel_t pp;

static printpanel_action_t print_send(const char *keys) {
	printpanel_action_t last = PRINTPANEL_NONE;
	for (const char *k = keys; *k; ++k) {
		printpanel_action_t a = printpanel_input(&pp, (uint8_t)*k, 0);
		if (a != PRINTPANEL_NONE) {
			last = a;
		}
	}
	return last;
}

// P opens it, in either mode; its rows step the choices, the Target takes
// typing and Backspace; Return wants a target unless the printer is off.
static void test_printer_panel(void) {
	for (int machine = 0; machine <= 1; ++machine) {
		open_with(80);
		u.with_machine = machine;
		CHECK_EQ(send("p", 0), SETUP_PRINTER);
		CHECK_EQ(send("P", 0), SETUP_PRINTER);
		static screen_t s;
		screen_init(&s, 80, FG, BG);
		setup_draw(&u, &s, SCREEN_ROWS - 1 - SETUP_ROWS, "", FG, BG, BORDER);
		CHECK(row_contains(&s, SCREEN_ROWS - 3, "P printer"));
	}
	settings_t v;
	settings_defaults(&v);
	printpanel_open(&pp, &v);
	CHECK_EQ(print_send(" "), PRINTPANEL_REDRAW); // off -> IPP
	CHECK_EQ(pp.values.printer, SETTINGS_PRINTER_IPP);
	CHECK_EQ(print_send("\r"), PRINTPANEL_REDRAW); // no target yet
	CHECK(pp.rows.message != NULL);
	print_send("\x1b[B\x1b[D"); // IPP sends: text -> raw
	CHECK_EQ(pp.values.printer_text, 0);
	print_send("\x1b[B\x1b[C"); // Job ends after: 30 -> 60 s
	CHECK_EQ(pp.values.printer_idle, 60);
	print_send("\x1b[B");
	CHECK_EQ(pp.rows.line, PRINTPANEL_TARGET);
	print_send("192.168.1.10:631/ipp/printx \x7f"); // the space is dropped
	CHECK(strcmp(pp.values.printer_target, "192.168.1.10:631/ipp/print") == 0);
	CHECK_EQ(print_send(" "), PRINTPANEL_NONE); // Space types nothing here
	static screen_t s;
	screen_init(&s, 80, FG, BG);
	const unsigned top = SCREEN_ROWS - 1 - PRINTPANEL_ROWS;
	pp.last_job = "OK, 2 jobs";
	printpanel_draw(&pp, &s, top, FG, BG, BORDER);
	CHECK(row_contains(&s, top + 1, "Printer on TTY2") && row_contains(&s, top + 1, "IPP (AT+PRINT)"));
	CHECK(row_contains(&s, top + 4, "> Target") && row_contains(&s, top + 4, "192.168.1.10:631/ipp/print"));
	CHECK(row_contains(&s, top + 8, "Last job: OK, 2 jobs"));
	CHECK_EQ(print_send("\r"), PRINTPANEL_APPLY);
	// A long target shows its end, inside the box.
	memset(pp.values.printer_target, 'x', SETTINGS_TARGET_MAX);
	memcpy(pp.values.printer_target + SETTINGS_TARGET_MAX - 3, "end", 3);
	printpanel_draw(&pp, &s, top, FG, BG, BORDER);
	CHECK(row_contains(&s, top + 4, "> Target             xxx") && row_contains(&s, top + 4, "xxxend  "));
	CHECK_EQ(screen_glyph(&s, 79, top + 4), screen_glyph(&s, 79, top + 3));
	// Off and IPP only (raw TCP was dropped): Space goes round.
	printpanel_open(&pp, &v);
	print_send("  ");
	CHECK_EQ(pp.values.printer, SETTINGS_PRINTER_OFF);
	CHECK_EQ(print_send("\x1b"), PRINTPANEL_NONE);
	CHECK_EQ(printpanel_tick(&pp, PRINTPANEL_ESC_TIMEOUT_MS), PRINTPANEL_CANCEL);
	// Off needs no target.
	printpanel_open(&pp, &v);
	CHECK_EQ(print_send("\r"), PRINTPANEL_APPLY);
}

// ---- the Telnet panel (telnetpanel.h, bd xir.10) ----

static telnetpanel_t tp;

static telnetpanel_action_t telnet_send(const char *keys) {
	telnetpanel_action_t last = TELNETPANEL_NONE;
	for (const char *k = keys; *k; ++k) {
		telnetpanel_action_t a = telnetpanel_input(&tp, (uint8_t)*k, 0);
		if (a != TELNETPANEL_NONE) {
			last = a;
		}
	}
	return last;
}

// N opens it in terminal mode only; Telnet steps off/auto/on, Terminal
// type and Host take typing; Return on Host dials (not without one), on
// Call hangs up (only in a call), elsewhere keeps.
static void test_telnet_panel(void) {
	static screen_t s;
	for (int machine = 0; machine <= 1; ++machine) {
		open_with(80);
		u.with_machine = machine;
		CHECK_EQ(send("n", 0), machine ? SETUP_NONE : SETUP_TELNET);
		CHECK_EQ(send("N", 0), machine ? SETUP_NONE : SETUP_TELNET);
		screen_init(&s, 80, FG, BG);
		setup_draw(&u, &s, SCREEN_ROWS - 1 - SETUP_ROWS, "", FG, BG, BORDER);
		CHECK(row_contains(&s, SCREEN_ROWS - 3, "N telnet") == !machine);
	}
	settings_t v;
	settings_defaults(&v);
	telnetpanel_open(&tp, &v, TELNETPANEL_MODE);
	CHECK_EQ(telnet_send(" "), TELNETPANEL_REDRAW);
	CHECK_EQ(tp.values.telnet, SETTINGS_TELNET_AUTO);
	telnet_send("\x1b[C");
	CHECK_EQ(tp.values.telnet, SETTINGS_TELNET_ON);
	telnet_send("\x1b[C");
	CHECK_EQ(tp.values.telnet, SETTINGS_TELNET_OFF);
	telnet_send("\x1b[D");
	CHECK_EQ(tp.values.telnet, SETTINGS_TELNET_ON);
	telnet_send("\x1b[B");
	CHECK_EQ(tp.rows.line, TELNETPANEL_TYPE);
	telnet_send("vt102x \x7f");
	CHECK(strcmp(tp.values.telnet_type, "vt102") == 0);
	CHECK_EQ(telnet_send("\r"), TELNETPANEL_APPLY);
	telnet_send("\x1b[B");
	CHECK_EQ(tp.rows.line, TELNETPANEL_HOST);
	CHECK_EQ(telnet_send("\r"), TELNETPANEL_REDRAW); // no host yet
	CHECK(tp.rows.message != NULL);
	telnet_send("bbs.example.org:2323");
	CHECK_EQ(telnet_send("\r"), TELNETPANEL_DIAL);
	telnet_send("\x1b[B"); // User and Password skipped under telnet
	CHECK_EQ(tp.rows.line, TELNETPANEL_CALL);
	CHECK_EQ(telnet_send("\r"), TELNETPANEL_REDRAW); // no call
	tp.call = "bbs.example.org:2323";
	CHECK_EQ(telnet_send("\r"), TELNETPANEL_HANGUP);
	telnet_send("\x1b[B");
	CHECK_EQ(tp.rows.line, TELNETPANEL_PROTO); // round
	telnet_send("\x1b[B");
	CHECK_EQ(tp.rows.line, TELNETPANEL_MODE);
	screen_init(&s, 80, FG, BG);
	const unsigned top = SCREEN_ROWS - 1 - TELNETPANEL_ROWS;
	tp.type_default = "VT52";
	telnetpanel_draw(&tp, &s, top, FG, BG, BORDER);
	CHECK(row_contains(&s, top + 1, "Protocol") && row_contains(&s, top + 1, "SSH"));
	CHECK(row_contains(&s, top + 2, "> Telnet") && row_contains(&s, top + 2, "auto"));
	CHECK(row_contains(&s, top + 3, "vt102"));
	CHECK(row_contains(&s, top + 4, "bbs.example.org:2323"));
	CHECK(row_contains(&s, top + 5, "User") && row_contains(&s, top + 5, "(SSH only)"));
	CHECK(row_contains(&s, top + 7, "hangs up"));
	settings_set_telnet_type(&tp.values, "");
	telnetpanel_draw(&tp, &s, top, FG, BG, BORDER);
	CHECK(row_contains(&s, top + 3, "VT52 (Terminal type's)"));
	// F11 opens at Host; Escape goes back.
	telnetpanel_open(&tp, &v, TELNETPANEL_HOST);
	CHECK_EQ(tp.rows.line, TELNETPANEL_HOST);
	CHECK_EQ(telnet_send("\x1b"), TELNETPANEL_NONE);
	CHECK_EQ(telnetpanel_tick(&tp, TELNETPANEL_ESC_TIMEOUT_MS), TELNETPANEL_CANCEL);
}

// SSH (bd xir.17.12): Protocol to SSH skips Telnet and offers Terminal
// type (the pty's, lower case), User and Password (stars); Host dials only
// with a user and texts Zimodem can take.
static void test_ssh_panel(void) {
	static screen_t s;
	settings_t v;
	settings_defaults(&v);
	settings_set_telnet_host(&v, "shell.example.org");
	telnetpanel_open(&tp, &v, TELNETPANEL_PROTO);
	CHECK_EQ(tp.rows.line, TELNETPANEL_PROTO);
	CHECK_EQ(telnet_send(" "), TELNETPANEL_REDRAW);
	CHECK_EQ(tp.values.call_proto, SETTINGS_PROTO_SSH);
	telnet_send("\x1b[B");
	CHECK_EQ(tp.rows.line, TELNETPANEL_TYPE); // Telnet skipped
	telnet_send("\x1b[B");
	CHECK_EQ(tp.rows.line, TELNETPANEL_HOST);
	CHECK_EQ(telnet_send("\r"), TELNETPANEL_REDRAW); // no user yet
	CHECK(strstr(tp.rows.message, "user name") != NULL);
	telnet_send("\x1b[B");
	CHECK_EQ(tp.rows.line, TELNETPANEL_USER);
	telnet_send("jo e"); // no spaces in a user
	CHECK(strcmp(tp.values.ssh_user, "joe") == 0);
	telnet_send("\x1b[B");
	CHECK_EQ(tp.rows.line, TELNETPANEL_PASSWORD);
	telnet_send("se cret\"x\x7f\x7f");
	CHECK(strcmp(tp.values.ssh_password, "se cret") == 0);
	CHECK_EQ(telnet_send("\r"), TELNETPANEL_APPLY);
	telnet_send("\x1b[A\x1b[A");
	CHECK_EQ(tp.rows.line, TELNETPANEL_HOST);
	CHECK_EQ(telnet_send("\r"), TELNETPANEL_DIAL);
	tp.type_default = "VT52";
	screen_init(&s, 80, FG, BG);
	const unsigned top = SCREEN_ROWS - 1 - TELNETPANEL_ROWS;
	telnetpanel_draw(&tp, &s, top, FG, BG, BORDER);
	CHECK(row_contains(&s, top, "Telnet and SSH"));
	CHECK(row_contains(&s, top + 2, "off (SSH)"));
	CHECK(row_contains(&s, top + 3, "vt52 (Terminal type's)"));
	CHECK(row_contains(&s, top + 5, "joe"));
	CHECK(row_contains(&s, top + 6, "*******"));
	CHECK(!row_contains(&s, top + 6, "se cret"));
	CHECK(row_contains(&s, top + 9, "ATDS"));
	CHECK(row_contains(&s, top + 9, "AT&S"));
	// A password with an @ cannot be sent; the user's : neither.
	telnet_send("\x1b[B\x1b[B");
	CHECK_EQ(tp.rows.line, TELNETPANEL_PASSWORD);
	telnet_send("@");
	telnet_send("\x1b[A\x1b[A");
	CHECK_EQ(telnet_send("\r"), TELNETPANEL_REDRAW);
	CHECK(strstr(tp.rows.message, "cannot take") != NULL);
	CHECK(telnetpanel_ssh_sendable("joe", "a b:c", "host:2222"));
	CHECK(!telnetpanel_ssh_sendable("", "pw", "host"));
	CHECK(!telnetpanel_ssh_sendable("jo:e", "pw", "host"));
	CHECK(!telnetpanel_ssh_sendable("joe", "p,w", "host"));
	CHECK(!telnetpanel_ssh_sendable("joe", "pw", "ho\"st"));
	CHECK(!telnetpanel_ssh_sendable("joe", "pw", ""));
	// The pty's type: the override, else the personality's, lower case.
	char type[SETTINGS_TYPE_MAX + 1];
	CHECK(telnetpanel_ssh_term("", "VT100", type, sizeof type) && strcmp(type, "vt100") == 0);
	CHECK(telnetpanel_ssh_term("XTerm-256color", "VT100", type, sizeof type) && strcmp(type, "xterm-256color") == 0);
	CHECK(!telnetpanel_ssh_term("a\"b", "VT100", type, sizeof type) && type[0] == '\0');
	CHECK(!telnetpanel_ssh_term("toolong", "VT100", type, 4));
	// Opened at Telnet under SSH: the next row it uses.
	v = tp.values; // open clears tp first
	telnetpanel_open(&tp, &v, TELNETPANEL_MODE);
	CHECK_EQ(tp.rows.line, TELNETPANEL_TYPE);
}

// USB log is SET-UP's last row: off unless saved, or the SD card.
static void test_usb_log_row(void) {
	static screen_t s;
	screen_init(&s, 80, FG, BG);
	const unsigned top = SCREEN_ROWS - 1 - SETUP_ROWS;
	open_with(80);
	send("\x1b[A", 0); // round to the last row
	CHECK_EQ(u.rows.line, SETUP_ITEMS - 1);
	CHECK_EQ(u.values.usb_log, SETTINGS_USB_LOG_OFF);
	send(" ", 0);
	CHECK_EQ(u.values.usb_log, SETTINGS_USB_LOG_SD);
	setup_draw(&u, &s, top, "", FG, BG, BORDER);
	const unsigned row = top + SETUP_ITEMS;
	CHECK(row_contains(&s, row, "> USB log") && row_contains(&s, row, "SD card USBLOG.TXT"));
	send(" ", 0);
	CHECK_EQ(u.values.usb_log, SETTINGS_USB_LOG_OFF);
}

// ---- the Clock panel (clockpanel.h, bd 1ls.6.4) ----

static clockpanel_t cp;

static clockpanel_action_t clock_send(const char *keys) {
	clockpanel_action_t last = CLOCKPANEL_NONE;
	for (const char *k = keys; *k; ++k) {
		clockpanel_action_t a = clockpanel_input(&cp, (uint8_t)*k, 0);
		if (a != CLOCKPANEL_NONE) {
			last = a;
		}
	}
	return last;
}

static uint32_t secs_at(unsigned y, unsigned mo, unsigned d, unsigned h, unsigned mi, unsigned sec) {
	datetime_t t = {(uint16_t)y, (uint8_t)mo, (uint8_t)d, (uint8_t)h, (uint8_t)mi, (uint8_t)sec, 0};
	uint32_t secs = 0;
	CHECK(datetime_to_secs(&t, &secs));
	return secs;
}

static void clock_open_at(uint32_t secs) {
	settings_t v;
	settings_defaults(&v);
	clockpanel_open(&cp, &v, secs, true, true);
}

// The sound rows under the clock's: Bell, Sound chip, Stereo, Sound DAC.
// The DAC not fitted fixes the first three at off (skipped); without a DAC
// on the board all four are.
static void test_clock_panel_sound(void) {
	static screen_t s;
	screen_init(&s, 80, FG, BG);
	const unsigned top = SCREEN_ROWS - 1 - CLOCKPANEL_ROWS;
	clock_open_at(0);
	CHECK_EQ(clock_send("\x1b[A"), CLOCKPANEL_REDRAW); // Up from Date: Sound DAC
	CHECK_EQ(cp.rows.line, (unsigned)CLOCKPANEL_LINES - 1);
	CHECK_EQ(clock_send("\x1b[A "), CLOCKPANEL_REDRAW);
	CHECK_EQ(cp.values.sound_stereo, SETTINGS_STEREO_ABC);
	CHECK_EQ(clock_send("\x1b[A "), CLOCKPANEL_REDRAW);
	CHECK_EQ(cp.values.sound_level, SETTINGS_SOUND_DEFAULT + 1);
	CHECK_EQ(clock_send("\x1b[A\x1b[C"), CLOCKPANEL_REDRAW);
	CHECK_EQ(cp.values.bell, SETTINGS_BELL_DEFAULT + 1);
	clockpanel_draw(&cp, &s, top, FG, BG, BORDER);
	CHECK(row_contains(&s, top, "SET-UP  Clock and sound"));
	CHECK(row_contains(&s, top + 9, "> Bell") && row_contains(&s, top + 9, " off   1   2   3"));
	CHECK(row_contains(&s, top + 10, "Sound chip") && row_contains(&s, top + 10, "9   10"));
	CHECK(row_contains(&s, top + 11, "Stereo") && row_contains(&s, top + 11, " mono   ABC   ACB"));
	CHECK(row_contains(&s, top + 12, "Sound DAC") && row_contains(&s, top + 12, " fitted   not fitted"));
	// Not fitted: Bell, Sound chip and Stereo off, skipped.
	CHECK_EQ(clock_send("\x1b[B\x1b[B\x1b[B "), CLOCKPANEL_REDRAW);
	CHECK_EQ(cp.values.sound_dac, 0);
	CHECK_EQ(clock_send("\x1b[A"), CLOCKPANEL_REDRAW);
	CHECK_EQ(cp.rows.line, 4u); // Date's format
	clockpanel_draw(&cp, &s, top, FG, BG, BORDER);
	CHECK(row_contains(&s, top + 9, " off  (the DAC is not fitted)"));
	CHECK(row_contains(&s, top + 10, " off  (the DAC is not fitted)"));
	CHECK(row_contains(&s, top + 11, " mono  (the DAC is not fitted)"));
	CHECK_EQ(cp.values.bell, SETTINGS_BELL_DEFAULT + 1); // kept for when it is
	// No DAC on the board: all three.
	settings_t v;
	settings_defaults(&v);
	clockpanel_open(&cp, &v, 0, true, false);
	CHECK_EQ(clock_send("\x1b[A"), CLOCKPANEL_REDRAW);
	CHECK_EQ(cp.rows.line, 4u);
	clockpanel_draw(&cp, &s, top, FG, BG, BORDER);
	CHECK(row_contains(&s, top + 9, " off  (no DAC on this board)"));
	CHECK(row_contains(&s, top + 12, " not fitted  (no DAC on this board)"));
}

// Date and Time follow the clock until typed in; Return then sets nothing.
static void test_clock_panel_follows(void) {
	uint32_t now = secs_at(2026, 10, 22, 13, 45, 30);
	clock_open_at(now);
	CHECK(strcmp(cp.date, "2026-10-22") == 0);
	CHECK(strcmp(cp.time, "13:45:30") == 0);
	CHECK_EQ(clockpanel_tick(&cp, 0, now), CLOCKPANEL_NONE);
	CHECK_EQ(clockpanel_tick(&cp, 0, now + 31), CLOCKPANEL_REDRAW);
	CHECK(strcmp(cp.time, "13:46:01") == 0);
	CHECK_EQ(clock_send("\r"), CLOCKPANEL_APPLY);
	uint32_t secs;
	CHECK(!clockpanel_time(&cp, &secs));

	static screen_t s;
	screen_init(&s, 80, FG, BG);
	const unsigned top = SCREEN_ROWS - 1 - CLOCKPANEL_ROWS;
	clockpanel_draw(&cp, &s, top, FG, BG, BORDER);
	CHECK(row_contains(&s, top, "SET-UP  Clock"));
	CHECK(row_contains(&s, top + 1, "> Date") && row_contains(&s, top + 1, "2026-10-22"));
	CHECK(row_contains(&s, top + 2, "Time") && row_contains(&s, top + 2, "13:46:01"));
	CHECK(row_contains(&s, top + 4, "Status line clock") && row_contains(&s, top + 4, "24 h   12 h   off"));
	CHECK(row_contains(&s, top + 7, "Status line shows  13:46")); // the default format
	// Without an RTC the title says it lasts until power-off.
	settings_t v;
	settings_defaults(&v);
	clockpanel_open(&cp, &v, now, false, true);
	clockpanel_draw(&cp, &s, top, FG, BG, BORDER);
	CHECK(row_contains(&s, top, "no RTC"));
}

// Digits overwrite the one under the cursor, skipping the separators;
// Return sets the clock to them.
static void test_clock_panel_typing(void) {
	clock_open_at(secs_at(2026, 10, 22, 13, 45, 30));
	CHECK_EQ(clock_send("20251231"), CLOCKPANEL_REDRAW);
	CHECK(strcmp(cp.date, "2025-12-31") == 0);
	CHECK(cp.edited);
	CHECK_EQ(clockpanel_tick(&cp, 0, secs_at(2026, 10, 22, 13, 50, 0)), CLOCKPANEL_NONE); // stays as typed
	CHECK(strcmp(cp.date, "2025-12-31") == 0);
	// Down to Time; Right twice skips the colon.
	CHECK_EQ(clock_send("\x1b[B23"), CLOCKPANEL_REDRAW);
	CHECK_EQ(cp.cursor, 3u);
	CHECK_EQ(clock_send("59"), CLOCKPANEL_REDRAW);
	CHECK_EQ(clock_send("\x7f\x7f"), CLOCKPANEL_REDRAW); // Backspace twice: back on 59's 5
	CHECK_EQ(clock_send("5958"), CLOCKPANEL_REDRAW);
	CHECK(strcmp(cp.time, "23:59:58") == 0);
	CHECK_EQ(clock_send("7"), CLOCKPANEL_REDRAW); // at the end: the last digit again
	CHECK(strcmp(cp.time, "23:59:57") == 0);
	CHECK_EQ(clock_send("\x1b[D\x1b[D\x1b[D"), CLOCKPANEL_REDRAW);
	CHECK_EQ(cp.cursor, 3u);
	CHECK_EQ(clock_send("\r"), CLOCKPANEL_APPLY);
	uint32_t secs;
	CHECK(clockpanel_time(&cp, &secs));
	CHECK_EQ(secs, secs_at(2025, 12, 31, 23, 59, 57));

	// Not a date: Return stays, with a message.
	clock_open_at(secs_at(2026, 10, 22, 13, 45, 30));
	CHECK_EQ(clock_send("20260230\r"), CLOCKPANEL_REDRAW);
	CHECK(cp.rows.message != NULL);
	CHECK(!clockpanel_time(&cp, &secs));
	CHECK_EQ(clock_send("\x1b[D2"), CLOCKPANEL_REDRAW); // the 3 of 30 made a 2
	CHECK(strcmp(cp.date, "2026-02-20") == 0);
	CHECK(cp.rows.message == NULL);
	CHECK_EQ(clock_send("\r"), CLOCKPANEL_APPLY);
}

// The status line rows step through the clock settings' choices, and the
// sample shows what they give.
static void test_clock_panel_format(void) {
	uint32_t now = secs_at(2026, 10, 22, 13, 45, 30);
	clock_open_at(now);
	CHECK_EQ(clock_send("\x1b[B\x1b[B\x1b[C"), CLOCKPANEL_REDRAW);
	CHECK_EQ(cp.values.clock, SETTINGS_CLOCK_12H);
	CHECK_EQ(clock_send("\x1b[B "), CLOCKPANEL_REDRAW);
	CHECK_EQ(cp.values.clock_seconds, 1);
	CHECK_EQ(clock_send("\x1b[B  "), CLOCKPANEL_REDRAW);
	CHECK_EQ(cp.values.clock_date, SETTINGS_DATE_SHORT);
	static screen_t s;
	screen_init(&s, 80, FG, BG);
	const unsigned top = SCREEN_ROWS - 1 - CLOCKPANEL_ROWS;
	clockpanel_draw(&cp, &s, top, FG, BG, BORDER);
	CHECK(row_contains(&s, top + 7, "Thu 22 Oct  1:45:30 PM"));
	// Down past the sound rows wraps to Date; Up from Date to the last row
	// (Sound DAC), then up to Date's format.
	CHECK_EQ(clock_send("\x1b[B\x1b[B\x1b[B\x1b[B\x1b[B"), CLOCKPANEL_REDRAW);
	CHECK_EQ(cp.rows.line, (unsigned)CLOCKPANEL_DATE);
	CHECK_EQ(clock_send("\x1b[A"), CLOCKPANEL_REDRAW);
	CHECK_EQ(cp.rows.line, (unsigned)CLOCKPANEL_LINES - 1);
	CHECK_EQ(clock_send("\x1b[A\x1b[A\x1b[A\x1b[A\x1b[D"), CLOCKPANEL_REDRAW);
	CHECK_EQ(cp.values.clock_date, SETTINGS_DATE_ISO);
	// Off: the sample says so; Space on Date does nothing.
	CHECK_EQ(clock_send("\x1b[A\x1b[A "), CLOCKPANEL_REDRAW);
	CHECK_EQ(cp.values.clock, SETTINGS_CLOCK_OFF);
	clockpanel_draw(&cp, &s, top, FG, BG, BORDER);
	CHECK(row_contains(&s, top + 7, "no clock"));
	CHECK_EQ(clock_send("\x1b[A\x1b[A"), CLOCKPANEL_REDRAW);
	CHECK_EQ(cp.rows.line, (unsigned)CLOCKPANEL_DATE);
	CHECK_EQ(clock_send(" "), CLOCKPANEL_NONE);
	CHECK(!cp.edited);
}

static void test_clock_panel_escape(void) {
	clock_open_at(1000);
	CHECK_EQ(clockpanel_input(&cp, 0x1b, 50), CLOCKPANEL_NONE);
	CHECK_EQ(clockpanel_tick(&cp, 100, 1000), CLOCKPANEL_NONE);
	CHECK_EQ(clockpanel_tick(&cp, 150, 1000), CLOCKPANEL_CANCEL);
	clock_open_at(1000);
	CHECK_EQ(clock_send("\x1bx"), CLOCKPANEL_CANCEL);
}

static void test_mode_setting(void) {
	open_with(80);
	CHECK_EQ(u.values.mode, SETTINGS_MODE_TERMINAL);
	for (unsigned i = 0; i < row_of(offsetof(settings_t, mode)); ++i) {
		send("\x1b[B", 0);
	}
	CHECK_EQ(send(" ", 0), SETUP_REDRAW);
	CHECK_EQ(u.values.mode, SETTINGS_MODE_CPM);
}

static void test_status_line_setting(void) {
	open_with(80);
	CHECK_EQ(u.values.status_line, 1);
	setup_select(&u, offsetof(settings_t, status_line));
	CHECK_EQ(send("\x1b[C", 0), SETUP_REDRAW);
	CHECK_EQ(u.values.status_line, 0);
	CHECK_EQ(send("\x1b[C", 0), SETUP_REDRAW);
	CHECK_EQ(u.values.status_line, SETTINGS_STATUS_DEBUG);
	CHECK_EQ(send("\x1b[C", 0), SETUP_REDRAW);
	CHECK_EQ(u.values.status_line, SETTINGS_STATUS_DEBUG_USB);
	CHECK_EQ(send("\x1b[C", 0), SETUP_REDRAW);
	CHECK_EQ(u.values.status_line, SETTINGS_STATUS_DEBUG_SERIAL);
	CHECK_EQ(send("\x1b[C", 0), SETUP_REDRAW);
	CHECK_EQ(u.values.status_line, 1);
}

static void test_blank_after_setting(void) {
	settings_t v;
	settings_defaults(&v);
	video_open(&v);
	CHECK_EQ(vp.values.blank_after, 0);
	video_select(offsetof(settings_t, blank_after));
	CHECK_EQ(video_send("\x1b[C"), VIDEOPANEL_REDRAW);
	CHECK_EQ(vp.values.blank_after, 1);
	video_send("\x1b[D\x1b[D"); // wraps
	CHECK_EQ(vp.values.blank_after, 60);
	// More choices than fit inline: just the current one, as "< 60 min >".
	static screen_t scr;
	screen_init(&scr, 80, FG, BG);
	videopanel_draw(&vp, &scr, 0, FG, BG, BORDER);
	CHECK(row_contains(&scr, 7, "> Blank after")); // under the preview rows
	CHECK(row_contains(&scr, 7, "< 60 min >"));
}

// Flow control, under Data/parity/stop: none, RTS/CTS, XON/XOFF; a board
// without CTS/RTS pins is not offered RTS/CTS (dmt.27).
static void test_flow_control_row(void) {
	static screen_t s;
	screen_init(&s, 80, FG, BG);
	const unsigned row = row_of(offsetof(settings_t, flow));
	CHECK_EQ(row, row_of(offsetof(settings_t, framing)) + 1);
	open_with(80);
	CHECK_EQ(u.values.flow, SETTINGS_FLOW_NONE);
	u.rows.line = row;
	send(" ", 0);
	CHECK_EQ(u.values.flow, SETTINGS_FLOW_RTSCTS);
	send(" ", 0);
	CHECK_EQ(u.values.flow, SETTINGS_FLOW_XONXOFF);
	send(" ", 0);
	CHECK_EQ(u.values.flow, SETTINGS_FLOW_NONE);

	open_with(80);
	u.no_rtscts = true;
	u.rows.line = row;
	send("\x1b[C", 0);
	CHECK_EQ(u.values.flow, SETTINGS_FLOW_XONXOFF); // past RTS/CTS
	send("\x1b[C", 0);
	CHECK_EQ(u.values.flow, SETTINGS_FLOW_NONE);
	send("\x1b[D", 0);
	CHECK_EQ(u.values.flow, SETTINGS_FLOW_XONXOFF);
	setup_draw(&u, &s, 0, "", FG, BG, BORDER);
	CHECK(row_contains(&s, 1 + row, "> Flow control"));
	CHECK(row_contains(&s, 1 + row, " none   XON/XOFF "));
	CHECK(!row_contains(&s, 1 + row, "RTS/CTS"));
}

// The Port row (bd xir.17.3, WIFI_MODEM builds): before Baud rate. With the
// WiFi modem, Baud rate and Flow control show its fixed line and are
// skipped; Return on the Port row opens the Modem panel once the modem is
// the saved Port.
static void test_port_row(void) {
	static screen_t s;
	screen_init(&s, 80, FG, BG);
	const unsigned port = row_of(offsetof(settings_t, port));
	const unsigned baud = row_of(offsetof(settings_t, baud));
	const unsigned flow = row_of(offsetof(settings_t, flow));
	CHECK_EQ(port, row_of(offsetof(settings_t, local_echo)) + 1);
	CHECK_EQ(baud, port + 1);
	open_with(80);
	CHECK_EQ(u.values.port, SETTINGS_PORT_SERIAL);
	u.rows.line = port;
	send(" ", 0);
	CHECK_EQ(u.values.port, SETTINGS_PORT_WIFI);
	setup_draw(&u, &s, 0, "", FG, BG, BORDER);
	CHECK(row_contains(&s, 1 + port, "> Port"));
	CHECK(row_contains(&s, 1 + port, " serial   WiFi modem "));
	CHECK(row_contains(&s, 1 + port, "restarts; Return: modem"));
	CHECK(row_contains(&s, 1 + baud, "(WiFi modem)"));
	CHECK_EQ(send("\r", 0), SETUP_MODEM); // a new Port: its network can be set before the save

	settings_t v;
	settings_defaults(&v);
	v.port = SETTINGS_PORT_WIFI;
	v.baud = 4; // 9600 and XON/XOFF kept for the serial port
	v.flow = SETTINGS_FLOW_XONXOFF;
	v.framing = 4; // 7E1
	CHECK(settings_wifi(&v));
	unsigned bits, stop;
	char parity;
	settings_framing(&v, &bits, &parity, &stop);
	CHECK(bits == 8 && parity == 'N' && stop == 1);
	CHECK_EQ(settings_baud_rate(&v), SETTINGS_MODEM_BAUD);
	CHECK_EQ(settings_flow(&v), SETTINGS_FLOW_RTSCTS);
	setup_open(&u, &v);
	setup_draw(&u, &s, 0, "", FG, BG, BORDER);
	CHECK(row_contains(&s, 1 + port, "Return: modem settings"));
	CHECK(row_contains(&s, 1 + baud, " 921600  (WiFi modem)"));
	CHECK(row_contains(&s, 1 + baud + 1, " 8N1  (WiFi modem)"));
	CHECK(row_contains(&s, 1 + flow, " RTS/CTS  (WiFi modem)"));
	CHECK(!row_contains(&s, 1 + flow, "XON/XOFF"));
	u.rows.line = port;
	send("\x1b[B", 0); // past Baud rate, Data/parity/stop and Flow control
	CHECK_EQ(u.rows.line, flow + 1);
	send("\x1b[A", 0);
	CHECK_EQ(u.rows.line, port);
	CHECK_EQ(send("\r", 0), SETUP_MODEM);
	u.rows.line = baud + 1;
	CHECK_EQ(send("\r", 0), SETUP_REDRAW); // no panel elsewhere
	CHECK_EQ(u.values.baud, 4);
	CHECK_EQ(u.values.flow, SETTINGS_FLOW_XONXOFF);
	CHECK_EQ(u.values.framing, 4);
	// Back to serial: the line's rows count again.
	u.rows.line = port;
	send(" ", 0);
	CHECK_EQ(u.values.port, SETTINGS_PORT_SERIAL);
	CHECK(!settings_field_fixed(&u.values, offsetof(settings_t, baud)));
	CHECK_EQ(settings_baud_rate(&u.values), 9600);
	CHECK_EQ(send("\r", 0), SETUP_REDRAW);
	CHECK(setup_restarts(&u));
}

// The ADM-3A is 80 columns only: Columns shows 80 and what fixes it, is
// skipped by Up/Down and cannot change, and its own value is kept (dmt.39).
static void test_columns_fixed_by_adm3a(void) {
	static screen_t s;
	screen_init(&s, 80, FG, BG);
	settings_t v;
	settings_defaults(&v);
	v.columns = 132;
	v.term_type = SETTINGS_TERM_ADM3A;
	video_open(&v);
	for (unsigned i = 0; i < 2 * VIDEOPANEL_LINES; ++i) {
		video_send(i < VIDEOPANEL_LINES ? "\x1b[B" : "\x1b[A");
		CHECK(videopanel_field(vp.rows.line) != offsetof(settings_t, columns));
	}
	videopanel_draw(&vp, &s, 0, FG, BG, BORDER);
	CHECK(row_contains(&s, 2, "  Columns"));
	CHECK(row_contains(&s, 2, " 80  (ADM-3A)")); // where 132 would be
	CHECK(!row_contains(&s, 2, "132"));
	char line[81];
	for (unsigned c = 0; c < 80; ++c) {
		line[c] = (char)screen_glyph(&s, c, 2);
	}
	line[80] = 0;
	unsigned at80 = (unsigned)(strstr(line, " 80 ") - line) + 1;
	uint8_t fg, bg;
	screen_colors(&s, at80, 2, &fg, &bg);
	CHECK(fg == BG && bg == FG); // the value in use, reversed
	videopanel_keep(&vp, &v);
	CHECK_EQ(v.columns, 132); // kept
	// Live: a Display with room for 80 only fixes it, another frees it.
	v.term_type = SETTINGS_TERM_VT100;
	video_open(&v);
	video_send("\x1b[D"); // round to the last, 720x576
	CHECK(settings_display_only_80(vp.values.display));
	videopanel_draw(&vp, &s, 0, FG, BG, BORDER);
	CHECK(row_contains(&s, 2, " 80  (720x576)"));
	video_send("\x1b[B");
	CHECK_EQ(videopanel_field(vp.rows.line), offsetof(settings_t, colors)); // past Columns
	video_send("\x1b[A\x1b[C\x1b[B"); // 1024x600 again
	CHECK_EQ(videopanel_field(vp.rows.line), offsetof(settings_t, columns));
	video_send(" ");
	CHECK_EQ(vp.values.columns, 80);
}

// The panel is a box in the border color; the selected setting's name is
// bold and its current choice reversed, so mono shows them too.
static void test_box_and_selection(void) {
	static screen_t s;
	screen_init(&s, 80, FG, BG);
	open_with(80);
	send("\x1b[B", 0); // Local echo
	const unsigned top = SCREEN_ROWS - 1 - SETUP_ROWS, bottom = top + SETUP_ROWS - 1;
	setup_draw(&u, &s, top, "build x", FG, BG, BORDER);
	CHECK_EQ(screen_glyph(&s, 0, top), GLYPH_DEC_GRAPHICS('l'));
	CHECK_EQ(screen_glyph(&s, 79, top), GLYPH_DEC_GRAPHICS('k'));
	CHECK_EQ(screen_glyph(&s, 0, bottom), GLYPH_DEC_GRAPHICS('m'));
	CHECK_EQ(screen_glyph(&s, 79, bottom), GLYPH_DEC_GRAPHICS('j'));
	CHECK_EQ(screen_glyph(&s, 40, bottom), GLYPH_DEC_GRAPHICS('q'));
	for (unsigned r = top + 1; r < bottom; ++r) {
		CHECK_EQ(screen_glyph(&s, 0, r), GLYPH_DEC_GRAPHICS('x'));
		CHECK_EQ(screen_glyph(&s, 79, r), GLYPH_DEC_GRAPHICS('x'));
	}
	uint8_t fg, bg;
	screen_colors(&s, 0, top + 3, &fg, &bg);
	CHECK(fg == BORDER && bg == BG);
	CHECK(row_contains(&s, top, " SET-UP  build x "));
	screen_colors(&s, 3, top, &fg, &bg); // the title: text colors
	CHECK(fg == FG && bg == BG);
	// "> Local echo" in bold; "Backspace sends" not.
	CHECK(row_contains(&s, top + 2, "> Local echo"));
	CHECK(screen_attr(&s, 4, top + 2) & SCREEN_ATTR_BOLD);
	CHECK(!(screen_attr(&s, 4, top + 1) & SCREEN_ATTR_BOLD));
	// A long title stops short of the corner.
	char title[200];
	memset(title, 'x', sizeof title - 1);
	title[sizeof title - 1] = 0;
	setup_draw(&u, &s, top, title, FG, BG, BORDER);
	CHECK_EQ(screen_glyph(&s, 79, top), GLYPH_DEC_GRAPHICS('k'));
	CHECK_EQ(screen_glyph(&s, 78, top), ' ');
}

// The Modem panel (bd xir.17.4): the network typed (spaces too), the
// password as stars; Return on them joins, on Reset modem resets, on
// Defaults asks first; Update firmware checks, then flashes; the modem's
// state as the owner gives it.
static void test_modem_panel(void) {
	static screen_t s;
	screen_init(&s, 80, FG, BG);
	static modempanel_t p;
	settings_t v;
	settings_defaults(&v);
	modempanel_open(&p, &v);
	CHECK_EQ(p.rows.line, MODEMPANEL_NETWORK);
	for (const char *k = "My Netx"; *k; ++k) {
		CHECK_EQ(modempanel_input(&p, (uint8_t)*k, 0), MODEMPANEL_REDRAW);
	}
	CHECK_EQ(modempanel_input(&p, 0x7f, 0), MODEMPANEL_REDRAW); // Backspace
	CHECK(strcmp(p.values.wifi_ssid, "My Net") == 0);
	modempanel_input(&p, 0x1b, 0);
	modempanel_input(&p, '[', 0);
	CHECK_EQ(modempanel_input(&p, 'B', 0), MODEMPANEL_REDRAW);
	CHECK_EQ(p.rows.line, MODEMPANEL_PASSWORD);
	for (const char *k = "pa ss"; *k; ++k) {
		modempanel_input(&p, (uint8_t)*k, 0);
	}
	p.status = (modempanel_status_t){.state = "ready", .joined = true, .ssid = "My Net", .ip = "192.168.1.50",
		.version = "4.0.3-frankless", .rom = "rst cause:2, boot mode:(3,6)", .module = "ESP8266 (esp12f)"};
	modempanel_draw(&p, &s, 0, FG, BG, BORDER);
	CHECK(row_contains(&s, 0, "WiFi modem"));
	CHECK(row_contains(&s, 1, "  Network"));
	CHECK(row_contains(&s, 1, "My Net"));
	CHECK(row_contains(&s, 2, "> Password"));
	CHECK(row_contains(&s, 2, "*****"));
	CHECK(!row_contains(&s, 2, "pa ss"));
	CHECK(row_contains(&s, 3, "DHCP"));
	CHECK(row_contains(&s, 4, "IP address"));
	CHECK(row_contains(&s, 7, "DNS server"));
	CHECK(row_contains(&s, 10, "Update firmware"));
	CHECK(row_contains(&s, 12, "ready, on My Net, 192.168.1.50"));
	CHECK(!row_contains(&s, 12, "static"));
	CHECK(row_contains(&s, 13, "4.0.3-frankless"));
	CHECK(row_contains(&s, 13, "on ESP8266 (esp12f), boot: rst cause:2"));
	CHECK_EQ(screen_glyph(&s, 79, 13), screen_glyph(&s, 79, 12)); // the box's side kept
	CHECK(row_contains(&s, 14, "none"));
	CHECK_EQ(modempanel_input(&p, '\r', 0), MODEMPANEL_JOIN);
	CHECK(strcmp(p.values.wifi_password, "pa ss") == 0);
	// Starting: the step; not joined: what it is set to.
	p.status = (modempanel_status_t){.state = "finding its rate", .busy = true};
	modempanel_draw(&p, &s, 0, FG, BG, BORDER);
	CHECK(row_contains(&s, 12, "finding its rate..."));
	p.status = (modempanel_status_t){.state = "ready", .ssid = "Other", .problem = "it did not join the network"};
	modempanel_draw(&p, &s, 0, FG, BG, BORDER);
	CHECK(row_contains(&s, 12, "no network: set to Other"));
	CHECK(row_contains(&s, 14, "it did not join the network"));
	// Reset modem (Address, then the static addresses skipped under DHCP);
	// Defaults twice; moving away forgets the first.
	modempanel_input(&p, 0x1b, 0);
	modempanel_input(&p, '[', 0);
	modempanel_input(&p, 'B', 0);
	CHECK_EQ(p.rows.line, MODEMPANEL_ADDRESSING);
	modempanel_input(&p, 0x1b, 0);
	modempanel_input(&p, '[', 0);
	modempanel_input(&p, 'B', 0);
	CHECK_EQ(p.rows.line, MODEMPANEL_RESET_LINE);
	CHECK_EQ(modempanel_input(&p, '\r', 0), MODEMPANEL_RESET);
	modempanel_input(&p, 0x1b, 0);
	modempanel_input(&p, '[', 0);
	modempanel_input(&p, 'B', 0);
	CHECK_EQ(modempanel_input(&p, '\r', 0), MODEMPANEL_REDRAW);
	CHECK(p.confirm);
	CHECK(p.rows.message && strstr(p.rows.message, "Return again"));
	modempanel_input(&p, 0x1b, 0);
	modempanel_input(&p, '[', 0);
	modempanel_input(&p, 'A', 0); // away and back: asks again
	modempanel_input(&p, 0x1b, 0);
	modempanel_input(&p, '[', 0);
	modempanel_input(&p, 'B', 0);
	CHECK(!p.confirm);
	CHECK_EQ(modempanel_input(&p, '\r', 0), MODEMPANEL_REDRAW);
	CHECK_EQ(modempanel_input(&p, '\r', 0), MODEMPANEL_DEFAULTS);
	// Update firmware (bd xir.17.10): Return checks the file; once the
	// owner found it good, Return again flashes it; moving off forgets it;
	// while flashing keys do nothing, Escape too.
	modempanel_input(&p, 0x1b, 0);
	modempanel_input(&p, '[', 0);
	modempanel_input(&p, 'B', 0);
	CHECK_EQ(p.rows.line, MODEMPANEL_UPDATE_LINE);
	CHECK_EQ(modempanel_input(&p, '\r', 0), MODEMPANEL_UPDATE);
	CHECK_EQ(modempanel_input(&p, '\r', 0), MODEMPANEL_UPDATE); // not checked yet: again
	p.update_ready = true;
	CHECK_EQ(modempanel_input(&p, '\r', 0), MODEMPANEL_FLASH);
	CHECK(!p.update_ready);
	p.update_ready = true;
	modempanel_input(&p, 0x1b, 0);
	modempanel_input(&p, '[', 0);
	modempanel_input(&p, 'A', 0);
	CHECK(!p.update_ready);
	modempanel_input(&p, 0x1b, 0);
	modempanel_input(&p, '[', 0);
	modempanel_input(&p, 'B', 0);
	p.flashing = true;
	CHECK_EQ(modempanel_input(&p, 0x1b, 2000), MODEMPANEL_NONE);
	CHECK_EQ(modempanel_tick(&p, 3000), MODEMPANEL_NONE);
	CHECK_EQ(modempanel_input(&p, '\r', 3000), MODEMPANEL_NONE);
	modempanel_draw(&p, &s, 0, FG, BG, BORDER);
	CHECK(row_contains(&s, MODEMPANEL_ROWS - 2, "Writing the module"));
	p.flashing = false;
	// Down from Update firmware wraps to Network; a lone ESC cancels.
	modempanel_input(&p, 0x1b, 0);
	modempanel_input(&p, '[', 0);
	modempanel_input(&p, 'B', 0);
	CHECK_EQ(p.rows.line, MODEMPANEL_NETWORK);
	CHECK_EQ(modempanel_input(&p, 0x1b, 1000), MODEMPANEL_NONE);
	CHECK_EQ(modempanel_tick(&p, 1000 + MODEMPANEL_ESC_TIMEOUT_MS), MODEMPANEL_CANCEL);
}

static void panel_key(modempanel_t *p, uint8_t final) {
	modempanel_input(p, 0x1b, 0);
	modempanel_input(p, '[', 0);
	modempanel_input(p, final, 0);
}

static void panel_type(modempanel_t *p, const char *text) {
	for (; *text; ++text) {
		modempanel_input(p, (uint8_t)*text, 0);
	}
}

// Static addressing on the Modem panel (bd xir.17.8): Space or Left/Right
// on Address; the four rows then, digits and dots only; Return checks them
// and puts them into the values; back to DHCP keeps them.
static void test_modem_panel_static(void) {
	static screen_t s;
	screen_init(&s, 80, FG, BG);
	static modempanel_t p;
	settings_t v;
	settings_defaults(&v);
	settings_set_wifi_ssid(&v, "My Net");
	modempanel_open(&p, &v);
	panel_key(&p, 'B');
	panel_key(&p, 'B');
	CHECK_EQ(p.rows.line, MODEMPANEL_ADDRESSING);
	CHECK_EQ(modempanel_input(&p, ' ', 0), MODEMPANEL_REDRAW);
	CHECK(settings_static_ip(&p.values));
	panel_key(&p, 'C');
	CHECK(!settings_static_ip(&p.values));
	panel_key(&p, 'D');
	CHECK(settings_static_ip(&p.values));
	// Return with the addresses empty: says which, goes there.
	CHECK_EQ(modempanel_input(&p, '\r', 0), MODEMPANEL_REDRAW);
	CHECK(p.rows.message && strstr(p.rows.message, "IP address"));
	CHECK_EQ(p.rows.line, MODEMPANEL_IP);
	panel_type(&p, "192.168.1.7x7"); // the x dropped
	CHECK(strcmp(p.address[SETTINGS_ADDR_IP], "192.168.1.77") == 0);
	panel_key(&p, 'B');
	panel_type(&p, "255.255.255.0");
	panel_key(&p, 'B');
	panel_type(&p, "192.168.2.1"); // not on the subnet
	panel_key(&p, 'B');
	CHECK_EQ(p.rows.line, MODEMPANEL_DNS);
	panel_type(&p, "1.1.1.1");
	CHECK_EQ(modempanel_input(&p, '\r', 0), MODEMPANEL_REDRAW);
	CHECK(p.rows.message && strstr(p.rows.message, "gateway"));
	CHECK(!settings_static_ip(&v) && ipv4_is_zero(p.values.wifi_address[SETTINGS_ADDR_IP]));
	panel_key(&p, 'A');
	modempanel_input(&p, 0x7f, 0);
	modempanel_input(&p, 0x7f, 0);
	modempanel_input(&p, 0x7f, 0);
	panel_type(&p, "1.1");
	CHECK(strcmp(p.address[SETTINGS_ADDR_GATEWAY], "192.168.1.1") == 0);
	modempanel_draw(&p, &s, 0, FG, BG, BORDER);
	// Both choices, as SET-UP's rows; the current one reversed.
	CHECK(row_contains(&s, 3, " DHCP   static "));
	{
		unsigned dhcp = 0, stat = 0;
		for (unsigned c = 0; c + 6 < 80; ++c) {
			if (screen_glyph(&s, c, 3) == 'D' && screen_glyph(&s, c + 1, 3) == 'H') {
				dhcp = c;
			}
			if (screen_glyph(&s, c, 3) == 's' && screen_glyph(&s, c + 1, 3) == 't') {
				stat = c;
			}
		}
		CHECK(dhcp && stat);
		uint8_t fg, bg;
		screen_colors(&s, stat, 3, &fg, &bg);
		CHECK(fg == BG && bg == FG);
		screen_colors(&s, dhcp, 3, &fg, &bg);
		CHECK(fg == FG && bg == BG);
	}
	CHECK(row_contains(&s, 4, "192.168.1.77"));
	CHECK(row_contains(&s, 5, "> Subnet mask") == false);
	CHECK(row_contains(&s, 6, "> Gateway"));
	CHECK(row_contains(&s, 6, "192.168.1.1"));
	CHECK_EQ(modempanel_input(&p, '\r', 0), MODEMPANEL_JOIN);
	CHECK_EQ(p.values.wifi_address[SETTINGS_ADDR_IP][3], 77);
	CHECK_EQ(p.values.wifi_address[SETTINGS_ADDR_MASK][2], 255);
	CHECK_EQ(p.values.wifi_address[SETTINGS_ADDR_DNS][0], 1);
	p.status = (modempanel_status_t){.state = "ready", .joined = true, .ssid = "My Net", .ip = "192.168.1.77",
		.fixed = true};
	modempanel_draw(&p, &s, 0, FG, BG, BORDER);
	CHECK(row_contains(&s, 12, "192.168.1.77 (static)"));
	// Opened again: the saved addresses shown; DHCP hides them and skips the rows.
	settings_t saved = p.values;
	modempanel_open(&p, &saved);
	CHECK(strcmp(p.address[SETTINGS_ADDR_MASK], "255.255.255.0") == 0);
	panel_key(&p, 'B');
	panel_key(&p, 'B');
	modempanel_input(&p, ' ', 0);
	CHECK(!settings_static_ip(&p.values));
	modempanel_draw(&p, &s, 0, FG, BG, BORDER);
	CHECK(row_contains(&s, 3, " DHCP   static "));
	CHECK(!row_contains(&s, 4, "192.168.1.77"));
	panel_key(&p, 'B');
	CHECK_EQ(p.rows.line, MODEMPANEL_RESET_LINE);
	panel_key(&p, 'A');
	CHECK_EQ(p.rows.line, MODEMPANEL_ADDRESSING);
	CHECK_EQ(modempanel_input(&p, '\r', 0), MODEMPANEL_JOIN);
	CHECK_EQ(p.values.wifi_address[SETTINGS_ADDR_IP][3], 77); // kept for next time
	// Static without a network's name: refused, Network selected.
	settings_defaults(&v);
	v.wifi_addressing = SETTINGS_ADDRESSING_STATIC;
	memcpy(v.wifi_address, saved.wifi_address, sizeof v.wifi_address);
	modempanel_open(&p, &v);
	CHECK_EQ(modempanel_input(&p, '\r', 0), MODEMPANEL_REDRAW);
	CHECK(p.rows.message && strstr(p.rows.message, "network's name"));
	CHECK_EQ(p.rows.line, MODEMPANEL_NETWORK);
}

int main(void) {
	RUN(test_space_and_arrows_change);
	RUN(test_down_selects_next_setting);
	RUN(test_save_keys);
	RUN(test_leaving_asks);
	RUN(test_dialing_asks);
	RUN(test_restart_said);
	RUN(test_lone_escape_cancels_after_timeout);
	RUN(test_escape_then_other_key_cancels);
	RUN(test_other_sequences_are_ignored);
	RUN(test_message_cleared_by_next_key);
	RUN(test_draw_marks_current_choice);
	RUN(test_box_and_selection);
	RUN(test_columns_fixed_by_adm3a);
	RUN(test_flow_control_row);
	RUN(test_port_row);
	RUN(test_modem_panel);
	RUN(test_modem_panel_static);
	RUN(test_speed_row);
	RUN(test_video_key);
	RUN(test_video_panel);
	RUN(test_colors_preview);
	RUN(test_reset_key);
	RUN(test_demo_key);
	RUN(test_reboot_key);
	RUN(test_firmware_key);
	RUN(test_usb_log_row);
	RUN(test_clock_key);
	RUN(test_clock_panel_follows);
	RUN(test_clock_panel_typing);
	RUN(test_clock_panel_format);
	RUN(test_clock_panel_sound);
	RUN(test_clock_panel_escape);
	RUN(test_printer_panel);
	RUN(test_telnet_panel);
	RUN(test_ssh_panel);
	RUN(test_mode_setting);
	RUN(test_status_line_setting);
	RUN(test_blank_after_setting);
	return tests_done();
}
