// The drives' sector I/O and state (drives.h): what the emulated machine
// and the main loop call all the time, run from SRAM. Mounting is in
// drivemount.c.

#include "drives.h"

#include <string.h>

#include "drives_internal.h"

#define FLUSH_DELAY_MS 250

_Static_assert(FF_FS_TINY, "start() relies on it");

drive_t drives_table[DRIVES];

static uint32_t last_write_ms;
static uint8_t activity; // bit per drive

const char *drives_name(unsigned d) {
	return d < DRIVES && drives_table[d].format ? drives_table[d].name : NULL;
}

drives_format_t drives_format(unsigned d) {
	return d < DRIVES ? drives_table[d].format : DRIVES_NONE;
}

uint8_t drives_mounts(unsigned d) {
	return d < DRIVES ? drives_table[d].mounts : 0;
}

// Find the sector on drive d: *pos, its offset in the flat image, where a
// file is positioned then; or return why not.
static uint8_t seek(unsigned d, unsigned track, unsigned side, unsigned sector, uint32_t *pos) {
	if (d >= DRIVES) {
		return DRIVES_ST_DRIVE;
	}
	if (!drives_table[d].format) {
		return DRIVES_ST_NO_DISK;
	}
	const drives_geometry_t *g = drives_table[d].geometry;
	if (!g) {
		return DRIVES_ST_SECTOR; // a DMK's: drives_dmk_read
	}
	if (track >= g->tracks || side >= g->sides) {
		return DRIVES_ST_TRACK;
	}
	if (sector < g->first_sector || sector - g->first_sector >= g->sectors) {
		return DRIVES_ST_SECTOR;
	}
	*pos = g->before + (((uint32_t)track * g->sides + side) * g->sectors + sector - g->first_sector) * g->sector_size;
	return DRIVES_ST_OK;
}

// Drive d is accessed at pos: its light, and the file's position.
static uint8_t start(unsigned d, uint32_t pos) {
	activity |= (uint8_t)(1u << d);
	if (drives_table[d].ram) {
		return DRIVES_ST_OK;
	}
	FIL *file = &drives_table[d].file;
	if (f_error(file)) {
		// FatFs refuses a file for good after one card error (bd 35u); the
		// card may answer again. The file holds no data itself (FF_FS_TINY:
		// the volume's window has it, kept if it could not be written), but
		// its place may be half changed: 0 has the seek start from its first
		// cluster.
		file->err = 0;
		file->fptr = 0;
	}
	return f_lseek(file, pos) == FR_OK ? DRIVES_ST_OK : DRIVES_ST_SEEK;
}

uint32_t drives_sectors(unsigned d) {
	return d < DRIVES && drives_table[d].format && drives_table[d].geometry ? drives_table[d].sectors : 0;
}

// Where sector lba of drive d is, as seek, with count of them there.
static uint8_t seek_lba(unsigned d, uint32_t lba, unsigned count, uint32_t *pos) {
	if (d >= DRIVES) {
		return DRIVES_ST_DRIVE;
	}
	if (!drives_table[d].format) {
		return DRIVES_ST_NO_DISK;
	}
	if (!drives_table[d].geometry || lba >= drives_table[d].sectors ||
		count > drives_table[d].sectors - lba) {
		return DRIVES_ST_SECTOR;
	}
	*pos = drives_table[d].geometry->before + lba * drives_table[d].geometry->sector_size;
	return DRIVES_ST_OK;
}

uint8_t drives_read_lba(unsigned d, uint32_t lba, unsigned count, uint8_t *buf) {
	uint32_t pos;
	uint8_t st = seek_lba(d, lba, count, &pos);
	if (st != DRIVES_ST_OK) {
		return st;
	}
	drive_t *v = &drives_table[d];
	const unsigned size = v->geometry->sector_size * count;
	st = start(d, pos);
	if (st != DRIVES_ST_OK) {
		return st;
	}
	if (v->ram) {
		memcpy(buf, v->ram + pos, size);
		return DRIVES_ST_OK;
	}
	UINT n;
	return f_read(&v->file, buf, size, &n) == FR_OK && n == size ? DRIVES_ST_OK : DRIVES_ST_READ;
}

uint8_t drives_write_lba(unsigned d, uint32_t lba, unsigned count, const uint8_t *buf) {
	uint32_t pos;
	uint8_t st = seek_lba(d, lba, count, &pos);
	if (st != DRIVES_ST_OK) {
		return st;
	}
	drive_t *v = &drives_table[d];
	if (v->geometry->read_only) {
		return DRIVES_ST_WRITE;
	}
	const unsigned size = v->geometry->sector_size * count;
	st = start(d, pos);
	if (st != DRIVES_ST_OK) {
		return st;
	}
	if (v->ram) {
		memcpy(v->ram + pos, buf, size);
		return DRIVES_ST_OK;
	}
	UINT n;
	if (f_write(&v->file, buf, size, &n) != FR_OK || n != size) {
		return DRIVES_ST_WRITE;
	}
	v->dirty = true;
	return DRIVES_ST_OK;
}

