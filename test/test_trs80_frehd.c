// FreHD's commands (src/trs80/trs80_frehd.c, bd k3o.20.4) by their ports, as
// its programs give them, on a RAM card.

#include <stdio.h>
#include <string.h>

#include "diskio_ram.h"
#include "drives.h"
#include "ff.h"
#include "test.h"
#include "trs80.h"
#include "trs80_boot.h"
#include "trs80_frehd.h"
#include "trs80_hard.h"
#include "xferfile.h"

enum { SMALL = 1, LARGE, ANY };
static const drives_geometry_t geometry[] = {
	DRIVES_HDV_GEOMETRY("small", "S", 20, 2, 1),
	DRIVES_HDV_GEOMETRY("large", "L", 30, 4, 1),
	DRIVES_HDV_ANY("any", "A", 1),
};
#define HARD (DRIVES_TAKES(SMALL) | DRIVES_TAKES(LARGE) | DRIVES_TAKES(ANY))
static const drives_slot_t slots[] = {
	{"0", DRIVES_TAKES_DMK, .unit = 0},
	{"4", HARD, .unit = TRS80_HARD_UNIT},
	{"5", HARD, .unit = TRS80_HARD_UNIT + 1},
};
static const drives_config_t config = {.dir = "/TRS80", .ext = "DMK", .more = {{"HDV", 1}}, .drives = 3, .formats = ANY,
	.dmk = true, .geometry = geometry, .slots = slots};

#define DONE (HARD_ST_READY | HARD_ST_SEEK_DONE)
#define READY (DONE | HARD_ST_DRQ)
#define FAILED (DONE | HARD_ST_ERROR)
#define CHECK_STR(a, b) CHECK(strcmp(a, b) == 0)

static FATFS fs;
static uint8_t scratch[4096];

static void card(void) {
	drives_unmount_all();
	trs80_frehd_reset();
	f_unmount("");
	diskio_ram_init(64u * 1024 * 1024 / 512);
	const MKFS_PARM opt = {.fmt = FM_FAT32, .au_size = 512};
	CHECK_EQ(f_mkfs("", &opt, scratch, sizeof scratch), FR_OK);
	CHECK_EQ(f_mount(&fs, "", 1), FR_OK);
	drives_init(&config);
	trs80_hard_reset();
}

static void put_file(const char *path, const char *text) {
	FIL f;
	UINT n;
	CHECK_EQ(f_open(&f, path, FA_WRITE | FA_CREATE_ALWAYS), FR_OK);
	CHECK_EQ(f_write(&f, text, (UINT)strlen(text), &n), FR_OK);
	CHECK_EQ(f_close(&f), FR_OK);
}

static uint8_t status(void) {
	return trs80_hard_in(HARD_STATUS);
}

static uint8_t error(void) {
	return trs80_frehd_in(FREHD_ERROR);
}

static uint8_t command(uint8_t c) {
	CHECK(trs80_frehd_out(FREHD_COMMAND, c));
	return status();
}

// A command with n bytes to it; the status after them.
static uint8_t send(uint8_t c, const void *data, unsigned n) {
	trs80_frehd_out(FREHD_SIZE, (uint8_t)n);
	CHECK_EQ(command(c), READY);
	for (unsigned i = 0; i < n; ++i) {
		CHECK_EQ(trs80_frehd_out(FREHD_DATA, ((const uint8_t *)data)[i]), i + 1 == n);
	}
	return status();
}

static uint8_t send_name(uint8_t c, const char *before, unsigned n, const char *name) {
	uint8_t data[64];
	memcpy(data, before, n);
	strcpy((char *)data + n, name);
	return send(c, data, n + (unsigned)strlen(name) + 1);
}

static uint8_t open_file(uint8_t mode, const char *name) {
	return send_name(3, (const char *)&mode, 1, name);
}

static uint8_t mount(uint8_t n, uint8_t options, const char *name) {
	const char before[2] = {(char)n, (char)options};
	return send_name(0xa, before, 2, name);
}

