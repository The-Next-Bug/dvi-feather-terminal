#ifndef SETUP_H
#define SETUP_H

// SET-UP's main page: a panel over the bottom text rows for editing the
// settings kept in flash. Portable C (no pico-sdk), host-tested;
// setupflow.c opens it over the terminal, feeds it key bytes and saves. Its
// rows are a list of panelrows.h's, its rules panel.h's.
//
// It has the working copy of the settings (values), which the panels opened
// from it change too. While that is not what it was opened with, the page
// says so, and leaving it (Escape, the SET-UP key, M) asks first.
//
// Keys arrive as the bytes a VT100 keyboard sends (from the USB keyboard or
// from the host): the rows' (panelrows.h), F10 or S saves, Escape leaves, T
// shows the demo screen, R reboots the board without saving, U opens the
// firmware update (fwpanel.h), V the Video panel (videopanel.h), C the Clock
// panel (clockpanel.h), P the Printer panel (printpanel.h), H the
// hardware found (hwlist.h), Return on the Port row, with the WiFi modem saved and chosen, the Modem panel
// (WIFI_MODEM builds), and with machine_menu D opens the Drives panel and M
// leaves for the Z80 machine's menu. A lone ESC is only known to be the
// Escape key once SETUP_ESC_TIMEOUT_MS pass without the rest of a sequence
// (setup_tick).

#include <stdbool.h>
#include <stdint.h>

#include "panelrows.h"
#include "screen.h"
#include "settings.h"

#define SETUP_ITEMS SETTINGS_MAIN_FIELDS // rows: settings_main_field gives each one's field
// In a box (screen_frame): the top line with the title, the settings, a
// gap where "Not saved yet" shows, the message, two help rows, the bottom
// line. The panels opened from
// it are drawn over its rows: none may be higher, so WIFI_MODEM builds have
// one more in the gap for the Modem panel.
#define SETUP_ROWS (SETUP_ITEMS + 2 + PANEL_FOOT_ROWS + WIFI_MODEM)
#define SETUP_ESC_TIMEOUT_MS PANEL_ESC_TIMEOUT_MS

typedef enum {
	SETUP_NONE,   // nothing changed
	SETUP_REDRAW, // the panel changed
	SETUP_SAVE,   // F10, S, or the question's Y: save values and leave, for what leaving says
	SETUP_CANCEL, // leave without saving: Escape without changes, or the question's N
	SETUP_MACHINE, // M (with machine_menu): leave for the Z80 machine's menu
	SETUP_DRIVES,  // D (with machine_menu): the Drives panel (drivepanel.h)
	SETUP_DEMO,    // T: show the demo screen (demo.h) until a key
	SETUP_REBOOT,  // R: restart the board (unsaved changes are dropped)
	SETUP_FIRMWARE, // U: the firmware update panel (fwpanel.h)
	SETUP_VIDEO,    // V: the Video panel (videopanel.h)
	SETUP_CLOCK,    // C: the Clock and sound panel (clockpanel.h)
	SETUP_PRINTER,  // P: the Printer panel (printpanel.h)
	SETUP_TELNET,   // N, terminal mode only: the Telnet panel (telnetpanel.h)
	SETUP_MODEM,    // Return on the Port row while the WiFi modem is in use: the Modem panel
	SETUP_DIAL,     // leave without saving, for the Telnet panel's call by values (setup_dial)
	SETUP_HARDWARE, // H: the hardware found (hwlist.h)
	SETUP_HOST,     // back from that question: the Telnet panel at its host
} setup_action_t;

typedef struct {
	settings_t values;   // as edited
	settings_t opened;   // as it was opened: what differs is not saved
	panel_rows_t rows;   // its message too
	bool machine_menu;   // CP/M mode: offer M for the Z80 machine's menu (set after setup_open)
	bool no_rtscts;      // the board has no CTS/RTS pins: Flow control offers no RTS/CTS
	bool asking;         // whether to save, on the way out
	setup_action_t leaving; // what for: SETUP_CANCEL, SETUP_MACHINE or SETUP_DIAL
} setup_t;

// With the settings in use. u must stay where it is.
void setup_open(setup_t *u, const settings_t *values);

// Whether something is not saved, and whether saving it restarts the board
// (the Mode, the Port).
bool setup_changed(const setup_t *u);
bool setup_restarts(const setup_t *u);

// The way out, as Escape: SETUP_CANCEL, or SETUP_REDRAW where it asks, or
// was asking and is the page again (SETUP_HOST: the Telnet panel).
setup_action_t setup_leave(setup_t *u);
// The same to dial: SETUP_DIAL at once, or asks; N dials too.
setup_action_t setup_dial(setup_t *u);

// Select field f's row (one of SET-UP's own).
void setup_select(setup_t *u, unsigned f);

// One byte of key input, received at now_ms.
setup_action_t setup_input(setup_t *u, uint8_t c, uint32_t now_ms);

// Call regularly: a lone ESC is the Escape key after the timeout.
setup_action_t setup_tick(setup_t *u, uint32_t now_ms);

// Draw the panel on rows top .. top + SETUP_ROWS - 1: a box in border, the
// text in fg on bg, the selected setting's name in bold and every current
// choice reversed (told apart by more than color, for the mono palette);
// title is shown after "SET-UP" in the top line.
void setup_draw(const setup_t *u, screen_t *s, unsigned top, const char *title, uint8_t fg, uint8_t bg,
	uint8_t border);

#endif
