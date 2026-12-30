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

// A command without data to the target, as the Mac's SCSI Manager sends it: the
// 5380's registers 0 data, 1 initiator command (ACK 10h, SEL 4, DATA 1), 3 phase.
static void scsi_command(unsigned id, uint8_t op, uint8_t arg4) {
	const uint8_t bytes[10] = {op, 0, 0, 0, arg4};
	const unsigned n = op < 0x20 ? 6 : 10;
	mac_scsi_write(0, (uint8_t)(0x80u | 1u << id));
	mac_scsi_write(1, 0x05);
	mac_scsi_write(1, 0x01);
	mac_scsi_write(3, 2);
	for (unsigned i = 0; i < n + 2; ++i) { // the command, then status and message taken
		mac_scsi_write(0, i < n ? bytes[i] : 0);
		mac_scsi_write(1, 0x11);
		mac_scsi_write(1, 0x01);
	}
	mac_scsi_write(1, 0);
}

// The IWM's registers, touched: the first drive on, its motor on (command 2) and
// the disk out (7), each with the strobe.
static void eject_floppy(void) {
	static const uint8_t touch[] = {10, 9, 0, 3, 4, 7, 6, 1, 3, 5, 7, 6};
	mac_swim_head(false);
	for (unsigned i = 0; i < sizeof touch; ++i) {
		(void)mac_swim_read(touch[i]);
	}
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
	put_file("/MAC/CD2.ISO", 2u << 20);
	put_file("/MAC/FLOP.DSK", 819200);
	put_file("/MAC/COPY.IMG", 84 + 819200 + 19200);
	maclc_settings.ram_mb = 4;
	maclc_memory(ram, sizeof ram, rom, vram);
	CHECK_EQ(drives_mount(5, "BIG"), DRIVES_OK);
	maclc_start(clock_us, wall_secs);
	CHECK_EQ(blocks(5), 16384);
	CHECK_EQ(blocks(4), 0);

	drives_unmount(5);
	CHECK_EQ(drives_mount(5, "SMALL"), DRIVES_OK);
	CHECK_EQ(drives_mount(4, "CD"), DRIVES_OK); // where there was none
	maclc_machine.reset();
	CHECK_EQ(blocks(5), 6144);
	CHECK_EQ(blocks(4), 512);
	CHECK(blocks(4) && mac_config->scsi[4]->cd && !mac_config->scsi[4]->write);

	drives_unmount(5);
	drives_unmount(4);
	CHECK_EQ(drives_mount(4, "BIG"), DRIVES_OK); // a disk where the CD was
	maclc_machine.reset();
	CHECK_EQ(blocks(5), 0);
	CHECK_EQ(blocks(4), 16384);
	CHECK(blocks(4) && !mac_config->scsi[4]->cd && mac_config->scsi[4]->write);

	// A CD in a CD drive changes without a reset, SCSI ID 3's also if it was
	// empty; a hard disk, and a CD where no drive was, need one. ID 3 takes CDs only.
	const drives_format_t cd = drives_image_format("CD"), hd = drives_image_format("SMALL");
	CHECK(mac_config->scsi[3] && mac_config->scsi[3]->cd);
	CHECK(drives_takes(3, cd) && !drives_takes(3, hd) && drives_takes(4, cd) && drives_takes(4, hd));
	CHECK(drives_mount(3, "SMALL") != DRIVES_OK && !drives_name(3));
	CHECK(!drives_restarts(3, cd) && !drives_restarts(3, DRIVES_NONE) && drives_restarts(3, hd));
	CHECK(drives_restarts(4, DRIVES_NONE) && drives_restarts(5, cd));
	CHECK_EQ(drives_mount(3, "CD"), DRIVES_OK);
	maclc_run(1);
	CHECK_EQ(blocks(3), 512);
	// The Mac locks the drive while it uses the disc.
	scsi_command(3, 0x1e, 1);
	CHECK(drives_restarts(3, cd) && drives_restarts(3, DRIVES_NONE));
	scsi_command(3, 0x1e, 0);
	CHECK(!drives_restarts(3, cd));
	// The Mac puts it out: out of the drive in set-up too, until another is put
	// in, or the Mac resets the bus.
	scsi_command(3, 0xc0, 0);
	CHECK(mac_disc_ejected(3));
	maclc_run(1);
	CHECK(!drives_name(3));
	CHECK_EQ(blocks(3), 0);
	maclc_run(1);
	CHECK(!drives_name(3));
	CHECK_EQ(drives_mount(3, "CD2"), DRIVES_OK);
	maclc_run(1);
	CHECK(!mac_disc_ejected(3));
	CHECK_EQ(blocks(3), 1024);
	scsi_command(3, 0xc0, 0);
	maclc_run(1);
	CHECK(!drives_name(3));
	mac_scsi_write(1, 0x80);
	mac_scsi_write(1, 0);
	maclc_run(1);
	CHECK(drives_name(3) && strcmp(drives_name(3), "CD2") == 0);
	CHECK_EQ(blocks(3), 1024);

	// The floppy drive: a disk goes in without a reset; only the Mac puts it out,
	// and then it is out in set-up too. A Disk Copy image is locked.
	const drives_format_t raw = drives_image_format("FLOP"), copy = drives_image_format("COPY");
	CHECK(drives_takes(7, raw) && drives_takes(7, copy) && !drives_takes(7, hd) && !drives_takes(0, raw));
	CHECK(!drives_restarts(7, raw));
	CHECK_EQ(drives_mount(7, "FLOP"), DRIVES_OK);
	maclc_run(1);
	CHECK_EQ(mac_config->floppy->blocks, 1600);
	CHECK(mac_config->floppy->write && drives_restarts(7, copy) && drives_restarts(7, DRIVES_NONE));
	eject_floppy();
	CHECK(mac_floppy_ejected());
	maclc_run(1);
	CHECK(!drives_name(7) && !mac_config->floppy->blocks);
	maclc_machine.reset();
	CHECK(!mac_config->floppy->blocks && !drives_restarts(7, copy));
	CHECK_EQ(drives_mount(7, "COPY"), DRIVES_OK);
	maclc_run(1);
	CHECK(!mac_floppy_ejected());
	CHECK_EQ(mac_config->floppy->blocks, 1600);
	CHECK(!mac_config->floppy->write);
	drives_unmount_all();
	f_unmount("");
	diskio_ram_free();
}

int main(void) {
	RUN(test_changed_disks);
	return tests_done();
}
