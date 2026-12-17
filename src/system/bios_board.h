#ifndef BIOS_BOARD_H
#define BIOS_BOARD_H

// The RP2350's board for set-up's platform widgets (bios.h's bios_board_t,
// bd o62.9): every firmware's, so a widget acts on the hardware the same way
// in each. Each hook does it at once and keeps the program's settings_t in
// step with the widgets' values (bios_store_to_settings, for the sections it
// has moved), so the program's own code (its status line, its saves of the old
// record) sees the values in use. Cold code (ld/), from the main loop.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "bios.h"
#include "datetime.h"
#include "ff.h"
#include "settings.h"

typedef struct {
	settings_t *settings; // the program's values in use
	unsigned moved;       // its sections taken from the store (bios_store.h's BIOS_MOVED_*)
	// Its status line or colors changed: draw it again (NULL: nothing to do).
	void (*changed)(void);
	// Whether its status line can show the debug line SETTINGS_STATUS_DEBUG*
	// (NULL: none of them).
	bool (*status_debug)(uint8_t debug);
	// The USB log's card (system_set_usb_log's fs and mount); NULL: none.
	FATFS *log_fs;
	bool log_mount;
	// Its printer's last job as a line into text, for the Line widget; false
	// (or NULL): none yet, or it does not print.
	bool (*print_job)(char *text, size_t n);
} system_bios_t;

// The program's (kept), its settings' blanking and USB log then applied: so
// after system_start, once the card is the program's. Call once.
void system_bios_init(const system_bios_t *program);

// The hooks, for shell_platform_t's bios. Not the shell's own (the firmware,
// its update, the hardware list, keyboards, the stick).
extern const bios_board_t system_bios_board;

// The status line's clock as the settings in use have it (the Clock
// widget's, bios_clock), for a program's status line: its text into text,
// the colons on for the first half of each second as the terminal's; its
// length (every time as long), or 0 where it is off or the time is not real.
unsigned system_status_clock(char text[DATETIME_CLOCK_MAX + 1]);

#endif
