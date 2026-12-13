// The demo machine (apps/demobox/demobox.h, bd c0e.10.3): its ROMs as the
// generator makes them, its disks, its time, and its picture.

#include <stdio.h>
#include <string.h>

#include "demobox.h"
#include "diskio_ram.h"
#include "ff.h"
#include "romfile.h"
#include "test.h"

#define VOLUME_SECTORS (64u * 1024 * 1024 / 512)

static FATFS fs;
static uint8_t buf[4096];
static uint64_t now_us;

static uint64_t clock_us(void) {
	return now_us;
}

// The generated ROM file onto the card, as name.
static void put_rom(const char *file, const char *name) {
	char path[256];
	snprintf(path, sizeof path, ROMS_DIR "/%s", file);
	FILE *in = fopen(path, "rb");
	CHECK(in != NULL);
	if (!in) {
		return;
	}
	size_t n = fread(buf, 1, sizeof buf, in);
	fclose(in);
	CHECK_EQ(n, 2048);
	FIL f;
	UINT done;
	snprintf(path, sizeof path, "/DEMOBOX/%s", name);
	CHECK_EQ(f_open(&f, path, FA_WRITE | FA_CREATE_ALWAYS), FR_OK);
	CHECK_EQ(f_write(&f, buf, (UINT)n, &done), FR_OK);
	CHECK_EQ(f_close(&f), FR_OK);
}

static rom_result_t load(rom_report_t *report) {
	const shell_rom_t *r = &demobox_machine.roms[0];
	return rom_load(drives_dir(), r->known, r->n, r->buf, report);
}

