#include "model4.h"

#include <stdio.h>

#include "romslots.h"
#include "trs80.h"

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

const drives_config_t model4_disks = {
	.dir = "/TRS80",
	.ext = "DSK",
};

void model4_start(uint64_t (*clock_us)(void), uint8_t *ram, unsigned ram_kb) {
	trs80_start(&(trs80_config_t){.clock_us = clock_us, .rom = rom, .ram = ram, .ram_kb = ram_kb});
}

void model4_status(char *text, size_t n) {
	const rom_report_t *r = &romslots_state(0)->report;
	snprintf(text, n, "%s (%s)  %s  %lu MHz", r->rom ? r->rom->name : "ROM not known", r->file,
		trs80_video().cols80 ? "80x24" : "64x16", (unsigned long)((trs80_khz() + 500) / 1000));
}

const shell_machine_t model4_machine = {
	.disks = {
		.drives_title = "The TRS-80's drives",
		.disks_title = "The TRS-80's disks",
		.no_disks = "No disks in /TRS80 yet",
	},
	.reset = trs80_reset,
	.cold_boot = trs80_cold_boot,
	.roms = &roms,
	.hot_keys = true,
};
