// FatFs disk I/O for the host tests: volumes in RAM buffers
// (diskio_ram.h), standing in for the SD card (drive 0) and a USB stick
// (drive 1).

#include "diskio_ram.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "ff.h"
#include "diskio.h"

#define DRIVES 2

static struct {
	uint8_t *ram;
	size_t sectors;
} drive[DRIVES];
static unsigned max_write, reads;
static bool fail_reads, fail_writes, pulled;

void diskio_ram_pull(bool out) {
	pulled = out;
}

void diskio_ram_fail_reads(bool on) {
	fail_reads = on;
}

void diskio_ram_fail_writes(bool on) {
	fail_writes = on;
}

void diskio_ram_init_drive(unsigned pdrv, size_t sectors) {
	if (pdrv >= DRIVES) {
		return;
	}
	free(drive[pdrv].ram);
	drive[pdrv].ram = calloc(sectors, 512);
	drive[pdrv].sectors = drive[pdrv].ram ? sectors : 0;
}

void diskio_ram_free_drive(unsigned pdrv) {
	if (pdrv >= DRIVES) {
		return;
	}
	free(drive[pdrv].ram);
	drive[pdrv].ram = NULL;
	drive[pdrv].sectors = 0;
}

void diskio_ram_init(size_t sectors) {
	diskio_ram_init_drive(0, sectors);
}

void diskio_ram_free(void) {
	diskio_ram_free_drive(0);
	diskio_ram_free_drive(1);
}

static struct {
	uint8_t *ram;
	size_t sectors;
} saved[DRIVES];

void diskio_ram_save(unsigned pdrv) {
	if (pdrv >= DRIVES || !drive[pdrv].ram) {
		return;
	}
	free(saved[pdrv].ram);
	saved[pdrv].ram = malloc(drive[pdrv].sectors * 512);
	saved[pdrv].sectors = saved[pdrv].ram ? drive[pdrv].sectors : 0;
	if (saved[pdrv].ram) {
		memcpy(saved[pdrv].ram, drive[pdrv].ram, drive[pdrv].sectors * 512);
	}
}

void diskio_ram_restore(unsigned pdrv) {
	if (pdrv >= DRIVES || !saved[pdrv].ram) {
		return;
	}
	if (drive[pdrv].sectors != saved[pdrv].sectors || !drive[pdrv].ram) {
		free(drive[pdrv].ram);
		drive[pdrv].ram = malloc(saved[pdrv].sectors * 512);
		drive[pdrv].sectors = drive[pdrv].ram ? saved[pdrv].sectors : 0;
	}
	if (drive[pdrv].ram) {
		memcpy(drive[pdrv].ram, saved[pdrv].ram, saved[pdrv].sectors * 512);
	}
}

unsigned diskio_ram_reads(void) {
	unsigned n = reads;
	reads = 0;
	return n;
}

unsigned diskio_ram_max_write(void) {
	unsigned n = max_write;
	max_write = 0;
	return n;
}

static bool present(BYTE pdrv) {
	return pdrv < DRIVES && drive[pdrv].ram && !(pdrv == 0 && pulled);
}

DSTATUS disk_status(BYTE pdrv) {
	return present(pdrv) ? 0 : STA_NOINIT;
}

DSTATUS disk_initialize(BYTE pdrv) {
	return disk_status(pdrv);
}

DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count) {
	if (!present(pdrv)) {
		return RES_NOTRDY;
	}
	if (fail_reads) {
		return RES_ERROR;
	}
	if (sector + count > drive[pdrv].sectors) {
		return RES_PARERR;
	}
	++reads;
	memcpy(buff, drive[pdrv].ram + sector * 512, count * 512u);
	return RES_OK;
}

// sdformat.c's, where the test has dvt_disks; tests without it (the
// TRS-80's must not have dvt_machine) get this one, always NULL.
__attribute__((weak)) void (*sdformat_wrote)(unsigned count);

DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count) {
	if (!present(pdrv)) {
		return RES_NOTRDY;
	}
	if (sector + count > drive[pdrv].sectors) {
		return RES_PARERR;
	}
	if (fail_writes) {
		return RES_ERROR;
	}
	memcpy(drive[pdrv].ram + sector * 512, buff, count * 512u);
	if (sdformat_wrote) {
		sdformat_wrote(count); // a format's progress, as diskio.c
	}
	if (count > max_write) {
		max_write = count;
	}
	return RES_OK;
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff) {
	if (!present(pdrv)) {
		return RES_NOTRDY;
	}
	switch (cmd) {
	case CTRL_SYNC:
		return RES_OK;
	case GET_SECTOR_COUNT:
		*(LBA_t *)buff = (LBA_t)drive[pdrv].sectors;
		return RES_OK;
	case GET_SECTOR_SIZE:
		*(WORD *)buff = 512;
		return RES_OK;
	case GET_BLOCK_SIZE:
		*(DWORD *)buff = 1;
		return RES_OK;
	default:
		return RES_PARERR;
	}
}

// Files' dates: 1.1.2026 00:00, as FatFs's FF_NORTC_* gave before the
// firmware's clock (the firmware's get_fattime is in src/storage/diskio.c).
DWORD get_fattime(void) {
	return (DWORD)(2026 - 1980) << 25 | 1u << 21 | 1u << 16;
}
