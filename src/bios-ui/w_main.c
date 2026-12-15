// The Main tab's widget (bios_widgets.h): what is running, read only.
#include <stdio.h>

#include "bios_widgets.h"

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

enum { MAIN_FIRMWARE, MAIN_VERSION, MAIN_BOARD };

static const bios_field_t fields[] = {
	{.kind = BIOS_FIELD_INFO, .name = "Firmware", .id = MAIN_FIRMWARE},
	{.kind = BIOS_FIELD_INFO, .name = "Version", .id = MAIN_VERSION},
	{.kind = BIOS_FIELD_INFO, .name = "Board", .id = MAIN_BOARD},
};

static void info(const bios_t *b, const bios_widget_t *w, uint8_t id, char *text, size_t n) {
	(void)w;
	const firmware_id_t *fw = bios_board(b) ? bios_board(b)->firmware : NULL;
	const char *value = !fw ? "?"
		: id == MAIN_FIRMWARE ? fw->name
		: id == MAIN_VERSION ? fw->version
		: fw->board;
	// The ID's texts are NUL-padded, so not always ended.
	snprintf(text, n, "%.*s", (int)(id == MAIN_BOARD ? sizeof fw->board : sizeof fw->version), value);
}

const bios_widget_t bios_main_widget = {
	.title = "System",
	.tab = BIOS_TAB_MAIN,
	.pane = {.fields = fields, .n = COUNT(fields)},
	.info = info,
};
