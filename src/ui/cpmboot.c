#include "cpmboot.h"

#include <stdio.h>
#include <string.h>

#include "cpmdisks.h"
#include "cpminstall.h"
#include "diskcard.h"
#include "palette.h"
#include "xfer.h"

#define LIST_ROW 2
#define CRASH_ROW 21
#define SAY_ROW 22
#define LIST_ROWS (CRASH_ROW - LIST_ROW)

static const cpmboot_config_t *cfg;
static bool up, paused;
static uint32_t deadline, redraw;

// ---- the card

static const char *card_info(void) {
	return cfg->card_info();
}

static diskcard_config_t card_config = {.info = card_info, .closing = xfer_reset,
	.no_card = "No SD card found (C looks again)"}; // closing: what the file transfer device has open on it

static void look_again(char *text, size_t n) {
	static const char head[] = "SD card: ";
	diskcard_mount();
	snprintf(text, n, "%s", head);
	diskcard_found(text + sizeof head - 1, n - (sizeof head - 1));
}

// CP/M 2.2 only sees a changed drive after a warm boot (^C at the prompt),
// as with a real floppy swap; CP/M 3 at once. Neither notices another hard
// disk, as another card has.
const drivepanel_program_t cpm_drivepanel = {
	.drives_title = "SET-UP  Drives  (Tab: the disks; CP/M 2.2 sees a change after ^C)",
	.disks_title = "SET-UP  Disks on the card  (Tab: the drives)",
	.no_disks = "No disks on the card: I installs the built-in ones (CP/M and more)",
	.applied = "Done (under CP/M 2.2, ^C at the prompt to use the changed drives)",
	.card_problem = diskcard_problem,
	.builtin = cpm_is_builtin,
	.install = cpm_install,
	.card = diskcard_text,
	.format = diskcard_format,
	.look_again = look_again,
	.look_restarts = true,
};

// ---- what there is to boot

// What to do to have a disk in drive A, or NULL if there is one.
static const char *no_boot(void) {
	if (drives_name(0)) {
		return NULL;
	}
	switch (diskcard_state()) {
	case DISKCARD_NONE:
		return "No SD card: best put in with the power off; else F12, B: Storage, The card";
	case DISKCARD_NO_FAT:
		return "No FAT file system on the card: F12, B: Storage, The card formats it";
	case DISKCARD_UNREADABLE:
		return "The SD card cannot be read: put it in again with the power off";
	default:
		break;
	}
	static char names[2][DRIVES_NAME_MAX + 1];
	const unsigned blank = drives_ramdisk_format() ? 1 : 0; // the RAM disk is always there
	return drives_list(names, 2) <= blank ? "No disks on the card: F12, B: Storage, The card installs the built-in ones"
		: "No disk in drive A: F12, B: Storage mounts one";
}

// ---- the start screen

static void put_row(unsigned row, const char *text, uint8_t fg) {
	screen_clear_line(cfg->screen, row, PALETTE_TEXT, PALETTE_BACKGROUND);
	screen_puts(cfg->screen, 1, row, text, fg, PALETTE_BACKGROUND);
}

static void draw(uint32_t now_ms) {
	screen_t *s = cfg->screen;
	char text[SCREEN_MAX_COLS + 1];
	const char *missing = no_boot();
	const unsigned used = hwlist_draw(s, cfg->hardware, LIST_ROW, LIST_ROWS, PALETTE_TEXT, PALETTE_BACKGROUND);
	for (unsigned r = LIST_ROW + used; r < CRASH_ROW; ++r) {
		put_row(r, "", PALETTE_TEXT);
	}
	if (missing) {
		put_row(SAY_ROW, missing, PALETTE_BOLD_TEXT);
		put_row(SAY_ROW + 1, "F12 SET-UP   F12, B: set-up, the disks and the card", PALETTE_TEXT);
	} else {
		if (paused) {
			snprintf(text, sizeof text, "Paused: A: is %s", drives_name(0));
		} else {
			snprintf(text, sizeof text, "Booting from A: %s in %u s", drives_name(0),
				(unsigned)((deadline - now_ms + 999) / 1000));
		}
		put_row(SAY_ROW, text, PALETTE_BOLD_TEXT);
		put_row(SAY_ROW + 1, paused ? "P goes on   Another key boots now   F12 SET-UP   F12, B: disks and card"
			: "P waits   Another key boots now   F12 SET-UP   F12, B: disks and card", PALETTE_TEXT);
	}
	redraw = now_ms + HWLIST_REFRESH_MS;
}

void cpmboot_show(uint32_t now_ms) {
	paused = paused && up; // SET-UP was over it
	up = true;
	deadline = now_ms + CPMBOOT_WAIT_MS;
	for (unsigned r = 0; r < CPMBOOT_ROWS; ++r) {
		put_row(r, "", PALETTE_TEXT);
	}
	put_row(0, cfg->title, PALETTE_BOLD_TEXT);
	if (cfg->crash) {
		char text[SCREEN_MAX_COLS + 1];
		snprintf(text, sizeof text, "The last run ended with: %s", cfg->crash);
		put_row(CRASH_ROW, text, PALETTE_BOLD_TEXT);
	}
	cfg->screen->cursor_visible = false;
	draw(now_ms);
}

bool cpmboot_shown(void) {
	return up;
}

void cpmboot_end(void) {
	up = false;
}

bool cpmboot_poll(int key, uint32_t now_ms) {
	if (drives_name(0)) {
		if (key == 'p' || key == 'P') { // not Space: a key pressed to hurry it boots
			paused = !paused;
			deadline = now_ms + CPMBOOT_WAIT_MS;
			redraw = now_ms;
		} else if (key != CPMBOOT_NO_KEY || (!paused && (int32_t)(now_ms - deadline) >= 0)) {
			return true;
		}
	}
	if ((int32_t)(now_ms - redraw) >= 0) {
		draw(now_ms);
	}
	return false;
}

void cpmboot_card(const cpmboot_config_t *config) {
	cfg = config;
	card_config.card_pins = config->card_pins;
	diskcard_init(&card_config);
}

void cpmboot_init(const cpmboot_config_t *config, uint32_t now_ms) {
	cpmboot_card(config);
	up = false;
	diskcard_mount();
	cpmboot_show(now_ms);
}

// ---- the CPU stopped

// Every line fits 79 columns: the ADM-3A wraps in the 80th (bd 9cj).
void cpmboot_stopped(const char *reason) {
	const char *missing = no_boot();
	drives_flush();
	cfg->write("\r\n\r\n*** ");
	cfg->write(reason);
	if (missing) {
		cfg->write("\r\n    ");
		cfg->write(missing);
	}
	cfg->write("\r\n    F11 resets the machine, F12 is SET-UP\r\n");
}