static unsigned take(uint8_t *data) {
	const unsigned n = trs80_frehd_in(FREHD_SIZE) ? trs80_frehd_in(FREHD_SIZE) : 256;
	for (unsigned i = 0; i < n; ++i) {
		data[i] = trs80_frehd_in(FREHD_DATA);
	}
	return n;
}

static bool seconds(uint32_t *secs) {
	*secs = 17899u * 86400 + 13 * 3600 + 45 * 60 + 59; // 2.1.2027 13:45:59 (datetime.h)
	return true;
}

// Found without a hard disk too, once asked.
static void test_version_and_time(void) {
	uint8_t d[256];
	card();
	CHECK_EQ(status(), 0xff);
	CHECK_EQ(command(0), READY);
	CHECK_EQ(take(d), 6);
	CHECK_EQ(d[0], 2);
	CHECK_EQ(d[1], 17);
	trs80_hard_out(HARD_CONTROL, 0x10); // the controller's reset leaves it
	CHECK_EQ(status(), DONE);
	trs80_set_clock(seconds);
	CHECK_EQ(command(1), READY);
	CHECK_EQ(take(d), 6);
	static const uint8_t time[6] = {59, 45, 13, 27, 2, 1};
	CHECK(memcmp(d, time, 6) == 0);
	CHECK_EQ(send(2, time, 6), READY); // taken
	trs80_set_clock(NULL);
	CHECK_EQ(command(1), READY);
	CHECK_EQ(send(7, "\x15\x04", 2), READY); // the boot loader
	CHECK_EQ(command(0xd), FAILED);
	CHECK_EQ(error(), FR_NOT_ENABLED);
	trs80_hard_reset();
	CHECK_EQ(status(), 0xff);
}

static void test_files(void) {
	uint8_t d[256], block[256];
	card();
	for (unsigned i = 0; i < 256; ++i) {
		block[i] = (uint8_t)(i * 7);
	}
	CHECK_EQ(open_file(FA_READ, "a.txt"), FAILED);
	CHECK_EQ(error(), FR_NO_PATH);
	CHECK_EQ(command(4), FAILED);
	CHECK_EQ(error(), FR_NO_FILE);
	CHECK_EQ(command(5), FAILED);
	CHECK_EQ(command(0xb), FAILED);
	CHECK_EQ(command(6), DONE);

	// Export: blocks of 256, the last shorter
	CHECK_EQ(open_file(FA_WRITE | FA_CREATE_NEW, "/a.txt"), READY);
	CHECK_EQ(command(5), READY);
	for (unsigned i = 0; i < 256; ++i) {
		trs80_frehd_out(FREHD_DATA, block[i]);
	}
	CHECK_EQ(status(), READY);
	CHECK_EQ(command(5), READY);
	trs80_frehd_out(FREHD_SIZE, 3);
	for (unsigned i = 0; i < 3; ++i) {
		trs80_frehd_out(FREHD_DATA, 'x');
	}
	CHECK_EQ(status(), READY);
	CHECK_EQ(command(6), DONE);
	FILINFO info;
	CHECK_EQ(f_stat("/XFER/A.TXT", &info), FR_OK);
	CHECK_EQ(info.fsize, 259);
	CHECK_EQ(open_file(FA_WRITE | FA_CREATE_NEW, "A.TXT"), FAILED);
	CHECK_EQ(error(), FR_EXIST);

	// Import
	CHECK_EQ(open_file(FA_READ, "/xfer/a.txt"), READY);
	CHECK_EQ(take(d), 4);
	CHECK(memcmp(d, "\x03\x01\0\0", 4) == 0);
	trs80_frehd_out(FREHD_SIZE, 0);
	CHECK_EQ(command(4), READY);
	CHECK_EQ(take(d), 256);
	CHECK(memcmp(d, block, 256) == 0);
	trs80_frehd_out(FREHD_SIZE, 0);
	CHECK_EQ(command(4), READY);
	CHECK_EQ(take(d), 3);
	CHECK(memcmp(d, "xxx", 3) == 0);
	trs80_frehd_out(FREHD_SIZE, 0);
	CHECK_EQ(command(4), DONE); // the end

	// Tell and seek
	CHECK_EQ(command(0xb), READY);
	CHECK_EQ(take(d), 4);
	CHECK(memcmp(d, "\x03\x01\0\0", 4) == 0);
	CHECK_EQ(send(0xb, "\x02\0\0\0", 4), READY);
	trs80_frehd_out(FREHD_SIZE, 1);
	CHECK_EQ(command(4), READY);
	CHECK_EQ(trs80_frehd_in(FREHD_DATA), 14);

	// Only the folder's files
	static const char *const bad[] = {"/TRS80/X.HDV", "../A.TXT", "2:A.TXT", "NAMETOOLONG.TXT", "", "A/B"};
	for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
		CHECK_EQ(open_file(FA_READ, bad[i]), FAILED);
		CHECK_EQ(error(), FR_INVALID_NAME);
	}
	CHECK_EQ(open_file(FA_READ, "1:A.TXT"), FAILED); // no stick
	CHECK(error() != FR_OK);

	// A reset closes a file being written
	CHECK_EQ(open_file(FA_WRITE | FA_CREATE_ALWAYS, "B"), READY);
	CHECK_EQ(send(5, "hello", 0), READY);
	trs80_frehd_reset();
	CHECK(!xferfile_file());
}

