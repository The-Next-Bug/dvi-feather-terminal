// See trs80_format.h. What is where is the systems' own (lib/lsdos-src,
// utl/Format.asm, and what both FORMATs write); the boot sector is ours.

#include "trs80_format.h"

#include <string.h>

#include "ff.h"

// LDOS's FORMAT makes no more of a hard disk (docs/ideas/trs80.md).
#define CYLINDERS 202u

static void two(uint8_t *p, unsigned v) {
	p[0] = (uint8_t)('0' + v / 10 % 10);
	p[1] = (uint8_t)('0' + v % 10);
}

// The granule allocation table: a byte a cylinder, a bit a granule (4 KB or
// 8 KB, 8 to the cylinder), then what the disk is.
static void allocation(uint8_t *buf, unsigned cylinders, unsigned directory, unsigned heads) {
	buf[0] = 0x01; // BOOT/SYS
	buf[directory] = 0xff;
	memset(buf + cylinders, 0xff, 0xcb - cylinders);
	buf[0xcb] = 0x63; // formatted by 6.3
	buf[0xcc] = (uint8_t)(cylinders - 35);
	buf[0xcd] = 0x8f; // a data disk, the later form of dates, 8 granules
	buf[0xce] = 0xe0; // the master password's hash: PASSWORD
	buf[0xcf] = 0x42;
	memcpy(buf + 0xd0, "HARDDISK  /  /  ", 16);
	const DWORD now = get_fattime();
	two(buf + 0xd8, now >> 21 & 15);
	two(buf + 0xdb, now >> 16 & 31);
	two(buf + 0xde, 80 + (now >> 25));
	buf[0xe0] = 0x0d; // LDOS: no AUTO command
	// LS-DOS: the drive's table as it was
	const uint8_t drive[] = {3, '6', '3', '1', 0x0c, 0x10, 0, (uint8_t)(cylinders - 1),
		heads == 4 ? 0x7f : 0xff, heads == 4 ? 0xef : 0xff, (uint8_t)directory};
	memcpy(buf + 0xf5, drive, sizeof drive);
}

// BOOT/SYS and DIR/SYS, each the first entry of its sector.
static void entry(uint8_t *buf, uint8_t attributes, const char *name, uint8_t sectors, unsigned cylinder, uint8_t granules) {
	buf[0] = attributes;
	memcpy(buf + 5, name, 11);
	buf[16] = 0xf4; // the passwords' hashes
	buf[17] = 0x71;
	buf[20] = sectors;
	buf[22] = (uint8_t)cylinder;
	buf[23] = granules;
	memset(buf + 24, 0xff, 8); // no more extents
}

void trs80_format_fresh(const drives_geometry_t *g, uint32_t lba, uint8_t *buf) {
	if (!g->hdv) {
		return;
	}
	const unsigned cylinders = g->tracks > CYLINDERS ? CYLINDERS : g->tracks;
	const unsigned directory = cylinders / 2;
	if (lba < 2) { // where the directory is, for both systems
		const uint8_t boot[] = {0x00, 0xfe, (uint8_t)directory, 0xf3, 0x18, 0xfe}; // and a stop: no system
		memcpy(buf, boot, sizeof boot);
		return;
	}
	switch (lba - (uint32_t)directory * g->sides * g->sectors) {
	case 0:
		allocation(buf, cylinders, directory, g->sides);
		break;
	case 1: // the hash index table: the two files' names
		buf[0] = 0xa2;
		buf[1] = 0xc4;
		break;
	case 2:
		entry(buf, 0x5e, "BOOT    SYS", 5, 0, 0);
		break;
	case 3:
		entry(buf, 0x5d, "DIR     SYS", 34, directory, 7);
		buf[18] = 0x96; // no user password
		buf[19] = 0x42;
		break;
	default:
		break;
	}
}
