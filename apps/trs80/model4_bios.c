// The TRS-80's set-up (model4.h, bd o62.8.1, o62.8.2, o62.8.4): the
// platform's widgets, the Line with the machine's two uses of the board's
// serial line (the RS-232 port or the printer, its key in the TRS80_M4
// section), and its own, the Model 4 on the Machine tab: the picture's size,
// the Z80's speed and the tape's sound, kept in the settings store's TRS80_M4 section, its
// keyboard page (model4_keys.c), and its reset and cold boot. Portable: the harness runs the same.
#include "model4.h"

#include "bios_store.h"
#include "bios_widgets.h"
#include "dvt_macros.h"
#include "machine_tag.h"
#include "w_storage.h"

model4_bios_t model4_bios_values;
static model4_bios_t opened;
void (*model4_bios_changed)(void);

enum { ACTION_KEYBOARD, ACTION_RESET, ACTION_COLD_BOOT };

static const bios_choice_t pictures = {2, {1, 0}, {"stretched", "as on its tube"}};
static const bios_choice_t speeds = {6, {MODEL4_SPEED_OWN, 2, 4, 8, 12, MODEL4_SPEED_FREE},
	{"the program's", "2 MHz", "4 MHz", "8 MHz", "12 MHz", "free running"}};
static const bios_choice_t tapes = {2, {1, 0}, {"heard", "silent"}};

#define AT(m) BIOS_AT(model4_bios_t, m)

static const bios_field_t fields[] = {
	{.kind = BIOS_FIELD_CHOICE, .name = "Picture", .offset = AT(picture), .key = MODEL4_BIOS_PICTURE,
		.flags = BIOS_LIVE, .choice = &pictures,
		.help = "Stretched fills the screen; as on its tube keeps the Model 4's own shape, with borders."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Z80 speed", .offset = AT(speed), .key = MODEL4_BIOS_SPEED,
		.flags = BIOS_LIVE, .choice = &speeds,
		.help = "The program's choice is the real machine's: 2 MHz, or 4 MHz when it asks for it. "
			"Free running is as fast as the board goes, and may not work correctly."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Tape sound", .offset = AT(tape), .key = MODEL4_BIOS_TAPE,
		.flags = BIOS_LIVE, .choice = &tapes,
		.help = "Silent mutes the cassette port only while the tape's motor is on, as CSAVE has it. With "
			"the motor off, as games play through it, it is always heard."},
	{.kind = BIOS_FIELD_ACTION, .name = "Keyboard page", .id = ACTION_KEYBOARD,
		.help = "The Model 4's keyboard, its keys lit as the machine sees them, to try what a key here "
			"types there. F12 or Pause comes back here."},
	{.kind = BIOS_FIELD_ACTION, .name = "Reset the machine", .id = ACTION_RESET,
		.help = "The reset button, when set-up closes (F11 does it without set-up)."},
	{.kind = BIOS_FIELD_ACTION, .name = "Cold boot", .id = ACTION_COLD_BOOT,
		.help = "The machine as from power-on, its ROM loaded again, when set-up closes."},
};

void model4_bios_defaults(model4_bios_t *m) {
	*m = (model4_bios_t){.picture = 1, .speed = MODEL4_SPEED_OWN, .tape = 1};
}

static void defaults(void *work) {
	model4_bios_defaults(work);
}

static void apply(bios_t *b, const bios_widget_t *w) {
	(void)b;
	(void)w;
	if (model4_bios_changed) {
		model4_bios_changed();
	}
}

static void action(bios_t *b, const bios_widget_t *w, uint8_t id) {
	(void)w;
	if (id == ACTION_KEYBOARD) {
		bios_page(b); // model4_keys_page, shown by the shell
		return;
	}
	bios_after(b, id == ACTION_COLD_BOOT ? BIOS_AFTER_COLD_BOOT : BIOS_AFTER_RESET);
	bios_message(b, id == ACTION_COLD_BOOT ? "Done: the machine boots cold when set-up closes."
		: "Done: the machine resets when set-up closes.");
}

static const bios_widget_t machine_widget = {
	.title = "TRS-80 Model 4",
	.tab = BIOS_TAB_MACHINE,
	.pane = {.fields = fields, .n = COUNT(fields)},
	.section = SETTINGS_SECTION_MACHINE(MACHINE_TAG_TRS80_M4),
	.work = &model4_bios_values,
	.opened = &opened,
	.size = sizeof model4_bios_values,
	.defaults = defaults,
	.apply = apply,
	.action = action,
};

// ---- the line's uses (bios_widgets.h's line_use_t), MODEL4_USE_*

static const line_use_t uses[] = {
	[MODEL4_USE_RS232] = {.name = "RS-232 (ports E8h-EBh)", .needs = LINE_BYTES,
		.sees = "The RS-232 board (ports E8h-EBh), at the rate above until a program sets its own. No printer."},
	[MODEL4_USE_PRINTER] = {.name = "printer (port F8h)", .needs = LINE_PRINT,
		.sees = "The printer port (F8h), printed through the modem's AT+PRINT to the target below. No RS-232."},
	[MODEL4_USE_BOTH] = {.name = "RS-232 and printer", .needs = LINE_BYTES | LINE_PRINT,
		.sees = "Both ports, on the one modem. A connection waits while a job prints, then goes on."},
};

static const bios_line_uses_t line = {.uses = uses, .n = COUNT(uses), .key = MODEL4_BIOS_USE};

// ---- the config

static const bios_widget_t *const widgets[] = {
	BIOS_PLATFORM_WIDGETS,
	&bios_line_widget,    // the board's serial line, with the uses above
	&bios_storage_widget, // its drives and ROM (the shell's card)
	&machine_widget,
};

const bios_config_t model4_bios = {
	.title = "TRS-80 set-up",
	.widgets = widgets,
	.n = COUNT(widgets),
	.save = bios_store_bound_save,
	.clear_all = true,
	.machine = MACHINE_TAG_TRS80_M4,
	.display_without = 1u << SETTINGS_DISPLAY_720X400, // too low for its 80x24
	.line = &line,
};
