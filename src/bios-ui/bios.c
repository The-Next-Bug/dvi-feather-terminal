// bios-ui's frame (bios.h, bd o62.1).
#include "bios.h"

#include <stdio.h>
#include <string.h>

#include "dvt_macros.h"
#include "font.h" // GLYPH_DEC_GRAPHICS

static const char *const tab_names[BIOS_TABS] = {
	"Main", "Display", "Clock & Sound", "Line", "Storage", "Machine", "Diagnostics", "Exit",
};

// ---- the Exit tab: the frame's own rows

enum { EXIT_SAVE, EXIT_DISCARD, EXIT_DEFAULTS, EXIT_RESTART, EXIT_CLEAR };

static const bios_field_t exit_fields[] = {
	{.kind = BIOS_FIELD_ACTION, .name = "Save changes and exit", .id = EXIT_SAVE,
		.help = "Keep every change and leave set-up. F10 does the same from any tab."},
	{.kind = BIOS_FIELD_ACTION, .name = "Discard changes and exit", .id = EXIT_DISCARD,
		.help = "Leave set-up with everything as it was when it opened."},
	{.kind = BIOS_FIELD_ACTION, .name = "Load defaults", .id = EXIT_DEFAULTS,
		.help = "Every setting at its default, as F9 does. Nothing is kept until you save."},
	{.kind = BIOS_FIELD_ACTION, .name = "Restart the board", .id = EXIT_RESTART,
		.help = "Restart now, without saving."},
	{.kind = BIOS_FIELD_ACTION, .name = "Clear all saved settings", .id = EXIT_CLEAR,
		.help = "Erase the settings every firmware saved, then restart with the defaults. "
			"Files on the card stay. Asked twice."},
};

static bool exit_shown(const bios_t *b, const bios_widget_t *w, const bios_field_t *f) {
	(void)w;
	return f->id != EXIT_CLEAR || b->config->clear_all;
}

static const bios_widget_t exit_widget = {
	.title = "Leaving set-up",
	.tab = BIOS_TAB_EXIT,
	.pane = {.fields = exit_fields, .n = COUNT(exit_fields)},
	.shown = exit_shown,
};

// ---- the widgets and what is on a view

static void draw_all(bios_t *b);
static bios_event_t key_event(bios_t *b, bios_key_t key, uint8_t c);
static unsigned split_col(const screen_t *s);

// A dialog's box (bios_dialog_open): from this column to as many from the
// right edge, less one, as F1's box; its top and bottom lines, a gap above
// the rows, and below them a gap, the message and the foot.
#define DIALOG_SIDE 4
#define DIALOG_EXTRA 6
#define DIALOG_ROWS (BIOS_ROWS - DIALOG_EXTRA) // rows shown at most

static const bios_widget_t *widget(const bios_t *b, unsigned i) {
	return i < b->config->n ? b->config->widgets[i] : &exit_widget;
}

static bool present(const bios_t *b, unsigned i) {
	const bios_widget_t *w = widget(b, i);
	return !w->present || w->present(b);
}

static bool field_shown(const bios_t *b, const bios_widget_t *w, const bios_field_t *f) {
	return !w->shown || w->shown(b, w, f);
}

static const bios_pane_t *level_pane(const bios_t *b) {
	return b->level[b->depth].pane;
}

static bool value_text(const bios_t *b, const bios_line_t *l, const bios_field_t *f, bool selected, char *text,
	size_t n);

// Where a line of text wrapped at spaces into width columns ends: *n its
// length; returns the next line's start.
static const char *wrap_line(const char *text, unsigned width, size_t *n) {
	*n = strlen(text);
	if (*n > width) {
		*n = width;
		while (*n && text[*n] != ' ') {
			--*n;
		}
		if (!*n) {
			*n = width;
		}
	}
	text += *n;
	while (*text == ' ') {
		++text;
	}
	return text;
}

// A named info row's text where it does not fit beside the name (a
// firmware's version, a board's name: bd o62.14) goes under it, this many
// columns further in than the name, wrapped.
#define UNDER_INDENT 2

// The columns beside a row's name for its value.
static unsigned value_width(const bios_t *b) {
	const unsigned width = bios_pane_width(b);
	return width + 1 > BIOS_VALUE_COL ? width + 1 - BIOS_VALUE_COL : 0;
}

// Whether a named info row with this text has it under its name.
static bool text_under(const bios_t *b, const bios_field_t *f, const char *text) {
	return f->kind == BIOS_FIELD_INFO && !(f->flags & BIOS_WIDE) && strlen(text) > value_width(b);
}

// A text row with its box under its name, on a line of its own.
static bool box_under(const bios_field_t *f) {
	return f->kind == BIOS_FIELD_TEXT && (f->flags & BIOS_WIDE);
}

// The lines text takes wrapped into width columns (at least one).
static unsigned wrapped_lines(const char *text, unsigned width) {
	unsigned lines = 0;
	for (const char *t = text; *t || !lines; ++lines) {
		size_t n;
		t = wrap_line(t, width, &n);
	}
	return lines;
}

// The lines an info row takes in the pane: a BIOS_WIDE row's text wrapped
// across it; a named one's 1, or with its text under it, 1 and the text's.
static unsigned info_lines(const bios_t *b, const bios_line_t *l, const bios_field_t *f) {
	char text[SCREEN_MAX_COLS + 1];
	value_text(b, l, f, false, text, sizeof text);
	const unsigned width = bios_pane_width(b);
	if (f->flags & BIOS_WIDE) {
		return wrapped_lines(text, width);
	}
	return text_under(b, f, text) ? 1 + wrapped_lines(text, width - UNDER_INDENT) : 1;
}

static void add_pane(const bios_t *b, unsigned wi, const bios_pane_t *pane, bios_line_t *lines, unsigned *n) {
	const bios_widget_t *w = widget(b, wi);
	if (*n < BIOS_LINES_MAX && !b->dialog) { // a dialog's title is its box's
		lines[(*n)++] = (bios_line_t){.kind = BIOS_LINE_TITLE, .widget = (uint8_t)wi};
	}
	for (unsigned i = 0; i < pane->n && *n < BIOS_LINES_MAX; ++i) {
		const bios_field_t *f = &pane->fields[i];
		if (!field_shown(b, w, f)) {
			continue;
		}
		bios_line_t l = {.kind = BIOS_LINE_FIELD, .widget = (uint8_t)wi, .field = (uint8_t)i};
		const unsigned parts = f->kind == BIOS_FIELD_INFO ? info_lines(b, &l, f) : box_under(f) ? 2 : 1;
		for (unsigned p = 0; p < parts && *n < BIOS_LINES_MAX; ++p) {
			l.part = (uint8_t)p;
			lines[(*n)++] = l;
		}
	}
}

