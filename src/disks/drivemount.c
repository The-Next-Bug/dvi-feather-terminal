// The drives' description, mounting and creating images (drives.h). Split
// from drives.c, whose sector I/O runs from SRAM: this runs only when a
// disk is changed, so it stays in flash (cold code).

#include "drives.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "drives_internal.h"
#include "dvt_macros.h"
#include "ff.h"

static const drives_config_t no_drives = {.dir = "/", .ext = ""};
static const drives_config_t *config = &no_drives;

// The file worked on, not a drive's: too big for the small stack.
static FIL work;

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
	if (d >= config->drives) {
		return false;
	}
	const uint32_t takes = config->slots[d].formats;
	return f & DRIVES_DMK ? takes & DRIVES_TAKES_DMK : drives_geometry(f) && takes & DRIVES_TAKES(f & ~DRIVES_PROTECTED);
}

bool drives_restarts(unsigned drive, drives_format_t f) {
	const drives_slot_t *s = drives_slot(drive);
	return s && s->fixed && !(config->changeable && config->changeable(drive, f));
}

const char *drives_dir(void) {
	return config->dir;
}

const char *drives_ext(void) {
	return config->ext;
}

const char *drives_more_ext(unsigned i) {
	return i < DRIVES_MORE ? config->more[i].ext : NULL;
}

unsigned drives_kind(unsigned d) {
	const drives_geometry_t *g = drives_geometry(drives_format(d));
	return g ? g->kind : 0;
}

bool drives_read_only(unsigned d) {
	const drives_geometry_t *g = drives_geometry(drives_format(d));
	return g && (g->read_only || (!drives_table[d].ram && !(drives_table[d].file.flag & FA_WRITE)));
}

bool drives_make_dir(void) {
	FRESULT r = f_mkdir(config->dir);
	return r == FR_OK || r == FR_EXIST;
}

void drives_image_path(char path[DRIVES_PATH_MAX], const char *upper) {
	snprintf(path, DRIVES_PATH_MAX, "%s/%.8s.%s", config->dir, upper, config->ext);
	FILINFO info;
	if (!drives_more_ext(0) || f_stat(path, &info) != FR_NO_FILE) {
		return;
	}
	for (unsigned i = 0; drives_more_ext(i); ++i) {
		char other[DRIVES_PATH_MAX];
		snprintf(other, sizeof other, "%s/%.8s.%s", config->dir, upper, drives_more_ext(i));
		if (f_stat(other, &info) == FR_OK) {
			strcpy(path, other);
			return;
		}
	}
}

const drives_geometry_t *drives_geometry(drives_format_t f) {
	if (!(f & DRIVES_DMK)) {
		f &= (drives_format_t)~DRIVES_PROTECTED;
	}
	return f > DRIVES_NONE && f <= config->formats ? &config->geometry[f - 1] : NULL;
}

// The format of an image of size bytes, DRIVES_NONE if none: one of that
// size, else one taking any size that this one is (a whole number of its
// sectors, its least size at least). kind: its extension's.
static drives_format_t format_of_size(FSIZE_t size, unsigned kind) {
	for (drives_format_t f = 1; f <= config->formats; ++f) {
		const drives_geometry_t *g = drives_geometry(f);
		if (!g->any_size && g->kind == kind && size == (FSIZE_t)g->size + g->before + g->after) {
			return f;
		}
	}
	for (drives_format_t f = 1; f <= config->formats; ++f) {
		const drives_geometry_t *g = drives_geometry(f);
		if (g->any_size && g->kind == kind && size >= g->size && size % g->sector_size == 0) { // FAT32: under 4 GB
			return f;
		}
	}
	return DRIVES_NONE;
}

// The kind of the extension path ends in.
static unsigned kind_of(const char *path) {
	const char *dot = strrchr(path, '.');
	for (unsigned i = 0; dot && drives_more_ext(i); ++i) {
		if (strcmp(dot + 1, drives_more_ext(i)) == 0) {
			return config->more[i].kind;
		}
	}
	return 0;
}

// ---- DMK images: the header's bytes

