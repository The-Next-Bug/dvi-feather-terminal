// ROMs on the card: told by size and checksum (src/disks/romfile.h), and
// loaded into a machine's slots as chosen (src/disks/romslots.h).

#include <stdio.h>
#include <string.h>

#include "crc32.h"
#include "diskio_ram.h"
#include "drives.h"
#include "ff.h"
#include "romfile.h"
#include "romslots.h"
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

// Which known ROM a file is, if any.
static void test_identify(void) {
	start();
	rom_report_t rep;
	CHECK_EQ(rom_identify(DIRECTORY, "A.ROM", known, 3, &rep), ROM_MISSING); // no directory
	CHECK_EQ(f_mkdir(DIRECTORY), FR_OK);
	put(DIRECTORY "/WHAT.EVR", v12, sizeof v12);
	put(DIRECTORY "/BOOT.TRS", other, 1000);
	CHECK_EQ(rom_identify(DIRECTORY, "WHAT.EVR", known, 3, &rep), ROM_OK);
	CHECK(rep.rom == &known[1] && strcmp(rep.file, "WHAT.EVR") == 0);
	CHECK_EQ(rep.size, sizeof v12);
	CHECK_EQ(rep.crc, known[1].crc);
	CHECK_EQ(rom_read(DIRECTORY, rep.file, buf, sizeof v12), ROM_OK);
	CHECK(memcmp(buf, v12, sizeof v12) == 0);
	CHECK_EQ(rom_identify(DIRECTORY, "BOOT.TRS", known, 3, &rep), ROM_OK);
	CHECK(rep.rom == NULL);
	CHECK_EQ(rep.size, 1000);
	CHECK_EQ(rep.crc, crc32_update(0, other, 1000));
	CHECK_EQ(rom_identify(DIRECTORY, "NOT.ROM", known, 3, &rep), ROM_MISSING);
	CHECK(strcmp(rep.file, "NOT.ROM") == 0);

	f_unmount("");
	diskio_ram_free();
	CHECK_EQ(f_mount(&fs, "", 0), FR_OK);
	CHECK_EQ(rom_identify(DIRECTORY, "WHAT.EVR", known, 3, &rep), ROM_NO_CARD);
}

static void test_files(void) {
	start();
	rom_file_t files[4];
	unsigned n = 9;
	CHECK_EQ(rom_files(DIRECTORY, "DSK", 65536, false, files, 4, &n), ROM_MISSING);
	CHECK_EQ(n, 0);
	CHECK_EQ(f_mkdir(DIRECTORY), FR_OK);
	CHECK_EQ(f_mkdir(DIRECTORY "/SETS"), FR_OK);
	put(DIRECTORY "/B.ROM", small, sizeof small);
	put(DIRECTORY "/A", small, 3); // any size, any extension, or none
	put(DIRECTORY "/EMPTY.ROM", small, 0);
	put(DIRECTORY "/WORK.DSK", small, sizeof small);
	put(DIRECTORY "/ROMS.CFG", small, 10);
	put(DIRECTORY "/C.BIN", other, sizeof other);
	CHECK_EQ(rom_files(DIRECTORY, "DSK", 65536, false, files, 4, &n), ROM_OK);
	CHECK_EQ(n, 3);
	CHECK(strcmp(files[0].name, "A") == 0 && strcmp(files[1].name, "B.ROM") == 0 && strcmp(files[2].name, "C.BIN") == 0);
	CHECK_EQ(files[1].size, sizeof small);
	CHECK_EQ(rom_files(DIRECTORY, "DSK", sizeof small, false, files, 4, &n), ROM_OK);
	CHECK_EQ(n, 2);
	CHECK_EQ(rom_files(DIRECTORY, "DSK", 65536, false, files, 1, &n), ROM_OK);
	CHECK_EQ(n, 1);
	CHECK_EQ(rom_files(DIRECTORY, "DSK", 65536, true, files, 4, &n), ROM_OK);
	CHECK_EQ(n, 4);
	CHECK(strcmp(files[0].name, "SETS") == 0 && files[0].size == 0 && strcmp(files[1].name, "A") == 0);
}

