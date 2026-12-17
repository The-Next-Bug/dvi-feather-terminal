#include "sdformat.h"

#include "diskio.h"

#define GIB_SECTORS (1024u * 1024 * 1024 / 512)

void sdformat_choose(uint32_t sectors, sdformat_t *f) {
	// Two FATs, as every SD card comes; 512 root entries on FAT12/16.
	f->parm = (MKFS_PARM){.n_fat = 2};
	if (sectors < 2 * GIB_SECTORS) {
		// SDSC: FAT12 or FAT16 by the cluster count, FatFs's cluster size;
		// the data area on 64 KB.
		f->parm.fmt = FM_FAT;
		f->parm.align = 128;
		f->name = "FAT12/16";
		return;
	}
	// SDHC/SDXC: FAT32, the data area on 4 MB (the cards' allocation unit).
	// FAT32 needs 65525 clusters: 4 KB ones below 4 GB. Above 64 GB, 64 KB
	// clusters halve the FATs (and the time to write them).
	f->parm.fmt = FM_FAT32;
	f->parm.align = 8192;
	if (sectors < 4 * GIB_SECTORS) {
		f->parm.au_size = 4096;
		f->name = "FAT32, 4 KB clusters";
	} else if (sectors <= 64 * GIB_SECTORS) {
		f->parm.au_size = 32768;
		f->name = "FAT32, 32 KB clusters";
	} else {
		f->parm.au_size = 65536;
		f->name = "FAT32, 64 KB clusters";
	}
}

static struct {
	sdformat_step_t step; // NULL: no format in progress
	void *ctx;
	uint32_t done, total;
} running;

void (*sdformat_wrote)(unsigned count);

static void wrote(unsigned count) {
	running.done += count;
	running.step(running.ctx, running.done < running.total ? running.done : running.total - 1, running.total);
}

// About the sectors f_mkfs writes: both FATs (4 bytes a cluster on FAT32,
// at most 2 on FAT12/16), and a cluster for the root (FAT32) or its 512
// entries.
static uint32_t sectors_written(const sdformat_t *f, uint32_t sectors) {
	uint32_t cluster = f->parm.au_size / 512u;
	if (!cluster) { // FatFs's own choice for FAT12/16 (ff.c's cst[], per 4K sectors)
		static const uint16_t cst[] = {1, 4, 16, 64, 256, 512};
		cluster = 1;
		for (unsigned i = 0; i < sizeof cst / sizeof cst[0] && cst[i] <= sectors / 4096u; ++i) {
			cluster <<= 1;
		}
	}
	const uint32_t entry = f->parm.fmt == FM_FAT32 ? 4u : 2u;
	const uint32_t fat = (uint32_t)(((uint64_t)sectors / cluster * entry + 511) / 512);
	return f->parm.n_fat * fat + (f->parm.fmt == FM_FAT32 ? cluster : 32u) + 2u;
}

FRESULT sdformat_run(const char *path, const sdformat_t *f, void *work, size_t len, sdformat_step_t step, void *ctx) {
	f_unmount(path);
	LBA_t sectors = 0;
	const BYTE pdrv = path[0] == '1' ? 1 : 0;
	if (step && disk_ioctl(pdrv, GET_SECTOR_COUNT, &sectors) == RES_OK && sectors) {
		running.total = sectors_written(f, (uint32_t)sectors);
		running.done = 0;
		running.ctx = ctx;
		running.step = step;
		step(ctx, 0, running.total);
		sdformat_wrote = wrote;
	}
	FRESULT r = f_mkfs(path, &f->parm, work, (UINT)len);
	sdformat_wrote = NULL;
	running.step = NULL;
	return r;
}
