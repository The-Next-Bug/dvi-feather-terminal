// The TRS-80's disk controller (src/trs80/wd1793.c, bd k3o.9) by itself:
// its registers, with a clock of the test's own, on DMK images on a RAM
// card: blank ones, and mixed.dmk, which trs80_disks.py makes with the
// converter.

#include <stdio.h>
#include <string.h>

#include "diskio_ram.h"
#include "drives.h"
#include "ff.h"
#include "test.h"
#include "wd1793.h"

enum { D_40_1 = 1, D_40_2 };
static const drives_geometry_t geometry[] = {
	DRIVES_DMK_GEOMETRY("40 tracks, 1 side", "40x1", 40, 1),
	DRIVES_DMK_GEOMETRY("40 tracks, 2 sides", "40x2", 40, 2),
};
static const drives_slot_t slots[] = {{"0", DRIVES_TAKES_ANY, .unit = 0}, {"1", DRIVES_TAKES_ANY, .unit = 1},
	{"2", DRIVES_TAKES_ANY, .unit = 2}, {"3", DRIVES_TAKES_ANY, .unit = 3}};
static const drives_config_t dmks = {.dir = "/TRS80", .ext = "DMK", .drives = 4, .formats = 2, .dmk = true,
	.geometry = geometry, .slots = slots};

#define BUSY 0x01
#define DRQ 0x02
#define INDEX 0x02
#define TRACK0 0x04
#define LOST 0x04
#define CRC_ERROR 0x08
#define NOT_FOUND 0x10
#define HEAD 0x20
#define DELETED 0x20
#define FAULT 0x20
#define PROTECTED 0x40
#define NOT_READY 0x80

// The drive select port's
#define DD 0x80
#define WAIT 0x40
#define SIDE1 0x10

// ---- the machine: a clock, and a call to come

static uint64_t now, due_at;
static bool due, intrq, motor;

static uint64_t now_ns(void) {
	return now;
}

static void after(uint32_t ns) {
	due = true;
	due_at = now + ns;
}

static void cancel(void) {
	due = false;
}

static void set_intrq(bool up) {
	intrq = up;
}

static void set_motor(bool on) {
	motor = on;
}

static const uint8_t *boot_track_data;
static unsigned boot_len;

static const uint8_t *boot_track(unsigned *len) {
	*len = boot_len;
	return boot_track_data;
}

static const wd1793_board_t board = {now_ns, after, cancel, set_intrq, set_motor, boot_track};

static void step(void) {
	CHECK(due);
	now = due_at > now ? due_at : now;
	due = false;
	wd1793_due();
}

static void pass_ms(unsigned ms) {
	for (const uint64_t end = now + ms * 1000000ull; now < end; now += 1000000) {
		while (due && due_at <= now) {
			step();
		}
	}
}

static void ticks(unsigned n) {
	while (n-- > 0) {
		now += 1000000000u / WD1793_TICK_HZ;
		wd1793_tick();
	}
}

#define STATUS 0
#define TRACK 1
#define SECTOR 2
#define DATA 3

static void command(uint8_t c) {
	wd1793_write(STATUS, c);
}

// To the command's end; its status.
static uint8_t done(void) {
	for (unsigned i = 0; i < 100 && !intrq; ++i) {
		step();
	}
	CHECK(intrq);
	const uint8_t status = wd1793_read(STATUS);
	CHECK(!intrq);
	CHECK(!(status & BUSY));
	return status;
}

static uint8_t data[8192];
static unsigned got;

// Take the bytes it has until it is done.
static uint8_t take(void) {
	got = 0;
	for (;;) {
		while (!intrq && !(wd1793_read(STATUS) & DRQ)) {
			step();
		}
		if (intrq) {
			return done();
		}
		data[got++ % sizeof data] = wd1793_read(DATA);
	}
}

// Give it bytes until it is done or they are.
static uint8_t give(const uint8_t *bytes, unsigned n) {
	for (unsigned i = 0; i < n; ++i) {
		while (!intrq && !(wd1793_read(STATUS) & DRQ)) {
			step();
		}
		if (intrq) {
			break;
		}
		wd1793_write(DATA, bytes[i]);
	}
	return done();
}

