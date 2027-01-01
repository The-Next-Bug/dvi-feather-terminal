#include "model4.h"

#include <stdio.h>
#include <string.h>

#include "bios_widgets.h"
#include "palette.h"
#include "romslots.h"
#include "trs80.h"
#include "trs80_disks.h"
#include "trs80_format.h"
#include "trs80_picture.h"
#include "xferfile.h"

static uint8_t rom[TRS80_ROM_SIZE];

static const rom_t known[] = {
	{"Model 4", TRS80_ROM_SIZE, 0x1a92d54d},
	{"Model 4 Gen 2", TRS80_ROM_SIZE, 0x667d8bf8},
	{"XDROM 3.33", TRS80_ROM_SIZE, 0xed6fc8a0},
	{"XROM 3.33", TRS80_ROM_SIZE, 0x4b49b8e5},
	{"XDROM Diagnostic", TRS80_ROM_SIZE, 0xdd751444},
	{"Model III", TRS80_ROM_SIZE, 0xbddbf843},
	{"Adrian Black 4P Diagnostic", TRS80_ROM_SIZE, 0x6818622b},
};
static const romslot_t rom_slots[] = {
	{"ROM", "The Model 4's ROM", 0, TRS80_ROM_SIZE, "MODEL4.ROM", known, sizeof known / sizeof known[0], .needed = true},
};
static const romslots_config_t roms = {
	.slots = rom_slots,
	.n = sizeof rom_slots / sizeof rom_slots[0],
	.memory = rom,
	.base = 0,
	.size = sizeof rom,
};

// Its floppies: DMK images, which tools/trs80disk.py makes of other ones. Its
// hard disks (bd k3o.20): .HDV files, as FreHD, xtrs and sdltrs have them; the
// sizes are whole drives of LDOS and LS-DOS, 203 cylinders of 8 heads at most.
#define KIND_HD 1
enum { HD_5 = 4, HD_10, HD_13, HD_ANY };
#define HARD_DISKS (DRIVES_TAKES(HD_5) | DRIVES_TAKES(HD_10) | DRIVES_TAKES(HD_13) | DRIVES_TAKES(HD_ANY))
static const drives_geometry_t blanks[] = {
	DRIVES_DMK_GEOMETRY("40 tracks, 1 side", "40x1", 40, 1),
	DRIVES_DMK_GEOMETRY("40 tracks, 2 sides", "40x2", 40, 2),
	DRIVES_DMK_GEOMETRY("80 tracks, 2 sides", "80x2", 80, 2),
	[HD_5 - 1] = DRIVES_HDV_GEOMETRY("5 MB hard disk", "5MB", 153, 4, KIND_HD),
	[HD_10 - 1] = DRIVES_HDV_GEOMETRY("10 MB hard disk", "10MB", 153, 8, KIND_HD),
	[HD_13 - 1] = DRIVES_HDV_GEOMETRY("13 MB hard disk", "13MB", 203, 8, KIND_HD),
	[HD_ANY - 1] = DRIVES_HDV_ANY("hard disk", "HD", KIND_HD),
};
// The controllers' numbers; the labels are the systems' drive numbers, which
// the built-in disks give the hard disks 0 to 3 too.
static const drives_slot_t drive_slots[] = {
	{"0", DRIVES_TAKES_DMK, .unit = 0, .image = "LSDOS"},
	{"1", DRIVES_TAKES_DMK, .unit = 1},
	{"2", DRIVES_TAKES_DMK, .unit = 2},
	{"3", DRIVES_TAKES_DMK, .unit = 3},
	{"4", HARD_DISKS, .unit = TRS80_HARD_UNIT, .what = "hard"},
	{"5", HARD_DISKS, .unit = TRS80_HARD_UNIT + 1, .what = "hard"},
	{"6", HARD_DISKS, .unit = TRS80_HARD_UNIT + 2, .what = "hard"},
	{"7", HARD_DISKS, .unit = TRS80_HARD_UNIT + 3, .what = "hard"},
};

static bool is_builtin(const char *name) {
	return diskimg_has(trs80_disks_list, trs80_disks_count, name);
}

// The sets Install writes (bd o62.8.3): each DOS in drive 0, the games
// beside LDOS (an LDOS data disk), each with the second generation of the
// Model 4's ROM, so picking a set on the Storage tab starts the machine as it
// should. The slot's own default stays MODEL4.ROM: a card of an earlier
// version may have no other.
#define SETS_ROM "MODEL4G2.ROM"
static const struct {
	const char *set, *drive0, *drive1;
} sets[] = {
	{"LSDOS", "LSDOS", NULL},
	{"LDOS", "LDOS", NULL},
	{"GAMES", "LDOS", "GAMES"},
	{"LSGAMES", "LSDOS", "LSGAMES"},
	{"LSUTIL", "LSDOS", "LSUTIL"},
	{"LDUTIL", "LDOS", "LDUTIL"},
};

