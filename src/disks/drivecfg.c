// The drives' configuration on the card (drives.h): the images in
// the firmware's directory, DRIVES.CFG and the named drive sets in its
// SETS folder. Split from drives.c, whose sector I/O runs from SRAM: this
// runs only at the start and for set-up's Storage tab, so it stays in
// flash (cold code).

#include "drives.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dvt_macros.h"
#include "ff.h"

// name in the firmware's directory: DRIVES.CFG, SETS.
static void dir_path(char path[DRIVES_PATH_MAX], const char *name) {
	snprintf(path, DRIVES_PATH_MAX, "%s/%s", drives_dir(), name);
}

static int compare_names(const void *a, const void *b) {
	return strcmp(a, b);
}

// The base names of the files matching pattern in folder, after the n there are:
// how many then.
static unsigned add_names(const char *folder, const char *pattern, char names[][DRIVES_NAME_MAX + 1], unsigned n,
	unsigned max) {
	DIR dir;
	FILINFO info;
	FRESULT r = f_findfirst(&dir, &info, folder, pattern);
	for (; r == FR_OK && info.fname[0] && n < max; r = f_findnext(&dir, &info)) {
		char *dot = strchr(info.fname, '.');
		if (dot) {
			*dot = '\0';
		}
		if (strlen(info.fname) <= DRIVES_NAME_MAX) {
			strcpy(names[n++], info.fname);
		}
	}
	f_closedir(&dir);
	return n;
}

// The same, sorted, a name with any of the extensions once. more: the images',
// all of them.
static unsigned list(const char *folder, const char *ext, bool more, char names[][DRIVES_NAME_MAX + 1], unsigned max) {
	char pattern[8];
	snprintf(pattern, sizeof pattern, "*.%s", ext);
	unsigned n = add_names(folder, pattern, names, 0, max);
	for (unsigned i = 0; more && drives_more_ext(i); ++i) {
		snprintf(pattern, sizeof pattern, "*.%s", drives_more_ext(i));
		n = add_names(folder, pattern, names, n, max);
	}
	qsort(names, n, sizeof names[0], compare_names);
	unsigned kept = 0;
	for (unsigned i = 0; i < n; ++i) {
		if (!kept || strcmp(names[kept - 1u], names[i]) != 0) {
			memmove(names[kept++], names[i], sizeof names[0]);
		}
	}
	return kept;
}

unsigned drives_list(char names[][DRIVES_NAME_MAX + 1], unsigned max) {
	if (!drives_count()) {
		return 0;
	}
	unsigned n = list(drives_dir(), drives_ext(), true, names, max);
	if (!drives_ramdisk_format() || max == 0) {
		return n;
	}
	// The RAM disk in place of a RAMDISK.DSK, else in its place in the
	// order (the last image making room when the list is full).
	unsigned at = 0;
	while (at < n && strcmp(names[at], DRIVES_RAMDISK) < 0) {
		++at;
	}
	if (at < n && strcmp(names[at], DRIVES_RAMDISK) == 0) {
		return n;
	}
	if (n == max) {
		--n;
		if (at > n) {
			at = n;
		}
	}
	memmove(names[at + 1], names[at], (n - at) * sizeof names[0]);
	strcpy(names[at], DRIVES_RAMDISK);
	return n + 1;
}

// DRIVES.CFG and the sets: a line a drive, its label first: A=NAME (A= for
// none). A set may have other lines too, whose key has a dot (ROM.MAIN=...,
// romslots.h): they are another part's, and kept as they are when its
// drives are written again.

// A set's text being read or written, and its old one being kept: static,
// as core 0's stack is small (cold code, never two at once); in the
// PSRAM where there is one.
static char set_text[2][DRIVES_SET_TEXT + 1] DVT_PSRAM_BSS(drivecfg);

// Whether a line's key (before its '=') has a dot: another part's line.
static bool others_line(const char *line, size_t len) {
	const char *equals = memchr(line, '=', len);
	return equals && memchr(line, '.', (size_t)(equals - line)) != NULL;
}

