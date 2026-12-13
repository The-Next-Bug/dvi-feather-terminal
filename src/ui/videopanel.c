#include "videopanel.h"

#include <stddef.h>

#include "palette.h"

unsigned videopanel_field(unsigned line) {
	static const uint8_t fields[VIDEOPANEL_LINES] = {
		offsetof(settings_t, display), offsetof(settings_t, columns), offsetof(settings_t, colors),
		offsetof(settings_t, palette), offsetof(settings_t, blank_after),
	};
	return fields[line];
}

// The Display row can always be changed.
static void row_of(void *ctx, unsigned line, panel_row_t *row) {
	videopanel_t *p = ctx;
	const unsigned f = videopanel_field(line);
	panel_row_setting(row, &p->values, f);
	if (f == offsetof(settings_t, display) && p->values.display != p->saved_display) {
		row->hint = "saving it restarts the board";
	}
}

void videopanel_open(videopanel_t *p, const settings_t *values, uint8_t saved_display) {
	*p = (videopanel_t){.values = *values, .saved_display = saved_display};
	panel_rows_open(&p->rows, row_of, p, VIDEOPANEL_LINES, 0);
}

static videopanel_action_t action(const videopanel_t *p, panel_rows_event_t event) {
	switch (event) {
	case PANEL_ROWS_REDRAW:
	case PANEL_ROWS_CHANGED:
		return VIDEOPANEL_REDRAW;
	case PANEL_ROWS_ENTER:
		return VIDEOPANEL_APPLY;
	case PANEL_ROWS_ESCAPE:
		return VIDEOPANEL_CANCEL;
	default:
		return panel_rows_stale(&p->rows) ? VIDEOPANEL_REDRAW : VIDEOPANEL_NONE;
	}
}

videopanel_action_t videopanel_input(videopanel_t *p, uint8_t c, uint32_t now_ms) {
	return action(p, panel_rows_input(&p->rows, c, now_ms));
}

videopanel_action_t videopanel_tick(videopanel_t *p, uint32_t now_ms) {
	return panel_rows_tick(&p->rows, now_ms) == PANEL_ROWS_ESCAPE ? VIDEOPANEL_CANCEL : VIDEOPANEL_NONE;
}

bool videopanel_keep(const videopanel_t *p, settings_t *s) {
	bool changed = false;
	for (unsigned line = 0; line < VIDEOPANEL_LINES; ++line) {
		uint8_t *to = settings_field(s, videopanel_field(line));
		uint8_t value = settings_value(&p->values, videopanel_field(line));
		changed |= *to != value;
		*to = value;
	}
	return changed;
}

// The preview rows: samples of default text, bold and the status line,
// then each ANSI color as text on the default background and, under
// those, as a background. They are palette indices like everything else,
// so they show the palette on screen: the owner shows values' palette
// while the panel is open (only the status line's indices follow values
// here). Spaced out (once so that no 8-pixel group at 132 columns held two
// samples, for the PicoDVI encoder).
static void draw_colors_preview(screen_t *s, unsigned row, const settings_t *values) {
	settings_colors_t c = settings_colors(values);
	const uint8_t fg = PALETTE_TEXT, bg = PALETTE_BACKGROUND;
	unsigned col = PANEL_VALUE_COL;
	screen_puts(s, col, row, " Text ", fg, bg);
	screen_puts(s, col, row + 1, "      ", fg, bg);
	col += 6;
	for (const char *p = "Bold "; *p; ++p, ++col) {
		screen_put_attr(s, col, row, (uint8_t)*p, PALETTE_BOLD_TEXT, bg, SCREEN_ATTR_BOLD);
		screen_put(s, col, row + 1, ' ', fg, bg);
	}
	screen_puts(s, col, row, " Status ", c.status_fg, c.status_bg);
	screen_puts(s, col, row + 1, "        ", fg, bg);
	col += 8;
	for (unsigned i = 0; i < 16; ++i, col += 2) {
		// On the dark backgrounds the digit is bright, on the others black.
		uint8_t back_fg = i == PALETTE_BLACK || i == PALETTE_BLUE || i == PALETTE_DIM ? PALETTE_BOLD_TEXT
			: PALETTE_BLACK;
		uint8_t digit = (uint8_t)"0123456789ABCDEF"[i];
		screen_put(s, col, row, ' ', fg, bg);
		screen_put(s, col, row + 1, ' ', fg, bg);
		screen_put(s, col + 1, row, digit, (uint8_t)i, bg);
		screen_put(s, col + 1, row + 1, digit, back_fg, (uint8_t)i);
	}
	screen_put(s, col, row, ' ', fg, bg);
	screen_put(s, col, row + 1, ' ', fg, bg);
}

void videopanel_draw(const videopanel_t *p, screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border) {
	screen_frame(s, top, VIDEOPANEL_ROWS, "SET-UP  Video", fg, bg, border);
	unsigned row = top;
	for (unsigned line = 0; line < VIDEOPANEL_LINES; ++line) {
		panel_rows_draw(&p->rows, s, line, ++row, fg, bg);
		if (videopanel_field(line) == offsetof(settings_t, palette)) {
			draw_colors_preview(s, row + 1, &p->values);
			row += 2;
		}
	}
	panel_foot_draw(s, top, VIDEOPANEL_ROWS, p->rows.message, "Up/Down row   Left/Right/Space choice",
		"Return keep the choices (SET-UP's Return saves them)   Esc back", fg, bg);
}
