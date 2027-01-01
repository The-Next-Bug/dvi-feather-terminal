// The drives (src/disks/drives.h) with descriptions that are not CP/M's:
// another directory, extension and number of drives, sectors of 256 and
// 512 bytes, two sides, sector numbers from 0. test_machine covers the
// CP/M machine's (cpmdisks.h).

#include <stdio.h>
#include <string.h>

#include "diskio_ram.h"
#include "drives.h"
#include "ff.h"
#include "test.h"

#define VOLUME_SECTORS (64u * 1024 * 1024 / 512)

static FATFS fs;
static uint8_t scratch[4096];

enum { T_SSSD = 1, T_DSDD };
static const drives_geometry_t trs_geometry[] = {
	[T_SSSD - 1] = DRIVES_GEOMETRY("35 tracks", "SS", 35, 1, 10, 256, 0, false),
	[T_DSDD - 1] = DRIVES_GEOMETRY("40 tracks, 2 sides", "DS", 40, 2, 18, 256, 1, true),
};
static const drives_slot_t trs_slots[] = {
	{"0", DRIVES_TAKES_ANY, .unit = 1, .image = "BOOT"}, // unit: the select bits
	{"1", DRIVES_TAKES_ANY, .unit = 2},
	{"2", DRIVES_TAKES_ANY, .unit = 4, .image = "DATA"},
	{"3", DRIVES_TAKES_ANY, .unit = 8},
};
static const drives_config_t trs = {
	.dir = "/TRS80",
	.ext = "TRS",
	.drives = 4,
	.formats = 2,
	.blank = 0x6d,
	.geometry = trs_geometry,
	.slots = trs_slots,
};

enum { P_HD = 1, P_360 };
static const drives_geometry_t pc_geometry[] = { // the largest first
	[P_HD - 1] = DRIVES_GEOMETRY("10 MB disk", "10MB", 306, 4, 17, 512, 1, true),
	[P_360 - 1] = DRIVES_GEOMETRY("360 KB", "360", 40, 2, 9, 512, 1, true),
};
static const drives_slot_t pc_slots[] = {
	{"A", DRIVES_TAKES(P_360), .unit = 0x00},
	{"B", DRIVES_TAKES(P_360), .unit = 0x01},
	{"HD0", DRIVES_TAKES(P_HD), .unit = 0x80, .fixed = true},
};
static const drives_config_t pc = {
	.dir = "/PC",
	.ext = "IMG",
	.drives = 3,
	.formats = 2,
	.blank = 0xf6,
	.geometry = pc_geometry,
	.slots = pc_slots,
};

static void card(void) {
	drives_unmount_all();
	f_unmount("");
	diskio_ram_init(VOLUME_SECTORS);
	const MKFS_PARM opt = {.fmt = FM_FAT32, .au_size = 512};
	CHECK_EQ(f_mkfs("", &opt, scratch, sizeof scratch), FR_OK);
	CHECK_EQ(f_mount(&fs, "", 1), FR_OK);
}

static bool exists(const char *path) {
	FILINFO info;
	return f_stat(path, &info) == FR_OK;
}

// Before drives_init there are no drives: nothing breaks, nothing is
// written to the card.
static void test_no_description(void) {
	card();
	char names[4][DRIVES_NAME_MAX + 1];
	uint8_t buf[512];
	CHECK_EQ(drives_count(), 0);
	CHECK(drives_name(0) == NULL);
	CHECK_EQ(drives_mount(0, "BOOT"), DRIVES_NOT_FOUND);
	CHECK_EQ(drives_create("BOOT", 1, scratch, sizeof scratch, NULL, NULL), DRIVES_NOT_FOUND);
	CHECK(drives_geometry(1) == NULL);
	CHECK_EQ(drives_list(names, 4), 0);
	CHECK_EQ(drives_read_sector(0, 0, 0, 0, buf, sizeof buf, NULL), DRIVES_ST_NO_DISK);
	CHECK(!drives_load_config());
	drives_save_config();
	DIR dir;
	FILINFO info;
	CHECK_EQ(f_opendir(&dir, "/"), FR_OK);
	CHECK_EQ(f_readdir(&dir, &info), FR_OK);
	CHECK_EQ(info.fname[0], 0); // an empty card still
	f_closedir(&dir);
}

static void write_text(FIL *f, const char *text) {
	UINT done;
	CHECK_EQ(f_write(f, text, (UINT)strlen(text), &done), FR_OK);
}

static void fill(uint8_t *buf, size_t n, unsigned seed) {
	for (size_t i = 0; i < n; ++i) {
		buf[i] = (uint8_t)(seed * 31 + i);
	}
}

// Every sector of drive d written with its own contents, and where the
// image file has them: track by track, side by side, in order.
static void check_layout(unsigned d, const char *path) {
	const drives_geometry_t *g = drives_geometry(drives_format(d));
	uint8_t buf[512], want[512];
	unsigned n = 0;
	for (unsigned t = 0; t < g->tracks; ++t) {
		for (unsigned h = 0; h < g->sides; ++h) {
			for (unsigned s = 0; s < g->sectors; ++s) {
				fill(buf, g->sector_size, n++);
				CHECK_EQ(drives_write_sector(d, t, h, s + g->first_sector, buf, NULL), DRIVES_ST_OK);
			}
		}
	}
	CHECK(drives_flush());
	FIL f;
	CHECK_EQ(f_open(&f, path, FA_READ), FR_OK);
	CHECK_EQ(f_size(&f), g->size);
	bool same = true;
	for (unsigned i = 0; i < n; ++i) {
		UINT got;
		f_read(&f, buf, g->sector_size, &got);
		fill(want, g->sector_size, i);
		same = same && got == g->sector_size && memcmp(buf, want, got) == 0;
	}
	CHECK(same);
	f_close(&f);
	// Backwards through the drive.
	same = true;
	for (unsigned i = n; i-- > 0;) {
		unsigned s = i % g->sectors, h = i / g->sectors % g->sides, t = i / g->sectors / g->sides;
		same = same && drives_read_sector(d, t, h, s + g->first_sector, buf, sizeof buf, NULL) == DRIVES_ST_OK;
		fill(want, g->sector_size, i);
		same = same && memcmp(buf, want, g->sector_size) == 0;
	}
	CHECK(same);
}