// The sets written, each where it is not on the card yet.
static void write_sets(drives_installed_t *done) {
	romslot_choice_t choices[ROMSLOTS_MAX];
	romslots_defaults(choices);
	snprintf(choices[0].file, sizeof choices[0].file, "%s", SETS_ROM);
	choices[0].on = true;
	for (unsigned i = 0; i < sizeof sets / sizeof sets[0]; ++i) {
		char images[DRIVES][DRIVES_NAME_MAX + 1] = {{0}};
		if (drives_set_read(sets[i].set, images)) {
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

// With LSDOS put into an empty drive 0, the set LSDOS is in use: its ROM too
// (an earlier version's set names another), unless one was picked before.
static bool use_set_rom(void) {
	romslot_choice_t choices[ROMSLOTS_MAX];
	romslots_read(choices);
	if (strcmp(choices[0].file, rom_slots[0].file) != 0 || !romslots_set_read(sets[0].set, choices)) {
		return true;
	}
	return romslots_write(choices);
}

static drives_installed_t install(uint8_t *buf, drives_step_t step, void *ctx) {
	drives_installed_t done = diskimg_install_all(trs80_disks_list, trs80_disks_count, buf, step, ctx);
	write_sets(&done);
	if (drives_mount_defaults()) {
		drives_save_config();
		if (!done.failed && !use_set_rom()) {
			++done.failed;
		}
	}
	return done;
}

const drives_config_t model4_disks = {
	.dir = "/TRS80",
	.ext = "DMK",
	.more = {{"HDV", KIND_HD}},
	.drives = sizeof drive_slots / sizeof drive_slots[0],
	.formats = sizeof blanks / sizeof blanks[0],
	.dmk = true,
	.geometry = blanks,
	.slots = drive_slots,
	.fresh = trs80_format_fresh,
};

// ---- the settings

uint8_t model4_display(uint8_t display) {
	return display == SETTINGS_DISPLAY_720X400 ? SETTINGS_DISPLAY_720X480 : display;
}

bool model4_status_shown(unsigned h, unsigned row_h) {
	return bios_display.status_line && trs80_picture_status(h, row_h);
}

static const model4_io_t *io; // model4_start's

bool model4_printing(void) {
	return bios_serial.mode == SETTINGS_LINE_MODEM &&
		(bios_serial.use == MODEL4_USE_PRINTER || bios_serial.use == MODEL4_USE_BOTH);
}

bool model4_rs232(void) {
	return !model4_printing() || bios_serial.use == MODEL4_USE_BOTH;
}

void model4_apply(unsigned h, unsigned row_h) {
	trs80_set_serial(io && model4_rs232() ? io->serial : NULL);
	trs80_set_printer(io && model4_printing() ? io->printer : NULL);
	const uint8_t mhz = model4_bios_values.speed;
	trs80_set_speed(mhz == MODEL4_SPEED_OWN ? TRS80_SPEED_OWN : mhz == MODEL4_SPEED_FREE ? TRS80_SPEED_FREE
		: mhz == 2 ? TRS80_SLOW_KHZ : mhz == 4 ? TRS80_FAST_KHZ : mhz * 1000u);
	trs80_set_tape_sound(model4_bios_values.tape != 0);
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

void model4_rom_text(char *text, size_t n) {
	const rom_report_t *r = &romslots_state(0)->report;
	snprintf(text, n, "%s (%s)", r->rom ? r->rom->name : "ROM not known", r->file);
}

void model4_mode_text(char *text, size_t n) {
	const uint32_t khz = trs80_khz();
	char speed[20] = "free running";
	if (khz) {
		snprintf(speed, sizeof speed, "%lu MHz", (unsigned long)((khz + 500) / 1000));
	}
	snprintf(text, n, "%s  %s", trs80_video().cols80 ? "80x24" : "64x16", speed);
}

const shell_machine_t model4_machine = {
	.closing = xfer_reset, // FreHD's commands' file
	.disks = {
		.builtin = is_builtin,
		.install = install,
	},
	.reset = trs80_reset,
	.cold_boot = trs80_cold_boot,
	.roms = &roms,
	.hot_keys = true,
};
