// The Display widget (bios_widgets.h, bd o62.2.1): the DVI output's mode,
// Colors, Palette, Blank after and whether the status line is shown, the
// board's for every firmware (the store's DISPLAY section, 8001h). The
// colors, the blanking and the status line are shown as they change; a new
// mode only on Return, then asked about (displayask.h): the monitor may not
// show it, so without a key in time the one before comes back. A save never
// keeps a mode that was not tried and kept.
#include <stdio.h>

#include "bios_widgets.h"
#include "displayask.h"
#include "machine_tag.h"
#include "settings.h"

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

bios_display_t bios_display;
static bios_display_t opened;

enum { DISPLAY_TRY = 1 };

static const bios_choice_t modes = {
	6,
	{SETTINGS_DISPLAY_1024, SETTINGS_DISPLAY_800, SETTINGS_DISPLAY_640X480, SETTINGS_DISPLAY_720X400,
		SETTINGS_DISPLAY_720X480, SETTINGS_DISPLAY_720X576},
	{"1024x600", "800x600", "640x480", "720x400", "720x480", "720x576"},
};
static const bios_choice_t colors = {4, {0, 1, 2, 3}, {"white", "green", "amber", "blue"}};
static const bios_choice_t palettes = {2, {0, 1}, {"color", "mono"}};
static const bios_choice_t blanks = {6, {0, 1, 5, 10, 30, 60}, {"never", "1 min", "5 min", "10 min", "30 min", "60 min"}};
static const bios_choice_t status = {2, {1, 0}, {"shown", "hidden"}};

#define AT(m) ((uint16_t)offsetof(bios_display_t, m))

static const bios_field_t fields[] = {
	{.kind = BIOS_FIELD_CHOICE, .name = "Display mode", .offset = AT(display), .key = BIOS_DISPLAY_MODE,
		.flags = BIOS_ENTER, .id = DISPLAY_TRY, .choice = &modes,
		.help = "What the DVI output sends. Left/Right picks one, Return tries it: a key within 20 s keeps it, "
			"else the one before comes back. 640x480 and the 720 modes have 80 columns only."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Colors", .offset = AT(colors), .key = BIOS_DISPLAY_COLORS,
		.flags = BIOS_LIVE, .choice = &colors, .help = "The text's color, as a monitor's phosphor."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Palette", .offset = AT(palette), .key = BIOS_DISPLAY_PALETTE,
		.flags = BIOS_LIVE, .choice = &palettes,
		.help = "Mono shows every color as a level of the Colors' hue."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Blank after", .offset = AT(blank_after), .key = BIOS_DISPLAY_BLANK,
		.flags = BIOS_LIVE, .choice = &blanks,
		.help = "Turn the picture off after this long without a key; any key brings it back."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Status line", .offset = AT(status_line), .key = BIOS_DISPLAY_STATUS,
		.flags = BIOS_LIVE, .choice = &status,
		.help = "The bottom row: the clock, the line's state and the firmware's own. Hidden, the row is blank."},
};

// The mode tries: one at a time.
static struct {
	uint8_t in_use; // the mode the output shows
	uint8_t kept;   // the Display mode setting it shows (another, if the machine cannot use that)
	uint8_t before; // trying: the mode before
	bool started;   // trying: the question's time runs
	displayask_t ask;
	char note[40];
} disp;

void bios_display_defaults(bios_display_t *d) {
	*d = (bios_display_t){.display = SETTINGS_DISPLAY_DEFAULT, .colors = 0, .palette = 0, .blank_after = 0,
		.status_line = 1};
}

static void defaults(void *work) {
	bios_display_defaults(work);
}

static bool offered(const bios_t *b, const bios_widget_t *w, const bios_field_t *f, uint8_t value) {
	(void)w;
	const uint32_t without = bios_config(b)->display_without;
	return f->offset != AT(display) || value >= 32 || !(without & 1u << value);
}

// The mode a setting shows: itself, or, one the machine cannot use, the
// nearest it can.
static uint8_t used(const bios_t *b, uint8_t display) {
	static const uint8_t nearest[] = {SETTINGS_DISPLAY_720X480, SETTINGS_DISPLAY_640X480, SETTINGS_DISPLAY_800,
		SETTINGS_DISPLAY_1024, SETTINGS_DISPLAY_720X576, SETTINGS_DISPLAY_720X400};
	const bios_field_t *f = &fields[0];
	if (offered(b, NULL, f, display)) {
		return display;
	}
	for (unsigned i = 0; i < COUNT(nearest); ++i) {
		if (offered(b, NULL, f, nearest[i])) {
			return nearest[i];
		}
	}
	return display;
}

