// The IDE drives (bd adn.2): src/disks' drives, images of 512-byte sectors
// of any size, as the BlockDevice Tiny386's IDE reads and writes. Each
// is done before the call returns (a card read is quick enough for
// that, and the guest sees no time pass).

#include <stddef.h>
#include <string.h>

#include "drives.h"
#include "dvt_macros.h"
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

// The guest asks for a sector at a time (SeaBIOS's READ SECTORS), and a card
// takes much longer to start a read than to go on with it, so a read takes
// in what the rest of the command wants (bd adn.24); one that goes on where
// the last ended, as a file's next cluster, a little more. In the PSRAM: core
// 0's, and as fast to copy from as the card is to read.
#define AHEAD 32u    // sectors
#define AHEAD_SEQ 8u // at least, in sequence

static uint8_t ahead[AHEAD * SECTOR] DVT_PSRAM_BSS(pc_disk);
static struct {
	int drive;    // whose
	uint32_t lba; // the first in ahead
	unsigned n;   // 0: none
} have;

static int read_sectors(BlockDevice *bs, uint64_t sector, uint8_t *buf, int n,
                        BlockDeviceCompletionFunc *cb, void *opaque) {
	(void)cb;
	(void)opaque;
	const int d = ((disk_t *)bs->opaque)->drive;
	const uint32_t total = drives_sectors((unsigned)d);
	const unsigned count = (unsigned)n;
	if (sector >= total || count > total - sector || count > AHEAD) {
		return -1;
	}
	const uint32_t lba = (uint32_t)sector;
	const bool ours = have.n && have.drive == d;
	if (!ours || lba < have.lba || lba + count > have.lba + have.n) {
		unsigned want = bs->wanted > n ? (unsigned)bs->wanted : count;
		if (ours && lba == have.lba + have.n && want < AHEAD_SEQ) {
			want = AHEAD_SEQ;
		}
		want = want > AHEAD ? AHEAD : want;
		want = want > total - lba ? total - lba : want;
		have.n = 0;
		if (drives_read_lba((unsigned)d, lba, want, ahead) != DRIVES_ST_OK) {
			// A bad sector further on is not this one's error.
			return drives_read_lba((unsigned)d, lba, count, buf) == DRIVES_ST_OK ? 0 : -1;
		}
		have.drive = d;
		have.lba = lba;
		have.n = want;
	}
	memcpy(buf, ahead + (lba - have.lba) * SECTOR, count * SECTOR);
	return 0;
}

static int write_sectors(BlockDevice *bs, uint64_t sector, const uint8_t *buf, int n,
                         BlockDeviceCompletionFunc *cb, void *opaque) {
	(void)cb;
	(void)opaque;
	const int d = ((disk_t *)bs->opaque)->drive;
	if (sector > UINT32_MAX) {
		return -1;
	}
	const uint32_t lba = (uint32_t)sector;
	if (have.drive == d && lba < have.lba + have.n && have.lba < lba + (unsigned)n) {
		have.n = 0;
	}
	return drives_write_lba((unsigned)d, lba, (unsigned)n, buf) == DRIVES_ST_OK ? 0 : -1;
}

BlockDevice *pc_disk(unsigned n, int drive) {
	if (n >= PC_IDE_DRIVES || drive < 0 || drives_sectors((unsigned)drive) == 0) {
		return NULL;
	}
	have.n = 0; // perhaps another image
	disk_t *k = &disks[n];
	k->drive = drive;
	k->bs.get_sector_count = sector_count;
	k->bs.get_chs = chs;
	k->bs.read_async = read_sectors;
	k->bs.write_async = write_sectors;
	k->bs.opaque = k;
	return &k->bs;
}
