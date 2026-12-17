#ifndef BIOS_INTERNAL_H
#define BIOS_INTERNAL_H

// The types only bios-ui's own sources use: the widgets' state between
// keys, each kept in one static of its w_*.c (one of each at a time: set-up
// is open once), and fwflow.c's progress context. Not for a firmware: its
// interface is bios.h and bios_widgets.h.

#include <stdbool.h>
#include <stdint.h>

#include "bios_widgets.h"
#include "displayask.h"
#include "fwflow.h"

// The Clock's Date or Time being typed, over the frame (bios_hold).
typedef struct {
	uint8_t row;     // CLOCK_DATE or CLOCK_TIME (w_clock.c)
	char text[11];   // "2026-12-16" or "13:45:30"
	unsigned cursor; // on a digit
	uint32_t shown;  // the second shown (the poll draws again on a new one)
	uint32_t main_shown;
} bios_clock_edit_t;

// The Display mode's tries, one at a time.
typedef struct {
	uint8_t in_use; // the mode the output shows
	uint8_t kept;   // the Display mode setting it shows (another, if the machine cannot use that)
	uint8_t before; // trying: the mode before
	bool started;   // trying: the question's time runs
	displayask_t ask;
	char note[40];
} bios_display_try_t;

// What the Sound widget had heard last: a change to it sounds. quiet: the
// next apply is a put back, which does not.
typedef struct {
	bios_sound_t heard;
	bool quiet;
} bios_sound_heard_t;

// A line mode of the Line widget's (w_line.c's line_modes[], indexed by
// SETTINGS_LINE_*): what it gives the machine's uses, and its rows.
typedef struct {
	uint8_t gives; // LINE_*
	bool modem;    // a Zimodem on the line: the Modem row, and the printer's where a use prints
} bios_line_mode_t;

// The Line widget's managed modem while its Network sub-pane is open
// (w_line.c, bd o62.3.2; WIFI_MODEM builds).
typedef struct {
	bool open;      // the sub-pane
	uint8_t work;   // an action's work for the poll (its id), 0: none
	bool sent;      // a network was given to the module since set-up opened
	uint32_t shown; // what the pane shows of the modem (a hash): drawn again when it changes
	char text[96];  // the update's check: what the file is, or why not
	char question[128];
} bios_line_modem_t;

// The firmware update while its pane is open: one at a time.
typedef struct {
	fwpanel_t flow;
	fwpanel_platform_t plat; // the board's, shown through the frame
	bios_t *bios;
	bool open, work;
	char question[80];
} bios_firmware_state_t;

// fwflow.c's staging progress callback context.
typedef struct {
	fwpanel_t *p;
	const fwpanel_platform_t *plat;
} fwpanel_progress_t;

#endif
