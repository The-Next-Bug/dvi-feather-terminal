// The mac program's own part (apps/mac/maclc.c), without Apple's ROM: the SCSI
// drives it gives the Macintosh.
#include "test.h"

#include "diskio_ram.h"
#include "drives.h"
#include "ff.h"
#include "mac_internal.h"
#include "maclc.h"

static uint64_t now;

static uint64_t clock_us(void) {
	return now++;
}

static uint32_t wall_secs(void) {
	return 0;
}

static void put_file(const char *path, uint32_t bytes) {
	FIL f;
	CHECK_EQ(f_open(&f, path, FA_WRITE | FA_CREATE_NEW), FR_OK);
	CHECK_EQ(f_lseek(&f, bytes), FR_OK);
	CHECK_EQ(f_close(&f), FR_OK);
}

static uint32_t blocks(unsigned id) {
	return mac_config->scsi[id] ? mac_config->scsi[id]->blocks : 0;
}

// Drives changed in set-up only reset the Mac: it has the new images' sizes and
// kinds then, not those of the images before them (bd isx.18).
static void test_changed_disks(void) {
	static uint8_t ram[MACLC_RAM_MIN], rom[MAC_ROM_SIZE], work[4096];
	_Alignas(uint32_t) static uint8_t vram[MAC_VRAM_SIZE];
	static FATFS fs;
	diskio_ram_init(64u * 2048u);
	const MKFS_PARM how = {.fmt = FM_FAT32};
	CHECK_EQ(f_mkfs("", &how, work, sizeof work), FR_OK);
	CHECK_EQ(f_mount(&fs, "", 1), FR_OK);
	drives_init(&maclc_disks);
	CHECK(drives_make_dir());
	put_file("/MAC/BIG.HDA", 8u << 20);
	put_file("/MAC/SMALL.HDA", 3u << 20);
	put_file("/MAC/CD.ISO", 1u << 20);
	maclc_settings.ram_mb = 4;
	maclc_memory(ram, sizeof ram, rom, vram);
	CHECK_EQ(drives_mount(3, "BIG"), DRIVES_OK);
	maclc_start(clock_us, wall_secs);
	CHECK_EQ(blocks(3), 16384);
	CHECK_EQ(blocks(4), 0);

	drives_unmount(3);
	CHECK_EQ(drives_mount(3, "SMALL"), DRIVES_OK);
	CHECK_EQ(drives_mount(4, "CD"), DRIVES_OK); // where there was none
	maclc_machine.reset();
	CHECK_EQ(blocks(3), 6144);
	CHECK_EQ(blocks(4), 512);
	CHECK(blocks(4) && mac_config->scsi[4]->cd && !mac_config->scsi[4]->write);

	drives_unmount(3);
	drives_unmount(4);
	CHECK_EQ(drives_mount(4, "BIG"), DRIVES_OK); // a disk where the CD was
	maclc_machine.reset();
	CHECK_EQ(blocks(3), 0);
	CHECK_EQ(blocks(4), 16384);
	CHECK(blocks(4) && !mac_config->scsi[4]->cd && mac_config->scsi[4]->write);
	drives_unmount_all();
	f_unmount("");
	diskio_ram_free();
}

int main(void) {
	RUN(test_changed_disks);
	return tests_done();
}
