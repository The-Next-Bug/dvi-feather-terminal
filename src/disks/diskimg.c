#include "diskimg.h"

#include <stdio.h>
#include <string.h>

#include "crc32.h"
#include "drives.h"
#include "ff.h"
#include "lz.h"

typedef struct {
	FIL *file;
	uint32_t crc, done, total;
	bool failed;
	diskimg_progress_t progress;
	void *ctx;
} sink_t;

static bool write_chunk(void *ctx, const uint8_t *data, size_t len) {
	sink_t *s = ctx;
	UINT written;
	s->crc = crc32_update(s->crc, data, len);
	if (f_write(s->file, data, (UINT)len, &written) != FR_OK || written != len) {
		s->failed = true;
		return false;
	}
	s->done += (uint32_t)len;
	if (s->progress) {
		s->progress(s->ctx, s->done, s->total);
	}
	return true;
}

static bool is_disk(const diskimg_t *img) {
	return !strchr(img->name, '.');
}

diskimg_result_t diskimg_install(const diskimg_t *img, bool overwrite, uint8_t *window,
	diskimg_progress_t progress, void *ctx) {
	char path[DRIVES_PATH_MAX];
	if (is_disk(img)) {
		drives_image_path(path, img->name);
	} else {
		snprintf(path, sizeof path, "%s/%s", drives_dir(), img->name);
	}
	if (!drives_make_dir()) {
		return DISKIMG_FAILED;
	}

	static FIL file; // static: too big for the small stack
	FRESULT r = f_open(&file, path, FA_WRITE | (overwrite ? FA_CREATE_ALWAYS : FA_CREATE_NEW));
	if (r == FR_EXIST) {
		return DISKIMG_EXISTS;
	}
	if (r != FR_OK) {
		return DISKIMG_FAILED;
	}
	// In one piece if the card has the room in one: written faster, and its
	// seeks are fast when mounted. If not, wherever there is room. Only a hint
	// to where FatFs allocates (0): allocating it all at once (1) goes wrong
	// in R0.16 where free clusters at the card's end and its start look like
	// one piece.
	f_expand(&file, img->size, 0);
	sink_t s = {.file = &file, .total = img->size, .progress = progress, .ctx = ctx};
	bool ok = lz_decode(img->data, img->data_len, img->size, window, write_chunk, &s) && !s.failed &&
		s.crc == img->crc;
	ok = f_close(&file) == FR_OK && ok;
	if (!ok) {
		f_unlink(path);
		return DISKIMG_FAILED;
	}
	return DISKIMG_WRITTEN;
}

bool diskimg_has(const diskimg_t *list, unsigned n, const char *name) {
	for (unsigned i = 0; i < n; ++i) {
		if (is_disk(&list[i]) && strcmp(list[i].name, name) == 0) {
			return true;
		}
	}
	return false;
}

typedef struct {
	drives_step_t step;
	void *ctx;
	const char *name; // the disk being written
} steps_t;

static void step_of(void *ctx, uint32_t done, uint32_t total) {
	const steps_t *s = ctx;
	if (s->step) {
		s->step(s->ctx, s->name, done, total);
	}
}

drives_installed_t diskimg_install_all(const diskimg_t *list, unsigned n, uint8_t *buf, drives_step_t step,
	void *ctx) {
	drives_installed_t done = {0};
	drives_flush();
	for (const diskimg_t *img = list; img < list + n; ++img) {
		// A mounted image is closed while it is replaced.
		int mounted_on = -1;
		for (unsigned d = 0; d < DRIVES; ++d) {
			if (is_disk(img) && drives_name(d) && strcmp(drives_name(d), img->name) == 0) {
				mounted_on = (int)d;
			}
		}
		if (mounted_on >= 0) {
			drives_unmount((unsigned)mounted_on);
		}
		steps_t steps = {step, ctx, img->name};
		const diskimg_result_t r = diskimg_install(img, is_disk(img), buf, step_of, &steps);
		done.written += r == DISKIMG_WRITTEN && is_disk(img);
		done.failed += r == DISKIMG_FAILED;
		if (mounted_on >= 0) {
			drives_mount((unsigned)mounted_on, img->name);
		}
	}
	return done;
}