#define DMK_PROTECT 0 // FF: write protected
#define DMK_TRACKS 1
#define DMK_LENGTH 2  // of a track, 2 bytes
#define DMK_OPTIONS 4
#define DMK_OPT_ONE_SIDE 0x10
#define DMK_OPT_SINGLE 0x40     // single density only, its bytes once
#define DMK_OPT_NO_DENSITY 0x80 // the density is not said; bytes once
#define DMK_REAL_DISK 12 // 4 bytes: not 0 in a file that stands for a PC's floppy drive
#define DMK_LENGTH_MAX 0x4000u

// The DMK the open file is, and its format; DRIVES_NONE if it is none, or
// cut short.
static drives_format_t dmk_format(FIL *file, drives_dmk_t *k) {
	uint8_t h[DRIVES_DMK_HEADER + 2]; // and the first track's first pointer
	UINT n;
	if (f_lseek(file, 0) != FR_OK || f_read(file, h, sizeof h, &n) != FR_OK || n != sizeof h) {
		return DRIVES_NONE;
	}
	const uint8_t options = h[DMK_OPTIONS];
	*k = (drives_dmk_t){
		.tracks = h[DMK_TRACKS],
		.sides = options & DMK_OPT_ONE_SIDE ? 1 : 2,
		.track_len = (uint16_t)(h[DMK_LENGTH] | h[DMK_LENGTH + 1] << 8),
		.once = options & (DMK_OPT_SINGLE | DMK_OPT_NO_DENSITY),
		.write_protected = h[DMK_PROTECT] != 0,
	};
	static const uint8_t none[4];
	if ((h[DMK_PROTECT] != 0 && h[DMK_PROTECT] != 0xff) || memcmp(h + DMK_REAL_DISK, none, sizeof none) != 0 ||
		k->tracks == 0 || k->tracks > DRIVES_DMK_TRACKS || k->track_len <= DRIVES_DMK_TABLE ||
		k->track_len > DMK_LENGTH_MAX ||
		f_size(file) < DRIVES_DMK_HEADER + (uint32_t)k->tracks * k->sides * k->track_len) {
		return DRIVES_NONE;
	}
	const unsigned first = h[DRIVES_DMK_HEADER] | h[DRIVES_DMK_HEADER + 1] << 8;
	return (drives_format_t)(DRIVES_DMK | k->tracks | (k->sides == 2 ? DRIVES_DMK_TWO_SIDES : 0) |
		(first == 0 ? DRIVES_DMK_BLANK : first & 0x8000 ? 0 : DRIVES_DMK_SINGLE) |
		(k->write_protected ? DRIVES_PROTECTED : 0));
}

static void dmk_header(uint8_t h[DRIVES_DMK_HEADER], const drives_geometry_t *g) {
	memset(h, 0, DRIVES_DMK_HEADER);
	h[DMK_TRACKS] = (uint8_t)g->tracks;
	h[DMK_LENGTH] = (uint8_t)DRIVES_DMK_TRACK;
	h[DMK_LENGTH + 1] = DRIVES_DMK_TRACK >> 8;
	h[DMK_OPTIONS] = g->sides == 1 ? DMK_OPT_ONE_SIDE : 0;
}

// ---- hard disks with a header (HDV): Matthew Reed's, as xtrs's reed.h has
// it (Copyright (c) 1998-2008, Timothy P. Mann, MIT-style,
// docs/licenses/xtrs.txt); what is made of it as FreHD's open_drive (Frederic
// Vecoven's trs_hard.c, looked at for that).

#define HDV_ID 0 // 56 CB
#define HDV_VERSION 2
#define HDV_CHECKSUM 3
#define HDV_BLOCKS 4
#define HDV_MB4 5
#define HDV_FLAG1 7 // bit 7: write protected
#define HDV_CREATOR 10
#define HDV_HEADS 26     // FreHD's; 0: the sectors by 32
#define HDV_DPARM 27     // bits 0-1: the cylinders' bits 8-9 (FreHD)
#define HDV_CYLINDERS 28 // 0: 256
#define HDV_SECTORS 29   // in a cylinder, 0: 256
#define HDV_GRANULES 30  // the same
#define HDV_DIRECTORY 31 // the directory's cylinder
#define HDV_LABEL 32
#define HDV_HEADS_MAX 8
#define HDV_PROTECTED 0x80

