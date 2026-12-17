// The Z80 machine end to end: a FAT32 volume (in RAM), the embedded disk
// images installed on it, CP/M 2.2 booted from them.

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include "cpmboot.h"
#include "cpmdisks.h"
#include "datetime.h"
#include "diskcard.h"
#include "diskimg.h"
#include "diskio_ram.h"
#include "drivepanel.h"
#include "ff.h"
#include "font.h"
#include "fwpanel.h"
#include "lz.h"
#include "machine.h"
#include "machine_host.h"
#include "palette.h"
#include "xfer.h"
#include "scratch.h"
#include "setup.h"
#include "term.h"
#include "test.h"
#include "test_helpers.h"

#define VOLUME_SECTORS (64u * 1024 * 1024 / 512) // FAT32 needs 65525+ clusters

static FATFS fs;
static uint8_t window[LZ_WORK] __attribute__((aligned(4)));

static bool fat_file_exists(const char *path) {
	FILINFO info;
	return f_stat(path, &info) == FR_OK;
}

static void test_fat32_volume(void) {
	diskio_ram_init(VOLUME_SECTORS);
	static uint8_t work[4096];
	const MKFS_PARM opt = {.fmt = FM_FAT32, .au_size = 512};
	CHECK_EQ(f_mkfs("", &opt, work, sizeof work), FR_OK);
	CHECK_EQ(f_mount(&fs, "", 1), FR_OK);
	CHECK_EQ(fs.fs_type, FS_FAT32);
}

static void write_file(const char *path, const char *text);

// ---- fixtures (bd 55t): each test starts from one of these, never from
// what an earlier test left, so any test passes alone (TEST_ONLY==name) ----

// Nothing open or mounted, no stick, a new machine on the SRAM banks, the
// host's settings as at the start.
static void let_go(void) {
	drives_unmount_all();
	xfer_reset();
	f_unmount("1:");
	diskio_ram_free_drive(1);
	f_unmount("");
	machine_set_banks(NULL, 0);
	machine_init(&host_platform); // a machine with them, reset
	host_reset();
}

// An empty FAT32 card, mounted.
static void blank_card(void) {
	let_go();
	diskio_ram_init(VOLUME_SECTORS);
	static uint8_t work[4096];
	const MKFS_PARM opt = {.fmt = FM_FAT32, .au_size = 512};
	CHECK_EQ(f_mkfs("", &opt, work, sizeof work), FR_OK);
	CHECK_EQ(f_mount(&fs, "", 1), FR_OK);
}

// The card with every built-in image installed (as test_install leaves
// it), mounted, no drives: made once, then copied back each time.
static void card(void) {
	static bool saved;
	if (!saved) {
		blank_card();
		for (unsigned i = 0; i < diskimg_count; ++i) {
			CHECK_EQ(diskimg_install(&diskimg_list[i], false, window, NULL, NULL), DISKIMG_WRITTEN);
		}
		diskio_ram_save(0);
		saved = true;
		return;
	}
	let_go();
	diskio_ram_restore(0);
	CHECK_EQ(f_mount(&fs, "", 1), FR_OK);
}

// The card, CPM22 on A: and Z80TESTS on B:.
static void cpm22_mounted(void) {
	card();
	CHECK_EQ(drives_mount(0, "CPM22"), DRIVES_OK);
	CHECK_EQ(drives_mount(1, "Z80TESTS"), DRIVES_OK);
}

// ... and CP/M 2.2 booted to its prompt.
static void cpm22_booted(void) {
	cpm22_mounted();
	machine_init(&host_platform);
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
}

// Progress callbacks seen: how many, and the last one.
static struct {
	unsigned calls;
	uint32_t done, total;
} progress_seen;

static void progress(void *ctx, uint32_t done, uint32_t total) {
	CHECK(ctx == &progress_seen);
	CHECK(done > progress_seen.done || !progress_seen.calls);
	++progress_seen.calls;
	progress_seen.done = done;
	progress_seen.total = total;
}

static void test_install(void) {
	blank_card();
	for (unsigned i = 0; i < diskimg_count; ++i) {
		memset(&progress_seen, 0, sizeof progress_seen);
		CHECK_EQ(diskimg_install(&diskimg_list[i], false, window, progress, &progress_seen), DISKIMG_WRITTEN);
		CHECK(progress_seen.calls > 0);
		CHECK_EQ(progress_seen.done, diskimg_list[i].size);
		CHECK_EQ(progress_seen.total, diskimg_list[i].size);
	}
	CHECK(fat_file_exists("/DISKS80/CPM22.DSK"));
	// Installed already: left alone unless asked.
	CHECK_EQ(diskimg_install(diskimg_find("CPM22"), false, window, NULL, NULL), DISKIMG_EXISTS);
	CHECK_EQ(diskimg_install(diskimg_find("EMPTY"), true, window, NULL, NULL), DISKIMG_WRITTEN);
}

static void test_mount(void) {
	card();
	CHECK_EQ(drives_mount(0, "cpm22"), DRIVES_OK);
	CHECK_EQ(drives_mount(1, "Z80TESTS"), DRIVES_OK);
	CHECK_EQ(drives_mount(2, "CPM22"), DRIVES_IN_USE);
	CHECK_EQ(drives_mount(2, "NOSUCH"), DRIVES_NOT_FOUND);
	CHECK_EQ(drives_mount(2, "bad.name"), DRIVES_NOT_FOUND);
	CHECK(strcmp(drives_name(0), "CPM22") == 0);
	CHECK(drives_name(3) == NULL);

	// Not an image: wrong size.
	FIL f;
	UINT n;
	CHECK_EQ(f_open(&f, "/DISKS80/SHORT.DSK", FA_WRITE | FA_CREATE_ALWAYS), FR_OK);
	CHECK_EQ(f_write(&f, "x", 1, &n), FR_OK);
	f_close(&f);
	CHECK_EQ(drives_mount(3, "SHORT"), DRIVES_BAD_IMAGE);

	uint8_t buf[DRIVES_SECTOR];
	drives_activity();
	CHECK_EQ(drives_read(3, 0, 1, buf), 2);  // no disk
	CHECK_EQ(drives_read(0, 77, 1, buf), 8); // track out of range
	CHECK_EQ(drives_read(0, 0, 27, buf), 9); // sector out of range
	CHECK_EQ(drives_activity(), 0); // only real accesses light up
	CHECK_EQ(drives_read(0, 0, 1, buf), 0);
	CHECK_EQ(drives_read(1, 2, 1, buf), 0);
	CHECK_EQ(drives_activity(), 0x03);
	CHECK_EQ(drives_activity(), 0);
}

static void test_boot_cpm22(void) {
	cpm22_mounted();
	clear_screen();
	machine_init(&host_platform);
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, "62K CP/M 2.2, 8 drives") != NULL);

	CHECK(type("DIR\r"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, "PIP") != NULL);

	CHECK(type("DIR B:\r"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, "CPUTEST") != NULL);
}

