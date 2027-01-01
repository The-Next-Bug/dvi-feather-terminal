// The TRS-80's hard disk controller (src/trs80/trs80_hard.c, bd k3o.20.2) by
// its registers, on images on a RAM card.

#include <stdio.h>
#include <string.h>

#include "diskio_ram.h"
#include "drives.h"
#include "ff.h"
#include "test.h"
#include "trs80.h"
#include "trs80_hard.h"

enum { SMALL = 1, ANY };
static const drives_geometry_t geometry[] = {
	DRIVES_HDV_GEOMETRY("small", "S", 300, 2, 1),
	DRIVES_HDV_ANY("any", "A", 1),
};
static const drives_slot_t slots[] = {
	{"0", DRIVES_TAKES_DMK, .unit = 0},
	{"4", DRIVES_TAKES(SMALL) | DRIVES_TAKES(ANY), .unit = TRS80_HARD_UNIT},
	{"5", DRIVES_TAKES(SMALL) | DRIVES_TAKES(ANY), .unit = TRS80_HARD_UNIT + 1},
};
static const drives_config_t config = {.dir = "/TRS80", .ext = "DMK", .more = {{"HDV", 1}}, .drives = 3, .formats = ANY,
	.dmk = true, .geometry = geometry, .slots = slots};

#define DONE (HARD_ST_READY | HARD_ST_SEEK_DONE)
#define FAILED (DONE | HARD_ST_ERROR)

static FATFS fs;
static uint8_t scratch[4096];

