#ifndef DRIVEPANEL_H
#define DRIVEPANEL_H

// The drives' logic of any program with drives (drives.h's description, bd
// c0e.10.1), under set-up's Storage widget (w_storage.c, bd o62.4): what is
// mounted on them and the disk images on the card, chosen and mounted while
// the machine runs. Portable C (FatFs, drives.h), host-tested. Its own screen
// and keys went with the old SET-UP panels (bd o62.12.2): the widget has
// them.
//
// A drive steps through the disk images on the card that it takes (and
// "none"), drivepanel_apply mounts the choices and saves them. A drive whose
// disk the machine cannot have changed under it (drives_slot_t's fixed) is
// mounted all the same, and drivepanel_apply says that the machine must
// restart.
//
// Named drive sets (bd f8w.6, drives.h): stepping through the sets on the
// card fills in the drives (mounted as above), and p->set is the set the
// drives match. The drives can be saved as a set, or the set shown removed.
//
// The disks (bd 5rq): every image on the card, with its format; the one
// selected (p->disk) can be renamed, deleted, or have its write protection
// set or taken off, where images have one (drives_can_protect). A blank one
// can be made. A mounted disk stays mounted under its new name, and the sets
// naming it follow; a deleted one is unmounted. The RAM disk is neither
// renamed nor deleted.
//
// The card itself (bd c0e.10.5), where the program has the hooks for it:
// its built-in disks installed (drivepanel_install), the card formatted
// (drivepanel_format), or looked at again, as the boards have no card detect
// (drivepanel_look_again).

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "drives.h"
#include "sdformat.h"

// Work that touches the card, for the caller's main loop: drivepanel_run.
typedef enum {
	DRIVEPANEL_RENAME_DISK, // drivepanel_rename_disk
	DRIVEPANEL_DELETE_DISK, // drivepanel_delete_disk
	DRIVEPANEL_CREATE_DISK, // drivepanel_create_disk
	DRIVEPANEL_PROTECT_DISK, // drivepanel_protect_disk
	DRIVEPANEL_INSTALL, // drivepanel_install
	DRIVEPANEL_FORMAT,  // drivepanel_format
	DRIVEPANEL_LOOK_AGAIN, // drivepanel_look_again
} drivepanel_action_t;

// The program's card. buf is the scratch buffer
// (SCRATCH_SIZE bytes), lent for the call.
typedef struct {
	// Why the card cannot be used, NULL if it can (hook NULL: it always can).
	const char *(*card_problem)(void);
	// The built-in disks (builtin NULL: none, no I): whether name is one,
	// and writing them, also over those on the card already.
	bool (*builtin)(const char *name);
	drives_installed_t (*install)(uint8_t *buf, drives_step_t step, void *ctx);
	// What to ask before it, for more than the built-in disks there (a
	// machine whose ROMs it replaces). It or its answer NULL: only those.
	const char *(*replaces)(void);
	// Formatting the card (card NULL: no F): "SDHC, 7.4 GB, as FAT32", say,
	// into text, false if there is none; and doing it, leaving the card
	// mounted and the drives empty, step told how far it is. False: it failed.
	bool (*card)(char *text, size_t n);
	bool (*format)(uint8_t *buf, sdformat_step_t step, void *ctx);
	// Looking at the card again, put in or changed since (NULL: no C): mount
	// it, and the drives as saved on it, what was found into text.
	void (*look_again)(char *text, size_t n);
	bool look_restarts; // the machine cannot go on after that, whatever its drives are then
} drivepanel_program_t;

