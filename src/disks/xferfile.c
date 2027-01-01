#include "xferfile.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define FOLDER "/XFER"
#define NAME_MAX 12 // 8.3

static struct {
	DIR dir;
	bool dir_open;
	uint8_t dir_volume;
	FIL file;
	bool file_open;
	uint8_t file_volume;
	char file_name[NAME_MAX + 1];
} x;

// "/XFER" or "/XFER/NAME.EXT" on the volume; false if name is none.
static bool path_of(char *path, size_t size, uint8_t volume, const char *folder, const char *name) {
	if (name && (!*name || strlen(name) > NAME_MAX || strpbrk(name, "/\\:"))) {
		return false;
	}
	const char *slash = name ? "/" : "";
	name = name ? name : "";
	const int n = volume ? snprintf(path, size, "%u:%s%s%s", volume, folder, slash, name)
						 : snprintf(path, size, "%s%s%s", folder, slash, name);
	return n > 0 && (size_t)n < size;
}

FRESULT xferfile_close(void) {
	const bool open = x.file_open;
	x.file_open = false;
	return open ? f_close(&x.file) : FR_OK;
}

void xferfile_list_close(void) {
	if (x.dir_open) {
		f_closedir(&x.dir);
	}
	x.dir_open = false;
}

FIL *xferfile_file(void) {
	return x.file_open ? &x.file : NULL;
}

FRESULT xferfile_open(uint8_t volume, const char *name, uint8_t mode) {
	char path[32];
	xferfile_close();
	if (mode & (FA_CREATE_NEW | FA_CREATE_ALWAYS | FA_OPEN_ALWAYS) && path_of(path, sizeof path, volume, FOLDER, NULL)) {
		const FRESULT r = f_mkdir(path);
		if (r != FR_OK && r != FR_EXIST) {
			return r;
		}
	}
	if (!path_of(path, sizeof path, volume, FOLDER, name)) {
		return FR_INVALID_NAME;
	}
	const FRESULT r = f_open(&x.file, path, mode);
	if (r == FR_OK) {
		x.file_open = true;
		x.file_volume = volume;
		snprintf(x.file_name, sizeof x.file_name, "%s", name);
	}
	return r;
}

FRESULT xferfile_remove(uint8_t volume, const char *name) {
	char path[32];
	if (x.file_open && x.file_volume == volume && strcmp(x.file_name, name) == 0) {
		xferfile_close();
	}
	return path_of(path, sizeof path, volume, FOLDER, name) ? f_unlink(path) : FR_INVALID_NAME;
}

FRESULT xferfile_list(uint8_t volume, const char *folder) {
	char path[32];
	xferfile_list_close();
	if (!path_of(path, sizeof path, volume, folder ? folder : FOLDER, NULL)) {
		return FR_INVALID_NAME;
	}
	const FRESULT r = f_opendir(&x.dir, path);
	if (r == FR_OK) {
		x.dir_open = true;
		x.dir_volume = volume;
	}
	return r;
}

FRESULT xferfile_next(FILINFO *info) {
	info->fname[0] = '\0';
	if (!x.dir_open) {
		return FR_NO_PATH;
	}
	FRESULT r;
	do {
		r = f_readdir(&x.dir, info);
	} while (r == FR_OK && info->fname[0] && info->fattrib & (AM_DIR | AM_HID | AM_SYS));
	if (r != FR_OK || !info->fname[0]) {
		xferfile_list_close();
	}
	return r;
}

void xfer_reset(void) {
	xferfile_list_close();
	xferfile_close();
}

void xfer_volume_gone(uint8_t volume) {
	if (x.dir_volume == volume) {
		xferfile_list_close();
	}
	if (x.file_volume == volume) {
		xferfile_close();
	}
}
