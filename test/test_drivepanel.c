// The mount panel (src/ui/drivepanel.h) for a machine that is not the CP/M
// one: drives of two kinds with labels of their own, a fixed one, and new
// blank disks. test_machine covers it in CP/M mode.

#include <stdio.h>
#include <string.h>

#include "diskio_ram.h"
#include "drivepanel.h"
#include "ff.h"
#include "scratch.h"
#include "test.h"
#include "test_helpers.h"

#define VOLUME_SECTORS (64u * 1024 * 1024 / 512)

enum { FLOPPY = 1, HARD };
static const drives_geometry_t geometry[] = {
	[FLOPPY - 1] = DRIVES_GEOMETRY("360 KB floppy", "360", 40, 2, 9, 512, 1, true),
	[HARD - 1] = DRIVES_GEOMETRY("10 MB hard disk", "10MB", 306, 4, 17, 512, 1, true),
};
static const drives_slot_t slots[] = {
	{"A", DRIVES_TAKES(FLOPPY), .unit = 0x00, .image = "DOS"},
	{"B", DRIVES_TAKES(FLOPPY), .unit = 0x01},
	{"HD0", DRIVES_TAKES(HARD), .unit = 0x80, .fixed = true},
};
static const drives_config_t config = {
	.dir = "/PC",
	.ext = "IMG",
	.drives = 3,
	.formats = 2,
	.blank = 0xf6,
	.geometry = geometry,
	.slots = slots,
};
static const drivepanel_program_t text = {.drives_title = "The PC's drives", .disks_title = "The PC's disks",
	.no_disks = "None yet: N makes one"};

static FATFS fs;
static uint8_t buf[4096];
static drivepanel_t p;

// A card with the floppies DOS and WORK and the hard disk C.
static void card(bool images) {
	drives_unmount_all();
	f_unmount("");
	diskio_ram_init(VOLUME_SECTORS);
	const MKFS_PARM opt = {.fmt = FM_FAT32, .au_size = 512};
	CHECK_EQ(f_mkfs("", &opt, buf, sizeof buf), FR_OK);
	CHECK_EQ(f_mount(&fs, "", 1), FR_OK);
	drives_init(&config);
	if (images) {
		CHECK_EQ(drives_create("DOS", FLOPPY, buf, sizeof buf, NULL, NULL), DRIVES_OK);
		CHECK_EQ(drives_create("WORK", FLOPPY, buf, sizeof buf, NULL, NULL), DRIVES_OK);
		CHECK_EQ(drives_create("C", HARD, buf, sizeof buf, NULL, NULL), DRIVES_OK);
	}
	drives_load_config();
	drivepanel_open(&p, &text);
}

static drivepanel_action_t keys(const char *k) {
	drivepanel_action_t last = DRIVEPANEL_NONE;
	for (; *k; ++k) {
		drivepanel_action_t a = drivepanel_input(&p, (uint8_t)*k, 0);
		last = a != DRIVEPANEL_NONE ? a : last;
	}
	return last;
}

static bool find_in_row(unsigned row, const char *want, bool quiet) {
	static screen_t s;
	screen_init(&s, 80, 0x3f, 0);
	drivepanel_draw(&p, &s, 0, 0x3f, 0, 0x0c);
	char line[81] = "";
	for (unsigned c = 0; c < 80; ++c) {
		line[c] = (char)screen_glyph(&s, c, row);
	}
	bool found = strstr(line, want) != NULL;
	if (!found && !quiet) {
		fprintf(stderr, "row %u: no \"%s\" in \"%s\"\n", row, want, line);
	}
	return found;
}

static bool row_has(unsigned row, const char *want) {
	return find_in_row(row, want, false);
}

static bool row_has_quiet(unsigned row, const char *want) {
	return find_in_row(row, want, true);
}

static const char *choice(unsigned d) {
	return p.choice[d] < 0 ? "" : p.images[p.choice[d]];
}

#define DOWN "\x1b[B"
#define RIGHT "\x1b[C"

