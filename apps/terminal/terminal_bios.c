// The terminal's set-up (terminal_bios.h, bd o62.5): the platform's widgets,
// kept in the settings store every firmware shares; in CP/M mode the drives
// (the Storage widget over the CP/M machine's mount program); and the
// terminal's own on the Machine tab (Z80_CPM's section, C001): the mode, the
// Z80's speed, the width and the terminal's power-on modes, and in CP/M mode
// the machine's reset. The line, the printer and telnet stay on SET-UP's page
// until the Line widget (o62.5.3).
#include "terminal_bios.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "bios_store.h"
#include "bios_widgets.h"
#include "dvt_macros.h"
#include "machine_tag.h"
#include "w_storage.h"

terminal_bios_t terminal_bios_values;
static terminal_bios_t opened;
static const settings_t *program;
static bool machine; // CP/M mode, running
static void (*set_width)(const settings_t *s);

enum { ACTION_RESET };

// settings_fields' lists (settings.h), so the two cannot drift apart.
static const bios_choice_t modes = {SETTINGS_CHOICES_MODE};
static const bios_choice_t speeds = {SETTINGS_CHOICES_SPEED};
static const bios_choice_t columns = {SETTINGS_CHOICES_COLUMNS};
static const bios_choice_t backspaces = {SETTINGS_CHOICES_BACKSPACE};
static const bios_choice_t off_on = {SETTINGS_CHOICES_OFF_ON};
static const bios_choice_t types = {SETTINGS_CHOICES_TERM_TYPE};
static const bios_choice_t charsets = {SETTINGS_CHOICES_CHARSET};

// Each byte's settings_t field, in terminal_bios_t's order.
static const uint8_t setting_of[sizeof(terminal_bios_t)] = {
	offsetof(settings_t, mode), offsetof(settings_t, cpu_speed), offsetof(settings_t, columns),
	offsetof(settings_t, backspace), offsetof(settings_t, local_echo), offsetof(settings_t, newline),
	offsetof(settings_t, term_type), offsetof(settings_t, charset),
};

#define AT(m) BIOS_AT(terminal_bios_t, m)

static const bios_field_t fields[] = {
	{.kind = BIOS_FIELD_CHOICE, .name = "Mode", .offset = AT(mode), .key = TERMINAL_BIOS_MODE,
		.flags = BIOS_RESTARTS, .choice = &modes,
		.help = "A serial terminal, or the console of the Z80 CP/M machine. Saving a new one restarts "
			"the board."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Z80 speed", .offset = AT(speed), .key = TERMINAL_BIOS_SPEED,
		.choice = &speeds,
		.help = "The CP/M machine's Z80: free running, or held to a speed. Set as set-up closes."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Columns", .offset = AT(columns), .key = TERMINAL_BIOS_COLUMNS,
		.flags = BIOS_LIVE, .choice = &columns,
		.help = "Set at once, clearing the screen as the host's DECCOLM does. "
			"The ADM-3A and the modes with room for 80 only keep 80."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Terminal type", .offset = AT(type), .key = TERMINAL_BIOS_TYPE,
		.choice = &types,
		.help = "At power-on and after a reset. A change resets the terminal as set-up closes; to or "
			"from the ADM-3A it clears the screen."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Character set", .offset = AT(charset), .key = TERMINAL_BIOS_CHARSET,
		.choice = &charsets,
		.help = "What the host's bytes from 80h mean, for the VT100 in terminal mode."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Backspace sends", .offset = AT(backspace),
		.key = TERMINAL_BIOS_BACKSPACE, .choice = &backspaces,
		.help = "At power-on and after a reset; the host can switch it (DECBKM) meanwhile."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Local echo", .offset = AT(echo), .key = TERMINAL_BIOS_ECHO,
		.choice = &off_on, .help = "Show the keys typed, for a host that does not echo them."},
	{.kind = BIOS_FIELD_CHOICE, .name = "New line (LNM)", .offset = AT(newline), .key = TERMINAL_BIOS_NEWLINE,
		.choice = &off_on,
		.help = "At power-on and after a reset: Return sends CR LF, and LF also returns the cursor. "
			"Not used in CP/M mode."},
	{.kind = BIOS_FIELD_ACTION, .name = "Reset the machine", .id = ACTION_RESET,
		.help = "The CP/M machine starts again from drive A when set-up closes (F11 does it without "
			"set-up)."},
};