static void hdv_checksum(uint8_t *h) {
	uint8_t sum = 0;
	for (unsigned i = 0; i < HDV_LABEL; ++i) {
		sum = (uint8_t)(sum + (i == HDV_CHECKSUM ? 0 : h[i]));
	}
	h[HDV_CHECKSUM] = sum ^ 0x4c;
}

static void hdv_header(uint8_t h[DRIVES_HDV_HEADER], const drives_geometry_t *g) {
	memset(h, 0, DRIVES_HDV_HEADER);
	h[HDV_ID] = 0x56;
	h[HDV_ID + 1] = 0xcb;
	h[HDV_VERSION] = 0x10;
	h[HDV_BLOCKS] = 1;
	h[HDV_MB4] = 4;
	h[HDV_CREATOR] = 0x42; // xtrs's mkdisk: a number of our own would say no more
	h[HDV_DPARM] = (uint8_t)(g->tracks >> 8 & 3);
	h[HDV_CYLINDERS] = (uint8_t)g->tracks;
	h[HDV_SECTORS] = (uint8_t)(g->sides * g->sectors);
	h[HDV_GRANULES] = 8;
	h[HDV_DIRECTORY] = 1;
	hdv_checksum(h);
}

// The hard disk the open file is, and its format: the entry of its size, else
// the one of its kind with any_size. DRIVES_NONE if it is none.
static drives_format_t hdv_format(FIL *file, unsigned kind, drives_hdv_t *k) {
	uint8_t h[HDV_LABEL];
	UINT n;
	if (f_lseek(file, 0) != FR_OK || f_read(file, h, sizeof h, &n) != FR_OK || n != sizeof h ||
		f_size(file) < DRIVES_HDV_HEADER || h[HDV_ID] != 0x56 || h[HDV_ID + 1] != 0xcb ||
		(h[HDV_VERSION] != 0x10 && h[HDV_VERSION] != 0x11)) {
		return DRIVES_NONE;
	}
	const unsigned cylinders = (h[HDV_DPARM] & 3u) << 8 | h[HDV_CYLINDERS], sectors = h[HDV_SECTORS] ? h[HDV_SECTORS] : 256u;
	const unsigned heads = h[HDV_HEADS] ? h[HDV_HEADS] : sectors / DRIVES_HDV_SECTORS;
	if (!heads || heads > HDV_HEADS_MAX || sectors % heads || sectors / heads > 255 ||
		(!h[HDV_HEADS] && sectors % DRIVES_HDV_SECTORS)) {
		return DRIVES_NONE;
	}
	*k = (drives_hdv_t){.cylinders = (uint16_t)(cylinders ? cylinders : 256), .heads = (uint8_t)heads,
		.sectors = (uint8_t)(sectors / heads)};
	drives_format_t any = DRIVES_NONE;
	for (drives_format_t f = 1; f <= config->formats; ++f) {
		const drives_geometry_t *g = drives_geometry(f);
		if (!g->hdv || g->kind != kind) {
			continue;
		}
		if (g->any_size) {
			any = f;
		} else if (g->tracks == k->cylinders && g->sides == k->heads && g->sectors == k->sectors) {
			any = f;
			break;
		}
	}
	return any && h[HDV_FLAG1] & HDV_PROTECTED ? any | DRIVES_PROTECTED : any;
}

// As long as its header says, if the card has the room: mounted files do not
// grow, and other emulators' are short until all of it was formatted.
static void hdv_grow(FIL *file, const drives_hdv_t *k) {
	const FSIZE_t old = f_size(file);
	const FSIZE_t whole = DRIVES_HDV_HEADER + (FSIZE_t)k->cylinders * k->heads * k->sectors * 256u;
	if (old >= whole || !(file->flag & FA_WRITE)) {
		return;
	}
	if (f_lseek(file, whole) != FR_OK || f_tell(file) != whole) {
		if (f_lseek(file, old) == FR_OK) {
			f_truncate(file);
		}
	}
	f_sync(file);
}

// Whether files of this kind have such a header.
static bool hdv_kind(unsigned kind) {
	for (drives_format_t f = 1; f <= config->formats; ++f) {
		if (drives_geometry(f)->hdv && drives_geometry(f)->kind == kind) {
			return true;
		}
	}
	return false;
}

