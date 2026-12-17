#include "model4.h"

#include <stdio.h>
#include <string.h>

#include "bios_widgets.h"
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

// The sets Install writes (bd o62.8.3): each DOS in drive 0, the games
// beside LDOS (an LDOS data disk), each with the Model 4's ROM, so picking a
// set on the Storage tab starts the machine as it should.
static const struct {
	const char *set, *drive0, *drive1;
} sets[] = {
	{"LSDOS", "LSDOS", NULL},
	{"LDOS", "LDOS", NULL},
	{"GAMES", "LDOS", "GAMES"},
};

// The sets written, each where it is not on the card yet (or replace).
static void write_sets(bool replace, drives_installed_t *done) {
	romslot_choice_t choices[ROMSLOTS_MAX];
	romslots_defaults(choices);
	snprintf(choices[0].file, sizeof choices[0].file, "MODEL4.ROM");
	choices[0].on = true;
	for (unsigned i = 0; i < sizeof sets / sizeof sets[0]; ++i) {
		char images[DRIVES][DRIVES_NAME_MAX + 1] = {{0}};
		if (!replace && drives_set_read(sets[i].set, images)) {
			continue;
		}
		memset(images, 0, sizeof images);
		strcpy(images[0], sets[i].drive0);
		if (sets[i].drive1) {
			strcpy(images[1], sets[i].drive1);
		}
		if (!drives_set_write(sets[i].set, images) || !romslots_set_write(sets[i].set, choices)) {
			++done->failed;
		}
	}
}

static drives_installed_t install(bool replace, uint8_t *buf, drives_step_t step, void *ctx) {
	drives_installed_t done = diskimg_install_all(trs80_disks_list, trs80_disks_count, replace, buf, step, ctx);
	write_sets(replace, &done);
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

static const settings_field_t serial_field = {"Serial port", 2, {MODEL4_SERIAL_RS232, MODEL4_SERIAL_PRINTER},
	{"RS-232 (ports E8-EB)", "printer: IPP via Zimodem"}, SETTINGS_PAGE_NONE};
// Only the Serial port is left in the old record (MODEL4_SERIAL); its other
// entries are never read.
const optionpanel_field_t model4_fields[MODEL4_SETTINGS] = {
	[MODEL4_SERIAL] = {&serial_field, 0},
};

void model4_settings_check(void) {
	if (!optionpanel_offered(&model4_fields[MODEL4_SERIAL], model4_settings[MODEL4_SERIAL])) {
		model4_settings[MODEL4_SERIAL] = MODEL4_SERIAL_RS232;
	}
}

uint8_t model4_display(uint8_t display) {
	return display == SETTINGS_DISPLAY_720X400 ? SETTINGS_DISPLAY_720X480 : display;
}

bool model4_status_shown(unsigned h, unsigned row_h) {
	return bios_display.status_line && trs80_picture_status(h, row_h);
}

static const model4_io_t *io; // model4_start's

void model4_apply(unsigned h, unsigned row_h) {
	const bool printer = model4_settings[MODEL4_SERIAL] == MODEL4_SERIAL_PRINTER;
	trs80_set_serial(io && !printer ? io->serial : NULL);
	trs80_set_printer(io && printer ? io->printer : NULL);
	const uint8_t mhz = model4_bios_values.speed;
	trs80_set_speed(mhz == MODEL4_SPEED_OWN ? TRS80_SPEED_OWN : mhz == MODEL4_SPEED_FREE ? TRS80_SPEED_FREE
		: mhz == 2 ? TRS80_SLOW_KHZ : mhz == 4 ? TRS80_FAST_KHZ : mhz * 1000u);
	trs80_picture_look(&(trs80_picture_look_t){
		.color = palette_hue_color(bios_display.colors),
		.bottom = (uint16_t)(model4_status_shown(h, row_h) ? row_h : 0),
		.stretch = model4_bios_values.picture != 0,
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
