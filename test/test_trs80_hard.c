// The TRS-80's hard disk controller (src/trs80/trs80_hard.c, bd k3o.20.2) by
// its registers, on images on a RAM card.

#include <stdio.h>
#include <string.h>

#include "diskio_ram.h"
#include "drives.h"
#include "ff.h"
#include "test.h"
#include "trs80.h"
#include "trs80_format.h"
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

// Set-up's new disks, formatted as the systems' FORMAT leaves them.
static void formatted(drives_format_t f, unsigned heads, unsigned cylinders, unsigned directory) {
	uint8_t s[256], zero[256] = {0};
	char name[16];
	snprintf(name, sizeof name, "NEW%u", (unsigned)f);
	CHECK_EQ(drives_create(name, f, scratch, sizeof scratch, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_mount(1, name), DRIVES_OK);
	for (unsigned i = 0; i < 2; ++i) {
		CHECK_EQ(drives_read_lba(1, i, 1, s), DRIVES_ST_OK);
		CHECK(s[0] == 0 && s[1] == 0xfe && s[2] == directory && s[3] == 0xf3);
		CHECK(s[4] != 0x3e); // not LS-DOS's
	}
	const uint32_t at = directory * heads * 32;
	CHECK_EQ(drives_read_lba(1, at, 1, s), DRIVES_ST_OK);
	CHECK_EQ(s[0], 1);
	for (unsigned i = 1; i < 0xcb; ++i) {
		CHECK_EQ(s[i], i == directory || i >= cylinders ? 0xff : 0);
	}
	CHECK_EQ(s[0xcc] + 35, cylinders);
	CHECK(s[0xcd] == 0x8f && s[0xce] == 0xe0 && s[0xcf] == 0x42 && s[0xe0] == 0x0d);
	CHECK(memcmp(s + 0xd0, "HARDDISK", 8) == 0 && s[0xda] == '/' && s[0xdd] == '/');
	CHECK(s[0xfc] == cylinders - 1 && s[0xff] == directory);
	CHECK_EQ(drives_read_lba(1, at + 1, 1, s), DRIVES_ST_OK);
	CHECK(s[0] == 0xa2 && s[1] == 0xc4 && memcmp(s + 2, zero, 254) == 0);
	CHECK_EQ(drives_read_lba(1, at + 2, 1, s), DRIVES_ST_OK);
	CHECK(memcmp(s, "\x5e\0\0\0\0BOOT    SYS\xf4\x71\0\0\x05\0\0\0\xff", 25) == 0);
	CHECK_EQ(drives_read_lba(1, at + 3, 1, s), DRIVES_ST_OK);
	CHECK(memcmp(s, "\x5d\0\0\0\0DIR     SYS\xf4\x71\x96\x42\x22\0", 22) == 0);
	CHECK(s[22] == directory && s[23] == 7 && s[24] == 0xff);
	for (unsigned i = 4; i < heads * 32; ++i) { // and no other files
		CHECK_EQ(drives_read_lba(1, at + i, 1, s), DRIVES_ST_OK);
		CHECK(memcmp(s, zero, sizeof zero) == 0);
	}
	drives_unmount(1);
}

static void test_formatted(void) {
	enum { F_5 = 1, F_10, F_13, F_FLOPPY };
	static const drives_geometry_t sizes[] = {
		DRIVES_HDV_GEOMETRY("5", "5", 153, 4, 1),
		DRIVES_HDV_GEOMETRY("10", "10", 153, 8, 1),
		DRIVES_HDV_GEOMETRY("13", "13", 203, 8, 1),
		DRIVES_DMK_GEOMETRY("40", "40", 40, 1),
	};
	static const drives_slot_t any[] = {{"0", DRIVES_TAKES_DMK, .unit = 0}, {"4", DRIVES_TAKES_ANY, .unit = TRS80_HARD_UNIT}};
	static const drives_config_t fresh = {.dir = "/TRS80", .ext = "DMK", .more = {{"HDV", 1}}, .drives = 2, .formats = 4,
		.dmk = true, .geometry = sizes, .slots = any, .fresh = trs80_format_fresh};
	card();
	drives_init(&fresh);
	formatted(F_5, 4, 153, 76);
	formatted(F_10, 8, 153, 76);
	formatted(F_13, 8, 202, 101);
	CHECK_EQ(drives_create("FLOP", F_FLOPPY, scratch, sizeof scratch, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_mount(0, "FLOP"), DRIVES_OK);
}

int main(void) {
	RUN(test_absent);
	RUN(test_registers);
	RUN(test_sectors);
	RUN(test_errors);
	RUN(test_protected);
	RUN(test_taken_out);
	RUN(test_formatted);
	drives_unmount_all();
	diskio_ram_free();
	return tests_done();
}
