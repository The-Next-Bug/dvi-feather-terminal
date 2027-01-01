#ifndef DRIVES_INTERNAL_H
#define DRIVES_INTERNAL_H

// What drives.c (sector I/O, in SRAM) and drivemount.c (mounting, cold
// code) share.

#include "drives.h"
#include "ff.h"

// FatFs's fast seek (bd c0e.8.3): where the file's clusters are, so that a
// seek does not read the FAT. It matters: FatFs has one sector buffer for
// the FAT and the data, so a random sector of an 8 MB disk cost 2.4 card
// reads with 32 KB clusters and 7 with 4 KB ones, now 1. Two words for
// each piece the file is in and two more: 16 for up to 7 pieces. A file in
// more has a map in the PSRAM, on boards with one, for up to 511. In still
// more it is read without: a seek back follows the FAT from its start, 512
// card reads near the end of 2 GB with 32 KB clusters.
#define DRIVE_MAP_WORDS 16
#define DRIVE_LARGE_MAP_WORDS 1024

typedef struct {
	FIL file; // unused for the RAM disk
	DWORD map[DRIVE_MAP_WORDS]; // file.cltbl, where used
	const drives_geometry_t *geometry; // of format; NULL for a DMK
	union {
		drives_dmk_t dmk; // a DMK's
		drives_hdv_t hdv; // a hard disk's with a header
	};
	uint8_t *ram;           // the RAM disk's memory, NULL for a file
	drives_format_t format; // DRIVES_NONE: not mounted
	uint32_t sectors;       // a flat image's, in all
	bool dirty;
	uint8_t mounts; // images mounted on it (mod 256)
	char name[DRIVES_NAME_MAX + 1];
} drive_t;

extern drive_t drives_table[DRIVES];

#endif
