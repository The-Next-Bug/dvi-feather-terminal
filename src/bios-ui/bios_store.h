#ifndef BIOS_STORE_H
#define BIOS_STORE_H

// A firmware's set-up bound to the settings store (bd o62.7.2;
// docs/ideas/bios-setup.md 2c): its widgets' working structs are the store's
// sections. Portable, host-tested (test_bios_store).
//
// From a bios_config_t, the store's tables (settings_store.h): a section for
// each widget's section tag, for each field's own one (bios_field_t.section,
// a row kept in another widget's section; a BIOS_MACHINE row's is the
// machine's, under the key bios_config_t.line gives) and for the machine's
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
#include "settings.h"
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

// ---- the program's set-up, bound to its slots (bd o62.7.5): one per
// program, so every firmware loads and saves the same way.

// Make the store for config and load it from slots (bios_store_load); false:
// no valid record (or the tables are wrong: bios_store_bound_fault), and the
// widgets have their defaults. A save then writes there.
bool bios_store_bind(const bios_config_t *config, const settings_slots_t *slots);
// A bios_config_t's save: the bound store's (false where nothing is bound).
bool bios_store_bound_save(bios_t *b);
// What is wrong with the bound config's tables, or NULL.
const char *bios_store_bound_fault(void);

// Whether the bound store's record held the section tag when it was read
// (bios_store_bind): false for one a firmware saved before it had it.
bool bios_store_bound_found(uint16_t tag);

// ---- the old settings, while the firmwares move (bd o62.7.5, until
// o62.12.2): which of the platform's sections a firmware has moved, whose
// values it then takes from the store into its settings_t, for the code that
// reads them there.
#define BIOS_MOVED_DISPLAY 0x01 // display, colors, palette, blank_after, status_line
#define BIOS_MOVED_CLOCK 0x02   // clock, clock_seconds, clock_date
#define BIOS_MOVED_SOUND 0x04   // bell, sound_level, sound_dac, sound_stereo
#define BIOS_MOVED_DIAG 0x08    // usb_log
// The four above. Not the line, which a firmware takes when it lists the
// Line widget: the terminal (o62.5.3), the TRS-80 (o62.8.4) and keyview.
#define BIOS_MOVED_PLATFORM 0x0f
// line_mode, line_modem, port, baud, framing, flow, printer_text,
// printer_idle, printer_target (bd o62.3.1); in WIFI_MODEM builds also
// wifi_ssid, wifi_password, wifi_addressing, wifi_address (bd o62.3.2). From an old record: the mode
// is the WiFi modem when port was, the CP/M printer was on (printer) or a
// host was dialed (telnet_host); managed when port was the WiFi modem.
#define BIOS_MOVED_LINE 0x10

// The moved sections' values (bios_display, bios_clock, bios_sound,
// bios_diag, bios_serial) into s.
void bios_store_to_settings(settings_t *s, unsigned moved);

// The other way: the moved sections' widgets take s's values (an old
// record's, carried over into the store, system_config_t.bios_from_record).
void bios_store_from_settings(const settings_t *s, unsigned moved);

#endif
