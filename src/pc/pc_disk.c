// The IDE drives (bd adn.2): src/disks' drives, images of 512-byte sectors
// of any size, as the BlockDevice Tiny386's IDE reads and writes. Each
// sector is done before the call returns (a card read is quick enough for
// that, and the guest sees no time pass).

#include <stddef.h>

#include "drives.h"
#include "ide.h"
#include "pc_internal.h"

#define SECTOR 512

typedef struct {
	BlockDevice bs;
	int drive;
} disk_t;

static disk_t disks[PC_IDE_DRIVES];

static int64_t sector_count(BlockDevice *bs) {
	return drives_sectors((unsigned)((disk_t *)bs->opaque)->drive);
}

// The usual translation for the BIOS: 16 heads and 63 sectors a track,
// cylinders up to 16383 (8 GB); a smaller disk takes fewer heads.
static int chs(BlockDevice *bs, int *cylinders, int *heads, int *sectors) {
	uint32_t n = drives_sectors((unsigned)((disk_t *)bs->opaque)->drive);
	int h = 16;
	while (h > 1 && n / ((uint32_t)h * 63u) < 64) { // a small image: whole cylinders
		h /= 2;
	}
	uint32_t c = n / ((uint32_t)h * 63u);
	*cylinders = c > 16383 ? 16383 : c ? (int)c : 1;
	*heads = h;
	*sectors = 63;
	return 0;
}

static int read_sectors(BlockDevice *bs, uint64_t sector, uint8_t *buf, int n,
                        BlockDeviceCompletionFunc *cb, void *opaque) {
	(void)cb;
	(void)opaque;
	unsigned d = (unsigned)((disk_t *)bs->opaque)->drive;
	for (int i = 0; i < n; ++i) {
		if (sector + (unsigned)i > UINT32_MAX ||
		    drives_read_lba(d, (uint32_t)(sector + (unsigned)i), buf + i * SECTOR) != DRIVES_ST_OK) {
			return -1;
		}
	}
	return 0;
}

static int write_sectors(BlockDevice *bs, uint64_t sector, const uint8_t *buf, int n,
                         BlockDeviceCompletionFunc *cb, void *opaque) {
	(void)cb;
	(void)opaque;
	unsigned d = (unsigned)((disk_t *)bs->opaque)->drive;
	for (int i = 0; i < n; ++i) {
		if (sector + (unsigned)i > UINT32_MAX ||
		    drives_write_lba(d, (uint32_t)(sector + (unsigned)i), buf + i * SECTOR) != DRIVES_ST_OK) {
			return -1;
		}
	}
	return 0;
}

BlockDevice *pc_disk(unsigned n, int drive) {
	if (n >= PC_IDE_DRIVES || drive < 0 || drives_sectors((unsigned)drive) == 0) {
		return NULL;
	}
	disk_t *k = &disks[n];
	k->drive = drive;
	k->bs.get_sector_count = sector_count;
	k->bs.get_chs = chs;
	k->bs.read_async = read_sectors;
	k->bs.write_async = write_sectors;
	k->bs.opaque = k;
	return &k->bs;
}