static void test_copy(void) {
	start();
	CHECK_EQ(f_mkdir(DIRECTORY), FR_OK);
	CHECK_EQ(f_mkdir("/FROM"), FR_OK);
	static const uint32_t sizes[] = {1, 4095, 4096, 4097, 12288}; // the buffer is 4096
	for (unsigned i = 0; i < sizeof sizes / sizeof sizes[0]; ++i) {
		memset(other, (int)i + 50, sizeof other);
		put("/FROM/A.ROM", other, sizes[i]);
		CHECK_EQ(rom_copy("/FROM", "A.ROM", DIRECTORY), ROM_COPY_OK); // the last one replaced
		rom_report_t rep;
		CHECK_EQ(rom_identify(DIRECTORY, "A.ROM", NULL, 0, &rep), ROM_OK);
		CHECK_EQ(rep.size, sizes[i]);
		CHECK_EQ(rep.crc, crc32_update(0, other, sizes[i]));
	}
	CHECK(rom_there(DIRECTORY, "A.ROM") && !rom_there(DIRECTORY, "B.ROM") && !rom_there(DIRECTORY, "ROMCOPY.TMP"));
	CHECK_EQ(rom_copy("/FROM", "B.ROM", DIRECTORY), ROM_COPY_READ);
	CHECK(!rom_there(DIRECTORY, "B.ROM"));

	// A full card: the file there stays, and nothing is left over.
	FIL f;
	UINT done;
	static uint8_t block[4096];
	CHECK_EQ(f_open(&f, "/FILL", FA_WRITE | FA_CREATE_ALWAYS), FR_OK);
	do {
		CHECK_EQ(f_write(&f, block, sizeof block, &done), FR_OK);
	} while (done == sizeof block);
	CHECK_EQ(f_close(&f), FR_OK);
	put("/FROM/A.ROM", other, 1); // frees some, not enough
	CHECK_EQ(f_open(&f, "/FILL2", FA_WRITE | FA_CREATE_ALWAYS), FR_OK);
	do {
		CHECK_EQ(f_write(&f, block, 512, &done), FR_OK);
	} while (done == 512);
	CHECK_EQ(f_close(&f), FR_OK);
	CHECK_EQ(rom_copy("/FROM", "A.ROM", DIRECTORY), ROM_COPY_WRITE);
	rom_report_t rep;
	CHECK_EQ(rom_identify(DIRECTORY, "A.ROM", NULL, 0, &rep), ROM_OK);
	CHECK_EQ(rep.size, 12288);
	CHECK(!rom_there(DIRECTORY, "ROMCOPY.TMP"));
}

// ---- slots: ROMs from C000 to FFFF

static const drives_geometry_t geometry[] = {DRIVES_GEOMETRY("disk", "D", 40, 1, 10, 256, 0, false)};
static const drives_slot_t drive_slots[] = {{"0", DRIVES_TAKES_ANY, .unit = 0}};
static const drives_config_t disks = {
	.dir = DIRECTORY, .ext = "DSK", .drives = 1, .formats = 1, .geometry = geometry, .slots = drive_slots,
};
static uint8_t memory[0x4000];
static rom_t small_rom[1];
static const romslot_t slots[] = {
	{"MAIN", "Main ROM", 0xc000, 0x1000, "MAIN.ROM", small_rom, 1, .needed = true},
	{"OPT", "Option ROM", 0xe000, 0x1000, "OPT.ROM", small_rom, 0, .needed = false},
	{"EXTRA", "Extra ROM", 0xf000, 0x1000, NULL, small_rom, 0, .off = true},
};
static romslots_config_t config = {
	.title = "ROMs", .slots = slots, .n = 3, .memory = memory, .base = 0xc000, .size = sizeof memory,
};