static uint8_t seek(unsigned track) {
	wd1793_write(DATA, (uint8_t)track);
	command(0x1c); // with verify
	return done();
}

static uint8_t read_sector(unsigned track, unsigned sector) {
	const uint8_t status = seek(track);
	CHECK_EQ(status & (NOT_FOUND | CRC_ERROR), 0);
	wd1793_write(SECTOR, (uint8_t)sector);
	command(0x80);
	return take();
}

// trs80_disks.py's data_byte.
static void expected(uint8_t *to, unsigned track, unsigned sector, unsigned size) {
	for (unsigned i = 0; i < size; ++i) {
		to[i] = (uint8_t)(track * 7 + sector * 31 + i * 5);
	}
}

static bool has(unsigned track, unsigned sector, unsigned size) {
	uint8_t want[1024];
	expected(want, track, sector, size);
	return got == size && memcmp(data, want, size) == 0;
}

// ---- the disks

#define VOLUME_SECTORS (64u * 1024 * 1024 / 512)

static FATFS fs;
static uint8_t scratch[4096];

static bool load_file(const char *from, const char *to) {
	FILE *in = fopen(from, "rb");
	FIL f;
	if (!in || f_open(&f, to, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) {
		return false;
	}
	bool ok = true;
	for (size_t n; (n = fread(scratch, 1, sizeof scratch, in)) > 0;) {
		UINT put;
		ok = f_write(&f, scratch, (UINT)n, &put) == FR_OK && put == n && ok;
	}
	fclose(in);
	return f_close(&f) == FR_OK && ok;
}

// Whether MIXED is still what it was.
static bool mixed_same(void) {
	FILE *in = fopen(TRS80_DISKS "/mixed.dmk", "rb");
	FIL f;
	drives_flush();
	if (!in || f_open(&f, "/TRS80/MIXED.DMK", FA_READ) != FR_OK) {
		return false;
	}
	bool same = true;
	uint32_t at = 0;
	for (size_t n; same && (n = fread(scratch, 1, 2048, in)) > 0; at += 2048) {
		UINT there;
		same = f_read(&f, scratch + 2048, 2048, &there) == FR_OK && there == n;
		for (unsigned i = 0; same && i < n; ++i) {
			same = scratch[i] == scratch[2048 + i];
			if (!same) {
				fprintf(stderr, "differs at %lu: track %lu, %lu\n", (unsigned long)(at + i),
					(unsigned long)((at + i - 16) / 6400), (unsigned long)((at + i - 16) % 6400));
			}
		}
	}
	fclose(in);
	f_close(&f);
	return same;
}

// A card with MIXED in drive 0, blank disks BLANK in 1 and TWO, two sides,
// in 2; the machine reset and drive 0 selected, double density.
static void boot(void) {
	drives_unmount_all();
	f_unmount("");
	diskio_ram_fail_reads(false);
	diskio_ram_init(VOLUME_SECTORS);
	const MKFS_PARM opt = {.fmt = FM_FAT32, .au_size = 512};
	CHECK_EQ(f_mkfs("", &opt, scratch, sizeof scratch), FR_OK);
	CHECK_EQ(f_mount(&fs, "", 1), FR_OK);
	drives_init(&dmks);
	CHECK(drives_make_dir());
	CHECK(load_file(TRS80_DISKS "/mixed.dmk", "/TRS80/MIXED.DMK"));
	CHECK_EQ(drives_create("BLANK", D_40_1, scratch, sizeof scratch, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_create("TWO", D_40_2, scratch, sizeof scratch, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_mount(0, "MIXED"), DRIVES_OK);
	CHECK_EQ(drives_mount(1, "BLANK"), DRIVES_OK);
	CHECK_EQ(drives_mount(2, "TWO"), DRIVES_OK);
	due = intrq = false;
	now = 1234567890123u;
	wd1793_reset(&board);
	wd1793_select(DD | 1);
	command(0x08);
	CHECK_EQ(done() & ~INDEX, TRACK0 | HEAD);
}

// ---- the tests

// No disk in drive 0 at the reset: no controller.
static void test_not_there(void) {
	boot();
	CHECK(wd1793_present());
	drives_unmount(0);
	wd1793_reset(&board);
	CHECK(!wd1793_present());
	CHECK_EQ(wd1793_read(STATUS), 0xff);
	CHECK_EQ(drives_mount(0, "MIXED"), DRIVES_OK);
	CHECK_EQ(wd1793_read(STATUS), 0xff); // not before the next
	wd1793_reset(&board);
	CHECK(wd1793_read(STATUS) & NOT_READY); // no drive selected yet
	CHECK(wd1793_present());
}

static void test_seek(void) {
	boot();
	wd1793_write(DATA, 20);
	command(0x1c);
	CHECK(wd1793_read(STATUS) & BUSY);
	CHECK(!intrq);
	CHECK_EQ(done() & ~INDEX, HEAD);
	CHECK_EQ(wd1793_read(TRACK), 20);
	// Verified by a header of this density: track 2 has single ones.
	CHECK_EQ(seek(2) & ~INDEX, HEAD | NOT_FOUND);
	wd1793_select(1);
	CHECK_EQ(seek(2) & ~INDEX, HEAD);
	wd1793_select(DD | 1);
	// The register wrong: the headers are another track's.
	wd1793_write(TRACK, 9);
	CHECK_EQ(seek(12) & ~INDEX, HEAD | NOT_FOUND); // 2 + 3 tracks
	command(0x0c);
	CHECK_EQ(done() & ~INDEX, HEAD | TRACK0);
	CHECK_EQ(wd1793_read(TRACK), 0);
	// Steps: in with the register, on the same way, back out; not past 0.
	command(0x58);
	done();
	command(0x38);
	done();
	CHECK_EQ(wd1793_read(TRACK), 2);
	command(0x48); // without
	done();
	CHECK_EQ(wd1793_read(TRACK), 2);
	command(0x68);
	done();
	command(0x78);
	done();
	CHECK_EQ(wd1793_read(TRACK), 1);
	command(0x68);
	CHECK(done() & TRACK0);
	command(0x68);
	CHECK(done() & TRACK0);
}

// The index hole passes five times a second, for 2 ms; without a disk it is
// always seen.
static void test_index(void) {
	boot();
	command(0xd0);
	CHECK(!intrq);
	unsigned seen = 0, holes = 0;
	bool last = wd1793_read(STATUS) & INDEX;
	for (unsigned i = 0; i < 10000; ++i) {
		now += 100000;
		const bool in = wd1793_read(STATUS) & INDEX;
		seen += in;
		holes += in && !last;
		last = in;
	}
	CHECK_EQ(holes, 5);
	CHECK_EQ(seen, 100);
	wd1793_select(DD | 8);
	for (unsigned i = 0; i < 300; ++i) {
		now += 1000000;
		CHECK_EQ(wd1793_read(STATUS), INDEX | TRACK0 | HEAD);
	}
	// Its interrupt, at once or with the hole.
	wd1793_select(DD | 1);
	command(0xd8);
	CHECK(intrq);
	wd1793_read(STATUS);
	CHECK(!intrq);
	command(0xd4);
	CHECK(!intrq);
	pass_ms(201);
	CHECK(intrq);
}

static void test_read(void) {
	boot();
	CHECK_EQ(read_sector(0, 0), 0);
	CHECK(has(0, 0, 256));
	CHECK_EQ(read_sector(39, 17), 0);
	CHECK(has(39, 17, 256));
	CHECK_EQ(read_sector(20, 3), DELETED);
	CHECK(has(20, 3, 256));
	for (unsigned code = 0; code < 4; ++code) {
		CHECK_EQ(read_sector(1, 10 + code), 0);
		CHECK(has(1, 10 + code, 128u << code));
	}
	CHECK_EQ(read_sector(3, 5), CRC_ERROR); // after all of its data
	CHECK(has(3, 5, 256));
	CHECK_EQ(read_sector(3, 6), 0);
	CHECK_EQ(read_sector(3, 18), NOT_FOUND);
	CHECK_EQ(got, 0);
	wd1793_select(1); // double density sectors: not to be seen
	wd1793_write(SECTOR, 6);
	command(0x80);
	CHECK_EQ(take(), NOT_FOUND);
	CHECK_EQ(read_sector(2, 9), 0); // single
	CHECK(has(2, 9, 256));
	// With the side compared: these are side 0's.
	wd1793_write(SECTOR, 4);
	command(0x82);
	CHECK_EQ(take(), 0);
	command(0x8a);
	CHECK_EQ(take(), NOT_FOUND);
	CHECK(mixed_same());
}

// The command's course as a program with interrupts sees it.
static void test_read_steps(void) {
	boot();
	seek(5);
	wd1793_write(SECTOR, 1);
	wd1793_select(DD | WAIT | 1);
	CHECK(!wd1793_waits());
	command(0x80);
	CHECK_EQ(wd1793_read(STATUS), BUSY);
	CHECK(wd1793_waits());
	step();
	CHECK(!wd1793_waits());
	for (unsigned i = 0; i < 256; ++i) {
		CHECK_EQ(wd1793_read(STATUS), BUSY | DRQ);
		wd1793_read(DATA);
	}
	CHECK_EQ(wd1793_read(STATUS), BUSY); // the CRC goes by
	CHECK(!intrq && wd1793_waits());
	step();
	CHECK(intrq && !wd1793_waits());
	CHECK_EQ(wd1793_read(STATUS), 0);
	// Nobody reads on: lost after half a second.
	command(0x80);
	step();
	wd1793_read(DATA);
	pass_ms(490);
	CHECK(!intrq);
	pass_ms(20);
	CHECK(intrq);
	CHECK_EQ(wd1793_read(STATUS), LOST);
	// Broken off.
	command(0x80);
	step();
	command(0xd0);
	CHECK(!due && !intrq);
	CHECK_EQ(wd1793_read(STATUS) & ~INDEX, HEAD);
}

// Several: to the first that is not there.
static void test_multiple(void) {
	boot();
	seek(7);
	wd1793_write(SECTOR, 15);
	command(0x90);
	CHECK_EQ(take(), NOT_FOUND);
	CHECK_EQ(got, 3 * 256);
	uint8_t want[256];
	expected(want, 7, 17, 256);
	CHECK(memcmp(data + 512, want, 256) == 0);
	CHECK_EQ(wd1793_read(SECTOR), 18);
	for (unsigned i = 0; i < 512; ++i) {
		data[i] = (uint8_t)(i >> 8 ? 0x11 : 0x22);
	}
	uint8_t bytes[512];
	memcpy(bytes, data, sizeof bytes);
	wd1793_write(SECTOR, 16);
	command(0xb0);
	CHECK_EQ(give(bytes, 512), NOT_FOUND);
	CHECK_EQ(read_sector(7, 16), 0);
	CHECK(got == 256 && data[0] == 0x22 && data[255] == 0x22);
	CHECK_EQ(read_sector(7, 17), 0);
	CHECK(data[0] == 0x11 && data[255] == 0x11);
	CHECK_EQ(read_sector(7, 15), 0);
	CHECK(has(7, 15, 256));
}

static uint8_t write_sector(unsigned track, unsigned sector, uint8_t cmd, const uint8_t *bytes, unsigned n) {
	seek(track);
	wd1793_write(SECTOR, (uint8_t)sector);
	command(cmd);
	return give(bytes, n);
}

static void test_write(void) {
	boot();
	uint8_t bytes[1024];
	memset(bytes, 0xc3, sizeof bytes);
	CHECK_EQ(write_sector(9, 4, 0xa0, bytes, 256), 0);
	CHECK_EQ(read_sector(9, 4), 0);
	CHECK(got == 256 && memcmp(data, bytes, 256) == 0);
	CHECK_EQ(read_sector(9, 3), 0);
	CHECK(has(9, 3, 256));
	CHECK_EQ(read_sector(9, 5), 0);
	CHECK(has(9, 5, 256));
	// The directory's mark, and off again.
	CHECK_EQ(write_sector(9, 4, 0xa1, bytes, 256), 0);
	CHECK_EQ(read_sector(9, 4), DELETED);
	// The sector as it was, written as the converter does: the gaps, marks
	// and CRCs are the same bytes, in both densities and all sizes.
	expected(bytes, 9, 4, 256);
	CHECK_EQ(write_sector(9, 4, 0xa0, bytes, 256), 0);
	expected(bytes, 20, 17, 256);
	CHECK_EQ(write_sector(20, 17, 0xa3, bytes, 256), 0);
	expected(bytes, 1, 13, 1024);
	CHECK_EQ(write_sector(1, 13, 0xa0, bytes, 1024), 0);
	wd1793_select(1);
	for (unsigned n = 0; n < 10; ++n) {
		expected(bytes, 2, n, 256);
		CHECK_EQ(write_sector(2, n, 0xa0, bytes, 256), 0);
	}
	CHECK(mixed_same());
	// One with a wrong CRC is good once written.
	wd1793_select(DD | 1);
	expected(bytes, 3, 5, 256);
	CHECK_EQ(write_sector(3, 5, 0xa0, bytes, 256), 0);
	CHECK_EQ(read_sector(3, 5), 0);
	// Not found, write protected.
	CHECK_EQ(write_sector(3, 40, 0xa0, bytes, 256), NOT_FOUND);
	CHECK_EQ(drives_protect("MIXED", true), DRIVES_OK);
	ticks(30);
	CHECK_EQ(write_sector(3, 5, 0xa0, bytes, 256), PROTECTED);
	command(0xd0);
	CHECK(wd1793_read(STATUS) & PROTECTED);
	// Cut off in the middle: the rest is as it was, so its CRC is wrong.
	CHECK_EQ(drives_protect("MIXED", false), DRIVES_OK);
	ticks(30);
	memset(bytes, 0x99, sizeof bytes);
	seek(30);
	wd1793_write(SECTOR, 8);
	command(0xa0);
	for (unsigned i = 0; i < 100; ++i) {
		wd1793_write(DATA, bytes[i]);
	}
	command(0xd0);
	CHECK_EQ(read_sector(30, 8), CRC_ERROR);
	CHECK(data[99] == 0x99 && data[100] == (uint8_t)(30 * 7 + 8 * 31 + 100 * 5));
}

// What a system sends to format a track: sectors numbered by 7, the
// directory's mark on request; as IBM has it, and as LDOS does.
static uint8_t track_bytes[7000];
static unsigned track_len;

static void fmt(uint8_t b, unsigned n) {
	while (n-- > 0 && track_len < sizeof track_bytes) {
		track_bytes[track_len++] = b;
	}
}

static void format_bytes(bool dd, unsigned track, unsigned side, unsigned sectors, uint8_t mark) {
	track_len = 0;
	const uint8_t gap = dd ? 0x4e : 0xff;
	fmt(gap, 32);
	for (unsigned i = 0; i < sectors; ++i) {
		fmt(0, dd ? 12 : 6);
		fmt(0xf5, dd ? 3 : 0);
		fmt(0xfe, 1);
		fmt((uint8_t)track, 1);
		fmt((uint8_t)side, 1);
		fmt((uint8_t)(i * 7 % sectors), 1);
		fmt(1, 1);
		fmt(0xf7, 1);
		fmt(gap, dd ? 22 : 11);
		fmt(0, dd ? 12 : 6);
		fmt(0xf5, dd ? 3 : 0);
		fmt(mark, 1);
		fmt(dd ? 0x6d : 0xe5, 256);
		fmt(0xf7, 1);
		fmt(gap, dd ? 24 : 12);
	}
	fmt(gap, sizeof track_bytes);
}

static uint8_t format_track(unsigned track, unsigned side, bool dd, unsigned sectors, uint8_t mark) {
	wd1793_write(DATA, (uint8_t)track);
	command(0x18);
	done();
	format_bytes(dd, track, side, sectors, mark);
	command(0xf4);
	return give(track_bytes, track_len);
}

static bool filled(uint8_t with) {
	for (unsigned i = 0; i < got; ++i) {
		if (data[i] != with) {
			return false;
		}
	}
	return got == 256;
}

static void test_format(void) {
	boot();
	wd1793_select(DD | 2);
	command(0x0c);
	CHECK(done() & NOT_FOUND); // blank: nothing to verify by
	CHECK_EQ(format_track(0, 0, true, 18, 0xfb), 0);
	CHECK_EQ(format_track(39, 0, true, 18, 0xf8), 0);
	for (unsigned n = 0; n < 18; ++n) {
		CHECK_EQ(read_sector(0, n), 0);
		CHECK(filled(0x6d));
		CHECK_EQ(read_sector(39, n), DELETED);
		CHECK(filled(0x6d));
	}
	uint8_t bytes[256];
	memset(bytes, 0x42, sizeof bytes);
	CHECK_EQ(write_sector(39, 17, 0xa0, bytes, 256), 0);
	CHECK_EQ(read_sector(39, 17), 0);
	CHECK(filled(0x42));
	// Again, in single density: nothing of the old is left.
	wd1793_select(2);
	CHECK_EQ(format_track(39, 0, false, 10, 0xfb), 0);
	CHECK_EQ(read_sector(39, 9), 0);
	CHECK(filled(0xe5));
	wd1793_select(DD | 2);
	wd1793_write(SECTOR, 3);
	command(0x80);
	CHECK_EQ(take(), NOT_FOUND);
	// A track, and a side, that the image has not.
	CHECK_EQ(format_track(40, 0, true, 18, 0xfb), FAULT);
	wd1793_select(DD | SIDE1 | 2);
	CHECK_EQ(format_track(5, 1, true, 18, 0xfb), FAULT);
	// Two sides.
	wd1793_select(DD | 4);
	CHECK_EQ(format_track(5, 0, true, 18, 0xfb), 0);
	wd1793_select(DD | SIDE1 | 4);
	CHECK_EQ(format_track(5, 1, true, 18, 0xfb), 0);
	wd1793_write(SECTOR, 2);
	command(0x8a); // side 1
	CHECK_EQ(take(), 0);
	command(0x82);
	CHECK_EQ(take(), NOT_FOUND);
	CHECK_EQ(drives_protect("TWO", true), DRIVES_OK);
	ticks(30);
	CHECK_EQ(format_track(5, 1, true, 18, 0xfb), PROTECTED);
	char text[DRIVES_TEXT_MAX];
	drives_flush();
	drives_format_text(drives_image_format("BLANK"), text);
	CHECK(strcmp(text, "40 tracks, 1 side, DD") == 0);
}

// Formatting broken off keeps what comes after; a sector written so long
// that it runs into the next one's header ends that one.
static void test_format_tricks(void) {
	boot();
	seek(11);
	format_bytes(true, 11, 0, 18, 0xfb);
	command(0xf4);
	for (unsigned i = 0; i < 1000; ++i) {
		wd1793_write(DATA, track_bytes[i]);
	}
	command(0xd0);
	CHECK_EQ(read_sector(11, 0), 0);
	CHECK(filled(0x6d));
	CHECK_EQ(read_sector(11, 7), 0); // two whole ones of the new
	CHECK_EQ(read_sector(11, 17), 0); // and the old ones that are left
	CHECK(has(11, 17, 256));
	CHECK_EQ(read_sector(11, 4), 0);
	CHECK(has(11, 4, 256));
	CHECK_EQ(read_sector(11, 2), NOT_FOUND);

	wd1793_select(DD | 2);
	track_len = 0;
	fmt(0x4e, 40);
	for (unsigned n = 0; n < 3; ++n) { // 1 says 1024 bytes, and has 100
		fmt(0, 12);
		fmt(0xf5, 3);
		const uint8_t id[] = {0xfe, 0, 0, (uint8_t)n, n == 1 ? 3 : 1, 0xf7};
		for (unsigned i = 0; i < sizeof id; ++i) {
			fmt(id[i], 1);
		}
		fmt(0x4e, 22);
		fmt(0, 12);
		fmt(0xf5, 3);
		fmt(0xfb, 1);
		fmt((uint8_t)(0x10 + n), n == 1 ? 100 : 256);
		fmt(0xf7, 1);
		fmt(0x4e, 24);
	}
	fmt(0x4e, sizeof track_bytes);
	command(0x08);
	done();
	command(0xf4);
	CHECK_EQ(give(track_bytes, track_len), 0);
	CHECK_EQ(read_sector(0, 1), CRC_ERROR);
	CHECK_EQ(got, 1024);
	CHECK_EQ(read_sector(0, 2), 0);
	uint8_t bytes[1024];
	memset(bytes, 0x77, sizeof bytes);
	CHECK_EQ(write_sector(0, 1, 0xa0, bytes, 1024), 0);
	CHECK_EQ(read_sector(0, 1), 0);
	CHECK_EQ(read_sector(0, 2), NOT_FOUND);
	CHECK_EQ(read_sector(0, 0), 0);
}

static void test_address(void) {
	boot();
	seek(20);
	// One turn's headers in the order they are on the track, each once.
	now = (now / 200000000u + 1) * 200000000u;
	const uint64_t start = now;
	for (unsigned n = 0; n < 18; ++n) {
		command(0xc4);
		CHECK_EQ(take(), 0);
		CHECK_EQ(got, 6);
		CHECK(data[0] == 20 && data[1] == 0 && data[2] == n && data[3] == 1);
		CHECK_EQ(wd1793_read(SECTOR), 20); // so the data sheet
	}
	CHECK(now - start > 150000000u && now - start < 200000000u);
	command(0xc4);
	take();
	CHECK_EQ(data[2], 0);
	CHECK(now - start > 200000000u);
	wd1793_select(1);
	command(0xc4);
	CHECK_EQ(take(), NOT_FOUND);

	wd1793_select(DD | 1);
	command(0xe4);
	CHECK_EQ(take(), 0);
	CHECK_EQ(got, 6250);
	CHECK(data[0] == 0x4e && data[32 + 12] == 0xa1 && data[32 + 15] == 0xfe && data[32 + 16] == 20);
}

static void test_motor(void) {
	boot();
	CHECK(motor);
	ticks(60);
	wd1793_select(DD | 1);
	ticks(119);
	CHECK(motor);
	CHECK(!(wd1793_read(STATUS) & NOT_READY));
	ticks(1);
	CHECK(!motor);
	CHECK(wd1793_read(STATUS) & NOT_READY);
	wd1793_select(DD); // no drive: no motor either
	CHECK(!motor);
	wd1793_select(DD | 1);
	CHECK(motor);
	CHECK(!(wd1793_read(STATUS) & NOT_READY));
}

// Another disk in the drive: gone for a moment, then its own; nothing of a
// transfer that was going on gets to it.
static void test_changed(void) {
	boot();
	CHECK_EQ(read_sector(6, 6), 0);
	uint8_t bytes[256];
	memset(bytes, 0xbb, sizeof bytes);
	wd1793_write(SECTOR, 7);
	command(0xa0);
	for (unsigned i = 0; i < 200; ++i) {
		wd1793_write(DATA, bytes[i]);
	}
	CHECK_EQ(drives_mount(0, "BLANK") , DRIVES_IN_USE);
	drives_unmount(1);
	CHECK_EQ(drives_mount(0, "BLANK"), DRIVES_OK);
	CHECK_EQ(give(bytes, 56), FAULT);
	command(0xd0);
	ticks(1);
	now += 100000000u - now % 200000000u; // no hole now
	CHECK(wd1793_read(STATUS) & INDEX);
	ticks(30);
	now += 300000000u - now % 200000000u;
	CHECK(!(wd1793_read(STATUS) & INDEX));
	command(0x0c);
	CHECK(done() & NOT_FOUND);
	uint8_t track[0x1900];
	CHECK_EQ(drives_dmk_read(0, 6, 0, 0, track, sizeof track), DRIVES_ST_OK);
	for (unsigned i = 0; i < sizeof track; ++i) {
		if (track[i]) {
			CHECK_EQ(track[i], 0);
			break;
		}
	}
	CHECK_EQ(drives_mount(0, "MIXED"), DRIVES_OK);
	ticks(30);
	wd1793_select(DD | 1);
	CHECK_EQ(read_sector(6, 6), 0);
	CHECK(has(6, 6, 256));
}

// A card that does not answer is an error of the disk's, and no hang.
static void test_card_errors(void) {
	boot();
	seek(8);
	diskio_ram_fail_reads(true);
	wd1793_write(SECTOR, 1);
	command(0x80);
	CHECK(take() & (CRC_ERROR | NOT_FOUND));
	wd1793_write(DATA, 33);
	command(0x1c);
	CHECK(done() & NOT_FOUND);
	uint8_t bytes[256] = {0};
	command(0xa0);
	CHECK(give(bytes, sizeof bytes) & (FAULT | NOT_FOUND));
	diskio_ram_fail_reads(false);
	ticks(30); // the same disk again, without a mount (bd 35u)
	wd1793_select(DD | 1);
	CHECK_EQ(read_sector(8, 1), 0);
	CHECK(has(8, 1, 256));
}

// The board's own disk, while drive 0 has none.
static void test_boot_track(void) {
	static uint8_t track[600];
	boot();
	static uint8_t from_card[sizeof track];
	FIL f;
	UINT n;
	// MIXED's track 0 as far as its first sector
	CHECK_EQ(f_open(&f, "/TRS80/MIXED.DMK", FA_READ), FR_OK);
	CHECK_EQ(f_lseek(&f, 16), FR_OK);
	CHECK_EQ(f_read(&f, from_card, sizeof from_card, &n), FR_OK);
	f_close(&f);
	const unsigned first = (from_card[0] | from_card[1] << 8) & 0x3fff;
	memcpy(track, from_card, sizeof track);
	memset(track + 2, 0, 126); // that sector's pointer alone
	boot_track_data = track;
	boot_len = sizeof track;
	CHECK(first < 200);
	const unsigned number = track[first + 3];

	CHECK_EQ(read_sector(39, 17), 0); // the drive's disk first
	drives_unmount(0);
	wd1793_reset(&board);
	CHECK(wd1793_present());
	wd1793_select(DD | 1);
	command(0x08);
	done();
	CHECK_EQ(read_sector(0, number), 0);
	CHECK(has(0, number, 256));
	wd1793_write(SECTOR, (uint8_t)number);
	command(0xa0);
	CHECK(done() & PROTECTED);
	CHECK(seek(1) & NOT_FOUND); // one track
	wd1793_select(DD | 2);      // and only in drive 0
	command(0x08);
	done();
	wd1793_write(SECTOR, (uint8_t)number);
	command(0x80);
	CHECK_EQ(take(), NOT_FOUND);
	boot_track_data = NULL; // not any more
	wd1793_select(DD | 1);
	command(0x08);
	done();
	wd1793_write(SECTOR, (uint8_t)number);
	command(0x80);
	CHECK_EQ(take(), NOT_FOUND);
	wd1793_reset(&board);
	CHECK(!wd1793_present());
}

int main(void) {
	RUN(test_not_there);
	RUN(test_seek);
	RUN(test_index);
	RUN(test_read);
	RUN(test_read_steps);
	RUN(test_multiple);
	RUN(test_write);
	RUN(test_format);
	RUN(test_format_tricks);
	RUN(test_address);
	RUN(test_motor);
	RUN(test_changed);
	RUN(test_card_errors);
	RUN(test_boot_track);
	drives_unmount_all();
	diskio_ram_free();
	return tests_done();
}
