// The status line (statusline.h).

#include "statusline.h"

#include <stdio.h>
#include <string.h>

#include "drives.h"
#include "palette.h"

#define USB_LIGHT (1u << DRIVES) // after the drives' bits

static const statusline_config_t *cfg;

static struct {
	uint32_t refresh_at, poll_at; // ms
	bool redraw;                  // now, and every cell
	uint32_t until[DRIVES + 1];   // ms: lit until then; the last is USB's
	uint32_t on;                  // which of them are lit
	uint32_t own;                 // the program's lights
	statusline_usb_t usb;
	char clock[DATETIME_CLOCK_MAX + 1];
} state;

// The line being made.
static struct {
	char text[SCREEN_MAX_COLS];
	uint8_t lit[(SCREEN_MAX_COLS + 7) / 8];
	unsigned n, end; // so far; where it must stop
	bool first;      // nothing of this field yet
} line;

void statusline_init(const statusline_config_t *config) {
	cfg = config;
	memset(&state, 0, sizeof state);
	state.redraw = true;
}

void statusline_redraw(void) {
	state.redraw = true;
}

static void add(const char *text, bool lit) {
	for (; *text && line.n < line.end; ++text, ++line.n) {
		line.text[line.n] = *text;
		if (lit) {
			line.lit[line.n / 8] |= (uint8_t)(1u << line.n % 8);
		}
	}
}

void statusline_put(const char *text, bool lit) {
	if (!*text) {
		return;
	}
	if (line.first) {
		line.first = false;
		add(line.n > 1 ? cfg->between : "", false);
	}
	add(text, lit);
}

void statusline_drives(void) {
	const drives_slot_t *slot;
	for (unsigned d = 0; (slot = drives_slot(d)) != NULL; ++d) {
		if (d) {
			statusline_put(" ", false);
		}
		const bool disk = drives_name(d) != NULL;
		statusline_put(disk ? slot->label : "-", disk && state.on & 1u << d);
	}
}

void statusline_usb(void) {
	const statusline_usb_t *u = &state.usb;
	if (!u->mounted && !u->waiting && !u->unusable) {
		return;
	}
	statusline_put(u->mounted ? "USB" : "usb", (state.on & USB_LIGHT) != 0);
	if (u->waiting) {
		char more[12];
		snprintf(more, sizeof more, "+%u", u->waiting);
		statusline_put(more, false);
	}
	statusline_put(u->unusable ? "?" : "", false);
}

// What was accessed since the last call lights for a while. Whether a light
// or the clock changed.
static bool look(uint32_t now) {
	uint32_t accessed = drives_activity(), on = 0;
	if (cfg->usb) {
		cfg->usb(&state.usb);
		accessed |= state.usb.activity ? USB_LIGHT : 0;
	}
	for (unsigned i = 0; i <= DRIVES; ++i) {
		if (accessed & 1u << i) {
			state.until[i] = now + STATUSLINE_LIGHT_MS;
			on |= 1u << i;
		} else if (state.on & 1u << i && (int32_t)(state.until[i] - now) > 0) {
			on |= 1u << i;
		}
	}
	const uint32_t own = cfg->lights ? cfg->lights(now) : 0;
	char clock[DATETIME_CLOCK_MAX + 1] = "";
	if (cfg->clock) {
		cfg->clock(clock);
	}
	const bool changed = on != state.on || own != state.own || strcmp(clock, state.clock) != 0;
	state.on = on;
	state.own = own;
	memcpy(state.clock, clock, sizeof clock);
	return changed;
}

// The cells that are not so already, all of them with every.
static void show(bool every) {
	screen_t *s = cfg->screen;
	uint8_t fg = PALETTE_BACKGROUND, bg = PALETTE_TEXT;
	if (cfg->colors) {
		cfg->colors(&fg, &bg);
	}
	const screen_line_t *was = &s->lines[s->row_map[cfg->row]];
	for (unsigned col = 0; col < s->cols; ++col) {
		const uint8_t glyph = (uint8_t)line.text[col];
		const bool lit = line.lit[col / 8] >> col % 8 & 1;
		const uint8_t f = lit ? bg : fg, b = lit ? fg : bg;
		if (every || was->glyph[col] != glyph || was->fg[col] != f || was->bg[col] != b || was->attr[col]) {
			screen_put(s, col, cfg->row, glyph, f, b);
		}
	}
}

static void draw(statusline_field_t *const *fields, bool every) {
	memset(line.text, ' ', sizeof line.text);
	memset(line.lit, 0, sizeof line.lit);
	const unsigned cols = cfg->screen->cols, clock = *fields ? (unsigned)strlen(state.clock) : 0;
	line.n = 1; // a space first
	line.end = clock ? cols - clock - 2 : cols; // and one before and after the clock
	for (; *fields; ++fields) {
		line.first = true;
		(*fields)();
	}
	if (clock) {
		line.n = cols - clock - 1;
		line.end = cols;
		add(state.clock, false);
	}
	show(every);
}

void statusline_poll(uint32_t now) {
	if ((int32_t)(now - state.poll_at) < 0) {
		return;
	}
	state.poll_at = now + STATUSLINE_POLL_MS;
	bool changed = look(now) || state.redraw;
	if ((int32_t)(now - state.refresh_at) >= 0) {
		state.refresh_at = now + cfg->refresh_ms;
		changed = true;
		if (cfg->measure) {
			cfg->measure(now);
		}
	}
	if (!changed) {
		return;
	}
	statusline_field_t *const *fields = cfg->fields();
	if (fields) {
		draw(fields, state.redraw);
		state.redraw = false;
	}
}
