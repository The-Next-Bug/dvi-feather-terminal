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
// meaning. Those not here yet are still SET-UP's page's, in the old record.
#define TERMINAL_BIOS_COLUMNS 0x03

// The terminal widget's values: settings_t's meanings.
typedef struct {
	uint8_t columns; // 80 or 132
} terminal_bios_t;

extern const bios_config_t terminal_bios;
extern terminal_bios_t terminal_bios_values;

// The program's settings, read for what fixes a row (the display mode, the
// terminal type); set before the frame opens.
void terminal_bios_init(const settings_t *settings);

// The widget's values into the program's settings_t, after the store was
// read and whenever the frame closes.
void terminal_bios_to_settings(settings_t *s);

// The old record's values for the terminal's own widgets, while the settings
// store has none (system_config_t.bios_from_record): an upgrade keeps them.
void terminal_bios_from_record(const settings_t *s);

#endif
