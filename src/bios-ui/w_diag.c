// The Diagnostics widget (bios_widgets.h, bd o62.2.4): what the status line
// shows instead of the firmware's own (core 1's timing, the USB host's
// events, the serial line's counts) and the USB host's log on the card, the
// board's for every firmware (the store's DIAG section, 8005h). A debug
// status line wins over the Display widget's shown or hidden.
#include "bios_widgets.h"
#include "machine_tag.h"
#include "settings.h"

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

bios_diag_t bios_diag;
static bios_diag_t opened;

static const bios_choice_t debugs = {4,
	{0, SETTINGS_STATUS_DEBUG, SETTINGS_STATUS_DEBUG_USB, SETTINGS_STATUS_DEBUG_SERIAL},
	{"off", "timing", "USB", "serial"}};
static const bios_choice_t logs = {2, {SETTINGS_USB_LOG_OFF, SETTINGS_USB_LOG_SD}, {"off", "SD card USBLOG.TXT"}};

#define AT(m) ((uint16_t)offsetof(bios_diag_t, m))

static const bios_field_t fields[] = {
	{.kind = BIOS_FIELD_CHOICE, .name = "Status line debug", .offset = AT(status_debug), .key = BIOS_DIAG_STATUS,
		.flags = BIOS_LIVE, .choice = &debugs,
		.help = "The status line shows how the board runs instead: timing (core 1's video, late lines, the "
			"main loop), the USB host's last events, or the serial line's rates, buffer and errors."},
	{.kind = BIOS_FIELD_CHOICE, .name = "USB log", .offset = AT(usb_log), .key = BIOS_DIAG_USB_LOG,
		.flags = BIOS_LIVE, .choice = &logs,
		.help = "The USB host's events appended to USBLOG.TXT on the SD card, for a device that will not "
			"work. Turn it off when done: it writes the card all the time."},
};

void bios_diag_defaults(bios_diag_t *g) {
	*g = (bios_diag_t){.status_debug = 0, .usb_log = SETTINGS_USB_LOG_OFF};
}

uint8_t bios_status_line(const bios_display_t *d, const bios_diag_t *g) {
	return g->status_debug ? g->status_debug : d->status_line ? 1 : 0;
}

static void defaults(void *work) {
	bios_diag_defaults(work);
}

static void apply(bios_t *b, const bios_widget_t *w) {
	(void)w;
	const bios_board_t *board = bios_board(b);
	if (!board) {
		return;
	}
	if (board->status_debug) {
		board->status_debug(bios_diag.status_debug);
	}
	if (board->usb_log) {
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