static void start_slots(void) {
	start();
	small_rom[0] = known[2];
	drives_init(&disks);
	config.pad = 0;
	romslots_init(&config);
	CHECK_EQ(f_mkdir(DIRECTORY), FR_OK);
}

// n bytes of value from address on.
static bool filled(uint32_t address, uint32_t n, uint8_t value) {
	for (uint32_t i = 0; i < n; ++i) {
		if (memory[address - 0xc000 + i] != value) {
			return false;
		}
	}
	return true;
}

static const char *message(unsigned n) {
	static char text[81];
	romslots_message(text, sizeof text, n);
	return text;
}

static void put_config(const char *text) {
	put(DIRECTORY "/ROMS.CFG", (const uint8_t *)text, strlen(text));
}

static bool config_is(const char *want) {
	char text[200];
	FIL f;
	UINT n = 0;
	if (f_open(&f, DIRECTORY "/ROMS.CFG", FA_READ) != FR_OK) {
		return false;
	}
	CHECK_EQ(f_read(&f, text, sizeof text - 1, &n), FR_OK);
	f_close(&f);
	text[n] = '\0';
	return strcmp(text, want) == 0;
}

static void test_slots_default(void) {
	start_slots();
	CHECK(!romslots_load()); // the needed one
	CHECK(romslots_failed(0) && !romslots_failed(1) && !romslots_failed(2));
	CHECK(strcmp(message(0), "Main ROM: /TRS80/MAIN.ROM is not on the card") == 0);
	CHECK(strcmp(message(2), "Extra ROM: off") == 0);
	CHECK(strcmp(message(1), "Option ROM: /TRS80/OPT.ROM is not on the card") == 0);
	put(DIRECTORY "/ANY.BIN", small, sizeof small); // a known one, but not asked for
	CHECK(!romslots_load());
	put(DIRECTORY "/MAIN.ROM", small, sizeof small);
	CHECK(romslots_load());
	CHECK(strcmp(message(0), "Main ROM: Small (MAIN.ROM)") == 0);
	CHECK(filled(0xc000, sizeof small, 2)); // then padding, and nothing elsewhere
	CHECK(filled(0xc000 + sizeof small, sizeof memory - sizeof small, 0xff));
	CHECK_EQ(romslots_state(0)->length, 0x1000);
	CHECK_EQ(romslots_state(1)->length, 0);

	// Another padding, also 0.
	config.pad = ROMSLOTS_PAD(0);
	CHECK(romslots_load());
	CHECK(filled(0xc000, sizeof small, 2) && filled(0xc000 + sizeof small, sizeof memory - sizeof small, 0));
}