// The lines of the view open now: the tab's widgets, each under its title
// and apart by a gap, or a sub-pane.
static unsigned view(const bios_t *b, bios_line_t lines[BIOS_LINES_MAX]) {
	unsigned n = 0;
	const bios_pane_t *pane = level_pane(b);
	if (pane) {
		add_pane(b, b->level[b->depth].widget, pane, lines, &n);
		return n;
	}
	// The Exit tab has the frame's own rows first, the widgets put there
	// (the firmware update) after them. A dialog has its widgets' rows only,
	// one after the other.
	const bool exit_tab = b->tab == BIOS_TAB_EXIT;
	for (unsigned k = 0; k <= b->config->n; ++k) {
		const unsigned i = !exit_tab ? k : k ? k - 1 : b->config->n;
		const bios_widget_t *w = widget(b, i);
		if (w->tab != b->tab || !present(b, i) || (b->dialog && i == b->config->n)) {
			continue;
		}
		if (n && n < BIOS_LINES_MAX && !b->dialog) {
			lines[n++] = (bios_line_t){.kind = BIOS_LINE_GAP};
		}
		add_pane(b, i, &w->pane, lines, &n);
	}
	return n;
}

static const bios_pane_t *line_pane(const bios_t *b, const bios_line_t *l) {
	const bios_pane_t *pane = level_pane(b);
	return pane ? pane : &widget(b, l->widget)->pane;
}

static const bios_field_t *line_field(const bios_t *b, const bios_line_t *l) {
	return l->kind == BIOS_LINE_FIELD ? &line_pane(b, l)->fields[l->field] : NULL;
}

uint8_t *bios_value(const bios_widget_t *w, const bios_field_t *f) {
	return (uint8_t *)w->work + f->offset;
}

static const char *fixed(const bios_t *b, const bios_widget_t *w, const bios_field_t *f, char *in_use, size_t n) {
	if (n) {
		in_use[0] = '\0';
	}
	return w->fixed ? w->fixed(b, w, f, in_use, n) : NULL;
}

static bool selectable(const bios_t *b, const bios_line_t *l) {
	const bios_field_t *f = line_field(b, l);
	char in_use[2];
	return f && !l->part && f->kind != BIOS_FIELD_INFO && !fixed(b, widget(b, l->widget), f, in_use, sizeof in_use);
}

// Whether lines[i] is of the row selected: its line, or one under it.
static bool in_selection(const bios_t *b, const bios_line_t *lines, unsigned i) {
	const unsigned line = b->level[b->depth].line;
	return i >= line && i - line == lines[i].part && lines[i].widget == lines[line].widget &&
		lines[i].field == lines[line].field && selectable(b, &lines[line]);
}

// The selectable line from line on, step 1 or -1, round; line itself when
// none is.
static unsigned next_selectable(const bios_t *b, const bios_line_t *lines, unsigned n, unsigned line, int step) {
	for (unsigned k = 0; k < n; ++k) {
		unsigned i = (line + n + (unsigned)(step * (int)k)) % n;
		if (selectable(b, &lines[i])) {
			return i;
		}
	}
	return line;
}

static bool any_selectable(const bios_t *b, const bios_line_t *lines, unsigned n) {
	for (unsigned i = 0; i < n; ++i) {
		if (selectable(b, &lines[i])) {
			return true;
		}
	}
	return false;
}

// The rows a view of n lines has on the screen: the pane's, or a dialog's
// box as high as its rows (at most DIALOG_ROWS).
static unsigned rows_shown(const bios_t *b, unsigned n) {
	return !b->dialog ? BIOS_PANE_ROWS : n < DIALOG_ROWS ? n : DIALOG_ROWS;
}

// A dialog's box's top row, for a view of n lines: centered on the rows
// above the status line.
static unsigned dialog_top(unsigned n) {
	const unsigned height = (n < DIALOG_ROWS ? n : DIALOG_ROWS) + DIALOG_EXTRA;
	return (BIOS_ROWS - height) / 2;
}

// A view of read-only rows (the hardware list) longer than the pane: the
// keys that would move the selection move the view. False: not one of them.
static bool scroll(bios_t *b, unsigned n, bios_key_t key) {
	uint8_t *top = &b->level[b->depth].top;
	const unsigned rows = rows_shown(b, n);
	const unsigned last = n > rows ? n - rows : 0;
	unsigned t = *top;
	switch (key) {
	case BIOS_KEY_UP:
		t = t ? t - 1 : 0;
		break;
	case BIOS_KEY_DOWN:
		t = t < last ? t + 1 : last;
		break;
	case BIOS_KEY_PAGE_UP:
		t = t > rows ? t - rows : 0;
		break;
	case BIOS_KEY_PAGE_DOWN:
		t = t + rows < last ? t + rows : last;
		break;
	case BIOS_KEY_HOME:
		t = 0;
		break;
	case BIOS_KEY_END:
		t = last;
		break;
	default:
		return false;
	}
	*top = (uint8_t)t;
	return true;
}

// The selection kept on a line that can be selected, as rows come and go.
// The selected line's row kept, to be found again (settle).
static void remember(bios_t *b, const bios_line_t *lines, unsigned n) {
	const unsigned line = b->level[b->depth].line;
	b->level[b->depth].sel = line < n ? line_field(b, &lines[line]) : NULL;
	b->level[b->depth].sel_widget = line < n ? lines[line].widget : 0;
}

// The selection after rows came or went: the row it was on, where it still
// is (rows above it may have come or gone), else the line it was on, or the
// next one that can be selected.
static void settle(bios_t *b) {
	bios_line_t lines[BIOS_LINES_MAX];
	unsigned n = view(b, lines);
	uint8_t *line = &b->level[b->depth].line;
	if (!n) {
		*line = 0;
		return;
	}
	const bios_field_t *sel = b->level[b->depth].sel;
	for (unsigned i = 0; sel && i < n; ++i) {
		if (lines[i].widget == b->level[b->depth].sel_widget && !lines[i].part && line_field(b, &lines[i]) == sel) {
			*line = (uint8_t)i;
			break;
		}
	}
	if (*line >= n) {
		*line = (uint8_t)(n - 1);
	}
	if (!selectable(b, &lines[*line])) {
		*line = (uint8_t)next_selectable(b, lines, n, *line, 1);
	}
	remember(b, lines, n);
}

static void level_open(bios_t *b) {
	b->level[b->depth].line = 0;
	b->level[b->depth].top = 0;
	b->level[b->depth].sel = NULL;
	settle(b);
}

bool bios_tab_shown(const bios_t *b, bios_tab_t tab) {
	if (tab == BIOS_TAB_EXIT) {
		return true;
	}
	for (unsigned i = 0; i < b->config->n; ++i) {
		if (widget(b, i)->tab == tab && present(b, i)) {
			return true;
		}
	}
	return false;
}

bios_tab_t bios_tab(const bios_t *b) {
	return (bios_tab_t)b->tab;
}

const char *bios_choice_label(const bios_choice_t *c, uint8_t value) {
	for (unsigned i = 0; c && i < c->n; ++i) {
		if (c->values[i] == value) {
			return c->labels[i];
		}
	}
	return "";
}

const bios_board_t *bios_board(const bios_t *b) {
	return b->host.board;
}

const bios_config_t *bios_config(const bios_t *b) {
	return b->config;
}

void bios_hold(bios_t *b, const bios_widget_t *w) {
	b->holder = w;
}

void bios_release(bios_t *b) {
	b->holder = NULL;
}

void bios_after(bios_t *b, uint8_t what) {
	b->after |= what;
}

void bios_page(bios_t *b) {
	b->page = true;
}