static void test_trs80(void) {
	card();
	drives_init(&trs);
	CHECK_EQ(drives_count(), 4);
	CHECK_EQ(trs_geometry[0].size, 89600);
	CHECK_EQ(drives_create("boot", T_SSSD, scratch, sizeof scratch, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_create("DATA", T_DSDD, scratch, sizeof scratch, NULL, NULL), DRIVES_OK);
	CHECK(exists("/TRS80/BOOT.TRS"));
	CHECK(!exists("/DISKS80"));
	CHECK(!drives_load_config()); // none yet: the default images
	CHECK(strcmp(drives_name(0), "BOOT") == 0 && strcmp(drives_name(2), "DATA") == 0);
	CHECK(drives_name(1) == NULL);
	CHECK(!drives_mount_defaults());
	CHECK_EQ(drives_mount(4, "DATA"), DRIVES_NOT_FOUND); // only 4 drives

	uint8_t buf[512];
	drives_sector_t attr;
	CHECK_EQ(drives_read_sector(0, 0, 0, 0, buf, sizeof buf, &attr), DRIVES_ST_OK); // sector 0
	CHECK_EQ(buf[255], 0x6d);
	CHECK_EQ(attr.size, 256);
	CHECK(!attr.mfm && !attr.deleted);
	CHECK_EQ(drives_read_sector(0, 0, 0, 10, buf, sizeof buf, NULL), DRIVES_ST_SECTOR);
	CHECK_EQ(drives_read_sector(0, 0, 1, 0, buf, sizeof buf, NULL), DRIVES_ST_TRACK); // one side
	CHECK_EQ(drives_read_sector(2, 0, 1, 0, buf, sizeof buf, NULL), DRIVES_ST_SECTOR); // from 1
	CHECK_EQ(drives_read_sector(2, 39, 1, 18, buf, sizeof buf, &attr), DRIVES_ST_OK);
	CHECK(attr.mfm);
	CHECK_EQ(drives_read_sector(8, 0, 0, 0, buf, sizeof buf, NULL), DRIVES_ST_DRIVE);

	// No room: the attributes alone, and no access.
	drives_activity();
	buf[0] = 1;
	attr.size = 0;
	CHECK_EQ(drives_read_sector(2, 0, 0, 1, buf, 128, &attr), DRIVES_ST_ATTR);
	CHECK_EQ(attr.size, 256);
	CHECK_EQ(buf[0], 1);
	CHECK_EQ(drives_activity(), 0);

	// What a flat image cannot keep is refused, not dropped.
	fill(buf, 256, 5);
	attr = (drives_sector_t){.size = 256, .mfm = true, .deleted = true};
	CHECK_EQ(drives_write_sector(2, 0, 0, 1, buf, &attr), DRIVES_ST_ATTR);
	attr.deleted = false;
	attr.mfm = false;
	CHECK_EQ(drives_write_sector(2, 0, 0, 1, buf, &attr), DRIVES_ST_ATTR);
	attr.mfm = true;
	attr.size = 512;
	CHECK_EQ(drives_write_sector(2, 0, 0, 1, buf, &attr), DRIVES_ST_ATTR);
	CHECK_EQ(drives_read_sector(2, 0, 0, 1, buf, sizeof buf, NULL), DRIVES_ST_OK);
	CHECK_EQ(buf[0], 0x6d);
	attr.size = 256;
	fill(buf, 256, 5);
	CHECK_EQ(drives_write_sector(2, 0, 0, 1, buf, &attr), DRIVES_ST_OK);

	check_layout(0, "/TRS80/BOOT.TRS");
	check_layout(2, "/TRS80/DATA.TRS");
}

// DRIVES.CFG and the sets: in the firmware's directory, a line for each of
// its drives.
static void test_trs80_config(void) {
	card();
	drives_init(&trs);
	CHECK_EQ(drives_create("ONE", T_SSSD, scratch, sizeof scratch, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_create("TWO", T_DSDD, scratch, sizeof scratch, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_mount(1, "ONE"), DRIVES_OK);
	CHECK_EQ(drives_mount(3, "TWO"), DRIVES_OK);
	drives_save_config();
	char text[128];
	FIL f;
	UINT n = 0;
	CHECK_EQ(f_open(&f, "/TRS80/DRIVES.CFG", FA_READ), FR_OK);
	f_read(&f, text, sizeof text - 1, &n);
	f_close(&f);
	text[n] = '\0';
	CHECK(strcmp(text, "0=\r\n1=ONE\r\n2=\r\n3=TWO\r\n") == 0);
	drives_unmount_all();
	CHECK(drives_load_config());
	CHECK(strcmp(drives_name(1), "ONE") == 0 && strcmp(drives_name(3), "TWO") == 0);

	char images[DRIVES][DRIVES_NAME_MAX + 1] = {"ONE", "TWO"}, names[8][DRIVES_NAME_MAX + 1];
	CHECK(drives_set_write("PAIR", images));
	CHECK(exists("/TRS80/SETS/PAIR.SET"));
	CHECK_EQ(drives_sets(names, 8), 1);
	CHECK_EQ(drives_list(names, 8), 2);
	CHECK(strcmp(names[0], "ONE") == 0 && strcmp(names[1], "TWO") == 0);
	// Renamed: on its drive and in the set.
	CHECK_EQ(drives_rename("TWO", "THREE"), DRIVES_OK);
	CHECK(exists("/TRS80/THREE.TRS"));
	CHECK(strcmp(drives_name(3), "THREE") == 0);
	CHECK(drives_set_read("PAIR", images));
	CHECK(strcmp(images[1], "THREE") == 0);
	CHECK_EQ(drives_remove("THREE"), DRIVES_OK);
	CHECK(drives_name(3) == NULL);
}

static void test_pc(void) {
	card();
	drives_init(&pc);
	CHECK_EQ(drives_create("C", P_HD, scratch, sizeof scratch, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_create("DOS", P_360, scratch, sizeof scratch, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_mount(0, "DOS"), DRIVES_OK);
	CHECK_EQ(drives_mount(2, "C"), DRIVES_OK);
	CHECK_EQ(drives_format(0), P_360);
	check_layout(0, "/PC/DOS.IMG");
	check_layout(2, "/PC/C.IMG");

	// Kinds of drives: what the machine calls them, and what they take. A
	// disk of the wrong kind is refused, also from DRIVES.CFG.
	CHECK_EQ(drives_of_unit(0x80), 2);
	CHECK_EQ(drives_of_unit(0x01), 1);
	CHECK_EQ(drives_of_unit(0x81), DRIVES);
	CHECK(drives_slot(2)->fixed && !drives_slot(0)->fixed && !drives_slot(3));
	CHECK(drives_takes(2, P_HD) && !drives_takes(2, P_360) && !drives_takes(2, DRIVES_NONE));
	drives_unmount_all();
	CHECK_EQ(drives_mount(2, "DOS"), DRIVES_WRONG_KIND);
	CHECK_EQ(drives_mount(0, "C"), DRIVES_WRONG_KIND);
	CHECK(drives_name(0) == NULL && drives_name(2) == NULL);
	FIL f;
	CHECK_EQ(f_open(&f, "/PC/DRIVES.CFG", FA_WRITE | FA_CREATE_ALWAYS), FR_OK);
	write_text(&f, " hd0 = c \r\nA=C\r\nHD=C\nB=dos\r\nC=DOS\r\n");
	f_close(&f);
	CHECK(drives_load_config());
	CHECK(drives_name(0) == NULL);
	CHECK(drives_name(1) && strcmp(drives_name(1), "DOS") == 0);
	CHECK(drives_name(2) && strcmp(drives_name(2), "C") == 0);
	drives_unmount_all();

	// The largest format that fits, in any order of the table; the RAM disk
	// in it, and gone with another description.
	CHECK_EQ(drives_format_fit(400000), P_360);
	CHECK_EQ(drives_format_fit(20000000), P_HD);
	CHECK_EQ(drives_format_fit(1000), DRIVES_NONE);
	static uint8_t ram[40 * 2 * 9 * 512];
	drives_set_ramdisk(ram, P_360);
	CHECK_EQ(ram[sizeof ram - 1], 0xf6);
	CHECK_EQ(drives_mount(2, DRIVES_RAMDISK), DRIVES_WRONG_KIND);
	CHECK_EQ(drives_mount(1, DRIVES_RAMDISK), DRIVES_OK);
	uint8_t buf[512];
	fill(buf, sizeof buf, 9);
	CHECK_EQ(drives_write_sector(1, 39, 1, 9, buf, NULL), DRIVES_ST_OK);
	CHECK(memcmp(ram + sizeof ram - 512, buf, 512) == 0);
	memset(buf, 0, sizeof buf);
	CHECK_EQ(drives_read_sector(1, 39, 1, 9, buf, sizeof buf, NULL), DRIVES_ST_OK);
	CHECK(memcmp(ram + sizeof ram - 512, buf, 512) == 0);

	drives_init(&trs);
	CHECK(drives_name(0) == NULL && drives_name(1) == NULL);
	CHECK_EQ(drives_ramdisk_format(), DRIVES_NONE);
	CHECK_EQ(drives_mount(0, "DOS"), DRIVES_NOT_FOUND); // /PC's, not /TRS80's
}

// letni-pc's (bd adn.4): a format of any size, after the exact ones; its
// sectors by number (LBA), the image's own size telling how many.
static void test_any_size(void) {
	static const drives_geometry_t geometry[] = {
		DRIVES_GEOMETRY("360 KB", "360", 40, 2, 9, 512, 1, true),
		{.name = "hard disk", .short_name = "HD", .tracks = 2, .sides = 16, .sectors = 63, .sector_size = 512,
			.first_sector = 1, .size = 2u * 16 * 63 * 512, .any_size = true},
	};
	static const drives_slot_t slots[] = {
		{"A", DRIVES_TAKES(1), .unit = 0x00},
		{"C", DRIVES_TAKES(2), .unit = 0x80, .fixed = true},
	};
	static const drives_config_t config = {.dir = "/LETNIPC", .ext = "IMG", .drives = 2, .formats = 2,
		.geometry = geometry, .slots = slots};
	card();
	drives_init(&config);
	CHECK(drives_make_dir());
	// 3000 sectors (not a size the table has), 1 MB less a sector (too
	// small), and one not a whole number of sectors.
	const struct {
		const char *path;
		uint32_t bytes;
	} images[] = {{"/LETNIPC/BIG.IMG", 3000u * 512}, {"/LETNIPC/SMALL.IMG", 2u * 16 * 63 * 512 - 512},
		{"/LETNIPC/ODD.IMG", 3000u * 512 + 1}};
	for (unsigned i = 0; i < 3; ++i) {
		FIL f;
		CHECK_EQ(f_open(&f, images[i].path, FA_WRITE | FA_CREATE_NEW), FR_OK);
		CHECK_EQ(f_lseek(&f, images[i].bytes), FR_OK);
		CHECK_EQ(f_close(&f), FR_OK);
	}
	CHECK_EQ(drives_mount(1, "SMALL"), DRIVES_BAD_IMAGE);
	CHECK_EQ(drives_mount(1, "ODD"), DRIVES_BAD_IMAGE);
	CHECK_EQ(drives_mount(0, "BIG"), DRIVES_WRONG_KIND);
	CHECK_EQ(drives_mount(1, "BIG"), DRIVES_OK);
	CHECK_EQ(drives_format(1), 2);
	CHECK_EQ(drives_sectors(1), 3000);
	CHECK_EQ(drives_sectors(0), 0);
	CHECK_EQ(drives_format_fit(10000000), 1); // never offered for a RAM disk
	uint8_t buf[512], back[512];
	fill(buf, sizeof buf, 3);
	CHECK_EQ(drives_write_lba(1, 2999, 1, buf), DRIVES_ST_OK);
	CHECK_EQ(drives_write_lba(1, 3000, 1, buf), DRIVES_ST_SECTOR);
	CHECK_EQ(drives_read_lba(1, 3000, 1, back), DRIVES_ST_SECTOR);
	CHECK_EQ(drives_read_lba(0, 0, 1, back), DRIVES_ST_NO_DISK);
	memset(back, 0, sizeof back);
	CHECK_EQ(drives_read_lba(1, 2999, 1, back), DRIVES_ST_OK);
	CHECK(memcmp(buf, back, sizeof buf) == 0);
	uint8_t run[3 * 512], run_back[4 * 512];
	fill(run, sizeof run, 9);
	CHECK_EQ(drives_write_lba(1, 2996, 3, run), DRIVES_ST_OK);
	CHECK_EQ(drives_read_lba(1, 2996, 4, run_back), DRIVES_ST_OK);
	CHECK(memcmp(run, run_back, sizeof run) == 0 && memcmp(buf, run_back + sizeof run, sizeof buf) == 0);
	CHECK_EQ(drives_write_lba(1, 2998, 3, run), DRIVES_ST_SECTOR); // past the end: nothing of it
	CHECK_EQ(drives_read_lba(1, 2997, 4, run_back), DRIVES_ST_SECTOR);
	CHECK_EQ(drives_read_lba(1, 2999, 1, back), DRIVES_ST_OK);
	CHECK(memcmp(buf, back, sizeof buf) == 0);
	drives_unmount_all();
	FIL f;
	CHECK_EQ(f_open(&f, "/LETNIPC/BIG.IMG", FA_READ), FR_OK);
	CHECK_EQ(f_lseek(&f, 2999u * 512), FR_OK);
	UINT n;
	CHECK_EQ(f_read(&f, back, sizeof back, &n), FR_OK);
	CHECK(n == sizeof back && memcmp(buf, back, sizeof buf) == 0);
	f_close(&f);
}

static void sized_file(const char *path, uint32_t bytes) {
	FIL f;
	CHECK_EQ(f_open(&f, path, FA_WRITE | FA_CREATE_NEW), FR_OK);
	CHECK_EQ(f_lseek(&f, bytes), FR_OK);
	CHECK_EQ(f_close(&f), FR_OK);
}

// The Macintosh's (bd isx.14, isx.13): CD-ROMs and floppies beside the disks, by
// their extensions; floppy images with a header.
static void test_kinds(void) {
	static drives_geometry_t geometry[] = {
		{"1 MB disk", "1M", 2, 16, 64, 512, 1, false, 1u << 20, false, true, 0, false, 0, 0, false},
		{.name = "hard disk", .short_name = "HD", .sector_size = 512, .size = 512, .any_size = true},
		{.name = "CD-ROM", .short_name = "CD", .sector_size = 512, .size = 2048, .any_size = true, .kind = 1,
			.read_only = true},
		DRIVES_GEOMETRY("copied floppy", "COPY", 2, 1, 4, 512, 1, true), // made into one with a header below
		{"floppy", "FD", 2, 1, 4, 512, 1, true, 4096, false, false, 2, false, 0, 0, false},
	};
	geometry[3].kind = 2;
	geometry[3].read_only = true;
	geometry[3].before = 84;
	geometry[3].after = 96;
	static const drives_slot_t slots[] = {{"0", DRIVES_TAKES_ANY, .unit = 0}, {"1", DRIVES_TAKES_ANY, .unit = 1}};
	static const drives_config_t config = {.dir = "/MAC", .ext = "HDA", .more = {{"ISO", 1}, {"DSK", 2}, {"IMG", 2}}, .drives = 2, .formats = 5,
		.geometry = geometry, .slots = slots};
	static uint8_t scratch[4096];
	card();
	drives_init(&config);
	CHECK(drives_make_dir());
	sized_file("/MAC/CD.ISO", 1u << 20); // as large as a disk that can be made
	sized_file("/MAC/BOTH.ISO", 8192);
	sized_file("/MAC/BOTH.HDA", 4096);
	CHECK_EQ(drives_create("NEW", 1, scratch, sizeof scratch, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_create("CD", 1, scratch, sizeof scratch, NULL, NULL), DRIVES_EXISTS);
	CHECK(drives_create("CD2", 3, scratch, sizeof scratch, NULL, NULL) != DRIVES_OK);
	char names[8][DRIVES_NAME_MAX + 1];
	CHECK_EQ(drives_list(names, 8), 3);
	CHECK(!strcmp(names[0], "BOTH") && !strcmp(names[1], "CD") && !strcmp(names[2], "NEW"));
	CHECK_EQ(drives_image_format("CD"), 3);
	CHECK_EQ(drives_image_format("BOTH"), 2);
	CHECK_EQ(drives_mount(0, "CD"), DRIVES_OK);
	CHECK_EQ(drives_mount(1, "NEW"), DRIVES_OK);
	CHECK(drives_kind(0) == 1 && drives_kind(1) == 0 && drives_kind(DRIVES) == 0);
	CHECK(drives_read_only(0) && !drives_read_only(1) && !drives_read_only(DRIVES));
	CHECK_EQ(drives_sectors(0), 2048);
	uint8_t buf[512] = {1};
	CHECK_EQ(drives_read_lba(0, 2047, 1, buf), DRIVES_ST_OK);
	CHECK(drives_write_lba(0, 0, 1, buf) != DRIVES_ST_OK);
	CHECK_EQ(drives_write_lba(1, 0, 1, buf), DRIVES_ST_OK);
	CHECK_EQ(drives_rename("CD", "NEW"), DRIVES_EXISTS);
	CHECK_EQ(drives_rename("CD", "SYS75"), DRIVES_OK);
	CHECK(!strcmp(drives_name(0), "SYS75") && drives_kind(0) == 1);
	FILINFO info;
	CHECK_EQ(f_stat("/MAC/SYS75.ISO", &info), FR_OK);
	CHECK_EQ(drives_remove("SYS75"), DRIVES_OK);
	CHECK(drives_name(0) == NULL);
	CHECK_EQ(f_stat("/MAC/SYS75.ISO", &info), FR_NO_FILE);

	CHECK_EQ(drives_create("FLOPPY", 5, scratch, sizeof scratch, NULL, NULL), DRIVES_OK);
	CHECK_EQ(f_stat("/MAC/FLOPPY.DSK", &info), FR_OK);
	CHECK_EQ(drives_create("FLOPPY", 1, scratch, sizeof scratch, NULL, NULL), DRIVES_EXISTS);
	CHECK_EQ(drives_create("COPY", 4, scratch, sizeof scratch, NULL, NULL), DRIVES_NOT_FOUND);
	sized_file("/MAC/COPY.IMG", 84 + 4096 + 96);
	sized_file("/MAC/RAW.IMG", 4096);
	sized_file("/MAC/ODD.IMG", 4097);
	CHECK_EQ(drives_image_format("RAW"), 5);
	CHECK_EQ(drives_image_format("ODD"), DRIVES_NONE);
	FIL f;
	UINT n;
	CHECK_EQ(f_open(&f, "/MAC/COPY.IMG", FA_WRITE), FR_OK);
	CHECK_EQ(f_lseek(&f, 84 + 512), FR_OK);
	CHECK_EQ(f_write(&f, "second", 6, &n), FR_OK);
	f_close(&f);
	CHECK_EQ(drives_mount(0, "COPY"), DRIVES_OK);
	CHECK_EQ(drives_format(0), 4);
	CHECK_EQ(drives_sectors(0), 8);
	CHECK_EQ(drives_read_lba(0, 1, 1, buf), DRIVES_ST_OK);
	CHECK(memcmp(buf, "second", 7) == 0);
	CHECK_EQ(drives_read_sector(0, 0, 0, 2, buf, sizeof buf, NULL), DRIVES_ST_OK);
	CHECK(memcmp(buf, "second", 7) == 0);
	CHECK(drives_read_only(0));
	CHECK_EQ(drives_write_lba(0, 1, 1, buf), DRIVES_ST_WRITE);
	CHECK_EQ(drives_write_sector(0, 0, 0, 2, buf, NULL), DRIVES_ST_WRITE);
	drives_unmount_all();
}

// Reads all over the drive in slot d: what they cost the card.
static unsigned random_reads(unsigned d, unsigned n) {
	const drives_geometry_t *g = drives_geometry(drives_format(d));
	uint8_t buf[512];
	uint32_t r = 1;
	diskio_ram_reads();
	for (unsigned i = 0; i < n; ++i) {
		r = r * 1103515245u + 12345u;
		uint32_t at = (r >> 8) % (g->size / g->sector_size);
		CHECK_EQ(drives_read_sector(d, at / g->sectors / g->sides, at / g->sectors % g->sides,
			at % g->sectors + g->first_sector, buf, sizeof buf, NULL), DRIVES_ST_OK);
	}
	return diskio_ram_reads();
}

// A seek costs no FAT reads (fast seek), also for an image in more pieces than
// the small map has room for; one in more than the large one has (bd g53)
// works all the same.
static void test_seeks(void) {
	card();
	drives_init(&pc);
	CHECK_EQ(drives_create("C", P_HD, scratch, sizeof scratch, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_mount(2, "C"), DRIVES_OK);
	CHECK(random_reads(2, 1000) <= 1000);

	// A few pieces, then many: two files grown in turns.
	static const struct {
		const char *name, *path;
		unsigned piece;
		bool mapped;
	} files[] = {{"FEW", "/PC/FEW.IMG", 90 * 1024, true}, {"MANY", "/PC/MANY.IMG", 2048, true}, {"DUST", "/PC/DUST.IMG", 512, false}};
	for (unsigned i = 0; i < 3; ++i) {
		FIL f, other;
		CHECK_EQ(f_open(&f, files[i].path, FA_WRITE | FA_CREATE_ALWAYS), FR_OK);
		CHECK_EQ(f_open(&other, "/OTHER", FA_WRITE | FA_CREATE_ALWAYS), FR_OK);
		for (uint32_t done = 0; done < pc_geometry[P_360 - 1].size;) {
			uint32_t left = pc_geometry[P_360 - 1].size - done;
			done += left < files[i].piece ? left : files[i].piece;
			CHECK_EQ(f_lseek(&f, done), FR_OK); // grows it
			CHECK_EQ(f_lseek(&other, f_size(&other) + 512), FR_OK);
			CHECK_EQ(f_sync(&f), FR_OK);
			CHECK_EQ(f_sync(&other), FR_OK);
		}
		f_close(&f);
		f_close(&other);
		CHECK_EQ(drives_mount(1, files[i].name), DRIVES_OK);
		CHECK((random_reads(1, 1000) <= 1000) == files[i].mapped);
		check_layout(1, files[i].path);
	}
}

// Sector at of drive 0's DSDD, counted from 0, its contents by round.
static void nth(unsigned at, unsigned round, uint8_t buf[256]) {
	for (unsigned i = 0; i < 256; ++i) {
		buf[i] = (uint8_t)(at * 7 + (at >> 8) + round * 101 + i);
	}
}
static uint8_t nth_write(unsigned at, unsigned round) {
	uint8_t buf[256];
	nth(at, round, buf);
	return drives_write_sector(0, at / 36, at / 18 % 2, at % 18 + 1, buf, NULL);
}
static uint8_t nth_read(unsigned at, unsigned round, bool *same) {
	uint8_t buf[256], want[256];
	nth(at, round, want);
	const uint8_t st = drives_read_sector(0, at / 36, at / 18 % 2, at % 18 + 1, buf, sizeof buf, NULL);
	*same = memcmp(buf, want, sizeof buf) == 0;
	return st;
}

// After a card error a mounted image goes on as soon as the card does, with
// the right sectors, in one piece or too many to map; a write the machine was
// told is done is not lost by the card failing after it (bd 35u).
static void test_card_error(void) {
	enum { SECTORS = 40 * 2 * 18 };
	static uint8_t rounds[SECTORS];
	card();
	drives_init(&trs);
	CHECK(drives_make_dir());
	for (unsigned piece = 0; piece < 2; ++piece) {
		const char *name = piece ? "PIECES" : "WHOLE";
		FIL f, other;
		CHECK_EQ(f_open(&f, piece ? "/TRS80/PIECES.TRS" : "/TRS80/WHOLE.TRS", FA_WRITE | FA_CREATE_ALWAYS), FR_OK);
		CHECK_EQ(f_open(&other, "/OTHER", FA_WRITE | FA_CREATE_ALWAYS), FR_OK);
		for (uint32_t done = 0; done < SECTORS * 256u;) {
			done += piece ? 2048 : SECTORS * 256u;
			CHECK_EQ(f_lseek(&f, done), FR_OK);
			CHECK_EQ(f_lseek(&other, f_size(&other) + 512), FR_OK);
		}
		f_close(&f);
		f_close(&other);
		CHECK_EQ(drives_mount(0, name), DRIVES_OK);
		memset(rounds, 0, sizeof rounds);
		for (unsigned at = 0; at < SECTORS; ++at) {
			CHECK_EQ(nth_write(at, 0), DRIVES_ST_OK);
		}
		uint32_t r = 1;
		bool same;
		for (unsigned i = 0; i < 300; ++i) {
			unsigned at[4];
			for (unsigned k = 0; k < 4; ++k) {
				r = r * 1103515245u + 12345u;
				at[k] = (r >> 8) % SECTORS;
			}
			// Written, the card failing before the data is on it.
			CHECK_EQ(nth_write(at[0], ++rounds[at[0]]), DRIVES_ST_OK);
			diskio_ram_fail_writes(true);
			diskio_ram_fail_reads(true);
			const unsigned far = (at[0] + SECTORS / 2) % SECTORS;
			CHECK(nth_read(far, rounds[far], &same) != DRIVES_ST_OK);
			CHECK(nth_read(at[1] / 2 * 2 == at[0] / 2 * 2 ? far : at[1], 0, &same) != DRIVES_ST_OK);
			diskio_ram_fail_writes(false);
			diskio_ram_fail_reads(false);
			for (unsigned k = 0; k < 4; ++k) {
				CHECK_EQ(nth_read(at[k], rounds[at[k]], &same), DRIVES_ST_OK);
				CHECK(same);
			}
		}
		CHECK(drives_flush());
		drives_unmount(0);
		CHECK_EQ(drives_mount(0, name), DRIVES_OK);
		unsigned wrong = 0;
		for (unsigned at = 0; at < SECTORS; ++at) {
			wrong += nth_read(at, rounds[at], &same) != DRIVES_ST_OK || !same;
		}
		CHECK_EQ(wrong, 0);
		drives_unmount(0);
	}
}

// ---- DMK images (bd k3o.8), and hard disks with a header beside them (bd k3o.20.1)

enum { D_40_1 = 1, D_40_2, D_80_2, H_SMALL, H_BIG, H_ANY };
static const drives_geometry_t dmk_geometry[] = {
	[D_40_1 - 1] = DRIVES_DMK_GEOMETRY("40 tracks, 1 side", "40x1", 40, 1),
	[D_40_2 - 1] = DRIVES_DMK_GEOMETRY("40 tracks, 2 sides", "40x2", 40, 2),
	[D_80_2 - 1] = DRIVES_DMK_GEOMETRY("80 tracks, 2 sides", "80x2", 80, 2),
	[H_SMALL - 1] = DRIVES_HDV_GEOMETRY("small hard disk", "HS", 20, 2, 1),
	[H_BIG - 1] = DRIVES_HDV_GEOMETRY("big hard disk", "HB", 300, 6, 1),
	[H_ANY - 1] = DRIVES_HDV_ANY("hard disk", "HD", 1),
};
#define HARD (DRIVES_TAKES(H_SMALL) | DRIVES_TAKES(H_BIG) | DRIVES_TAKES(H_ANY))
static const drives_slot_t hdv_slots[] = {
	{"0", DRIVES_TAKES_DMK, .unit = 0},
	{"4", HARD, .unit = 0x10},
	{"5", HARD, .unit = 0x11},
};
static const drives_config_t hdvs = {
	.dir = "/TRS80",
	.ext = "DMK",
	.more = {{"HDV", 1}},
	.drives = 3,
	.formats = H_ANY,
	.dmk = true,
	.geometry = dmk_geometry,
	.slots = hdv_slots,
};
static const drives_config_t dmks = {
	.dir = "/TRS80",
	.ext = "DMK",
	.drives = 4,
	.formats = 3,
	.dmk = true,
	.geometry = dmk_geometry,
	.slots = trs_slots,
};

static bool put_file(const char *path, const uint8_t *header, size_t len, uint32_t size) {
	FIL f;
	UINT n = 0;
	bool ok = f_open(&f, path, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK && f_write(&f, header, (UINT)len, &n) == FR_OK;
	if (size > len) {
		static const uint8_t zero;
		ok = ok && f_lseek(&f, size - 1) == FR_OK && f_write(&f, &zero, 1, &n) == FR_OK;
	}
	return f_close(&f) == FR_OK && ok;
}

static bool text_is(drives_format_t f, const char *want) {
	char text[DRIVES_TEXT_MAX];
	drives_format_text(f, text);
	if (strcmp(text, want) != 0) {
		fprintf(stderr, "\"%s\", not \"%s\"\n", text, want);
		return false;
	}
	return true;
}

static void test_dmk_blank(void) {
	card();
	drives_init(&dmks);
	// 40 tracks of two sides and 80 of one are the same size: the header tells.
	static const uint8_t one_side[18] = {0, 80, 0x00, 0x19, 0x10};
	CHECK_EQ(drives_create("TWO", D_40_2, scratch, sizeof scratch, NULL, NULL), DRIVES_OK);
	CHECK(put_file("/TRS80/ONE.DMK", one_side, sizeof one_side, dmk_geometry[D_40_2 - 1].size));
	CHECK(text_is(drives_image_format("TWO"), "40 tracks, 2 sides, blank"));
	CHECK(text_is(drives_image_format("ONE"), "80 tracks, 1 side, blank"));
	CHECK_EQ(drives_mount(0, "TWO"), DRIVES_OK);
	CHECK_EQ(drives_mount(1, "one"), DRIVES_OK);
	CHECK_EQ(drives_format(0), DRIVES_DMK | DRIVES_DMK_TWO_SIDES | DRIVES_DMK_BLANK | 40);
	drives_dmk_t k;
	CHECK(drives_dmk(0, &k));
	CHECK(k.tracks == 40 && k.sides == 2 && k.track_len == 0x1900 && !k.once && !k.write_protected);
	CHECK(drives_dmk(1, &k) && k.tracks == 80 && k.sides == 1);
	CHECK(!drives_dmk(2, &k) && !drives_dmk(DRIVES, &k));

	// Pieces at their place: 16 + (track * sides + side) * 1900h + at.
	uint8_t piece[700], back[700];
	fill(piece, sizeof piece, 3);
	drives_activity();
	CHECK_EQ(drives_dmk_write(0, 39, 1, 0x1900 - 700, piece, 700), DRIVES_ST_OK);
	CHECK_EQ(drives_dmk_write(0, 1, 0, 100, piece, 5), DRIVES_ST_OK);
	CHECK_EQ(drives_dmk_piece(0, 1, 0, 100), 512 - (16 + 2 * 0x1900 + 100) % 512);
	CHECK_EQ(drives_activity(), 1);
	CHECK(drives_flush());
	FIL f;
	UINT n;
	CHECK_EQ(f_open(&f, "/TRS80/TWO.DMK", FA_READ), FR_OK);
	CHECK_EQ(f_size(&f), 16 + 80 * 0x1900);
	CHECK_EQ(f_lseek(&f, 16 + 80 * 0x1900 - 700), FR_OK);
	CHECK(f_read(&f, back, 700, &n) == FR_OK && n == 700 && memcmp(back, piece, 700) == 0);
	CHECK_EQ(f_lseek(&f, 16 + 2 * 0x1900 + 99), FR_OK);
	CHECK(f_read(&f, back, 7, &n) == FR_OK && back[0] == 0 && memcmp(back + 1, piece, 5) == 0 && back[6] == 0);
	f_close(&f);
	CHECK_EQ(drives_dmk_read(0, 1, 0, 101, back, 2), DRIVES_ST_OK);
	CHECK(back[0] == piece[1] && back[1] == piece[2]);

	// What is not there.
	CHECK_EQ(drives_dmk_read(0, 40, 0, 0, back, 1), DRIVES_ST_TRACK);
	CHECK_EQ(drives_dmk_read(1, 0, 1, 0, back, 1), DRIVES_ST_TRACK);
	CHECK_EQ(drives_dmk_write(0, 0, 0, 0x1900 - 699, piece, 700), DRIVES_ST_SECTOR);
	CHECK_EQ(drives_dmk_read(2, 0, 0, 0, back, 1), DRIVES_ST_NO_DISK);
	CHECK_EQ(drives_read_sector(0, 0, 0, 1, back, sizeof back, NULL), DRIVES_ST_SECTOR); // not flat
	// No RAM disk of this kind.
	drives_set_ramdisk(scratch, D_40_1);
	CHECK_EQ(drives_ramdisk_format(), DRIVES_NONE);
}

static void test_dmk_headers(void) {
	card();
	drives_init(&dmks);
	CHECK(drives_make_dir());
	static const struct {
		uint8_t header[16];
		uint32_t size;
		bool good;
	} files[] = {
		{{0, 40, 0x00, 0x19, 0x10}, 16 + 40 * 0x1900, true},
		{{0, 40, 0x00, 0x19, 0x10}, 16 + 41 * 0x1900, true},      // longer than it says
		{{0, 40, 0x00, 0x19, 0x10}, 16 + 40 * 0x1900 - 1, false}, // cut short
		{{0, 0, 0x00, 0x19, 0x10}, 16 + 40 * 0x1900, false},      // no tracks
		{{0, 0, 0x00, 0x19, 0x10}, 16, false},                    // as others make a blank
		{{0, 40, 0, 0, 0x10}, 16 + 40 * 0x1900, false},
		{{0, 10, 0x00, 0x40, 0x10}, 16 + 10 * 0x4000, true}, // the longest track
		{{0, 10, 0x01, 0x40, 0x10}, 16 + 10 * 0x4001, false},
		{{0, 200, 0x00, 0x19, 0x10}, 16 + 200 * 0x1900, false},
		{{0x12, 40, 0x00, 0x19, 0x10}, 16 + 40 * 0x1900, false}, // a JV1's or JV3's first byte
		{{0, 40, 0x00, 0x19, 0x10, [12] = 0x78, 0x56, 0x34, 0x12}, 16 + 40 * 0x1900, false}, // a PC's drive
	};
	for (unsigned i = 0; i < sizeof files / sizeof files[0]; ++i) {
		CHECK(put_file("/TRS80/X.DMK", files[i].header, 16, files[i].size));
		CHECK_EQ(drives_image_format("X") != DRIVES_NONE, files[i].good);
		CHECK_EQ(drives_mount(0, "X"), files[i].good ? DRIVES_OK : DRIVES_BAD_IMAGE);
		drives_unmount(0);
	}
	CHECK(text_is(drives_image_format("X"), "not a whole disk image"));
}

// Write protection: the image's own, and the file's.
static void test_dmk_protect(void) {
	card();
	drives_init(&dmks);
	CHECK(drives_can_protect());
	CHECK_EQ(drives_create("A", D_40_1, scratch, sizeof scratch, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_mount(1, "A"), DRIVES_OK);
	drives_dmk_t k;
	const uint8_t mounts = drives_mounts(1);
	CHECK_EQ(drives_protect("a", true), DRIVES_OK);
	CHECK(drives_dmk(1, &k) && k.write_protected);
	CHECK(drives_mounts(1) != mounts); // as taken out
	CHECK(text_is(drives_image_format("A"), "40 tracks, 1 side, blank, protected"));
	CHECK_EQ(drives_protect("A", false), DRIVES_OK);
	CHECK(drives_dmk(1, &k) && !k.write_protected);
	CHECK_EQ(drives_protect("B", true), DRIVES_NOT_FOUND);
	drives_unmount(1);
	CHECK_EQ(drives_protect("A", true), DRIVES_OK);
	CHECK(drives_name(1) == NULL);
	drives_init(&trs);
	CHECK(!drives_can_protect());
	CHECK_EQ(drives_protect("A", true), DRIVES_NOT_FOUND);
}

// An image of tools/trs80disk.py's: its first sector's ID where the table says.
static void test_dmk_converted(void) {
	card();
	drives_init(&dmks);
	CHECK(drives_make_dir());
	FILE *in = fopen(TRS80_DISKS "/mixed.dmk", "rb");
	CHECK(in != NULL);
	FIL f;
	CHECK_EQ(f_open(&f, "/TRS80/MIXED.DMK", FA_WRITE | FA_CREATE_ALWAYS), FR_OK);
	for (size_t got; in && (got = fread(scratch, 1, sizeof scratch, in)) > 0;) {
		UINT n;
		CHECK_EQ(f_write(&f, scratch, (UINT)got, &n), FR_OK);
	}
	if (in) {
		fclose(in);
	}
	f_close(&f);
	CHECK(text_is(drives_image_format("MIXED"), "40 tracks, 1 side, DD"));
	CHECK_EQ(drives_mount(0, "MIXED"), DRIVES_OK);
	uint8_t table[DRIVES_DMK_TABLE], id[14];
	CHECK_EQ(drives_dmk_read(0, 39, 0, 0, table, sizeof table), DRIVES_ST_OK);
	unsigned at = table[4] | table[5] << 8; // the third one
	CHECK(at & 0x8000);
	CHECK_EQ(drives_dmk_read(0, 39, 0, at & 0x3fff, id, 7), DRIVES_ST_OK);
	CHECK(id[0] == 0xfe && id[1] == 39 && id[2] == 0 && id[3] == 2 && id[4] == 1);
	CHECK_EQ(drives_dmk_read(0, 2, 0, 0, table, sizeof table), DRIVES_ST_OK); // single density: all twice
	at = table[0] | table[1] << 8;
	CHECK(!(at & 0x8000));
	CHECK_EQ(drives_dmk_read(0, 2, 0, at, id, 14), DRIVES_ST_OK);
	CHECK(id[0] == 0xfe && id[1] == 0xfe && id[2] == 2 && id[3] == 2);
}

static void test_hdv_made(void) {
	card();
	drives_init(&hdvs);
	CHECK_EQ(drives_create("FLOP", D_40_1, scratch, sizeof scratch, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_create("SMALL", H_SMALL, scratch, sizeof scratch, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_create("BIG", H_BIG, scratch, sizeof scratch, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_create("SMALL", D_40_1, scratch, sizeof scratch, NULL, NULL), DRIVES_EXISTS); // one name space
	CHECK_EQ(drives_create("ANY", H_ANY, scratch, sizeof scratch, NULL, NULL), DRIVES_NOT_FOUND);
	FILINFO info;
	CHECK_EQ(f_stat("/TRS80/SMALL.HDV", &info), FR_OK);
	CHECK_EQ(info.fsize, 256 + 20 * 2 * 32 * 256);
	CHECK_EQ(f_stat("/TRS80/BIG.HDV", &info), FR_OK);
	CHECK_EQ(info.fsize, 256 + 300 * 6 * 32 * 256);
	CHECK_EQ(drives_image_format("SMALL"), H_SMALL);
	CHECK_EQ(drives_image_format("BIG"), H_BIG);
	CHECK(text_is(H_BIG, "big hard disk"));
	// Each in its kind of drive.
	CHECK_EQ(drives_mount(0, "SMALL"), DRIVES_WRONG_KIND);
	CHECK_EQ(drives_mount(1, "FLOP"), DRIVES_WRONG_KIND);
	CHECK_EQ(drives_mount(0, "FLOP"), DRIVES_OK);
	CHECK_EQ(drives_mount(1, "BIG"), DRIVES_OK);
	CHECK_EQ(drives_mount(2, "SMALL"), DRIVES_OK);
	drives_hdv_t k;
	drives_dmk_t dmk;
	CHECK(!drives_hdv(0, &k) && drives_dmk(0, &dmk) && !drives_dmk(1, &dmk));
	CHECK(drives_hdv(1, &k) && k.cylinders == 300 && k.heads == 6 && k.sectors == 32);
	CHECK(drives_hdv(2, &k) && k.cylinders == 20 && k.heads == 2 && k.sectors == 32);
	CHECK_EQ(drives_sectors(1), 300 * 6 * 32);
	CHECK_EQ(drives_sectors(0), 0);
	// The first and the last sector, where the file has them.
	uint8_t buf[256], back[256];
	const uint32_t last = 300 * 6 * 32 - 1;
	fill(buf, sizeof buf, 1);
	CHECK_EQ(drives_write_lba(1, 0, 1, buf), DRIVES_ST_OK);
	fill(buf, sizeof buf, 2);
	CHECK_EQ(drives_write_lba(1, last, 1, buf), DRIVES_ST_OK);
	CHECK_EQ(drives_write_lba(1, last + 1, 1, buf), DRIVES_ST_SECTOR);
	CHECK_EQ(drives_hdv_header(1, back), DRIVES_ST_OK);
	CHECK(back[0] == 0x56 && back[1] == 0xcb && back[2] == 0x10 && back[27] == 1 && back[28] == 300 - 256 && back[29] == 192);
	CHECK_EQ(drives_hdv_header(0, back), DRIVES_ST_NO_DISK);
	CHECK(drives_flush());
	FIL f;
	UINT n;
	CHECK_EQ(f_open(&f, "/TRS80/BIG.HDV", FA_READ), FR_OK);
	CHECK_EQ(f_lseek(&f, 256 + last * 256), FR_OK);
	CHECK_EQ(f_read(&f, back, sizeof back, &n), FR_OK);
	CHECK(n == sizeof back && memcmp(back, buf, sizeof back) == 0);
	f_close(&f);
	fill(buf, sizeof buf, 1);
	CHECK_EQ(drives_read_lba(1, 0, 1, back), DRIVES_ST_OK);
	CHECK(memcmp(back, buf, sizeof back) == 0);
	// The assignments, by their labels.
	drives_save_config();
	CHECK(drives_load_config());
	CHECK(drives_name(1) && strcmp(drives_name(1), "BIG") == 0 && strcmp(drives_name(0), "FLOP") == 0);
	// Write protection: the header's, its checksum kept right.
	CHECK_EQ(drives_protect("BIG", true), DRIVES_OK);
	CHECK_EQ(drives_format(1), H_BIG | DRIVES_PROTECTED);
	CHECK(text_is(drives_format(1), "big hard disk, protected"));
	CHECK(drives_read_only(1) && drives_kind(1) == 1);
	CHECK_EQ(drives_write_lba(1, 0, 1, buf), DRIVES_ST_WRITE);
	CHECK_EQ(drives_read_lba(1, 0, 1, back), DRIVES_ST_OK);
	CHECK_EQ(drives_hdv_header(1, back), DRIVES_ST_OK);
	uint8_t sum = 0;
	for (unsigned i = 0; i < 32; ++i) {
		sum = (uint8_t)(sum + (i == 3 ? 0 : back[i]));
	}
	CHECK_EQ(back[3], sum ^ 0x4c);
	CHECK_EQ(drives_protect("BIG", false), DRIVES_OK);
	CHECK_EQ(drives_write_lba(1, 0, 1, buf), DRIVES_ST_OK);
	drives_unmount_all();
}

// Other emulators' files: as they make them, and those that are none.
static void test_hdv_others(void) {
	card();
	drives_init(&hdvs);
	CHECK(drives_make_dir());
	uint8_t h[256] = {0x56, 0xcb, 0x10, 0, 1, 4};
	h[28] = 202; // xtrs's mkdisk -h: only the header, no heads
	h[29] = 0;   // 256 sectors a cylinder
	CHECK(put_file("/TRS80/XTRS.HDV", h, sizeof h, 0));
	CHECK_EQ(drives_image_format("XTRS"), H_ANY);
	CHECK_EQ(drives_mount(1, "XTRS"), DRIVES_OK);
	drives_hdv_t k;
	CHECK(drives_hdv(1, &k) && k.cylinders == 202 && k.heads == 8 && k.sectors == 32);
	CHECK_EQ(drives_sectors(1), 202 * 256); // grown to what it says
	uint8_t buf[256];
	fill(buf, sizeof buf, 7);
	CHECK_EQ(drives_write_lba(1, 202 * 256 - 1, 1, buf), DRIVES_ST_OK);
	drives_unmount(1);
	FILINFO info;
	CHECK_EQ(f_stat("/TRS80/XTRS.HDV", &info), FR_OK);
	CHECK_EQ(info.fsize, 256 + 202 * 65536);
	// FreHD's own: 840 cylinders, 6 heads, in the header. No room for it on
	// this card: it stays as long as it was, and is there as far as it goes.
	h[26] = 6;
	h[27] = 3;
	h[28] = 72;
	h[29] = 192;
	static uint8_t some[4 * 256];
	memcpy(some, h, sizeof h);
	CHECK(put_file("/TRS80/FREHD.HDV", some, sizeof some, 0));
	CHECK_EQ(drives_create("FILLER", H_BIG, scratch, sizeof scratch, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_mount(2, "FREHD"), DRIVES_OK);
	CHECK(drives_hdv(2, &k) && k.cylinders == 840 && k.heads == 6 && k.sectors == 32);
	CHECK_EQ(drives_sectors(2), 3);
	CHECK_EQ(drives_write_lba(2, 2, 1, buf), DRIVES_ST_OK);
	CHECK_EQ(drives_write_lba(2, 3, 1, buf), DRIVES_ST_SECTOR);
	drives_unmount(2);
	CHECK_EQ(f_stat("/TRS80/FREHD.HDV", &info), FR_OK);
	CHECK_EQ(info.fsize, sizeof some);
	// None: another mark, another version, sectors that are no tracks.
	static const struct {
		uint8_t at, value;
	} bad[] = {{0, 0}, {1, 0}, {2, 0x20}, {26, 9}, {26, 5}};
	for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
		const uint8_t was = h[bad[i].at];
		h[bad[i].at] = bad[i].value;
		CHECK(put_file("/TRS80/BAD.HDV", h, sizeof h, 0));
		CHECK_EQ(drives_image_format("BAD"), DRIVES_NONE);
		CHECK_EQ(drives_mount(2, "BAD"), DRIVES_BAD_IMAGE);
		h[bad[i].at] = was;
	}
	h[26] = 0;
	h[29] = 33;
	CHECK(put_file("/TRS80/BAD.HDV", h, sizeof h, 0));
	CHECK_EQ(drives_mount(2, "BAD"), DRIVES_BAD_IMAGE);
	CHECK(put_file("/TRS80/SHORT.HDV", h, 100, 0));
	CHECK_EQ(drives_mount(2, "SHORT"), DRIVES_BAD_IMAGE);
	drives_unmount_all();
}

int main(void) {
	RUN(test_no_description);
	RUN(test_trs80);
	RUN(test_trs80_config);
	RUN(test_pc);
	RUN(test_any_size);
	RUN(test_kinds);
	RUN(test_seeks);
	RUN(test_card_error);
	RUN(test_dmk_blank);
	RUN(test_dmk_headers);
	RUN(test_dmk_protect);
	RUN(test_dmk_converted);
	RUN(test_hdv_made);
	RUN(test_hdv_others);
	drives_unmount_all();
	diskio_ram_free();
	return tests_done();
}