static void test_slots_chosen(void) {
	start_slots();
	put(DIRECTORY "/MAIN.ROM", small, sizeof small);
	put(DIRECTORY "/OPT.ROM", v13, 100);
	put(DIRECTORY "/SMALL.BIN", small, sizeof small);
	put(DIRECTORY "/BIG.BIN", v13, 0x1800);
	put(DIRECTORY "/TINY.BIN", v12, 16);
	romslot_choice_t c[ROMSLOTS_MAX], back[ROMSLOTS_MAX];
	romslots_read(c);
	CHECK(c[0].on && c[1].on && !c[2].on);
	CHECK_EQ(c[2].address, 0xf000);

	// An unknown one, longer than its slot: it runs on into the next one's
	// place; that one on top of it, moved, is loaded later and wins.
	// None in the second, though its default is there.
	strcpy(c[0].file, "BIG.BIN");
	c[1].file[0] = '\0';
	CHECK(romslots_write(c));
	CHECK(config_is("MAIN=BIG.BIN,,ON\r\nOPT=,,ON\r\n"));
	romslots_read(back);
	CHECK(memcmp(back, c, sizeof back) == 0);
	CHECK(romslots_load());
	CHECK_EQ(romslots_state(0)->length, 0x1800);
	CHECK(strcmp(message(1), "Option ROM: none chosen") == 0);
	CHECK(filled(0xc000, 0x1800, 13) && filled(0xd800, 0x2800, 0xff));
	strcpy(c[1].file, "TINY.BIN");
	c[1].address = 0xd000;
	c[2].on = true;
	strcpy(c[2].file, "SMALL.BIN");
	CHECK(romslots_write(c));
	CHECK(config_is("MAIN=BIG.BIN,,ON\r\nOPT=TINY.BIN,D000,ON\r\nEXTRA=SMALL.BIN,,ON\r\n"));
	romslots_read(back);
	CHECK(memcmp(back, c, sizeof back) == 0);
	CHECK(romslots_load());
	CHECK(filled(0xc000, 0x1000, 13) && filled(0xd000, 16, 12) && filled(0xd010, 0x0ff0, 0xff));
	CHECK(filled(0xf000, sizeof small, 2));

	// Padding ends with the address space; a file that does not fit is not cut.
	c[1].address = 0xfff0;
	c[2].on = false;
	CHECK(romslots_write(c));
	CHECK(romslots_load());
	CHECK_EQ(romslots_state(1)->length, 16);
	CHECK(filled(0xfff0, 16, 12));
	static const uint32_t bad[] = {0xfff1, 0xbfff, 0, 0x10000, 0xffffffff};
	for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
		c[1].address = bad[i];
		CHECK(romslots_write(c));
		CHECK(!romslots_load());
		CHECK(romslots_failed(1) && !romslots_failed(0));
		CHECK_EQ(romslots_state(1)->result, ROM_NO_ROOM);
	}
	c[1].address = 0xfff1;
	CHECK(romslots_write(c));
	CHECK(!romslots_load());
	CHECK(strcmp(message(1), "Option ROM: TINY.BIN does not fit at FFF1h") == 0);

	// Off, what is wrong with it does not matter.
	c[1].on = false;
	CHECK(romslots_write(c));
	CHECK(romslots_load());

	// One chosen that is gone is said so, also for a slot that may be empty.
	c[1] = (romslot_choice_t){.file = "TINY.BIN", .address = 0xe000, .on = true};
	CHECK(romslots_write(c));
	CHECK_EQ(f_unlink(DIRECTORY "/TINY.BIN"), FR_OK);
	CHECK(!romslots_load());
	CHECK(strcmp(message(1), "Option ROM: /TRS80/TINY.BIN is not on the card") == 0);

	// None in the needed one.
	c[1].file[0] = c[0].file[0] = '\0';
	CHECK(romslots_write(c));
	CHECK(!romslots_load());
	CHECK(strcmp(message(0), "Main ROM: none chosen") == 0);

	// Back to the defaults: nothing is kept on the card.
	romslots_defaults(c);
	CHECK(romslots_write(c));
	CHECK_EQ(f_stat(DIRECTORY "/ROMS.CFG", NULL), FR_NO_FILE);
	CHECK(romslots_write(c));
	CHECK(romslots_load());
	CHECK(romslots_state(0)->report.rom == &small_rom[0]);
}

// As edited by hand, and as damaged.
static void test_slots_config(void) {
	start_slots();
	romslot_choice_t c[ROMSLOTS_MAX], d[ROMSLOTS_MAX];
	romslots_defaults(d);
	put_config("\n  opt = my.rom , d800 , off\nMAIN=main.rom,,OFF\r\nNONE=X,1,ON\nEXTRA=,,on");
	romslots_read(c);
	CHECK(strcmp(c[1].file, "MY.ROM") == 0 && !c[1].on);
	CHECK_EQ(c[1].address, 0xd800);
	CHECK(strcmp(c[0].file, "MAIN.ROM") == 0);
	CHECK(c[0].on); // needed: not off
	CHECK(c[2].on);
	put_config("MAIN\nOPT=../../SECRET.TXT,XYZ,MAYBE\nEXTRA=MUCHTOOLONG.NAME\n=\n,,,\nOPT");
	romslots_read(c);
	CHECK(memcmp(c, d, sizeof c) == 0);
	static char longer[2000];
	memset(longer, 'A', sizeof longer - 1);
	put_config(longer);
	romslots_read(c);
	CHECK(memcmp(c, d, sizeof c) == 0);
}