// The columns of a view's lines: from the box's left line to the help's
// (the frame), or a dialog's sides.
static unsigned pane_left(const bios_t *b) {
	return b->dialog ? DIALOG_SIDE : 0;
}

static unsigned pane_right(const bios_t *b) {
	return b->dialog ? b->host.screen->cols - 1u - DIALOG_SIDE : split_col(b->host.screen);
}

unsigned bios_pane_width(const bios_t *b) {
	return pane_right(b) - pane_left(b) - 2;
}

// The screen row of a view's first line shown.
static unsigned first_row(const bios_t *b) {
	if (!b->dialog) {
		return BIOS_PANE_TOP;
	}
	bios_line_t lines[BIOS_LINES_MAX];
	return dialog_top(view(b, lines)) + 2;
}

unsigned bios_selected_row(const bios_t *b) {
	return first_row(b) + (unsigned)(b->level[b->depth].line - b->level[b->depth].top);
}

void bios_close(bios_t *b) {
	b->closing = b->dialog;
}

void bios_bar_colors(bios_t *b, uint8_t fg, uint8_t bg) {
	b->host.bar_fg = fg;
	b->host.bar_bg = bg;
}

void bios_message(bios_t *b, const char *text) {
	b->message = text;
}

void bios_ask(bios_t *b, const bios_widget_t *w, const char *question, uint8_t id) {
	b->asking = BIOS_ASK_WIDGET;
	b->ask_widget = w;
	b->ask_text = question;
	b->ask_id = id;
}

// The sub-panes from the top down to depth to are left: their widgets are
// told.
static void levels_leave(bios_t *b, unsigned to) {
	while (b->depth > to) {
		const bios_widget_t *w = widget(b, b->level[b->depth].widget);
		const bios_pane_t *pane = b->level[b->depth].pane;
		--b->depth;
		if (w->pane_open) {
			w->pane_open(b, w, pane, false);
		}
	}
}

// ---- the working structs

static bool restarting_changed(const bios_widget_t *w, const bios_pane_t *pane, unsigned depth) {
	for (unsigned i = 0; i < pane->n; ++i) {
		const bios_field_t *f = &pane->fields[i];
		if (f->kind == BIOS_FIELD_PANE && f->pane && depth < BIOS_DEPTH &&
			restarting_changed(w, f->pane, depth + 1)) {
			return true;
		}
		if (f->flags & BIOS_RESTARTS) {
			size_t size = f->kind == BIOS_FIELD_CHOICE ? 1 : f->kind == BIOS_FIELD_ADDRESS ? 4 : f->max + 1u;
			if (memcmp((const uint8_t *)w->work + f->offset, (const uint8_t *)w->opened + f->offset, size) != 0) {
				return true;
			}
		}
	}
	return false;
}

bool bios_changed(const bios_t *b) {
	if (b->dialog) {
		return false; // nothing in it is kept
	}
	for (unsigned i = 0; i < b->config->n; ++i) {
		const bios_widget_t *w = widget(b, i);
		if (!present(b, i)) {
			continue;
		}
		if ((w->size && memcmp(w->work, w->opened, w->size) != 0) || (w->changed && w->changed(b, w))) {
			return true;
		}
	}
	return false;
}

static void apply(bios_t *b, const bios_widget_t *w) {
	if (w->apply) {
		w->apply(b, w);
	}
}

static void put_back(bios_t *b) {
	for (unsigned i = 0; i < b->config->n; ++i) {
		const bios_widget_t *w = widget(b, i);
		if (!present(b, i)) {
			continue;
		}
		if (w->size) {
			memcpy(w->work, w->opened, w->size);
		}
		if (w->put_back) {
			w->put_back(b, w);
		}
		apply(b, w);
	}
}

static void defaults(bios_t *b) {
	for (unsigned i = 0; i < b->config->n; ++i) {
		const bios_widget_t *w = widget(b, i);
		if (present(b, i) && w->defaults) {
			w->defaults(w->work);
			apply(b, w);
		}
	}
	settle(b);
	b->message = "Defaults loaded: F10 saves them.";
}

// Save and leave; a restart if a row that needs one changed.
static bios_event_t save(bios_t *b) {
	b->asking = BIOS_ASK_NONE;
	for (unsigned i = 0; i < b->config->n; ++i) {
		const bios_widget_t *w = widget(b, i);
		if (present(b, i) && w->before_save && !w->before_save(b, w)) {
			return BIOS_EVENT_NONE;
		}
	}
	if (b->config->save && !b->config->save(b)) {
		b->message = "Saving failed: nothing was kept. Esc leaves without saving.";
		return BIOS_EVENT_NONE;
	}
	bool restart = false;
	for (unsigned i = 0; i < b->config->n; ++i) {
		const bios_widget_t *w = widget(b, i);
		if (present(b, i) && w->size) {
			restart |= restarting_changed(w, &w->pane, 0);
			memcpy(w->opened, w->work, w->size);
		}
	}
	return restart ? BIOS_EVENT_RESTART : BIOS_EVENT_CLOSE;
}

static bios_event_t leave(bios_t *b) {
	if (bios_changed(b)) {
		b->asking = BIOS_ASK_SAVE;
		return BIOS_EVENT_NONE;
	}
	return BIOS_EVENT_CLOSE;
}

// ---- opening

void bios_open(bios_t *b, const bios_config_t *config, const bios_host_t *host) {
	const bios_host_t h = *host; // may be b's own
	memset(b, 0, sizeof *b);
	b->config = config;
	b->host = h;
	for (unsigned i = 0; i < config->n; ++i) {
		const bios_widget_t *w = widget(b, i);
		if (w->size) {
			memcpy(w->opened, w->work, w->size);
		}
		if (w->open && present(b, i)) {
			w->open(b, w);
		}
	}
	b->tab = BIOS_TAB_MAIN;
	while (!bios_tab_shown(b, (bios_tab_t)b->tab)) {
		++b->tab;
	}
	level_open(b);
	draw_all(b);
}

void bios_dialog_open(bios_t *b, const bios_config_t *config, const bios_host_t *host) {
	const bios_host_t h = *host; // may be b's own
	memset(b, 0, sizeof *b);
	b->config = config;
	b->host = h;
	b->dialog = true;
	b->tab = config->n ? (uint8_t)config->widgets[0]->tab : BIOS_TAB_MAIN;
	for (unsigned i = 0; i < config->n; ++i) {
		const bios_widget_t *w = widget(b, i);
		if (w->open && present(b, i)) {
			w->open(b, w);
		}
	}
	level_open(b);
	draw_all(b);
}

// ---- the keys

static void tab_step(bios_t *b, int step) {
	unsigned t = b->tab;
	do {
		t = (t + BIOS_TABS + (unsigned)step) % BIOS_TABS;
	} while (!bios_tab_shown(b, (bios_tab_t)t));
	b->tab = (uint8_t)t;
	levels_leave(b, 0);
	level_open(b);
}

// The next choice offered, round; the value stays if none other is.
static void choice_step(const bios_t *b, const bios_widget_t *w, const bios_field_t *f, int step) {
	const bios_choice_t *c = f->choice;
	uint8_t *value = bios_value(w, f);
	unsigned i = 0;
	while (i < c->n && c->values[i] != *value) {
		++i;
	}
	if (i == c->n) { // not one of them: from the first
		i = step > 0 ? c->n - 1u : 0;
	}
	for (unsigned k = 1; k <= c->n; ++k) {
		const uint8_t v = c->values[(i + c->n + (unsigned)(step * (int)k)) % c->n];
		if (!w->offered || w->offered(b, w, f, v)) {
			*value = v;
			return;
		}
	}
}

