// The drives' description, mounting and creating images (drives.h). Split
// from drives.c, whose sector I/O runs from SRAM: this runs only when a
// disk is changed, so it stays in flash (cold code).

#include "drives.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "drives_internal.h"
#include "ff.h"

static const drives_config_t no_drives = {.dir = "/", .ext = ""};
static const drives_config_t *config = &no_drives;

static struct {
	uint8_t *memory;
	drives_format_t format; // DRIVES_NONE: none
} ramdisk;

void drives_init(const drives_config_t *c) {
	drives_unmount_all();
	drives_set_ramdisk(NULL, DRIVES_NONE);
	config = c;
}

unsigned drives_count(void) {
	return config->drives;
}

const drives_slot_t *drives_slot(unsigned d) {
	return d < config->drives ? &config->slots[d] : NULL;
}

unsigned drives_of_unit(unsigned unit) {
	for (unsigned d = 0; d < config->drives; ++d) {
		if (config->slots[d].unit == unit) {
			return d;
		}
	}
	return DRIVES;
}

bool drives_takes(unsigned d, drives_format_t f) {
	return d < config->drives && drives_geometry(f) && config->slots[d].formats & DRIVES_TAKES(f);
}

const char *drives_dir(void) {
	return config->dir;
}

const char *drives_ext(void) {
	return config->ext;
}

bool drives_make_dir(void) {
	FRESULT r = f_mkdir(config->dir);
	return r == FR_OK || r == FR_EXIST;
}

void drives_image_path(char path[DRIVES_PATH_MAX], const char *upper) {
	snprintf(path, DRIVES_PATH_MAX, "%s/%.8s.%s", config->dir, upper, config->ext);
}

const drives_geometry_t *drives_geometry(drives_format_t f) {
	return f > DRIVES_NONE && f <= config->formats ? &config->geometry[f - 1] : NULL;
}

// The format of an image of size bytes, DRIVES_NONE if none.
static drives_format_t format_of_size(FSIZE_t size) {
	for (drives_format_t f = 1; f <= config->formats; ++f) {
		if (drives_geometry(f)->size == size) {
			return f;
		}
	}
	return DRIVES_NONE;
}

drives_format_t drives_format_fit(size_t size) {
	drives_format_t best = DRIVES_NONE;
	for (drives_format_t f = 1; f <= config->formats; ++f) {
		uint32_t n = drives_geometry(f)->size;
		if (n <= size && (!best || n > drives_geometry(best)->size)) {
			best = f;
		}
	}
	return best;
}

void drives_set_ramdisk(uint8_t *memory, drives_format_t f) {
	for (unsigned d = 0; d < DRIVES; ++d) {
		if (drives_table[d].ram) {
			drives_unmount(d);
		}
	}
	const drives_geometry_t *g = drives_geometry(f);
	ramdisk.format = memory && g ? f : DRIVES_NONE;
	ramdisk.memory = ramdisk.format ? memory : NULL;
	if (ramdisk.memory) {
		memset(ramdisk.memory, config->blank, g->size);
	}
}

drives_format_t drives_ramdisk_format(void) {
	return ramdisk.format;
}

bool drives_normalize(const char *in, char out[DRIVES_NAME_MAX + 1]) {
	size_t n = strlen(in);
	if (n == 0 || n > DRIVES_NAME_MAX) {
		return false;
	}
	for (size_t i = 0; i <= n; ++i) {
		out[i] = (char)toupper((unsigned char)in[i]);
	}
	return strpbrk(out, "./\\:*? ") == NULL;
}

// Map the clusters of drive d's file for fast seeks, if they fit.
static void map_clusters(unsigned d) {
	drive_t *v = &drives_table[d];
	v->map[0] = DRIVE_MAP_WORDS;
	v->file.cltbl = v->map;
	if (f_lseek(&v->file, CREATE_LINKMAP) != FR_OK) {
		v->file.cltbl = NULL;
	}
}

// Drive d has the image upper of format f: in memory ram, or its file open.
static void mounted(unsigned d, const char *upper, drives_format_t f, uint8_t *ram) {
	drive_t *v = &drives_table[d];
	v->geometry = drives_geometry(f);
	v->ram = ram;
	v->format = f;
	v->dirty = false;
	++v->mounts;
	strcpy(v->name, upper);
}

