#include "cpminstall.h"

#include <assert.h>
#include <string.h>

#include "cpmdisks.h"
#include "diskimg.h"
#include "lz.h"
#include "scratch.h"

static_assert(LZ_WORK <= SCRATCH_SIZE, "the LZ work area is the scratch buffer");

// Starter sets for the Drives panel (bd f8w.6), one per system on the
// built-in disks. Written only when missing: once there, a set is the
// user's to change or remove, even when the disks are replaced.
// WS4 (bd 6on): CP/M 3 with WordStar on C:, whose patched WS.OVR keeps
// its temporary files on H: (ws4_patch.py): the RAM disk where there is
// one, else WSTEMP, a blank 4 MB disk made here when missing.
#define WS4_TEMP "WSTEMP"

static const struct {
	const char *name;
	const char *a, *b, *c;
	bool temp_h; // H: the RAM disk or WS4_TEMP
} starter_sets[] = {
	{"CPM22", "CPM22", "Z80TESTS", NULL, false},
	{"CPM3", "CPM31", "CPM32", NULL, false},
	{"MPM", "MPM1", "MPM2", NULL, false},
	{"WS4", "CPM31", "CPM32", "WS4", true},
};

typedef struct {
	uint8_t *buf;
	drives_step_t step;
	void *ctx;
	const char *name; // the disk being written
	drives_installed_t done;
} install_t;

static void progress(void *ctx, uint32_t done, uint32_t total) {
	install_t *in = ctx;
	if (in->step) {
		in->step(in->ctx, in->name, done, total);
	}
}

bool cpm_is_builtin(const char *name) {
	for (unsigned i = 0; i < diskimg_count; ++i) {
		if (strcmp(diskimg_list[i].name, name) == 0) {
			return true;
		}
	}
	return false;
}

static void install_disk(install_t *in, const diskimg_t *img, bool replace) {
	// A mounted image is closed while it is replaced.
	int mounted_on = -1;
	for (unsigned d = 0; d < DRIVES; ++d) {
		if (replace && drives_name(d) && strcmp(drives_name(d), img->name) == 0) {
			mounted_on = (int)d;
		}
	}
	if (mounted_on >= 0) {
		drives_unmount((unsigned)mounted_on);
	}
	in->name = img->name;
	switch (diskimg_install(img, replace, in->buf, progress, in)) {
	case DISKIMG_WRITTEN:
		++in->done.written;
		break;
	case DISKIMG_EXISTS:
		++in->done.kept;
		break;
	default:
		++in->done.failed;
		break;
	}
	if (mounted_on >= 0) {
		drives_mount((unsigned)mounted_on, img->name);
	}
}

// WS4_TEMP made blank if it is not there; false if it could not be.
static bool make_ws4_temp(install_t *in) {
	if (drives_image_format(WS4_TEMP) != DRIVES_NONE) {
		return true;
	}
	in->name = WS4_TEMP;
	if (drives_create(WS4_TEMP, DRIVES_HD4, in->buf, SCRATCH_SIZE, progress, in) != DRIVES_OK) {
		return false;
	}
	++in->done.written;
	return true;
}

static void install_sets(install_t *in) {
	for (unsigned i = 0; i < sizeof starter_sets / sizeof starter_sets[0]; ++i) {
		char images[DRIVES][DRIVES_NAME_MAX + 1] = {{0}};
		bool there = drives_set_read(starter_sets[i].name, images);
		if (!there) {
			strcpy(images[0], starter_sets[i].a);
			strcpy(images[1], starter_sets[i].b);
			if (starter_sets[i].c) {
				strcpy(images[2], starter_sets[i].c);
			}
			if (starter_sets[i].temp_h) {
				strcpy(images[DRIVES - 1], drives_ramdisk_format() ? DRIVES_RAMDISK : WS4_TEMP);
			}
		}
		// The set's temporary disk, also when it was removed since.
		bool ok = !starter_sets[i].temp_h || strcmp(images[DRIVES - 1], WS4_TEMP) != 0 || make_ws4_temp(in);
		if (!ok || (!there && !drives_set_write(starter_sets[i].name, images))) {
			++in->done.failed;
		}
	}
}

drives_installed_t cpm_install(bool replace, uint8_t *buf, drives_step_t step, void *ctx) {
	install_t in = {.buf = buf, .step = step, .ctx = ctx};
	drives_flush();
	for (unsigned i = 0; i < diskimg_count; ++i) {
		install_disk(&in, &diskimg_list[i], replace);
	}
	install_sets(&in);
	// Empty drives get the boot and test disks.
	if (drives_mount_defaults()) {
		drives_save_config();
	}
	return in.done;
}