static bool is_printable(uint8_t c) {
	return c >= 0x20 && c < 0x7f;
}

static void address_text(const uint8_t a[4], char *text, size_t n) {
	snprintf(text, n, "%u.%u.%u.%u", a[0], a[1], a[2], a[3]);
}

// a.b.c.d, each 0-255, into a.
static bool address_parse(const char *text, uint8_t a[4]) {
	unsigned part = 0, value = 0, digits = 0;
	uint8_t out[4];
	for (const char *p = text;; ++p) {
		if (*p >= '0' && *p <= '9') {
			value = value * 10 + (unsigned)(*p - '0');
			if (++digits > 3 || value > 255) {
				return false;
			}
		} else if ((*p == '.' || !*p) && digits && part < 4) {
			out[part++] = (uint8_t)value;
			value = digits = 0;
			if (!*p) {
				break;
			}
		} else {
			return false;
		}
	}
	if (part != 4) {
		return false;
	}
	memcpy(a, out, 4);
	return true;
}

static void changed_row(bios_t *b, const bios_widget_t *w, const bios_field_t *f) {
	if (f->flags & BIOS_LIVE) {
		apply(b, w);
	}
	settle(b); // other rows may come, go or be fixed now
}

// An address being typed is kept, if it is one. False: it stays typed.
static bool edit_end(bios_t *b) {
	if (!b->editing) {
		return true;
	}
	bios_line_t lines[BIOS_LINES_MAX];
	unsigned n = view(b, lines);
	unsigned line = b->level[b->depth].line;
	const bios_field_t *f = line < n ? line_field(b, &lines[line]) : NULL;
	if (!f || f->kind != BIOS_FIELD_ADDRESS) {
		b->editing = false;
		return true;
	}
	const bios_widget_t *w = widget(b, lines[line].widget);
	if (!address_parse(b->edit, bios_value(w, f))) {
		b->message = "Not an address: four numbers 0-255 with dots, as 192.168.1.10. Esc: as it was.";
		return false;
	}
	b->editing = false;
	changed_row(b, w, f);
	return true;
}

// A key on a text, secret or address row.
static bool text_key(bios_t *b, const bios_widget_t *w, const bios_field_t *f, uint8_t c) {
	const bool backspace = c == 0x08 || c == 0x7f;
	if (f->kind == BIOS_FIELD_ADDRESS) {
		if (!backspace && !(c >= '0' && c <= '9') && c != '.') {
			return false;
		}
		if (!b->editing) {
			b->editing = true;
			if (backspace) {
				address_text(bios_value(w, f), b->edit, sizeof b->edit);
			} else {
				b->edit[0] = '\0';
			}
		}
		size_t len = strlen(b->edit);
		if (backspace && len) {
			b->edit[len - 1] = '\0';
		} else if (!backspace && len < 15) {
			b->edit[len] = (char)c;
			b->edit[len + 1] = '\0';
		}
		return true;
	}
	char *text = (char *)bios_value(w, f);
	size_t len = strnlen(text, f->max);
	if (backspace) {
		if (len) {
			text[len - 1] = '\0';
			changed_row(b, w, f);
		}
		return true;
	}
	if (!is_printable(c) || (c == ' ' && !(f->flags & BIOS_SPACES))) {
		return false;
	}
	if (len >= f->max) {
		b->message = "That is as long as it can be.";
		return true;
	}
	text[len] = (char)c;
	text[len + 1] = '\0';
	changed_row(b, w, f);
	return true;
}

static bios_event_t exit_action(bios_t *b, uint8_t id) {
	switch (id) {
	case EXIT_SAVE:
		return save(b);
	case EXIT_DISCARD:
		put_back(b);
		return BIOS_EVENT_CLOSE;
	case EXIT_DEFAULTS:
		defaults(b);
		return BIOS_EVENT_NONE;
	case EXIT_RESTART:
		return BIOS_EVENT_RESTART;
	case EXIT_CLEAR:
		b->asking = BIOS_ASK_CLEAR;
		return BIOS_EVENT_NONE;
	default:
		return BIOS_EVENT_NONE;
	}
}

static bios_event_t enter(bios_t *b, const bios_line_t *l, const bios_field_t *f) {
	const bios_widget_t *w = widget(b, l->widget);
	if (b->editing) {
		edit_end(b);
		return BIOS_EVENT_NONE;
	}
	if (f->kind == BIOS_FIELD_ACTION && w == &exit_widget) {
		return exit_action(b, f->id);
	}
	if ((f->kind == BIOS_FIELD_ACTION || f->kind == BIOS_FIELD_LIST ||
		    ((f->kind == BIOS_FIELD_CHOICE || f->kind == BIOS_FIELD_TEXT || f->kind == BIOS_FIELD_SECRET) &&
			(f->flags & BIOS_ENTER))) &&
		w->action) {
		w->action(b, w, f->id);
		settle(b);
	} else if (f->kind == BIOS_FIELD_PANE && f->pane && b->depth + 1 < BIOS_DEPTH) {
		++b->depth;
		b->level[b->depth].widget = l->widget;
		b->level[b->depth].pane = f->pane;
		level_open(b);
		if (w->pane_open) {
			w->pane_open(b, w, f->pane, true);
			settle(b);
		}
	}
	return BIOS_EVENT_NONE;
}

static bios_event_t answer(bios_t *b, bios_key_t key, uint8_t c) {
	const bool yes = key == BIOS_KEY_BYTE && (c == 'y' || c == 'Y');
	const bool no = key == BIOS_KEY_BYTE && (c == 'n' || c == 'N');
	const bios_ask_t asked = b->asking;
	if (asked == BIOS_ASK_WIDGET && yes) {
		b->asking = BIOS_ASK_NONE;
		const bios_widget_t *w = b->ask_widget;
		if (w->action) {
			w->action(b, w, b->ask_id);
		}
		settle(b);
		return BIOS_EVENT_NONE;
	}
	if (key == BIOS_KEY_ESCAPE || (no && asked != BIOS_ASK_SAVE)) {
		b->asking = BIOS_ASK_NONE;
		return BIOS_EVENT_NONE;
	}
	if (no) { // leave without saving
		b->asking = BIOS_ASK_NONE;
		put_back(b);
		return BIOS_EVENT_CLOSE;
	}
	if (!yes) {
		return BIOS_EVENT_NONE;
	}
	if (asked == BIOS_ASK_SAVE) {
		return save(b);
	}
	if (asked == BIOS_ASK_CLEAR) {
		b->asking = BIOS_ASK_CLEAR2;
		return BIOS_EVENT_NONE;
	}
	b->asking = BIOS_ASK_NONE;
	return BIOS_EVENT_CLEAR_ALL;
}

