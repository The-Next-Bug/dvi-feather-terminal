#include "romfile.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "crc32.h"
#include "ff.h"
#include "scratch.h"

#define PATH_MAX_LEN 40

static rom_result_t failed(FRESULT r) {
	switch (r) {
	case FR_NO_FILE:
	case FR_NO_PATH:
	case FR_INVALID_NAME:
		return ROM_MISSING;
	case FR_NOT_READY:
	case FR_NOT_ENABLED:
	case FR_NO_FILESYSTEM:
		return ROM_NO_CARD;
	default:
		return ROM_IO_ERROR;
	}
}

static FRESULT open_file(FIL *f, const char *dir, const char *file) {
	char path[PATH_MAX_LEN];
	snprintf(path, sizeof path, "%s/%s", dir, file);
	return f_open(f, path, FA_READ);
}

// The file's size and checksum, through the scratch buffer.
static rom_result_t checksum(const char *dir, const char *file, uint32_t *size, uint32_t *crc) {
	FIL f;
	FRESULT r = open_file(&f, dir, file);
	if (r != FR_OK) {
		return failed(r);
	}
	uint8_t *buf = scratch_acquire();
	if (!buf) {
		f_close(&f);
		return ROM_IO_ERROR;
	}
	UINT got = SCRATCH_SIZE;
	*size = 0;
	*crc = 0;
	while (r == FR_OK && got == SCRATCH_SIZE) {
		r = f_read(&f, buf, SCRATCH_SIZE, &got);
		if (r == FR_OK) {
			*crc = crc32_update(*crc, buf, got);
			*size += got;
		}
	}
	scratch_release(buf);
	f_close(&f);
	return r == FR_OK ? ROM_OK : failed(r);
}

rom_result_t rom_identify(const char *dir, const char *file, const rom_t *known, unsigned n, rom_report_t *report) {
	memset(report, 0, sizeof *report);
	snprintf(report->file, sizeof report->file, "%s", file);
	rom_result_t r = checksum(dir, file, &report->size, &report->crc);
	if (r == ROM_OK) {
		for (unsigned i = 0; i < n && !report->rom; ++i) {
			report->rom = known[i].size == report->size && known[i].crc == report->crc ? &known[i] : NULL;
		}
	}
	return r;
}

rom_result_t rom_read(const char *dir, const char *file, uint8_t *buf, uint32_t size) {
	FIL f;
	UINT got = 0;
	FRESULT r = open_file(&f, dir, file);
	if (r != FR_OK) {
		return failed(r);
	}
	r = f_read(&f, buf, size, &got);
	f_close(&f);
	return r != FR_OK ? failed(r) : got == size ? ROM_OK : ROM_IO_ERROR;
}

static int by_name(const void *a, const void *b) {
	return strcmp(((const rom_file_t *)a)->name, ((const rom_file_t *)b)->name);
}

unsigned rom_files(const char *dir, const char *ext, uint32_t max_size, rom_file_t *files, unsigned max) {
	DIR d;
	FILINFO info;
	unsigned n = 0;
	if (f_opendir(&d, dir) != FR_OK) {
		return 0;
	}
	while (n < max && f_readdir(&d, &info) == FR_OK && info.fname[0]) {
		const char *dot = strchr(info.fname, '.');
		if (info.fattrib & (AM_DIR | AM_HID | AM_SYS) || info.fsize == 0 || info.fsize > max_size ||
			(dot && (strcmp(dot + 1, ext) == 0 || strcmp(dot + 1, "CFG") == 0))) {
			continue;
		}
		strcpy(files[n].name, info.fname);
		files[n++].size = (uint32_t)info.fsize;
	}
	f_closedir(&d);
	qsort(files, n, sizeof files[0], by_name);
	return n;
}