// The format of an open file of this kind, and what its header tells.
static drives_format_t format_of(FIL *file, unsigned kind, drives_dmk_t *dmk, drives_hdv_t *hdv) {
	return hdv_kind(kind) ? hdv_format(file, kind, hdv)
		: config->dmk && !kind ? dmk_format(file, dmk) : format_of_size(f_size(file), kind);
}

bool drives_can_protect(void) {
	return config->dmk;
}

void drives_format_text(drives_format_t f, char text[DRIVES_TEXT_MAX]) {
	if (f & DRIVES_DMK) {
		snprintf(text, DRIVES_TEXT_MAX, "%u tracks, %s, %s%s", f & DRIVES_DMK_TRACKS,
			f & DRIVES_DMK_TWO_SIDES ? "2 sides" : "1 side", f & DRIVES_DMK_BLANK ? "blank"
			: f & DRIVES_DMK_SINGLE ? "SD" : "DD", f & DRIVES_PROTECTED ? ", protected" : "");
		return;
	}
	const drives_geometry_t *g = drives_geometry(f);
	snprintf(text, DRIVES_TEXT_MAX, "%s%s", g ? g->name : config->dmk ? "not a whole disk image" : "not a disk image",
		g && f & DRIVES_PROTECTED ? ", protected" : "");
}

