#ifndef SETUP_H
#define SETUP_H

// SET-UP: a panel over the bottom text rows for editing the settings kept
// in flash. Portable C (no pico-sdk), host-tested; setupflow.c opens it over the
// terminal,
// feeds it key bytes and saves.
//
// Keys arrive as the bytes a VT100 keyboard sends (from the USB keyboard or
// from the host): Up/Down (ESC [ A/B or ESC O A/B) select a setting,
// Left/Right and Space change it, Return saves, Escape cancels, T shows the
// demo screen, R reboots the board, U opens the firmware update (fwpanel.h),
// V (or Return on the Display row, if it is the mode in use) the Video panel
// (videopanel.h), C the Clock panel (clockpanel.h), P the Printer panel
// (printpanel.h), Return on the Port row, with the WiFi modem saved and
// chosen, the Modem panel (WIFI_MODEM builds), and
// with machine_menu D opens the Drives
// panel and M leaves for the Z80 machine's menu. A lone ESC
// is only known to be the Escape key once SETUP_ESC_TIMEOUT_MS pass without
// the rest of a sequence (setup_tick).

#include <stdbool.h>
#include <stdint.h>

#include "panel.h"
#include "screen.h"
#include "settings.h"

#define SETUP_ITEMS SETTINGS_MAIN_FIELDS // rows: settings_main_field gives each one's field
// In a box (screen_frame): the top line with the title, the settings, a
// gap, the message, two help rows, the bottom line. The panels opened from
// it are drawn over its rows: none may be higher.
#define SETUP_ROWS (SETUP_ITEMS + 6)
#define SETUP_ESC_TIMEOUT_MS PANEL_ESC_TIMEOUT_MS

typedef enum {
	SETUP_NONE,   // nothing changed
	SETUP_REDRAW, // the panel changed
	SETUP_SAVE,   // Return: save values
	SETUP_CANCEL, // Escape: leave without saving
	SETUP_MACHINE, // M (with machine_menu): leave for the Z80 machine's menu
	SETUP_DRIVES,  // D (with machine_menu): the Drives panel (drivepanel.h)
	SETUP_DEMO,    // T: show the demo screen (demo.h) until a key
	SETUP_REBOOT,  // R: restart the board (unsaved changes are dropped)
	SETUP_FIRMWARE, // U: the firmware update panel (fwpanel.h)
	SETUP_VIDEO,    // V, or Return on the Display row: the Video panel (videopanel.h)
	SETUP_CLOCK,    // C: the Clock and sound panel (clockpanel.h)
	SETUP_PRINTER,  // P: the Printer panel (printpanel.h)
	SETUP_TELNET,   // N, terminal mode only: the Telnet panel (telnetpanel.h)
	SETUP_MODEM,    // Return on the Port row while the WiFi modem is in use: the Modem panel
} setup_action_t;

typedef struct {
	settings_t values;   // as edited
	unsigned item;       // the selected setting
	panel_keys_t keys;   // the key decoder
	const char *message; // shown in the panel until the next key; NULL: none
	bool machine_menu;   // offer M for the Z80 machine's menu (set after setup_open)
	bool no_rtscts;      // the board has no CTS/RTS pins: Flow control offers no RTS/CTS
	uint8_t saved_port;  // the Port as saved (and in use) when SET-UP opened
	uint8_t display;     // the Display in use: setupflow.c's to change
} setup_t;

void setup_open(setup_t *u, const settings_t *values);

// Select field f's row (one of SET-UP's own).
void setup_select(setup_t *u, unsigned f);

// One byte of key input, received at now_ms.
setup_action_t setup_input(setup_t *u, uint8_t c, uint32_t now_ms);

// Call regularly: a lone ESC becomes SETUP_CANCEL after the timeout.
setup_action_t setup_tick(setup_t *u, uint32_t now_ms);

// Draw the panel on rows top .. top + SETUP_ROWS - 1: a box in border, the
// text in fg on bg, the selected setting's name in bold and every current
// choice reversed (told apart by more than color, for the mono palette);
// title is shown after "SET-UP" in the top line.
void setup_draw(const setup_t *u, screen_t *s, unsigned top, const char *title, uint8_t fg, uint8_t bg,
	uint8_t border);

#endif
