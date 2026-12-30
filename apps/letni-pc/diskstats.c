// Core 0's waits for the card (diskstats.h).

#include "diskstats.h"

#include <stdio.h>
#include <string.h>

#include "hardware/timer.h"

#include "ff.h"
#include "diskio.h"

typedef struct {
	uint32_t us, longest, sectors;
} waits_t;

static waits_t reads, writes, syncs;
static uint32_t longest_ever;

static void note(waits_t *w, uint32_t since, uint32_t sectors) {
	const uint32_t us = timer_hw->timerawl - since;
	w->us += us;
	w->sectors += sectors;
	w->longest = us > w->longest ? us : w->longest;
	longest_ever = us > longest_ever ? us : longest_ever;
}

DRESULT __real_disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count);
DRESULT __real_disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count);
DRESULT __real_disk_ioctl(BYTE pdrv, BYTE cmd, void *buff);
DRESULT __wrap_disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count);
DRESULT __wrap_disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count);
DRESULT __wrap_disk_ioctl(BYTE pdrv, BYTE cmd, void *buff);

DRESULT __wrap_disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count) {
	const uint32_t since = timer_hw->timerawl;
	const DRESULT r = __real_disk_read(pdrv, buff, sector, count);
	note(&reads, since, count);
	return r;
}

DRESULT __wrap_disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count) {
	const uint32_t since = timer_hw->timerawl;
	const DRESULT r = __real_disk_write(pdrv, buff, sector, count);
	note(&writes, since, count);
	return r;
}

DRESULT __wrap_disk_ioctl(BYTE pdrv, BYTE cmd, void *buff) {
	const uint32_t since = timer_hw->timerawl;
	const DRESULT r = __real_disk_ioctl(pdrv, cmd, buff);
	note(&syncs, since, 0);
	return r;
}

void diskstats_text(char *text, size_t n, uint32_t ms) {
	const waits_t r = reads, w = writes, s = syncs;
	memset(&reads, 0, sizeof reads);
	memset(&writes, 0, sizeof writes);
	memset(&syncs, 0, sizeof syncs);
	ms = ms ? ms : 1;
	snprintf(text, n, "rd %luK %lu%% %lums  wr %luK %lu%% %lums  sync %lu%% %lums  max %lums",
		(unsigned long)(r.sectors * 500u / ms), (unsigned long)(r.us / 10u / ms), (unsigned long)(r.longest / 1000u),
		(unsigned long)(w.sectors * 500u / ms), (unsigned long)(w.us / 10u / ms), (unsigned long)(w.longest / 1000u),
		(unsigned long)(s.us / 10u / ms), (unsigned long)(s.longest / 1000u), (unsigned long)(longest_ever / 1000u));
}