// Only the disks a drive takes are offered; a fixed drive's change says
// that the machine restarts.
static void test_kinds(void) {
	card(true);
	CHECK(row_has(0, "The PC's drives"));
	CHECK(row_has(2, "A:   < DOS      > 360 KB floppy"));
	CHECK(row_has(4, "HD0: < none     >"));
	CHECK(row_has(5, "   ")); // no fourth drive
	CHECK_EQ(keys(DOWN RIGHT), DRIVEPANEL_REDRAW);
	CHECK_EQ(p.drive, 1);
	CHECK(strcmp(choice(1), "WORK") == 0); // not C, nor DOS, in A:
	CHECK(row_has(3, "360 KB floppy  (changed)"));
	keys(RIGHT);
	CHECK(strcmp(choice(1), "") == 0);
	keys(RIGHT);
	bool failed;
	CHECK_EQ(keys("\r"), DRIVEPANEL_APPLY);
	CHECK_EQ(drivepanel_apply(&p, &failed), 1);
	CHECK(!failed && !p.restart);
	CHECK(strcmp(drives_name(1), "WORK") == 0);

	drivepanel_open(&p, &text);
	keys(DOWN DOWN RIGHT);
	CHECK_EQ(p.drive, 2);
	CHECK(strcmp(choice(2), "C") == 0);
	CHECK(row_has(4, "10 MB hard disk  (changed: restarts the machine)"));
	CHECK_EQ(drivepanel_apply(&p, &failed), 1);
	CHECK(!failed && p.restart);
	CHECK(strcmp(drives_name(drives_of_unit(0x80)), "C") == 0);
	// Down from the last drive: the Set row, then A:.
	CHECK_EQ(keys(DOWN), DRIVEPANEL_REDRAW);
	CHECK(p.on_set);
	keys(DOWN);
	CHECK(!p.on_set && p.drive == 0);
	keys("\x1b[A\x1b[A");
	CHECK(!p.on_set && p.drive == 2);

	// Nothing changed: no restart.
	drivepanel_open(&p, &text);
	CHECK_EQ(drivepanel_apply(&p, &failed), 0);
	CHECK(!p.restart);
	CHECK(drives_load_config());
	CHECK(strcmp(drives_name(2), "C") == 0);

	// The Disks page names the drives as the machine does.
	keys("\t");
	CHECK(row_has(0, "The PC's disks"));
	CHECK(row_has(1, "3 disks in /PC"));
	CHECK(row_has(2, "mounted on HD0:"));

	// A set written by hand with a disk in the wrong kind of drive.
	char images[DRIVES][DRIVES_NAME_MAX + 1] = {"C", "DOS", ""};
	CHECK(drives_set_write("WRONG", images));
	drivepanel_open(&p, &text);
	keys("\x1b[A" RIGHT);
	CHECK(p.message && strcmp(p.message, "1 of WRONG's disks is for another kind of drive") == 0);
	CHECK(strcmp(choice(0), "") == 0 && strcmp(choice(1), "DOS") == 0);
}

static unsigned shown, busy_calls;

static void count_show(const drivepanel_t *panel) {
	++shown;
	CHECK(panel->message && strstr(panel->message, "Writing NEW1: "));
}

static void count_busy(void) {
	++busy_calls;
}

