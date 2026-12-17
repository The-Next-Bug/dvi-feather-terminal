// The terminal's set-up (terminal_bios.h, bd o62.5): the platform's widgets,
// kept in the settings store every firmware shares, and the terminal's own on
// the Machine tab (Z80_CPM's section, C001). The line, the printer and telnet
// stay on SET-UP's page until the Line widget (o62.5.3).
#include "terminal_bios.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "bios_store.h"
#include "bios_widgets.h"
#include "dvt_macros.h"
#include "machine_tag.h"

terminal_bios_t terminal_bios_values;
static terminal_bios_t opened;
static const settings_t *program;

static const bios_choice_t columns = {2, {80, 132}, {"80", "132"}};

#define AT(m) BIOS_AT(terminal_bios_t, m)

static const bios_field_t fields[] = {
	{.kind = BIOS_FIELD_CHOICE, .name = "Columns", .offset = AT(columns), .key = TERMINAL_BIOS_COLUMNS,
		.choice = &columns,
		.help = "Set as set-up closes, clearing the screen as the host's DECCOLM does. "
			"The ADM-3A and the modes with room for 80 only keep 80."},
};

static void defaults(void *work) {
	settings_t d;
	settings_defaults(&d);
	*(terminal_bios_t *)work = (terminal_bios_t){.columns = d.columns};
}

// What makes it 80 (settings_field_fixed): the terminal type, or the display
// mode as the frame shows it now.
static const char *fixed(const bios_t *b, const bios_widget_t *w, const bios_field_t *f, char *in_use, size_t n) {
	(void)b;
	(void)w;
	if (!program || f->offset != AT(columns)) {
		return NULL;
	}
	settings_t v = *program;
	terminal_bios_to_settings(&v);
	const char *why = settings_field_fixed(&v, offsetof(settings_t, columns));
	if (why) {
		snprintf(in_use, n, "%u", settings_columns(&v));
	}
	return why;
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
};

static const bios_widget_t *const widgets[] = {
	BIOS_PLATFORM_WIDGETS,
	&terminal_widget,
};

void terminal_bios_init(const settings_t *settings) {
	program = settings;
}

void terminal_bios_to_settings(settings_t *s) {
	s->columns = terminal_bios_values.columns == 132 ? 132 : 80;
}

void terminal_bios_from_record(const settings_t *s) {
	terminal_bios_values.columns = s->columns == 132 ? 132 : 80;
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