static bios_event_t key_event(bios_t *b, bios_key_t key, uint8_t c) {
	b->message = NULL;
	if (b->help) {
		b->help = NULL; // any key closes F1's box, and does nothing else
		return BIOS_EVENT_NONE;
	}
	if (b->asking != BIOS_ASK_NONE) {
		return answer(b, key, c);
	}
	bios_line_t lines[BIOS_LINES_MAX];
	unsigned n = view(b, lines);
	uint8_t *line = &b->level[b->depth].line;
	const bios_line_t *l = *line < n ? &lines[*line] : NULL;
	const bios_field_t *f = l ? line_field(b, l) : NULL;
	const bios_widget_t *w = l ? widget(b, l->widget) : NULL;
	if (f && !selectable(b, l)) {
		f = NULL; // nothing on this view can be changed
	}
	const bool tab = key == BIOS_KEY_BYTE && c == '\t';
	if (key == BIOS_KEY_ESCAPE) {
		if (b->editing) {
			b->editing = false;
		} else if (b->depth) {
			levels_leave(b, b->depth - 1u);
			settle(b);
		} else {
			return b->dialog ? BIOS_EVENT_CLOSE : leave(b);
		}
		return BIOS_EVENT_NONE;
	}
	// A dialog has no tabs, and nothing to save or set to its defaults.
	if (b->dialog && (tab || key == BIOS_KEY_BACKTAB || key == BIOS_KEY_F9 || key == BIOS_KEY_F10)) {
		return BIOS_EVENT_NONE;
	}
	if (tab || key == BIOS_KEY_BACKTAB || key == BIOS_KEY_UP || key == BIOS_KEY_DOWN || key == BIOS_KEY_HOME ||
		key == BIOS_KEY_END || key == BIOS_KEY_F10) {
		if (!edit_end(b)) {
			return BIOS_EVENT_NONE;
		}
	}
	if (n && !any_selectable(b, lines, n) && scroll(b, n, key)) {
		return BIOS_EVENT_NONE;
	}
	switch (key) {
	case BIOS_KEY_F1:
		b->help = l ? line_field(b, l) : NULL;
		if (b->help && !b->help->help) {
			b->help = NULL;
			b->message = "No help for this row.";
		}
		return BIOS_EVENT_NONE;
	case BIOS_KEY_BACKTAB:
		tab_step(b, -1);
		return BIOS_EVENT_NONE;
	case BIOS_KEY_UP:
	case BIOS_KEY_DOWN:
		if (n) {
			*line = (uint8_t)next_selectable(b, lines, n, (*line + n + (key == BIOS_KEY_UP ? n - 1 : 1)) % n,
				key == BIOS_KEY_UP ? -1 : 1);
			remember(b, lines, n);
		}
		return BIOS_EVENT_NONE;
	case BIOS_KEY_HOME:
	case BIOS_KEY_END:
		if (n) {
			*line = (uint8_t)next_selectable(b, lines, n, key == BIOS_KEY_HOME ? 0 : n - 1,
				key == BIOS_KEY_HOME ? 1 : -1);
			remember(b, lines, n);
		}
		return BIOS_EVENT_NONE;
	case BIOS_KEY_F9:
		b->editing = false;
		defaults(b);
		return BIOS_EVENT_NONE;
	case BIOS_KEY_F10:
		return save(b);
	case BIOS_KEY_LEFT:
	case BIOS_KEY_RIGHT:
		if (f && f->kind == BIOS_FIELD_CHOICE && f->choice) {
			choice_step(b, w, f, key == BIOS_KEY_LEFT ? -1 : 1);
			changed_row(b, w, f);
		} else if (f && f->kind == BIOS_FIELD_LIST && w->step) {
			w->step(b, w, f, key == BIOS_KEY_LEFT ? -1 : 1);
			settle(b);
		}
		return BIOS_EVENT_NONE;
	case BIOS_KEY_BYTE:
		break;
	default:
		return BIOS_EVENT_NONE;
	}
	if (tab) {
		tab_step(b, 1);
		return BIOS_EVENT_NONE;
	}
	if (c == '\r' || c == '\n') {
		return f ? enter(b, l, f) : BIOS_EVENT_NONE;
	}
	if (!f) {
		return BIOS_EVENT_NONE;
	}
	if (f->kind == BIOS_FIELD_CHOICE && c == ' ' && f->choice) {
		choice_step(b, w, f, 1);
		changed_row(b, w, f);
	} else if (f->kind == BIOS_FIELD_LIST && c == ' ' && w->step) {
		w->step(b, w, f, 1);
		settle(b);
	} else if (f->kind == BIOS_FIELD_TEXT || f->kind == BIOS_FIELD_SECRET || f->kind == BIOS_FIELD_ADDRESS) {
		text_key(b, w, f, c);
	}
	return BIOS_EVENT_NONE;
}

static bios_event_t done(bios_t *b, bios_event_t event) {
	if (event == BIOS_EVENT_NONE && b->closing) {
		b->closing = false;
		event = BIOS_EVENT_CLOSE;
	}
	if (event == BIOS_EVENT_NONE && b->page) {
		b->page = false;
		return BIOS_EVENT_PAGE; // open as it is: drawn again when the page is gone
	}
	if (event == BIOS_EVENT_NONE) {
		draw_all(b);
		return event;
	}
	levels_leave(b, 0); // set-up is over
	for (unsigned i = 0; i < b->config->n; ++i) {
		const bios_widget_t *w = widget(b, i);
		if (w->close) {
			w->close(b, w);
		}
	}
	if (event == BIOS_EVENT_CLOSE && (b->after & BIOS_AFTER_COLD_BOOT)) {
		return BIOS_EVENT_COLD_BOOT;
	}
	if (event == BIOS_EVENT_CLOSE && (b->after & BIOS_AFTER_RESET)) {
		return BIOS_EVENT_RESET;
	}
	return event;
}

// A key or the time for the widget holding the frame.
static bios_event_t held(bios_t *b, bios_key_t key, uint8_t c, uint32_t now_ms) {
	const bios_widget_t *w = b->holder;
	if (w->held && w->held(b, w, key, c, now_ms)) {
		settle(b);
		draw_all(b);
	} else if (!w->held) {
		b->holder = NULL;
	}
	return BIOS_EVENT_NONE;
}

bios_event_t bios_input(bios_t *b, uint8_t c, uint32_t now_ms) {
	bios_key_t key = bios_keys_input(&b->keys, c, now_ms);
	if (b->holder) {
		return held(b, key, c, now_ms);
	}
	return key == BIOS_KEY_NONE ? BIOS_EVENT_NONE : done(b, key_event(b, key, c));
}

bios_event_t bios_tick(bios_t *b, uint32_t now_ms) {
	const bool escape = bios_keys_tick(&b->keys, now_ms);
	if (b->holder) {
		return held(b, escape ? BIOS_KEY_ESCAPE : BIOS_KEY_NONE, 0x1b, now_ms);
	}
	return escape ? done(b, key_event(b, BIOS_KEY_ESCAPE, 0x1b)) : BIOS_EVENT_NONE;
}

bios_event_t bios_poll(bios_t *b) {
	bool worked = false;
	for (unsigned i = 0; i < b->config->n; ++i) {
		const bios_widget_t *w = widget(b, i);
		if (w->poll && present(b, i) && w->poll(b, w)) {
			worked = true;
		}
	}
	if (worked) {
		settle(b);
		draw_all(b);
	}
	return BIOS_EVENT_NONE;
}