// The status line's row while the Diagnostics' debug has the line.
static const char *fixed(const bios_t *b, const bios_widget_t *w, const bios_field_t *f, char *in_use, size_t n) {
	(void)b;
	(void)w;
	if (f->offset == AT(status_line) && bios_diag.status_debug) {
		snprintf(in_use, n, "debug");
		return "set in Diagnostics";
	}
	return NULL;
}

static bool can_try(const bios_t *b) {
	return bios_board(b) && bios_board(b)->video_mode;
}

static void opening(bios_t *b, const bios_widget_t *w) {
	(void)w;
	const bios_board_t *board = bios_board(b);
	disp.kept = bios_display.display;
	disp.in_use = board && board->video_mode_in_use ? board->video_mode_in_use() : used(b, disp.kept);
	disp.started = false;
}

static void show_mode(bios_t *b, uint8_t mode) {
	bios_board(b)->video_mode(mode);
	disp.in_use = mode;
}

static void apply(bios_t *b, const bios_widget_t *w) {
	(void)w;
	const bios_board_t *board = bios_board(b);
	const bios_display_t *d = &bios_display;
	const settings_colors_t c = settings_colors_of(d->colors, d->palette);
	bios_bar_colors(b, c.status_fg, c.status_bg);
	if (!board) {
		return;
	}
	if (board->colors) {
		board->colors(d->colors, d->palette);
	}
	if (board->status_line) {
		board->status_line(d->status_line != 0);
	}
	if (board->blank_after) {
		board->blank_after(d->blank_after);
	}
	// Put back as it was when set-up opened (or the defaults are that):
	// that mode was on the monitor then, no need to ask.
	if (can_try(b) && d->display == opened.display && used(b, d->display) != disp.in_use) {
		show_mode(b, used(b, d->display));
		disp.kept = d->display;
	}
}

static void action(bios_t *b, const bios_widget_t *w, uint8_t id) {
	if (id != DISPLAY_TRY) {
		return;
	}
	const uint8_t mode = used(b, bios_display.display);
	if (mode == disp.in_use) {
		disp.kept = bios_display.display;
		bios_message(b, "That is the mode in use.");
		return;
	}
	if (!can_try(b)) {
		bios_message(b, "This board cannot change it now: saved, it is used from the next start.");
		return;
	}
	disp.before = disp.in_use;
	show_mode(b, mode);
	disp.started = false; // the question's time starts with the next tick
	bios_hold(b, w);
}

static bool held(bios_t *b, const bios_widget_t *w, panel_key_t k, uint8_t c, uint32_t now_ms) {
	(void)w;
	(void)c;
	const bool key = k != PANEL_KEY_NONE;
	if (!disp.started) {
		disp.started = true;
		displayask_open(&disp.ask, bios_choice_label(&modes, disp.in_use), bios_choice_label(&modes, disp.before),
			now_ms);
	}
	switch (displayask_poll(&disp.ask, key, now_ms)) {
	case DISPLAYASK_KEEP:
		bios_release(b);
		disp.kept = bios_display.display;
		bios_message(b, "Kept: F10 saves it.");
		return true;
	case DISPLAYASK_BACK:
		bios_release(b);
		bios_display.display = disp.kept;
		show_mode(b, disp.before);
		bios_message(b, "No key came: back in the mode before.");
		return true;
	case DISPLAYASK_REDRAW:
		return true;
	default:
		return false;
	}
}

static void draw_held(const bios_t *b, const bios_widget_t *w) {
	(void)w;
	displayask_draw(&disp.ask, b->host.screen, b->host.fg, b->host.bg, b->host.bar_bg);
}

static const char *note(const bios_t *b, const bios_widget_t *w, const bios_field_t *f) {
	(void)w;
	if (f->offset != AT(display)) {
		return NULL;
	}
	const uint8_t mode = used(b, bios_display.display);
	if (mode != bios_display.display) {
		snprintf(disp.note, sizeof disp.note, "uses %s", bios_choice_label(&modes, mode));
		return disp.note;
	}
	return can_try(b) && mode != disp.in_use ? "Return tries it" : NULL;
}

// A mode not tried is not kept: the one on the monitor is.
static void before_save(bios_t *b, const bios_widget_t *w) {
	(void)w;
	if (can_try(b) && used(b, bios_display.display) != disp.in_use) {
		bios_display.display = disp.kept;
	}
}

const bios_widget_t bios_display_widget = {
	.title = "Display",
	.tab = BIOS_TAB_DISPLAY,
	.pane = {.fields = fields, .n = COUNT(fields)},
	.section = SETTINGS_SECTION_DISPLAY,
	.work = &bios_display,
	.opened = &opened,
	.size = sizeof bios_display,
	.defaults = defaults,
	.fixed = fixed,
	.apply = apply,
	.action = action,
	.open = opening,
	.offered = offered,
	.note = note,
	.before_save = before_save,
	.held = held,
	.draw_held = draw_held,
};