// The stick or the card goes while a block is on its way.
// Ours, not FreHD's: a file deleted.
static void test_erase(void) {
	card();
	CHECK_EQ(f_mkdir("/XFER"), FR_OK);
	put_file("/XFER/A.TXT", "a");
	put_file("/B.TXT", "b");
	CHECK_EQ(send(0x40, "xfer/a.txt", 11), READY);
	FILINFO info;
	CHECK_EQ(f_stat("/XFER/A.TXT", &info), FR_NO_FILE);
	CHECK_EQ(send(0x40, "xfer/a.txt", 11), FAILED);
	CHECK_EQ(error(), FR_NO_FILE);
	// Only in /XFER
	CHECK_EQ(send(0x40, "../b.txt", 9), FAILED);
	CHECK_EQ(send(0x40, "/b.txt", 7), FAILED);
	CHECK_EQ(f_stat("/B.TXT", &info), FR_OK);
	// No stick
	CHECK_EQ(send(0x40, "1:xfer/a.txt", 13), FAILED);
}

static void test_file_gone(void) {
	card();
	CHECK_EQ(open_file(FA_WRITE | FA_CREATE_ALWAYS, "B"), READY);
	CHECK_EQ(command(5), READY);
	xfer_reset();
	for (unsigned i = 0; i < 256; ++i) {
		trs80_frehd_out(FREHD_DATA, 1);
	}
	CHECK_EQ(status(), FAILED);
	CHECK_EQ(error(), FR_NO_FILE);
}

static void listed(const char *path, const char *expected) {
	char names[200] = "";
	uint8_t d[256];
	CHECK_EQ(send(8, path, (unsigned)strlen(path) + 1), READY);
	for (unsigned i = 0; i < 20; ++i) {
		const uint8_t s = command(9);
		if (s == DONE) {
			break;
		}
		CHECK_EQ(s, READY);
		CHECK_EQ(take(d), 22);
		CHECK_EQ(d[8] & (AM_DIR | AM_HID), 0);
		strcat(strcat(names, (const char *)d + 9), " ");
	}
	CHECK_STR(names, expected);
}

static void test_listing(void) {
	card();
	CHECK_EQ(command(9), FAILED); // not open
	CHECK_EQ(error(), FR_NO_PATH);
	listed("/", "");
	CHECK_EQ(f_mkdir("/XFER"), FR_OK);
	CHECK_EQ(f_mkdir("/XFER/SUB"), FR_OK);
	put_file("/XFER/ONE.TXT", "12345");
	put_file("/XFER/TWO", "");
	put_file("/SECRET.CFG", "");
	listed("/", "ONE.TXT TWO "); // no image folder
	CHECK_EQ(drives_create("HARD0", SMALL, scratch, sizeof scratch, NULL, NULL), DRIVES_OK);
	put_file("/TRS80/DISK.DMK", "");
	listed("/", "HARD0.HDV ONE.TXT TWO ");
	listed("", "HARD0.HDV ONE.TXT TWO ");
	listed("/xfer", "ONE.TXT TWO ");
	listed("/TRS80", "HARD0.HDV ");
	CHECK_EQ(send(8, "/SETS", 6), FAILED);
	CHECK_EQ(error(), FR_NO_PATH);
	// An entry's size
	uint8_t d[256];
	CHECK_EQ(send(8, "/XFER", 6), READY);
	CHECK_EQ(command(9), READY);
	take(d);
	CHECK_EQ(d[0], 5);
}