bios_event_t bios_escape(bios_t *b) {
	bios_keys_reset(&b->keys);
	if (b->holder) {
		return held(b, BIOS_KEY_ESCAPE, 0x1b, 0);
	}
	return done(b, key_event(b, BIOS_KEY_ESCAPE, 0x1b));
}

// ---- drawing

static unsigned help_width(const screen_t *s) {
	return s->cols >= 132 ? 40 : BIOS_HELP_WIDTH;
}

// The column of the line between the pane and the help.
static unsigned split_col(const screen_t *s) {
	return s->cols - 2 - help_width(s);
}

static void put_text(const bios_t *b, unsigned col, unsigned row, const char *text, unsigned width, uint8_t fg,
	uint8_t bg, uint8_t attr) {
	for (unsigned i = 0; i < width && text[i]; ++i) {
		screen_put_attr(b->host.screen, col + i, row, (uint8_t)text[i], fg, bg, attr);
	}
}

static void draw_bars(const bios_t *b) {
	screen_t *s = b->host.screen;
	const bios_host_t *h = &b->host;
	screen_clear_line(s, BIOS_TITLE_ROW, h->bar_fg, h->bar_bg);
	size_t len = strlen(b->config->title);
	unsigned col = len < s->cols ? (unsigned)(s->cols - len) / 2 : 0;
	put_text(b, col, BIOS_TITLE_ROW, b->config->title, s->cols, h->bar_fg, h->bar_bg, SCREEN_ATTR_BOLD);
	screen_clear_line(s, BIOS_TABS_ROW, h->fg, h->bg);
	// Every tab shown (the terminal's eight take 81 columns as spaced): from
	// the first column when they do not fit from the second, then without
	// the gaps between them.
	unsigned width = 0, shown = 0;
	for (unsigned t = 0; t < BIOS_TABS; ++t) {
		if (bios_tab_shown(b, (bios_tab_t)t)) {
			width += (unsigned)strlen(tab_names[t]) + 2;
			++shown;
		}
	}
	unsigned gap = 1;
	col = 1;
	if (shown && col + width + shown - 1 > s->cols) {
		col = 0;
		gap = width + shown - 1 > s->cols ? 0 : 1;
	}
	for (unsigned t = 0; t < BIOS_TABS; ++t) {
		if (!bios_tab_shown(b, (bios_tab_t)t)) {
			continue;
		}
		const bool on = t == b->tab;
		char name[24];
		snprintf(name, sizeof name, " %s ", tab_names[t]);
		size_t n = strlen(name);
		if (col + n > s->cols) {
			break;
		}
		put_text(b, col, BIOS_TABS_ROW, name, (unsigned)n, on ? h->bar_fg : h->fg, on ? h->bar_bg : h->bg,
			on ? SCREEN_ATTR_BOLD : 0);
		col += (unsigned)n + gap;
	}
}

static void draw_box(const bios_t *b) {
	screen_t *s = b->host.screen;
	const bios_host_t *h = &b->host;
	const unsigned right = s->cols - 1u, split = split_col(s);
	for (unsigned r = BIOS_BOX_TOP; r <= BIOS_BOX_BOTTOM; ++r) {
		const bool top = r == BIOS_BOX_TOP, bottom = r == BIOS_BOX_BOTTOM;
		screen_clear_line(s, r, h->fg, h->bg);
		for (unsigned c = 1; (top || bottom) && c < right; ++c) {
			screen_put(s, c, r, GLYPH_DEC_GRAPHICS('q'), h->dim, h->bg); // ─
		}
		screen_put(s, 0, r, GLYPH_DEC_GRAPHICS(top ? 'l' : bottom ? 'm' : 'x'), h->dim, h->bg);     // ┌ └ │
		screen_put(s, right, r, GLYPH_DEC_GRAPHICS(top ? 'k' : bottom ? 'j' : 'x'), h->dim, h->bg); // ┐ ┘ │
		screen_put(s, split, r, GLYPH_DEC_GRAPHICS(top ? 'w' : bottom ? 'v' : 'x'), h->dim, h->bg); // ┬ ┴ │
	}
}

// A row's value as shown, and whether it is dimmed (fixed).
static bool value_text(const bios_t *b, const bios_line_t *l, const bios_field_t *f, bool selected, char *text,
	size_t n) {
	const bios_widget_t *w = widget(b, l->widget);
	char in_use[48];
	const char *why = fixed(b, w, f, in_use, sizeof in_use);
	text[0] = '\0';
	switch (f->kind) {
	case BIOS_FIELD_CHOICE:
		if (why) { // the value in use, and why
			snprintf(text, n, "%s (%s)", in_use[0] ? in_use : bios_choice_label(f->choice, *bios_value(w, f)), why);
		} else {
			const char *note = w->note ? w->note(b, w, f) : NULL;
			snprintf(text, n, "[%s]%s%s", f->choice ? bios_choice_label(f->choice, *bios_value(w, f)) : "",
				note ? " " : "", note ? note : "");
		}
		return why != NULL;
	case BIOS_FIELD_TEXT:
	case BIOS_FIELD_SECRET: {
		const char *t = (const char *)bios_value(w, f);
		size_t len = strnlen(t, f->max);
		char shown[BIOS_TEXT_MAX + 1];
		for (size_t i = 0; i < len && i < BIOS_TEXT_MAX; ++i) {
			shown[i] = f->kind == BIOS_FIELD_SECRET ? '*' : t[i];
		}
		shown[len < BIOS_TEXT_MAX ? len : BIOS_TEXT_MAX] = '\0';
		const char *note = w->note ? w->note(b, w, f) : NULL;
		snprintf(text, n, "[%s%s]%s%s", shown, selected ? "_" : "", note ? " " : "", note ? note : "");
		return why != NULL;
	}
	case BIOS_FIELD_ADDRESS:
		if (selected && b->editing) {
			snprintf(text, n, "[%s_]", b->edit);
		} else {
			char a[16];
			address_text(bios_value(w, f), a, sizeof a);
			snprintf(text, n, "[%s]", a);
		}
		return why != NULL;
	case BIOS_FIELD_PANE:
		snprintf(text, n, ">");
		return false;
	case BIOS_FIELD_ACTION:
		if ((f->flags & BIOS_SHOWS) && w->info) {
			w->info(b, w, f->id, text, n);
		}
		return false;
	case BIOS_FIELD_INFO:
		if (w->info) {
			w->info(b, w, f->id, text, n);
		}
		return false;
	case BIOS_FIELD_LIST: {
		char shown[SCREEN_MAX_COLS + 1] = "";
		if (w->info) {
			w->info(b, w, f->id, shown, sizeof shown);
		}
		if (why) {
			snprintf(text, n, "%s (%s)", in_use[0] ? in_use : shown, why);
		} else {
			const char *note = w->note ? w->note(b, w, f) : NULL;
			snprintf(text, n, "[%s]%s%s", shown, note ? " " : "", note ? note : "");
		}
		return why != NULL;
	}
	default:
		return why != NULL;
	}
}

