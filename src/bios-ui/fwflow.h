#ifndef FWFLOW_H
#define FWFLOW_H

// The firmware update's flow (bd o62.2.6), whatever shows it: install
// /FIRMWARE.UF2 from the SD card or the USB stick (FatFs volumes 0 and 1).
// Portable C (FatFs), host-tested. bios-ui's Firmware widget (w_firmware.c)
// and the old screens' panel (src/ui/fwpanel.c: SET-UP's U, the shell's U)
// drive it; it draws nothing itself. Its work is done from the main loop
// (fwpanel_run), never from inside the USB stack.
//
// Opened, it looks for the file on both (with it on both, the user picks
// one: fwpanel_pick), checks it (the board's check, uf2.c), says which
// firmware it is (firmware_id.h: it need not be the one running, this is
// also the way to change to another) and waits; fwpanel_confirm writes it
// to the staging area with progress shown, renames it to FIRMWARE.OLD,
// closes everything on the card and installs it (the board's commit
// restarts it).

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "firmware_id.h"

// In the root of the card or stick; renamed to FWPANEL_FILE_OLD once
// staged, so it is not installed twice by mistake. 8.3 names: FatFs has no
// long names here. Without a drive number: the SD card (volume 0).
#define FWPANEL_FILE "/FIRMWARE.UF2"
#define FWPANEL_FILE_OLD "/FIRMWARE.OLD"

#define FWPANEL_INFO 96
// The progress is shown again (the board's show) each time a bar this many
// steps long would grow.
#define FWPANEL_BAR_WIDTH 50

// Where the file is: FatFs volume numbers.
typedef enum {
	FWPANEL_SD,
	FWPANEL_USB,
	FWPANEL_SOURCES,
} fwpanel_source_t;

typedef enum {
	FWPANEL_SEARCH,  // the search (and check) is due (fwpanel_run)
	FWPANEL_PICK,    // on both: fwpanel_pick
	FWPANEL_CHECK,   // the check of p->source's file is due (fwpanel_run)
	FWPANEL_ASK,     // fwpanel_confirm, or leave
	FWPANEL_STAGE,   // confirmed: staging is due (fwpanel_run)
	FWPANEL_FAILED,  // only leaving, or looking again
} fwpanel_state_t;

typedef enum {
	FWPANEL_NONE,
	FWPANEL_REDRAW,
	FWPANEL_WORK,   // fwpanel_run has something to do
	FWPANEL_CANCEL, // leave
} fwpanel_action_t;

typedef struct fwpanel fwpanel_t;

// What the flow needs from the board (fwupdate.h on the board, fakes on
// the host).
typedef struct fwpanel_platform {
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
	void (*show)(const fwpanel_t *p); // show it now (during the long steps)
} fwpanel_platform_t;

struct fwpanel {
	fwpanel_state_t state;
	char info[FWPANEL_INFO]; // the file, or what went wrong
	const char *step;        // what is going on, NULL: nothing
	uint32_t done, total;    // staging progress, in bytes of the file
	const char *note;        // while installing, in the progress bar's place
	bool mounted;            // the card, by plat->mount
	fwpanel_source_t source; // the file being checked or installed
	firmware_id_t found;     // which firmware it is (FWPANEL_ASK)
	const firmware_id_t *running;
};

void fwpanel_open(fwpanel_t *p);

// On both (FWPANEL_PICK): install source's. FWPANEL_WORK, or FWPANEL_NONE
// in another state.
fwpanel_action_t fwpanel_pick(fwpanel_t *p, fwpanel_source_t source);
// Asked (FWPANEL_ASK): install it. FWPANEL_WORK, or FWPANEL_NONE in another
// state.
fwpanel_action_t fwpanel_confirm(fwpanel_t *p);

// Do what is due (FWPANEL_SEARCH, FWPANEL_CHECK, FWPANEL_STAGE): returns FWPANEL_REDRAW.
// Staging ends in the commit, which on the board does not return.
fwpanel_action_t fwpanel_run(fwpanel_t *p, const fwpanel_platform_t *plat);

// Leaving it: the card is let go (plat->unmount(false)) if mounted.
void fwpanel_close(fwpanel_t *p, const fwpanel_platform_t *plat);

// What to know before installing the file found (FWPANEL_ASK): made for
// another board, or one that cannot update itself; "" if nothing.
const char *fwpanel_warning(const fwpanel_t *p);
// The source's name: "the SD card", "the USB stick".
const char *fwpanel_source_name(fwpanel_source_t source);

#if DVT_TESTING
// The file's path on a volume.
const char *fwpanel_path(fwpanel_source_t source);
#endif

#endif