drives_format_t drives_format_fit(size_t size) {
	drives_format_t best = DRIVES_NONE;
	for (drives_format_t f = 1; f <= config->formats; ++f) {
		uint32_t n = drives_geometry(f)->size;
		if (!drives_geometry(f)->any_size && n <= size && (!best || n > drives_geometry(best)->size)) {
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
	ramdisk.format = memory && g && !config->dmk ? f : DRIVES_NONE;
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

#define ROUGH 0x100000u // what is written of a new drives_geometry_t.rough
#define CLUSTERS 0x400000u // its clusters: so many bytes of them between two calls of progress
#define WRITTEN 256u // a byte written takes as long as those of about this many

// Map the clusters of drive d's file for fast seeks, if they fit.
static bool map_into(FIL *file, DWORD *map, unsigned words) {
	map[0] = words;
	file->cltbl = map;
	if (f_lseek(file, CREATE_LINKMAP) == FR_OK) {
		return true;
	}
	file->cltbl = NULL;
	return false;
}

static void map_clusters(unsigned d) {
	drive_t *v = &drives_table[d];
	if (map_into(&v->file, v->map, DRIVE_MAP_WORDS)) {
		return;
	}
#if PSRAM_BANKS || defined(DVT_TESTING)
	static DWORD large[DRIVES][DRIVE_LARGE_MAP_WORDS] DVT_PSRAM_BSS(drivemount);
	map_into(&v->file, large[d], DRIVE_LARGE_MAP_WORDS);
#endif
}

// Drive d has the image upper of format f: in memory ram, or its file open.
static void mounted(unsigned d, const char *upper, drives_format_t f, uint8_t *ram) {
	drive_t *v = &drives_table[d];
	v->geometry = drives_geometry(f);
	v->sectors = !v->geometry ? 0
		: ram || !v->geometry->any_size ? v->geometry->size / v->geometry->sector_size
		: (uint32_t)((f_size(&v->file) - v->geometry->before) / v->geometry->sector_size);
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
	drives_dmk_t dmk;
	drives_hdv_t hdv;
	drives_format_t f = format_of(file, kind_of(path), &dmk, &hdv);
	if (!drives_takes(d, f)) {
		f_close(file);
		return f ? DRIVES_WRONG_KIND : DRIVES_BAD_IMAGE;
	}
	if (f & DRIVES_DMK) {
		if (!(file->flag & FA_WRITE)) {
			dmk.write_protected = true;
			f |= DRIVES_PROTECTED;
		}
		drives_table[d].dmk = dmk;
	} else if (drives_geometry(f)->hdv) {
		if (!(file->flag & FA_WRITE)) {
			f |= DRIVES_PROTECTED;
		} else if (f & DRIVES_PROTECTED) { // FatFs then refuses every write
			f_close(file);
			if (f_open(file, path, FA_READ) != FR_OK) {
				return DRIVES_IO_ERROR;
			}
		} else {
			hdv_grow(file, &hdv);
		}
		drives_table[d].hdv = hdv;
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

// The new file of an image name of format f, open in work.
static drives_result_t new_file(const char *name, drives_format_t f, char path[DRIVES_PATH_MAX]) {
	char upper[DRIVES_NAME_MAX + 1];
	const drives_geometry_t *g = drives_geometry(f);
	if (!g || g->any_size || g->read_only || !drives_normalize(name, upper)) {
		return DRIVES_NOT_FOUND;
	}
	if (strcmp(upper, DRIVES_RAMDISK) == 0) {
		return DRIVES_EXISTS;
	}
	if (!drives_make_dir()) {
		return DRIVES_IO_ERROR;
	}
	FILINFO info;
	drives_image_path(path, upper); // an image of another kind has the name too
	if (f_stat(path, &info) == FR_OK) {
		return DRIVES_EXISTS;
	}
	for (unsigned i = 0; g->kind && drives_more_ext(i); ++i) {
		if (config->more[i].kind == g->kind) {
			snprintf(path, DRIVES_PATH_MAX, "%s/%.8s.%s", config->dir, upper, drives_more_ext(i));
			break;
		}
	}
	FRESULT r = f_open(&work, path, FA_WRITE | FA_CREATE_NEW);
	if (r == FR_EXIST) {
		return DRIVES_EXISTS;
	}
	return r == FR_OK ? DRIVES_OK : DRIVES_IO_ERROR;
}

drives_result_t drives_create_hdv(const char *name, uint8_t buf[DRIVES_HDV_HEADER]) {
	drives_format_t largest = DRIVES_NONE;
	for (drives_format_t f = 1; f <= config->formats; ++f) {
		const drives_geometry_t *g = drives_geometry(f);
		if (g->hdv && !g->any_size && (!largest || g->size > drives_geometry(largest)->size)) {
			largest = f;
		}
	}
	char path[DRIVES_PATH_MAX];
	const drives_result_t made = new_file(name, largest, path);
	if (made != DRIVES_OK) {
		return made;
	}
	UINT written;
	hdv_header(buf, drives_geometry(largest));
	const bool ok = f_write(&work, buf, DRIVES_HDV_HEADER, &written) == FR_OK && written == DRIVES_HDV_HEADER;
	if (f_close(&work) != FR_OK || !ok) {
		f_unlink(path);
		return DRIVES_IO_ERROR;
	}
	return DRIVES_OK;
}

drives_result_t drives_create(const char *name, drives_format_t f, uint8_t *buf, size_t buf_size,
	drives_progress_t progress, void *ctx) {
	char path[DRIVES_PATH_MAX];
	const drives_geometry_t *g = drives_geometry(f);
	const drives_result_t made = new_file(name, f, path);
	if (made != DRIVES_OK) {
		return made;
	}
	const bool dmk = config->dmk && !g->kind;
	bool ok = true;
	const uint32_t size = g->rough && g->size > ROUGH ? ROUGH : g->size;
	// A cylinder's bytes, where the middle one is written too (drives_config_t.fresh).
	const uint32_t middle = config->fresh && g->hdv && size < g->size
		? (uint32_t)g->sides * g->sectors * g->sector_size : 0;
	// Its clusters first, a piece at a time: seconds for 2 GB. The progress
	// then counts both, in KB.
	const uint32_t whole = g->size + g->before;
	const uint32_t clusters = size < g->size ? whole / 1024 : 0;
	const uint32_t total = clusters + (clusters ? (size + middle) / 1024 * WRITTEN : size + middle);
	for (uint32_t at = 0; ok && clusters && at < whole;) {
		at = whole - at > CLUSTERS ? at + CLUSTERS : whole;
		ok = f_lseek(&work, at) == FR_OK && f_tell(&work) == at;
		if (progress) {
			progress(ctx, at / 1024, total);
		}
	}
	ok = ok && f_lseek(&work, 0) == FR_OK;
	if (g->hdv) {
		UINT written;
		hdv_header(buf, g);
		ok = ok && f_write(&work, buf, DRIVES_HDV_HEADER, &written) == FR_OK && written == DRIVES_HDV_HEADER;
	}
	memset(buf, config->blank, buf_size);
	if (dmk) {
		dmk_header(buf, g);
	}
	for (uint32_t done = 0; ok && done < size + middle;) {
		// The first part, then the middle cylinder.
		const uint32_t end = done < size ? size : size + middle;
		const uint32_t at = done < size ? done : g->tracks / 2u * middle + (done - size);
		const UINT n = end - done < buf_size ? (UINT)(end - done) : (UINT)buf_size;
		if (middle && done == size) {
			ok = f_lseek(&work, g->before + at) == FR_OK;
		}
		if (config->fresh && g->sector_size) {
			memset(buf, config->blank, n);
			for (UINT i = 0; i + g->sector_size <= n; i += g->sector_size) {
				config->fresh(g, (at + i) / g->sector_size, buf + i);
			}
		}
		UINT written;
		ok = ok && f_write(&work, buf, n, &written) == FR_OK && written == n;
		done += n;
		if (dmk) {
			memset(buf, 0, DRIVES_DMK_HEADER);
		}
		if (progress) {
			progress(ctx, clusters ? clusters + done / 1024 * WRITTEN : done, total);
		}
	}
	ok = f_close(&work) == FR_OK && ok;
	if (!ok) {
		f_unlink(path);
		return DRIVES_IO_ERROR;
	}
	return DRIVES_OK;
}

drives_format_t drives_image_format(const char *name) {
	uint32_t size;
	return drives_image_look(name, &size);
}

drives_format_t drives_image_look(const char *name, uint32_t *size) {
	*size = 0;
	char upper[DRIVES_NAME_MAX + 1], path[DRIVES_PATH_MAX];
	FILINFO info;
	if (!drives_normalize(name, upper)) {
		return DRIVES_NONE;
	}
	if (strcmp(upper, DRIVES_RAMDISK) == 0) {
		const drives_geometry_t *g = drives_geometry(ramdisk.format);
		*size = g ? g->size : 0;
		return ramdisk.format;
	}
	drives_image_path(path, upper);
	if (f_stat(path, &info) != FR_OK) {
		return DRIVES_NONE;
	}
	*size = (uint32_t)info.fsize;
	const unsigned kind = kind_of(path);
	if ((config->dmk && !kind) || hdv_kind(kind)) {
		drives_dmk_t dmk;
		drives_hdv_t hdv;
		if (f_open(&work, path, FA_READ) != FR_OK) {
			return DRIVES_NONE;
		}
		drives_format_t f = format_of(&work, kind, &dmk, &hdv);
		f_close(&work);
		return f && info.fattrib & AM_RDO ? f | DRIVES_PROTECTED : f;
	}
	return format_of_size(info.fsize, kind);
}

drives_result_t drives_protect(const char *name, bool on) {
	char upper[DRIVES_NAME_MAX + 1], path[DRIVES_PATH_MAX];
	const drives_format_t f = drives_image_format(name);
	const bool hdv = !(f & DRIVES_DMK) && drives_geometry(f) && drives_geometry(f)->hdv;
	if (!(f & DRIVES_DMK || hdv) || !drives_normalize(name, upper)) {
		return DRIVES_NOT_FOUND;
	}
	unsigned d = 0;
	while (d < DRIVES && !(drives_name(d) && strcmp(drives_name(d), upper) == 0)) {
		++d;
	}
	drives_unmount(d); // none on DRIVES
	drives_image_path(path, upper);
	uint8_t h[HDV_LABEL]; // an HDV's, whose checksum is of these; of a DMK only the first
	const UINT size = hdv ? sizeof h : 1;
	UINT n = 0;
	bool ok = f_open(&work, path, FA_READ | FA_WRITE) == FR_OK;
	if (ok) {
		ok = f_read(&work, h, size, &n) == FR_OK && n == size && f_lseek(&work, 0) == FR_OK;
		if (hdv) {
			h[HDV_FLAG1] = on ? h[HDV_FLAG1] | HDV_PROTECTED : h[HDV_FLAG1] & (uint8_t)~HDV_PROTECTED;
			hdv_checksum(h);
		} else {
			h[DMK_PROTECT] = on ? 0xff : 0;
		}
		ok = ok && f_write(&work, h, size, &n) == FR_OK && n == size;
		ok = f_close(&work) == FR_OK && ok;
	}
	if (d < DRIVES) {
		drives_mount(d, upper);
	}
	return ok ? DRIVES_OK : DRIVES_IO_ERROR;
}
