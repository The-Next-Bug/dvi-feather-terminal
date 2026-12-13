#include "model4.h"

#include <stdio.h>

#include "palette.h"
#include "romslots.h"
#include "trs80.h"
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

const drives_config_t model4_disks = {
	.dir = "/TRS80",
	.ext = "DSK",
};

// ---- the settings

uint8_t model4_settings[MODEL4_SETTINGS] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};

const settings_field_t model4_fields[MODEL4_SETTINGS] = {
	[MODEL4_DISPLAY] = {"Display", 5, {SETTINGS_DISPLAY_1024, SETTINGS_DISPLAY_800, SETTINGS_DISPLAY_640X480,
		SETTINGS_DISPLAY_720X480, SETTINGS_DISPLAY_720X576},
		{"1024x600", "800x600", "640x480", "720x480", "720x576"}, SETTINGS_PAGE_NONE},
	[MODEL4_STRETCH] = {"Picture", 2, {1, 0}, {"stretched", "as on its tube"}, SETTINGS_PAGE_NONE},
	[MODEL4_COLORS] = {"Colors", 4, {PALETTE_HUE_WHITE, PALETTE_HUE_GREEN, PALETTE_HUE_AMBER, PALETTE_HUE_BLUE},
		{"white", "green", "amber", "blue"}, SETTINGS_PAGE_NONE},
	[MODEL4_STATUS] = {"Status line", 3, {1, 0, SETTINGS_STATUS_DEBUG}, {"shown", "hidden", "debug"},
		SETTINGS_PAGE_NONE},
	[MODEL4_SPEED] = {"Z80 speed", 6, {MODEL4_SPEED_OWN, 2, 4, 8, 12, MODEL4_SPEED_FREE},
		{"the program's choice, 2 or 4 MHz", "2 MHz", "4 MHz", "8 MHz", "12 MHz",
		"free running: may not work correctly"},
		SETTINGS_PAGE_NONE},
	[MODEL4_BLANK] = {"Blank after", 6, {0, 1, 5, 10, 30, 60},
		{"never", "1 min", "5 min", "10 min", "30 min", "60 min"}, SETTINGS_PAGE_NONE},
};

static bool is_choice(unsigned field, uint8_t value) {
	const settings_field_t *f = &model4_fields[field];
	for (unsigned i = 0; i < f->n_choices; ++i) {
		if (f->values[i] == value) {
			return true;
		}
	}
	return false;
}

void model4_settings_check(const settings_t *terminal) {
	const uint8_t defaults[MODEL4_SETTINGS] = {
		[MODEL4_DISPLAY] = terminal->display == SETTINGS_DISPLAY_720X400 ? SETTINGS_DISPLAY_720X480 : terminal->display,
		[MODEL4_STRETCH] = 1, [MODEL4_COLORS] = terminal->colors,
		[MODEL4_STATUS] = 1, [MODEL4_SPEED] = MODEL4_SPEED_OWN, [MODEL4_BLANK] = terminal->blank_after,
	};
	for (unsigned i = 0; i < MODEL4_SETTINGS; ++i) {
		if (!is_choice(i, model4_settings[i])) {
			model4_settings[i] = is_choice(i, defaults[i]) ? defaults[i] : model4_fields[i].values[0];
		}
	}
}

bool model4_status_shown(unsigned h, unsigned row_h) {
	return model4_settings[MODEL4_STATUS] && trs80_picture_status(h, row_h);
}

void model4_apply(unsigned h, unsigned row_h) {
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

void model4_start(uint64_t (*clock_us)(void), uint8_t *ram, unsigned ram_kb) {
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
		.no_disks = "No disks in /TRS80 yet",
	},
	.reset = trs80_reset,
	.cold_boot = trs80_cold_boot,
	.roms = &roms,
	.hot_keys = true,
};
