#ifndef SDFORMAT_H
#define SDFORMAT_H

// Formatting the SD card (the Drives panel's F): a FAT file system suited to
// the card's size, after the SD Association's layout (FAT12/16 up to
// 2 GB, FAT32 above, clusters on the card's erase blocks), in one MBR
// partition. Cards over 32 GB get FAT32 rather than their exFAT, which
// FatFs would need long file names for.

#include <stddef.h>
#include <stdint.h>

#include "ff.h"

typedef struct {
	MKFS_PARM parm;
	const char *name; // e.g. "FAT32, 32 KB clusters"
} sdformat_t;

// The format for a card of `sectors` 512-byte blocks.
void sdformat_choose(uint32_t sectors, sdformat_t *f);

// How far a format is: sectors written of about total (a guess from the
// card's size: the FATs are most of it), after every write.
typedef void (*sdformat_step_t)(void *ctx, uint32_t done, uint32_t total);

// Format volume path ("" the SD card, "1:" a stick) as f says, with work
// (at least 512 bytes; more is faster) as the buffer, calling step (may be
// NULL) as it goes: a large card takes a minute, which f_mkfs spends in
// one call. The volume is unmounted first; mount it again afterwards.
FRESULT sdformat_run(const char *path, const sdformat_t *f, void *work, size_t len, sdformat_step_t step, void *ctx);

// The disk layer's writes (diskio.c, and the tests' diskio_ram.c) call
// this, when not NULL, with the sectors written: set only while a format
// runs. A pointer (in SRAM), as this file is cold code and disk_write hot.
extern void (*sdformat_wrote)(unsigned count);

#endif