uint8_t drives_read_sector(unsigned d, unsigned track, unsigned side, unsigned sector,
	uint8_t *buf, size_t room, drives_sector_t *attr) {
	uint32_t pos;
	uint8_t st = seek(d, track, side, sector, &pos);
	if (st != DRIVES_ST_OK) {
		return st;
	}
	drive_t *v = &drives_table[d];
	unsigned size = v->geometry->sector_size;
	if (attr) {
		*attr = (drives_sector_t){.size = (uint16_t)size, .mfm = v->geometry->mfm};
	}
	if (size > room) {
		return DRIVES_ST_ATTR;
	}
	st = start(d, pos);
	if (st != DRIVES_ST_OK) {
		return st;
	}
	if (v->ram) {
		memcpy(buf, v->ram + pos, size);
		return DRIVES_ST_OK;
	}
	UINT n;
	return f_read(&v->file, buf, size, &n) == FR_OK && n == size ? DRIVES_ST_OK : DRIVES_ST_READ;
}

uint8_t drives_write_sector(unsigned d, unsigned track, unsigned side, unsigned sector,
	const uint8_t *buf, const drives_sector_t *attr) {
	uint32_t pos;
	uint8_t st = seek(d, track, side, sector, &pos);
	if (st != DRIVES_ST_OK) {
		return st;
	}
	drive_t *v = &drives_table[d];
	unsigned size = v->geometry->sector_size;
	if (attr && (attr->size != size || attr->mfm != v->geometry->mfm || attr->deleted)) {
		return DRIVES_ST_ATTR;
	}
	if (v->geometry->read_only) {
		return DRIVES_ST_WRITE;
	}
	st = start(d, pos);
	if (st != DRIVES_ST_OK) {
		return st;
	}
	if (v->ram) {
		memcpy(v->ram + pos, buf, size);
		return DRIVES_ST_OK;
	}
	UINT n;
	if (f_write(&v->file, buf, size, &n) != FR_OK || n != size) {
		return DRIVES_ST_WRITE;
	}
	v->dirty = true;
	return DRIVES_ST_OK;
}

bool drives_dmk(unsigned d, drives_dmk_t *dmk) {
	if (!(drives_format(d) & DRIVES_DMK)) {
		return false;
	}
	*dmk = drives_table[d].dmk;
	return true;
}

static uint32_t dmk_pos(const drives_dmk_t *k, unsigned track, unsigned side, unsigned at) {
	return DRIVES_DMK_HEADER + ((uint32_t)track * k->sides + side) * k->track_len + at;
}

// Position drive d's file for n bytes of the track.
static uint8_t dmk_start(unsigned d, unsigned track, unsigned side, unsigned at, size_t n) {
	if (!(drives_format(d) & DRIVES_DMK)) {
		return DRIVES_ST_NO_DISK;
	}
	const drives_dmk_t *k = &drives_table[d].dmk;
	if (track >= k->tracks || side >= k->sides) {
		return DRIVES_ST_TRACK;
	}
	if (at + n > k->track_len) {
		return DRIVES_ST_SECTOR;
	}
	return start(d, dmk_pos(k, track, side, at));
}

uint8_t drives_dmk_read(unsigned d, unsigned track, unsigned side, unsigned at, uint8_t *buf, size_t n) {
	uint8_t st = dmk_start(d, track, side, at, n);
	UINT got;
	if (st != DRIVES_ST_OK) {
		return st;
	}
	return f_read(&drives_table[d].file, buf, (UINT)n, &got) == FR_OK && got == n ? DRIVES_ST_OK : DRIVES_ST_READ;
}

uint8_t drives_dmk_write(unsigned d, unsigned track, unsigned side, unsigned at, const uint8_t *buf, size_t n) {
	uint8_t st = dmk_start(d, track, side, at, n);
	UINT put;
	if (st != DRIVES_ST_OK) {
		return st;
	}
	drives_table[d].dirty = true;
	return f_write(&drives_table[d].file, buf, (UINT)n, &put) == FR_OK && put == n ? DRIVES_ST_OK : DRIVES_ST_WRITE;
}

unsigned drives_dmk_piece(unsigned d, unsigned track, unsigned side, unsigned at) {
	return FF_MAX_SS - dmk_pos(&drives_table[d].dmk, track, side, at) % FF_MAX_SS;
}

bool drives_hdv(unsigned d, drives_hdv_t *hdv) {
	if (!drives_format(d) || !drives_table[d].geometry || !drives_table[d].geometry->hdv) {
		return false;
	}
	*hdv = drives_table[d].hdv;
	return true;
}

uint8_t drives_hdv_header(unsigned d, uint8_t *buf) {
	drives_hdv_t hdv;
	UINT n;
	if (!drives_hdv(d, &hdv)) {
		return DRIVES_ST_NO_DISK;
	}
	uint8_t st = start(d, 0);
	if (st != DRIVES_ST_OK) {
		return st;
	}
	return f_read(&drives_table[d].file, buf, DRIVES_HDV_HEADER, &n) == FR_OK && n == DRIVES_HDV_HEADER
		? DRIVES_ST_OK : DRIVES_ST_READ;
}

void drives_poll(uint32_t now_ms) {
	bool dirty = false;
	for (unsigned d = 0; d < DRIVES; ++d) {
		dirty |= drives_table[d].dirty;
	}
	if (!dirty) {
		last_write_ms = now_ms; // the delay counts from the first write seen
	} else if (now_ms - last_write_ms >= FLUSH_DELAY_MS) {
		drives_flush();
	}
}

bool drives_flush(void) {
	bool ok = true;
	for (unsigned d = 0; d < DRIVES; ++d) {
		if (drives_table[d].dirty) {
			ok = f_sync(&drives_table[d].file) == FR_OK && ok;
			drives_table[d].dirty = false;
		}
	}
	return ok;
}

uint8_t drives_activity(void) {
	uint8_t a = activity;
	activity = 0;
	return a;
}
