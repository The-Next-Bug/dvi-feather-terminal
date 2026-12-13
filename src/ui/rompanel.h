#ifndef ROMPANEL_H
#define ROMPANEL_H

// The ROM panel of any program with ROM slots (romslots.h, bd c0e.10.6):
// what is in each, and a way to change it. Portable C, host-tested; the
// shell opens it from its menu and from its screen for a missing ROM.
//
// Up/Down select a slot, Left/Right step through none, the slot's default
// file (also when it is missing) and the files on the card, Space turns the
// slot on or off, A types another address, R puts every slot back as the
// machine has it, C copies files from a USB stick (rombrowser.h). Return saves the choices on the card, Escape leaves them
// as they were. They count from the machine's next start, as does a ROM in
// use that was copied over: the caller's job once changed is set.
//
// Opening the panel, stepping, copying and Return read or write the card, so input
// is for the main loop, never the USB stack's callbacks.

#include <stdbool.h>
#include <stdint.h>

#include "panel.h"
#include "rombrowser.h"
#include "romslots.h"
#include "screen.h"

#define ROMPANEL_ROWS (ROMSLOTS_MAX + 7) // in a box: the title line, the heading, the slots, 2 about the selected one, 2 help lines, the bottom line
#define ROMPANEL_FILES 128 // files offered at most, of the card or a directory of the stick

typedef enum {
	ROMPANEL_NONE,
	ROMPANEL_REDRAW,
	ROMPANEL_CLOSE, // Escape
} rompanel_action_t;

typedef struct {
	rom_file_t files[ROMPANEL_FILES]; // the card's, while browsing the browser's
	unsigned n_files;
	romslot_choice_t choices[ROMSLOTS_MAX];
	romslot_state_t states[ROMSLOTS_MAX]; // what they come to
	unsigned slot;       // selected
	bool typing;         // an address
	char address[8 + 1]; // typed so far
	bool changed;        // since it was opened, choices were saved or a ROM in use copied over
	const char *problem; // why the card cannot be used, or NULL
	bool browsing;
	rombrowser_t browser;
	bool stick;          // rompanel_stick's last
	panel_keys_t keys;   // the key decoder
	const char *message;
	char message_buf[72];
} rompanel_t;

// Read the files and the saved choices. problem: why the card cannot be
// used, shown, or NULL.
void rompanel_open(rompanel_t *p, const char *problem);

rompanel_action_t rompanel_input(rompanel_t *p, uint8_t c, uint32_t now_ms);
// Whether a USB stick is mounted, on each pass: the browser follows.
rompanel_action_t rompanel_stick(rompanel_t *p, bool there);
rompanel_action_t rompanel_tick(rompanel_t *p, uint32_t now_ms);

// Draw it as the drive panel: a box in border, text in fg on bg.
void rompanel_draw(const rompanel_t *p, screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border);

#endif