// A text row's box under its name: across the pane but for the indent and
// its last column (the mark that there is more). A longer text shows its end.
static void draw_text_box(const bios_t *b, const char *value, unsigned row, uint8_t fg, uint8_t bg) {
	const unsigned col = pane_left(b) + 2 + UNDER_INDENT;
	const unsigned place = bios_pane_width(b) - UNDER_INDENT - 3;
	const size_t len = strlen(value) - 2; // without value_text's brackets
	const size_t cut = len > place ? len - place : 0;
	put_text(b, col, row, "[", 1, fg, bg, 0);
	put_text(b, col + 1, row, value + 1 + cut, (unsigned)(len - cut), fg, bg, 0);
	put_text(b, col + 1 + place, row, "]", 1, fg, bg, 0);
}

static void draw_line(const bios_t *b, const bios_line_t *l, unsigned row, bool selected) {
	screen_t *s = b->host.screen;
	const bios_host_t *h = &b->host;
	const unsigned left = pane_left(b), split = pane_right(b), width = bios_pane_width(b);
	if (l->kind == BIOS_LINE_TITLE) {
		const bios_pane_t *pane = level_pane(b);
		const char *title = pane && pane->title ? pane->title : widget(b, l->widget)->title;
		put_text(b, left + 2, row, title ? title : "", width, h->fg, h->bg, SCREEN_ATTR_BOLD | SCREEN_ATTR_UNDERLINE);
		return;
	}
	const bios_field_t *f = line_field(b, l);
	if (!f) {
		return;
	}
	const uint8_t fg = selected ? h->bar_fg : h->fg, bg = selected ? h->bar_bg : h->bg;
	char value[SCREEN_MAX_COLS + 1];
	const bool dim = value_text(b, l, f, selected, value, sizeof value);
	const bool under = text_under(b, f, value);
	if ((f->kind == BIOS_FIELD_INFO && (f->flags & BIOS_WIDE)) || (under && l->part)) {
		// A wrapped text's line: across the pane, or under the row's name.
		const unsigned indent = under ? UNDER_INDENT : 0, part = under ? l->part - 1u : l->part;
		const char *t = value;
		size_t n = 0;
		for (unsigned p = 0; p <= part && *t; ++p) {
			const char *next = wrap_line(t, width - indent, &n);
			if (p < part) {
				t = next;
				n = 0;
			}
		}
		for (size_t i = 0; i < n; ++i) {
			screen_put(s, left + 2 + indent + (unsigned)i, row, (uint8_t)t[i], fg, bg);
		}
		return;
	}
	const bool box = box_under(f);
	const unsigned value_col = left + BIOS_VALUE_COL;
	const unsigned value_place = value_width(b);
	if (selected) {
		for (unsigned c = left + 1; c < split; ++c) {
			screen_put(s, c, row, ' ', fg, bg);
		}
	}
	if (box && l->part) {
		draw_text_box(b, value, row, dim && !selected ? h->dim : fg, bg);
		return;
	}
	if (under || box) {
		value[0] = '\0'; // the name's line: the text is under it
	}
	char name[BIOS_NAME_WIDTH + 1] = "";
	const bios_widget_t *w = widget(b, l->widget);
	if (w->label) {
		w->label(b, w, f, name, sizeof name);
	}
	put_text(b, left + 2, row, name[0] ? name : f->name,
		f->kind == BIOS_FIELD_ACTION && !value[0] ? width : BIOS_NAME_WIDTH, fg, bg, 0);
	size_t len = strlen(value);
	// A text too long for its place shows its end (where it is typed), a
	// read-only one its start.
	const char *shown = len > value_place && f->kind != BIOS_FIELD_INFO ? value + (len - value_place) : value;
	put_text(b, value_col, row, shown, value_place, dim && !selected ? h->dim : fg, bg, 0);
}

// Text wrapped at spaces into width columns from col and row on, no
// further than row last; returns the row after it, *cut set when some did
// not fit. With b NULL it is only measured.
static unsigned wrap(const bios_t *b, const char *text, unsigned col, unsigned width, unsigned row, unsigned last,
	uint8_t fg, bool *cut) {
	screen_t *s = b ? b->host.screen : NULL;
	while (*text && row <= last) {
		size_t n;
		const char *next = wrap_line(text, width, &n);
		for (size_t i = 0; s && i < n; ++i) {
			screen_put(s, col + (unsigned)i, row, (uint8_t)text[i], fg, b->host.bg);
		}
		text = next;
		++row;
	}
	*cut |= *text != '\0';
	return row;
}

// The same into the help column.
static unsigned draw_wrapped(const bios_t *b, const char *text, unsigned row, unsigned last, uint8_t fg, bool *cut) {
	screen_t *s = b->host.screen;
	return wrap(b, text, split_col(s) + 2, help_width(s) - 2, row, last, fg, cut);
}

static const char *const key_help[][2] = {
	{"Tab", "next tab"}, {"Up/Down", "row"}, {"Left/Right", "change"}, {"Return", "select"},
	{"F1", "help"}, {"F9", "defaults"}, {"F10", "save + exit"}, {"Esc", "back / exit"},
};

static void draw_help(const bios_t *b, const bios_line_t *l) {
	screen_t *s = b->host.screen;
	const bios_host_t *h = &b->host;
	// The last row above the keys says when the help goes on (F1 shows it all).
	const unsigned more_row = BIOS_BOX_BOTTOM - 2 - (unsigned)COUNT(key_help), last_help = more_row - 1;
	unsigned row = BIOS_PANE_TOP + 1;
	bool cut = false;
	const bios_field_t *f = l ? line_field(b, l) : NULL;
	if (f && f->help) {
		row = draw_wrapped(b, f->help, row, last_help, h->fg, &cut) + 1;
	}
	if (f && (f->flags & BIOS_RESTARTS)) {
		row = draw_wrapped(b, "Saving a change here restarts the board.", row, last_help, h->fg, &cut) + 1;
	}
	(void)row;
	const unsigned col = split_col(s) + 2;
	if (cut) {
		put_text(b, col, more_row, "... more: F1", help_width(s) - 2, h->dim, h->bg, 0);
	}
	for (unsigned i = 0; i < COUNT(key_help); ++i) {
		const unsigned r = BIOS_BOX_BOTTOM - (unsigned)COUNT(key_help) + i;
		put_text(b, col, r, key_help[i][0], 10, h->fg, h->bg, SCREEN_ATTR_BOLD);
		put_text(b, col + 11, r, key_help[i][1], help_width(s) - 13, h->dim, h->bg, 0);
	}
}

// A box over whatever is there, cleared inside, with title in its top line:
// F1's, a dialog's.
static void draw_popup(const bios_t *b, unsigned left, unsigned right, unsigned top, unsigned bottom,
	const char *title) {
	screen_t *s = b->host.screen;
	const bios_host_t *h = &b->host;
	for (unsigned r = top; r <= bottom; ++r) {
		const bool edge = r == top || r == bottom;
		for (unsigned c = left; c <= right; ++c) {
			const bool side = c == left || c == right;
			const char g = edge && side ? (r == top ? (c == left ? 'l' : 'k') : (c == left ? 'm' : 'j'))
				: edge ? 'q'
				: side ? 'x'
				: 0;
			screen_put(s, c, r, g ? GLYPH_DEC_GRAPHICS(g) : ' ', h->fg, h->bg);
		}
	}
	put_text(b, left + 2, top, " ", 1, h->fg, h->bg, 0);
	put_text(b, left + 3, top, title, right - left - 6, h->fg, h->bg, SCREEN_ATTR_BOLD);
	put_text(b, left + 3 + (unsigned)strnlen(title, right - left - 6), top, " ", 1, h->fg, h->bg, 0);
}

