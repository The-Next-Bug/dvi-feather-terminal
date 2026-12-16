// keyview's set-up (keyview_bios.h): the platform's widgets, one at a time
// as bios-ui gets them (bd o62.1, o62.2 ...), saved in the settings store
// (bios_store.h, bd o62.7.2) with keyview's own section, empty for now.
#include "keyview_bios.h"

#include "bios_store.h"
#include "bios_widgets.h"
#include "dvt_macros.h"
#include "machine_tag.h"
#include "w_storage.h"

static const bios_widget_t *const widgets[] = {
	&bios_main_widget,
	&bios_time_widget,
	&bios_summary_widget,
	&bios_display_widget,
	&bios_clock_widget,
	&bios_sound_widget,
	&bios_storage_widget, // its demo drives and ROMs (keyview_storage.h)
	&bios_diag_widget,
	&bios_hardware_widget,
	&bios_firmware_widget,
};

static bios_store_t store;
static const settings_slots_t *slots; // where they are kept; NULL: not loaded, nowhere to save

static bool save(bios_t *b) {
	(void)b;
	return slots && bios_store_save(&store, slots);
}

const bios_config_t keyview_bios = {
	.title = "keyview set-up",
	.widgets = widgets,
	.n = COUNT(widgets),
	.save = save,
	.clear_all = true, // only a restart until the settings store is every firmware's (bd o62.7)
	.machine = MACHINE_TAG_KEYVIEW,
};

bool keyview_bios_load(const settings_slots_t *where) {
	slots = where;
	bios_store_init(&store, &keyview_bios);
	return bios_store_load(&store, slots);
}