typedef struct {
	const drivepanel_program_t *program;
	char images[DRIVES_LIST_MAX][DRIVES_NAME_MAX + 1]; // on the card, sorted
	drives_format_t formats[DRIVES_LIST_MAX]; // theirs
	uint32_t sizes[DRIVES_LIST_MAX]; // in bytes
	unsigned n_images;
	int choice[DRIVES]; // index into images, -1: none
	int mounted[DRIVES]; // what was mounted when opened, as an index
	// The sets on the card, each as indices into images (-1: none), and
	// how many of its images are not on the card, or are for another kind
	// of drive (left as none).
	char sets[DRIVES_SETS_MAX][DRIVES_NAME_MAX + 1];
	int8_t set_choice[DRIVES_SETS_MAX][DRIVES];
	uint8_t set_missing[DRIVES_SETS_MAX], set_misfits[DRIVES_SETS_MAX];
	unsigned n_sets;
	int set;     // the set shown: the one the choices match, else -1
	char name[DRIVES_NAME_MAX + 1]; // a set's or a disk's (new) name, for the work on it
	unsigned disk;       // the disk selected (index into images)
	drives_format_t new_format; // the new disk's
	bool restart;        // the disks changed under the machine: restart it
	bool other_roms;     // ... and its ROMs: from power-on
	const char *message;
	char message_buf[76]; // what the last change did
} drivepanel_t;

// Read the card's images and the drives' assignments. program stays in use.
void drivepanel_open(drivepanel_t *p, const drivepanel_program_t *program);

// A drive's next image (dir 1) or previous (-1), past those it does not
// take or another drive has; and the next or previous set's images for the
// drives (p->set the set shown, p->message what of it is missing).
void drivepanel_step_drive(drivepanel_t *p, unsigned drive, int dir);
void drivepanel_step_set(drivepanel_t *p, int dir);

// Mount the changed drives and save the assignments. Returns the number of
// drives changed; *failed is set if one could not be mounted, p->restart
// if a fixed one changed: the machine must then start again from its reset.
unsigned drivepanel_apply(drivepanel_t *p, bool *failed);

// Save the drives as set p->name, or remove the set shown; the sets are
// read again, the drives kept as chosen, and p->message says how it went.
void drivepanel_save_set(drivepanel_t *p);
void drivepanel_remove_set(drivepanel_t *p);

// Rename the selected disk to p->name, or delete it; the images and sets
// are read again (the drives' choices kept, by name), and p->message says
// how it went.
void drivepanel_rename_disk(drivepanel_t *p);
void drivepanel_delete_disk(drivepanel_t *p);
void drivepanel_protect_disk(drivepanel_t *p); // or not, if it is

// Make the blank disk p->name of p->new_format, and select it. It takes
// seconds for a large one: busy is called after every piece written (the
// hang check), show when p->message (how far it is) has changed, to draw
// the panel. Either may be NULL.
typedef struct {
	void (*busy)(void);
	void (*show)(const drivepanel_t *p);
} drivepanel_progress_t;
void drivepanel_create_disk(drivepanel_t *p, const drivepanel_progress_t *progress);

// Install the program's built-in disks, or format the card (a minute on a
// large one: busy and show as for a blank disk, "Formatting the card: N%").
// Both read the
// panel again as it now is (choices not mounted yet are lost) and set
// p->restart when disks the machine may be using were replaced or are gone.
// Installing replaces the built-in disks that are there: the caller asks
// first if there are any.
bool drivepanel_has_builtin(const drivepanel_t *p);
void drivepanel_install(drivepanel_t *p, const drivepanel_progress_t *progress);
void drivepanel_format(drivepanel_t *p, const drivepanel_progress_t *progress);

// The card again, and the panel as it now is. It may be another card with
// disks of the same names, so p->restart is set where a fixed drive has or
// had one.
void drivepanel_look_again(drivepanel_t *p);

// What the drives have, "A: CPM22, B: WORK", or "none mounted".
void drivepanel_drives_text(char *text, size_t n);

// Do the work, one of the functions above, and leave the result in
// p->message; p->restart as above.
void drivepanel_run(drivepanel_t *p, drivepanel_action_t work, const drivepanel_progress_t *progress);

#endif
