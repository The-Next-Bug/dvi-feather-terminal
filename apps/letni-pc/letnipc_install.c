// What letni-pc's firmware puts on the card (letnipc_install.h, bd adn.19).

#include "letnipc_install.h"

#include <string.h>

#include "dvt_macros.h"
#include "pc_disks.h"
#include "scratch.h"

static const char *const files[] = {"BIOS.BIN", "VGABIOS.BIN"};
rom_t letnipc_roms[COUNT(files)];

static const diskimg_t *built_in(const char *name) {
	const diskimg_t *img = pc_disks_list;
	while (strcmp(img->name, name) != 0) {
		++img; // files' are all there: the build puts them in
	}
	return img;
}

void letnipc_roms_init(void) {
	for (unsigned i = 0; i < COUNT(files); ++i) {
		const diskimg_t *img = built_in(files[i]);
		letnipc_roms[i] = (rom_t){"SeaBIOS, this firmware's", img->size, img->crc};
	}
}

// Whether the card's file is the firmware's; buf: the scratch buffer.
static bool current(unsigned i, uint8_t *buf) {
	rom_report_t r;
	return rom_identify_in(drives_dir(), files[i], &letnipc_roms[i], 1, &r, buf) == ROM_OK && r.rom;
}

bool letnipc_is_builtin(const char *name) {
	return diskimg_has(pc_disks_list, pc_disks_count, name);
}

const char *letnipc_replaces(void) {
	uint8_t *buf = scratch_acquire();
	bool others = false;
	for (unsigned i = 0; buf && i < COUNT(files); ++i) {
		others |= rom_there(drives_dir(), files[i]) && !current(i, buf);
	}
	if (buf) {
		scratch_release(buf);
	}
	return others ? "Replace BIOS.BIN, VGABIOS.BIN, BENCH and VIDTEST with this firmware's? Y / N" : NULL;
}

drives_installed_t letnipc_install(uint8_t *buf, drives_step_t step, void *ctx) {
	// The ROMs first, those there too: they belong to the firmware, its
	// patches and its version. One of the user's own has another name.
	unsigned roms = 0, failed = 0;
	for (unsigned i = 0; i < COUNT(files); ++i) {
		if (!current(i, buf)) {
			const bool ok = diskimg_install(built_in(files[i]), true, buf, NULL, NULL) == DISKIMG_WRITTEN;
			roms += ok;
			failed += !ok;
		}
	}
	drives_installed_t done = {0};
	if (!failed) { // or it would try them again
		done = diskimg_install_all(pc_disks_list, pc_disks_count, buf, step, ctx);
	}
	done.roms = roms;
	done.failed += failed;
	return done;
}
