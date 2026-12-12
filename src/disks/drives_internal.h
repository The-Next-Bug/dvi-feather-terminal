#ifndef DRIVES_INTERNAL_H
#define DRIVES_INTERNAL_H

// What drives.c (sector I/O, in SRAM) and drivemount.c (mounting, cold
// code) share.

#include "drives.h"
#include "ff.h"

typedef struct {
	FIL file; // unused for the RAM disk
	const drives_geometry_t *geometry; // of format
	uint8_t *ram;           // the RAM disk's memory, NULL for a file
	drives_format_t format; // DRIVES_NONE: not mounted
	bool dirty;
	uint8_t mounts; // images mounted on it (mod 256)
	char name[DRIVES_NAME_MAX + 1];
} drive_t;

extern drive_t drives_table[DRIVES];

#endif
