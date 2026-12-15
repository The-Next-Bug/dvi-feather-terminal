#include "clockpanel.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "datetime.h"

// The settings field of line (2 ..), settings_fields' index.
static unsigned field_of(unsigned line) {
	static const uint8_t fields[CLOCKPANEL_LINES - 2] = {
		offsetof(settings_t, clock), offsetof(settings_t, clock_seconds), offsetof(settings_t, clock_date),
		offsetof(settings_t, bell), offsetof(settings_t, sound_level), offsetof(settings_t, sound_stereo),
		offsetof(settings_t, sound_dac),
	};
	return fields[line - 2];
}

// Why a sound line cannot be changed (no DAC), else NULL.
static const char *fixed_why(const clockpanel_t *p, unsigned line) {
	if (line < CLOCKPANEL_BELL) {
		return NULL;
	}
	if (!p->has_dac) {
		return "no DAC on this board";
	}
	if (field_of(line) != offsetof(settings_t, sound_dac) && !p->values.sound_dac) {
		return "the DAC is not fitted";
	}
	return NULL;
}

static void row_of(void *ctx, unsigned line, panel_row_t *row) {
	clockpanel_t *p = ctx;
	if (line <= CLOCKPANEL_TIME) {
		*row = (panel_row_t){.kind = PANEL_ROW_OWN, .name = line == CLOCKPANEL_DATE ? "Date" : "Time"};
		return;
	}
	const unsigned f = field_of(line);
	panel_row_setting(row, &p->values, f);
	row->all = true;
	row->fixed = fixed_why(p, line);
	if (row->fixed) { // off, or the DAC not fitted
		row->note = settings_fields[f].labels[f == offsetof(settings_t, sound_dac) ? 1 : 0];
	}
}

static char *text_of(clockpanel_t *p) {
	return p->rows.line == CLOCKPANEL_DATE ? p->date : p->time;
}

static void show_time(clockpanel_t *p, uint32_t secs) {
	datetime_t t;
	datetime_from_secs(secs, &t);
	snprintf(p->date, sizeof p->date, "%04u-%02u-%02u", t.year % 10000u, t.month % 100u, t.mday % 100u);
	snprintf(p->time, sizeof p->time, "%02u:%02u:%02u", t.hour % 100u, t.min % 100u, t.sec % 100u);
	p->shown_secs = secs;
}

void clockpanel_open(clockpanel_t *p, const settings_t *values, uint32_t now_secs, bool has_rtc, bool has_dac) {
	memset(p, 0, sizeof *p);
	p->values = *values;
	p->has_rtc = has_rtc;
	p->has_dac = has_dac;
	show_time(p, now_secs);
	panel_rows_open(&p->rows, row_of, p, CLOCKPANEL_LINES, CLOCKPANEL_DATE);
}

// The cursor to the next (dir 1) or previous digit of the Date or Time
// text, staying put at the ends.
static void move_cursor(clockpanel_t *p, int dir) {
	const char *text = text_of(p);
	int at = (int)p->cursor;
	do {
		at += dir;
	} while (at >= 0 && text[at] && (text[at] < '0' || text[at] > '9'));
	if (at >= 0 && text[at]) {
		p->cursor = (unsigned)at;
	}
}

// The n digits at text (always digits: only digits are typed over them).
// No sscanf: newlib's costs ~20 KB of SRAM.
static unsigned digits(const char *text, unsigned n) {
	unsigned v = 0;
	for (unsigned i = 0; i < n; ++i) {
		v = v * 10 + (unsigned)(text[i] - '0');
	}
	return v;
}

// The date and time typed in, as seconds; false if they are no time.
static bool typed_time(const clockpanel_t *p, uint32_t *secs) {
	datetime_t t = {(uint16_t)digits(p->date, 4), (uint8_t)digits(p->date + 5, 2), (uint8_t)digits(p->date + 8, 2),
		(uint8_t)digits(p->time, 2), (uint8_t)digits(p->time + 3, 2), (uint8_t)digits(p->time + 6, 2), 0};
	return datetime_to_secs(&t, secs);
}

// A key on Date or Time. False: none of theirs.
static bool entry_key(clockpanel_t *p, panel_key_t key, uint8_t c) {
	if (key == PANEL_KEY_RIGHT || key == PANEL_KEY_LEFT) {
		move_cursor(p, key == PANEL_KEY_RIGHT ? 1 : -1);
	} else if (key == PANEL_KEY_BYTE && c >= '0' && c <= '9') {
		text_of(p)[p->cursor] = (char)c;
		p->edited = true;
		move_cursor(p, 1);
	} else if (key == PANEL_KEY_BYTE && panel_is_backspace(c)) {
		move_cursor(p, -1);
	} else {
		return false;
	}
	return true;
}

