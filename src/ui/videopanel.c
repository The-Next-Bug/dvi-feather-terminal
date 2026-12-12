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

void videopanel_open(videopanel_t *p, const settings_t *values, uint8_t saved_display) {
	*p = (videopanel_t){.values = *values, .saved_display = saved_display};
}

// The next line in direction step (1 or -1) that can be changed (Display
// always can).
static void select_line(videopanel_t *p, int step) {
	do {
		p->line = (p->line + VIDEOPANEL_LINES + (unsigned)step) % VIDEOPANEL_LINES;
	} while (settings_field_fixed(&p->values, videopanel_field(p->line)));
}

videopanel_action_t videopanel_input(videopanel_t *p, uint8_t c, uint32_t now_ms) {
	switch (panel_keys_input(&p->keys, c, now_ms)) {
	case PANEL_KEY_ESCAPE:
		return VIDEOPANEL_CANCEL;
	case PANEL_KEY_UP:
		select_line(p, -1);
		return VIDEOPANEL_REDRAW;
	case PANEL_KEY_DOWN:
		select_line(p, 1);
		return VIDEOPANEL_REDRAW;
	case PANEL_KEY_RIGHT:
		panel_step_choice(&p->values, videopanel_field(p->line), 1);
		return VIDEOPANEL_REDRAW;
	case PANEL_KEY_LEFT:
		panel_step_choice(&p->values, videopanel_field(p->line), -1);
		return VIDEOPANEL_REDRAW;
	case PANEL_KEY_BYTE:
		break;
	default:
		return VIDEOPANEL_NONE;
	}
	if (panel_is_enter(c)) {
		return VIDEOPANEL_APPLY;
	}
	if (c == ' ') {
		panel_step_choice(&p->values, videopanel_field(p->line), 1);
		return VIDEOPANEL_REDRAW;
	}
	return VIDEOPANEL_NONE;
}

videopanel_action_t videopanel_tick(videopanel_t *p, uint32_t now_ms) {
	return panel_keys_tick(&p->keys, now_ms) ? VIDEOPANEL_CANCEL : VIDEOPANEL_NONE;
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
		unsigned f = videopanel_field(line);
		unsigned col = panel_draw_setting(s, ++row, &p->values, f, line == p->line, 0, fg, bg);
		if (f == offsetof(settings_t, display) && p->values.display != p->saved_display) {
			screen_puts(s, col + 1, row, "saving it restarts the board", fg, bg);
		}
		if (f == offsetof(settings_t, palette)) {
			draw_colors_preview(s, row + 1, &p->values);
			row += 2;
		}
	}
	screen_puts(s, PANEL_LEFT, top + VIDEOPANEL_ROWS - 3, " Up/Down row   Left/Right/Space choice", fg, bg);
	screen_puts(s, PANEL_LEFT, top + VIDEOPANEL_ROWS - 2, " Return keep the choices (SET-UP's Return saves them)   Esc back",
		fg, bg);
}