// Write the drives' lines, and after them the lines of others that path
// has now (keep).
static bool write_drives_keeping(const char *path, const char images[DRIVES][DRIVES_NAME_MAX + 1], bool keep) {
	char *text = set_text[0];
	text[0] = '\0';
	for (unsigned d = 0; d < drives_count(); ++d) {
		size_t n = strlen(text);
		snprintf(text + n, DRIVES_SET_TEXT + 1 - n, "%s=%s\r\n", drives_slot(d)->label, images[d]);
	}
	FIL f;
	if (keep && f_open(&f, path, FA_READ) == FR_OK) {
		char *old = set_text[1];
		UINT got = 0;
		f_read(&f, old, DRIVES_SET_TEXT, &got);
		f_close(&f);
		old[got] = '\0';
		size_t n = strlen(text);
		for (const char *p = old; *p;) {
			size_t len = strcspn(p, "\r\n");
			if (len && others_line(p, len) && n + len + 2 <= DRIVES_SET_TEXT) {
				memcpy(text + n, p, len);
				n += len;
				memcpy(text + n, "\r\n", 3);
				n += 2;
			}
			p += len;
			p += strspn(p, "\r\n");
		}
	}
	if (f_open(&f, path, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) {
		return false;
	}
	UINT written;
	bool ok = f_write(&f, text, (UINT)strlen(text), &written) == FR_OK && written == strlen(text);
	return f_close(&f) == FR_OK && ok;
}

static bool write_drives(const char *path, const char images[DRIVES][DRIVES_NAME_MAX + 1]) {
	return write_drives_keeping(path, images, false);
}

// The text without the blanks around it.
static char *trim(char *p) {
	while (*p == ' ' || *p == '\t') {
		++p;
	}
	char *end = p + strlen(p);
	while (end > p && (end[-1] == ' ' || end[-1] == '\t')) {
		*--end = '\0';
	}
	return p;
}

// The drive with that label (in capitals or not), or DRIVES.
static unsigned drive_labeled(char *label) {
	for (char *p = label; *p; ++p) {
		*p = (char)toupper((unsigned char)*p);
	}
	for (unsigned d = 0; d < drives_count(); ++d) {
		if (strcmp(drives_slot(d)->label, label) == 0) {
			return d;
		}
	}
	return DRIVES;
}

// Lines in another order, lower case or with blanks round the name are
// read too (the files may be edited by hand); names that are not image
// names are left out.
static bool read_drives(const char *path, char images[DRIVES][DRIVES_NAME_MAX + 1]) {
	memset(images, 0, DRIVES * (DRIVES_NAME_MAX + 1));
	FIL f;
	if (f_open(&f, path, FA_READ) != FR_OK) {
		return false;
	}
	char *text = set_text[0];
	UINT n = 0;
	f_read(&f, text, DRIVES_SET_TEXT, &n);
	f_close(&f);
	text[n] = '\0';
	for (char *p = strtok(text, "\r\n"); p; p = strtok(NULL, "\r\n")) {
		char *equals = strchr(p, '=');
		if (!equals) {
			continue;
		}
		*equals = '\0';
		unsigned d = drive_labeled(trim(p));
		if (d == DRIVES) {
			continue;
		}
		char *name = trim(equals + 1);
		if (*name && !drives_normalize(name, images[d])) {
			images[d][0] = '\0';
		}
	}
	return true;
}

void drives_save_config(void) {
	if (!drives_count()) {
		return;
	}
	char images[DRIVES][DRIVES_NAME_MAX + 1], path[DRIVES_PATH_MAX];
	for (unsigned d = 0; d < DRIVES; ++d) {
		strcpy(images[d], drives_name(d) ? drives_name(d) : "");
	}
	dir_path(path, "DRIVES.CFG");
	write_drives(path, images);
}

bool drives_load_config(void) {
	drives_unmount_all();
	char images[DRIVES][DRIVES_NAME_MAX + 1], path[DRIVES_PATH_MAX];
	dir_path(path, "DRIVES.CFG");
	if (!read_drives(path, images)) {
		drives_mount_defaults();
		return false;
	}
	for (unsigned d = 0; d < DRIVES; ++d) {
		if (images[d][0]) {
			drives_mount(d, images[d]);
		}
	}
	return true;
}

bool drives_set_name_ok(const char *set) {
	size_t n = strlen(set);
	if (n == 0 || n > DRIVES_NAME_MAX) {
		return false;
	}
	for (size_t i = 0; i < n; ++i) {
		if (!isupper((unsigned char)set[i]) && !isdigit((unsigned char)set[i])) {
			return false;
		}
	}
	return true;
}

bool drives_set_path(char path[DRIVES_PATH_MAX], const char *set) {
	if (!drives_set_name_ok(set)) {
		return false;
	}
	snprintf(path, DRIVES_PATH_MAX, "%s/SETS/%s.SET", drives_dir(), set);
	return true;
}

unsigned drives_sets(char names[][DRIVES_NAME_MAX + 1], unsigned max) {
	char path[DRIVES_PATH_MAX];
	dir_path(path, "SETS");
	return list(path, "SET", false, names, max);
}

bool drives_set_read(const char *set, char images[DRIVES][DRIVES_NAME_MAX + 1]) {
	char path[DRIVES_PATH_MAX];
	return drives_set_path(path, set) && read_drives(path, images);
}

bool drives_set_write(const char *set, const char images[DRIVES][DRIVES_NAME_MAX + 1]) {
	char path[DRIVES_PATH_MAX];
	if (!drives_set_path(path, set)) {
		return false;
	}
	char dir[DRIVES_PATH_MAX];
	dir_path(dir, "SETS");
	FRESULT r = f_mkdir(dir);
	if (r != FR_OK && r != FR_EXIST) {
		return false;
	}
	return write_drives_keeping(path, images, true);
}

bool drives_set_remove(const char *set) {
	char path[DRIVES_PATH_MAX];
	return drives_set_path(path, set) && f_unlink(path) == FR_OK;
}

// ---- removing and renaming images (bd ajr) ----

// The drive image upper is mounted on, or DRIVES.
static unsigned mounted_on(const char *upper) {
	for (unsigned d = 0; d < DRIVES; ++d) {
		if (drives_name(d) && strcmp(drives_name(d), upper) == 0) {
			return d;
		}
	}
	return DRIVES;
}

// upper's image, its path set; NOT_FOUND / RESERVED / OK.
static drives_result_t image_file(const char *name, char upper[DRIVES_NAME_MAX + 1], char path[DRIVES_PATH_MAX]) {
	if (!drives_normalize(name, upper)) {
		return DRIVES_NOT_FOUND;
	}
	if (strcmp(upper, DRIVES_RAMDISK) == 0) {
		return DRIVES_RESERVED;
	}
	drives_image_path(path, upper);
	return DRIVES_OK;
}

drives_result_t drives_remove(const char *name) {
	char upper[DRIVES_NAME_MAX + 1], path[DRIVES_PATH_MAX];
	FILINFO info;
	drives_result_t r = image_file(name, upper, path);
	if (r != DRIVES_OK) {
		return r;
	}
	if (f_stat(path, &info) != FR_OK) {
		return DRIVES_NOT_FOUND;
	}
	unsigned d = mounted_on(upper);
	if (d < DRIVES) {
		drives_unmount(d);
		drives_save_config();
	}
	return f_unlink(path) == FR_OK ? DRIVES_OK : DRIVES_IO_ERROR;
}

drives_result_t drives_rename(const char *from, const char *to) {
	char old_upper[DRIVES_NAME_MAX + 1], new_upper[DRIVES_NAME_MAX + 1], old_path[DRIVES_PATH_MAX],
		new_path[DRIVES_PATH_MAX];
	FILINFO info;
	drives_result_t r = image_file(from, old_upper, old_path);
	if (r != DRIVES_OK) {
		return r;
	}
	r = image_file(to, new_upper, new_path);
	if (r == DRIVES_RESERVED) {
		return DRIVES_EXISTS; // the RAM disk's name is taken
	}
	if (r != DRIVES_OK) {
		return r;
	}
	if (f_stat(old_path, &info) != FR_OK) {
		return DRIVES_NOT_FOUND;
	}
	if (strcmp(old_upper, new_upper) == 0) {
		return DRIVES_OK;
	}
	if (f_stat(new_path, &info) == FR_OK) {
		return DRIVES_EXISTS;
	}
	strcpy(strrchr(new_path, '.'), strrchr(old_path, '.')); // it keeps its extension
	unsigned d = mounted_on(old_upper);
	if (d < DRIVES) {
		drives_unmount(d); // open files are not renamed
	}
	FRESULT fr = f_rename(old_path, new_path);
	if (d < DRIVES) {
		drives_mount(d, fr == FR_OK ? new_upper : old_upper);
		drives_save_config();
	}
	if (fr != FR_OK) {
		return DRIVES_IO_ERROR;
	}
	char sets[DRIVES_SETS_MAX][DRIVES_NAME_MAX + 1];
	unsigned n = drives_sets(sets, DRIVES_SETS_MAX);
	for (unsigned i = 0; i < n; ++i) {
		char images[DRIVES][DRIVES_NAME_MAX + 1];
		bool changed = false;
		if (!drives_set_read(sets[i], images)) {
			continue;
		}
		for (unsigned k = 0; k < DRIVES; ++k) {
			if (strcmp(images[k], old_upper) == 0) {
				strcpy(images[k], new_upper);
				changed = true;
			}
		}
		if (changed) {
			drives_set_write(sets[i], images);
		}
	}
	return DRIVES_OK;
}