// F1's box over the panes: the row's name, its whole help, how to close it.
static void draw_help_box(const bios_t *b) {
	if (!b->help) {
		return;
	}
	screen_t *s = b->host.screen;
	const bios_host_t *h = &b->host;
	// As high as its text (with the restart's line), centered on the panes.
	static const char restarts[] = "Saving a change here restarts the board.";
	const unsigned left = 4, right = s->cols - 5u, width = right - left - 3;
	bool cut = false;
	unsigned lines = wrap(NULL, b->help->help, 0, width, 0, BIOS_PANE_ROWS, 0, &cut);
	if (b->help->flags & BIOS_RESTARTS) {
		lines = wrap(NULL, restarts, 0, width, lines + 1, BIOS_PANE_ROWS, 0, &cut);
	}
	const unsigned height = lines + 5 < BIOS_PANE_ROWS ? lines + 5 : BIOS_PANE_ROWS; // edges, a gap, the foot
	const unsigned top = BIOS_PANE_TOP + (BIOS_PANE_ROWS - height) / 2, bottom = top + height - 1;
	draw_popup(b, left, right, top, bottom, b->help->name ? b->help->name : "Help");
	unsigned row = wrap(b, b->help->help, left + 2, width, top + 2, bottom - 3, h->fg, &cut);
	if (b->help->flags & BIOS_RESTARTS) {
		wrap(b, restarts, left + 2, width, row + 1, bottom - 3, h->fg, &cut);
	}
	put_text(b, left + 2, bottom - 1, "Any key closes this.", width, h->dim, h->bg, 0);
}

// The message line's text (a question, a key's message, or that there are
// changes) from col on row, width columns.
static void put_message(const bios_t *b, unsigned col, unsigned row, unsigned width) {
	const bios_host_t *h = &b->host;
	const char *text = b->asking == BIOS_ASK_SAVE ? "Save the changes? Y / N, Esc: back"
		: b->asking == BIOS_ASK_CLEAR ? "Clear every firmware's saved settings and restart? Y / N"
		: b->asking == BIOS_ASK_CLEAR2 ? "Sure? Everything set up goes, on every firmware. Y / N"
		: b->asking == BIOS_ASK_WIDGET ? b->ask_text
		: b->message ? b->message
		: bios_changed(b) ? "Changed: F10 saves, Esc asks."
		: "";
	const uint8_t attr = b->asking ? SCREEN_ATTR_BOLD : 0;
	const size_t len = strlen(text);
	const char *keys = b->asking ? strrchr(text, '?') : NULL;
	if (len > width && keys && (size_t)(text + len - keys) + 4 < width) {
		// Too long a question: its start cut short ("..."), its answer
		// keys (from its last '?') kept in view.
		const unsigned tail = (unsigned)(text + len - keys);
		const unsigned head = width - tail - 3;
		put_text(b, col, row, text, head, h->fg, h->bg, attr);
		put_text(b, col + head, row, "...", 3, h->fg, h->bg, attr);
		put_text(b, col + 3 + head, row, keys, tail, h->fg, h->bg, attr);
		return;
	}
	put_text(b, col, row, text, width, h->fg, h->bg, attr);
}

static void draw_message(const bios_t *b) {
	screen_t *s = b->host.screen;
	screen_clear_line(s, BIOS_MESSAGE_ROW, b->host.fg, b->host.bg);
	put_message(b, 1, BIOS_MESSAGE_ROW, s->cols - 2u);
}

// A dialog: its box as high as its rows, the message and its foot under
// them; F1's box and what holds it over it all.
static void draw_dialog(bios_t *b, const bios_line_t *lines, unsigned n) {
	const bios_host_t *h = &b->host;
	const unsigned rows = rows_shown(b, n), top = dialog_top(n), bottom = top + rows + DIALOG_EXTRA - 1;
	const unsigned left = pane_left(b), right = pane_right(b);
	const char *title = b->config->title ? b->config->title
		: b->config->n && b->config->widgets[0]->title ? b->config->widgets[0]->title : "";
	draw_popup(b, left, right, top, bottom, title);
	const unsigned first = b->level[b->depth].top;
	for (unsigned r = 0; r < rows && first + r < n; ++r) {
		const unsigned i = first + r;
		draw_line(b, &lines[i], top + 2 + r, in_selection(b, lines, i));
	}
	if (first) {
		put_text(b, right - 1, top + 2, "^", 1, h->dim, h->bg, 0);
	}
	if (first + rows < n) {
		put_text(b, right - 1, top + 1 + rows, "v", 1, h->dim, h->bg, 0);
	}
	put_message(b, left + 2, bottom - 2, right - left - 3);
	put_text(b, left + 2, bottom - 1,
		b->config->foot ? b->config->foot : "Up/Down row  Left/Right change  Return select  F1 help  Esc close",
		right - left - 3, h->dim, h->bg, 0);
	draw_help_box(b);
	if (b->holder && b->holder->draw_held) {
		b->holder->draw_held(b, b->holder);
	}
}

static void draw_all(bios_t *b) {
	bios_line_t lines[BIOS_LINES_MAX];
	unsigned n = view(b, lines);
	uint8_t line = b->level[b->depth].line, *top = &b->level[b->depth].top;
	const unsigned rows = rows_shown(b, n);
	// The selection in sight; a view with none, as it was scrolled, never
	// past its end.
	if (line < n && selectable(b, &lines[line])) {
		unsigned last = line; // with the lines under its name
		while (last + 1 < n && in_selection(b, lines, last + 1)) {
			++last;
		}
		if (line < *top) {
			*top = line;
		}
		if (last >= *top + rows) {
			*top = (uint8_t)(last + 1 - rows);
		}
	} else if ((unsigned)*top + rows > n) {
		*top = (uint8_t)(n > rows ? n - rows : 0);
	}
	if (b->dialog) {
		draw_dialog(b, lines, n);
		return;
	}
	draw_bars(b);
	draw_box(b);
	for (unsigned r = 0; r < BIOS_PANE_ROWS && *top + r < n; ++r) {
		const unsigned i = *top + r;
		draw_line(b, &lines[i], BIOS_PANE_TOP + r, in_selection(b, lines, i));
	}
	screen_t *s = b->host.screen;
	if (*top) {
		screen_put(s, split_col(s) - 1, BIOS_PANE_TOP, '^', b->host.dim, b->host.bg);
	}
	if ((unsigned)*top + BIOS_PANE_ROWS < n) {
		screen_put(s, split_col(s) - 1, BIOS_BOX_BOTTOM - 1, 'v', b->host.dim, b->host.bg);
	}
	draw_help(b, line < n ? &lines[line] : NULL);
	draw_help_box(b);
	draw_message(b);
	if (b->holder && b->holder->draw_held) {
		b->holder->draw_held(b, b->holder);
	}
}

void bios_draw(bios_t *b) {
	settle(b);
	draw_all(b);
}
