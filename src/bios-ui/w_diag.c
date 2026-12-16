// The Diagnostics widget (bd o62.2.4): the USB host's log on the card, the
// board's for every firmware (the store's DIAG section, 8005h). The status
// line's debug lines are the Display widget's Status line.
#include "bios_widgets.h"
#include "machine_tag.h"
#include "settings.h"

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

bios_diag_t bios_diag;
static bios_diag_t opened;

static const bios_choice_t logs = {2, {SETTINGS_USB_LOG_OFF, SETTINGS_USB_LOG_SD}, {"off", "SD card USBLOG.TXT"}};

#define AT(m) ((uint16_t)offsetof(bios_diag_t, m))

static const bios_field_t fields[] = {
	{.kind = BIOS_FIELD_CHOICE, .name = "USB log", .offset = AT(usb_log), .key = BIOS_DIAG_USB_LOG,
		.flags = BIOS_LIVE, .choice = &logs,
		.help = "The USB host's events appended to USBLOG.TXT on the SD card, for a device that will not "
			"work. Turn it off when done: it writes the card all the time."},
};

void bios_diag_defaults(bios_diag_t *g) {
	*g = (bios_diag_t){.usb_log = SETTINGS_USB_LOG_OFF};
}

static void defaults(void *work) {
	bios_diag_defaults(work);
}

static void apply(bios_t *b, const bios_widget_t *w) {
	(void)w;
	const bios_board_t *board = bios_board(b);
	if (board && board->usb_log) {
		board->usb_log(bios_diag.usb_log != SETTINGS_USB_LOG_OFF);
	}
}
const bios_widget_t bios_diag_widget = {
	.title = "Diagnostics",
	.tab = BIOS_TAB_DIAG,
	.pane = {.fields = fields, .n = COUNT(fields)},
	.section = SETTINGS_SECTION_DIAG,
	.work = &bios_diag,
	.opened = &opened,
	.size = sizeof bios_diag,
	.defaults = defaults,
	.apply = apply,
};
