// ROMs found on the card by size and checksum (src/disks/romfile.h).

#include <stdio.h>
#include <string.h>

#include "crc32.h"
#include "diskio_ram.h"
#include "ff.h"
#include "romfile.h"
#include "test.h"

#define DIRECTORY "/TRS80"

static FATFS fs;
static uint8_t v13[12288], v12[12288], small[2048], other[12288], buf[12288];
static rom_t known[3];

static void put(const char *path, const uint8_t *data, size_t n) {
	FIL f;
	UINT done;
	CHECK_EQ(f_open(&f, path, FA_WRITE | FA_CREATE_ALWAYS), FR_OK);
	CHECK_EQ(f_write(&f, data, (UINT)n, &done), FR_OK);
	CHECK_EQ(f_close(&f), FR_OK);
}

// A card without the directory, and three known ROMs.
static void start(void) {
	static uint8_t work[4096];
	f_unmount("");
	diskio_ram_init(8 * 1024 * 1024 / 512);
	const MKFS_PARM opt = {.fmt = FM_FAT};
	CHECK_EQ(f_mkfs("", &opt, work, sizeof work), FR_OK);
	CHECK_EQ(f_mount(&fs, "", 1), FR_OK);
	memset(v13, 13, sizeof v13);
	memset(v12, 12, sizeof v12);
	memset(small, 2, sizeof small);
	memset(other, 99, sizeof other);
	known[0] = (rom_t){"Level II 1.3", sizeof v13, crc32_update(0, v13, sizeof v13)};
	known[1] = (rom_t){"Level II 1.2", sizeof v12, crc32_update(0, v12, sizeof v12)};
	known[2] = (rom_t){"Small", sizeof small, crc32_update(0, small, sizeof small)};
}

static const char *message(rom_result_t r, const rom_report_t *report) {
	static char text[81];
	rom_message(text, sizeof text, "ROM", DIRECTORY, r, report);
	return text;
}

static void test_found(void) {
	start();
	rom_report_t rep;
	CHECK_EQ(f_mkdir(DIRECTORY), FR_OK);
	put(DIRECTORY "/AAA.BIN", other, sizeof other); // the size, not the ROM
	put(DIRECTORY "/WHAT.EVR", v12, sizeof v12);
	put(DIRECTORY "/BOOT.TRS", other, 1000);
	CHECK_EQ(f_mkdir(DIRECTORY "/SETS"), FR_OK);
	rom_result_t r = rom_load(DIRECTORY, known, 3, buf, &rep);
	CHECK_EQ(r, ROM_LOADED);
	CHECK(rep.rom == &known[1]);
	CHECK(memcmp(buf, v12, sizeof v12) == 0);
	CHECK(strcmp(message(r, &rep), "ROM: Level II 1.2 (WHAT.EVR)") == 0);

	// With others read after it (so it is read again).
	put(DIRECTORY "/ZZZ.BIN", other, sizeof other);
	put(DIRECTORY "/ZZZ2.BIN", small, sizeof small);
	CHECK_EQ(rom_load(DIRECTORY, known, 3, buf, &rep), ROM_LOADED);
	CHECK(rep.rom == &known[1] && strcmp(rep.file, "WHAT.EVR") == 0 && rep.crc == known[1].crc);
	CHECK(memcmp(buf, v12, sizeof v12) == 0);

	// The first of the list wins, wherever it is in the directory.
	put(DIRECTORY "/ZZZZ.BIN", v13, sizeof v13);
	CHECK_EQ(rom_load(DIRECTORY, known, 3, buf, &rep), ROM_LOADED);
	CHECK(rep.rom == &known[0]);
	CHECK(memcmp(buf, v13, sizeof v13) == 0);
}

static void test_not_found(void) {
	start();
	rom_report_t rep;
	char text[81];
	rom_result_t r = rom_load(DIRECTORY, known, 3, buf, &rep); // no directory
	CHECK_EQ(r, ROM_MISSING);
	CHECK(rep.rom == NULL);
	CHECK(strcmp(message(r, &rep), "ROM: none in /TRS80 on the card") == 0);
	CHECK_EQ(f_mkdir(DIRECTORY), FR_OK);
	CHECK_EQ(rom_load(DIRECTORY, known, 3, buf, &rep), ROM_MISSING);
	put(DIRECTORY "/LEVEL2.ROM", other, sizeof other);
	r = rom_load(DIRECTORY, known, 3, buf, &rep);
	CHECK_EQ(r, ROM_UNKNOWN);
	CHECK(rep.rom == NULL);
	snprintf(text, sizeof text, "ROM: /TRS80/LEVEL2.ROM is not one known (CRC-32 %08lx)",
		(unsigned long)crc32_update(0, other, sizeof other));
	CHECK(strcmp(message(r, &rep), text) == 0);

	f_unmount("");
	diskio_ram_free();
	CHECK_EQ(f_mount(&fs, "", 0), FR_OK);
	CHECK_EQ(rom_load(DIRECTORY, known, 3, buf, &rep), ROM_NO_CARD);
}

int main(void) {
	RUN(test_found);
	RUN(test_not_found);
	f_unmount("");
	diskio_ram_free();
	return tests_done();
}