// A card with two floppies and two fixed disks, one of each in its drive.
static void make_card(void) {
	drives_init(&demobox_disks);
	f_unmount("");
	diskio_ram_init(VOLUME_SECTORS);
	const MKFS_PARM opt = {.fmt = FM_FAT32, .au_size = 512};
	CHECK_EQ(f_mkfs("", &opt, buf, sizeof buf), FR_OK);
	CHECK_EQ(f_mount(&fs, "", 1), FR_OK);
	CHECK_EQ(drives_create("ONE", DEMOBOX_FLOPPY, buf, sizeof buf, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_create("TWO", DEMOBOX_FLOPPY, buf, sizeof buf, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_create("DISK", DEMOBOX_HARD, buf, sizeof buf, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_mount(drives_of_unit(DEMOBOX_UNIT_FLOPPY), "ONE"), DRIVES_OK);
	CHECK_EQ(drives_mount(drives_of_unit(DEMOBOX_UNIT_HARD), "DISK"), DRIVES_OK);
}

static void switch_on(void) {
	rom_report_t report;
	put_rom("BOX11.ROM", "ROM.BIN");
	CHECK_EQ(load(&report), ROM_LOADED);
	demobox_start(clock_us);
	(void)demobox_video(1024, 600, 24);
}

// The main loop's passes for ms, at 100 a second.
static void run_ms(unsigned ms) {
	for (unsigned i = 0; i < ms / 10; ++i) {
		now_us += 10000;
		demobox_run(10000);
	}
}

static void key(uint8_t usage) {
	demobox_key(NULL, &(key_event_t){.usage = usage, .down = true});
	demobox_key(NULL, &(key_event_t){.usage = usage});
	demobox_run(10000);
}

static void type(const char *text) {
	for (; *text; ++text) {
		key(*text == ' ' ? 0x2c : *text == '\r' ? 0x28 : *text == '\b' ? 0x2a : (uint8_t)(*text - 'a' + 4));
	}
}

static bool shown(const char *want) {
	for (unsigned r = 0; r < DEMOBOX_ROWS; ++r) {
		char line[DEMOBOX_COLS + 1] = "";
		for (unsigned c = 0; c < DEMOBOX_COLS; ++c) {
			line[c] = demobox_char(c, r);
		}
		if (strstr(line, want)) {
			return true;
		}
	}
	return false;
}

static void test_roms(void) {
	make_card();
	rom_report_t report;
	CHECK_EQ(load(&report), ROM_MISSING);
	put_rom("WRONG.ROM", "A.ROM");
	CHECK_EQ(load(&report), ROM_UNKNOWN);
	put_rom("BOX10.ROM", "B.ROM");
	CHECK_EQ(load(&report), ROM_LOADED);
	CHECK(report.rom && strcmp(report.rom->name, "version 1.0") == 0);
	demobox_start(clock_us);
	CHECK(shown("from its ROM, version 1.0."));
	put_rom("BOX11.ROM", "C.ROM"); // preferred
	CHECK_EQ(load(&report), ROM_LOADED);
	CHECK(report.rom && strcmp(report.rom->name, "version 1.1") == 0);
	demobox_start(clock_us);
	CHECK(shown("from its ROM, version 1.1."));
}

// Its time stands still while it is not run (the shell's menu).
static void test_time(void) {
	make_card();
	switch_on();
	run_ms(2500);
	CHECK(shown("Running for 2.5 s"));
	now_us += 60000000;
	demobox_run(10000);
	CHECK(shown("Running for 2.5 s"));
	run_ms(1000);
	CHECK(shown("Running for 3.5 s"));
	demobox_machine.reset();
	CHECK(shown("Running for 0.0 s"));
	run_ms(1000);
	CHECK(shown("Running for 1.0 s")); // one timer, not two
}

static void test_disks(void) {
	make_card();
	switch_on();
	CHECK(shown("A: ONE, a 160 KB floppy, its notes:"));
	CHECK(shown("HD0: DISK, a 5 MB hard disk, started from 1 time "));
	type("hellox\b world\r");
	CHECK(shown("   HELLO WORLD"));
	CHECK(!shown("> H"));

	// Another floppy while it runs, and the first again.
	CHECK_EQ(drives_mount(0, "TWO"), DRIVES_OK);
	run_ms(200);
	CHECK(shown("A: TWO") && !shown("HELLO WORLD"));
	for (char c = 'a'; c < 'a' + DEMOBOX_NOTES + 1; ++c) { // one too many: the oldest goes
		type((char[]){'n', c, '\r', 0});
	}
	CHECK(!shown("   NA") && shown("   NB") && shown("   NI"));
	CHECK_EQ(drives_mount(0, "ONE"), DRIVES_OK);
	run_ms(200);
	CHECK(shown("HELLO WORLD") && !shown("   NB"));
	drives_unmount(0);
	run_ms(200);
	CHECK(shown("A: no disk") && !shown("HELLO WORLD"));
	type("kept\r"); // nowhere to write it
	CHECK(shown("> KEPT"));
	CHECK_EQ(drives_mount(0, "TWO"), DRIVES_OK);

	// A reset keeps what is being typed, a cold boot does not.
	demobox_machine.reset();
	CHECK(shown("started from 2 times") && shown("Resets since the cold boot: 1; cold boots: 1"));
	CHECK(shown("> KEPT") && shown("   NB") && shown("   NI"));
	demobox_machine.cold_boot();
	CHECK(shown("started from 3 times") && shown("Resets since the cold boot: 0; cold boots: 2"));
	CHECK(!shown("> KEPT"));
	drives_unmount(1);
	demobox_machine.reset();
	CHECK(shown("HD0: no disk"));
}

// Placed within every mode, above the status line, in the ROM's colors.
static void test_video(void) {
	static const struct {
		unsigned w, h, bottom;
	} modes[] = {{1024, 600, 24}, {800, 600, 24}, {640, 480, 19}, {720, 400, 16}, {720, 480, 19}, {720, 576, 23}};
	static uint32_t line[512];
	make_card();
	switch_on();
	for (unsigned i = 0; i < sizeof modes / sizeof modes[0]; ++i) {
		gfx_cells_t *g = demobox_video(modes[i].w, modes[i].h, modes[i].bottom);
		const gfx_place_t *p = &g->place;
		CHECK_EQ(p->out_h, modes[i].h);
		CHECK(p->x0 + p->w <= modes[i].w);
		CHECK(p->y0 + p->h <= modes[i].h - modes[i].bottom);
		unsigned lit = 0;
		for (unsigned y = 0; y < modes[i].h; ++y) {
			gfx_cells_line(g, line, NULL, y);
			const uint16_t *px = (const uint16_t *)line;
			for (unsigned x = 0; x < modes[i].w; ++x) {
				lit += px[x] == g->lut[3]; // bright: the first line
			}
		}
		CHECK(lit > 100);
	}
}

int main(void) {
	RUN(test_roms);
	RUN(test_time);
	RUN(test_disks);
	RUN(test_video);
	drives_unmount_all();
	f_unmount("");
	diskio_ram_free();
	return tests_done();
}
