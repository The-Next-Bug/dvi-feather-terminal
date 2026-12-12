#ifndef CPMDISKS_H
#define CPMDISKS_H

// The CP/M machine's disks for drives.h: images in /DISKS80, NAME.DSK, on
// drives A-H, of 128-byte sectors:
//
//   DRIVES_FLOPPY  8" SSSD, 77 tracks x 26 sectors     256256 bytes (picosim)
//   DRIVES_HD4     4 MB, 255 tracks x 128 sectors     4177920 bytes (z80pack's)
//   DRIVES_HD8     8 MB, 256 tracks x 255 sectors     8355840 bytes
//
// The BIOS (src/machine/cpm) reads a drive's format from the controller
// (port 8) to pick its disk parameters: the numbers are the Z80's too.

#include "drives.h"

enum {
	DRIVES_FLOPPY = 1,
	DRIVES_HD4,
	DRIVES_HD8,
};

#define DRIVES_SECTOR 128 // bytes, every format

extern const drives_config_t cpm_disks;

// Sector I/O for the machine's FDC (one side, sectors from 1). Return FDC
// status codes (sd-fdc.h: 0 = OK), which drives_status_t's are.
static inline uint8_t drives_read(unsigned drive, unsigned track, unsigned sector, uint8_t buf[DRIVES_SECTOR]) {
	return drives_read_sector(drive, track, 0, sector, buf, DRIVES_SECTOR, NULL);
}

static inline uint8_t drives_write(unsigned drive, unsigned track, unsigned sector,
	const uint8_t buf[DRIVES_SECTOR]) {
	return drives_write_sector(drive, track, 0, sector, buf, NULL);
}

#endif
