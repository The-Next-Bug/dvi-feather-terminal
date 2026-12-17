// keyview's demo storage (keyview_storage.h).
#include "keyview_storage.h"

#include <stdio.h>
#include <string.h>

#include "dvt_macros.h"
#include "ff.h"
#include "scratch.h"

void (*keyview_machine_said)(const char *what);

// ---- the drives: the TRS-80's floppies

static const drives_geometry_t blanks[] = {
	DRIVES_DMK_GEOMETRY("40 tracks, 1 side", "40x1", 40, 1),
	DRIVES_DMK_GEOMETRY("40 tracks, 2 sides", "40x2", 40, 2),
	DRIVES_DMK_GEOMETRY("80 tracks, 2 sides", "80x2", 80, 2),
};
static const drives_slot_t drive_slots[] = {
	{"0", DRIVES_TAKES_ANY, .unit = 0},
	{"1", DRIVES_TAKES_ANY, .unit = 1},
	{"2", DRIVES_TAKES_ANY, .unit = 2},
	{"3", DRIVES_TAKES_ANY, .unit = 3, .fixed = true}, // to show the reset
};

const drives_config_t keyview_disks = {
	.dir = KEYVIEW_DIR,
	.ext = "DMK",
	.drives = COUNT(drive_slots),
	.formats = COUNT(blanks),
	.dmk = true,
	.geometry = blanks,
	.slots = drive_slots,
};

// ---- the ROMs: the Model 4's, and a second slot

#define ROM_SIZE 0x3800 // the Model 4's 14 KB

static uint8_t rom[0x4000];
static const rom_t known[] = {
	{"Model 4", ROM_SIZE, 0x1a92d54d},
	{"Model III", ROM_SIZE, 0xbddbf843},
};
static const romslot_t rom_slots[] = {
	{"ROM", "The Model 4's ROM", 0, ROM_SIZE, "MODEL4.ROM", known, COUNT(known), .needed = false},
	{"ALT", "A second ROM", ROM_SIZE, 0x800, NULL, NULL, 0, .off = true},
};
static const romslots_config_t roms = {
	.title = "keyview's demo ROMs",
	.slots = rom_slots,
	.n = COUNT(rom_slots),
	.memory = rom,
	.base = 0,
	.size = sizeof rom,
};

// ---- Install: the TRS-80's DOS disks and ROM copied, the default sets

static const char *const systems[] = {"LDOS", "LSDOS"}; // each a set, its disk in drive 0

static bool builtin(const char *name) {
	for (unsigned i = 0; i < COUNT(systems); ++i) {
		if (strcmp(name, systems[i]) == 0) {
			return true;
		}
	}
	return false;
}

// from/file into to/file through buf (the scratch buffer, which Install
// holds: rom_copy cannot borrow it); 1 copied, 0 kept, -1 failed, -2 not in
// KEYVIEW_FROM.
static int copy(const char *file, bool replace, uint8_t *buf, drives_step_t step, void *ctx) {
	char from[DRIVES_PATH_MAX], to[DRIVES_PATH_MAX];
	snprintf(from, sizeof from, "%s/%s", KEYVIEW_FROM, file);
	snprintf(to, sizeof to, "%s/%s", KEYVIEW_DIR, file);
	FILINFO info;
	if (f_stat(from, &info) != FR_OK) {
		return -2;
	}
	if (!replace && f_stat(to, &info) == FR_OK) {
		return 0;
	}
	FIL in, out;
	if (f_open(&in, from, FA_READ) != FR_OK) {
		return -1;
	}
	bool ok = f_open(&out, to, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK;
	const uint32_t total = (uint32_t)f_size(&in);
	uint32_t done = 0;
	for (UINT got = SCRATCH_SIZE, put; ok && got == SCRATCH_SIZE; done += got) {
		ok = f_read(&in, buf, SCRATCH_SIZE, &got) == FR_OK && f_write(&out, buf, got, &put) == FR_OK && put == got;
		if (step && total) {
			step(ctx, file, done + got, total);
		}
	}
	f_close(&in);
	ok = f_close(&out) == FR_OK && ok;
	if (!ok) {
		f_unlink(to);
	}
	return ok ? 1 : -1;
}

static void count(drives_installed_t *r, int copied) {
	r->written += copied > 0;
	r->kept += copied == 0;
	r->failed += copied == -1;
}

static drives_installed_t install(bool replace, uint8_t *buf, drives_step_t step, void *ctx) {
	drives_installed_t r = {0};
	drives_make_dir();
	for (unsigned i = 0; i < COUNT(systems); ++i) {
		char file[16];
		snprintf(file, sizeof file, "%s.DMK", systems[i]);
		count(&r, copy(file, replace, buf, step, ctx));
	}
	count(&r, copy("MODEL4.ROM", replace, buf, step, ctx));
	// The default sets, each with the Model 4's ROM.
	romslot_choice_t choices[ROMSLOTS_MAX];
	romslots_defaults(choices);
	snprintf(choices[0].file, sizeof choices[0].file, "MODEL4.ROM");
	choices[0].on = true;
	for (unsigned i = 0; i < COUNT(systems); ++i) {
		char images[DRIVES][DRIVES_NAME_MAX + 1] = {{0}};
		strcpy(images[0], systems[i]);
		if (!drives_set_write(systems[i], images) || !romslots_set_write(systems[i], choices)) {
			++r.failed;
		}
	}
	return r;
}

// ---- the machine that is not there

static void reset(void) {
	if (keyview_machine_said) {
		keyview_machine_said("the machine reset (keyview has none: a disk in fixed drive 3 changed)");
	}
}

static void cold_boot(void) {
	if (keyview_machine_said) {
		keyview_machine_said("the machine booted cold (keyview has none: its ROMs changed)");
	}
}

const shell_machine_t keyview_machine = {
	.disks = {
		.drives_title = "keyview's demo drives",
		.disks_title = "The disks in " KEYVIEW_DIR,
		.no_disks = "No disks in " KEYVIEW_DIR ": Install copies the TRS-80's",
		.builtin = builtin,
		.install = install,
	},
	.reset = reset,
	.cold_boot = cold_boot,
	.roms = &roms,
};
