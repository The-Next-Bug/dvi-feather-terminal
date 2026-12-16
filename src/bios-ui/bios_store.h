#ifndef BIOS_STORE_H
#define BIOS_STORE_H

// A firmware's set-up bound to the settings store (bd o62.7.2;
// docs/ideas/bios-setup.md 2c): its widgets' working structs are the store's
// sections. Portable, host-tested (test_bios_store).
//
// From a bios_config_t, the store's tables (settings_store.h): a section for
// each widget's section tag, for each field's own one (bios_field_t.section,
// a row kept in another widget's section) and for the machine's
// (bios_config_t.machine, written even empty), in the order of their tags
// (the platform's first, the machine's last). In a section, every row with a
// key, of every widget naming it, sub-panes' rows too, each where it is in
// its own widget's struct; several widgets may share a section.
//
// Every widget is read and written, the ones whose hardware is not there too
// (bios_widget_t.present): their values are kept for a board that has it.
//
// The tables are checked as they are made: a key 01h-7FFFh and in a
// section once, a key on every stored row (choice, text, secret, address) of
// a widget with a section and only on those, a choice with its choices, a
// text's max 1 to BIOS_TEXT_MAX, every value inside its widget's struct, the
// whole record at its longest within SETTINGS_BODY_MAX.

#include <stdbool.h>
#include <stdint.h>

#include "bios.h"
#include "settings_store.h"

#define BIOS_STORE_SECTIONS 8 // the platform's five, the machine's, room for two
#define BIOS_STORE_FIELDS 64

typedef struct {
	const bios_config_t *config;
	const char *fault; // what is wrong with its tables (NULL: nothing); it then never loads or saves
	unsigned longest;  // the record's body at its longest, every text full
	settings_schema_t schema;
	settings_section_t sections[BIOS_STORE_SECTIONS];
	settings_store_field_t fields[BIOS_STORE_FIELDS];
} bios_store_t;

// Make the store's tables for a config; NULL, or what is wrong with them
// (also s->fault).
const char *bios_store_init(bios_store_t *s, const bios_config_t *config);

// Every widget's defaults (the frame's F9 sets the same, for the widgets
// there), then the newer saved record's values over them; false: there was
// no valid record (or the tables are wrong), and they are the defaults.
bool bios_store_load(const bios_store_t *s, const settings_slots_t *slots);

// The widgets' working structs into the slot not holding the newer record;
// false: it did not fit, did not read back or the tables are wrong, and the
// other slot is as it was.
bool bios_store_save(const bios_store_t *s, const settings_slots_t *slots);

// Every widget's defaults, present or not.
void bios_store_defaults(const bios_config_t *config);

#endif
