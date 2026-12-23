#include "romfile.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "crc32.h"
#include "ff.h"
#include "scratch.h"

#define PATH_MAX_LEN 100 // a directory on a stick (w_storage.c), and a name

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

// The file's size and checksum, through buf (SCRATCH_SIZE; NULL: it is taken).
static rom_result_t checksum(const char *dir, const char *file, uint8_t *buf, uint32_t *size, uint32_t *crc) {
	FIL f;
	FRESULT r = open_file(&f, dir, file);
	if (r != FR_OK) {
		return failed(r);
	}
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
	f_close(&f);
	return r == FR_OK ? ROM_OK : failed(r);
}

rom_result_t rom_identify_in(const char *dir, const char *file, const rom_t *known, unsigned n, rom_report_t *report,
	uint8_t *buf) {
	memset(report, 0, sizeof *report);
	snprintf(report->file, sizeof report->file, "%s", file);
	rom_result_t r = checksum(dir, file, buf, &report->size, &report->crc);
	if (r == ROM_OK) {
		for (unsigned i = 0; i < n && !report->rom; ++i) {
			report->rom = known[i].size == report->size && known[i].crc == report->crc ? &known[i] : NULL;
		}
	}
	return r;
}

rom_result_t rom_identify(const char *dir, const char *file, const rom_t *known, unsigned n, rom_report_t *report) {
	uint8_t *buf = scratch_acquire();
	rom_result_t r = rom_identify_in(dir, file, known, n, report, buf);
	if (buf) {
		scratch_release(buf);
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
	const rom_file_t *x = a, *y = b;
	return !x->size != !y->size ? (x->size ? 1 : -1) : strcmp(x->name, y->name);
}

static bool may_be_rom(const FILINFO *info, const char *ext, uint32_t max_size) {
	const char *dot = strchr(info->fname, '.');
	return info->fsize && info->fsize <= max_size &&
		!(dot && (strcmp(dot + 1, ext) == 0 || strcmp(dot + 1, "CFG") == 0));
}

rom_result_t rom_files(const char *dir, const char *ext, uint32_t max_size, bool dirs, rom_file_t *files,
	unsigned max, unsigned *n) {
	DIR d;
	FILINFO info;
	*n = 0;
	FRESULT r = f_opendir(&d, dir);
	if (r != FR_OK) {
		return failed(r);
	}
	while (*n < max && (r = f_readdir(&d, &info)) == FR_OK && info.fname[0]) {
		bool is_dir = info.fattrib & AM_DIR;
		if (info.fattrib & (AM_HID | AM_SYS) || !(is_dir ? dirs : may_be_rom(&info, ext, max_size))) {
			continue;
		}
		strcpy(files[*n].name, info.fname);
		files[(*n)++].size = is_dir ? 0 : (uint32_t)info.fsize;
	}
	f_closedir(&d);
	if (r != FR_OK) {
		*n = 0;
		return failed(r);
	}
	qsort(files, *n, sizeof files[0], by_name);
	return ROM_OK;
}

bool rom_there(const char *dir, const char *file) {
	char path[PATH_MAX_LEN];
	snprintf(path, sizeof path, "%s/%s", dir, file);
	return f_stat(path, NULL) == FR_OK;
}

// All of in into the new file path.
static rom_copy_t copy_into(FIL *in, const char *path) {
	FIL out;
	uint8_t *buf = scratch_acquire();
	if (!buf) {
		return ROM_COPY_WRITE;
	}
	rom_copy_t result = f_open(&out, path, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK ? ROM_COPY_OK : ROM_COPY_WRITE;
	if (result == ROM_COPY_OK) {
		UINT got = SCRATCH_SIZE, put;
		while (result == ROM_COPY_OK && got == SCRATCH_SIZE) {
			if (f_read(in, buf, SCRATCH_SIZE, &got) != FR_OK) {
				result = ROM_COPY_READ;
			} else if (f_write(&out, buf, got, &put) != FR_OK || put != got) {
				result = ROM_COPY_WRITE;
			}
		}
		if (f_close(&out) != FR_OK && result == ROM_COPY_OK) {
			result = ROM_COPY_WRITE;
		}
	}
	scratch_release(buf);
	return result;
}

rom_copy_t rom_copy(const char *from, const char *file, const char *to) {
	char path[PATH_MAX_LEN], whole[PATH_MAX_LEN];
	FIL in;
	if (open_file(&in, from, file) != FR_OK) {
		return ROM_COPY_READ;
	}
	snprintf(path, sizeof path, "%s/ROMCOPY.TMP", to);
	snprintf(whole, sizeof whole, "%s/%s", to, file);
	rom_copy_t result = copy_into(&in, path);
	f_close(&in);
	if (result == ROM_COPY_OK) {
		FRESULT r = f_unlink(whole);
		if ((r != FR_OK && r != FR_NO_FILE) || f_rename(path, whole) != FR_OK) {
			result = ROM_COPY_WRITE;
		}
	}
	if (result != ROM_COPY_OK) {
		f_unlink(path);
	}
	return result;
}
