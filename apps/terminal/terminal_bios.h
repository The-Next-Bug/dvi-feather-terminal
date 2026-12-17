#ifndef TERMINAL_BIOS_H
#define TERMINAL_BIOS_H

// The terminal's set-up (bd o62.5): the set-up frame's config, B on SET-UP's
// page (setupflow.h), with the terminal's own widget on the Machine tab, kept
// in the settings store's Z80_CPM section (C001). Portable: the harness runs
// the same (test/harness/terminal.c).

#include <stdbool.h>
#include <stdint.h>

#include "bios.h"
#include "settings.h"

// C001's keys (docs/ideas/bios-setup.md): never reused or given another
// meaning. 09 on (the line's use, the host's call) are still SET-UP's, in
// the old record, until the Line widget (o62.5.3).
#define TERMINAL_BIOS_MODE 0x01
#define TERMINAL_BIOS_SPEED 0x02
#define TERMINAL_BIOS_COLUMNS 0x03
#define TERMINAL_BIOS_BACKSPACE 0x04
#define TERMINAL_BIOS_ECHO 0x05
#define TERMINAL_BIOS_NEWLINE 0x06
#define TERMINAL_BIOS_TYPE 0x07
#define TERMINAL_BIOS_CHARSET 0x08

// The terminal widget's values, one byte each with settings_t's meaning, in
// the keys' order.
typedef struct {
	uint8_t mode;      // SETTINGS_MODE_*: a new one restarts the board
	uint8_t speed;     // cpu_speed
	uint8_t columns;   // 80 or 132
	uint8_t backspace; // 0x7f or 0x08
	uint8_t echo;      // local_echo
	uint8_t newline;   // LNM
	uint8_t type;      // term_type
	uint8_t charset;   // SETTINGS_CHARSET_*
} terminal_bios_t;

extern const bios_config_t terminal_bios;
extern terminal_bios_t terminal_bios_values;

// The program's settings, read for what fixes a row (the display mode),
// whether the CP/M machine runs (cpm: its reset row), and width, which sets
// the terminal's width as Columns changes (setupflow_width); set before the
// frame opens. The Storage widget is the program's to start
// (bios_storage_init).
void terminal_bios_init(const settings_t *settings, bool cpm, void (*width)(const settings_t *s));

// The widget's values into the program's settings_t, after the store was
// read and whenever the frame closes.
void terminal_bios_to_settings(settings_t *s);

// The old record's values for the terminal's own widgets, while the settings
// store has none (system_config_t.bios_from_record): an upgrade keeps them.
void terminal_bios_from_record(const settings_t *s);

#endif