static void test_mounting(void) {
	uint8_t d[256];
	card();
	CHECK_EQ(drives_create("HARD0", SMALL, scratch, sizeof scratch, NULL, NULL), DRIVES_OK);
	CHECK_EQ(mount(0, 0, "hard0.hdv"), READY);
	CHECK_STR(drives_name(1), "HARD0");
	CHECK_EQ(mount(1, 0, "HARD0"), FAILED);
	CHECK_EQ(error(), FR_LOCKED);
	CHECK_EQ(mount(1, 0, "NONE.HDV"), FAILED);
	CHECK_EQ(error(), FR_NO_FILE);
	CHECK_EQ(mount(1, 0, "HARD0.DMK"), FAILED);
	CHECK_EQ(error(), FR_NO_FILE);
	CHECK_EQ(mount(2, 0, "HARD0"), FAILED); // no such drive
	CHECK_EQ(error(), FR_INVALID_PARAMETER);
	CHECK_EQ(mount(9, 0, "HARD0"), FAILED);
	CHECK_EQ(send(0xa, "\0\0", 2), FAILED);
	CHECK_EQ(error(), FR_INVALID_PARAMETER);

	// A new one: the largest, its whole length, and written to at once
	CHECK_EQ(mount(1, 2, "HARD0"), FAILED);
	CHECK_EQ(error(), FR_EXIST);
	CHECK_EQ(mount(1, 2, "NEW.HDV"), READY);
	CHECK_EQ(drives_sectors(2), 30 * 4 * 32);
	trs80_hard_out(HARD_SDH, 1 << 3 | 3);
	trs80_hard_out(HARD_CYLINDER, 29);
	trs80_hard_out(HARD_SECTOR, 31);
	trs80_hard_out(HARD_STATUS, 0x30);
	for (unsigned i = 0; i < 256; ++i) {
		trs80_hard_out(HARD_DATA, 5);
	}
	CHECK_EQ(status(), DONE);

	// What is where
	CHECK_EQ(command(0xc), READY);
	CHECK_EQ(take(d), 4 * 19);
	CHECK_EQ(d[0], 3);
	CHECK_EQ(d[1], 0);
	CHECK_EQ(d[2] << 8 | d[3], 20);
	CHECK_EQ(d[4], 2);
	CHECK_EQ(d[5], 32);
	CHECK_STR((const char *)d + 6, "HARD0.HDV");
	CHECK_EQ(d[19 + 4], 4);
	CHECK_STR((const char *)d + 19 + 6, "NEW.HDV");
	CHECK_EQ(d[2 * 19], 0);

	// The header of the drive the controller has
	CHECK_EQ(command(0xe), READY);
	CHECK_EQ(take(d), 256);
	CHECK_EQ(d[0], 0x56);
	CHECK_EQ(d[28], 30);
	trs80_hard_out(HARD_SDH, 3 << 3);
	CHECK_EQ(command(0xe), FAILED);
}

// Read only for as long as it is mounted so.
static void test_read_only(void) {
	card();
	CHECK_EQ(mount(0, 2, "NEW"), READY);
	CHECK_EQ(trs80_hard_in(HARD_PROTECT), 0);
	CHECK_EQ(mount(0, 4, "NEW"), READY);
	CHECK_EQ(trs80_hard_in(HARD_PROTECT), 0x82);
	trs80_hard_out(HARD_SDH, 0);
	trs80_hard_out(HARD_STATUS, 0x30);
	for (unsigned i = 0; i < 256; ++i) {
		trs80_hard_out(HARD_DATA, 5);
	}
	CHECK_EQ(status(), FAILED);
	CHECK_EQ(drives_mount(1, "NEW"), DRIVES_OK);
	CHECK_EQ(trs80_hard_in(HARD_PROTECT), 0);
}

