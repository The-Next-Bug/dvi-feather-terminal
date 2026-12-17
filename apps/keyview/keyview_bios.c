// keyview's set-up (keyview_bios.h): the platform's widgets, one at a time
// as bios-ui gets them (bd o62.1, o62.2 ...), saved in the settings store
// (bios_store.h, bd o62.7.2) with keyview's own section: the Line's use.
#include "keyview_bios.h"

#include "bios_store.h"
#include "bios_widgets.h"
#include "dvt_macros.h"
#include "machine_tag.h"
#include "w_storage.h"

// The Line's uses (bd o62.3.4): keyview puts nothing on the line, so two
// made up, one taking bytes and one printing, for every row of the widget to
// be seen.
static const line_use_t uses[] = {
	{.name = "demo bytes", .needs = LINE_BYTES,
		.sees = "Nothing: a demo of a use that takes the line's bytes, as a terminal's host or a machine's "
			"serial port would."},
	{.name = "demo printer", .needs = LINE_PRINT,
		.sees = "Nothing: a demo of a use that prints through the modem's AT+PRINT, as CP/M's LST: would."},
};

static const bios_line_uses_t line = {.uses = uses, .n = COUNT(uses), .key = KEYVIEW_LINE_USE};

static const bios_widget_t *const widgets[] = {
	BIOS_PLATFORM_WIDGETS,
	&bios_line_widget,    // not every firmware's yet: the terminal and the TRS-80 keep their panels (o62.5, o62.8)
	&bios_storage_widget, // its demo drives and ROMs (keyview_storage.h)
};

const bios_config_t keyview_bios = {
	.title = "keyview set-up",
	.widgets = widgets,
	.n = COUNT(widgets),
	.save = bios_store_bound_save,
	.clear_all = true, // every pair erased (shell_platform_t's clear_settings, bd o62.7.4)
	.machine = MACHINE_TAG_KEYVIEW,
	.line = &line,
};
