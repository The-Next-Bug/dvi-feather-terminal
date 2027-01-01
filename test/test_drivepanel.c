// The drives' logic (src/ui/drivepanel.h) for a machine that is not the
// CP/M one: drives of two kinds with labels of their own, a fixed one, and
// new blank disks. test_machine covers it in CP/M mode; the Storage widget
// over it, the harness's storage scripts.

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
static const drivepanel_program_t program = {0}; // no built-in disks, no card hooks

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
	drivepanel_open(&p, &program);
}

static const char *choice(unsigned d) {
	return p.choice[d] < 0 ? "" : p.images[p.choice[d]];
}

// Only the disks a drive takes are offered; a fixed drive's change says
// that the machine restarts.
static void test_kinds(void) {
	card(true);
	CHECK(strcmp(choice(0), "DOS") == 0);
	CHECK(strcmp(choice(2), "") == 0);
	drivepanel_step_drive(&p, 1, 1);
	CHECK(strcmp(choice(1), "WORK") == 0); // not C, nor DOS, in A:
	drivepanel_step_drive(&p, 1, 1);
	CHECK(strcmp(choice(1), "") == 0);
	drivepanel_step_drive(&p, 1, 1);
	bool failed;
	CHECK_EQ(drivepanel_apply(&p, &failed), 1);
	CHECK(!failed && !p.restart);
	CHECK(strcmp(drives_name(1), "WORK") == 0);

	drivepanel_open(&p, &program);
	drivepanel_step_drive(&p, 2, 1);
	CHECK(strcmp(choice(2), "C") == 0);
	CHECK_EQ(drivepanel_apply(&p, &failed), 1);
	CHECK(!failed && p.restart);
	CHECK(strcmp(drives_name(drives_of_unit(0x80)), "C") == 0);

	// Nothing changed: no restart.
	drivepanel_open(&p, &program);
	CHECK_EQ(drivepanel_apply(&p, &failed), 0);
	CHECK(!p.restart);
	CHECK(drives_load_config());
	CHECK(strcmp(drives_name(2), "C") == 0);

	// A set written by hand with a disk in the wrong kind of drive.
	char images[DRIVES][DRIVES_NAME_MAX + 1] = {"C", "DOS", ""};
	CHECK(drives_set_write("WRONG", images));
	drivepanel_open(&p, &program);
	drivepanel_step_set(&p, 1);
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

// Make a blank disk name of format.
static void make(const char *name, drives_format_t format, const drivepanel_progress_t *progress) {
	strcpy(p.name, name);
	p.new_format = format;
	drivepanel_create_disk(&p, progress);
}

// A blank disk: its name, its format.
static void test_new_disk(void) {
	static const drivepanel_progress_t progress = {count_busy, count_show};
	card(false);
	CHECK_EQ(p.n_images, 0);
	make("NEW1", FLOPPY, &progress);
	CHECK_EQ(busy_calls, 360 / 4);
	CHECK(shown > 50 && shown <= 101);
	CHECK(p.message && strcmp(p.message, "Made NEW1, a blank 360 KB floppy") == 0);
	CHECK_EQ(drives_image_format("NEW1"), FLOPPY);
	CHECK_EQ(p.n_images, 1);
	CHECK_EQ(p.disk, 0);

	// Refused: a name taken, the scratch buffer in use, a full card.
	static const drivepanel_progress_t quiet = {NULL, NULL};
	make("NEW1", FLOPPY, &quiet);
	CHECK(p.message && strcmp(p.message, "Not made: NEW1 is taken") == 0);
	uint8_t *held = scratch_acquire();
	make("NEW2", FLOPPY, &quiet);
	CHECK(p.message && strcmp(p.message, "Not made: busy") == 0);
	scratch_release(held);
	for (unsigned i = 0; i < 7; ++i) {
		char name[8];
		snprintf(name, sizeof name, "H%u", i);
		make(name, HARD, &quiet);
	}
	CHECK(p.message && strcmp(p.message, "Not made: H6 could not be written (card full?)") == 0);
	CHECK_EQ(drives_image_format("H6"), DRIVES_NONE); // and nothing left of it
	CHECK_EQ(p.n_images, 7);
}

// DMK images: what their headers say, their write protection, and the
// disks made.
static void test_dmk(void) {
	static const drives_geometry_t geometry[] = {
		DRIVES_DMK_GEOMETRY("40 tracks, 1 side", "40x1", 40, 1),
		DRIVES_DMK_GEOMETRY("80 tracks, 2 sides", "80x2", 80, 2),
	};
	static const drives_slot_t dmk_slots[] = {{"0", DRIVES_TAKES_DMK, .unit = 0}, {"1", DRIVES_TAKES_DMK, .unit = 1},
		{"2", DRIVES_TAKES_DMK, .unit = 2}};
	static const drives_config_t dmks = {.dir = "/TRS80", .ext = "DMK", .drives = 3, .formats = 2, .dmk = true,
		.geometry = geometry, .slots = dmk_slots};
	static const drivepanel_progress_t quiet = {NULL, NULL};
	card(false);
	CHECK(!drives_can_protect()); // flat images have none
	drives_init(&dmks);
	CHECK(drives_can_protect());
	drivepanel_open(&p, &program);
	strcpy(p.name, "WORK");
	p.new_format = 2;
	drivepanel_run(&p, DRIVEPANEL_CREATE_DISK, &quiet);
	CHECK(p.message && strcmp(p.message, "Made WORK, a blank disk of 80 tracks, 2 sides") == 0);
	CHECK_EQ(drives_mount(0, "WORK"), DRIVES_OK);
	drivepanel_open(&p, &program);
	CHECK(!(p.formats[p.disk] & DRIVES_PROTECTED));
	drivepanel_run(&p, DRIVEPANEL_PROTECT_DISK, &quiet);
	CHECK(p.message && strcmp(p.message, "WORK is write protected") == 0);
	CHECK(p.formats[p.disk] & DRIVES_PROTECTED);
	drivepanel_run(&p, DRIVEPANEL_PROTECT_DISK, &quiet);
	CHECK(p.message && strcmp(p.message, "WORK can be written to") == 0);
	CHECK(!(p.formats[p.disk] & DRIVES_PROTECTED));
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