// ---- starting a system from the hard disk

static unsigned boot_read(uint8_t request, uint8_t *to, unsigned n) {
	trs80_frehd_out(FREHD_ERROR, request);
	const uint8_t first = trs80_frehd_in(FREHD_COMMAND);
	for (unsigned i = 0; i < n; ++i) {
		to[i] = trs80_frehd_in(FREHD_COMMAND);
	}
	return first;
}

static void write_sector(unsigned cylinder, unsigned sector, const uint8_t *data) {
	trs80_hard_out(HARD_CONTROL, 0x08);
	trs80_hard_out(HARD_SDH, 0);
	trs80_hard_out(HARD_SECTOR, (uint8_t)sector);
	trs80_hard_out(HARD_CYLINDER, (uint8_t)cylinder);
	trs80_hard_out(HARD_CYLINDER + 1, 0);
	trs80_hard_out(HARD_STATUS, 0x30);
	for (unsigned i = 0; i < 256; ++i) {
		trs80_hard_out(HARD_DATA, data[i]);
	}
	CHECK_EQ(status(), DONE);
}

static void test_boot(void) {
	card();
	unsigned len = 0;
	static uint8_t got[sizeof trs80_boot_loader + 1];
	CHECK_EQ(boot_read(4, got, 1), 0xff); // no hard disk
	CHECK(!trs80_frehd_boot_track(&len));
	CHECK_EQ(drives_create("HARD", SMALL, scratch, sizeof scratch, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_mount(1, "HARD"), DRIVES_OK);
	CHECK_EQ(boot_read(4, got, 1), 0xff); // a blank one

	// A system, as soon as it is written: its boot sector, then SYS0's entry
	uint8_t sector[256] = {0x00, 0xfe, 7, 0xf3, 0x3e};
	write_sector(0, 1, sector);
	CHECK(!trs80_frehd_boot_track(&len));
	memset(sector, 0, sizeof sector);
	sector[0] = 0x5f;
	memcpy(sector + 5, "SYS0    SYS", 11);
	write_sector(7, 4, sector);
	CHECK(trs80_frehd_boot_track(&len) == trs80_boot_track);
	CHECK_EQ(len, trs80_boot_track_len);

	// As a ROM patched for FreHD asks, then as the sector it gets
	CHECK_EQ(boot_read(4, got, 257), 0xfe);
	CHECK_EQ(memcmp(got, trs80_boot_sector, 256), 0);
	CHECK_EQ(got[256], 0xff); // no more
	CHECK_EQ(boot_read(TRS80_BOOT_LOADER, got, sizeof got), 0xfe);
	CHECK_EQ(memcmp(got, trs80_boot_loader, sizeof trs80_boot_loader), 0);
	CHECK_EQ(got[sizeof trs80_boot_loader], 0xff);

	// Not one: another directory cylinder, past the end, SYS0 removed
	uint8_t boot[256] = {0x00, 0xfe, 8, 0xf3, 0x18, 0xfe};
	write_sector(0, 1, boot);
	CHECK(!trs80_frehd_boot_track(&len));
	boot[2] = 200;
	write_sector(0, 1, boot);
	CHECK(!trs80_frehd_boot_track(&len));
	boot[2] = 7;
	write_sector(0, 1, boot);
	CHECK(trs80_frehd_boot_track(&len));
	sector[0] = 0;
	write_sector(7, 4, sector);
	CHECK(!trs80_frehd_boot_track(&len));
	sector[0] = 0x5f;
	write_sector(7, 4, sector);
	CHECK(trs80_frehd_boot_track(&len));
	drives_unmount(1);
	CHECK(!trs80_frehd_boot_track(&len));
}

int main(void) {
	RUN(test_version_and_time);
	RUN(test_files);
	RUN(test_erase);
	RUN(test_file_gone);
	RUN(test_listing);
	RUN(test_mounting);
	RUN(test_read_only);
	RUN(test_boot);
	drives_unmount_all();
	diskio_ram_free();
	return tests_done();
}
