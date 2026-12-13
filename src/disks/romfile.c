#include "romfile.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "crc32.h"
#include "ff.h"

// Read file (size bytes) of dir into buf.
static FRESULT read_file(const char *dir, const char *file, uint8_t *buf, uint32_t size) {
	char path[40];
	FIL f;
	UINT got = 0;
	snprintf(path, sizeof path, "%s/%s", dir, file);
	FRESULT r = f_open(&f, path, FA_READ);
	if (r != FR_OK) {
		return r;
	}
	r = f_read(&f, buf, size, &got);
	f_close(&f);
	return r == FR_OK && got != size ? FR_INT_ERR : r;
}

static bool size_known(const rom_t *known, unsigned n, FSIZE_t size) {
	for (unsigned i = 0; i < n; ++i) {
		if (known[i].size == size) {
			return true;
		}
	}
	return false;
}

static rom_result_t failed(FRESULT r) {
	switch (r) {
	case FR_NO_PATH: // no such directory
		return ROM_MISSING;
	case FR_NOT_READY:
	case FR_NOT_ENABLED:
	case FR_NO_FILESYSTEM:
		return ROM_NO_CARD;
	default:
		return ROM_IO_ERROR;
	}
}

rom_result_t rom_load(const char *dir, const rom_t *known, unsigned n, uint8_t *buf, rom_report_t *report) {
	DIR d;
	FILINFO info;
	unsigned best = n; // the known ROM found so far, the first in the list
	bool in_buf = false;
	memset(report, 0, sizeof *report);
	FRESULT r = f_opendir(&d, dir);
	if (r != FR_OK) {
		return failed(r);
	}
	while (best > 0 && (r = f_readdir(&d, &info)) == FR_OK && info.fname[0]) {
		if (info.fattrib & AM_DIR || !size_known(known, n, info.fsize)) {
			continue;
		}
		uint32_t size = (uint32_t)info.fsize;
		r = read_file(dir, info.fname, buf, size);
		in_buf = false;
		if (r != FR_OK) {
			break;
		}
		uint32_t crc = crc32_update(0, buf, size);
		unsigned i = 0;
		while (i < best && !(known[i].size == size && known[i].crc == crc)) {
			++i;
		}
		if (i < best) {
			best = i;
			in_buf = true;
		}
		if (in_buf || !report->file[0]) { // a known one, or the first unknown
			strcpy(report->file, info.fname);
			report->crc = crc;
		}
	}
	f_closedir(&d);
	if (r != FR_OK) {
		return failed(r);
	}
	if (best == n) {
		return report->file[0] ? ROM_UNKNOWN : ROM_MISSING;
	}
	// Another file was read over it since.
	if (!in_buf && (read_file(dir, report->file, buf, known[best].size) != FR_OK ||
		crc32_update(0, buf, known[best].size) != known[best].crc)) {
		return ROM_IO_ERROR;
	}
	report->rom = &known[best];
	return ROM_LOADED;
}

void rom_message(char *text, size_t size, const char *what, const char *dir, rom_result_t result,
	const rom_report_t *report) {
	switch (result) {
	case ROM_LOADED:
		snprintf(text, size, "%s: %s (%s)", what, report->rom->name, report->file);
		break;
	case ROM_MISSING:
		snprintf(text, size, "%s: none in %s on the card", what, dir);
		break;
	case ROM_UNKNOWN:
		snprintf(text, size, "%s: %s/%s is not one known (CRC-32 %08lx)", what, dir, report->file,
			(unsigned long)report->crc);
		break;
	case ROM_NO_CARD:
		snprintf(text, size, "%s: no SD card it could be loaded from", what);
		break;
	case ROM_IO_ERROR:
		snprintf(text, size, "%s: the SD card could not be read", what);
		break;
	}
}
