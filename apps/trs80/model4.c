#include "model4.h"

#include <stdio.h>

#include "palette.h"
#include "romslots.h"
#include "trs80.h"
#include "trs80_disks.h"
#include "trs80_picture.h"

static uint8_t rom[TRS80_ROM_SIZE];

static const rom_t known[] = {
	{"Model 4", TRS80_ROM_SIZE, 0x1a92d54d},
	{"Model III", TRS80_ROM_SIZE, 0xbddbf843},
};
static const romslot_t rom_slots[] = {
	{"ROM", "The Model 4's ROM", 0, TRS80_ROM_SIZE, "MODEL4.ROM", known, sizeof known / sizeof known[0], .needed = true},
};
static const romslots_config_t roms = {
	.title = "The TRS-80's ROM",
	.slots = rom_slots,
	.n = sizeof rom_slots / sizeof rom_slots[0],
	.memory = rom,
	.base = 0,
	.size = sizeof rom,
};

// Its floppies: DMK images, which tools/trs80disk.py makes of other ones.
static const drives_geometry_t blanks[] = {
	DRIVES_DMK_GEOMETRY("40 tracks, 1 side", "40x1", 40, 1),
	DRIVES_DMK_GEOMETRY("40 tracks, 2 sides", "40x2", 40, 2),
	DRIVES_DMK_GEOMETRY("80 tracks, 2 sides", "80x2", 80, 2),
};
static const drives_slot_t drive_slots[] = { // the controller's numbers
	{"0", DRIVES_TAKES_ANY, .unit = 0, .image = "LSDOS"},
	{"1", DRIVES_TAKES_ANY, .unit = 1},
	{"2", DRIVES_TAKES_ANY, .unit = 2},
	{"3", DRIVES_TAKES_ANY, .unit = 3},
};

static bool is_builtin(const char *name) {
	return diskimg_has(trs80_disks_list, trs80_disks_count, name);
}

static drives_installed_t install(bool replace, uint8_t *buf, drives_step_t step, void *ctx) {
	const drives_installed_t done = diskimg_install_all(trs80_disks_list, trs80_disks_count, replace, buf, step, ctx);
	if (drives_mount_defaults()) {
		drives_save_config();
	}
	return done;
}

const drives_config_t model4_disks = {
	.dir = "/TRS80",
	.ext = "DMK",
	.drives = sizeof drive_slots / sizeof drive_slots[0],
	.formats = sizeof blanks / sizeof blanks[0],
	.dmk = true,
	.geometry = blanks,
	.slots = drive_slots,
};

// ---- the settings

uint8_t model4_settings[MODEL4_SETTINGS] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};

static const settings_field_t picture_field = {"Picture", 2, {1, 0}, {"stretched", "as on its tube"}, SETTINGS_PAGE_NONE};
static const settings_field_t speed_field = {"Z80 speed", 6, {MODEL4_SPEED_OWN, 2, 4, 8, 12, MODEL4_SPEED_FREE},
	{"the program's choice, 2 or 4 MHz", "2 MHz", "4 MHz", "8 MHz", "12 MHz", "free running: may not work correctly"},
	SETTINGS_PAGE_NONE};
static const settings_field_t serial_field = {"Serial port", 2, {MODEL4_SERIAL_RS232, MODEL4_SERIAL_PRINTER},
	{"RS-232 (ports E8-EB)", "printer: IPP via Zimodem"}, SETTINGS_PAGE_NONE};
#define TERMINALS(member) &settings_fields[offsetof(settings_t, member)]

const optionpanel_field_t model4_fields[MODEL4_SETTINGS] = {
	[MODEL4_DISPLAY] = {TERMINALS(display), .without = 1u << SETTINGS_DISPLAY_720X400},
	[MODEL4_STRETCH] = {&picture_field, 0},
	[MODEL4_COLORS] = {TERMINALS(colors), 0},
	[MODEL4_STATUS] = {TERMINALS(status_line),
		.without = 1u << SETTINGS_STATUS_DEBUG_USB | 1u << SETTINGS_STATUS_DEBUG_SERIAL},
	[MODEL4_SPEED] = {&speed_field, 0},
	[MODEL4_BLANK] = {TERMINALS(blank_after), 0},
	[MODEL4_SERIAL] = {&serial_field, 0},
};

