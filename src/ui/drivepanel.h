#ifndef DRIVEPANEL_H
#define DRIVEPANEL_H

// The mount panel of any program with drives (drives.h's description, bd
// c0e.10.1): what is mounted on them, and a way to change it while the
// machine runs. Portable C (FatFs, drives.h), host-tested. In the terminal
// it is SET-UP's Drives panel in CP/M mode (src/ui/setupflow.c
// opens it with D over the same rows).
//
// Up/Down select a drive, Left/Right or Space step through the disk images
// on the card that the drive takes (and "none"), Return mounts the choices
// and saves them, Escape goes back without changes. A drive whose disk the
// machine cannot have changed under it (drives_slot_t's fixed) is mounted
// all the same, and drivepanel_apply says that the machine must restart.
//
// Named drive sets (bd f8w.6, drives.h): the Set row above A: steps through
// the sets on the card (Left/Right/Space), each filling in the drives
// (Return mounts them as above), and shows the set the drives match. S
// saves the drives as a set (its name typed in), R or Delete removes the
// set shown (after Y). Saving and removing touch the card, so they come
// back as actions for the caller to run (drivepanel_save_set, _remove_set).
//
// Tab switches to the Disks page (bd 5rq): every image on the card in a
// scrolling list (Up/Down, Page Up/Down, Home/End), with its format and
// the drive it is mounted on. R renames the selected one (its new name
// typed in), D or Delete deletes it (after Y): drivepanel_rename_disk,
// _delete_disk, run by the caller as above. N makes a blank disk (a name
// typed in, then its format): drivepanel_create_disk. A mounted disk stays
// mounted under its new name, and the sets naming it follow; a deleted one
// is unmounted. The RAM disk is neither renamed nor deleted. W sets or takes
// off the selected disk's write protection, where images have one
// (drives_can_protect): drivepanel_protect_disk.
//
// The card itself is also the Disks page's (bd c0e.10.5), where the
// program has the hooks for it: I installs the program's built-in disks
// (drivepanel_install), F formats the card after FORMAT is typed out
// (drivepanel_format). The panel opens on this page when the card has no
// disks, as there is nothing to mount. C, on both pages, looks at the card
// again, as the boards have no card detect (drivepanel_look_again).

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "drives.h"
#include "panel.h"
#include "screen.h"
#include "sdformat.h"

#define DRIVEPANEL_ROWS (DRIVES + 7) // in a box: the title line, the Set row, the drives, message, 2 help lines, the bottom line
#define DRIVEPANEL_ESC_TIMEOUT_MS PANEL_ESC_TIMEOUT_MS

typedef enum {
	DRIVEPANEL_NONE,
	DRIVEPANEL_REDRAW,
	DRIVEPANEL_CANCEL, // Escape
	// Work that touches the card, for the caller's main loop: drivepanel_run.
	DRIVEPANEL_APPLY,  // Return: drivepanel_apply
	DRIVEPANEL_SAVE_SET,   // drivepanel_save_set
	DRIVEPANEL_REMOVE_SET, // drivepanel_remove_set
	DRIVEPANEL_RENAME_DISK, // drivepanel_rename_disk
	DRIVEPANEL_DELETE_DISK, // drivepanel_delete_disk
	DRIVEPANEL_CREATE_DISK, // drivepanel_create_disk
	DRIVEPANEL_PROTECT_DISK, // drivepanel_protect_disk
	DRIVEPANEL_INSTALL, // drivepanel_install
	DRIVEPANEL_FORMAT,  // drivepanel_format
	DRIVEPANEL_LOOK_AGAIN, // drivepanel_look_again
} drivepanel_action_t;

static inline bool drivepanel_is_work(drivepanel_action_t a) {
	return a >= DRIVEPANEL_APPLY;
}

