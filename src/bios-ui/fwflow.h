#ifndef FWFLOW_H
#define FWFLOW_H

// The firmware update's flow (bd o62.2.6), whatever shows it: install
// /FIRMWARE.UF2 from the SD card or the USB stick (FatFs volumes 0 and 1).
// Portable C (FatFs), host-tested. The set-up frame's Firmware widget
// (w_firmware.c) drives it, the only place that updates (bd o62.12.6); it
// draws nothing itself. Its work is done from the main loop
// (fwflow_run), never from inside the USB stack.
//
// Opened, it looks for the file on both (with it on both, the user picks
// one: fwflow_pick), checks it (the board's check, uf2.c), says which
// firmware it is (firmware_id.h: it need not be the one running, this is
// also the way to change to another) and waits; fwflow_confirm writes it
// to the staging area with progress shown, closes everything on the card
// and installs it (the board's commit restarts it). The file is left as it
// is, so one card or stick updates several boards.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "firmware_id.h"

// In the root of the card or stick. 8.3 names: FatFs has no long names
// here. Without a drive number: the SD card (volume 0).
#define FWFLOW_FILE "/FIRMWARE.UF2"

#define FWFLOW_INFO 96
// The progress is shown again (the board's show) each time a bar this many
// steps long would grow.
#define FWFLOW_BAR_WIDTH 50

// Where the file is: FatFs volume numbers.
typedef enum {
	FWFLOW_SD,
	FWFLOW_USB,
	FWFLOW_SOURCES,
} fwflow_source_t;

typedef enum {
	FWFLOW_SEARCH,  // the search (and check) is due (fwflow_run)
	FWFLOW_PICK,    // on both: fwflow_pick
	FWFLOW_CHECK,   // the check of p->source's file is due (fwflow_run)
	FWFLOW_ASK,     // fwflow_confirm, or leave
	FWFLOW_STAGE,   // confirmed: staging is due (fwflow_run)
	FWFLOW_FAILED,  // only leaving, or looking again
} fwflow_state_t;

typedef enum {
	FWFLOW_NONE,
	FWFLOW_REDRAW,
	FWFLOW_WORK, // fwflow_run has something to do
} fwflow_action_t;

typedef struct fwflow fwflow_t;

// What the flow needs from the board (fwupdate.h on the board, fakes on
// the host).
typedef struct fwflow_platform {
	// Make the card's file system available (false: why in info).
	bool (*mount)(char *info, size_t n);
	// Whether a USB stick is mounted as volume 1 (NULL: no USB host).
	bool (*stick)(void);
	// id: which firmware, its name empty if the file does not say.
	bool (*check)(const char *path, firmware_id_t *id, char *info, size_t n);
	const firmware_id_t *running;
	bool (*stage)(const char *path, void (*progress)(void *ctx, uint32_t done, uint32_t total), void *ctx,
		char *info, size_t n);
	// Done with the card: after a cancel or failure (commit false), or
	// before the commit (true: flush and close everything on it and on
	// the stick; called whether or not the card was mounted).
	void (*unmount)(bool commit);
	void (*commit)(void); // does not return on the board
	// Show it now (during the long steps): the widget's, not the board's.
	void (*show)(const fwflow_t *p);
} fwflow_platform_t;

struct fwflow {
	fwflow_state_t state;
	char info[FWFLOW_INFO]; // the file, or what went wrong
	const char *step;        // what is going on, or what failed; NULL: nothing (it asks)
	uint32_t done, total;    // staging progress, in bytes of the file
	const char *note;        // while installing, in the progress bar's place
	bool mounted;            // the card, by plat->mount
	fwflow_source_t source; // the file being checked or installed
	firmware_id_t found;     // which firmware it is (FWFLOW_ASK)
	const firmware_id_t *running;
};

void fwflow_open(fwflow_t *p);

// On both (FWFLOW_PICK): install source's. FWFLOW_WORK, or FWFLOW_NONE
// in another state.
fwflow_action_t fwflow_pick(fwflow_t *p, fwflow_source_t source);
// Asked (FWFLOW_ASK): install it. FWFLOW_WORK, or FWFLOW_NONE in another
// state.
fwflow_action_t fwflow_confirm(fwflow_t *p);

// Do what is due (FWFLOW_SEARCH, FWFLOW_CHECK, FWFLOW_STAGE): returns FWFLOW_REDRAW.
// Staging ends in the commit, which on the board does not return.
fwflow_action_t fwflow_run(fwflow_t *p, const fwflow_platform_t *plat);

// Leaving it: the card is let go (plat->unmount(false)) if mounted.
void fwflow_close(fwflow_t *p, const fwflow_platform_t *plat);

// What to know before installing the file found (FWFLOW_ASK): made for
// another board, or one that cannot update itself; "" if nothing.
const char *fwflow_warning(const fwflow_t *p);
// The source's name: "the SD card", "the USB stick".
const char *fwflow_source_name(fwflow_source_t source);

#endif
