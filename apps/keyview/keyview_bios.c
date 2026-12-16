// keyview's set-up (keyview_bios.h): the platform's widgets, one at a time
// as bios-ui gets them (bd o62.1, o62.2 ...). Until the settings store
// (bd o62.7) a save keeps the changes in RAM only: nothing is written to
// flash here yet.
#include "keyview_bios.h"

#include "bios_widgets.h"

static const bios_widget_t *const widgets[] = {
	&bios_main_widget,
	&bios_time_widget,
	&bios_summary_widget,
	&bios_display_widget,
	&bios_clock_widget,
	&bios_sound_widget,
	&bios_diag_widget,
	&bios_hardware_widget,
	&bios_firmware_widget,
};

static bool save(bios_t *b) {
	(void)b;
	return true; // in use until a restart, not stored yet
}

const bios_config_t keyview_bios = {
	.title = "keyview set-up",
	.widgets = widgets,
	.n = sizeof widgets / sizeof widgets[0],
	.save = save,
	.save_note = "keyview keeps the changes until it restarts: they are not stored yet.",
	.clear_all = true, // only a restart until the settings store (bd o62.7)
};