typedef enum {
	DRIVEPANEL_PROMPT_NONE,
	DRIVEPANEL_PROMPT_NAME,   // typing the name to save the drives as
	DRIVEPANEL_PROMPT_REMOVE, // Y removes the set shown
	DRIVEPANEL_PROMPT_RENAME, // typing the selected disk's new name
	DRIVEPANEL_PROMPT_DELETE, // Y deletes the selected disk
	DRIVEPANEL_PROMPT_NEW,    // typing a new disk's name
	DRIVEPANEL_PROMPT_FORMAT, // picking its format
	DRIVEPANEL_PROMPT_REPLACE, // Y replaces the built-in disks there, N keeps them
	DRIVEPANEL_PROMPT_CARD,   // FORMAT typed out to format the card
} drivepanel_prompt_t;

#define DRIVEPANEL_DISK_ROWS DRIVES // the Disks page's list rows, under its heading

// The program's own words in the panel, and its card. buf is the scratch
// buffer (SCRATCH_SIZE bytes), lent for the call.
typedef struct {
	const char *drives_title; // the box's title over the drives
	const char *disks_title;  // and over the Disks page
	const char *no_disks;     // that page with no disks on the card
	const char *applied;      // after a change was mounted; NULL: "Done"
	// Why the card cannot be used, NULL if it can (hook NULL: it always can).
	const char *(*card_problem)(void);
	// The built-in disks (builtin NULL: none, no I): whether name is one,
	// and writing them, those on the card already only if replace.
	bool (*builtin)(const char *name);
	drives_installed_t (*install)(bool replace, uint8_t *buf, drives_step_t step, void *ctx);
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
	unsigned n_images;
	int choice[DRIVES]; // index into images, -1: none
	int mounted[DRIVES]; // what was mounted when opened, as an index
	unsigned drive;      // selected
	// The sets on the card, each as indices into images (-1: none), and
	// how many of its images are not on the card, or are for another kind
	// of drive (left as none).
	char sets[DRIVES_SETS_MAX][DRIVES_NAME_MAX + 1];
	int8_t set_choice[DRIVES_SETS_MAX][DRIVES];
	uint8_t set_missing[DRIVES_SETS_MAX], set_misfits[DRIVES_SETS_MAX];
	unsigned n_sets;
	bool on_set; // the Set row is selected, not a drive
	int set;     // the set shown: the one the choices match, else -1
	drivepanel_prompt_t prompt;
	char name[DRIVES_NAME_MAX + 1]; // the name being typed
	bool disks_page;     // the Disks page, not the drives
	unsigned disk;       // the disk selected there (index into images)
	unsigned disk_top;   // the first one shown
	drives_format_t new_format; // the new disk's
	bool replace;        // drivepanel_install: also the disks on the card
	bool restart;        // the disks changed under the machine: restart it
	panel_keys_t keys;   // the key decoder
	const char *message;
	char message_buf[76]; // as wide as the box
} drivepanel_t;

// Read the card's images and the drives' assignments. program stays in use.
void drivepanel_open(drivepanel_t *p, const drivepanel_program_t *program);

drivepanel_action_t drivepanel_input(drivepanel_t *p, uint8_t c, uint32_t now_ms);
drivepanel_action_t drivepanel_tick(drivepanel_t *p, uint32_t now_ms);

// As Left/Right have them (for another set-up over the same panel state,
// the Storage widget, bd o62.4): a drive's next image (dir 1) or previous
// (-1), past those it does not take or another drive has; and the next or
// previous set's images for the drives (p->set the set shown, p->message
// what of it is missing).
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
void drivepanel_install(drivepanel_t *p, const drivepanel_progress_t *progress);
void drivepanel_format(drivepanel_t *p, const drivepanel_progress_t *progress);

// The card again, and the panel as it now is. It may be another card with
// disks of the same names, so p->restart is set where a fixed drive has or
// had one.
void drivepanel_look_again(drivepanel_t *p);

// What the drives have, "A: CPM22, B: WORK", or "none mounted".
void drivepanel_drives_text(char *text, size_t n);

// Do the work drivepanel_input returned, one of the functions above, and
// leave the panel showing the result in p->message. Returns whether the
// drives or the disks may have changed; p->restart as above.
bool drivepanel_run(drivepanel_t *p, drivepanel_action_t work, const drivepanel_progress_t *progress);

// Draw it like SET-UP (setup_draw): a box in border, text in fg on bg.
void drivepanel_draw(const drivepanel_t *p, screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border);

#endif