static void card(void) {
	drives_unmount_all();
	f_unmount("");
	diskio_ram_init(64u * 1024 * 1024 / 512);
	const MKFS_PARM opt = {.fmt = FM_FAT32, .au_size = 512};
	CHECK_EQ(f_mkfs("", &opt, scratch, sizeof scratch), FR_OK);
	CHECK_EQ(f_mount(&fs, "", 1), FR_OK);
	drives_init(&config);
	CHECK_EQ(drives_create("HARD0", SMALL, scratch, sizeof scratch, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_create("HARD1", SMALL, scratch, sizeof scratch, NULL, NULL), DRIVES_OK);
	trs80_hard_reset();
}

static void mounted(void) {
	card();
	CHECK_EQ(drives_mount(1, "HARD0"), DRIVES_OK);
	CHECK_EQ(drives_mount(2, "HARD1"), DRIVES_OK);
}

static void at(unsigned drive, unsigned cylinder, unsigned head, unsigned sector) {
	trs80_hard_out(HARD_SDH, (uint8_t)(drive << 3 | head));
	trs80_hard_out(HARD_CYLINDER, (uint8_t)cylinder);
	trs80_hard_out(HARD_CYLINDER + 1, (uint8_t)(cylinder >> 8));
	trs80_hard_out(HARD_SECTOR, (uint8_t)sector);
}

static uint8_t command(uint8_t c) {
	trs80_hard_out(HARD_STATUS, c);
	return trs80_hard_in(HARD_STATUS);
}

static uint8_t write_sector(uint8_t seed) {
	CHECK_EQ(command(0x30), DONE | HARD_ST_DRQ);
	for (unsigned i = 0; i < 256; ++i) {
		CHECK_EQ(trs80_hard_in(HARD_STATUS), DONE | HARD_ST_DRQ);
		CHECK_EQ(trs80_hard_out(HARD_DATA, (uint8_t)(seed + i)), i == 255); // the card's time, at the end
	}
	return trs80_hard_in(HARD_STATUS);
}

static bool reads(uint8_t seed) {
	bool same = command(0x20) == (DONE | HARD_ST_DRQ);
	for (unsigned i = 0; same && i < 256; ++i) {
		same = trs80_hard_in(HARD_STATUS) & HARD_ST_DRQ && trs80_hard_in(HARD_DATA) == (uint8_t)(seed + i);
	}
	return same && trs80_hard_in(HARD_STATUS) == DONE;
}

// No hard disk: as if the ports were not there, until one is put in.
static void test_absent(void) {
	card();
	for (unsigned reg = 0; reg < 16; ++reg) {
		CHECK_EQ(trs80_hard_in(reg), 0xff);
	}
	trs80_hard_out(HARD_SDH, 0);
	trs80_hard_out(HARD_STATUS, 0x20);
	CHECK_EQ(trs80_hard_in(HARD_STATUS), 0xff);
	CHECK_EQ(drives_mount(1, "HARD0"), DRIVES_OK);
	trs80_hard_out(HARD_CONTROL, 0x10);
	trs80_hard_out(HARD_CONTROL, 0x08);
	CHECK_EQ(trs80_hard_in(HARD_CONTROL), 0x08);
	CHECK_EQ(trs80_hard_in(HARD_STATUS), DONE);
}

static void test_registers(void) {
	mounted();
	at(1, 0x3ff, 1, 31);
	trs80_hard_out(HARD_COUNT, 32);
	CHECK_EQ(trs80_hard_in(HARD_SDH), 0x09);
	CHECK_EQ(trs80_hard_in(HARD_CYLINDER), 0xff);
	CHECK_EQ(trs80_hard_in(HARD_CYLINDER + 1), 0x03);
	CHECK_EQ(trs80_hard_in(HARD_SECTOR), 31);
	CHECK_EQ(trs80_hard_in(HARD_COUNT), 32);
	trs80_hard_out(HARD_CYLINDER + 1, 0xff); // 10 bits
	CHECK_EQ(trs80_hard_in(HARD_CYLINDER + 1), 0x03);
	CHECK_EQ(command(0x10), DONE); // restore
	CHECK_EQ(trs80_hard_in(HARD_CYLINDER), 0);
	CHECK_EQ(trs80_hard_in(HARD_CYLINDER + 1), 0);
	trs80_hard_out(HARD_CONTROL, 0x10); // reset
	CHECK_EQ(trs80_hard_in(HARD_SDH), 0);
	CHECK_EQ(trs80_hard_in(HARD_COUNT), 0);
}

static void test_sectors(void) {
	mounted();
	static const struct {
		uint16_t cylinder;
		uint8_t drive, head, sector;
	} where[] = {{0, 0, 0, 0}, {0, 0, 0, 31}, {0, 0, 1, 0}, {1, 0, 0, 0}, {299, 0, 1, 31}, {256, 0, 0, 5}, {0, 1, 0, 0},
		{299, 1, 1, 31}};
	const unsigned n = sizeof where / sizeof where[0];
	for (unsigned i = 0; i < n; ++i) {
		at(where[i].drive, where[i].cylinder, where[i].head, where[i].sector);
		CHECK_EQ(write_sector((uint8_t)(i * 17 + 1)), DONE);
	}
	for (unsigned i = n; i-- > 0;) {
		at(where[i].drive, where[i].cylinder, where[i].head, where[i].sector);
		CHECK(reads((uint8_t)(i * 17 + 1)));
	}
	// The image has them by cylinder, head and sector.
	uint8_t buf[256];
	CHECK_EQ(drives_read_lba(1, 32, 1, buf), DRIVES_ST_OK);
	CHECK_EQ(buf[0], 2 * 17 + 1);
	CHECK_EQ(drives_read_lba(1, 299 * 64 + 63, 1, buf), DRIVES_ST_OK);
	CHECK_EQ(buf[0], 4 * 17 + 1);
	// Numbered from 1, the 32nd is the one called 0.
	at(0, 0, 0, 32);
	CHECK(reads(1));
	// A byte more than there are is none; a command in the middle ends it.
	trs80_hard_in(HARD_DATA);
	CHECK_EQ(trs80_hard_in(HARD_STATUS), DONE);
	command(0x20);
	trs80_hard_in(HARD_DATA);
	CHECK(reads(1));
}

static void test_errors(void) {
	mounted();
	static const struct {
		uint16_t cylinder;
		uint8_t sdh, sector;
	} none[] = {{300, 0x00, 0}, {0, 0x02, 0}, {0, 0x00, 33}, {0, 0x10, 0}, {0, 0x20, 0}}; // the last two: no disk, 512 bytes
	for (unsigned i = 0; i < sizeof none / sizeof none[0]; ++i) {
		at(0, none[i].cylinder, 0, none[i].sector);
		trs80_hard_out(HARD_SDH, none[i].sdh);
		CHECK_EQ(trs80_hard_in(HARD_STATUS), DONE);
		CHECK_EQ(command(0x20), FAILED);
		CHECK_EQ(trs80_hard_in(HARD_ERROR), HARD_ERR_NOT_FOUND);
		CHECK_EQ(command(0x40), FAILED);
		CHECK_EQ(command(0x70), FAILED);
		CHECK_EQ(write_sector(0), FAILED);
		CHECK_EQ(trs80_hard_in(HARD_ERROR), HARD_ERR_NOT_FOUND);
	}
	at(0, 299, 1, 31);
	CHECK_EQ(command(0x40), DONE);
	CHECK_EQ(trs80_hard_in(HARD_ERROR), 0);
	CHECK_EQ(command(0x70), DONE);
	CHECK_EQ(command(0x50), DONE);
	CHECK_EQ(command(0x60), DONE);
	CHECK_EQ(command(0x90), HARD_ST_READY);
	CHECK_EQ(command(0x24), FAILED); // several sectors
	CHECK_EQ(trs80_hard_in(HARD_ERROR), HARD_ERR_ABORTED);
	CHECK_EQ(command(0x34), FAILED);
	CHECK_EQ(trs80_hard_in(HARD_ERROR), HARD_ERR_ABORTED);
}

static void test_protected(void) {
	mounted();
	CHECK_EQ(trs80_hard_in(HARD_PROTECT), 0);
	CHECK_EQ(drives_protect("HARD1", true), DRIVES_OK);
	CHECK_EQ(trs80_hard_in(HARD_PROTECT), 0x42);
	at(1, 0, 0, 0);
	CHECK_EQ(write_sector(9), FAILED);
	CHECK_EQ(trs80_hard_in(HARD_ERROR), HARD_ERR_DATA);
	CHECK_EQ(command(0x20), DONE | HARD_ST_DRQ);
	at(0, 0, 0, 0);
	CHECK_EQ(write_sector(9), DONE);
}

// The image taken out with a sector half written.
static void test_taken_out(void) {
	mounted();
	at(0, 5, 0, 0);
	command(0x30);
	trs80_hard_out(HARD_DATA, 1);
	drives_unmount(1);
	for (unsigned i = 1; i < 256; ++i) {
		trs80_hard_out(HARD_DATA, 1);
	}
	CHECK_EQ(trs80_hard_in(HARD_STATUS), FAILED);
	CHECK_EQ(drives_mount(1, "HARD1"), DRIVES_IN_USE);
	drives_unmount_all();
	CHECK_EQ(trs80_hard_in(HARD_STATUS), 0xff);
}

int main(void) {
	RUN(test_absent);
	RUN(test_registers);
	RUN(test_sectors);
	RUN(test_errors);
	RUN(test_protected);
	RUN(test_taken_out);
	drives_unmount_all();
	diskio_ram_free();
	return tests_done();
}