static bool file_is(const char *path, const char *want) {
	static char text[DRIVES_SET_TEXT + 1];
	FIL f;
	UINT n = 0;
	if (f_open(&f, path, FA_READ) != FR_OK) {
		return false;
	}
	CHECK_EQ(f_read(&f, text, sizeof text - 1, &n), FR_OK);
	f_close(&f);
	text[n] = '\0';
	if (strcmp(text, want) != 0) {
		fprintf(stderr, "%s has:\n%s\n", path, text);
		return false;
	}
	return true;
}

// A drive set's ROM lines (bd o62.4.3): written after its drives, every
// slot's; read back; a set without them says so; its drives written again
// (a disk renamed) keep them, and its ROMs written again keep its drives.
static void test_slots_set(void) {
	start_slots();
	put(DIRECTORY "/LDOS.DSK", (const uint8_t *)"x", 1);
	const char images[DRIVES][DRIVES_NAME_MAX + 1] = {"LDOS"};
	CHECK(drives_set_write("LDOS", images));
	romslot_choice_t c[ROMSLOTS_MAX], back[ROMSLOTS_MAX];
	CHECK(!romslots_set_read("LDOS", back)); // no ROM lines: the ROMs stay as they are
	romslots_defaults(c);
	strcpy(c[0].file, "MODEL4.ROM");
	c[1].address = 0xd000;
	c[2].on = true;
	CHECK(romslots_set_write("LDOS", c));
	CHECK(file_is(DIRECTORY "/SETS/LDOS.SET",
		"0=LDOS\r\nROM.MAIN=MODEL4.ROM,,ON\r\nROM.OPT=OPT.ROM,D000,ON\r\nROM.EXTRA=,,ON\r\n"));
	CHECK(romslots_set_read("LDOS", back));
	CHECK(memcmp(c, back, sizeof c) == 0);
	CHECK_EQ(drives_rename("LDOS", "LDOS53"), DRIVES_OK);
	CHECK(file_is(DIRECTORY "/SETS/LDOS.SET",
		"0=LDOS53\r\nROM.MAIN=MODEL4.ROM,,ON\r\nROM.OPT=OPT.ROM,D000,ON\r\nROM.EXTRA=,,ON\r\n"));
	char drives[DRIVES][DRIVES_NAME_MAX + 1];
	CHECK(drives_set_read("LDOS", drives));
	CHECK(strcmp(drives[0], "LDOS53") == 0);
	c[2].on = false;
	CHECK(romslots_set_write("LDOS", c));
	CHECK(file_is(DIRECTORY "/SETS/LDOS.SET",
		"0=LDOS53\r\nROM.MAIN=MODEL4.ROM,,ON\r\nROM.OPT=OPT.ROM,D000,ON\r\nROM.EXTRA=,,OFF\r\n"));
	// Written by hand: lower case, blanks; a set of ROMs only is made.
	put(DIRECTORY "/SETS/HAND.SET", (const uint8_t *)"rom.main = my.rom\nrom.none=x\n0=LDOS53\n", 38);
	CHECK(romslots_set_read("HAND", back));
	CHECK(strcmp(back[0].file, "MY.ROM") == 0);
	CHECK(strcmp(back[1].file, "OPT.ROM") == 0);
	CHECK(romslots_set_write("NEW", c));
	CHECK(!drives_set_read("NEW", drives) || !drives[0][0]);
	CHECK(romslots_set_read("NEW", back));
	CHECK(!romslots_set_read("bad name", back));
}

int main(void) {
	RUN(test_identify);
	RUN(test_files);
	RUN(test_copy);
	RUN(test_slots_default);
	RUN(test_slots_chosen);
	RUN(test_slots_config);
	RUN(test_slots_set);
	f_unmount("");
	diskio_ram_free();
	return tests_done();
}