// A file saved from CP/M is on the image after a flush, a remount and a
// cold boot.
static void test_write_persists(void) {
	cpm22_booted();
	clear_screen();
	CHECK(type("SAVE 2 HELLO.COM\r"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(drives_flush());
	drives_unmount_all();
	CHECK_EQ(drives_mount(0, "CPM22"), DRIVES_OK);
	CHECK_EQ(drives_mount(1, "Z80TESTS"), DRIVES_OK);

	clear_screen();
	machine_reset();
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(type("DIR HELLO.COM\r"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, "HELLO") != NULL);
	CHECK(strstr(screen, "NO FILE") == NULL);
}

// The hard disk formats: blank images made by drives_create, mounted on E
// and F, seen by CP/M with their capacities (STAT), written to; an empty
// drive is a select error.
static void test_hard_disks(void) {
	cpm22_booted();
	memset(&progress_seen, 0, sizeof progress_seen);
	CHECK_EQ(drives_create("HD8", DRIVES_HD8, window, sizeof window, progress, &progress_seen), DRIVES_OK);
	CHECK_EQ(progress_seen.calls, (drives_geometry(DRIVES_HD8)->size + sizeof window - 1) / sizeof window);
	CHECK_EQ(progress_seen.done, drives_geometry(DRIVES_HD8)->size);
	FIL f;
	uint8_t last[DRIVES_SECTOR];
	UINT n;
	CHECK_EQ(f_open(&f, "/DISKS80/HD8.DSK", FA_READ), FR_OK);
	CHECK_EQ(f_size(&f), drives_geometry(DRIVES_HD8)->size);
	CHECK_EQ(f_lseek(&f, f_size(&f) - sizeof last), FR_OK);
	CHECK_EQ(f_read(&f, last, sizeof last, &n), FR_OK);
	CHECK(last[0] == 0xe5 && last[sizeof last - 1] == 0xe5);
	f_close(&f);
	CHECK_EQ(drives_create("HD4", DRIVES_HD4, window, sizeof window, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_create("HD8", DRIVES_HD4, window, sizeof window, NULL, NULL), DRIVES_EXISTS);
	CHECK_EQ(drives_mount(4, "HD8"), DRIVES_OK);
	CHECK_EQ(drives_mount(5, "HD4"), DRIVES_OK);
	CHECK_EQ(drives_format(4), DRIVES_HD8);
	CHECK_EQ(drives_format(5), DRIVES_HD4);
	CHECK_EQ(drives_format(0), DRIVES_FLOPPY);

	uint8_t buf[DRIVES_SECTOR];
	CHECK_EQ(drives_read(4, 255, 255, buf), 0); // the last sector
	CHECK_EQ(buf[0], 0xe5);
	CHECK_EQ(drives_read(4, 0, 256, buf), 9);
	CHECK_EQ(drives_read(5, 254, 128, buf), 0);
	CHECK_EQ(drives_read(5, 255, 1, buf), 8);

	clear_screen();
	CHECK(type("\x03")); // ^C: warm boot, so CP/M sees the new drives
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(type("STAT E:DSK:\r"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, "8160: Kilobyte Drive  Capacity") != NULL);
	CHECK(strstr(screen, "1024: 32  Byte Directory Entries") != NULL);
	clear_screen();
	CHECK(type("STAT F:DSK:\r"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, "4080: Kilobyte Drive  Capacity") != NULL);

	// Files on both, read back.
	clear_screen();
	CHECK(type("PIP E:=A:*.COM\r"));
	CHECK_EQ(run_until("A>", 30), MACHINE_RUNNING);
	CHECK(type("PIP F:=E:PIP.COM[V]\r"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(type("DIR F:\r"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, "F: PIP      COM") != NULL);
	CHECK(strstr(screen, "VERIFY ERROR") == NULL);
	clear_screen();
	CHECK(type("STAT E:*.*\r"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, "STAT.COM") != NULL);

	// G: has no disk: BDOS reports a select error and waits for a key.
	clear_screen();
	CHECK(type("DIR G:\r"));
	CHECK_EQ(run_until("Bdos Err On G: Select", 10), MACHINE_RUNNING);
	CHECK(type("x"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
}

static drivepanel_action_t panel_keys(drivepanel_t *p, const char *keys) {
	drivepanel_action_t last = DRIVEPANEL_NONE;
	for (; *keys; ++keys) {
		drivepanel_action_t a = drivepanel_input(p, (uint8_t)*keys, 0);
		if (a != DRIVEPANEL_NONE) {
			last = a;
		}
	}
	return last;
}

// SET-UP's Drives panel: shows the mounts, steps through the images
// (skipping those on other drives), mounts the choices and saves them.
static void test_drive_panel(void) {
	// As test_hard_disks and test_mount leave the drives: HD8 on E:, HD4 on
	// F:, and SHORT, not an image, on the card.
	cpm22_mounted();
	CHECK_EQ(drives_create("HD8", DRIVES_HD8, window, sizeof window, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_create("HD4", DRIVES_HD4, window, sizeof window, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_mount(4, "HD8"), DRIVES_OK);
	CHECK_EQ(drives_mount(5, "HD4"), DRIVES_OK);
	write_file("/DISKS80/SHORT.DSK", "x");
	static drivepanel_t p;
	drivepanel_open(&p, &cpm_drivepanel);
	// On the card: CPM22 CPM31 CPM32 CPM3GEN EMPTY F83 HD4 HD8 MPM1 MPM2
	// SHORT WS4 Z80TESTS (sorted).
	CHECK_EQ(p.n_images, 13);
	CHECK(strcmp(p.images[p.choice[0]], "CPM22") == 0);
	CHECK(strcmp(p.images[p.choice[4]], "HD8") == 0);
	CHECK_EQ(p.choice[2], -1);

	screen_t s;
	screen_init(&s, 80, 0x3f, 0);
	drivepanel_draw(&p, &s, 0, 0x3f, 0, 0x0c);
	CHECK_EQ(screen_glyph(&s, 0, 0), GLYPH_DEC_GRAPHICS('l')); // in a box
	char row[81] = "";
	for (unsigned c = 0; c < 80; ++c) {
		row[c] = (char)screen_glyph(&s, c, 6); // under the title and the Set row
	}
	CHECK(strstr(row, "E:") && strstr(row, "HD8") && strstr(row, "8 MB disk"));

	// C: none -> CPM22 is on A, CPM31 is free: the first step takes it.
	CHECK_EQ(panel_keys(&p, "\x1b[B\x1b[B"), DRIVEPANEL_REDRAW);
	CHECK_EQ(p.drive, 2);
	CHECK_EQ(panel_keys(&p, " "), DRIVEPANEL_REDRAW);
	CHECK(p.choice[2] >= 0 && strcmp(p.images[p.choice[2]], "CPM31") == 0);
	// B: Z80TESTS -> back one: WS4, then SHORT, MPM2, MPM1; back again
	// skips HD8 (E) and HD4 (F): F83, then EMPTY. Forward six times:
	// Z80TESTS.
	CHECK_EQ(panel_keys(&p, "\x1b[A\x1b[D"), DRIVEPANEL_REDRAW);
	CHECK(strcmp(p.images[p.choice[1]], "WS4") == 0);
	CHECK_EQ(panel_keys(&p, "\x1b[D"), DRIVEPANEL_REDRAW);
	CHECK(strcmp(p.images[p.choice[1]], "SHORT") == 0);
	CHECK_EQ(panel_keys(&p, "\x1b[D\x1b[D"), DRIVEPANEL_REDRAW);
	CHECK(p.choice[1] >= 0 && strcmp(p.images[p.choice[1]], "MPM1") == 0);
	CHECK_EQ(panel_keys(&p, "\x1b[D"), DRIVEPANEL_REDRAW);
	CHECK(p.choice[1] >= 0 && strcmp(p.images[p.choice[1]], "F83") == 0);
	CHECK_EQ(panel_keys(&p, "\x1b[D"), DRIVEPANEL_REDRAW);
	CHECK(p.choice[1] >= 0 && strcmp(p.images[p.choice[1]], "EMPTY") == 0);
	CHECK_EQ(panel_keys(&p, "\x1b[C\x1b[C\x1b[C\x1b[C\x1b[C\x1b[C"), DRIVEPANEL_REDRAW);
	CHECK(p.choice[1] >= 0 && strcmp(p.images[p.choice[1]], "Z80TESTS") == 0);

	CHECK_EQ(panel_keys(&p, "\r"), DRIVEPANEL_APPLY);
	bool failed;
	CHECK_EQ(drivepanel_apply(&p, &failed), 1);
	CHECK(!failed);
	CHECK(strcmp(drives_name(2), "CPM31") == 0);

	// Saved: a reload gives the same.
	CHECK(drives_load_config());
	CHECK(strcmp(drives_name(2), "CPM31") == 0);
	CHECK(strcmp(drives_name(4), "HD8") == 0);

	// A bad image fails to mount.
	drivepanel_open(&p, &cpm_drivepanel);
	p.drive = 7;
	p.choice[7] = 10; // SHORT
	CHECK_EQ(drivepanel_apply(&p, &failed), 1);
	CHECK(failed);
	CHECK(drives_name(7) == NULL);

	// Escape goes back.
	drivepanel_open(&p, &cpm_drivepanel);
	CHECK_EQ(panel_keys(&p, "\x1b"), DRIVEPANEL_NONE);
	CHECK_EQ(drivepanel_tick(&p, DRIVEPANEL_ESC_TIMEOUT_MS), DRIVEPANEL_CANCEL);
}

static bool panel_row_has(const drivepanel_t *p, unsigned row, const char *text) {
	static screen_t s;
	screen_init(&s, 80, 0x3f, 0);
	drivepanel_draw(p, &s, 0, 0x3f, 0, 0x0c);
	char line[81] = "";
	for (unsigned c = 0; c < 80; ++c) {
		line[c] = (char)screen_glyph(&s, c, row);
	}
	bool found = strstr(line, text) != NULL;
	if (!found) {
		fprintf(stderr, "row %u: no \"%s\" in \"%s\"\n", row, text, line);
	}
	return found;
}

static void write_file(const char *path, const char *text);

// Named drive sets in the Drives panel (bd f8w.6): saved from the drives,
// picked on the Set row, removed; files in /DISKS80/SETS as DRIVES.CFG.
static void test_drive_sets(void) {
	cpm22_mounted();
	static drivepanel_t p;
	char before[DRIVES][DRIVES_NAME_MAX + 1];
	for (unsigned d = 0; d < DRIVES; ++d) {
		strcpy(before[d], drives_name(d) ? drives_name(d) : "");
	}
	drivepanel_open(&p, &cpm_drivepanel);
	CHECK_EQ(p.n_sets, 0);
	CHECK(panel_row_has(&p, 1, "no sets on the card yet"));
	CHECK_EQ(panel_keys(&p, "\x1b[A"), DRIVEPANEL_REDRAW); // up from A: to the Set row
	CHECK(p.on_set);
	CHECK_EQ(panel_keys(&p, "\x1b[C"), DRIVEPANEL_REDRAW);
	CHECK(p.message && strstr(p.message, "No sets"));

	// S: the drives as a set, its name typed (lower case taken as upper).
	CHECK_EQ(panel_keys(&p, "s"), DRIVEPANEL_REDRAW);
	CHECK_EQ(p.prompt, DRIVEPANEL_PROMPT_NAME);
	CHECK_EQ(panel_keys(&p, "my-2.2x\x7f"), DRIVEPANEL_REDRAW); // - and . are not taken
	CHECK(strcmp(p.name, "MY22") == 0);
	CHECK(panel_row_has(&p, DRIVEPANEL_ROWS - 4, "Save these drives as set: MY22_"));
	CHECK_EQ(panel_keys(&p, "\r"), DRIVEPANEL_SAVE_SET);
	drivepanel_save_set(&p);
	CHECK(p.message && strcmp(p.message, "Saved set MY22") == 0);
	CHECK_EQ(p.n_sets, 1);
	CHECK_EQ(p.set, 0);
	CHECK(panel_row_has(&p, 1, "MY22"));
	char images[DRIVES][DRIVES_NAME_MAX + 1];
	CHECK(drives_set_read("MY22", images));
	for (unsigned d = 0; d < DRIVES; ++d) {
		CHECK(strcmp(images[d], before[d]) == 0);
	}

	// One written on a PC: any order, lower case, blanks, an image that is
	// not on the card.
	write_file("/DISKS80/SETS/OTHER.SET", "b = cpm32\nA=CPM31\r\nC=NOSUCH\r\nH=\r\n");
	drivepanel_open(&p, &cpm_drivepanel);
	CHECK_EQ(p.n_sets, 2);
	CHECK(strcmp(p.sets[1], "OTHER") == 0);
	CHECK_EQ(p.set, 0); // the drives are MY22
	CHECK_EQ(panel_keys(&p, "\x1b[A "), DRIVEPANEL_REDRAW); // Space steps too
	CHECK_EQ(p.set, 1);
	CHECK(strcmp(p.images[p.choice[0]], "CPM31") == 0);
	CHECK(strcmp(p.images[p.choice[1]], "CPM32") == 0);
	for (unsigned d = 2; d < DRIVES; ++d) {
		CHECK_EQ(p.choice[d], -1);
	}
	CHECK(p.message && strcmp(p.message, "1 of OTHER's disks is not on the card") == 0);
	// Changing a drive leaves the set.
	CHECK_EQ(panel_keys(&p, "\x1b[B\x1b[B\x1b[B "), DRIVEPANEL_REDRAW);
	CHECK_EQ(p.set, -1);
	CHECK(panel_row_has(&p, 1, "the drives below are no set"));
	CHECK_EQ(panel_keys(&p, "\x1b[D"), DRIVEPANEL_REDRAW);
	CHECK_EQ(p.set, 1);
	CHECK_EQ(panel_keys(&p, "\r"), DRIVEPANEL_APPLY);
	bool failed;
	CHECK(drivepanel_apply(&p, &failed) > 0);
	CHECK(!failed);
	CHECK(strcmp(drives_name(0), "CPM31") == 0);
	CHECK(drives_name(2) == NULL);
	drivepanel_open(&p, &cpm_drivepanel);
	CHECK_EQ(p.set, 1); // as mounted

	// R asks first; only Y removes. Delete (ESC [ 3 ~) asks too.
	CHECK_EQ(panel_keys(&p, "r"), DRIVEPANEL_REDRAW);
	CHECK_EQ(p.prompt, DRIVEPANEL_PROMPT_REMOVE);
	CHECK(panel_row_has(&p, DRIVEPANEL_ROWS - 4, "Remove set OTHER from the card? (Y/N)"));
	CHECK_EQ(panel_keys(&p, "n"), DRIVEPANEL_REDRAW);
	CHECK_EQ(p.prompt, DRIVEPANEL_PROMPT_NONE);
	CHECK_EQ(panel_keys(&p, "\x1b[3~"), DRIVEPANEL_REDRAW);
	CHECK_EQ(p.prompt, DRIVEPANEL_PROMPT_REMOVE);
	CHECK_EQ(panel_keys(&p, "Y"), DRIVEPANEL_REMOVE_SET);
	drivepanel_remove_set(&p);
	CHECK(p.message && strcmp(p.message, "Removed set OTHER") == 0);
	CHECK_EQ(p.n_sets, 1);
	CHECK_EQ(p.set, -1);
	CHECK(!fat_file_exists("/DISKS80/SETS/OTHER.SET"));
	CHECK_EQ(panel_keys(&p, "r"), DRIVEPANEL_REDRAW); // no set shown
	CHECK_EQ(p.prompt, DRIVEPANEL_PROMPT_NONE);

	// A name is needed; Escape closes the prompt, not the panel.
	CHECK_EQ(panel_keys(&p, "S\r"), DRIVEPANEL_REDRAW);
	CHECK_EQ(p.prompt, DRIVEPANEL_PROMPT_NAME);
	CHECK(p.message && strstr(p.message, "1-8 letters and digits"));
	CHECK_EQ(panel_keys(&p, "\x1b"), DRIVEPANEL_REDRAW); // the message goes
	CHECK_EQ(drivepanel_tick(&p, DRIVEPANEL_ESC_TIMEOUT_MS), DRIVEPANEL_REDRAW);
	CHECK_EQ(p.prompt, DRIVEPANEL_PROMPT_NONE);
	// Saving over a set replaces it.
	CHECK_EQ(panel_keys(&p, "Smy22\r"), DRIVEPANEL_SAVE_SET);
	drivepanel_save_set(&p);
	CHECK(p.message && strcmp(p.message, "Saved set MY22 (replaced)") == 0);
	CHECK(drives_set_read("MY22", images));
	CHECK(strcmp(images[0], "CPM31") == 0);
	CHECK(!drives_set_name_ok("my22") && !drives_set_name_ok("TOOLONGNM") && !drives_set_name_ok(""));

	// Back as it was.
	CHECK(drives_set_remove("MY22"));
	drives_unmount_all();
	for (unsigned d = 0; d < DRIVES; ++d) {
		if (before[d][0]) {
			CHECK_EQ(drives_mount(d, before[d]), DRIVES_OK);
		}
	}
	drives_save_config();
}

static void test_benchmark(void) {
	cpm22_booted();
	uint32_t khz = machine_benchmark_khz(200);
	printf("     host Z80 speed: %u.%02u MHz\n", (unsigned)(khz / 1000), (unsigned)(khz % 1000 / 10));
	CHECK(khz > 1000);
	// The machine carries on where it was.
	clear_screen();
	CHECK(type("DIR\r"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, "PIP") != NULL);
}

// Code at 8000H on a bare machine, at a speed (kHz, 0: free running) for ms.
static void run_code(const uint8_t *code, size_t n, unsigned khz, unsigned ms) {
	extern uint8_t bnk0[65536];
	machine_init(&host_platform);
	memcpy(bnk0 + 0x8000, code, n);
	static const uint8_t jump[] = {0xc3, 0x00, 0x80}; // JP 8000H over the boot ROM
	memcpy(bnk0 + 0xff00, jump, sizeof jump);
	memset(bnk0 + 0x9000, 0, 16);
	machine_set_speed(khz);
	machine_speed_khz();
	CHECK_EQ(run_ms(ms), MACHINE_RUNNING);
}

// Set speeds (bd c0e.7): the CPU gets through the cycles of its speed (a
// loop counted in T-states), and the status line's figure says so; it is
// kept over a reset and a power-on.
static void test_speed(void) {
	extern uint8_t bnk0[65536];
	card();
	// LD HL,0; LD DE,0; loop: INC HL; LD A,H; OR L; JP NZ,loop (24 T);
	// INC DE; LD (9000H),DE; JP loop
	static const uint8_t code[] = {0x21, 0, 0, 0x11, 0, 0, 0x23, 0x7c, 0xb5, 0xc2, 0x06, 0x80, 0x13, 0xed, 0x53,
		0x00, 0x90, 0xc3, 0x06, 0x80};
	static const unsigned mhz[] = {2, 4, 15};
	for (unsigned i = 0; i < 3; ++i) {
		run_code(code, sizeof code, mhz[i] * 1000, 1000);
		uint32_t khz = machine_speed_khz();
		unsigned rounds = bnk0[0x9000] | bnk0[0x9001] << 8; // of 65536 x 24 T
		// No test of the lower bound but a loose one: a loaded host drops time.
		unsigned most = mhz[i] * 1000000u / (65536 * 24) + 1;
		CHECK(rounds >= most / 2 && rounds <= most);
		CHECK(khz > mhz[i] * 500 && khz < mhz[i] * 1020);
		machine_reset();
		CHECK_EQ(run_ms(100), MACHINE_RUNNING);
		// Behind after a loaded host's pause, the runner catches up 20 ms at
		// most: up to a fifth more over these 100 ms.
		CHECK(machine_speed_khz() < mhz[i] * 1250);
	}
	machine_set_speed(0);
	// CP/M works at a set speed, and the benchmark still measures the host.
	machine_set_speed(4000);
	cpm22_booted();
	clear_screen();
	CHECK(type("DIR\r"));
	CHECK_EQ(run_until("A>", 20), MACHINE_RUNNING);
	CHECK(strstr(screen, "PIP") != NULL);
	CHECK(machine_benchmark_khz(100) > 4200);
	machine_speed_khz();
	run_ms(200);
	CHECK(machine_speed_khz() < 4200);
	machine_set_speed(0);
}

// The terminal's start in CP/M mode: the settings' speed, then the status
// line asks for the CPU's before machine_init. Must be main's first test:
// later ones have a machine.
static void test_before_init(void) {
	machine_set_speed(4000);
	CHECK_EQ(machine_speed_khz(), 0);
	machine_set_speed(0);
	CHECK_EQ(machine_speed_khz(), 0);
}

// The 60 Hz timer (port 67) with EI, HALT loops: as many HALTs end as ticks
// come (PC past the HALT when its interrupt is taken), free running and at
// a set speed; the timer off, the CPU stays in HALT.
static void test_timer(void) {
	extern uint8_t bnk0[65536];
	card();
	// 8000: DI; LD SP,8F00H; IM 1; LD A,1; OUT (67),A; LD HL,0
	// loop: EI; HALT; INC HL; LD (9000H),HL; JP loop
	static const uint8_t code[] = {0xf3, 0x31, 0x00, 0x8f, 0xed, 0x56, 0x3e, 0x01, 0xd3, 0x43, 0x21, 0, 0, 0xfb, 0x76,
		0x23, 0x22, 0x00, 0x90, 0xc3, 0x0d, 0x80};
	static const unsigned khz[] = {0, 2000, 15000};
	for (unsigned i = 0; i < 3; ++i) {
		run_code(code, sizeof code, khz[i], 0);
		// 0038: PUSH AF; PUSH HL; LD HL,(9002H); INC HL; LD (9002H),HL; POP HL; POP AF; EI; RET
		static const uint8_t handler[] = {0xf5, 0xe5, 0x2a, 0x02, 0x90, 0x23, 0x22, 0x02, 0x90, 0xe1, 0xf1, 0xfb, 0xc9};
		memcpy(bnk0 + 0x38, handler, sizeof handler);
		CHECK_EQ(run_ms(1000), MACHINE_RUNNING);
		unsigned halts = bnk0[0x9000] | bnk0[0x9001] << 8, ticks = bnk0[0x9002] | bnk0[0x9003] << 8;
		CHECK(ticks >= 30 && ticks <= 61); // 60, fewer on a loaded host
		CHECK(halts == ticks || halts + 1 == ticks);
	}
	machine_set_speed(0);
}

// WORMS (src/machine/cpm/worms.asm) on the CPM22 disk: color worms, the options,
// the screen size from a cursor position report, any key back to CP/M.
static void test_worms(void) {
	cpm22_booted();
	// No size report from this console: 24 x 80; a worm per color.
	clear_screen();
	CHECK(type("WORMS -D 0 -N 2\r"));
	CHECK_EQ(run_until("\x1b[92m", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, "\x1b[?25l") != NULL);
	CHECK(strstr(screen, "\x1b[91m") != NULL);
	CHECK(strstr(screen, "\x1b[24;1H") != NULL); // they start bottom left
	CHECK(type("x"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, "\x1b[?25h") != NULL);

	clear_screen();
	CHECK(type("WORMS -X\r"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, "Usage: WORMS") != NULL);

	// Monochrome: no color codes.
	clear_screen();
	CHECK(type("WORMS -D0 -M\r"));
	CHECK_EQ(run_until("\x1b[23;", 10), MACHINE_RUNNING);
	run_ms(20);
	for (char sgr[] = "\x1b[91m"; sgr[3] <= '6'; ++sgr[3]) {
		CHECK(strstr(screen, sgr) == NULL);
	}
	CHECK(type("x"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);

	// -C: 256-color rainbows, each worm from its own place on the wheel
	// (worm 0 from red, worm 1 seven steps on), stepping on per head.
	clear_screen();
	CHECK(type("WORMS -D 0 -N 2 -C\r"));
	CHECK_EQ(run_until("\x1b[38;5;154m", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, "\x1b[38;5;202m") != NULL);
	run_ms(20);
	CHECK(strstr(screen, "\x1b[38;5;208m") != NULL);
	CHECK(strstr(screen, "\x1b[91m") == NULL);
	CHECK(type("x"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	clear_screen();
	CHECK(type("WORMS -D0 -C -M\r")); // -M still wins
	CHECK_EQ(run_until("\x1b[23;", 10), MACHINE_RUNNING);
	run_ms(20);
	CHECK(strstr(screen, "38;5;") == NULL);
	CHECK(type("x"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);

	// A terminal answering 24 x 132: the field fills 132 columns.
	clear_screen();
	host_cpr_reply = "\x1b[24;132R";
	CHECK(type("WORMS -D 0 -F\r"));
	CHECK_EQ(run_until("\x1b[24;1H", 10), MACHINE_RUNNING);
	host_cpr_reply = NULL;
	char row[133];
	memset(row, '.', 132);
	row[132] = '\0';
	CHECK(strstr(screen, row) != NULL);
	CHECK(type("x"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
}

static void test_bye_halts(void) {
	cpm22_booted();
	clear_screen();
	CHECK(type("BYE\r"));
	CHECK_EQ(run_until("never", 10), MACHINE_STOPPED);
	CHECK(strcmp(machine_stop_reason(), "System halted") == 0);
}

static void test_no_disk_boot_rom(void) {
	cpm22_mounted();
	machine_init(&host_platform);
	// Drive A empty: the boot ROM reads "no disk" and jumps to 0, where the
	// noise is: whatever happens, the machine must not crash the host.
	drives_unmount_all();
	clear_screen();
	machine_reset();
	for (int i = 0; i < 20 && machine_run(1000) == MACHINE_RUNNING; ++i) {
	}
	CHECK(1);
}

static void console_text(const char *text) {
	while (*text) {
		host_platform.console_out((uint8_t)*text++);
	}
}

static const char *card_info(void) {
	return "RAM, 64 MB";
}

static unsigned busies; // the hang check fed during long writes (bd fhu.3)

static void busy(void) {
	++busies;
}

// The firmware update's platform side, stubbed: the file's first byte says
// whether it checks ('G'ood) and stages ('S' too).
static unsigned stages, commits;

static char firmware_first(const char *path) {
	FIL f;
	char c = 0;
	UINT got;
	if (f_open(&f, path, FA_READ) == FR_OK) {
		f_read(&f, &c, 1, &got);
		f_close(&f);
	}
	return c;
}

static const firmware_id_t running_id = {.flags = FIRMWARE_ID_UPDATES, .name = "dvi_terminal", .version = "v0.20.0",
	.board = "pico2-dvi-sock"};
static firmware_id_t file_id; // what firmware_check finds

static bool firmware_check(const char *path, firmware_id_t *id, char *info, size_t n) {
	*id = file_id;
	bool ok = firmware_first(path) == 'G' || firmware_first(path) == 'S';
	snprintf(info, n, "%s", ok ? "test firmware" : "not a UF2 file");
	return ok;
}

static bool firmware_stage(const char *path, void (*progress)(void *, uint32_t, uint32_t), void *ctx, char *info,
	size_t n) {
	++stages;
	for (uint32_t done = 0; done <= 128 * 1024; done += 512) {
		progress(ctx, done, 128 * 1024);
	}
	bool ok = firmware_first(path) == 'S';
	snprintf(info, n, "%s", ok ? "" : "flash verify failed");
	return ok;
}

static void firmware_commit(void) {
	++commits;
}

// The start screen's own screen.
static screen_t boot_screen;

static bool hardware(unsigned i, char name[HWLIST_NAME_MAX + 1], char text[HWLIST_TEXT_MAX]) {
	switch (i) {
	case 0:
		strcpy(name, "Board");
		strcpy(text, "the host");
		return true;
	case 1:
		strcpy(name, "SD card");
		diskcard_found(text, HWLIST_TEXT_MAX);
		return true;
	case 2:
		strcpy(name, "Disk drives");
		drivepanel_drives_text(text, HWLIST_TEXT_MAX);
		return true;
	default:
		return false;
	}
}

static cpmboot_config_t boot_config = {.screen = &boot_screen, .title = "The terminal", .hardware = hardware,
	.card_info = card_info, .card_pins = "GP4-7", .write = console_text};

static void start_screen(uint32_t now_ms) {
	screen_init(&boot_screen, 80, PALETTE_TEXT, PALETTE_BACKGROUND);
	cpmboot_init(&boot_config, now_ms);
}

// want in a row of it.
static bool boot_has(const char *want) {
	for (unsigned r = 0; r < SCREEN_ROWS; ++r) {
		char text[81] = "";
		for (unsigned c = 0; c < 80; ++c) {
			const uint8_t g = screen_glyph(&boot_screen, c, r);
			text[c] = (char)(g ? g : ' ');
		}
		if (strstr(text, want)) {
			return true;
		}
	}
	return false;
}

static void put_fat_file(const char *path, const void *data, unsigned size);

// Every line the console got since clear_screen fits 79 columns (the ADM-3A
// wraps in column 80; bd 9cj). Backspaces (line editing) count back.
static bool lines_fit(void) {
	int col = 0, widest = 0;
	for (size_t i = 0; i < screen_len; ++i) {
		char c = screen[i];
		if (c == '\n' || c == '\r') {
			col = 0;
		} else if (c == '\b') {
			col -= col > 0;
		} else if (++col > widest) {
			widest = col;
		}
	}
	if (widest > 79) {
		fprintf(stderr, "a line of %d columns in:\n%s\n", widest, screen);
	}
	return widest <= 79;
}

// The Drives panel's jobs on the card, as SET-UP runs them.
static drivepanel_t card_panel;
static unsigned shows;

static void card_show(const drivepanel_t *p) {
	(void)p;
	++shows;
}

static const drivepanel_progress_t card_progress = {busy, card_show};

static void panel_install(bool replace) {
	card_panel.replace = replace;
	drivepanel_install(&card_panel, &card_progress);
}

#define CARD_MESSAGE (DRIVEPANEL_ROWS - 4)

// A card with no file system: the start screen points at the Drives panel's F,
// which asks for FORMAT typed out, formats it to suit its size and mounts
// it; anything else typed, or Esc, leaves the card alone (bd c0e.10.5).
static void test_start_format(void) {
	let_go();
	drives_unmount_all();
	f_unmount("");
	diskio_ram_init(VOLUME_SECTORS); // all zeros
	clear_screen();
	machine_init(&host_platform);
	start_screen(0);
	CHECK(boot_has("RAM, 64 MB, no FAT file system on it"));
	CHECK(boot_has("No FAT file system on the card: F12, B: Storage, The card formats it"));
	CHECK(!cpmboot_poll('\r', 0) && !cpmboot_poll(CPMBOOT_NO_KEY, CPMBOOT_WAIT_MS)); // nothing to boot
	CHECK_EQ(screen_len, 0);
	drivepanel_t *p = &card_panel;
	drivepanel_open(p, &cpm_drivepanel);
	CHECK(p->disks_page); // nothing to mount
	CHECK(panel_row_has(p, 1, "No FAT file system on the card: F formats it"));
	CHECK_EQ(panel_keys(p, "i"), DRIVEPANEL_REDRAW); // nothing to write on
	CHECK(panel_row_has(p, CARD_MESSAGE, "No FAT file system on the card"));
	CHECK_EQ(panel_keys(p, "n"), DRIVEPANEL_REDRAW);
	CHECK_EQ(p->prompt, DRIVEPANEL_PROMPT_NONE);

	CHECK_EQ(panel_keys(p, "f"), DRIVEPANEL_REDRAW);
	CHECK(panel_row_has(p, CARD_MESSAGE - 1, "Format the card (RAM, 64 MB, as FAT12/16)?"));
	CHECK_EQ(panel_keys(p, "forma"), DRIVEPANEL_REDRAW);
	CHECK(panel_row_has(p, CARD_MESSAGE, "Type FORMAT and Return: FORMA_  (Esc cancels)"));
	CHECK_EQ(panel_keys(p, "\r"), DRIVEPANEL_REDRAW);
	CHECK(panel_row_has(p, CARD_MESSAGE, "Not formatted"));
	CHECK_EQ(panel_keys(p, "fformat\x1b"), DRIVEPANEL_REDRAW);
	CHECK_EQ(drivepanel_tick(p, DRIVEPANEL_ESC_TIMEOUT_MS), DRIVEPANEL_REDRAW);
	CHECK_EQ(p->prompt, DRIVEPANEL_PROMPT_NONE);

	// The scratch buffer held elsewhere: nothing written.
	uint8_t *held = scratch_acquire();
	CHECK_EQ(panel_keys(p, "fformat\r"), DRIVEPANEL_FORMAT);
	drivepanel_format(p, &card_progress);
	CHECK(panel_row_has(p, CARD_MESSAGE, "Not formatted: busy"));
	CHECK(panel_row_has(p, 1, "No FAT file system"));
	CHECK(!p->restart);
	scratch_release(held);

	shows = 0;
	CHECK_EQ(panel_keys(p, "fformat\r"), DRIVEPANEL_FORMAT);
	drivepanel_format(p, &card_progress);
	CHECK(shows >= 1); // says so before the wait
	CHECK(panel_row_has(p, CARD_MESSAGE, "Formatted: the built-in disks can be installed now"));
	CHECK(panel_row_has(p, 1, "No disks on the card: I installs the built-in ones"));
	cpmboot_show(5000); // SET-UP closes
	CHECK(boot_has("RAM, 64 MB, FAT16"));
	CHECK(boot_has("No disks on the card: F12, B: Storage, The card installs the built-in ones"));

	// Formatted again with disks on it: they are gone, and so is drive A
	// and what ran from it.
	CHECK_EQ(panel_keys(p, "i"), DRIVEPANEL_INSTALL); // none there: no question
	CHECK(!p->replace);
	panel_install(false);
	CHECK(drives_name(0) != NULL);
	cpmboot_show(6000);
	CHECK(boot_has("A: CPM22, B: Z80TESTS") && boot_has("Booting from A: CPM22 in 3 s"));
	cpmboot_end();
	CHECK_EQ(panel_keys(p, "FFORMAT\r"), DRIVEPANEL_FORMAT);
	drivepanel_format(p, &card_progress);
	CHECK(p->restart);
	CHECK(drives_name(0) == NULL);
	CHECK(!fat_file_exists("/DISKS80/CPM22.DSK"));
	clear_screen();
	cpmboot_stopped("The card or its disks changed");
	CHECK(strstr(screen, "*** The card or its disks changed\r\n    No disks on the card: F12, B: Storage, The card") != NULL);
	CHECK(strstr(screen, "F11 resets the machine, F12 is SET-UP\r\n") != NULL);
	CHECK(lines_fit());
}

// No card at the start, and one put in later: it is not there until C looks,
// whatever lists the disks meanwhile (FatFs would mount it by itself, and the
// screen said it had no file system; bd 09z). With a RAM disk too.
static void test_start_late_card(void) {
	let_go();
	drives_unmount_all();
	f_unmount("");
	diskio_ram_init(VOLUME_SECTORS);
	static uint8_t work[4096];
	const MKFS_PARM opt = {.fmt = FM_FAT32, .au_size = 512};
	CHECK_EQ(f_mkfs("", &opt, work, sizeof work), FR_OK);
	diskio_ram_pull(true);
	uint8_t *memory = malloc(drives_geometry(DRIVES_FLOPPY)->size);
	drives_set_ramdisk(memory, DRIVES_FLOPPY);

	machine_init(&host_platform);
	start_screen(0);
	CHECK(boot_has("none found (GP4-7)") && boot_has("No SD card: best put in with the power off"));
	diskio_ram_pull(false);
	CHECK(!cpmboot_poll(CPMBOOT_NO_KEY, HWLIST_REFRESH_MS));
	CHECK(!cpmboot_poll(CPMBOOT_NO_KEY, 2 * HWLIST_REFRESH_MS));
	CHECK(boot_has("none found (GP4-7)") && !boot_has("No FAT file system"));
	drivepanel_open(&card_panel, &cpm_drivepanel);
	CHECK_EQ(diskcard_state(), DISKCARD_NONE);
	CHECK_EQ(diskcard_fs()->fs_type, 0);
	CHECK_EQ(panel_keys(&card_panel, "c"), DRIVEPANEL_LOOK_AGAIN);
	drivepanel_look_again(&card_panel);
	CHECK(panel_row_has(&card_panel, CARD_MESSAGE, "SD card: RAM, 64 MB, FAT32"));
	cpmboot_show(5000);
	CHECK(boot_has("RAM, 64 MB, FAT32") && boot_has("No disks on the card: F12, B: Storage, The card"));

	// One that answers but cannot be read is not to be formatted.
	drives_unmount_all();
	diskio_ram_fail_reads(true);
	CHECK(!diskcard_mount());
	CHECK_EQ(diskcard_state(), DISKCARD_UNREADABLE);
	cpmboot_show(6000);
	CHECK(boot_has("cannot be read (error 1)") && boot_has("The SD card cannot be read: put it in again"));
	CHECK(!boot_has("formats"));
	diskio_ram_fail_reads(false);
	drives_set_ramdisk(NULL, DRIVES_NONE);
	free(memory);
	cpmboot_end();
}

// A blank card: the start screen points at the panel's I, which mounts the new
// disks; then it boots.
static void test_start_fresh_card(void) {
	let_go();
	drives_unmount_all();
	f_unmount("");
	diskio_ram_init(VOLUME_SECTORS);
	static uint8_t work[4096];
	const MKFS_PARM opt = {.fmt = FM_FAT32, .au_size = 512};
	CHECK_EQ(f_mkfs("", &opt, work, sizeof work), FR_OK);

	clear_screen();
	machine_init(&host_platform);
	start_screen(0);
	CHECK(boot_has("RAM, 64 MB, FAT32"));
	CHECK(boot_has("No disks on the card: F12, B: Storage, The card installs the built-in ones"));

	clear_screen();
	busies = 0;
	drivepanel_open(&card_panel, &cpm_drivepanel);
	CHECK(card_panel.disks_page);
	CHECK(panel_row_has(&card_panel, DRIVEPANEL_ROWS - 2, "I install the built-in disks   F format card"));
	shows = 0;
	CHECK_EQ(panel_keys(&card_panel, "i"), DRIVEPANEL_INSTALL);
	panel_install(false);
	CHECK(panel_row_has(&card_panel, CARD_MESSAGE, "Installed: 11 disks written, 0 already there")); // with WSTEMP
	CHECK(!card_panel.restart);
	CHECK(card_panel.disks_page && card_panel.choice[0] >= 0 && card_panel.choice[0] == card_panel.mounted[0]);
	CHECK(shows > 100);
	CHECK(busies >= 2 * (8160 * 1024 / 4096)); // CPM32 and F83 alone, 4 KB chunks at most
	CHECK(fat_file_exists("/DISKS80/CPM22.DSK"));
	// SET-UP closes: the drives as they are now.
	cpmboot_show(0);
	CHECK(boot_has("A: CPM22, B: Z80TESTS"));
	char images[DRIVES][DRIVES_NAME_MAX + 1];
	CHECK(drives_set_read("CPM3", images));
	CHECK(strcmp(images[0], "CPM31") == 0 && strcmp(images[1], "CPM32") == 0 && images[2][0] == '\0');
	CHECK(drives_set_read("CPM22", images));
	CHECK(strcmp(images[0], "CPM22") == 0 && strcmp(images[1], "Z80TESTS") == 0);
	CHECK(drives_set_read("MPM", images));
	CHECK(strcmp(images[0], "MPM1") == 0 && strcmp(images[1], "MPM2") == 0 && images[2][0] == '\0');
	// WS4 (bd 6on): WordStar on C:, its temporary files on H:, a blank
	// 4 MB disk made for them (no RAM disk here).
	CHECK(drives_set_read("WS4", images));
	CHECK(strcmp(images[0], "CPM31") == 0 && strcmp(images[1], "CPM32") == 0 && strcmp(images[2], "WS4") == 0);
	CHECK(strcmp(images[7], "WSTEMP") == 0 && images[3][0] == '\0');
	CHECK_EQ(drives_image_format("WSTEMP"), DRIVES_HD4);
	CHECK_EQ(drives_mount(2, "EMPTY"), DRIVES_OK);
	drives_save_config();
	// Eight drives with the longest names still fit, in two rows.
	static const char *const longest[DRIVES] = {"Z80TESTS", "CPM3GEN", "CPM32", "WSTEMP", "MPM2", "F83", "WS4", "EMPTY"};
	drives_unmount_all();
	for (unsigned d = 0; d < DRIVES; ++d) {
		CHECK_EQ(drives_mount(d, longest[d]), DRIVES_OK);
	}
	drives_save_config();
	start_screen(0); // from DRIVES.CFG
	CHECK(boot_has("A: Z80TESTS, B: CPM3GEN") && boot_has("H: EMPTY"));
	drives_unmount_all();
	CHECK_EQ(drives_mount(0, "CPM22"), DRIVES_OK);
	CHECK_EQ(drives_mount(1, "Z80TESTS"), DRIVES_OK);
	CHECK_EQ(drives_mount(2, "EMPTY"), DRIVES_OK);
	drives_save_config();

	// The scratch buffer has one holder at a time: while another job has
	// it, installing says so and writes nothing.
	uint8_t *held = scratch_acquire();
	CHECK(held != NULL);
	CHECK(scratch_acquire() == NULL);
	panel_install(false);
	CHECK(panel_row_has(&card_panel, CARD_MESSAGE, "Not installed: busy"));
	scratch_release(held);

	// New 8 MB disks, the second with the longest name.
	for (unsigned i = 0; i < 2; ++i) {
		busies = 0;
		CHECK_EQ(panel_keys(&card_panel, i ? "nabcdefgh\r\x1b[D\r" : "nbig\r\x1b[D\r"), DRIVEPANEL_CREATE_DISK);
		drivepanel_create_disk(&card_panel, &card_progress);
		CHECK(busies >= 8160 * 1024 / 4096); // every 4 KB chunk
	}
	CHECK_EQ(drives_image_format("BIG"), DRIVES_HD8);
	CHECK_EQ(drives_image_format("ABCDEFGH"), DRIVES_HD8);

	// The Drives panel's Disks page (bd 5rq): every disk, scrolling;
	// renaming (a mounted disk stays mounted, the sets and the drives'
	// choices follow) and deleting (a mounted one unmounted).
	char set[DRIVES][DRIVES_NAME_MAX + 1] = {"CPM22", "BIG"};
	CHECK(drives_set_write("BIGSET", set));
	CHECK_EQ(drives_mount(3, "BIG"), DRIVES_OK);
	drives_save_config();
	static drivepanel_t p;
	drivepanel_open(&p, &cpm_drivepanel);
	CHECK(panel_row_has(&p, 0, "Tab: the disks"));
	CHECK_EQ(panel_keys(&p, "\x1b[B\x1b[B\x1b[B\x1b[B \t"), DRIVEPANEL_REDRAW); // E: a choice, not applied
	CHECK(p.disks_page);
	int e_choice = p.choice[4];
	CHECK(e_choice >= 0);
	char e_name[DRIVES_NAME_MAX + 1];
	strcpy(e_name, p.images[e_choice]);
	CHECK(panel_row_has(&p, 0, "Disks on the card"));
	char heading[40];
	snprintf(heading, sizeof heading, "%u disks in /DISKS80", p.n_images);
	CHECK(panel_row_has(&p, 1, heading));
	CHECK(p.n_images > DRIVEPANEL_DISK_ROWS);
	CHECK(panel_row_has(&p, 1 + DRIVEPANEL_DISK_ROWS, "v")); // more below
	CHECK_EQ(panel_keys(&p, "\x1b[4~"), DRIVEPANEL_REDRAW); // End
	CHECK_EQ(p.disk, p.n_images - 1);
	CHECK_EQ(p.disk_top, p.n_images - DRIVEPANEL_DISK_ROWS);
	CHECK(panel_row_has(&p, 2, "^")); // more above
	CHECK(panel_row_has(&p, 1 + DRIVEPANEL_DISK_ROWS, p.images[p.disk]));
	CHECK_EQ(panel_keys(&p, "\x1b[5~"), DRIVEPANEL_REDRAW); // Page Up
	CHECK_EQ(p.disk, p.n_images - 1 - DRIVEPANEL_DISK_ROWS);
	CHECK_EQ(panel_keys(&p, "\x1b[1~"), DRIVEPANEL_REDRAW); // Home
	CHECK_EQ(p.disk, 0);
	CHECK_EQ(p.disk_top, 0);
	while (p.disk + 1 < p.n_images && strcmp(p.images[p.disk], "BIG") != 0) {
		panel_keys(&p, "\x1b[B");
	}
	CHECK(strcmp(p.images[p.disk], "BIG") == 0);
	CHECK(panel_row_has(&p, 2 + p.disk - p.disk_top, "> 8 MB disk           mounted on D:"));

	CHECK_EQ(panel_keys(&p, "r"), DRIVEPANEL_REDRAW);
	CHECK_EQ(p.prompt, DRIVEPANEL_PROMPT_RENAME);
	CHECK(panel_row_has(&p, DRIVEPANEL_ROWS - 4, "Rename BIG to: BIG_"));
	CHECK_EQ(panel_keys(&p, "\x7f\x7f\x7fhuge\r"), DRIVEPANEL_RENAME_DISK);
	drivepanel_rename_disk(&p);
	CHECK(panel_row_has(&p, DRIVEPANEL_ROWS - 4, "Renamed BIG to HUGE"));
	CHECK(strcmp(p.images[p.disk], "HUGE") == 0);
	CHECK(drives_name(3) && strcmp(drives_name(3), "HUGE") == 0);
	CHECK(p.choice[3] == (int)p.disk && p.mounted[3] == (int)p.disk);
	CHECK(p.choice[4] >= 0 && strcmp(p.images[p.choice[4]], e_name) == 0);
	CHECK_EQ(drives_image_format("HUGE"), DRIVES_HD8);
	CHECK_EQ(drives_image_format("BIG"), DRIVES_NONE);
	CHECK(drives_set_read("BIGSET", set));
	CHECK(strcmp(set[0], "CPM22") == 0 && strcmp(set[1], "HUGE") == 0);
	// Refused: a name taken, an empty name; Esc closes the prompt.
	CHECK_EQ(panel_keys(&p, "r\x7f\x7f\x7f\x7f" "cpm22\r"), DRIVEPANEL_RENAME_DISK);
	drivepanel_rename_disk(&p);
	CHECK(panel_row_has(&p, DRIVEPANEL_ROWS - 4, "Not renamed: CPM22 is taken"));
	CHECK(strcmp(p.images[p.disk], "HUGE") == 0);
	CHECK_EQ(panel_keys(&p, "r\x7f\x7f\x7f\x7f\r"), DRIVEPANEL_REDRAW);
	CHECK(panel_row_has(&p, DRIVEPANEL_ROWS - 5, "A disk's name is 1-8 letters and digits"));
	CHECK(panel_row_has(&p, DRIVEPANEL_ROWS - 4, "Rename HUGE to: _"));
	panel_keys(&p, "\x1b");
	CHECK_EQ(drivepanel_tick(&p, DRIVEPANEL_ESC_TIMEOUT_MS), DRIVEPANEL_REDRAW);
	CHECK_EQ(p.prompt, DRIVEPANEL_PROMPT_NONE);

	CHECK_EQ(panel_keys(&p, "d"), DRIVEPANEL_REDRAW);
	CHECK(panel_row_has(&p, DRIVEPANEL_ROWS - 4, "Delete HUGE, mounted on D: and all on it? (Y/N)"));
	CHECK_EQ(panel_keys(&p, "n"), DRIVEPANEL_REDRAW);
	CHECK_EQ(drives_image_format("HUGE"), DRIVES_HD8);
	unsigned before = p.n_images;
	CHECK_EQ(panel_keys(&p, "\x1b[3~y"), DRIVEPANEL_DELETE_DISK); // Delete
	drivepanel_delete_disk(&p);
	CHECK(panel_row_has(&p, DRIVEPANEL_ROWS - 4, "Deleted HUGE"));
	CHECK_EQ(p.n_images, before - 1);
	CHECK(drives_name(3) == NULL && p.mounted[3] == -1 && p.choice[3] == -1);
	CHECK_EQ(drives_image_format("HUGE"), DRIVES_NONE);
	panel_keys(&p, "\x1b[H"); // Home (as some keyboards send it)
	CHECK_EQ(p.disk, 0);
	while (p.disk + 1 < p.n_images && strcmp(p.images[p.disk], "ABCDEFGH") != 0) {
		panel_keys(&p, "\x1b[B");
	}
	CHECK_EQ(panel_keys(&p, "Dy"), DRIVEPANEL_DELETE_DISK);
	drivepanel_delete_disk(&p);
	CHECK_EQ(drives_image_format("ABCDEFGH"), DRIVES_NONE);
	CHECK_EQ(panel_keys(&p, "\t"), DRIVEPANEL_REDRAW);
	CHECK(!p.disks_page);
	CHECK(drives_set_remove("BIGSET"));

	// The assignments survive checking the card again (DRIVES.CFG).
	drivepanel_open(&card_panel, &cpm_drivepanel);
	CHECK_EQ(panel_keys(&card_panel, "c"), DRIVEPANEL_LOOK_AGAIN);
	drivepanel_look_again(&card_panel);
	CHECK(card_panel.restart); // the machine cannot go on: it may be another card
	CHECK(panel_row_has(&card_panel, CARD_MESSAGE, "SD card: RAM, 64 MB, FAT32"));
	CHECK(drives_name(2) && strcmp(drives_name(2), "EMPTY") == 0);

	// Install again: asks before replacing; N adds only what is missing.
	drivepanel_open(&card_panel, &cpm_drivepanel);
	CHECK(!card_panel.disks_page);
	CHECK_EQ(panel_keys(&card_panel, "i"), DRIVEPANEL_NONE); // the Disks page's
	CHECK_EQ(panel_keys(&card_panel, "\ti"), DRIVEPANEL_REDRAW);
	CHECK(panel_row_has(&card_panel, CARD_MESSAGE - 1, "Replace the built-in disks on the card, losing changes"));
	CHECK(panel_row_has(&card_panel, CARD_MESSAGE, "N only adds those missing"));
	CHECK_EQ(panel_keys(&card_panel, "x"), DRIVEPANEL_REDRAW); // neither: not at all
	CHECK_EQ(f_unlink("/DISKS80/F83.DSK"), FR_OK);
	CHECK_EQ(panel_keys(&card_panel, "in"), DRIVEPANEL_INSTALL);
	panel_install(card_panel.replace);
	CHECK(panel_row_has(&card_panel, CARD_MESSAGE, "Installed: 1 disk written, 9 already there"));
	CHECK(!card_panel.restart);

	// A changed or removed starter set: kept as it is, or written again,
	// even when the disks are replaced.
	CHECK(drives_set_read("CPM3", images));
	strcpy(images[2], "EMPTY");
	CHECK(drives_set_write("CPM3", images));
	CHECK(drives_set_remove("CPM22"));
	CHECK_EQ(panel_keys(&card_panel, "iy"), DRIVEPANEL_INSTALL);
	panel_install(card_panel.replace);
	CHECK(panel_row_has(&card_panel, CARD_MESSAGE, "Installed: 10 disks written, 0 already there"));
	CHECK(card_panel.restart); // what ran has other disks under it
	CHECK(drives_name(0) && strcmp(drives_name(0), "CPM22") == 0); // mounted again
	CHECK(drives_set_read("CPM22", images));
	CHECK(drives_set_read("CPM3", images));
	CHECK(strcmp(images[2], "EMPTY") == 0);

	clear_screen();
	machine_reset();
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(type("DIR C:\r"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, "NO FILE") != NULL);

	CHECK(type("DIR B:\r"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, "CPUTEST") != NULL);
}

// The start screen's countdown, and a key that ends it.
static void test_start_boot(void) {
	// As test_start_fresh_card leaves it: the drives saved, a machine.
	cpm22_mounted();
	CHECK_EQ(drives_mount(2, "EMPTY"), DRIVES_OK);
	drives_save_config();
	machine_init(&host_platform);
	start_screen(1000);
	CHECK(cpmboot_shown() && boot_has("The terminal") && !boot_has("last run"));
	CHECK(boot_has("Booting from A: CPM22 in 3 s") && !boot_screen.cursor_visible);
	CHECK(!cpmboot_poll(CPMBOOT_NO_KEY, 1000 + CPMBOOT_WAIT_MS - 1));
	CHECK(boot_has("in 1 s"));
	CHECK(cpmboot_poll(CPMBOOT_NO_KEY, 1000 + CPMBOOT_WAIT_MS));
	cpmboot_show(9000); // the time from the top
	CHECK(!cpmboot_poll(CPMBOOT_NO_KEY, 9010) && cpmboot_poll('\r', 9020));
	// Space holds it, under SET-UP too, and lets it go on from the top.
	cpmboot_show(9000);
	CHECK(!cpmboot_poll('p', 9100) && boot_has("Paused: A: is CPM22") && boot_has("P goes on"));
	CHECK(!cpmboot_poll(CPMBOOT_NO_KEY, 9100 + 10 * CPMBOOT_WAIT_MS));
	cpmboot_show(50000);
	CHECK(!cpmboot_poll(CPMBOOT_NO_KEY, 50000 + CPMBOOT_WAIT_MS) && boot_has("Paused"));
	CHECK(!cpmboot_poll('P', 60000) && boot_has("Booting from A: CPM22 in 3 s"));
	CHECK(!cpmboot_poll('p', 60100) && cpmboot_poll(' ', 60200)); // another key boots, Space and paused too
	cpmboot_end();
	CHECK(!cpmboot_shown());
	cpmboot_show(70000);
	CHECK(boot_has("Booting from A:")); // not paused from the last time
	cpmboot_end();
	clear_screen();
	machine_reset();
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);

	// Disks on the card, none in A; and what ended the last run.
	drives_unmount(0);
	boot_config.crash = "PANIC test";
	cpmboot_show(0);
	boot_config.crash = NULL;
	CHECK(boot_has("No disk in drive A: F12, B: Storage mounts one") && boot_has("The last run ended with: PANIC test"));
	clear_screen();
	cpmboot_stopped("System halted");
	CHECK(strstr(screen, "*** System halted\r\n    No disk in drive A: F12, B: Storage mounts one\r\n    F11 resets") != NULL);
	CHECK_EQ(drives_mount(0, "CPM22"), DRIVES_OK);
	clear_screen();
	cpmboot_stopped("System halted");
	CHECK(strstr(screen, "*** System halted\r\n    F11 resets the machine, F12 is SET-UP\r\n") != NULL);
}

static void write_file(const char *path, const char *text) {
	FIL f;
	UINT n;
	CHECK_EQ(f_open(&f, path, FA_WRITE | FA_CREATE_ALWAYS), FR_OK);
	CHECK_EQ(f_write(&f, text, (UINT)strlen(text), &n), FR_OK);
	CHECK_EQ(f_close(&f), FR_OK);
}

// SET-UP's firmware update panel, with the same stubs.
static bool panel_card, panel_stick;
static unsigned panel_shows, panel_unmounts, panel_commit_unmounts;

static bool panel_mount(char *info, size_t n) {
	if (!panel_card) {
		snprintf(info, n, "no SD card found");
	}
	return panel_card;
}

static bool panel_stick_mounted(void) {
	return panel_stick;
}

static void panel_unmount(bool commit) {
	++*(commit ? &panel_commit_unmounts : &panel_unmounts);
}

static screen_t panel_shown; // as panel_show last drew it

static void panel_show(const fwpanel_t *p) {
	++panel_shows;
	screen_init(&panel_shown, 80, 7, 0);
	fwpanel_draw(p, &panel_shown, 0, 7, 0, 4);
}

static bool shown_row(unsigned row, const char *text) {
	char line[81];
	for (unsigned c = 0; c < 80; ++c) {
		line[c] = (char)screen_glyph(&panel_shown, c, row);
	}
	line[80] = 0;
	return strstr(line, text) != NULL;
}

static const fwpanel_platform_t panel_platform = {.mount = panel_mount, .stick = panel_stick_mounted,
	.check = firmware_check, .running = &running_id,
	.stage = firmware_stage, .unmount = panel_unmount, .commit = firmware_commit, .show = panel_show};

static bool panel_row(const fwpanel_t *p, unsigned row, const char *text) {
	static screen_t s;
	screen_init(&s, 80, 7, 0);
	fwpanel_draw(p, &s, 0, 7, 0, 4);
	char line[81];
	for (unsigned c = 0; c < 80; ++c) {
		line[c] = (char)screen_glyph(&s, c, row);
	}
	line[80] = 0;
	return strstr(line, text) != NULL;
}

static void test_firmware_panel(void) {
	card();
	static fwpanel_t p;
	FILINFO info;
	stages = commits = panel_unmounts = panel_commit_unmounts = 0;

	// No card (and no stick): says so, any key goes back, nothing to let go.
	panel_card = panel_stick = false;
	fwpanel_open(&p);
	CHECK(panel_row(&p, 0, "SET-UP  Firmware update"));
	CHECK(panel_row(&p, 2, "Looking for FIRMWARE.UF2"));
	CHECK_EQ(fwpanel_input(&p, 'y'), FWPANEL_NONE); // busy
	CHECK_EQ(fwpanel_run(&p, &panel_platform), FWPANEL_REDRAW);
	CHECK_EQ(p.state, FWPANEL_FAILED);
	CHECK(panel_row(&p, 2, "No SD card or USB stick to update from:"));
	CHECK(panel_row(&p, 3, "no SD card found"));
	CHECK_EQ(fwpanel_input(&p, 'x'), FWPANEL_CANCEL);
	fwpanel_close(&p, &panel_platform);
	CHECK_EQ(panel_unmounts, 0);

	// No file: says where it looked; leaving lets the card go.
	panel_card = true;
	f_unlink(FWPANEL_FILE);
	fwpanel_open(&p);
	fwpanel_run(&p, &panel_platform);
	CHECK_EQ(p.state, FWPANEL_FAILED);
	CHECK(panel_row(&p, 2, "No FIRMWARE.UF2 to install:"));
	CHECK(panel_row(&p, 3, "none in the root of the SD card (and no USB stick)"));
	fwpanel_close(&p, &panel_platform);
	CHECK_EQ(panel_unmounts, 1);

	// A file the check refuses.
	write_file(FWPANEL_FILE, "BAD");
	fwpanel_open(&p);
	fwpanel_run(&p, &panel_platform);
	CHECK_EQ(p.state, FWPANEL_FAILED);
	CHECK(panel_row(&p, 2, "FIRMWARE.UF2 on the SD card cannot be installed:"));
	CHECK(panel_row(&p, 3, "not a UF2 file"));
	fwpanel_close(&p, &panel_platform);

	// Declined with N, or Escape.
	write_file(FWPANEL_FILE, "GOOD");
	for (const char *k = "N\x1b"; *k; ++k) {
		fwpanel_open(&p);
		fwpanel_run(&p, &panel_platform);
		CHECK_EQ(p.state, FWPANEL_ASK);
		CHECK(panel_row(&p, 2, "Install it from the SD card and restart (Y/N)?"));
		CHECK(panel_row(&p, 3, "test firmware"));
		CHECK(panel_row(&p, 4, "The file: an older build"));
		CHECK(panel_row(&p, 5, "Running:  dvi_terminal v0.20.0"));
		CHECK(panel_row(&p, FWPANEL_ROWS - 2, "Y install and restart"));
		CHECK_EQ(fwpanel_input(&p, 'x'), FWPANEL_NONE);
		CHECK_EQ(fwpanel_input(&p, (uint8_t)*k), FWPANEL_CANCEL);
		fwpanel_close(&p, &panel_platform);
	}
	CHECK_EQ(stages, 0);

	// Staging fails: the file stays, nothing committed.
	fwpanel_open(&p);
	fwpanel_run(&p, &panel_platform);
	CHECK_EQ(fwpanel_input(&p, 'y'), FWPANEL_WORK);
	CHECK_EQ(fwpanel_run(&p, &panel_platform), FWPANEL_REDRAW);
	CHECK_EQ(p.state, FWPANEL_FAILED);
	CHECK(panel_row(&p, 3, "flash verify failed"));
	CHECK_EQ(stages, 1);
	CHECK_EQ(commits, 0);
	CHECK_EQ(f_stat(FWPANEL_FILE, &info), FR_OK);
	fwpanel_close(&p, &panel_platform);

	// Installed: a progress bar (redrawn as it grows, not per block), the
	// file left for the next board, the card closed for the commit,
	// committed.
	write_file(FWPANEL_FILE, "STAGES");
	fwpanel_open(&p);
	fwpanel_run(&p, &panel_platform);
	fwpanel_input(&p, 'Y');
	panel_shows = 0;
	fwpanel_run(&p, &panel_platform);
	CHECK(panel_shows > 10 && panel_shows < 60); // 257 progress calls
	// Last shown before the commit:
	CHECK(shown_row(2, "Installing the new firmware: do not power off."));
	CHECK(shown_row(4, "Afterwards, if USB devices do not work, power the board off and on."));
	CHECK_EQ(commits, 1);
	CHECK_EQ(panel_commit_unmounts, 1);
	CHECK_EQ(f_stat(FWPANEL_FILE, &info), FR_OK);
	CHECK_EQ(info.fsize, 6);
	CHECK_EQ(f_stat("/FIRMWARE.OLD", &info), FR_NO_FILE);
	f_unlink(FWPANEL_FILE);
}

// What the panel says about the file's firmware (bd c0e.2): a new version
// of the one running, another program, another board's, one without a way
// back.
static void test_firmware_panel_ids(void) {
	card();
	static fwpanel_t p;
	panel_card = true;
	panel_stick = false;
	write_file(FWPANEL_FILE, "GOOD");
	file_id = running_id;
	strcpy(file_id.version, "v0.21.0");
	fwpanel_open(&p);
	fwpanel_run(&p, &panel_platform);
	CHECK(panel_row(&p, 2, "Install it from the SD card and restart (Y/N)?"));
	CHECK(panel_row(&p, 4, "The file: dvi_terminal v0.21.0"));
	CHECK(panel_row(&p, 5, "Running:  dvi_terminal v0.20.0"));
	CHECK(!panel_row(&p, 6, "board") && !panel_row(&p, 6, "BOOTSEL"));
	fwpanel_close(&p, &panel_platform);

	strcpy(file_id.name, "gfxtest");
	fwpanel_open(&p);
	fwpanel_run(&p, &panel_platform);
	CHECK(panel_row(&p, 2, "Another firmware: install it from the SD card and restart (Y/N)?"));
	CHECK(panel_row(&p, 4, "The file: gfxtest v0.21.0"));
	file_id.flags = 0;
	fwpanel_close(&p, &panel_platform);
	fwpanel_open(&p);
	fwpanel_run(&p, &panel_platform);
	CHECK(panel_row(&p, 6, "It cannot update itself: only BOOTSEL and USB get you back."));
	fwpanel_close(&p, &panel_platform);

	file_id = running_id;
	strcpy(file_id.board, "feather-rp2350-hstx-psram-adalogger");
	fwpanel_open(&p);
	fwpanel_run(&p, &panel_platform);
	CHECK(panel_row(&p, 6, "Made for another board: feather-rp2350-hstx-psram-adalogger"));
	CHECK_EQ(fwpanel_input(&p, 'y'), FWPANEL_WORK); // the user's choice
	fwpanel_close(&p, &panel_platform);
	memset(&file_id, 0, sizeof file_id);
	f_unlink(FWPANEL_FILE);
}

// The firmware panel with a USB stick as volume 1 (qur.27): the file on the
// stick alone, on neither, on both (S or U picks), installed from the stick.
static void test_firmware_panel_stick(void) {
	card();
	static fwpanel_t p;
	static FATFS usb_fs;
	static uint8_t work[4096];
	FILINFO info;
	diskio_ram_init_drive(1, 2048);
	const MKFS_PARM opt = {.fmt = FM_FAT | FM_SFD};
	CHECK_EQ(f_mkfs("1:", &opt, work, sizeof work), FR_OK);
	CHECK_EQ(f_mount(&usb_fs, "1:", 1), FR_OK);
	stages = commits = panel_unmounts = panel_commit_unmounts = 0;
	panel_stick = true;
	f_unlink(FWPANEL_FILE);

	// On neither.
	panel_card = true;
	fwpanel_open(&p);
	fwpanel_run(&p, &panel_platform);
	CHECK_EQ(p.state, FWPANEL_FAILED);
	CHECK(panel_row(&p, 3, "none in the root of the SD card or the USB stick"));
	fwpanel_close(&p, &panel_platform);
	panel_card = false;
	fwpanel_open(&p);
	fwpanel_run(&p, &panel_platform);
	CHECK(panel_row(&p, 3, "none in the root of the USB stick (and no SD card)"));
	fwpanel_close(&p, &panel_platform);

	// On the stick alone, no card: checked and offered from the stick.
	panel_unmounts = 0;
	write_file(fwpanel_path(FWPANEL_USB), "BAD");
	fwpanel_open(&p);
	fwpanel_run(&p, &panel_platform);
	CHECK(panel_row(&p, 2, "FIRMWARE.UF2 on the USB stick cannot be installed:"));
	fwpanel_close(&p, &panel_platform);
	write_file(fwpanel_path(FWPANEL_USB), "GOOD");
	fwpanel_open(&p);
	fwpanel_run(&p, &panel_platform);
	CHECK_EQ(p.state, FWPANEL_ASK);
	CHECK_EQ(p.source, FWPANEL_USB);
	CHECK(panel_row(&p, 2, "Install it from the USB stick and restart (Y/N)?"));
	CHECK_EQ(fwpanel_input(&p, 'n'), FWPANEL_CANCEL);
	fwpanel_close(&p, &panel_platform);
	CHECK_EQ(panel_unmounts, 0); // no card was mounted

	// On both: S or U picks (other keys do nothing), N or Escape goes back.
	panel_card = true;
	write_file(FWPANEL_FILE, "GOOD");
	for (const char *k = "nN\x1b"; *k; ++k) {
		fwpanel_open(&p);
		fwpanel_run(&p, &panel_platform);
		CHECK_EQ(p.state, FWPANEL_PICK);
		CHECK(panel_row(&p, 2, "FIRMWARE.UF2 is on both the SD card and the USB stick."));
		CHECK(panel_row(&p, FWPANEL_ROWS - 2, "S SD card   U USB stick"));
		CHECK_EQ(fwpanel_input(&p, 'y'), FWPANEL_NONE);
		CHECK_EQ(fwpanel_input(&p, (uint8_t)*k), FWPANEL_CANCEL);
		fwpanel_close(&p, &panel_platform);
	}
	fwpanel_open(&p);
	fwpanel_run(&p, &panel_platform);
	CHECK_EQ(fwpanel_input(&p, 's'), FWPANEL_WORK);
	CHECK_EQ(fwpanel_input(&p, 'u'), FWPANEL_NONE); // busy checking
	CHECK_EQ(fwpanel_run(&p, &panel_platform), FWPANEL_REDRAW);
	CHECK_EQ(p.state, FWPANEL_ASK);
	CHECK(panel_row(&p, 2, "from the SD card"));
	fwpanel_close(&p, &panel_platform);

	// Installed from the stick: both files left as they were.
	write_file(fwpanel_path(FWPANEL_USB), "STAGES");
	fwpanel_open(&p);
	fwpanel_run(&p, &panel_platform);
	CHECK_EQ(fwpanel_input(&p, 'U'), FWPANEL_WORK);
	fwpanel_run(&p, &panel_platform);
	CHECK_EQ(p.state, FWPANEL_ASK);
	CHECK(panel_row(&p, 2, "from the USB stick"));
	CHECK_EQ(fwpanel_input(&p, 'y'), FWPANEL_WORK);
	fwpanel_run(&p, &panel_platform);
	CHECK_EQ(stages, 1);
	CHECK_EQ(commits, 1);
	CHECK_EQ(panel_commit_unmounts, 1);
	CHECK_EQ(f_stat("1:" FWPANEL_FILE, &info), FR_OK);
	CHECK_EQ(info.fsize, 6);
	CHECK_EQ(f_stat("1:/FIRMWARE.OLD", &info), FR_NO_FILE);
	CHECK_EQ(f_stat(FWPANEL_FILE, &info), FR_OK);

	f_unlink("1:" FWPANEL_FILE);
	f_unlink(FWPANEL_FILE);
	panel_stick = false;
	CHECK_EQ(f_unmount("1:"), FR_OK);
	diskio_ram_free_drive(1);
}

// On a card's usual 32 KB clusters a blank disk reaches the card many
// sectors at a time (multi-block writes), not one by one (lpt.9).
static void test_blank_disk_chunks(void) {
	let_go();
	drives_unmount_all();
	f_unmount("");
	diskio_ram_init(VOLUME_SECTORS);
	static uint8_t work[4096];
	const MKFS_PARM opt = {.fmt = FM_ANY, .au_size = 32768};
	CHECK_EQ(f_mkfs("", &opt, work, sizeof work), FR_OK);
	CHECK_EQ(f_mount(&fs, "", 1), FR_OK);
	diskio_ram_max_write();
	CHECK_EQ(drives_create("HD8", DRIVES_HD8, window, sizeof window, NULL, NULL), DRIVES_OK);
	CHECK(diskio_ram_max_write() >= sizeof window / 512);
	CHECK_EQ(drives_image_format("HD8"), DRIVES_HD8);
}

// ---- the file transfer device (port 10; xfer.c's own tests are test_xfer) ----

static uint8_t xbuf[XFER_RECORD];

// Run an xfer command on volume 0, with name (11 bytes, FCB form) as its
// input if given.
static uint8_t xcmd(uint8_t cmd, const char *name) {
	if (name) {
		memcpy(xbuf, name, XFER_NAME);
	}
	return xfer_command(cmd, 0, xbuf);
}

static uint32_t fat_size(const char *path) {
	FILINFO info;
	return f_stat(path, &info) == FR_OK ? (uint32_t)info.fsize : UINT32_MAX;
}

// Z80 code for the port test, assembled into the boot ROM's page.
static struct {
	uint8_t code[256];
	unsigned n;
} z80;

static void emit(unsigned n, ...) {
	va_list ap;
	va_start(ap, n);
	for (unsigned i = 0; i < n; ++i) {
		z80.code[z80.n++] = (uint8_t)va_arg(ap, int);
	}
	va_end(ap);
}

static void out10(uint8_t v) {
	emit(4, 0x3e, v, 0xd3, 10); // LD A,v; OUT (10),A
}

static void setdma(uint16_t addr) {
	out10(XFER_SETDMA);
	out10((uint8_t)addr);
	out10((uint8_t)(addr >> 8));
}

// The command, then its status stored at status_at.
static void command(uint8_t cmd, uint16_t status_at) {
	out10(cmd);
	emit(5, 0xdb, 10, 0x32, status_at & 0xff, status_at >> 8); // IN A,(10); LD (nn),A
}

static void test_xfer_port(void) {
	card();
	extern uint8_t bnk0[65536];
	const uint16_t name = 0x8000, rec = 0x8100, back = 0x8200, banked = 0x8300, st = 0xf000;
	machine_init(&host_platform);
	z80.n = 0;
	emit(1, 0xf3); // DI
	setdma(name);
	command(XFER_CREATE, st + 0);
	setdma(rec);
	command(XFER_WRITE, st + 1);
	command(XFER_CLOSE, st + 2);
	setdma(name);
	command(XFER_OPEN, st + 3);
	setdma(back);
	command(XFER_READ, st + 4);
	command(XFER_READ, st + 5);
	// Again into bank 1: the DMA goes where the CPU sees memory.
	setdma(name);
	command(XFER_OPEN, st + 6);
	setdma(banked);
	emit(4, 0x3e, 1, 0xd3, 64); // LD A,1; OUT (64),A
	command(XFER_READ, st + 7);
	emit(4, 0x3e, 0, 0xd3, 64);
	command(XFER_CLOSE, st + 8);
	setdma(name);
	command(XFER_FIND_FIRST, st + 9);
	emit(1, 0x76); // HALT
	CHECK(z80.n <= sizeof z80.code);
	memcpy(bnk0 + 0xff00, z80.code, z80.n);
	memcpy(bnk0 + name, "PORT    BIN", XFER_NAME);
	for (unsigned i = 0; i < XFER_RECORD; ++i) {
		bnk0[rec + i] = (uint8_t)(i ^ 0x5a);
	}
	memset(bnk0 + st, 0xff, 16);
	machine_reset(); // from the code above
	unsigned slices = 0;
	while (machine_run(10000) == MACHINE_RUNNING && ++slices < 100) {
	}
	CHECK(strstr(machine_stop_reason(), "HALT with interrupts off") != NULL);
	static const uint8_t want[] = {XFER_ST_OK, XFER_ST_OK, XFER_ST_OK, XFER_ST_OK, XFER_ST_OK, XFER_ST_EOF,
		XFER_ST_OK, XFER_ST_OK, XFER_ST_OK, XFER_ST_OK};
	for (unsigned i = 0; i < sizeof want; ++i) {
		CHECK_EQ(bnk0[st + i], want[i]);
	}
	CHECK(memcmp(bnk0 + back, bnk0 + rec, XFER_RECORD) == 0);
	CHECK(memcmp(machine_bank(1) + banked, bnk0 + rec, XFER_RECORD) == 0);
	// The listing entry: the name and the size (128).
	CHECK(memcmp(bnk0 + name, "PORT    BIN", XFER_NAME) == 0);
	CHECK(bnk0[name + 11] == 128 && bnk0[name + 12] == 0 && bnk0[name + 13] == 0 && bnk0[name + 14] == 0);
	CHECK_EQ(fat_size("/XFER/PORT.BIN"), XFER_RECORD);
	// A reset closes what the program left open.
	CHECK_EQ(xcmd(XFER_OPEN, "PORT    BIN"), XFER_ST_OK);
	machine_reset();
	CHECK_EQ(xcmd(XFER_READ, NULL), XFER_ST_BAD);
}

// A FAT file of the given bytes.
static void put_fat_file(const char *path, const void *data, unsigned size) {
	FIL f;
	UINT put;
	CHECK_EQ(f_open(&f, path, FA_CREATE_ALWAYS | FA_WRITE), FR_OK);
	CHECK_EQ(f_write(&f, data, size, &put), FR_OK);
	CHECK_EQ(put, size);
	f_close(&f);
}

// The FAT file at path, if it holds exactly size bytes equal to data
// (then 0x1A padding up to pad_to, if larger).
static bool fat_file_is(const char *path, const void *data, unsigned size, unsigned pad_to) {
	static uint8_t got[32768];
	FIL f;
	UINT n;
	if (f_open(&f, path, FA_READ) != FR_OK) {
		return false;
	}
	bool ok = f_read(&f, got, sizeof got, &n) == FR_OK && n == (pad_to > size ? pad_to : size) &&
		memcmp(got, data, size) == 0;
	for (unsigned i = size; ok && i < n; ++i) {
		ok = got[i] == 0x1a;
	}
	f_close(&f);
	return ok;
}

// Run a CP/M command line to the next prompt; true if its output has want.
static bool cpm(const char *line, const char *want) {
	clear_screen();
	CHECK(type(line));
	CHECK(type("\r"));
	CHECK_EQ(run_until("\r\nA>", 30), MACHINE_RUNNING);
	bool found = strstr(screen, want) != NULL;
	if (!found) {
		fprintf(stderr, "%s: no \"%s\" in:\n%s\n", line, want, screen);
	}
	return found;
}

// Keys typed to a program, each followed by the prompt it waits for.
struct keys_prompt {
	const char *keys, *prompt;
};

static void type_all(const struct keys_prompt *steps, unsigned count) {
	for (unsigned i = 0; i < count; ++i) {
		clear_screen();
		CHECK(type(steps[i].keys));
		if (run_until(steps[i].prompt, 10) != MACHINE_RUNNING) {
			fprintf(stderr, "%s: no \"%s\" in:\n%s\n", steps[i].keys, steps[i].prompt, screen);
			CHECK(false);
		}
	}
}

// CP/M 2.2's utilities built from DRI's sources (bd y6u.7): STAT, SUBMIT
// and ED are compiled with PL/M-80 V4.0 (DRI used V3.1, so their code is
// new), DDT and XSUB put together by our GENMOD; on C: (EMPTY).
static void test_cpm22_tools(void) {
	cpm22_mounted();
	CHECK_EQ(diskimg_install(diskimg_find("EMPTY"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(drives_mount(2, "EMPTY"), DRIVES_OK);
	machine_init(&host_platform);
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);

	// ED: a new file, then a change to it.
	clear_screen();
	CHECK(type("ED C:NOTE.TXT\r"));
	CHECK_EQ(run_until("*", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, "NEW FILE") != NULL);
	const struct keys_prompt write[] = {
		{"I\r", "\n"},
		{"FIRST LINE\r", "\n"},
		{"SECOND LINE\r", "\n"},
		{"\x1a", "*"},
		{"E\r", "A>"},
	};
	type_all(write, sizeof write / sizeof write[0]);
	CHECK(cpm("TYPE C:NOTE.TXT", "FIRST LINE\r\nSECOND LINE\r\n"));
	clear_screen();
	CHECK(type("ED C:NOTE.TXT\r"));
	CHECK_EQ(run_until("*", 10), MACHINE_RUNNING);
	const struct keys_prompt change[] = {
		{"#A\r", "*"},
		{"B2SLINE\x1aROW\x1a\r", "*"},
		{"E\r", "A>"},
	};
	type_all(change, sizeof change / sizeof change[0]);
	CHECK(cpm("TYPE C:NOTE.TXT", "FIRST ROW\r\nSECOND ROW\r\n"));
	CHECK(cpm("DIR C:", "NOTE     BAK"));

	// STAT: the drive, a file, attributes, the device table.
	CHECK(cpm("STAT C:", "Bytes Remaining On C: "));
	CHECK(cpm("STAT C:NOTE.TXT", "NOTE.TXT"));
	CHECK(strstr(screen, " Recs  Bytes  Ext Acc") != NULL);
	CHECK(cpm("STAT C:NOTE.TXT $R/O", "NOTE.TXT set to R/O"));
	CHECK(cpm("STAT C:*.*", "R/O"));
	CHECK(cpm("STAT DEV:", "CON: is"));
	CHECK(cpm("STAT VAL:", "Temp R/O Disk: d:=R/O"));

	// SUBMIT with parameters, and XSUB feeding a program's input (DDT's)
	// from the same file.
	clear_screen();
	CHECK(type("ED C:RUN.SUB\r"));
	CHECK_EQ(run_until("*", 10), MACHINE_RUNNING);
	const struct keys_prompt sub[] = {
		{"I\r", "\n"},
		{"TYPE $1\r", "\n"},
		{"XSUB\r", "\n"},
		{"DDT $2\r", "\n"},
		{"D100,10F\r", "\n"},
		{"G0\r", "\n"},
		{"\x1a", "*"},
		{"E\r", "A>"},
	};
	type_all(sub, sizeof sub / sizeof sub[0]);
	clear_screen();
	CHECK(type("SUBMIT C:RUN C:NOTE.TXT DUMP.COM\r"));
	CHECK_EQ(run_until("(xsub active)\r\nA>", 20), MACHINE_RUNNING);
	CHECK(strstr(screen, "A>TYPE C:NOTE.TXT") != NULL);
	CHECK(strstr(screen, "SECOND ROW") != NULL);
	CHECK(strstr(screen, "DDT VERS 2.2") != NULL);
	CHECK(strstr(screen, "NEXT  PC") != NULL); // DDT loaded DUMP.COM
	CHECK(strstr(screen, "0100 21 00 00 39") != NULL); // DUMP's first bytes
	drives_unmount_all();
}

// The system tracks of the 8" image at path (2 tracks of 26 sectors).
static bool system_tracks(const char *path, uint8_t *out) {
	FIL f;
	UINT n;
	if (f_open(&f, path, FA_READ) != FR_OK) {
		return false;
	}
	bool ok = f_read(&f, out, 2 * 26 * 128, &n) == FR_OK && n == 2 * 26 * 128;
	f_close(&f);
	return ok;
}

// SYSGEN from DRI's source with our changes (bd y6u.14): A: copied to a
// blank 8" floppy on C:, which then boots; drives without system tracks
// (an 8 MB disk on D:, nothing on E:) and names past H: refused.
static void test_cpm22_sysgen(void) {
	cpm22_mounted();
	CHECK_EQ(diskimg_install(diskimg_find("EMPTY"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(drives_mount(2, "EMPTY"), DRIVES_OK);
	CHECK_EQ(drives_mount(3, "F83"), DRIVES_OK);
	machine_init(&host_platform);
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	clear_screen();
	CHECK(type("SYSGEN\r"));
	CHECK_EQ(run_until("(OR RETURN TO SKIP)", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, "SYSGEN VER 2.0") != NULL);
	const struct keys_prompt steps[] = {
		{"D", "SOURCE DRIVE NAME"}, // an 8 MB disk: asked again
		{"A", "THEN TYPE RETURN"},
		{"\r", "(OR RETURN TO REBOOT)"},
		{"D", "(OR RETURN TO REBOOT)"},
		{"E", "(OR RETURN TO REBOOT)"},
		{"I", "(OR RETURN TO REBOOT)"},
		{"C", "THEN TYPE RETURN"},
		{"\r", "(OR RETURN TO REBOOT)"},
	};
	for (unsigned i = 0; i < sizeof steps / sizeof steps[0]; ++i) {
		type_all(&steps[i], 1);
		if (i == 0 || i == 3 || i == 4) {
			CHECK(strstr(screen, "NO SYSTEM TRACKS THERE (8-INCH FLOPPIES ONLY)") != NULL);
		} else if (i == 5) {
			CHECK(strstr(screen, "INVALID DRIVE NAME (USE A THROUGH H)") != NULL);
		} else if (i == 2 || i == 7) {
			CHECK(strstr(screen, "FUNCTION COMPLETE") != NULL);
		}
	}
	clear_screen();
	CHECK(type("\r"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(cpm("DIR D:F83.COM", "F83      COM")); // D: untouched
	CHECK(drives_flush());
	static uint8_t from[2 * 26 * 128], to[sizeof from];
	CHECK(system_tracks("/DISKS80/CPM22.DSK", from));
	CHECK(system_tracks("/DISKS80/EMPTY.DSK", to));
	CHECK(memcmp(from, to, sizeof from) == 0);
	drives_unmount_all();
	CHECK_EQ(drives_mount(0, "EMPTY"), DRIVES_OK);
	machine_init(&host_platform);
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(cpm("DIR", "NO FILE"));
	drives_unmount_all();
}

// CPM22 made from a blank disk (bd y6u.13): z80pack's tools built from
// their sources run, CLS (ours) clears, and picosim's leftovers are gone.
static void test_cpm22_disk(void) {
	cpm22_booted();
	CHECK(cpm("CPU", "This is a Zilog Z80 CPU"));
	const struct keys_prompt memmap[] = {
		{"MEMMAP\r", "PRESS RETURN TO START > "},
		{"\r", "\r\nA>"},
	};
	type_all(memmap, sizeof memmap / sizeof memmap[0]);
	CHECK(strstr(screen, "F000 M M M M M M M M M M M M M M M P") != NULL); // the boot ROM page
	CHECK(cpm("SURVEY", "K bytes remaining"));
	CHECK(strstr(screen, "Memory map:") != NULL);
	CHECK(cpm("CLS", "\x1b[H\x1b[2J"));
	CHECK(cpm("DIR SURVEY.MAC", "SURVEY   MAC"));
	CHECK(cpm("DIR AUTO.SUB", "NO FILE"));
	CHECK(cpm("DIR PROFILE.SUB", "NO FILE"));
	CHECK(cpm("DIR MOVCPM.COM", "NO FILE"));
	CHECK(cpm("STAT DSK:", "A: Drive Characteristics"));
	drives_unmount_all();
}

// The serial port (SIO2) through the BIOSes (bd qtq): a text file for PIP to
// send, AUXTEXT.TXT on C: (EMPTY), and what came back.
static char aux_text[3000];

static void aux_file(void) {
	size_t n = 0;
	for (unsigned i = 0; n + 40 < sizeof aux_text; ++i) {
		n += (size_t)snprintf(aux_text + n, sizeof aux_text - n, "Line %04u of the serial port test\r\n", i);
	}
	f_mkdir("/XFER"); // may be there already
	put_fat_file("/XFER/AUXTEXT.TXT", aux_text, (unsigned)n);
	CHECK(cpm("XPIP C:=SD:AUXTEXT.TXT", "1 copied"));
	f_unlink("/XFER/AUXTEXT.TXT");
}

// PIP to the punch (CP/M 2.2) or AUX: (CP/M 3) with the transmitter busy
// after every byte: every byte arrives, none written while busy. Returns
// the leading NULs (PIP's tape leader).
static size_t aux_send(const char *pip) {
	aux_len = 0;
	aux_sent[0] = '\0';
	host_aux_busy = 3;
	host_aux_waits = host_aux_overruns = 0;
	CHECK(cpm(pip, ""));
	host_aux_busy = 0;
	// CP/M 2.2's PIP sends 40 NULs of tape leader before and after.
	size_t lead = 0;
	while (lead < aux_len && aux_sent[lead] == '\0') {
		++lead;
	}
	CHECK(aux_len >= lead + strlen(aux_text));
	CHECK(memcmp(aux_sent + lead, aux_text, strlen(aux_text)) == 0);
	CHECK(host_aux_waits >= 3 * (strlen(aux_text) - 1)); // none after the last
	CHECK_EQ(host_aux_overruns, 0);
	return lead;
}

// PIP to LST: (bd wt6.2) with the printer busy after every byte: every
// byte arrives through ports 5/6, CR LF included.
static void print_send(const char *pip) {
	host_printer_clear();
	host_printer_busy = 3;
	CHECK(cpm(pip, ""));
	host_printer_busy = 0;
	CHECK(strstr(host_printed, aux_text) != NULL);
	CHECK(host_printer_waits >= 3 * (strlen(aux_text) - 1));
}

// PIP from the reader (AUX:) into a file, up to the ^Z, then TYPE it.
static void aux_receive(const char *pip) {
	aux_input = "Typed on the serial port\r\nsecond line\r\n\x1a";
	CHECK(cpm(pip, ""));
	CHECK(aux_input && *aux_input == '\0');
	aux_input = NULL;
	CHECK(cpm("TYPE C:FROMAUX.TXT", "Typed on the serial port\r\nsecond line\r\n"));
}

static void test_aux_cpm22(void) {
	card();
	drives_unmount_all();
	CHECK_EQ(diskimg_install(diskimg_find("CPM22"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(diskimg_install(diskimg_find("EMPTY"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(drives_mount(0, "CPM22"), DRIVES_OK);
	CHECK_EQ(drives_mount(2, "EMPTY"), DRIVES_OK);
	clear_screen();
	machine_init(&host_platform);
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	aux_file();
	CHECK_EQ(aux_send("PIP PUN:=C:AUXTEXT.TXT"), 40);
	aux_receive("PIP C:FROMAUX.TXT=RDR:");
	print_send("PIP LST:=C:AUXTEXT.TXT");
	drives_unmount_all();
}

// XLS and XPIP (src/machine/cpm) under CP/M, against /XFER on the volume.
static void test_xfer_tools(void) {
	card();
	static char text[300];
	static uint8_t binary[1000];
	for (unsigned i = 0; i < sizeof text; ++i) {
		text[i] = i % 30 == 29 ? '\n' : i % 30 == 28 ? '\r' : (char)('a' + i % 26);
	}
	for (unsigned i = 0; i < sizeof binary; ++i) {
		binary[i] = (uint8_t)(i * 13 + i / 256); // 0x1A included
	}
	drives_unmount_all();
	xfer_reset();
	CHECK_EQ(diskimg_install(diskimg_find("CPM22"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(diskimg_install(diskimg_find("EMPTY"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(drives_mount(0, "CPM22"), DRIVES_OK);
	CHECK_EQ(drives_mount(1, "EMPTY"), DRIVES_OK);
	// /XFER with just these (test_xfer_port left a file there).
	f_unlink("/XFER/PORT.BIN");
	f_mkdir("/XFER");
	put_fat_file("/XFER/HELLO.TXT", text, sizeof text);
	put_fat_file("/XFER/DATA.BIN", binary, sizeof binary);
	put_fat_file("/XFER/A_B.TXT", "x", 1); // not a CP/M name
	clear_screen();
	machine_init(&host_platform);
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);

	// On the disk; z80pack's XDIR is not.
	CHECK(cpm("DIR X*.COM", "XLS      COM : XPIP     COM"));
	CHECK(cpm("DIR XDIR.COM", "NO FILE"));

	// Listing.
	CHECK(cpm("XLS", "DATA.BIN           1000"));
	CHECK(strstr(screen, "HELLO.TXT           300") != NULL);
	CHECK(strstr(screen, "2 files") != NULL);
	CHECK(strstr(screen, "A_B") == NULL);
	CHECK(cpm("XLS SD:*.TXT", "1 file\r\n"));
	CHECK(cpm("XLS NONE.*", "No files"));
	CHECK(cpm("XLS B:", "Usage: XLS"));
	CHECK(cpm("XLS USB:", "no USB stick"));

	// Into CP/M: names kept, the last record padded.
	CHECK(cpm("XPIP B:=SD:*.*", "2 copied"));
	CHECK(strstr(screen, "HELLO.TXT\r\n") != NULL && strstr(screen, "DATA.BIN\r\n") != NULL);
	CHECK(cpm("DIR B:", "HELLO    TXT"));
	CHECK(cpm("TYPE B:HELLO.TXT", "abcdefghijklmnopqrstuvwxyzab\r\n"));
	// Back out: whole records, or cut at the ^Z with [T]; renamed.
	CHECK(cpm("XPIP SD:BACK.BIN=B:DATA.BIN", "1 copied"));
	CHECK(fat_file_is("/XFER/BACK.BIN", binary, sizeof binary, 1024));
	CHECK(cpm("XPIP SD:HELLO2.TXT=B:HELLO.TXT[T]", "1 copied"));
	CHECK(fat_file_is("/XFER/HELLO2.TXT", text, sizeof text, 0));
	CHECK(cpm("xpip sd:hello3.txt=b:hello.txt [ t ]", "1 copied")); // lower case, blanks
	CHECK(fat_file_is("/XFER/HELLO3.TXT", text, sizeof text, 0));
	// A wildcard export replaces what is there, as PIP does.
	CHECK(cpm("XPIP SD:=B:*.TXT", "1 copied"));
	CHECK(fat_file_is("/XFER/HELLO.TXT", text, sizeof text, 384));
	// One file in under a new name, on the current drive.
	CHECK(cpm("XPIP COPY.TXT=SD:HELLO2.TXT", "1 copied"));
	CHECK(cpm("TYPE COPY.TXT", "abcdefghijklmnopqrstuvwxyzab\r\n"));
	// And again: replaced, not duplicated.
	CHECK(cpm("XPIP COPY.TXT=SD:HELLO2.TXT", "1 copied"));
	CHECK(cpm("DIR COPY.TXT", "COPY     TXT"));
	CHECK(strstr(strstr(screen, "COPY     TXT") + 1, "COPY     TXT") == NULL);

	// Mistakes.
	CHECK(cpm("XPIP B:=SD:NOSUCH.TXT", "No file"));
	CHECK(cpm("XPIP SD:=B:NOSUCH.TXT", "No file"));
	CHECK(cpm("XPIP B:X.TXT=SD:*.TXT", "Usage: XPIP")); // many files to one name
	CHECK(cpm("XPIP A:=B:*.*", "Usage: XPIP"));         // no SD: or USB: side
	CHECK(cpm("XPIP SD:=SD:*.*", "Usage: XPIP"));
	CHECK(cpm("XPIP B:=SD:*.TXT[Q]", "Usage: XPIP"));
	CHECK(cpm("XPIP", "Usage: XPIP"));
	CHECK(cpm("XPIP B:=USB:*.*", "no USB stick"));
	CHECK(cpm("XPIP SD:BAD_NAME.TXT=B:HELLO.TXT", "bad name"));

	// XLS pauses after every 22 lines: any key goes on, Q stops. Wait for the
	// whole prompt: a key while it is printed is lost (seen on a busy host).
	for (unsigned i = 0; i < 30; ++i) {
		char path[32];
		snprintf(path, sizeof path, "/XFER/P%02u.LST", i);
		put_fat_file(path, "x", 1);
	}
	clear_screen();
	CHECK(type("XLS *.LST\r"));
	CHECK_EQ(run_until("-- more (Q stops) --", 30), MACHINE_RUNNING);
	CHECK(strstr(screen, "P21.LST") != NULL);
	CHECK(strstr(screen, "P22.LST") == NULL);
	clear_screen();
	CHECK(type(" "));
	CHECK_EQ(run_until("\r\nA>", 30), MACHINE_RUNNING);
	CHECK(strstr(screen, "P22.LST") != NULL && strstr(screen, "P29.LST") != NULL);
	CHECK(strstr(screen, "30 files") != NULL);
	CHECK(strstr(screen, "-- more") == NULL); // 8 lines: no second pause
	clear_screen();
	CHECK(type("XLS *.LST\r"));
	CHECK_EQ(run_until("-- more (Q stops) --", 30), MACHINE_RUNNING);
	clear_screen();
	CHECK(type("q"));
	CHECK_EQ(run_until("\r\nA>", 30), MACHINE_RUNNING);
	CHECK(strstr(screen, "P22.LST") == NULL && strstr(screen, "files") == NULL);
	clear_screen(); // the listing it left was closed: a new one works
	CHECK(type("XLS *.LST\r"));
	CHECK_EQ(run_until("-- more (Q stops) --", 30), MACHINE_RUNNING);
	CHECK(strstr(screen, "P00.LST") != NULL);
	CHECK(type("q"));
	CHECK_EQ(run_until("\r\nA>", 30), MACHINE_RUNNING);

	// XERA: one file; wildcards ask first (N leaves them, Y erases).
	CHECK(cpm("DIR XERA.COM", "XERA     COM"));
	CHECK(cpm("XERA SD:P05.LST", "P05.LST\r\n1 erased"));
	CHECK(!fat_file_exists("/XFER/P05.LST"));
	clear_screen();
	CHECK(type("XERA P0?.LST\r"));
	CHECK_EQ(run_until("(Y/N)? ", 30), MACHINE_RUNNING);
	CHECK(strstr(screen, "9 match") != NULL); // P00-P09 but P05
	CHECK(type("n"));
	CHECK_EQ(run_until("\r\nA>", 30), MACHINE_RUNNING);
	CHECK(fat_file_exists("/XFER/P01.LST"));
	clear_screen();
	CHECK(type("XERA P0?.LST\r"));
	CHECK_EQ(run_until("(Y/N)? ", 30), MACHINE_RUNNING);
	CHECK(type("y"));
	CHECK_EQ(run_until("\r\nA>", 30), MACHINE_RUNNING);
	CHECK(strstr(screen, "P09.LST\r\n9 erased") != NULL);
	CHECK(!fat_file_exists("/XFER/P01.LST") && !fat_file_exists("/XFER/P09.LST"));
	CHECK(fat_file_exists("/XFER/P10.LST"));
	CHECK(cpm("XERA NOSUCH.TXT", "No file"));
	CHECK(cpm("XERA", "Usage: XERA"));            // no name: no erasing everything
	CHECK(cpm("XERA B:HELLO.TXT", "Usage: XERA")); // CP/M files: ERA
	CHECK(cpm("XERA USB:*.*", "no USB stick"));

	// USB: a stick as volume 1 (here the RAM disk's second drive).
	static FATFS usb_fs;
	static uint8_t work[4096];
	diskio_ram_init_drive(1, 2048);
	const MKFS_PARM opt = {.fmt = FM_FAT | FM_SFD};
	CHECK_EQ(f_mkfs("1:", &opt, work, sizeof work), FR_OK);
	CHECK_EQ(f_mount(&usb_fs, "1:", 1), FR_OK);
	CHECK(cpm("XLS USB:", "No files"));
	CHECK(cpm("XPIP USB:=B:*.TXT[T]", "1 copied"));
	CHECK(fat_file_is("1:/XFER/HELLO.TXT", text, sizeof text, 0));
	CHECK(cpm("XLS USB:", "HELLO.TXT           300"));
	CHECK(strstr(screen, "1 file\r\n") != NULL);
	CHECK(cpm("XPIP B:FROMUSB.TXT=USB:HELLO.TXT", "1 copied"));
	CHECK(cpm("TYPE B:FROMUSB.TXT", "abcdefghijklmnopqrstuvwxyzab\r\n"));
	CHECK(cpm("XPIP USB:=SD:*.*", "Usage: XPIP")); // card to stick: not a CP/M copy
	CHECK(cpm("XERA USB:HELLO.TXT", "1 erased"));
	CHECK(!fat_file_exists("1:/XFER/HELLO.TXT"));
	CHECK(fat_file_exists("/XFER/HELLO.TXT")); // not the card's
	CHECK(cpm("XLS USB:", "No files"));
	// The stick goes.
	CHECK_EQ(f_unmount("1:"), FR_OK);
	diskio_ram_free_drive(1);
	CHECK(cpm("XLS USB:", "no USB stick"));
	CHECK(cpm("XLS HELLO.TXT", "HELLO.TXT")); // the card is as it was
	drives_unmount_all();
}

// Port 12, the hardware information device (bd 1ls.9), in raw Z80 bytes
// as test_xfer_port: the ID, an item read past its end, a record, an
// unknown item; then without the platform's hwinfo, 0xFF as from no device.
static void hwinfo_program(uint16_t at) {
	extern uint8_t bnk0[65536];
	z80.n = 0;
	emit(1, 0xf3); // DI
	static const uint8_t items[] = {HWINFO_ID, HWINFO_BOARD, HWINFO_RTC, 99};
	for (unsigned i = 0; i < sizeof items; ++i) {
		uint16_t a = (uint16_t)(at + i * 16);
		emit(4, 0x3e, items[i], 0xd3, 12); // LD A,item; OUT (12),A
		emit(5, 0x21, a & 0xff, a >> 8, 0x06, 16); // LD HL,a; LD B,16
		emit(6, 0xdb, 12, 0x77, 0x23, 0x10, 0xfa); // IN A,(12); LD (HL),A; INC HL; DJNZ back
	}
	emit(1, 0x76); // HALT
	CHECK(z80.n <= sizeof z80.code);
	memcpy(bnk0 + 0xff00, z80.code, z80.n);
	memset(bnk0 + at, 0x55, 64);
	machine_reset();
	unsigned slices = 0;
	while (machine_run(10000) == MACHINE_RUNNING && ++slices < 100) {
	}
	CHECK(strstr(machine_stop_reason(), "HALT with interrupts off") != NULL);
}

static void test_hwinfo_port(void) {
	card();
	extern uint8_t bnk0[65536];
	const uint16_t at = 0xf000;
	machine_init(&host_platform);
	hwinfo_program(at);
	static const uint8_t id[16] = {'H', 'W', HWINFO_VERSION};
	CHECK(memcmp(bnk0 + at, id, 16) == 0);
	static const uint8_t board[16] = "host-board";
	CHECK(memcmp(bnk0 + at + 16, board, 16) == 0); // its 0, then 0s
	CHECK(memcmp(bnk0 + at + 32, "\x01Real-time clock", 16) == 0); // the first 16 bytes
	static const uint8_t none[16];
	CHECK(memcmp(bnk0 + at + 48, none, 16) == 0);

	machine_platform_t old = host_platform;
	old.hwinfo = NULL;
	machine_init(&old);
	hwinfo_program(at);
	for (unsigned i = 0; i < 64; ++i) {
		CHECK_EQ(bnk0[at + i], 0xff);
	}
	machine_init(&host_platform);

	// Records are cut to HWINFO_MAX, the name and the detail still ending
	// in 0.
	uint8_t buf[HWINFO_MAX];
	char longer[200];
	memset(longer, 'x', sizeof longer - 1);
	longer[sizeof longer - 1] = 0;
	CHECK_EQ(hwinfo_record(buf, HWINFO_ST_PRESENT, "Name", longer), HWINFO_MAX);
	CHECK(buf[0] == HWINFO_ST_PRESENT && memcmp(buf + 1, "Name", 5) == 0);
	CHECK(buf[6] == 'x' && buf[HWINFO_MAX - 2] == 'x' && buf[HWINFO_MAX - 1] == 0);
	CHECK_EQ(hwinfo_record(buf, HWINFO_ST_PRESENT, longer, "detail"), HWINFO_MAX);
	CHECK(buf[HWINFO_MAX - 3] == 'x' && buf[HWINFO_MAX - 2] == 0 && buf[HWINFO_MAX - 1] == 0); // the detail cut to nothing
	CHECK_EQ(hwinfo_text(buf, longer), HWINFO_MAX);
	CHECK(buf[HWINFO_MAX - 2] == 'x' && buf[HWINFO_MAX - 1] == 0);
}

// ---- the clock (ports 65/66; bd 1ls.6.1) ----

// Run raw Z80 bytes from FF00H to their HALT.
static void run_program(void) {
	extern uint8_t bnk0[65536];
	emit(1, 0x76); // HALT
	CHECK(z80.n <= sizeof z80.code);
	memcpy(bnk0 + 0xff00, z80.code, z80.n);
	machine_reset();
	unsigned slices = 0;
	while (machine_run(10000) == MACHINE_RUNNING && ++slices < 100) {
	}
	CHECK(strstr(machine_stop_reason(), "HALT with interrupts off") != NULL);
}

static void clock_write(uint8_t reg, uint8_t value) {
	emit(8, 0x3e, reg, 0xd3, 65, 0x3e, value, 0xd3, 66); // LD A,reg; OUT (65),A; LD A,v; OUT (66),A
}

// Registers 0-7 into memory at `at`.
static void clock_read_all(uint16_t at) {
	for (unsigned r = 0; r < 8; ++r) {
		uint16_t a = (uint16_t)(at + r);
		emit(7, 0x3e, r, 0xd3, 65, 0xdb, 66, 0x32); // LD A,r; OUT (65),A; IN A,(66); LD (a),A
		emit(2, a & 0xff, a >> 8);
	}
}

static void test_clock_ports(void) {
	card();
	extern uint8_t bnk0[65536];
	const uint16_t at = 0xf000;
	machine_init(&host_platform);
	unsigned sets = host_time_sets;
	// 22.10.2026 (day 17827 = 45A3H) 13:45:30, as CP/M 3's BIOS writes it:
	// the day number, then hours, minutes and seconds in BCD.
	z80.n = 0;
	emit(1, 0xf3); // DI
	clock_write(3, 0xa3);
	clock_write(4, 0x45);
	clock_write(2, 0x13);
	clock_write(1, 0x45);
	clock_write(0, 0x30);
	// Ignored: out of range, not BCD, the date registers.
	clock_write(2, 0x24);
	clock_write(1, 0x5a);
	clock_write(6, 0x01);
	clock_read_all(at);
	emit(4, 0x3e, 255, 0xd3, 65); // binary
	clock_read_all((uint16_t)(at + 8));
	emit(4, 0x3e, 255, 0xd3, 65); // BCD again
	run_program();
	CHECK_EQ(host_time_sets - sets, 4); // the write to 3 only waits for 4's
	CHECK_EQ((host_time_offset_us + host_clock_us()) / 1000000u, 17827u * DATETIME_DAY + 13 * 3600 + 45 * 60 + 30);
	// The year is 126 (- 1900), in BCD only its last two digits, as rtc80.c's.
	static const uint8_t bcd[8] = {0x30, 0x45, 0x13, 0xa3, 0x45, 0x22, 0x09, 0x26};
	static const uint8_t binary[8] = {30, 45, 13, 0xa3, 0x45, 22, 9, 126};
	CHECK(memcmp(bnk0 + at, bcd, 8) == 0);
	CHECK(memcmp(bnk0 + at + 8, binary, 8) == 0);

	// A day number past the count's end, and day 0, are ignored.
	z80.n = 0;
	emit(1, 0xf3);
	clock_write(3, 0x2f); // 49711 = C22FH
	clock_write(4, 0xc2);
	clock_write(3, 0x00);
	clock_write(4, 0x00);
	run_program();
	CHECK_EQ(host_time_sets - sets, 4);

	// Without time_set the clock cannot be set; without time_get it reads
	// 1.1.2026 plus the time since power-on.
	machine_platform_t old = host_platform;
	old.time_get = NULL;
	old.time_set = NULL;
	machine_init(&old);
	z80.n = 0;
	emit(1, 0xf3);
	clock_write(4, 0x45);
	clock_read_all(at);
	run_program();
	CHECK_EQ(host_time_sets - sets, 4);
	// (The host's clock counts from its boot.)
	unsigned days = bnk0[at + 3] | bnk0[at + 4] << 8;
	unsigned want = (unsigned)((DATETIME_DEFAULT_DAYS + host_clock_us() / 1000000u / DATETIME_DAY) & 0xffff);
	CHECK(days == want || days + 1 == want);
	machine_init(&host_platform);
}

// HWINFO.COM (src/machine/cpm/hwinfo.asm, bd 1ls.10) under CP/M 2.2 and 3,
// with the host's records (machine_host.c), and on a machine without port 12.
static void hwinfo_report_checks(void) {
	CHECK(strstr(screen, "Firmware         Host test firmware\r\n") != NULL);
	CHECK(strstr(screen, "Board            host-board\r\n") != NULL);
	CHECK(strstr(screen, "CPU              yes      RP2350A at 400 MHz, 4 MB flash\r\n") != NULL);
	CHECK(strstr(screen, "PSRAM            missing  none answered on CS1 (GP8)\r\n") != NULL);
	CHECK(strstr(screen, "USB stick        no       none\r\n") != NULL);
	CHECK(strstr(screen, "Real-time clock  yes      DS3231 on I2C1: GP10 SDA, GP11 SCL\r\n") != NULL);
	CHECK(strstr(screen, "Planned thing    planned  GP21: not supported yet\r\n") != NULL);
	CHECK(strstr(screen, "Future thing     ?        a status HWINFO does not know\r\n") != NULL);
	// Wrapped at 79 columns, the rest under the detail column.
	CHECK(strstr(screen, "SD card          yes      SDHC/SDXC, 29.7 GB; SPI0: GP4 MISO, GP5 CS, GP6 SCK,\r\n"
		"                          GP7 MOSI\r\n") != NULL);
	// In item order.
	const char *cpu = strstr(screen, "CPU "), *rtc = strstr(screen, "Real-time"), *rgb = strstr(screen, "Planned thing"),
		*future = strstr(screen, "Future");
	CHECK(cpu && rtc && rgb && future && cpu < rtc && rtc < rgb && rgb < future);
}

static void test_hwinfo_tool(void) {
	card();
	drives_unmount_all();
	CHECK_EQ(diskimg_install(diskimg_find("CPM22"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(drives_mount(0, "CPM22"), DRIVES_OK);
	clear_screen();
	machine_init(&host_platform);
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(cpm("HWINFO", "Real-time clock"));
	hwinfo_report_checks();
	CHECK(strstr(screen, "No hardware information") == NULL);

	machine_platform_t old = host_platform;
	old.hwinfo = NULL;
	clear_screen();
	machine_init(&old);
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(cpm("HWINFO", "No hardware information here"));
	CHECK(strstr(screen, "Firmware") == NULL);
	machine_init(&host_platform);
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);

	// A page at a time: 23 lines, the command line's first, then
	// -- More -- on the 24th; a key clears it for the next 23.
	host_hwinfo_extra = 50;
	clear_screen();
	CHECK(type("HWINFO\r"));
	CHECK_EQ(run_until("-- More --", 10), MACHINE_RUNNING);
	unsigned lines = 0;
	for (const char *p = screen; (p = strstr(p, "\r\n")) != NULL; p += 2) {
		++lines;
	}
	CHECK_EQ(lines, 23); // the command's echo and 22 of HWINFO's
	CHECK(strstr(screen, "Extra 11 ") != NULL && strstr(screen, "Extra 12 ") == NULL);
	clear_screen();
	CHECK(type(" "));
	CHECK_EQ(run_until("-- More --", 10), MACHINE_RUNNING);
	CHECK(strncmp(screen, "\r          \r", 12) == 0); // the prompt erased
	lines = 0;
	for (const char *p = screen; (p = strstr(p, "\r\n")) != NULL; p += 2) {
		++lines;
	}
	CHECK_EQ(lines, 23);
	CHECK(strstr(screen, "Extra 12 ") != NULL && strstr(screen, "Extra 34 ") != NULL && strstr(screen, "Extra 35 ") == NULL);
	// Q stops it.
	clear_screen();
	CHECK(type("q"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, "Extra 35") == NULL && strstr(screen, "Future") == NULL);
	// The last page ends without one.
	clear_screen();
	CHECK(type("HWINFO\r"));
	CHECK_EQ(run_until("-- More --", 10), MACHINE_RUNNING);
	CHECK(type("\r"));
	CHECK_EQ(run_until("-- More --", 10), MACHINE_RUNNING);
	clear_screen();
	CHECK(type("\r"));
	CHECK_EQ(run_until("\r\nA>", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, "Future thing") != NULL && strstr(screen, "-- More --") == NULL);
	host_hwinfo_extra = 0;
	drives_unmount_all();
}

// ---- the AY-3-8910 (D8h/D0h) and the tick (68/69; bd 1ls.18.4) ----

// In raw Z80 bytes as test_hwinfo_port: registers written and read back
// with the bits they keep, a register the chip does
// not have, the tick, our stereo register (MACHINE_AY_STEREO); reset silences it; without the platform's hooks the
// ports read 0xFF, as with no chip.
static void ay_program(void) {
	z80.n = 0;
	emit(1, 0xf3); // DI
	emit(8, 0x3e, 7, 0xd3, 0xd8, 0x3e, 0x3e, 0xd3, 0xd0); // RC2014: register 7 = 3EH
	emit(5, 0xdb, 0xd0, 0x32, 0x00, 0xf0); // IN A,(D0H); LD (F000H),A
	emit(8, 0x3e, 1, 0xd3, 0xd8, 0x3e, 0xff, 0xd3, 0xd0); // register 1 = FFH
	emit(5, 0xdb, 0xd0, 0x32, 0x01, 0xf0);
	emit(8, 0x3e, 8, 0xd3, 0xd8, 0x3e, 0xff, 0xd3, 0xd0); // register 8 = FFH
	emit(5, 0xdb, 0xd0, 0x32, 0x02, 0xf0);
	emit(4, 0x3e, 20, 0xd3, 0xd8); // register 20
	emit(5, 0xdb, 0xd0, 0x32, 0x03, 0xf0);
	emit(10, 0xdb, 68, 0x32, 0x04, 0xf0, 0xdb, 69, 0x32, 0x05, 0xf0); // the tick, low then high
	emit(8, 0x3e, 16, 0xd3, 0xd8, 0x3e, 0x07, 0xd3, 0xd0); // the stereo register = 7: ACB
	emit(5, 0xdb, 0xd0, 0x32, 0x06, 0xf0);
	run_program();
}

static void test_ay_ports(void) {
	card();
	extern uint8_t bnk0[65536];
	machine_init(&host_platform);
	host_ay_clear();
	ay_program();
	CHECK_EQ(bnk0[0xf000], 0x3e);
	CHECK_EQ(bnk0[0xf001], 0x0f); // 4 bits kept
	CHECK_EQ(bnk0[0xf002], 0x1f);
	CHECK_EQ(bnk0[0xf003], 0xff);
	CHECK_EQ(bnk0[0xf006], 0x33); // ACB picked and in use
	CHECK_EQ(host_ay_writes, 17 + 4); // the reset's 16 and the stereo register, then the program's
	CHECK(host_ay_log[16][0] == MACHINE_AY_STEREO && host_ay_log[16][1] == 0);
	CHECK(host_ay_log[17][0] == 7 && host_ay_log[17][1] == 0x3e);
	CHECK(host_ay_log[18][0] == 1 && host_ay_log[18][1] == 0xff);
	CHECK(host_ay_log[19][0] == 8 && host_ay_log[19][1] == 0xff);
	CHECK(host_ay_log[20][0] == MACHINE_AY_STEREO && host_ay_log[20][1] == 7);
	uint16_t tick = (uint16_t)(bnk0[0xf004] | bnk0[0xf005] << 8);
	CHECK((uint16_t)(host_clock_us() / 1000 - tick) < 1000);
	machine_reset();
	CHECK_EQ(ay_read(&host_ay, 8), 0);
	CHECK_EQ(ay_read(&host_ay, 7), 0);
	CHECK_EQ(ay_read(&host_ay, MACHINE_AY_STEREO), 0x10); // the setting's again: mono

	machine_platform_t none = host_platform;
	none.sound_write = NULL;
	none.sound_read = NULL;
	machine_init(&none);
	host_ay_clear();
	ay_program();
	CHECK_EQ(bnk0[0xf000], 0xff);
	CHECK_EQ(bnk0[0xf002], 0xff);
	CHECK_EQ(bnk0[0xf006], 0xff); // no stereo either
	CHECK_EQ(host_ay_writes, 0);
	machine_init(&host_platform);
}

// ---- The printer (ports 5/6; bd wt6.1) ----

// In raw Z80 bytes: wait for the status to read ready, then send each of
// "A\r\n\0B" (CR and NUL kept), OUT 5,1 (the end of the job) and 5,2
// (ignored); IN 6 reads 1AH.
static void printer_program(void) {
	static const uint8_t text[] = {'A', '\r', '\n', 0, 'B'};
	z80.n = 0;
	emit(1, 0xf3); // DI
	for (unsigned i = 0; i < sizeof text; ++i) {
		emit(4, 0xdb, MACHINE_PRINTER_STATUS, 0x3c, 0x20); // IN A,(5); INC A; JR NZ,
		emit(1, 0xfb);                                     // back to the IN
		emit(4, 0x3e, text[i], 0xd3, MACHINE_PRINTER_DATA);
	}
	emit(4, 0x3e, MACHINE_PRINTER_END, 0xd3, MACHINE_PRINTER_STATUS);
	emit(4, 0x3e, 2, 0xd3, MACHINE_PRINTER_STATUS);
	emit(5, 0xdb, MACHINE_PRINTER_DATA, 0x32, 0x00, 0xf0); // IN A,(6); LD (F000H),A
	emit(5, 0xdb, MACHINE_PRINTER_STATUS, 0x32, 0x01, 0xf0);
	run_program();
}

static void test_printer_port(void) {
	card();
	extern uint8_t bnk0[65536];
	machine_init(&host_platform);
	host_printer_clear();
	host_printer_busy = 3;
	printer_program();
	CHECK_EQ(host_printed_len, 5);
	CHECK(memcmp(host_printed, "A\r\n\0B", 5) == 0);
	CHECK_EQ(host_printer_waits, 4 * 3 + 1); // after each byte, the last by the IN at the end
	CHECK_EQ(bnk0[0xf001], MACHINE_PRINTER_BUSY);
	CHECK_EQ(host_printer_ends, 1);
	CHECK_EQ(bnk0[0xf000], 0x1a);
	host_printer_busy = 0;

	machine_platform_t none = host_platform; // no printer: always ready, nowhere
	none.printer_out = NULL;
	none.printer_ready = NULL;
	none.printer_end = NULL;
	machine_init(&none);
	host_printer_clear();
	printer_program();
	CHECK_EQ(host_printed_len, 0);
	CHECK_EQ(bnk0[0xf001], MACHINE_PRINTER_READY);
	machine_init(&host_platform);
}

// ---- SIO2's rate (port 14, MACHINE_SERIAL_RATE; bd c2d) ----

// In raw Z80 bytes: the code in use, 9600 set, 110 refused (below the
// UART's slowest), 16 ignored, 0 back to SET-UP's; without the hooks the
// port reads 0xFF.
static void rate_program(void) {
	z80.n = 0;
	emit(1, 0xf3); // DI
	emit(5, 0xdb, MACHINE_SERIAL_RATE, 0x32, 0x00, 0xf0); // IN A,(0EH); LD (F000H),A
	emit(4, 0x3e, 14, 0xd3, MACHINE_SERIAL_RATE); // 9600
	emit(5, 0xdb, MACHINE_SERIAL_RATE, 0x32, 0x01, 0xf0);
	emit(4, 0x3e, 3, 0xd3, MACHINE_SERIAL_RATE); // 110
	emit(5, 0xdb, MACHINE_SERIAL_RATE, 0x32, 0x02, 0xf0);
	emit(4, 0x3e, 16, 0xd3, MACHINE_SERIAL_RATE);
	emit(5, 0xdb, MACHINE_SERIAL_RATE, 0x32, 0x03, 0xf0);
	emit(4, 0x3e, 0, 0xd3, MACHINE_SERIAL_RATE); // SET-UP's
	emit(5, 0xdb, MACHINE_SERIAL_RATE, 0x32, 0x04, 0xf0);
	run_program();
}

static void test_rate_port(void) {
	card();
	extern uint8_t bnk0[65536];
	machine_init(&host_platform);
	host_aux_rate_sets = 0;
	rate_program();
	CHECK_EQ(bnk0[0xf000], 0); // 115200: no code
	CHECK_EQ(bnk0[0xf001], 14);
	CHECK_EQ(bnk0[0xf002], 14); // still 9600
	CHECK_EQ(bnk0[0xf003], 14);
	CHECK_EQ(bnk0[0xf004], 0);
	CHECK_EQ(host_aux_rate_sets, 4); // run_program's reset, then the program's three
	CHECK_EQ(host_aux_rate, 115200);
	host_aux_rate = 19200;
	machine_reset();
	CHECK_EQ(host_aux_rate, 115200); // the reset's back to SET-UP's

	machine_platform_t none = host_platform;
	none.aux_rate = NULL;
	none.aux_set_rate = NULL;
	machine_init(&none);
	host_aux_rate_sets = 0;
	rate_program();
	CHECK_EQ(bnk0[0xf000], 0xff);
	CHECK_EQ(bnk0[0xf001], 0xff);
	CHECK_EQ(host_aux_rate_sets, 0);
	machine_init(&host_platform);
}

// Channel ch's tone periods as written since host_ay_clear: one when its
// coarse register is written, 0s (QUIET) left out.
static unsigned ay_periods(unsigned ch, uint16_t *out, unsigned max) {
	unsigned n = 0, fine = 0;
	for (size_t i = 0; i < host_ay_writes && i < HOST_AY_LOG; ++i) {
		unsigned reg = host_ay_log[i][0], v = host_ay_log[i][1];
		if (reg == 2 * ch) {
			fine = v;
		} else if (reg == 2 * ch + 1 && (fine | v << 8) != 0 && n < max) {
			out[n++] = (uint16_t)(fine | v << 8);
		}
	}
	return n;
}

// A chip without our stereo register (older firmware): it reads 0xFF.
static uint8_t old_sound_read(uint8_t reg) {
	return reg == MACHINE_AY_STEREO ? 0xff : host_platform.sound_read(reg);
}

// AYTEST (src/machine/cpm/aytest.asm) under CP/M 2.2: the chip found on
// RC2014's ports, the scale and the chords' periods and how long they
// take, the noise sweep, a key stopping the envelopes with the chip
// silenced, the stereo layout stepped by S and A, B, C in turn, put back
// at the end; without the stereo register no S; without the chip it says
// so.
static void test_aytest_tool(void) {
	card();
	drives_unmount_all();
	CHECK_EQ(diskimg_install(diskimg_find("CPM22"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(drives_mount(0, "CPM22"), DRIVES_OK);
	clear_screen();
	machine_init(&host_platform);
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	clear_screen();
	CHECK(type("AYTEST\r"));
	CHECK_EQ(run_until("Choice: ", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, "the chip on ports D8h/D0h (RC2014)") != NULL);
	CHECK(strstr(screen, "S Stereo: mono (SET-UP's)\r\nChoice: ") != NULL);

	static const uint16_t scale[] = {440, 392, 349, 330, 294, 262, 233, 220};
	uint16_t got[16];
	host_ay_clear();
	clear_screen();
	uint64_t start = host_clock_us();
	CHECK(type("1"));
	CHECK_EQ(run_until("Choice: ", 10), MACHINE_RUNNING);
	CHECK(host_clock_us() - start >= 8 * 300000); // 300 ms a note
	CHECK(strstr(screen, "Scale on A: C D E F G A B C \r\n") != NULL);
	CHECK_EQ(ay_periods(0, got, 16), 8);
	CHECK(memcmp(got, scale, sizeof scale) == 0);

	static const uint16_t chord_b[] = {349, 262, 233, 175}, chord_c[] = {294, 220, 196, 147};
	host_ay_clear();
	clear_screen();
	CHECK(type("2"));
	CHECK_EQ(run_until("Choice: ", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, "Chords on A, B, C: C F G C \r\n") != NULL);
	CHECK_EQ(ay_periods(1, got, 16), 4);
	CHECK(memcmp(got, chord_b, sizeof chord_b) == 0);
	CHECK_EQ(ay_periods(2, got, 16), 4);
	CHECK(memcmp(got, chord_c, sizeof chord_c) == 0);

	host_ay_clear();
	CHECK(type("3"));
	CHECK_EQ(run_until("Choice: ", 10), MACHINE_RUNNING);
	unsigned want = 31, bad = 0;
	for (size_t i = 0; i < host_ay_writes; ++i) {
		if (host_ay_log[i][0] == 6 && host_ay_log[i][1] != 0) {
			bad += host_ay_log[i][1] != want--;
		}
	}
	CHECK_EQ(bad, 0);
	CHECK_EQ(want, 0); // 31 down to 1

	// The envelopes take 16 s: a key after the third shape stops them.
	host_ay_clear();
	clear_screen();
	CHECK(type("4"));
	CHECK_EQ(run_until("Shape  2", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, "Shape  0  \\_______\r\n") != NULL && strstr(screen, "Shape  1") != NULL);
	CHECK(type(" "));
	CHECK_EQ(run_until("Choice: ", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, " -- stopped") != NULL && strstr(screen, "Shape 15") == NULL);
	CHECK_EQ(ay_read(&host_ay, 8), 0); // silenced
	CHECK_EQ(ay_read(&host_ay, 7), 0x3f);

	// S: mono picked here, then ABC; A, B and C in turn where ABC puts them.
	clear_screen();
	CHECK(type("s"));
	CHECK_EQ(run_until("Choice: ", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, "S Stereo: mono (picked here)") != NULL);
	CHECK_EQ(ay_read(&host_ay, MACHINE_AY_STEREO), 0x11);
	clear_screen();
	CHECK(type("S"));
	CHECK_EQ(run_until("Choice: ", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, "S Stereo: ABC (A left, B center, C right) (picked here)") != NULL);
	CHECK_EQ(ay_stereo(&host_ay), AY_STEREO_ABC);
	host_ay_clear();
	clear_screen();
	start = host_clock_us();
	CHECK(type("6"));
	CHECK_EQ(run_until("Choice: ", 10), MACHINE_RUNNING);
	CHECK(host_clock_us() - start >= 3 * 1000000); // a second each
	CHECK(strstr(screen, "A, B, C in turn: A left  B center  C right  \r\n") != NULL);
	for (unsigned ch = 0; ch < 3; ++ch) {
		CHECK_EQ(ay_periods(ch, got, 16), 1);
		CHECK_EQ(got[0], 262);
	}
	CHECK(type("q"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK_EQ(ay_read(&host_ay, MACHINE_AY_STEREO), 0x10); // SET-UP's again, as found

	// Older firmware: no S line, A, B, C in turn as mono.
	machine_platform_t old = host_platform;
	old.sound_read = old_sound_read;
	machine_init(&old);
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	clear_screen();
	CHECK(type("AYTEST\r"));
	CHECK_EQ(run_until("Choice: ", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, "S Stereo") == NULL);
	clear_screen();
	CHECK(type("s6"));
	CHECK_EQ(run_until("Choice: ", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, "A, B, C in turn: A both  B both  C both  \r\n") != NULL);
	CHECK(type("q"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);

	machine_platform_t none = host_platform;
	none.sound_write = NULL;
	none.sound_read = NULL;
	clear_screen();
	machine_init(&none);
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(cpm("AYTEST", "No AY-3-8910 on ports D8h/D0h."));
	machine_init(&host_platform);
	drives_unmount_all();
}

// A PSG file's register writes (register, value) in order, at most max,
// and in frames[i] the frame write i is in; the count.
static size_t psg_writes(const char *name, uint8_t (*out)[2], unsigned *frames, size_t max) {
	char path[512];
	snprintf(path, sizeof path, "%s/%s", TUNES_DIR, name);
	FILE *f = fopen(path, "rb");
	CHECK(f != NULL);
	if (!f) {
		return 0;
	}
	static uint8_t data[65536];
	size_t len = fread(data, 1, sizeof data, f);
	fclose(f);
	CHECK(len > 16 && memcmp(data, "PSG\x1a", 4) == 0);
	size_t n = 0;
	unsigned frame = 0;
	for (size_t i = 16; i < len && data[i] != 0xfd && n < max;) {
		if (data[i] == 0xff) {
			++frame;
			++i;
		} else if (data[i] == 0xfe) {
			frame += 4u * data[i + 1];
			i += 2;
		} else {
			out[n][0] = data[i];
			out[n][1] = data[i + 1];
			frames[n++] = frame;
			i += 2;
		}
	}
	return n;
}

// AYPLAY (src/machine/cpm/ayplay.asm, bd 1ls.18.10) under CP/M 2.2: the
// usage lists the tunes; JACQUES in ABC plays the file's writes in order
// at 50 frames a second, shows the time, stops on Q with the chip
// silenced and the layout put back; a missing file, a bad option.
static void test_ayplay_tool(void) {
	card();
	drives_unmount_all();
	CHECK_EQ(diskimg_install(diskimg_find("CPM22"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(drives_mount(0, "CPM22"), DRIVES_OK);
	clear_screen();
	machine_init(&host_platform);
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	clear_screen();
	CHECK(cpm("AYPLAY", "PSG files here:"));
	CHECK(strstr(screen, "  KOROBEIN.PSG\r\n") != NULL && strstr(screen, "  JACQUES.PSG\r\n") != NULL
		&& strstr(screen, "  ODE.PSG\r\n") != NULL);

	static uint8_t want[8192][2];
	static unsigned frames[8192];
	size_t n = psg_writes("jacques.psg", want, frames, 8192);
	CHECK(n > 100);
	clear_screen();
	host_ay_clear();
	CHECK(type("AYPLAY JACQUES ABC\r"));
	CHECK_EQ(run_until("(Q stops)", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, "Playing JACQUES.PSG in ABC stereo (Q stops)") != NULL);
	CHECK_EQ(ay_stereo(&host_ay), AY_STEREO_ABC);
	uint64_t start = host_clock_us();
	CHECK_EQ(run_until("  0:02", 10), MACHINE_RUNNING);
	uint64_t took = host_clock_us() - start;
	CHECK(type("q"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, " -- stopped") != NULL);
	// The probe's 2, the layout, QUIET's 15; at the end QUIET and the
	// layout put back.
	const size_t first = 2 + 1 + 15;
	CHECK(host_ay_writes > first + 16 && host_ay_writes < HOST_AY_LOG);
	size_t played = host_ay_writes - first - 16;
	CHECK(played > 20 && played < n);
	size_t bad = 0;
	for (size_t i = 0; i < played && i < n; ++i) {
		bad += host_ay_log[first + i][0] != want[i][0] || host_ay_log[first + i][1] != want[i][1];
	}
	CHECK_EQ(bad, 0);
	// Two seconds shown after 100 frames, in about 2 s: the writes up to
	// there played (the stop comes a little later), none much past it.
	CHECK(frames[played] >= 100 && frames[played - 1] < 125);
	CHECK(took > 1500000 && took < 2600000);
	CHECK(host_ay_log[host_ay_writes - 1][0] == MACHINE_AY_STEREO && host_ay_log[host_ay_writes - 1][1] == 0);
	CHECK_EQ(ay_read(&host_ay, 8), 0);
	CHECK_EQ(ay_read(&host_ay, 7), 0x3f);

	CHECK(cpm("AYPLAY NOPE", "No such file."));
	CHECK(cpm("AYPLAY ODE LOUD", "Unknown option."));
	CHECK(cpm("AYPLAY AYPLAY.COM", "Not a PSG file."));
	machine_init(&host_platform);
	drives_unmount_all();
}

// ---- CP/M 3 (picosim's banked system: CPM31, CPM32; bd f8w) ----

// Booted by mounting its disks on A: and B:, no setting: the boot ROM
// loads whatever A: holds. Its PROFILE.SUB ends with VT100DYN's banner.
static void cpm3_boot(void) {
	clear_screen();
	machine_reset();
	CHECK_EQ(run_until("RSX loaded and initialized.", 30), MACHINE_RUNNING);
	const char *banner = strstr(screen, "RSX loaded and initialized.");
	if (!banner || !strstr(banner, "A>")) { // the prompt may have come with it
		CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	}
}

static void test_boot_cpm3(void) {
	card();
	drives_unmount_all();
	CHECK_EQ(diskimg_install(diskimg_find("CPM31"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(diskimg_install(diskimg_find("CPM32"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(drives_mount(0, "CPM31"), DRIVES_OK);
	CHECK_EQ(drives_mount(1, "CPM32"), DRIVES_OK);
	cpm3_boot();
	CHECK(strstr(screen, "CP/M V3.0 Loader") != NULL);
	CHECK(strstr(screen, "61K TPA") != NULL);
	CHECK(strstr(screen, "Banked BIOS") != NULL);
	// PROFILE.SUB's VT100DYN loads, without its help, and no SETDEF
	// runs (bd f8w.9):
	CHECK(strstr(screen, "RSX loaded and initialized.") != NULL);
	CHECK(strstr(screen, "DEVICE CONSOLE") == NULL);
	CHECK(strstr(screen, "Drive Search Path") == NULL);
	// the BIOS sets SETDEF's defaults.
	CHECK(cpm("SETDEF", "2nd Drive            - A:"));
	CHECK(strstr(screen, "3rd Drive            - B:") != NULL);
	CHECK(strstr(screen, "Search Order         - COM, SUB") != NULL);
	CHECK(strstr(screen, "Temporary Drive      - B:") != NULL);
	CHECK(strstr(screen, "Program Name Display - Off") != NULL);
	CHECK(cpm("TYPE README.TXT [NO PAGE]", "Temporary drive     B:"));
	// CPM32 is an 8 MB disk.
	CHECK(cpm("SHOW B:[DRIVE]", " 8,160: Kilobyte Drive  Capacity"));
	CHECK(cpm("DATE", "/20"));
	CHECK(cpm("DIR B:X*.COM", "XPIP     COM"));
	// The user number shows in the prompt.
	clear_screen();
	CHECK(type("USER 3\r"));
	CHECK_EQ(run_until("3A>", 10), MACHINE_RUNNING);
	CHECK(cpm("USER 0", "")); // back to A>
	// ^C: a warm boot reloads CCP.COM.
	clear_screen();
	CHECK(type("\x03"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(cpm("DIRSYS CCP.COM", "CCP      COM")); // a system file
	CHECK(cpm("SETDEF", "Temporary Drive      - B:")); // kept
	// MEM: programs in bank 1, the system in bank 0, bank 2 free.
	CHECK(cpm("MEM", "CP/M 3.1"));
	// The TPA ends below VT100DYN's RSX, under the BDOS.
	CHECK(strstr(screen, "TPA     0100H-F205H: 61702 bytes (60K)") != NULL);
	CHECK(strstr(screen, "Memory  160K: bank 0 64K, banks 1-2 48K each (C000H-FFFFH common)") != NULL);
	CHECK(strstr(screen, "Bank 0  the system: banked BDOS and BIOS, disk buffers") != NULL);
	CHECK(strstr(screen, "Bank 1  the TPA (programs)") != NULL);
	CHECK(strstr(screen, "Bank 2  not used by CP/M") != NULL);
	// MEM T tests only bank 2: 0 and 1 are CP/M 3's.
	CHECK(cpm("MEM T", "Bank 2  ok"));
	CHECK(strstr(screen, "Bank 1  ok") == NULL);

	// README.TXT's way of changing a default: a SETDEF line put in
	// PROFILE.SUB with ED, run at the next cold boot.
	clear_screen();
	CHECK(type("ED PROFILE.SUB\r"));
	CHECK_EQ(run_until(": *", 10), MACHINE_RUNNING); // ED numbers lines
	const struct {
		const char *keys, *prompt;
	} ed[] = {
		{"#A\r", ": *"},
		{"BI\r", ":  "}, // inserting
		{"SETDEF [TEMPORARY=A]\r", ":  "},
		{"\x1a", ": *"},
		{"E\r", "A>"},
	};
	for (unsigned i = 0; i < sizeof ed / sizeof ed[0]; ++i) {
		clear_screen();
		CHECK(type(ed[i].keys));
		CHECK_EQ(run_until(ed[i].prompt, 10), MACHINE_RUNNING);
	}
	cpm3_boot();
	CHECK(strstr(screen, "Temporary Drive      - A:") != NULL);
	CHECK(cpm("SETDEF", "Temporary Drive      - A:"));
	CHECK(strstr(screen, "3rd Drive            - B:") != NULL); // the rest as before
}

// DATE SET under CP/M 3 sets the machine's clock through our BIOS's TIME
// (C = 0FFH: ports 65/66), and DATE reads it back (bd 1ls.6.1).
static void test_cpm3_date(void) {
	card();
	drives_unmount_all();
	CHECK_EQ(drives_mount(0, "CPM31"), DRIVES_OK);
	CHECK_EQ(drives_mount(1, "CPM32"), DRIVES_OK);
	cpm3_boot();
	unsigned sets = host_time_sets;
	static const char *const steps[][2] = {
		{"DATE SET\r", "(MM/DD/YY): "},
		{"10/22/26\r", "(HH:MM:SS): "},
		{"13:45:00\r", "Press any key to set time"},
		{" ", "A>"},
	};
	for (unsigned i = 0; i < sizeof steps / sizeof steps[0]; ++i) {
		clear_screen();
		CHECK(type(steps[i][0]));
		CHECK_EQ(run_until(steps[i][1], 10), MACHINE_RUNNING);
	}
	CHECK(host_time_sets > sets);
	uint32_t now = (uint32_t)((host_time_offset_us + host_clock_us()) / 1000000u);
	uint32_t want = 17827u * DATETIME_DAY + 13 * 3600 + 45 * 60; // 22.10.2026 13:45:00
	CHECK(now >= want && now < want + 5);
	CHECK(cpm("DATE", "Thu 10/22/2026 13:45:0"));
	drives_unmount_all();
}

// COPYSYS from DRI's source with our changes (bd y6u.16): CPM31's system
// tracks and CPM3.SYS copied to a blank 8" floppy on C:; drives without
// system tracks (CPM32, an 8 MB disk on B:, and nothing on D:) and names
// past H: refused while the tracks are copied; Return for the source is
// the current drive, checked; a bad name during CPM3.SYS's copy is asked
// again (DRI's wrote the system tracks then).
static void test_cpm3_copysys(void) {
	card();
	drives_unmount_all();
	CHECK_EQ(diskimg_install(diskimg_find("CPM31"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(diskimg_install(diskimg_find("CPM32"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(diskimg_install(diskimg_find("EMPTY"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(drives_mount(0, "CPM31"), DRIVES_OK);
	CHECK_EQ(drives_mount(1, "CPM32"), DRIVES_OK);
	CHECK_EQ(drives_mount(2, "EMPTY"), DRIVES_OK);
	cpm3_boot();
	static const char nosys[] = "ERROR: No system tracks there (8-inch floppies only)";
	static const char badname[] = "ERROR: Invalid drive name (Use A through H)";
	static const struct {
		const char *keys, *prompt, *also;
	} steps[] = {
		{"COPYSYS\r", "Source drive name (or return for default) ", "CP/M 3 COPYSYS - Version 3.0"},
		{"B", "Source drive name (or return for default) ", nosys},
		{"D", "Source drive name (or return for default) ", nosys},
		{"I", "Source drive name (or return for default) ", badname},
		{"\r", "Source on A then type return ", NULL}, // the current drive
		{"\r", "Destination drive name (or return to reboot) ", "Function complete"},
		{"B", "Destination drive name (or return to reboot) ", nosys},
		{"D", "Destination drive name (or return to reboot) ", nosys},
		{"C", "Destination on C then type return ", NULL},
		{"\r", "Do you wish to copy CPM3.SYS? ", "Function complete"},
		{"Y", "Source drive name (or return for default) ", NULL},
		{"A", "Source on A then type return ", NULL},
		{"\r", "Destination drive name (or return to reboot) ", "Function complete"},
		{"I", "Destination drive name (or return to reboot) ", badname},
		{"C", "Destination on C then type return ", NULL},
		{"\r", "\r\nA>", "Function complete"},
	};
	for (unsigned i = 0; i < sizeof steps / sizeof steps[0]; ++i) {
		clear_screen();
		CHECK(type(steps[i].keys));
		if (run_until(steps[i].prompt, 30) != MACHINE_RUNNING) {
			fprintf(stderr, "step %u: no \"%s\" in:\n%s\n", i, steps[i].prompt, screen);
			CHECK(false);
		}
		if (steps[i].also && !strstr(screen, steps[i].also)) {
			fprintf(stderr, "step %u: no \"%s\" in:\n%s\n", i, steps[i].also, screen);
			CHECK(false);
		}
	}
	CHECK(strstr(screen, "Do you wish") == NULL); // not asked twice
	CHECK(cpm("DIR B:X*.COM", "XPIP     COM")); // B: untouched
	CHECK(cpm("DIR C:", "CPM3     SYS"));
	CHECK(drives_flush());
	static uint8_t from[2 * 26 * 128], to[sizeof from];
	CHECK(system_tracks("/DISKS80/CPM31.DSK", from));
	CHECK(system_tracks("/DISKS80/EMPTY.DSK", to));
	CHECK(memcmp(from, to, sizeof from) == 0);
	// C: now boots up to the CCP, which COPYSYS does not copy.
	CHECK(cpm("PIP C:=CCP.COM[R]", ""));
	drives_unmount_all();
	CHECK_EQ(drives_mount(0, "EMPTY"), DRIVES_OK);
	clear_screen();
	machine_reset();
	CHECK_EQ(run_until("A>", 30), MACHINE_RUNNING);
	CHECK(strstr(screen, "CP/M V3.0 Loader") != NULL);
	CHECK(cpm("DIR", "CPM3     SYS"));
	drives_unmount_all();
}

// XLS, XPIP and XERA under CP/M 3, run from B: through its search path;
// a file over 16 KB (several extents) in and out.
static void test_cpm3_tools(void) {
	card();
	static uint8_t big[20000];
	for (unsigned i = 0; i < sizeof big; ++i) {
		big[i] = (uint8_t)(i * 7 + i / 251);
	}
	drives_unmount_all();
	CHECK_EQ(diskimg_install(diskimg_find("EMPTY"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(drives_mount(0, "CPM31"), DRIVES_OK);
	CHECK_EQ(drives_mount(1, "CPM32"), DRIVES_OK);
	CHECK_EQ(drives_mount(2, "EMPTY"), DRIVES_OK);
	f_mkdir("/XFER");
	put_fat_file("/XFER/BIG.BIN", big, sizeof big);
	cpm3_boot();
	CHECK(cpm("XLS BIG.BIN", "BIG.BIN           20000"));
	CHECK(cpm("XPIP C:=SD:BIG.BIN", "1 copied"));
	CHECK(cpm("DIR C:", "BIG      BIN"));
	CHECK(cpm("XPIP SD:BACK3.BIN=C:BIG.BIN", "1 copied"));
	CHECK(fat_file_is("/XFER/BACK3.BIN", big, sizeof big, 157 * 128));
	CHECK(cpm("XERA SD:BACK3.BIN", "1 erased"));
	CHECK(!fat_file_exists("/XFER/BACK3.BIN"));
	f_unlink("/XFER/BIG.BIN");
	CHECK(cpm("HWINFO", "Real-time clock")); // from CPM31, A:
	hwinfo_report_checks();
	clear_screen();
	CHECK(type("AYTEST\r"));
	CHECK_EQ(run_until("Choice: ", 10), MACHINE_RUNNING);
	CHECK(type("q"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	drives_unmount_all();
}

// CP/M 3: AUXIN:/AUXOUT: are TTY2 from the cold boot, and DEVICE moves the
// console onto it too (bd qtq).
static void test_cpm3_aux(void) {
	card();
	drives_unmount_all();
	CHECK_EQ(diskimg_install(diskimg_find("EMPTY"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(drives_mount(0, "CPM31"), DRIVES_OK);
	CHECK_EQ(drives_mount(1, "CPM32"), DRIVES_OK);
	CHECK_EQ(drives_mount(2, "EMPTY"), DRIVES_OK);
	cpm3_boot();
	CHECK(cpm("DEVICE NAMES", "TTY2"));
	CHECK(cpm("DEVICE VALUES", "AUXIN:  = TTY2"));
	CHECK(strstr(screen, "AUXOUT: = TTY2") != NULL);
	aux_file();
	aux_send("PIP AUX:=C:AUXTEXT.TXT");
	aux_receive("PIP C:FROMAUX.TXT=AUX:");
	// The printer (bd wt6.2): LPT, LST: by default; LST:=NULL prints nothing.
	CHECK(cpm("DEVICE VALUES", "LST:    = LPT"));
	print_send("PIP LST:=C:AUXTEXT.TXT");
	CHECK(cpm("DEVICE LST:=NULL", ""));
	host_printer_clear();
	CHECK(cpm("PIP LST:=C:AUXTEXT.TXT", ""));
	CHECK_EQ(host_printed_len, 0);
	CHECK(cpm("DEVICE LST:=LPT", ""));
	// The console on both: DIR's output goes to the screen and the port.
	CHECK(cpm("DEVICE CONOUT:=TTY1,TTY2", ""));
	aux_len = 0;
	aux_sent[0] = '\0';
	CHECK(cpm("DIR C:", "AUXTEXT  TXT"));
	CHECK(strstr(aux_sent, "AUXTEXT  TXT") != NULL);
	CHECK(cpm("DEVICE CONOUT:=TTY1", ""));
	aux_len = 0;
	aux_sent[0] = '\0';
	CHECK(cpm("DIR C:", "AUXTEXT  TXT"));
	CHECK_EQ(aux_len, 0);
	// TTY2's rate (bd c2d): BOOT found 115200, which has no code; DEVICE
	// sets one through DEVINI, a rate the UART cannot have stays as it was.
	CHECK(cpm("DEVICE TTY2", "Baud Rate:        NONE"));
	CHECK(strstr(screen, "SOFT-BAUD") != NULL);
	CHECK(cpm("DEVICE TTY2[9600]", ""));
	CHECK_EQ(host_aux_rate, 9600);
	CHECK(cpm("DEVICE TTY2", "9600"));
	CHECK(cpm("DEVICE TTY2[110]", ""));
	CHECK_EQ(host_aux_rate, 9600);
	CHECK(cpm("DEVICE TTY2", "9600"));
	CHECK(cpm("DEVICE TTY2[19200]", ""));
	CHECK_EQ(host_aux_rate, 19200);
	machine_reset(); // F11: SET-UP's rate again
	CHECK_EQ(host_aux_rate, 115200);
	drives_unmount_all();
}

// Our banked BIOS (src/machine/cpm/cpm3, bd f8w.4): drives A-H, each of the
// formats port 8 reports; what it writes, CP/M 2.2 reads (the same file
// system layout).
static void test_cpm3_drives(void) {
	card();
	drives_unmount_all();
	CHECK_EQ(diskimg_install(diskimg_find("EMPTY"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(diskimg_install(diskimg_find("Z80TESTS"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(drives_create("C3HD8", DRIVES_HD8, window, sizeof window, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_create("C3HD4", DRIVES_HD4, window, sizeof window, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_mount(0, "CPM31"), DRIVES_OK);
	CHECK_EQ(drives_mount(1, "CPM32"), DRIVES_OK);
	CHECK_EQ(drives_mount(4, "C3HD8"), DRIVES_OK);
	CHECK_EQ(drives_mount(5, "C3HD4"), DRIVES_OK);
	CHECK_EQ(drives_mount(7, "EMPTY"), DRIVES_OK);
	cpm3_boot();
	CHECK(strstr(screen, "Banked BIOS V1.3, drives A-H") != NULL);
	CHECK(strstr(screen, "61K TPA") != NULL);
	CHECK(cpm("DIR E:", "No File"));
	CHECK(cpm("SHOW E:[DRIVE]", " 8,160: Kilobyte Drive  Capacity"));
	CHECK(cpm("SHOW F:[DRIVE]", " 4,080: Kilobyte Drive  Capacity"));
	CHECK(cpm("SHOW H:[DRIVE]", "   243: Kilobyte Drive  Capacity"));
	// Files to and from every format (PIP leaves out system files such as
	// A:'s; XLS is ours, an ordinary file).
	CHECK(cpm("PIP E:MYXLS.COM=B:XLS.COM[V]", ""));
	CHECK(cpm("PIP F:=E:MYXLS.COM[V]", ""));
	CHECK(cpm("PIP H:=F:MYXLS.COM[V]", ""));
	CHECK(cpm("DIR H:MYXLS.COM", "MYXLS    COM"));
	CHECK(strstr(screen, "Verify") == NULL);
	// A program found on E: through the search path.
	CHECK(cpm("SETDEF *,E:", "2nd Drive            - E:"));
	CHECK(cpm("MYXLS NOSUCH.*", "No files"));
	// G: has nothing mounted: a select error.
	CHECK(cpm("DIR G:", "CP/M Error On G: Invalid Drive"));
	// Another image on F: while the system runs: the BIOS sees the new
	// format and the BDOS logs the drive in again.
	CHECK_EQ(drives_mount(5, "Z80TESTS"), DRIVES_OK);
	CHECK(cpm("DIR F:TERMTEST.COM", "TERMTEST COM"));
	CHECK_EQ(drives_mount(5, "C3HD4"), DRIVES_OK);
	CHECK(cpm("DIR F:MYXLS.COM", "MYXLS    COM"));
	// ^C keeps all of it.
	clear_screen();
	CHECK(type("\x03"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(cpm("DIR E:MYXLS.COM", "MYXLS    COM"));
	CHECK(cpm("ERA H:MYXLS.COM", ""));
	// Another image of the same format. Logged in with an empty image,
	// the BDOS must not write to C3HD8 by the empty one's allocation, over
	// MYXLS's blocks (between commands it logs the drive in again; in the
	// middle of a program, port 8's mount count tells the BIOS).
	CHECK_EQ(drives_create("C3HD8B", DRIVES_HD8, window, sizeof window, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_mount(4, "C3HD8B"), DRIVES_OK);
	CHECK(cpm("DIR E:", "No File"));
	CHECK_EQ(drives_mount(4, "C3HD8"), DRIVES_OK);
	static uint8_t junk[8192]; // XPIP: no disk reset first, as PIP does
	memset(junk, 0x76, sizeof junk); // HALT
	f_mkdir("/XFER");
	put_fat_file("/XFER/JUNK.BIN", junk, sizeof junk);
	CHECK(cpm("B:XPIP E:=SD:JUNK.BIN", "1 copied"));
	CHECK(cpm("DIR E:", "E: MYXLS    COM : JUNK     BIN"));
	CHECK(cpm("E:MYXLS NOSUCH.*", "No files")); // still XLS
	CHECK(cpm("ERA E:JUNK.BIN", ""));
	f_unlink("/XFER/JUNK.BIN");
	CHECK_EQ(f_unlink("/DISKS80/C3HD8B.DSK"), FR_OK);
	// CP/M 2.2 reads the hard disks CP/M 3 wrote.
	CHECK_EQ(drives_mount(0, "CPM22"), DRIVES_OK);
	clear_screen();
	machine_reset();
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(cpm("DIR E:", "E: MYXLS    COM"));
	CHECK(cpm("DIR F:", "F: MYXLS    COM"));
	// MEM under CP/M 2.2: everything in bank 0.
	CHECK(cpm("MEM", "CP/M 2.2"));
	CHECK(strstr(screen, "TPA     0100H-E405H: 58118 bytes (56K)") != NULL);
	CHECK(strstr(screen, "Bank 0  the TPA (programs)") != NULL);
	CHECK(strstr(screen, "Bank 1  not used by CP/M") != NULL);
	CHECK(cpm("MEM T", "Bank 1  ok"));
	CHECK(strstr(screen, "Bank 2  ok") != NULL);
	drives_unmount_all();
	CHECK_EQ(f_unlink("/DISKS80/C3HD8.DSK"), FR_OK);
	CHECK_EQ(f_unlink("/DISKS80/C3HD4.DSK"), FR_OK);
}

// Banks given to the machine (as the PSRAM build's, machine_set_banks):
// MEM sees 15, MEM T fills and checks them all, and its last pass (the
// complement of the address and bank pattern) is in that memory.
static void test_mem_banks(void) {
	card();
	static uint8_t psram[MACHINE_MAX_BANKS * MACHINE_BANK_SIZE];
	drives_unmount_all();
	CHECK_EQ(diskimg_install(diskimg_find("CPM22"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(drives_mount(0, "CPM22"), DRIVES_OK);
	machine_set_banks(psram, 99); // at most 15
	clear_screen();
	machine_init(&host_platform);
	CHECK_EQ(machine_banks(), MACHINE_MAX_BANKS);
	CHECK(machine_bank(1) == psram && machine_bank(15) == psram + 14 * MACHINE_BANK_SIZE);
	CHECK(machine_bank(0) == NULL && machine_bank(16) == NULL);
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(cpm("MEM", "Memory  784K: bank 0 64K, banks 1-15 48K each"));
	CHECK(strstr(screen, "Bank 15  not used by CP/M") != NULL);
	CHECK(cpm("MEM T", "Bank 15  ok"));
	CHECK(strstr(screen, "Testing the free banks") != NULL);
	CHECK(strstr(screen, "Bank 1  ok") != NULL);
	CHECK(strstr(screen, "wrong") == NULL);
	bool pattern = true;
	for (unsigned b = 1; b <= MACHINE_MAX_BANKS; ++b) {
		for (unsigned a = 0; a < MACHINE_BANK_SIZE; a += 97) {
			pattern &= machine_bank(b)[a] == (uint8_t)~((a & 0xff) ^ (a >> 8) ^ b);
		}
	}
	CHECK(pattern);
	// Back to the SRAM banks for the tests after this one.
	machine_set_banks(NULL, 0);
	machine_init(&host_platform);
	CHECK_EQ(machine_banks(), 2);
	drives_unmount_all();
}

// ---- MP/M II (picosim's with our XIOS: MPM1, MPM2; bd l1j) ----

// MP/M's prompt has the user number in front of the drive: 0A>.
static bool mpm(const char *line, const char *want) {
	clear_screen();
	CHECK(type(line));
	CHECK(type("\r"));
	CHECK_EQ(run_until("\r\n0A>", 30), MACHINE_RUNNING);
	bool found = strstr(screen, want) != NULL;
	if (!found) {
		fprintf(stderr, "%s: no \"%s\" in:\n%s\n", line, want, screen);
	}
	return found;
}

// MPM1 boots MP/M itself: the boot loader loads MPMLDR from the system
// tracks, which loads MPM.SYS.
static void mpm_boot(void) {
	clear_screen();
	machine_reset();
	CHECK_EQ(run_until("\r\n0A>", 30), MACHINE_RUNNING);
}

// Console 1 (the second serial port): type line there and run until want
// shows on it.
static bool mpm_aux(const char *line, const char *want) {
	aux_len = 0;
	aux_sent[0] = '\0';
	aux_input = line;
	for (int i = 0; i < 300 && !strstr(aux_sent, want); ++i) {
		run_ms(10);
	}
	bool found = strstr(aux_sent, want) != NULL;
	if (!found) {
		fprintf(stderr, "console 1, %s: no \"%s\" in:\n%s\n", line, want, aux_sent);
	}
	return found;
}

// The build's MPM.SYS is made for this machine's two banks (the SRAM
// boards'): banks 1 and 2 and bank 0 below the system, never a bank 3
// (the machine would stop). Our tools run from MPM2, an 8 MB disk.
static void test_boot_mpm(void) {
	card();
	drives_unmount_all();
	CHECK_EQ(diskimg_install(diskimg_find("MPM1"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(diskimg_install(diskimg_find("MPM2"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(drives_mount(0, "MPM1"), DRIVES_OK);
	CHECK_EQ(drives_mount(1, "MPM2"), DRIVES_OK);
	// 22.10.2026 13:45: HWCLOCK sets MP/M's time of day from the clock.
	host_time_offset_us = (17827ull * DATETIME_DAY + 13 * 3600 + 45 * 60) * 1000000u - host_clock_us();
	mpm_boot();
	CHECK(strstr(screen, "MP/M II V2.0 Loader") != NULL);
	CHECK(strstr(screen, "Nmb of consoles     =  2") != NULL);
	CHECK(strstr(screen, "Memseg  Usr  0000H  C000H  Bank 1") != NULL);
	CHECK(strstr(screen, "Memseg  Usr  0000H  C000H  Bank 2") != NULL);
	CHECK(strstr(screen, "Bank 3") == NULL);
	CHECK(strstr(screen, "dvi-feather-terminal: drives A-H") != NULL);
	CHECK(strstr(screen, "MP/M II V2.0\r\n") != NULL);
	CHECK(mpm("TOD", "Thu 10/22/26 13:4"));
	CHECK(mpm("MPMSTAT", "Number of consoles = 02"));
	CHECK(strstr(screen, "Bank = 02H  * Free *") != NULL);
	CHECK(strstr(screen, "Bank = 03H") == NULL);
	CHECK(strstr(screen, "HWClock") != NULL);
	CHECK(mpm("DIR B:XLS.COM", "XLS      COM"));
	CHECK(mpm("STAT B:DSK:", "8,160: Kilobyte Drive  Capacity"));
	CHECK(mpm("B:HWINFO", "Real-time clock"));
	CHECK(mpm("B:MEM", "MP/M"));
	CHECK(mpm("B:MEM T", "MEM T: not under MP/M"));
	// The work disk: our XIOS's source and what GENSYS made from it.
	CHECK(mpm("DIR B:BNKXIOS.*", "BNKXIOS  MAC : BNKXIOS  SPR"));
	CHECK(mpm("DIR B:SYSTEM.DAT", "SYSTEM   DAT"));
	drives_unmount_all();
}

// Our XIOS (src/machine/cpm/mpm, bd l1j.2): drives A-H, each of the
// formats port 8 reports, another image noticed while MP/M runs.
static void test_mpm_drives(void) {
	card();
	drives_unmount_all();
	CHECK_EQ(diskimg_install(diskimg_find("EMPTY"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(diskimg_install(diskimg_find("Z80TESTS"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(drives_create("MPHD8", DRIVES_HD8, window, sizeof window, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_create("MPHD4", DRIVES_HD4, window, sizeof window, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_mount(0, "MPM1"), DRIVES_OK);
	CHECK_EQ(drives_mount(1, "MPM2"), DRIVES_OK);
	CHECK_EQ(drives_mount(4, "MPHD8"), DRIVES_OK);
	CHECK_EQ(drives_mount(5, "MPHD4"), DRIVES_OK);
	CHECK_EQ(drives_mount(7, "EMPTY"), DRIVES_OK);
	mpm_boot();
	CHECK(mpm("STAT E:DSK:", "8,160: Kilobyte Drive  Capacity"));
	CHECK(mpm("STAT F:DSK:", "4,080: Kilobyte Drive  Capacity"));
	CHECK(mpm("STAT H:DSK:", "  243: Kilobyte Drive  Capacity"));
	CHECK(mpm("PIP E:MYXLS.COM=B:XLS.COM[V]", ""));
	CHECK(mpm("PIP F:=E:MYXLS.COM[V]", ""));
	CHECK(mpm("PIP H:=F:MYXLS.COM[V]", ""));
	CHECK(mpm("DIR H:MYXLS.COM", "MYXLS    COM"));
	CHECK(strstr(screen, "Verify") == NULL);
	CHECK(mpm("E:MYXLS NOSUCH.*", "No files"));
	// G: has nothing mounted: a select error.
	CHECK(mpm("DIR G:", "Select"));
	// Another image on F: while MP/M runs, of another format: an error
	// until DSKRESET logs the drive in again (MP/M's ^C of CP/M 2.2).
	CHECK_EQ(drives_mount(5, "Z80TESTS"), DRIVES_OK);
	CHECK(mpm("DIR F:", "Bdos Err On F: Bad Sector"));
	CHECK(mpm("DSKRESET F:", ""));
	CHECK(mpm("DIR F:TERMTEST.COM", "TERMTEST COM"));
	CHECK_EQ(drives_mount(5, "MPHD4"), DRIVES_OK);
	CHECK(mpm("DSKRESET F:", ""));
	CHECK(mpm("DIR F:MYXLS.COM", "MYXLS    COM"));
	CHECK(mpm("F:MYXLS NOSUCH.*", "No files")); // still XLS
	// Another image of the same format on H:, a file written to it, and
	// the first one back: its file is still there, the other's not (the
	// BDOS must not write by the first one's allocation). Writing before
	// DSKRESET fails too.
	CHECK_EQ(drives_create("MPFDB", DRIVES_FLOPPY, window, sizeof window, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_mount(7, "MPFDB"), DRIVES_OK);
	CHECK(mpm("PIP H:OTHER.COM=B:XLS.COM", "NONRECOVERABLE"));
	CHECK(mpm("DSKRESET H:", ""));
	CHECK(mpm("DIR H:", "File not found"));
	CHECK(mpm("PIP H:OTHER.COM=B:XLS.COM", ""));
	CHECK(mpm("DIR H:", "H: OTHER    COM"));
	CHECK_EQ(drives_mount(7, "EMPTY"), DRIVES_OK);
	CHECK(mpm("DSKRESET H:", ""));
	CHECK(mpm("DIR H:", "H: MYXLS    COM"));
	CHECK(strstr(screen, "OTHER") == NULL);
	CHECK_EQ(drives_mount(7, "MPFDB"), DRIVES_OK);
	CHECK(mpm("DSKRESET H:", ""));
	CHECK(mpm("DIR H:", "H: OTHER    COM"));
	CHECK(strstr(screen, "MYXLS") == NULL);
	// CP/M 2.2 reads the hard disks MP/M wrote.
	CHECK_EQ(drives_mount(0, "CPM22"), DRIVES_OK);
	clear_screen();
	machine_reset();
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(cpm("DIR E:", "E: MYXLS    COM"));
	CHECK(cpm("DIR F:", "F: MYXLS    COM"));
	drives_unmount_all();
	CHECK_EQ(f_unlink("/DISKS80/MPHD8.DSK"), FR_OK);
	CHECK_EQ(f_unlink("/DISKS80/MPFDB.DSK"), FR_OK);
	CHECK_EQ(f_unlink("/DISKS80/MPHD4.DSK"), FR_OK);
}

// MPM2's SYSGEN.SUB under MP/M itself: M80, LINK and GENSYS $$A (the
// build's SYSTEM.DAT answers) make MPM.SYS again, which goes to A: and
// boots.
static void test_mpm_sysgen(void) {
	card();
	drives_unmount_all();
	CHECK_EQ(diskimg_install(diskimg_find("MPM1"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(diskimg_install(diskimg_find("MPM2"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(drives_mount(0, "MPM1"), DRIVES_OK);
	CHECK_EQ(drives_mount(1, "MPM2"), DRIVES_OK);
	mpm_boot();
	clear_screen();
	CHECK(type("SUBMIT B:SYSGEN\r"));
	CHECK_EQ(run_until("GENSYS DONE", 120), MACHINE_RUNNING);
	CHECK_EQ(run_until("\r\n0A>", 60), MACHINE_RUNNING);
	CHECK(strstr(screen, "No Fatal error(s)") != NULL);
	CHECK(strstr(screen, "Memseg  Usr  0000H  C000H  Bank 02") != NULL); // GENSYS's two digits
	CHECK(mpm("DIR A:MPM.SYS", "MPM      SYS"));
	mpm_boot();
	CHECK(strstr(screen, "dvi-feather-terminal: drives A-H") != NULL);
	CHECK(mpm("STAT B:DSK:", "8,160: Kilobyte Drive  Capacity"));
	drives_unmount_all();
}

// Programs on both consoles at once, each in its own memory segment:
// console 1's PIP waits for a line while console 0 lists the memory.
// Console 1 starts in user 1 (MP/M's prompt is the user number and the
// drive).
static void mpm_both_consoles(const char *pip_bank) {
	CHECK(mpm_aux("\r", "1A>"));
	CHECK(mpm_aux("PIP\r", "*"));
	CHECK(mpm("MPMSTAT", "Allocated to PIP"));
	if (!strstr(screen, pip_bank)) {
		fprintf(stderr, "no \"%s\" in:\n%s\n", pip_bank, screen);
		CHECK(false);
	}
	CHECK(mpm_aux("\r", "1A>"));
	CHECK(mpm_aux("USER 0\r", "0A>"));
	CHECK(mpm_aux("B:XLS NOSUCH.*\r", "No files"));
	aux_input = NULL;
}

static void test_mpm_consoles(void) {
	card();
	drives_unmount_all();
	CHECK_EQ(drives_mount(0, "MPM1"), DRIVES_OK);
	CHECK_EQ(drives_mount(1, "MPM2"), DRIVES_OK);
	mpm_boot();
	mpm_both_consoles("Bank = 00H  Allocated to PIP"); // the smallest that fits
	// The printer (bd wt6.2): LIST polls while it is busy.
	host_printer_clear();
	host_printer_busy = 3;
	CHECK(mpm("PIP LST:=B:SYSGEN.SUB", ""));
	host_printer_busy = 0;
	CHECK(strstr(host_printed, "gensys $$a\r\n") != NULL);
	CHECK(host_printer_waits > 100);
	drives_unmount_all();
}

// The PSRAM boards' MPM.SYS (mpm7, made by the host tests' build only):
// seven user segments of 48 KB on a machine with 15 banks.
static void test_mpm_psram(void) {
	card();
	static uint8_t psram[MACHINE_MAX_BANKS * MACHINE_BANK_SIZE];
	static uint8_t image[256256];
	FILE *f = fopen(MPM7_DIR "/mpm1.dsk", "rb");
	CHECK(f != NULL);
	if (!f) {
		return;
	}
	size_t len = fread(image, 1, sizeof image, f);
	fclose(f);
	CHECK_EQ(len, sizeof image);
	drives_unmount_all();
	put_fat_file("/DISKS80/MPM1P.DSK", image, sizeof image);
	CHECK_EQ(drives_mount(0, "MPM1P"), DRIVES_OK);
	CHECK_EQ(drives_mount(1, "MPM2"), DRIVES_OK);
	machine_set_banks(psram, MACHINE_MAX_BANKS);
	machine_init(&host_platform);
	mpm_boot();
	CHECK(strstr(screen, "Memseg  Usr  0000H  C000H  Bank 7") != NULL);
	CHECK(strstr(screen, "Bank 0\r\n") != NULL); // the system's only
	CHECK(mpm("MPMSTAT", "Bank = 07H  * Free *"));
	mpm_both_consoles("Bank = 07H  Allocated to PIP"); // the last free one
	CHECK(mpm("B:MEM", "banks 1-15 48K each"));
	machine_set_banks(NULL, 0);
	machine_init(&host_platform);
	CHECK_EQ(machine_banks(), 2);
	drives_unmount_all();
	CHECK_EQ(f_unlink("/DISKS80/MPM1P.DSK"), FR_OK);
}

// The RAM disk (bd 1ls.20): memory given as the largest format that fits,
// listed and mounted as RAMDISK in place of a card image of that name,
// blank at first, kept over unmounts; CP/M 2.2 writes a file to it.
static void test_ramdisk(void) {
	card();
	start_screen(0); // the Drives panel asks about the card
	CHECK_EQ(drives_format_fit(0), DRIVES_NONE);
	CHECK_EQ(drives_format_fit(drives_geometry(DRIVES_FLOPPY)->size - 1), DRIVES_NONE);
	CHECK_EQ(drives_format_fit(drives_geometry(DRIVES_FLOPPY)->size), DRIVES_FLOPPY);
	CHECK_EQ(drives_format_fit(8u * 1024 * 1024 - 15 * MACHINE_BANK_SIZE), DRIVES_HD4); // 8 MB PSRAM
	CHECK_EQ(drives_format_fit(16u * 1024 * 1024 - 15 * MACHINE_BANK_SIZE), DRIVES_HD8);

	drives_unmount_all();
	CHECK_EQ(drives_ramdisk_format(), DRIVES_NONE);
	CHECK_EQ(drives_mount(2, "RAMDISK"), DRIVES_NOT_FOUND);
	CHECK_EQ(drives_image_format("RAMDISK"), DRIVES_NONE);
	static char names[DRIVES_LIST_MAX][DRIVES_NAME_MAX + 1];
	unsigned n = drives_list(names, DRIVES_LIST_MAX);
	for (unsigned i = 0; i < n; ++i) {
		CHECK(strcmp(names[i], "RAMDISK") != 0);
	}

	uint32_t size = drives_geometry(DRIVES_HD4)->size;
	uint8_t *memory = malloc(size);
	CHECK(memory != NULL);
	memset(memory, 0, size);
	drives_set_ramdisk(memory, DRIVES_HD4);
	CHECK_EQ(drives_ramdisk_format(), DRIVES_HD4);
	CHECK(memory[0] == 0xe5 && memory[size - 1] == 0xe5);
	CHECK_EQ(drives_image_format("ramdisk"), DRIVES_HD4);
	CHECK_EQ(drives_list(names, DRIVES_LIST_MAX), n + 1);
	for (unsigned i = 0; i + 1 < n + 1; ++i) {
		CHECK(strcmp(names[i], names[i + 1]) < 0); // sorted, once
	}
	// A card image of that name is not used, nor made.
	CHECK_EQ(drives_create("RAMDISK", DRIVES_FLOPPY, window, sizeof window, NULL, NULL), DRIVES_EXISTS);
	CHECK(!fat_file_exists("/DISKS80/RAMDISK.DSK"));
	put_fat_file("/DISKS80/RAMDISK.DSK", window, 512);
	CHECK_EQ(drives_list(names, DRIVES_LIST_MAX), n + 1);
	CHECK_EQ(drives_image_format("RAMDISK"), DRIVES_HD4);
	CHECK_EQ(f_unlink("/DISKS80/RAMDISK.DSK"), FR_OK);
	// The list full of card images: the RAM disk still in it.
	CHECK_EQ(drives_list(names, 2), 2);
	CHECK(strcmp(names[1], "RAMDISK") == 0 || strcmp(names[0], "RAMDISK") == 0);

	CHECK_EQ(drives_mount(0, "CPM22"), DRIVES_OK);
	CHECK_EQ(drives_mount(2, "ramdisk"), DRIVES_OK);
	CHECK_EQ(drives_mount(3, "RAMDISK"), DRIVES_IN_USE);
	CHECK(strcmp(drives_name(2), "RAMDISK") == 0);
	CHECK_EQ(drives_format(2), DRIVES_HD4);
	uint8_t buf[DRIVES_SECTOR];
	memset(buf, 0x5a, sizeof buf);
	drives_activity();
	CHECK_EQ(drives_write(2, 254, 128, buf), 0);
	CHECK_EQ(drives_read(2, 255, 1, buf), 8); // track out of range
	CHECK_EQ(drives_activity(), 0x04);
	CHECK(memory[size - 1] == 0x5a && memory[size - DRIVES_SECTOR - 1] == 0xe5);
	memset(buf, 0, sizeof buf);
	CHECK_EQ(drives_read(2, 254, 128, buf), 0);
	CHECK(buf[0] == 0x5a && buf[DRIVES_SECTOR - 1] == 0x5a);

	// The Drives panel: in the list, said to be in PSRAM.
	static drivepanel_t p;
	drivepanel_open(&p, &cpm_drivepanel);
	CHECK(p.choice[2] >= 0 && strcmp(p.images[p.choice[2]], "RAMDISK") == 0);
	CHECK(panel_row_has(&p, 4, "4 MB disk in PSRAM, lost at power-off"));
	// Its Disks page: listed, neither renamed nor deleted (bd 5rq).
	CHECK_EQ(panel_keys(&p, "\t"), DRIVEPANEL_REDRAW);
	while (p.disk + 1 < p.n_images && strcmp(p.images[p.disk], "RAMDISK") != 0) {
		panel_keys(&p, "\x1b[B");
	}
	CHECK(panel_row_has(&p, 2 + p.disk - p.disk_top, "4 MB disk in PSRAM  mounted on C:"));
	CHECK_EQ(panel_keys(&p, "r"), DRIVEPANEL_REDRAW);
	CHECK(p.prompt == DRIVEPANEL_PROMPT_NONE);
	CHECK(panel_row_has(&p, DRIVEPANEL_ROWS - 4, "The RAM disk cannot be renamed"));
	CHECK_EQ(panel_keys(&p, "d"), DRIVEPANEL_REDRAW);
	CHECK(panel_row_has(&p, DRIVEPANEL_ROWS - 4, "The RAM disk cannot be deleted"));

	// CP/M 2.2 on it (a hard disk, blank: no system tracks needed).
	clear_screen();
	machine_reset();
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(cpm("DIR C:", "NO FILE"));
	CHECK(cpm("SAVE 3 C:RAM.COM", ""));
	CHECK(cpm("STAT C:RAM.COM", "RAM.COM"));
	// Unmounted and mounted again (as looking at the card again does): kept.
	drives_unmount(2);
	CHECK(drives_name(2) == NULL);
	CHECK_EQ(drives_mount(2, "RAMDISK"), DRIVES_OK);
	clear_screen();
	CHECK(type("\x03"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(cpm("DIR C:", "RAM      COM"));

	// The WS4 starter set (bd 6on) puts WordStar's temporary files on the
	// RAM disk; no WSTEMP made for it.
	drives_set_remove("WS4"); // may be there
	f_unlink("/DISKS80/WSTEMP.DSK");
	static char before[DRIVES_LIST_MAX][DRIVES_NAME_MAX + 1];
	unsigned n_before = drives_list(before, DRIVES_LIST_MAX);
	start_screen(0);
	drivepanel_open(&card_panel, &cpm_drivepanel);
	panel_install(false);
	char images[DRIVES][DRIVES_NAME_MAX + 1];
	CHECK(drives_set_read("WS4", images));
	CHECK(strcmp(images[2], "WS4") == 0 && strcmp(images[7], "RAMDISK") == 0);
	CHECK_EQ(drives_image_format("WSTEMP"), DRIVES_NONE);
	// The built-in disks the install wrote: off the card again.
	static char now[DRIVES_LIST_MAX][DRIVES_NAME_MAX + 1];
	unsigned n_now = drives_list(now, DRIVES_LIST_MAX);
	for (unsigned i = 0; i < n_now; ++i) {
		bool was = false;
		for (unsigned j = 0; j < n_before && !was; ++j) {
			was = strcmp(now[i], before[j]) == 0;
		}
		if (!was) {
			char path[32];
			snprintf(path, sizeof path, "/DISKS80/%s.DSK", now[i]);
			drives_unmount_all();
			CHECK_EQ(f_unlink(path), FR_OK);
		}
	}

	// Taken away: unmounted, and the name is no disk again.
	drives_set_ramdisk(NULL, DRIVES_NONE);
	CHECK(drives_name(2) == NULL);
	CHECK_EQ(drives_mount(2, "RAMDISK"), DRIVES_NOT_FOUND);
	CHECK_EQ(drives_list(names, DRIVES_LIST_MAX), n);
	drives_unmount_all();
	free(memory);
}

// The disk controller refuses a hard-disk image to a system that has not
// asked port 8 about the drive since the reset (bd f8w.7); floppies are
// always served.
static void test_hd_guard(void) {
	card();
	extern uint8_t bnk0[65536];
	const uint16_t cmd = 0x8000, dma = 0x8100, st = 0xf000;
	drives_unmount_all();
	CHECK_EQ(drives_mount(0, "CPM22"), DRIVES_OK);
	drives_result_t made = drives_create("GUARD", DRIVES_HD8, window, sizeof window, NULL, NULL);
	CHECK(made == DRIVES_OK || made == DRIVES_EXISTS);
	CHECK_EQ(drives_mount(2, "GUARD"), DRIVES_OK);
	uint8_t before[DRIVES_SECTOR], after[DRIVES_SECTOR];
	CHECK_EQ(drives_read(2, 1, 1, before), 0);
	machine_init(&host_platform);
	z80.n = 0;
	emit(1, 0xf3);                                     // DI
	emit(4, 0x3e, 0x10, 0xd3, 4);                      // LD A,10H; OUT (4),A: the command block
	emit(4, 0x3e, cmd & 0xff, 0xd3, 4);                // at cmd
	emit(4, 0x3e, cmd >> 8, 0xd3, 4);
	static const uint8_t steps[][2] = {
		{0x22, 0}, {0x42, 1}, // read, write C: (not asked about)
		{0x20, 2},            // read A: (a floppy)
		{0x00, 3},            // ask port 8 about C: (and IN again, below)
		{0x22, 4}, {0x42, 5}, // read, write C:
	};
	for (unsigned i = 0; i < sizeof steps / sizeof steps[0]; ++i) {
		if (steps[i][0]) {
			emit(4, 0x3e, steps[i][0], 0xd3, 4); // LD A,cmd; OUT (4),A
		} else {
			emit(4, 0x3e, 2, 0xd3, 8); // LD A,2; OUT (8),A
		}
		emit(2, 0xdb, steps[i][0] ? 4 : 8);   // IN A,(4) or (8)
		uint16_t at = (uint16_t)(st + steps[i][1]);
		emit(3, 0x32, at & 0xff, at >> 8);    // LD (at),A
		if (!steps[i][0]) {
			emit(2, 0xdb, 8);                       // IN A,(8): the mount count
			emit(3, 0x32, (st + 8) & 0xff, (st + 8) >> 8); // LD (st+8),A
		}
	}
	emit(1, 0x76); // HALT
	CHECK(z80.n <= sizeof z80.code);
	for (int run = 0; run < 2; ++run) { // the second after a reset: asked again
		memcpy(bnk0 + 0xff00, z80.code, z80.n);
		const uint8_t block[4] = {1, 1, dma & 0xff, dma >> 8}; // track 1, sector 1
		memcpy(bnk0 + cmd, block, sizeof block);
		memset(bnk0 + dma, 0x5a, DRIVES_SECTOR);
		memset(bnk0 + st, 0xff, 16);
		machine_reset();
		unsigned slices = 0;
		while (machine_run(10000) == MACHINE_RUNNING && ++slices < 100) {
		}
		CHECK(strstr(machine_stop_reason(), "HALT with interrupts off") != NULL);
		CHECK_EQ(bnk0[st + 0], 2); // refused: no disk
		CHECK_EQ(bnk0[st + 1], 2);
		CHECK_EQ(bnk0[st + 2], 0); // the floppy is read
		CHECK_EQ(bnk0[st + 3], 3); // C: is an 8 MB hard disk
		CHECK_EQ(bnk0[st + 8], drives_mounts(2));
		CHECK_EQ(bnk0[st + 4], 0); // now served
		CHECK_EQ(bnk0[st + 5], 0);
		CHECK_EQ(drives_read(2, 1, 1, after), 0);
		CHECK(memcmp(before, after, sizeof before) == 0);
		CHECK(memcmp(bnk0 + dma, before, sizeof before) == 0);
		CHECK_EQ(drives_mount(2, "GUARD"), DRIVES_OK); // the count moves on
	}
	drives_unmount_all();
}

// ---- TERMTEST (src/machine/cpm/termtest.asm on Z80TESTS) through the terminal ----

static screen_t tscreen;
static term_t tterm;

static void console_to_term(uint8_t c) {
	term_write(&tterm, &c, 1);
}

static void term_replies_to_keys(void *ctx, const uint8_t *data, size_t len) {
	(void)ctx;
	for (size_t i = 0; i < len; ++i) {
		machine_key(data[i]);
	}
}

// The text of a terminal row, trailing blanks dropped.
static const char *trow(unsigned row) {
	static char text[SCREEN_MAX_COLS + 1];
	unsigned len = 0;
	for (unsigned col = 0; col < tscreen.cols; ++col) {
		text[col] = (char)screen_glyph(&tscreen, col, row);
		if (text[col] != ' ') {
			len = col + 1;
		}
	}
	text[len] = '\0';
	return text;
}

static bool trow_check(unsigned row, const char *want, bool whole, int line) {
	const char *got = trow(row);
	bool ok = whole ? strcmp(got, want) == 0 : strstr(got, want) != NULL;
	if (!ok) {
		fprintf(stderr, "%s:%d: row %u \"%s\", want %s\"%s\"\n", __FILE__, line, row, got,
			whole ? "" : "it to contain ", want);
	}
	return ok;
}
#define TROW_IS(row, want) CHECK(trow_check(row, want, true, __LINE__))
#define TROW_HAS(row, want) CHECK(trow_check(row, want, false, __LINE__))
#define TGLYPH(col, row, want) CHECK_EQ(screen_glyph(&tscreen, col, row), want)

static void next_page(void) {
	CHECK(type(" "));
}

static bool page_shown(void) {
	return run_until("back to the menu", 30) == MACHINE_RUNNING;
}

// TERMTEST's pages for personality p (0 VT100, 1 VT52, 2 ADM-3A) on a
// terminal of that type.
static void termtest_pages(unsigned p) {
	static const char *const names[] = {"-- VT100", "-- VT52", "-- ADM-3A"};
	screen_init(&tscreen, 80, PALETTE_TEXT, PALETTE_BACKGROUND);
	term_init(&tterm, &tscreen, 0, 24);
	term_set_reply(&tterm, term_replies_to_keys, NULL);
	if (p == 2) {
		term_set_defaults(&tterm, &(term_defaults_t){.personality = TERM_ADM3A});
	}
	CHECK(type("B:TERMTEST\r"));
	CHECK_EQ(run_until("Choice? ", 30), MACHINE_RUNNING);
	CHECK(type(p == 0 ? "1" : p == 1 ? "2" : "3"));

	// Cursor addressing.
	CHECK(page_shown());
	TROW_HAS(0, "Cursor addressing");
	TROW_HAS(0, names[p]);
	CHECK_EQ(tterm.vt100.vt52, p == 1);
	TGLYPH(10, 2, '+');
	TGLYPH(69, 2, '+');
	TGLYPH(10, 21, '+');
	TGLYPH(69, 21, '+');
	TGLYPH(11, 2, '-');
	TGLYPH(10, 3, '|');
	TGLYPH(69, 20, '|');
	TROW_HAS(11, "center");
	TROW_IS(1, "top left (row 2)");
	TGLYPH(68, 22, 'b');
	TGLYPH(79, 22, 't');
	next_page();

	// Moves: OK on every ??.
	CHECK(page_shown());
	TGLYPH(0, 0, 'O');
	TGLYPH(1, 0, 'K');
	for (unsigned row = 2; row <= 11; ++row) {
		TGLYPH(30, row, 'O');
		TGLYPH(31, row, 'K');
	}
	for (unsigned row = 0; row < 23; ++row) {
		CHECK(strstr(trow(row), "??") == NULL);
	}
	next_page();

	// Erasing.
	CHECK(page_shown());
	TGLYPH(29, 3, 'X');
	TGLYPH(30, 3, ' ');
	TGLYPH(59, 7, 'X');
	TGLYPH(59, 8, 'X');
	TGLYPH(29, 9, 'X');
	TGLYPH(30, 9, ' ');
	TROW_IS(10, "");
	TROW_IS(20, "");
	next_page();

	// Insert and delete line.
	CHECK(page_shown());
	if (p == 1) {
		TROW_HAS(2, "neither");
	} else {
		TROW_IS(4, "line 04");
		TROW_IS(5, "");
		TROW_IS(6, "line 05");
		TROW_IS(9, "line 08");
		TROW_IS(10, "line 11");
		TROW_IS(20, "line 21");
		TROW_IS(21, "");
	}
	next_page();

	// Scrolling.
	CHECK(page_shown());
	if (p == 2) {
		TROW_IS(1, "line 02");
		TROW_IS(21, "line 22");
		TROW_IS(22, "");
	} else {
		TROW_IS(1, "line 01");
		TROW_IS(22, "line 22");
	}
	next_page();

	// Wrapping.
	CHECK(page_shown());
	TGLYPH(75, 4, 'A');
	TGLYPH(79, 4, 'E');
	TROW_IS(5, "FGHIJ <- row 6");
	if (p == 2) {
		TROW_IS(10, "");
		TROW_HAS(11, "After a blank row");
	} else {
		TROW_HAS(10, "follows at once");
	}
	next_page();

	// Line graphics.
	CHECK(page_shown());
	if (p == 2) {
		TROW_HAS(2, "has none");
	} else {
		TGLYPH(10, 4, GLYPH_DEC_GRAPHICS('l'));
		TGLYPH(17, 4, GLYPH_DEC_GRAPHICS('k'));
		TGLYPH(10, 5, GLYPH_DEC_GRAPHICS('x'));
		TGLYPH(12, 5, 'b');
		TGLYPH(17, 6, GLYPH_DEC_GRAPHICS('j'));
		TROW_HAS(8, "lqk");
	}
	next_page();

	// Replies.
	CHECK(page_shown());
	if (p == 0) {
		TROW_HAS(6, "): ESC [ 5 ; 1 1 R");
		TROW_HAS(9, "): ESC [ ? 1 ; 2 c");
	} else if (p == 1) {
		TROW_HAS(4, "): ESC / Z");
	} else {
		TROW_HAS(2, "sends none");
	}
	next_page();

	// Keys, then ^C back to the menu, and Q.
	CHECK_EQ(run_until("Ctrl-C ends", 30), MACHINE_RUNNING);
	CHECK(type("\x1b[A"));
	CHECK_EQ(run_until("1B 5B 41", 30), MACHINE_RUNNING);
	CHECK(type("x"));
	CHECK_EQ(run_until("= 78", 30), MACHINE_RUNNING);
	TROW_IS(2, "ESC [ A   = 1B 5B 41");
	TROW_IS(3, "x   = 78");
	CHECK(type("\x03"));
	CHECK_EQ(run_until("Choice? ", 30), MACHINE_RUNNING);
	CHECK(!tterm.vt100.vt52); // ESC < at the end
	CHECK(type("q"));
	CHECK_EQ(run_until("A>", 30), MACHINE_RUNNING);
}

static void test_termtest(void) {
	card();
	drives_unmount_all();
	CHECK_EQ(diskimg_install(diskimg_find("CPM22"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(diskimg_install(diskimg_find("Z80TESTS"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(drives_mount(0, "CPM22"), DRIVES_OK);
	CHECK_EQ(drives_mount(1, "Z80TESTS"), DRIVES_OK);
	host_cpr_reply = NULL;
	screen_init(&tscreen, 80, PALETTE_TEXT, PALETTE_BACKGROUND);
	term_init(&tterm, &tscreen, 0, 24);
	host_console_hook = console_to_term;
	clear_screen();
	machine_init(&host_platform);
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(cpm("DIR B:TERMTEST.COM", "TERMTEST COM"));
	for (unsigned p = 0; p < 3; ++p) {
		termtest_pages(p);
	}

	// Esc on a page goes back to the menu.
	CHECK(type("B:TERMTEST\r"));
	CHECK_EQ(run_until("Choice? ", 30), MACHINE_RUNNING);
	CHECK(type("1"));
	CHECK(page_shown());
	CHECK(type("\x1b"));
	CHECK_EQ(run_until("Choice? ", 30), MACHINE_RUNNING);
	CHECK(type("q"));
	CHECK_EQ(run_until("A>", 30), MACHINE_RUNNING);
	host_console_hook = NULL;
}

// ---- ALTSCR (src/machine/cpm/altscr.asm on Z80TESTS): the alternate screen ----

// As main.c's: the main screen at up to 132 columns, or it and SET-UP's
// rows at 80.
#define ALT_STASH (SCREEN_STASH_BYTES(24, 132) > SCREEN_STASH_BYTES(24 + SETUP_ROWS, 80) \
	? SCREEN_STASH_BYTES(24, 132) : SCREEN_STASH_BYTES(24 + SETUP_ROWS, 80))
static uint8_t alt_buf[ALT_STASH];
static screen_stash_t alt_stash;

// The main screen as ALTSCR draws it, with "<1049" after the X once the
// first step is done.
static void altscr_main_shown(bool label) {
	for (unsigned r = 1; r <= 22; ++r) {
		char want[80];
		snprintf(want, sizeof want, "Main screen row %u  the quick brown fox jumps over the lazy dog", r);
		if (r != 12) {
			TROW_IS(r - 1, want);
		} else {
			TROW_HAS(r - 1, "Main screen row 12  the quick brown");
		}
	}
	TGLYPH(39, 11, 'X');
	if (label) {
		TROW_HAS(11, "X<1049");
		uint8_t fg, bg;
		screen_colors(&tscreen, 40, 11, &fg, &bg);
		CHECK_EQ(fg, 9); // bold red: the colors ?1049 saved came back
		CHECK(screen_attr(&tscreen, 40, 11) & SCREEN_ATTR_BOLD);
	}
	CHECK(screen_attr(&tscreen, 0, 0) & SCREEN_ATTR_BOLD); // row 1's style
	CHECK(screen_attr(&tscreen, 0, 1) & SCREEN_ATTR_UNDERLINE);
}

static void altscr_alt_shown(const char *title) {
	CHECK(tterm.alt_screen);
	TROW_IS(0, title);
	TROW_IS(18, "scrolled 1");
	TROW_IS(23, "scrolled 6");
	TROW_IS(10, "");
}

static void test_altscr(void) {
	card();
	drives_unmount_all();
	CHECK_EQ(diskimg_install(diskimg_find("CPM22"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(diskimg_install(diskimg_find("Z80TESTS"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(drives_mount(0, "CPM22"), DRIVES_OK);
	CHECK_EQ(drives_mount(1, "Z80TESTS"), DRIVES_OK);
	host_cpr_reply = NULL;
	screen_init(&tscreen, 80, PALETTE_TEXT, PALETTE_BACKGROUND);
	term_init(&tterm, &tscreen, 0, 24);
	screen_stash_init(&alt_stash, alt_buf, sizeof alt_buf);
	term_set_stash(&tterm, &alt_stash);
	host_console_hook = console_to_term;
	clear_screen();
	machine_init(&host_platform);
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(cpm("DIR B:ALTSCR.COM", "ALTSCR   COM"));

	CHECK(type("B:ALTSCR\r"));
	CHECK_EQ(run_until("back with ESC [ ? 1049 l", 30), MACHINE_RUNNING);
	altscr_alt_shown("ALTERNATE SCREEN (ESC [ ? 1049 h)");
	CHECK(type(" "));
	CHECK_EQ(run_until("Any key: next step.", 30), MACHINE_RUNNING);
	CHECK(!tterm.alt_screen);
	altscr_main_shown(true);
	TROW_HAS(22, "Back from ?1049");

	static const char *const modes[] = {"1047", "47"};
	for (unsigned m = 0; m < 2; ++m) {
		char text[64];
		CHECK(type(" "));
		snprintf(text, sizeof text, "back with ESC [ ? %s l", modes[m]);
		CHECK_EQ(run_until(text, 30), MACHINE_RUNNING);
		snprintf(text, sizeof text, "ALTERNATE SCREEN (ESC [ ? %s h)", modes[m]);
		altscr_alt_shown(text);
		CHECK(type(" "));
		CHECK_EQ(run_until("Any key: next step.", 30), MACHINE_RUNNING);
		CHECK(!tterm.alt_screen);
		altscr_main_shown(true);
		snprintf(text, sizeof text, "Back from ?%s:", modes[m]);
		TROW_HAS(22, text);
	}

	// SET-UP over the alternate screen at 80 columns, as the terminal does it:
	// its rows fit beside the main screen and come back.
	CHECK(type(" "));
	CHECK_EQ(run_until("Then any key", 30), MACHINE_RUNNING);
	altscr_alt_shown("ALTERNATE SCREEN with SET-UP over it");
	const unsigned setup_top = 24 - SETUP_ROWS;
	CHECK(screen_stash_push(&alt_stash, &tscreen, 'S', setup_top, SETUP_ROWS));
	for (unsigned r = setup_top; r < 24; ++r) {
		screen_clear_line(&tscreen, r, PALETTE_TEXT, PALETTE_BACKGROUND);
	}
	CHECK(screen_stash_pop(&alt_stash, &tscreen, 'S', PALETTE_TEXT, PALETTE_BACKGROUND));
	altscr_alt_shown("ALTERNATE SCREEN with SET-UP over it");
	CHECK(type(" "));
	CHECK_EQ(run_until("Back from SET-UP", 30), MACHINE_RUNNING);
	altscr_main_shown(true);
	CHECK(type(" "));
	CHECK_EQ(run_until("All steps done", 30), MACHINE_RUNNING);
	CHECK(type(" "));
	CHECK_EQ(run_until("A>", 30), MACHINE_RUNNING);
	CHECK(!tterm.alt_screen);
	CHECK_EQ(alt_stash.n, 0);

	// Ctrl-C on the alternate screen leaves it.
	CHECK(type("B:ALTSCR\r"));
	CHECK_EQ(run_until("back with ESC [ ? 1049 l", 30), MACHINE_RUNNING);
	CHECK(tterm.alt_screen);
	CHECK(type("\x03"));
	CHECK_EQ(run_until("A>", 30), MACHINE_RUNNING);
	CHECK(!tterm.alt_screen);
	CHECK_EQ(alt_stash.n, 0);
	host_console_hook = NULL;
}

// ---- AYTRACK (src/machine/cpm/aytrack.asm, bd 1ls.18.11) through the terminal ----

// Run the machine for about seconds of wall time.
static void run_for(double seconds) {
	uint64_t end = host_clock_us() + (uint64_t)(seconds * 1e6);
	while (host_clock_us() < end) {
		machine_run(10000);
	}
}

// Channel ch's tone periods as the chip had them after each write since
// host_ay_clear (fine or coarse; a fine one followed by its coarse counts
// once), repeats left out.
static unsigned ay_tones(unsigned ch, uint16_t *out, unsigned max) {
	unsigned n = 0;
	uint16_t period = 0;
	for (size_t i = 0; i < host_ay_writes && i < HOST_AY_LOG; ++i) {
		unsigned reg = host_ay_log[i][0], v = host_ay_log[i][1];
		if (reg == 2 * ch) {
			period = (uint16_t)((period & 0xf00) | v);
			if (i + 1 < host_ay_writes && i + 1 < HOST_AY_LOG && host_ay_log[i + 1][0] == 2 * ch + 1) {
				continue; // its coarse next: one change
			}
		} else if (reg == 2 * ch + 1) {
			period = (uint16_t)((period & 0xff) | (v & 0x0f) << 8);
		} else {
			continue;
		}
		if (period != 0 && (n == 0 || out[n - 1] != period) && n < max) {
			out[n++] = period;
		}
	}
	return n;
}

// AYTRACK under CP/M 2.2 on a real term_t: a new song; three notes on A
// with the piano keys; the order list (insert, a pattern); the
// instruments' table; Return plays the pattern (the notes' periods on the
// chip), Return stops; the octave, a note off, a volume edited, Space
// playing the song; ^S saves, ^E exports, ^Q Y quits; the song loads
// again; AYPLAY plays the export.
static void test_aytrack_tool(void) {
	card();
	drives_unmount_all();
	CHECK_EQ(diskimg_install(diskimg_find("CPM22"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(drives_mount(0, "CPM22"), DRIVES_OK);
	host_cpr_reply = NULL;
	screen_init(&tscreen, 80, PALETTE_TEXT, PALETTE_BACKGROUND);
	term_init(&tterm, &tscreen, 0, 24);
	host_console_hook = console_to_term;
	clear_screen();
	machine_init(&host_platform);
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	clear_screen();
	CHECK(type("AYTRACK TEST\r"));
	CHECK_EQ(run_until("New song", 10), MACHINE_RUNNING);
	run_for(0.5); // drawn, then the message again
	TROW_IS(0, " AYTRACK  TEST.AYT  Pattern 0  Speed 06  Octave 4  Inst 0  Stopped");
	TROW_HAS(1, " Row  A      B      C");
	TROW_HAS(2, "  00  ... .  ... .  ... .");
	TROW_HAS(2, " 00 0");                          // the order list
	TROW_HAS(2, ">0 FEDCBBAAA9998888 T  00");      // instrument 0
	TROW_HAS(6, " 4 A631000000000000 N  01");      // the hi-hat
	TROW_HAS(12, "C  C# D  D# E  F  F# G  G# A  A# B"); // the keys' notes
	TROW_HAS(13, "Z  S  X  D  C  V  G  B  H  N  J  M");
	TROW_HAS(14, "Q  2  W  3  E  R  5  T  6  Y  7  U");

	clear_screen();
	CHECK(type("zcb"));
	CHECK_EQ(run_until("\x1b[6;", 10), MACHINE_RUNNING); // the cursor's row 3 drawn
	run_for(2); // each note previewed for half a second
	TROW_HAS(2, "  00  C-4 0  ... .  ... .");
	TROW_HAS(3, "  01  E-4 0");
	TROW_HAS(4, "  02  G-4 0");

	// The orders: Tab, I (a copy after it), 1 its pattern.
	clear_screen();
	CHECK(type("\ti1"));
	run_for(0.5);
	TROW_HAS(2, " 00 0");
	TROW_HAS(3, " 01 1");
	TROW_HAS(0, "Pattern 1");
	CHECK(type("\x1b[A")); // back to order 0: pattern 0 on screen
	run_for(0.3);
	TROW_HAS(0, "Pattern 0");
	TROW_HAS(2, "  00  C-4 0");
	CHECK(type("\t\t")); // the instruments, then the pattern again
	run_for(0.3);

	host_ay_clear();
	CHECK(type("\r"));
	CHECK_EQ(run_until("Playing the pattern", 10), MACHINE_RUNNING);
	run_for(1);
	static const uint16_t notes[] = {440, 349, 293};
	uint16_t got[16];
	CHECK(ay_tones(0, got, 16) >= 3);
	CHECK(memcmp(got, notes, sizeof notes) == 0);
	CHECK(type("\r"));
	CHECK_EQ(run_until("Stopped", 10), MACHINE_RUNNING);
	run_for(0.2);
	CHECK_EQ(ay_read(&host_ay, 8), 0);

	// ] a higher octave; = a note off (row 3); the instruments: a volume
	// typed into instrument 0's first step; Space plays the song, its
	// order marked; Space stops.
	CHECK(type("]"));
	run_for(0.2);
	TROW_HAS(0, "Octave 5");
	CHECK(type("["));
	CHECK(type("=")); // the cursor is on row 3, after the notes
	run_for(0.3);
	TROW_HAS(5, "  03  === .");
	CHECK(type("\t\t7"));
	run_for(1);
	TROW_HAS(2, ">0 7EDCBBAAA9998888 T  00");
	CHECK(type("\t"));
	CHECK(type(" "));
	CHECK_EQ(run_until("Playing the song", 10), MACHINE_RUNNING);
	run_for(0.3);
	TROW_HAS(2, ">00 0");
	CHECK(type(" "));
	CHECK_EQ(run_until("Stopped", 10), MACHINE_RUNNING);

	clear_screen();
	CHECK(type("\x13"));
	CHECK_EQ(run_until("Saved TEST.AYT", 10), MACHINE_RUNNING);
	clear_screen();
	CHECK(type("\x05"));
	CHECK_EQ(run_until("Exported TEST.PSG", 30), MACHINE_RUNNING);
	clear_screen();
	CHECK(type("\x11"));
	CHECK_EQ(run_until("Y/N", 10), MACHINE_RUNNING);
	CHECK(type("y"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	CHECK(cpm("DIR TEST.*", "TEST     AYT"));
	CHECK(strstr(screen, "TEST     PSG") != NULL);

	clear_screen();
	CHECK(type("AYTRACK TEST\r"));
	CHECK_EQ(run_until("Loaded", 10), MACHINE_RUNNING);
	run_for(0.5);
	TROW_HAS(2, "  00  C-4 0");
	TROW_HAS(3, " 01 1");
	CHECK(type("\x11y"));
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);

	// The export: pattern 0, then the empty pattern 1, 32 rows each at
	// speed 6: 7.7 s; its first notes as the tracker played them.
	host_ay_clear();
	clear_screen();
	CHECK(type("AYPLAY TEST\r"));
	CHECK_EQ(run_until("Playing TEST.PSG", 10), MACHINE_RUNNING);
	CHECK_EQ(run_until("A>", 15), MACHINE_RUNNING);
	CHECK(strstr(screen, "0:07") != NULL);
	// (AYPLAY's probe writes register 1 first: the notes are found after.)
	unsigned n = ay_tones(0, got, 16), at = 0;
	while (at + 3 <= n && memcmp(got + at, notes, sizeof notes) != 0) {
		++at;
	}
	CHECK(at + 3 <= n);
	host_console_hook = NULL;
	machine_init(&host_platform);
	drives_unmount_all();
}

// ---- F83 (lib/f83, bd xdu) ----

// Type each line and wait for its text.
static void f83_lines(const char *const lines[][2], unsigned n) {
	for (unsigned i = 0; i < n; ++i) {
		clear_screen();
		CHECK(type(lines[i][0]));
		CHECK_EQ(run_until(lines[i][1], 10), MACHINE_RUNNING);
	}
}

// Laxen and Perry's F83 from the F83 disk under CP/M 2.2: it starts on a
// block file, interprets, compiles, lists a block and leaves with BYE;
// VIEW finds the source (VIEWDRV.BLK's patch included) on the current
// drive. Under CP/M 3, found through the search path from A:, VIEW reads
// B:, the drive it was loaded from (VIEWDRV.BLK).
static void test_f83(void) {
	card();
	drives_unmount_all();
	CHECK_EQ(diskimg_install(diskimg_find("CPM22"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(diskimg_install(diskimg_find("F83"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(drives_mount(0, "CPM22"), DRIVES_OK);
	CHECK_EQ(drives_mount(1, "F83"), DRIVES_OK);
	clear_screen();
	machine_init(&host_platform);
	CHECK_EQ(run_until("A>", 10), MACHINE_RUNNING);
	clear_screen();
	CHECK(type("B:\r"));
	CHECK_EQ(run_until("B>", 10), MACHINE_RUNNING);
	clear_screen();
	CHECK(type("F83 CLOCK.BLK\r"));
	CHECK_EQ(run_until("Version 2.1.0", 10), MACHINE_RUNNING);
	CHECK(strstr(screen, "8080 Forth 83 Model") != NULL);
	static const char *const cpm22[][2] = {
		{"2 3 + .\r", "5  ok"},
		{": SQUARE DUP * ;\r", " ok"},
		{"12 SQUARE .\r", "144  ok"},
		{"1 LIST\r", "System Support 1   Load screen"},
		{"VIEW DUP\r", "CODE DUP"},
		{"VIEW VIEW-DRIVE\r", ": VIEW-DRIVE"},
		{"BYE\r", "B>"},
	};
	f83_lines(cpm22, sizeof cpm22 / sizeof cpm22[0]);
	CHECK(strstr(screen, "Open error") == NULL);

	// AY.BLK (bd 1ls.18.7): the words load; the chip found, the notes'
	// periods, the stereo register, SCALE's writes.
	clear_screen();
	CHECK(type("F83 AY.BLK\r"));
	CHECK_EQ(run_until("Version 2.1.0", 10), MACHINE_RUNNING);
	static const char *const ay[][2] = {
		{"1 LOAD\r", "AY words loaded: SCALE CHORDS SIREN DRUM PAN TUNE"},
		{"AY? .\r", "-1  ok"},
		{"440 HZ>PERIOD .\r", "261  ok"},
		{"48 NOTE>PERIOD . 57 NOTE>PERIOD . 24 NOTE>PERIOD .\r", "440 261 1761  ok"},
		{"2 STEREO 16 AY@ .\r", "34  ok"},
		{"0 STEREO 16 AY@ .\r", "16  ok"},
		{"VIEW TONE\r", ": TONE"},
		{"10 LIST\r", "NOTE>PERIOD   note n's period"}, // screen 3's shadow
	};
	f83_lines(ay, sizeof ay / sizeof ay[0]);
	CHECK_EQ(ay_stereo(&host_ay), AY_STEREO_MONO);
	host_ay_clear();
	static const char *const scale[][2] = {{"SCALE\r", "SCALE  ok"}}; // not VIEW's " ok"
	f83_lines(scale, 1);
	static const uint16_t want[] = {440, 392, 349, 329, 293, 261, 233, 220}; // C4 to C5
	uint16_t got[16];
	CHECK_EQ(ay_periods(0, got, 16), 8);
	CHECK(memcmp(got, want, sizeof want) == 0);
	CHECK_EQ(ay_read(&host_ay, 8), 0); // QUIET at the end
	static const char *const bye[][2] = {
		{"' CHORDS ' SIREN ' DRUM ' PAN ' TUNE 2DROP 2DROP DROP\r", " ok"},
		{"BYE\r", "B>"},
	};
	f83_lines(bye, sizeof bye / sizeof bye[0]);
	CHECK(strstr(screen, "Open error") == NULL);

	drives_unmount_all();
	CHECK_EQ(diskimg_install(diskimg_find("CPM31"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(drives_mount(0, "CPM31"), DRIVES_OK);
	CHECK_EQ(drives_mount(1, "F83"), DRIVES_OK);
	cpm3_boot();
	static const char *const cpm3[][2] = {
		{"F83\r", "Version 2.1.0"},
		{"VIEW DUP\r", "Scr # 19         B:KERNEL80.BLK"},
		{"BYE\r", "A>"},
	};
	f83_lines(cpm3, sizeof cpm3 / sizeof cpm3[0]);
	CHECK(strstr(screen, "Open error") == NULL);
	drives_unmount_all();
}

// ---- WordStar 4 (lib/wordstar on WS4, bd 6on) ----

// Whether H: (WSTEMP) has a directory entry for NAME.TYP (11 bytes, as in
// an FCB), user 0, not erased.
static bool h_has(const char *fcb_name) {
	uint8_t buf[DRIVES_SECTOR];
	for (unsigned sector = 1; sector <= 128; ++sector) { // the directory: track 0
		CHECK_EQ(drives_read(7, 0, sector, buf), 0);
		for (unsigned e = 0; e < DRIVES_SECTOR; e += 32) {
			if (buf[e] == 0 && memcmp(buf + e + 1, fcb_name, 11) == 0) {
				return true;
			}
		}
	}
	return false;
}

// WS4's WordStar under CP/M 3 as the WS4 set mounts it (C: WS4, H: a blank
// 4 MB disk): run as C:WS from A:, it finds its overlays on C:
// (LGLDRV patched); a document on A: has its temporary files on H:
// (WS.OVR patched), and saving writes it to A:, with its backup, and
// leaves nothing on H:.
static void test_wordstar(void) {
	card();
	drives_unmount_all();
	CHECK_EQ(diskimg_install(diskimg_find("CPM31"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(diskimg_install(diskimg_find("CPM32"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	CHECK_EQ(diskimg_install(diskimg_find("WS4"), true, window, NULL, NULL), DISKIMG_WRITTEN);
	f_unlink("/DISKS80/WSTEMP.DSK");
	CHECK_EQ(drives_create("WSTEMP", DRIVES_HD4, window, sizeof window, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_mount(0, "CPM31"), DRIVES_OK);
	CHECK_EQ(drives_mount(1, "CPM32"), DRIVES_OK);
	CHECK_EQ(drives_mount(2, "WS4"), DRIVES_OK);
	CHECK_EQ(drives_mount(7, "WSTEMP"), DRIVES_OK);
	cpm3_boot();
	CHECK(cpm("DIR C:WS*.*", "WSPRINT  OVR"));

	// A new document on A:.
	clear_screen();
	CHECK(type("C:WS MEMO.TXT\r"));
	CHECK_EQ(run_until("Create a new one", 30), MACHINE_RUNNING);
	clear_screen();
	CHECK(type("Y"));
	CHECK_EQ(run_until("MEMO.TXT", 30), MACHINE_RUNNING);
	run_for(0.5);
	CHECK(h_has("MEMO    $A$"));
	CHECK(h_has("MEMO    $B$"));
	CHECK(type("Temporary files on H:\r"));
	run_for(0.5);
	clear_screen();
	CHECK(type("\x0b" "x")); // ^KX: save and exit
	CHECK_EQ(run_until("A>", 30), MACHINE_RUNNING);
	CHECK(!h_has("MEMO    $A$"));
	CHECK(!h_has("MEMO    $B$"));
	CHECK(cpm("TYPE MEMO.TXT", "Temporary files on H:"));
	CHECK(cpm("DIR MEMO.*", "MEMO     TXT"));
	CHECK(strstr(screen, "$") == NULL);

	// Again: ^KS saves and goes on (the temporary files made again, on
	// H:), ^KD back to the Opening Menu, X leaves; MEMO.BAK has the first
	// version.
	clear_screen();
	CHECK(type("C:WS MEMO.TXT\r"));
	CHECK_EQ(run_until("MEMO.TXT", 30), MACHINE_RUNNING);
	run_for(0.5);
	CHECK(type("Second line\r"));
	run_for(0.5);
	CHECK(type("\x0b" "s"));
	run_for(1);
	CHECK(h_has("MEMO    $B$"));
	CHECK(type("Third line\r"));
	run_for(0.5);
	clear_screen();
	CHECK(type("\x0b" "d"));
	run_for(1);
	CHECK(type("x"));
	CHECK_EQ(run_until("A>", 30), MACHINE_RUNNING);
	CHECK(!h_has("MEMO    $B$"));
	CHECK(cpm("TYPE MEMO.TXT", "Third line"));
	CHECK(strstr(screen, "Second line") != NULL);
	CHECK(cpm("TYPE MEMO.BAK", "Second line"));
	CHECK(cpm("DIR MEMO.*", "MEMO     BAK"));
	CHECK(strstr(screen, "$") == NULL);

	// A document on B: bigger than WordStar's memory: the text spills
	// into $A$ and $B$ on H:, and the save copies about 900 records.
	static char big[112 * 1024];
	size_t n = 0;
	for (unsigned i = 1; n + 80 < sizeof big; ++i) {
		n += (size_t)snprintf(big + n, sizeof big - n, "Line %05u of a document longer than WordStar's memory\r\n", i);
	}
	f_mkdir("/XFER"); // may be there already
	put_fat_file("/XFER/BIG.TXT", big, (unsigned)n);
	CHECK(cpm("XPIP B:=SD:BIG.TXT", "1 copied"));
	f_unlink("/XFER/BIG.TXT");
	clear_screen();
	CHECK(type("C:WS B:BIG.TXT\r"));
	CHECK_EQ(run_until("BIG.TXT", 30), MACHINE_RUNNING);
	run_for(0.5);
	CHECK(type("\x11" "c")); // ^QC: the end
	run_for(3);
	CHECK(h_has("BIG     $B$"));
	CHECK(type("THE END\r"));
	run_for(0.5);
	clear_screen();
	CHECK(type("\x0b" "x"));
	CHECK_EQ(run_until("A>", 60), MACHINE_RUNNING);
	CHECK(!h_has("BIG     $A$") && !h_has("BIG     $B$"));
	CHECK(cpm("XPIP SD:BIG.TXT=B:BIG.TXT", "1 copied"));
	static char got[sizeof big + 1024];
	FIL f;
	UINT len = 0;
	CHECK_EQ(f_open(&f, "/XFER/BIG.TXT", FA_READ), FR_OK);
	CHECK_EQ(f_read(&f, got, sizeof got, &len), FR_OK);
	f_close(&f);
	f_unlink("/XFER/BIG.TXT");
	// WordStar marks the page breaks it worked out: line feeds 8Ah.
	for (UINT i = 0; i < len; ++i) {
		got[i] &= 0x7f;
	}
	CHECK(len >= n + 9 && memcmp(got, big, n) == 0 && memcmp(got + n, "THE END\r\n", 9) == 0);
	drives_unmount_all();
}

int main(void) {
	srand(1);
	RUN(test_before_init);
	drives_init(&cpm_disks);
	RUN(test_fat32_volume);
	RUN(test_install);
	RUN(test_mount);
	RUN(test_boot_cpm22);
	RUN(test_write_persists);
	RUN(test_hard_disks);
	RUN(test_cpm22_tools);
	RUN(test_cpm22_sysgen);
	RUN(test_cpm22_disk);
	RUN(test_drive_panel);
	RUN(test_drive_sets);
	RUN(test_benchmark);
	RUN(test_speed);
	RUN(test_timer);
	RUN(test_worms);
	RUN(test_bye_halts);
	RUN(test_no_disk_boot_rom);
	RUN(test_start_format);
	RUN(test_start_late_card);
	RUN(test_start_fresh_card);
	RUN(test_start_boot);
	RUN(test_firmware_panel);
	RUN(test_firmware_panel_ids);
	RUN(test_firmware_panel_stick);
	RUN(test_blank_disk_chunks);
	RUN(test_xfer_port);
	RUN(test_xfer_tools);
	RUN(test_aux_cpm22);
	RUN(test_hwinfo_port);
	RUN(test_clock_ports);
	RUN(test_hwinfo_tool);
	RUN(test_ay_ports);
	RUN(test_rate_port);
	RUN(test_printer_port);
	RUN(test_aytest_tool);
	RUN(test_ayplay_tool);
	RUN(test_boot_cpm3);
	RUN(test_cpm3_tools);
	RUN(test_cpm3_aux);
	RUN(test_cpm3_date);
	RUN(test_cpm3_copysys);
	RUN(test_cpm3_drives);
	RUN(test_hd_guard);
	RUN(test_mem_banks);
	RUN(test_boot_mpm);
	RUN(test_mpm_drives);
	RUN(test_mpm_consoles);
	RUN(test_mpm_sysgen);
	RUN(test_mpm_psram);
	RUN(test_ramdisk);
	RUN(test_termtest);
	RUN(test_altscr);
	RUN(test_aytrack_tool);
	RUN(test_f83);
	RUN(test_wordstar);
	drives_unmount_all();
	f_unmount("");
	diskio_ram_free();
	return tests_done();
}
