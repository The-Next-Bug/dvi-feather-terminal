#ifndef DISKCARD_H
#define DISKCARD_H

// The SD card of a program with drives (drives.h), FatFs volume 0: mounted
// and kept mounted with the drives' images open on it, let go as a whole,
// looked for again, formatted (bd c0e.10.2). The CP/M machine (cpmboot.c) and the shell
// around a machine (src/ui/shell.h) both have theirs here, so there is one
// FATFS. Portable C (FatFs), host-tested. Cold code in flash (ld/).
//
// The boards have no card detect: a card put in or changed is only found by
// diskcard_mount, which a "check the card again" calls (drivepanel_look_again).

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "ff.h"
#include "sdformat.h"

typedef struct {
	// The card the last mount found, e.g. "SDHC/SDXC, 7.4 GB"; NULL: none.
	const char *(*info)(void);
	// Before the card is let go: close what else the program has open on it
	// (NULL: nothing; the drives are closed here).
	void (*closing)(void);
	const char *card_pins; // where a card goes, diskcard_found's text without one (NULL: not said)
	const char *no_card; // diskcard_problem's text without a card: how to look again
} diskcard_config_t;

// config stays in use. Nothing is mounted yet.
void diskcard_init(const diskcard_config_t *config);

// Mount the card, what was mounted let go first, and the drives as saved
// (drives_load_config). False: diskcard_error, diskcard_problem.
bool diskcard_mount(void);

// Write back and close everything on the card, and unmount it.
void diskcard_unmount(void);

// What the last look came to; a card put in or taken out since is not seen.
typedef enum {
	DISKCARD_NONE,       // no card answered, or not looked yet
	DISKCARD_MOUNTED,
	DISKCARD_NO_FAT,     // read, but no file system of ours on it
	DISKCARD_UNREADABLE, // a card that answers, with errors
} diskcard_state_t;
diskcard_state_t diskcard_state(void);

bool diskcard_mounted(void);
FRESULT diskcard_error(void); // the last mount's

// Why the card cannot be used, NULL if it can (a drivepanel_program_t hook).
const char *diskcard_problem(void);

// What the last look found: "SDHC, 7.4 GB, FAT32", "none found (GP4-7)".
void diskcard_found(char *text, size_t n);

// What formatting it would make, "SDHC/SDXC, 7.4 GB, as FAT32", false without
// a card; and doing that, leaving it mounted again, its drives empty; buf has
// SCRATCH_SIZE bytes, step (may be NULL) is told how far it is. Both
// drivepanel_program_t hooks.
bool diskcard_text(char *text, size_t n);
bool diskcard_format(uint8_t *buf, sdformat_step_t step, void *ctx);

// The volume's file system object, also for a program that mounts the card
// by itself and has no drives then (the terminal's firmware update in
// terminal mode, the USB log).
FATFS *diskcard_fs(void);

#endif