clockpanel_action_t clockpanel_input(clockpanel_t *p, uint8_t c, uint32_t now_ms) {
	const unsigned line = p->rows.line;
	const panel_rows_event_t event = panel_rows_input(&p->rows, c, now_ms);
	uint32_t secs;
	if (p->rows.line != line) {
		p->cursor = 0;
	}
	switch (event) {
	case PANEL_ROWS_ESCAPE:
		return CLOCKPANEL_CANCEL;
	case PANEL_ROWS_ENTER:
		if (p->edited && !typed_time(p, &secs)) {
			p->rows.message = "That is not a date and time from 1978 to 2114";
			return CLOCKPANEL_REDRAW;
		}
		return CLOCKPANEL_APPLY;
	case PANEL_ROWS_KEY:
		if (line <= CLOCKPANEL_TIME && entry_key(p, p->rows.key, p->rows.byte)) {
			return CLOCKPANEL_REDRAW;
		}
		break;
	default:
		break;
	}
	return panel_rows_redraw(&p->rows, event) ? CLOCKPANEL_REDRAW : CLOCKPANEL_NONE;
}

clockpanel_action_t clockpanel_tick(clockpanel_t *p, uint32_t now_ms, uint32_t now_secs) {
	if (panel_rows_tick(&p->rows, now_ms) == PANEL_ROWS_ESCAPE) {
		return CLOCKPANEL_CANCEL;
	}
	if (!p->edited && now_secs != p->shown_secs) {
		show_time(p, now_secs);
		return CLOCKPANEL_REDRAW;
	}
	return CLOCKPANEL_NONE;
}

bool clockpanel_time(const clockpanel_t *p, uint32_t *secs) {
	return p->edited && typed_time(p, secs);
}

// Date or Time: the text, the cursor's digit reversed on the selected line.
static void draw_entry(const clockpanel_t *p, screen_t *s, unsigned row, unsigned line, uint8_t fg, uint8_t bg) {
	const char *text = line == CLOCKPANEL_DATE ? p->date : p->time;
	for (unsigned c = 0; text[c]; ++c) {
		const bool cursor = line == p->rows.line && c == p->cursor;
		screen_put(s, PANEL_VALUE_COL + 1 + c, row, (uint8_t)text[c], cursor ? bg : fg, cursor ? fg : bg);
	}
}

void clockpanel_draw(const clockpanel_t *p, screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border) {
	screen_frame(s, top, CLOCKPANEL_ROWS,
		p->has_rtc ? "SET-UP  Clock and sound" : "SET-UP  Clock (no RTC: until power-off) and sound", fg, bg, border);
	for (unsigned line = 0; line < CLOCKPANEL_LINES; ++line) {
		// The clock's settings after a gap, the sound's after another, with
		// what the status line shows between them.
		const unsigned row = top + 1 + line + (line > CLOCKPANEL_TIME ? 1 : 0) + (line >= CLOCKPANEL_BELL ? 2 : 0);
		panel_rows_draw(&p->rows, s, line, row, fg, bg);
		if (line <= CLOCKPANEL_TIME) {
			draw_entry(p, s, row, line, fg, bg);
		}
	}
	screen_puts(s, PANEL_VALUE_COL + 11, top + 2, p->edited ? "  (Return sets the clock at once)" : "", fg, bg);
	// What the status line will show, at the time above.
	char text[SCREEN_MAX_COLS + 1], clock[DATETIME_CLOCK_MAX + 1] = "no clock";
	if (p->values.clock != SETTINGS_CLOCK_OFF) {
		uint32_t secs = p->shown_secs;
		if (p->edited) {
			clockpanel_time(p, &secs); // as typed, if it is a time
		}
		datetime_clock_t format = {p->values.clock == SETTINGS_CLOCK_12H, p->values.clock_seconds != 0,
			p->values.clock_date};
		datetime_clock_text(clock, secs, true, &format);
	}
	panel_draw_name(s, top + 2 + CLOCKPANEL_BELL, "Status line shows", false, fg, bg);
	snprintf(text, sizeof text, " %s", clock);
	screen_puts(s, PANEL_VALUE_COL, top + 2 + CLOCKPANEL_BELL, text, fg, bg);
	panel_foot_draw(s, top, CLOCKPANEL_ROWS, p->rows.message,
		"Up/Down row   digits, Left/Right date and time   Left/Right/Space choice",
		"Return set the clock (if typed) and keep the choices   Esc back", fg, bg);
}