drives_result_t drives_mount(unsigned d, const char *name) {
	char upper[DRIVES_NAME_MAX + 1];
	if (d >= config->drives || !drives_normalize(name, upper)) {
		return DRIVES_NOT_FOUND;
	}
	for (unsigned i = 0; i < DRIVES; ++i) {
		if (i != d && drives_table[i].format && strcmp(drives_table[i].name, upper) == 0) {
			return DRIVES_IN_USE;
		}
	}
	drives_unmount(d);

	if (strcmp(upper, DRIVES_RAMDISK) == 0) {
		if (!ramdisk.format) {
			return DRIVES_NOT_FOUND;
		}
		if (!drives_takes(d, ramdisk.format)) {
			return DRIVES_WRONG_KIND;
		}
		mounted(d, upper, ramdisk.format, ramdisk.memory);
		return DRIVES_OK;
	}
	char path[DRIVES_PATH_MAX];
	FIL *file = &drives_table[d].file;
	drives_image_path(path, upper);
	FRESULT r = f_open(file, path, FA_READ | FA_WRITE);
	if (r == FR_DENIED || r == FR_WRITE_PROTECTED) { // read-only file or card
		r = f_open(file, path, FA_READ);
	}
	if (r == FR_NO_FILE || r == FR_NO_PATH || r == FR_INVALID_NAME) {
		return DRIVES_NOT_FOUND;
	}
	if (r != FR_OK) {
		return DRIVES_IO_ERROR;
	}
	drives_format_t f = format_of_size(f_size(file));
	if (!drives_takes(d, f)) {
		f_close(file);
		return f ? DRIVES_WRONG_KIND : DRIVES_BAD_IMAGE;
	}
	map_clusters(d);
	mounted(d, upper, f, NULL);
	return DRIVES_OK;
}

void drives_unmount(unsigned d) {
	if (d >= DRIVES || !drives_table[d].format) {
		return;
	}
	drive_t *v = &drives_table[d];
	if (!v->ram) {
		f_close(&v->file); // flushes
	}
	v->format = DRIVES_NONE;
	v->ram = NULL;
	v->dirty = false;
}

void drives_unmount_all(void) {
	for (unsigned d = 0; d < DRIVES; ++d) {
		drives_unmount(d);
	}
}

bool drives_mount_defaults(void) {
	bool empty = false;
	for (unsigned d = 0; d < config->drives; ++d) {
		if (config->slots[d].image && !drives_name(d)) {
			empty = true;
			drives_mount(d, config->slots[d].image);
		}
	}
	return empty;
}

drives_result_t drives_create(const char *name, drives_format_t f, uint8_t *buf, size_t buf_size,
	drives_progress_t progress, void *ctx) {
	char upper[DRIVES_NAME_MAX + 1], path[DRIVES_PATH_MAX];
	const drives_geometry_t *g = drives_geometry(f);
	if (!g || !drives_normalize(name, upper)) {
		return DRIVES_NOT_FOUND;
	}
	if (strcmp(upper, DRIVES_RAMDISK) == 0) {
		return DRIVES_EXISTS;
	}
	if (!drives_make_dir()) {
		return DRIVES_IO_ERROR;
	}
	drives_image_path(path, upper);
	static FIL file; // static: too big for the small stack
	FRESULT r = f_open(&file, path, FA_WRITE | FA_CREATE_NEW);
	if (r == FR_EXIST) {
		return DRIVES_EXISTS;
	}
	if (r != FR_OK) {
		return DRIVES_IO_ERROR;
	}
	memset(buf, config->blank, buf_size);
	bool ok = true;
	for (uint32_t done = 0; ok && done < g->size;) {
		UINT n = g->size - done < buf_size ? (UINT)(g->size - done) : (UINT)buf_size, written;
		ok = f_write(&file, buf, n, &written) == FR_OK && written == n;
		done += n;
		if (progress) {
			progress(ctx, done, g->size);
		}
	}
	ok = f_close(&file) == FR_OK && ok;
	if (!ok) {
		f_unlink(path);
		return DRIVES_IO_ERROR;
	}
	return DRIVES_OK;
}

drives_format_t drives_image_format(const char *name) {
	char upper[DRIVES_NAME_MAX + 1], path[DRIVES_PATH_MAX];
	FILINFO info;
	if (!drives_normalize(name, upper)) {
		return DRIVES_NONE;
	}
	if (strcmp(upper, DRIVES_RAMDISK) == 0) {
		return ramdisk.format;
	}
	drives_image_path(path, upper);
	return f_stat(path, &info) == FR_OK ? format_of_size(info.fsize) : DRIVES_NONE;
}
