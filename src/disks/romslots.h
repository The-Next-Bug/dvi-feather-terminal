#ifndef ROMSLOTS_H
#define ROMSLOTS_H

// A machine's ROM slots (bd c0e.10.6): what ROM files go where in its
// address space, as the user chose, or else as the machine has it.
//
// The machine describes its slots once, as it does its drives: each with an
// address, a size and perhaps the name of the file it has by default. A
// slot has the file it is given, or none; none is ever looked for (user,
// 2026-12-13). Any file will do: a shorter one is padded to the slot's
// size, a longer one runs on past it and takes the address space it needs.
// Slots are loaded in order, so where two meet, the later one is what is
// there.
//
// The user's choices (a file or none, another address, the slot on or off) are on
// the card, beside the ROMs: ROMS.CFG in the drives' directory, a line for
// each slot that is not as the machine has it:
//   MAIN=BOX10.ROM,8000,ON
// the file empty for none, the address (hex) empty for the slot's.
//
// Portable C over FatFs, host-tested; cold code.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "romfile.h"

#define ROMSLOTS_MAX 8
#define ROMSLOTS_LABEL_MAX 5

typedef struct {
	const char *label; // capitals and digits; in ROMS.CFG, so never changed
	const char *what;  // "Model III ROM"
	uint32_t address, size; // its place by default, and its least size
	const char *file;   // its file by default, in capitals: "MODEL3.ROM"; NULL: none
	const rom_t *known; // the ROMs known for it, to tell the user what a file is
	unsigned n_known;
	bool needed; // the machine does not start without it; it cannot be off
	bool off;    // off unless the user turns it on
} romslot_t;

#define ROMSLOTS_PAD(value) (0x100u | (value))

typedef struct {
	const char *title; // the ROM panel's: "The demo machine's ROMs"
	const romslot_t *slots;
	unsigned n; // up to ROMSLOTS_MAX
	// The address space ROMs can be in: size bytes from address base, here
	// in memory (the machine's, or a copy it reads).
	uint8_t *memory;
	uint32_t base, size;
	uint16_t pad; // ROMSLOTS_PAD of what pads a short ROM and is where none is; 0: FFh
} romslots_config_t;

// What the user chose for a slot.
typedef struct {
	char file[ROM_FILE_MAX + 1]; // "": none
	uint32_t address;
	bool on;
} romslot_choice_t;

// What a slot has in it now.
typedef struct {
	bool on;
	uint32_t address, length; // what it takes, padding included; 0: nothing
	rom_result_t result;
	rom_report_t report;
} romslot_state_t;

// config stays in use; nothing is loaded yet. After drives_init. NULL: the
// machine has no ROM slots.
void romslots_init(const romslots_config_t *config);
const romslots_config_t *romslots_config(void);

// The choices of a machine as it comes.
void romslots_defaults(romslot_choice_t choices[ROMSLOTS_MAX]);
// As saved on the card: the defaults where nothing is.
void romslots_read(romslot_choice_t choices[ROMSLOTS_MAX]);
// Save them; with all as by default, ROMS.CFG is deleted.
bool romslots_write(const romslot_choice_t choices[ROMSLOTS_MAX]);

// The ROMs of a drive set (bd o62.4.3): lines in the set file
// (drives_set_path) after its drives, a slot's as in ROMS.CFG with ROM. before
// it, every slot's:
//   ROM.MAIN=MODEL3.ROM,,ON
// A set without them leaves the ROMs as they are. romslots_set_read: the
// defaults, then the set's lines; false if the set has none (or cannot be
// read). romslots_set_write: the set's ROM lines replaced by choices', its
// drives' lines kept (the file made if it is not there).
#define ROMSLOTS_SET_PREFIX "ROM."
bool romslots_set_read(const char *set, romslot_choice_t choices[ROMSLOTS_MAX]);
bool romslots_set_write(const char *set, const romslot_choice_t choices[ROMSLOTS_MAX]);

// What would be in slot n with that choice: the file, and the length it
// takes (ROM_NO_ROOM when that file runs past the address space). Reads the
// file for its checksum.
void romslots_look(unsigned n, const romslot_choice_t *choice, romslot_state_t *state);

// Fill the address space as saved. False if the machine cannot start: a
// needed ROM is not there, or a file the user chose. A slot that may be
// empty is when only its default file is missing.
bool romslots_load(void);

// Slot n as romslots_load left it, and whether it kept the machine from
// starting.
const romslot_state_t *romslots_state(unsigned n);
bool romslots_failed(unsigned n);

// Slot n's state in a line for the user: "Model III ROM: none in /TRS80 on
// the card".
void romslots_message(char *text, size_t size, unsigned n);

#endif