static void defaults(void *work) {
	settings_t d;
	settings_defaults(&d);
	terminal_bios_t *t = work;
	for (unsigned i = 0; i < sizeof *t; ++i) {
		((uint8_t *)t)[i] = *settings_field(&d, setting_of[i]);
	}
}

// What fixes a row (settings_field_fixed): the terminal type, the mode, or
// the display mode as the frame shows it now; in_use is the value used then.
static const char *fixed(const bios_t *b, const bios_widget_t *w, const bios_field_t *f, char *in_use, size_t n) {
	(void)b;
	(void)w;
	if (!program || f->offset >= sizeof(terminal_bios_t)) {
		return NULL;
	}
	settings_t v = *program;
	terminal_bios_to_settings(&v);
	const unsigned i = setting_of[f->offset];
	const char *why = settings_field_fixed(&v, i);
	if (why) {
		settings_t used = settings_in_use(&v);
		snprintf(in_use, n, "%s", settings_field_label(&settings_fields[i], *settings_field(&used, i)));
	}
	return why;
}

// The reset is the running machine's: CP/M mode's only.
static bool shown(const bios_t *b, const bios_widget_t *w, const bios_field_t *f) {
	(void)b;
	(void)w;
	return f->kind != BIOS_FIELD_ACTION || machine;
}

static void action(bios_t *b, const bios_widget_t *w, uint8_t id) {
	(void)w;
	if (id == ACTION_RESET) {
		bios_after(b, BIOS_AFTER_RESET);
		bios_message(b, "Done: the machine resets when set-up closes.");
	}
}

// A row shown as it changes (Columns, or every row put back): the width.
static void apply(bios_t *b, const bios_widget_t *w) {
	(void)b;
	(void)w;
	if (program && set_width) {
		settings_t v = *program;
		terminal_bios_to_settings(&v);
		set_width(&v);
	}
}

static const bios_widget_t terminal_widget = {
	.title = "The terminal",
	.tab = BIOS_TAB_MACHINE,
	.pane = {.fields = fields, .n = COUNT(fields)},
	.section = SETTINGS_SECTION_MACHINE(MACHINE_TAG_Z80_CPM),
	.work = &terminal_bios_values,
	.opened = &opened,
	.size = sizeof terminal_bios_values,
	.defaults = defaults,
	.fixed = fixed,
	.shown = shown,
	.action = action,
	.apply = apply,
};

static const bios_widget_t *const widgets[] = {
	BIOS_PLATFORM_WIDGETS,
	&bios_storage_widget, // CP/M mode's drives (bios_storage_init), left out in terminal mode
	&terminal_widget,
};

void terminal_bios_init(const settings_t *settings, bool cpm, void (*width)(const settings_t *s)) {
	program = settings;
	machine = cpm;
	set_width = width;
}

void terminal_bios_to_settings(settings_t *s) {
	const uint8_t *v = (const uint8_t *)&terminal_bios_values;
	for (unsigned i = 0; i < sizeof terminal_bios_values; ++i) {
		*settings_field(s, setting_of[i]) = v[i];
	}
}

void terminal_bios_from_record(const settings_t *s) {
	uint8_t *v = (uint8_t *)&terminal_bios_values;
	for (unsigned i = 0; i < sizeof terminal_bios_values; ++i) {
		v[i] = ((const uint8_t *)s)[setting_of[i]];
	}
}

const bios_config_t terminal_bios = {
	.title = "DVI Terminal set-up",
	.widgets = widgets,
	.n = COUNT(widgets),
	.save = bios_store_bound_save,
	.save_note = "The serial line, the printer and telnet are on SET-UP's page (F12), saved there.",
	.clear_all = true,
	.machine = MACHINE_TAG_Z80_CPM,
};
