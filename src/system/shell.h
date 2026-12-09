#ifndef SHELL_H
#define SHELL_H

// The platform's shell around a guest program (bd c0e.3.4): what keyview
// and gfxtest shared, for any program whose guest (an event list, test
// pages, an emulated machine) has the keyboard most of the time.
//   - At start, a screen for SHELL_START_MS, the boot window: U there
//     installs FIRMWARE.UF2 from the SD card or a USB stick (the firmware
//     panel, fwpanel.c), the way back to the terminal on boards without a
//     BOOTSEL button; any other key, or the time running out, starts the
//     guest. The status line counts keyboards and says whether a stick is
//     mounted, so U is seen in time; a crash report the last run ended
//     with is shown.
//   - While the guest runs, its escape (Ctrl+Alt+Del held for 2 s,
//     KEYROUTE_ESCAPE_DEFAULT) opens the menu: U the update, R a restart,
//     Esc or Return back to the guest.
// The keys go to the guest or to the shell (keyroute.c): the shell's
// through the VT100 encoder (vtkeys.c, ANSI) and the panels' decoder
// (panel.c), as SET-UP's do. Everything is drawn into the program's
// screen; over a running guest the menu and the panel cover rows, which
// the program is told about (cover, uncover), so it can keep them (a
// stash) or show them as text rows over its picture.
//
// Core 0's, from the main loop; cold code (ld/).

#include <stdbool.h>
#include <stdint.h>

#include "keyroute.h"
#include "screen.h"

#define SHELL_START_MS 10000 // as the terminal's logo: monitors take seconds to show a new signal
#define SHELL_STATUS_ROW (SCREEN_ROWS - 1)
#define SHELL_START_HINT_ROW 2
#define SHELL_START_COUNT_ROW 6
#define SHELL_START_CRASH_ROW 7 // and the row below it
#define SHELL_FW_TOP 9 // the firmware panel's box, to above the status line
#define SHELL_MENU_TOP 12 // the menu's box
#define SHELL_MENU_ROWS 7

typedef struct {
	screen_t *screen;   // 80 columns at least
	const char *title;  // the start screen's first line, e.g. "keyview: USB key events on <board>"
	const char *menu_title; // its menu's box, e.g. "keyview menu"
	const char *menu_note;  // the menu's last line: about the guest
	const char *starts_now; // "Any other key starts keyview now."
	const char *countdown;  // with one %u, the seconds left: "keyview starts in %u s."
	const char *previous_crash; // system_start's: shown on the start screen, or NULL
	uint8_t box_bg;     // the boxes' frame (settings_colors' status_bg)
	// The guest's key events (inside usbkbd_poll).
	key_event_fn guest_key;
	void *guest_ctx;
	// The guest starts (the start screen is over, its rows cleared): draw
	// its screen. From shell_poll.
	void (*guest_start)(void);
	// The menu or the panel is about to cover rows top .. top + rows - 1
	// of the running guest's screen (again, with other rows, when the
	// panel opens from the menu); uncover: they are closed, their rows
	// cleared. NULL: nothing to do.
	void (*cover)(unsigned top, unsigned rows);
	void (*uncover)(void);
} shell_config_t;

typedef enum {
	SHELL_START,  // the start screen: U or the countdown
	SHELL_UPDATE, // the firmware panel
	SHELL_MENU,   // the menu over the guest
	SHELL_GUEST,  // the guest has the keys
} shell_mode_t;

// Set up the key routes (the shell's side first) and show the start
// screen. config must stay. Before usbkbd_init(shell_usb_key, NULL).
void shell_init(const shell_config_t *config);

// usbkbd.h's key handler for usbkbd_init: every event through the route.
void shell_usb_key(void *ctx, const key_event_t *ev);

// Each main-loop pass: the escape's hold, the menu side's keys and the
// start screen, menu and panel. Returns what has the keys now.
shell_mode_t shell_poll(void);

#endif
