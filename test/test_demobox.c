// The demo machine (apps/demobox/demobox.h, bd c0e.10.3): its ROMs as the
// generator makes them, its disks, its time, and its picture.

#include <stdio.h>
#include <string.h>

#include "demobox.h"
#include "diskio_ram.h"
#include "ff.h"
#include "romslots.h"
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
	CHECK(n > 0);
	FIL f;
	UINT done;
	snprintf(path, sizeof path, "/DEMOBOX/%s", name);
	CHECK_EQ(f_open(&f, path, FA_WRITE | FA_CREATE_ALWAYS), FR_OK);
	CHECK_EQ(f_write(&f, buf, (UINT)n, &done), FR_OK);
	CHECK_EQ(f_close(&f), FR_OK);
}

// With that file in slot n at address (0: where it is).
static void choose(unsigned n, const char *file, uint32_t address) {
	romslot_choice_t c[ROMSLOTS_MAX];
	romslots_read(c);
	strcpy(c[n].file, file);
	c[n].address = address ? address : c[n].address;
	CHECK(romslots_write(c));
	CHECK(romslots_load());
	demobox_machine.cold_boot();
}

static const char *main_rom(void) {
	const rom_t *rom = romslots_state(0)->report.rom;
	return rom ? rom->name : "";
}

// A card with two floppies and two fixed disks, one of each in its drive.
static void make_card(void) {
	drives_init(&demobox_disks);
	romslots_init(demobox_machine.roms);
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
	put_rom("BOX11.ROM", "BOX11.ROM");
	CHECK(romslots_load());
	demobox_start(clock_us);
	CHECK_EQ(demobox_video(1024, 600, 24)->cursor_col, 3); // after the "> "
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
	CHECK(!romslots_load());
	CHECK_EQ(romslots_state(0)->result, ROM_MISSING);
	put_rom("BOX10.ROM", "BOX10.ROM");
	CHECK(!romslots_load()); // not the one it has by default
	put_rom("BOX11.ROM", "BOX11.ROM");
	put_rom("OPTION.ROM", "OPTION.ROM");
	CHECK(romslots_load());
	CHECK(strcmp(main_rom(), "version 1.1") == 0);
	demobox_start(clock_us);
	CHECK(shown("from its ROM, version 1.1."));
	CHECK(shown(" C000: a line from the option ROM"));

	// Picked: the other version, one it does not know, a longer one, the
	// option ROM elsewhere or none, and what is no main ROM at all.
	choose(0, "BOX10.ROM", 0);
	CHECK(shown("from its ROM, version 1.0.") && strcmp(main_rom(), "version 1.0") == 0);
	put_rom("WRONG.ROM", "WRONG.ROM");
	choose(0, "WRONG.ROM", 0);
	CHECK(shown("from its ROM, version 1.1.") && !main_rom()[0]);
	put_rom("BIG.ROM", "BIG.ROM");
	choose(0, "BIG.ROM", 0);
	CHECK(shown("from a ROM of 3 KB, version 2.0."));
	choose(1, "OPTION.ROM", 0xe800);
	CHECK(shown(" E800: a line from the option ROM"));
	choose(1, "OPTION.ROM", 0xe900); // not where it looks
	CHECK(!shown("option ROM"));
	choose(1, "", 0xe800);
	CHECK(!shown("option ROM"));
	choose(0, "OPTION.ROM", 0);
	CHECK(shown("There is no program of this machine's at 8000."));
	choose(0, "BOX11.ROM", 0x9000);
	CHECK(shown("There is no program of this machine's at 8000."));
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

// ---- its speaker, read as the audio engine does

static int32_t heard[64000];
static unsigned heard_n;

static void listen_ms(unsigned ms) {
	for (unsigned i = 0; i < ms / 8; ++i) {
		now_us += 8000;
		demobox_run(8000);
		speaker_render(demobox_speaker(), heard + heard_n, 256);
		heard_n += 256;
	}
}

static unsigned rises(unsigned from, unsigned to) {
	unsigned n = 0;
	bool low = false;
	for (unsigned f = from; f < to; ++f) {
		if (low && heard[f] > SPEAKER_ONE / 8) {
			low = false;
			++n;
		} else if (heard[f] < -SPEAKER_ONE / 8) {
			low = true;
		}
	}
	return n;
}

static unsigned first_sound(void) {
	unsigned f = 0;
	while (f < heard_n && !heard[f]) {
		++f;
	}
	return f;
}

// A click a character, C E G C for a note written; a reset ends it, and the
// menu (the machine not run) holds it.
static void test_sound(void) {
	make_card();
	switch_on();
	heard_n = 0;
	listen_ms(200);
	CHECK_EQ(first_sound(), heard_n);
	type("a");
	listen_ms(400);
	unsigned at = first_sound();
	CHECK(at >= 200 * 32 && at < 250 * 32); // within 50 ms
	CHECK(heard[at + 4] > SPEAKER_ONE / 2);
	CHECK_EQ(heard[heard_n - 1], 0);
	key(0x3a); // F1: nothing to it
	heard_n = 0;
	listen_ms(200);
	CHECK_EQ(first_sound(), heard_n);

	heard_n = 0;
	type("\r");
	listen_ms(800);
	at = first_sound();
	static const struct {
		unsigned ms, hz;
	} tune[] = {{0, 523}, {80, 659}, {160, 784}, {240, 1047}, {320, 1047}};
	for (unsigned i = 0; i < sizeof tune / sizeof tune[0]; ++i) {
		unsigned from = at + (tune[i].ms + 10) * 32, want = tune[i].hz * 60 / 1000;
		unsigned got = rises(from, from + 60 * 32);
		CHECK(got + 1 >= want && got <= want + 1);
	}
	CHECK_EQ(rises(at + 500 * 32, heard_n), 0);
	CHECK_EQ(heard[heard_n - 1], 0);

	type("b\r");
	listen_ms(80);
	demobox_machine.reset();
	listen_ms(80); // what was on its way
	heard_n = 0;
	listen_ms(300);
	CHECK_EQ(heard[heard_n - 1], 0);
	CHECK_EQ(rises(0, heard_n), 0);

	type("c\r");
	listen_ms(100);
	for (unsigned i = 0; i < 100; ++i) { // the menu
		speaker_render(demobox_speaker(), heard, 256);
	}
	CHECK_EQ(heard[0], 0);
	CHECK_EQ(heard[255], 0);
	now_us += 800000;
	heard_n = 0;
	listen_ms(800);
	CHECK(rises(0, heard_n) > 200); // the rest of it: most of the last C
	CHECK_EQ(heard[heard_n - 1], 0);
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
	RUN(test_sound);
	RUN(test_disks);
	RUN(test_video);
	drives_unmount_all();
	f_unmount("");
	diskio_ram_free();
	return tests_done();
}