static bool is_choice(unsigned field, uint8_t value) {
	return optionpanel_offered(&model4_fields[field], value);
}

void model4_settings_check(const settings_t *terminal) {
	const uint8_t defaults[MODEL4_SETTINGS] = {
		[MODEL4_DISPLAY] = terminal->display == SETTINGS_DISPLAY_720X400 ? SETTINGS_DISPLAY_720X480 : terminal->display,
		[MODEL4_STRETCH] = 1, [MODEL4_COLORS] = terminal->colors,
		[MODEL4_STATUS] = 1, [MODEL4_SPEED] = MODEL4_SPEED_OWN, [MODEL4_BLANK] = terminal->blank_after,
		[MODEL4_SERIAL] = MODEL4_SERIAL_RS232,
	};
	for (unsigned i = 0; i < MODEL4_SETTINGS; ++i) {
		if (!is_choice(i, model4_settings[i])) {
			model4_settings[i] = is_choice(i, defaults[i]) ? defaults[i] : model4_fields[i].field->values[0];
		}
	}
}

bool model4_status_shown(unsigned h, unsigned row_h) {
	return model4_settings[MODEL4_STATUS] && trs80_picture_status(h, row_h);
}

static const model4_io_t *io; // model4_start's

void model4_apply(unsigned h, unsigned row_h) {
	const bool printer = model4_settings[MODEL4_SERIAL] == MODEL4_SERIAL_PRINTER;
	trs80_set_serial(io && !printer ? io->serial : NULL);
	trs80_set_printer(io && printer ? io->printer : NULL);
	const uint8_t mhz = model4_settings[MODEL4_SPEED];
	trs80_set_speed(mhz == MODEL4_SPEED_OWN ? TRS80_SPEED_OWN : mhz == MODEL4_SPEED_FREE ? TRS80_SPEED_FREE
		: mhz == 2 ? TRS80_SLOW_KHZ : mhz == 4 ? TRS80_FAST_KHZ : mhz * 1000u);
	trs80_picture_look(&(trs80_picture_look_t){
		.color = palette_hue_color(model4_settings[MODEL4_COLORS]),
		.bottom = (uint16_t)(model4_status_shown(h, row_h) ? row_h : 0),
		.stretch = model4_settings[MODEL4_STRETCH] != 0,
	});
}

// ---- the machine

void model4_start(uint64_t (*clock_us)(void), uint8_t *ram, unsigned ram_kb, const model4_io_t *board) {
	io = board;
	trs80_start(&(trs80_config_t){.clock_us = clock_us, .rom = rom, .ram = ram, .ram_kb = ram_kb});
}

void model4_status(char *text, size_t n) {
	const rom_report_t *r = &romslots_state(0)->report;
	const uint32_t khz = trs80_khz();
	char speed[20] = "free running";
	if (khz) {
		snprintf(speed, sizeof speed, "%lu MHz", (unsigned long)((khz + 500) / 1000));
	}
	snprintf(text, n, "%s (%s)  %s  %s", r->rom ? r->rom->name : "ROM not known", r->file,
		trs80_video().cols80 ? "80x24" : "64x16", speed);
}

const shell_machine_t model4_machine = {
	.disks = {
		.drives_title = "The TRS-80's drives",
		.disks_title = "The TRS-80's disks",
		.no_disks = "No disks in /TRS80 yet: I installs LDOS, LS-DOS, games and the ROMs",
		.applied = "Done: Esc goes back to the machine, or W in the menu boots from drive 0",
		.builtin = is_builtin,
		.install = install,
	},
	.reset = trs80_reset,
	.cold_boot = trs80_cold_boot,
	.roms = &roms,
	.hot_keys = true,
};