// N on the Disks page: a name, a format, a blank disk.
static void test_new_disk(void) {
	static const drivepanel_progress_t progress = {count_busy, count_show};
	card(false);
	CHECK(p.disks_page); // nothing to mount
	CHECK_EQ(keys("i"), DRIVEPANEL_NONE); // this program has no built-in disks, and leaves the card alone
	CHECK_EQ(keys("f"), DRIVEPANEL_NONE);
	CHECK(!row_has_quiet(DRIVEPANEL_ROWS - 2, "install"));
	CHECK(row_has(1, "None yet: N makes one"));
	CHECK_EQ(keys("n"), DRIVEPANEL_REDRAW);
	CHECK_EQ(keys("\r"), DRIVEPANEL_REDRAW); // no name
	CHECK(row_has(DRIVEPANEL_ROWS - 5, "A disk's name is 1-8 letters and digits"));
	CHECK_EQ(keys("new1"), DRIVEPANEL_REDRAW);
	CHECK(row_has(DRIVEPANEL_ROWS - 4, "Name of the new disk: NEW1_"));
	CHECK_EQ(keys("\r"), DRIVEPANEL_REDRAW);
	CHECK(row_has(DRIVEPANEL_ROWS - 4, "NEW1: < 360 KB floppy >"));
	keys(RIGHT);
	CHECK(row_has(DRIVEPANEL_ROWS - 4, "NEW1: < 10 MB hard disk >"));
	keys(RIGHT);
	CHECK_EQ(p.new_format, FLOPPY); // round
	keys("\x1b[D");
	CHECK_EQ(p.new_format, HARD);
	CHECK_EQ(keys(" \r"), DRIVEPANEL_CREATE_DISK);
	drivepanel_create_disk(&p, &progress);
	CHECK_EQ(busy_calls, 360 / 4);
	CHECK(shown > 50 && shown <= 101);
	CHECK(row_has(DRIVEPANEL_ROWS - 4, "Made NEW1, a blank 360 KB floppy"));
	CHECK_EQ(drives_image_format("NEW1"), FLOPPY);
	CHECK(row_has(2, "< NEW1     > 360 KB floppy"));
	CHECK_EQ(p.disk, 0);

	// Refused: a name taken, the scratch buffer in use, a full card.
	static const drivepanel_progress_t quiet = {NULL, NULL};
	CHECK_EQ(keys("nnew1\r\r"), DRIVEPANEL_CREATE_DISK);
	drivepanel_create_disk(&p, &quiet);
	CHECK(row_has(DRIVEPANEL_ROWS - 4, "Not made: NEW1 is taken"));
	uint8_t *held = scratch_acquire();
	CHECK_EQ(keys("nnew2\r\r"), DRIVEPANEL_CREATE_DISK);
	drivepanel_create_disk(&p, &quiet);
	CHECK(row_has(DRIVEPANEL_ROWS - 4, "Not made: busy"));
	scratch_release(held);
	for (unsigned i = 0; i < 7; ++i) {
		char k[8];
		snprintf(k, sizeof k, "nh%u\r \r", i);
		CHECK_EQ(keys(k), DRIVEPANEL_CREATE_DISK);
		drivepanel_create_disk(&p, &quiet);
	}
	CHECK(row_has(DRIVEPANEL_ROWS - 4, "Not made: H6 could not be written (card full?)"));
	CHECK_EQ(drives_image_format("H6"), DRIVES_NONE); // and nothing left of it
	CHECK_EQ(p.n_images, 7);

	// Esc cancels at the format too.
	keys("nnew3\r\x1b");
	CHECK_EQ(drivepanel_tick(&p, DRIVEPANEL_ESC_TIMEOUT_MS), DRIVEPANEL_REDRAW);
	CHECK_EQ(p.prompt, DRIVEPANEL_PROMPT_NONE);
}

// DMK images: what their headers say, W, and the disks N makes.
static void test_dmk(void) {
	static const drives_geometry_t geometry[] = {
		DRIVES_DMK_GEOMETRY("40 tracks, 1 side", "40x1", 40, 1),
		DRIVES_DMK_GEOMETRY("80 tracks, 2 sides", "80x2", 80, 2),
	};
	static const drives_config_t dmks = {.dir = "/TRS80", .ext = "DMK", .drives = 3, .formats = 2, .dmk = true,
		.geometry = geometry, .slots = slots};
	static const drivepanel_progress_t quiet = {NULL, NULL};
	card(false);
	CHECK_EQ(keys("w"), DRIVEPANEL_NONE); // flat images have none
	drives_init(&dmks);
	drivepanel_open(&p, &text);
	CHECK_EQ(keys("w"), DRIVEPANEL_NONE); // no disk
	CHECK_EQ(keys("nwork\r" RIGHT "\r"), DRIVEPANEL_CREATE_DISK);
	CHECK(drivepanel_run(&p, DRIVEPANEL_CREATE_DISK, &quiet));
	CHECK(row_has(DRIVEPANEL_ROWS - 4, "Made WORK, a blank disk of 80 tracks, 2 sides"));
	CHECK_EQ(drives_mount(0, "WORK"), DRIVES_OK);
	drivepanel_open(&p, &text);
	keys("\t");
	CHECK(row_has(2, "< WORK     > 80 tracks, 2 sides, blank mounted on A:"));
	CHECK(row_has(DRIVEPANEL_ROWS - 2, "N new disk   W protect"));
	CHECK_EQ(keys("w"), DRIVEPANEL_PROTECT_DISK);
	CHECK(drivepanel_run(&p, DRIVEPANEL_PROTECT_DISK, &quiet));
	CHECK(row_has(DRIVEPANEL_ROWS - 4, "WORK is write protected"));
	CHECK(row_has(2, "80 tracks, 2 sides, blank, protected mounted on A:"));
	keys("\t");
	CHECK(row_has(2, "A:   < WORK     > 80 tracks, 2 sides, blank, protected"));
	keys("\tw");
	CHECK(drivepanel_run(&p, DRIVEPANEL_PROTECT_DISK, &quiet));
	CHECK(row_has(DRIVEPANEL_ROWS - 4, "WORK can be written to"));
}

int main(void) {
	RUN(test_kinds);
	RUN(test_new_disk);
	RUN(test_dmk);
	drives_unmount_all();
	f_unmount("");
	diskio_ram_free();
	return tests_done();
}
