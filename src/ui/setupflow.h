#ifndef SETUPFLOW_H
#define SETUPFLOW_H

// SET-UP as it runs (bd c0e.12.6): what connects its main page (setup.h) and
// the panels over the same rows (Video, Clock and sound, Printer, Telnet,
// Modem, Drives, the hardware, the firmware update) and the demo with the terminal under
// it: opening and closing, the rows and the cursor put back, saving, the
// restart a setting needs, what is seen and heard of a setting being edited.
//
// A new Display is tried, not restarted into (bd c0e.12.1): at the Video
// panel's Return the mode changes and displayask.h asks, over SET-UP's rows. A
// key lets the Return go on; without one the mode before is back, and the
// panel. Flash has it only once SET-UP's page saves;
// left without saving, the saved mode is back. The terminal's screen stays
// as it is meanwhile, its columns past 80 unseen where there is no room.
//
// Portable C: the board is a setupflow_config_t (the terminal's is
// apps/terminal/setup_glue.c), so the host harness runs the same
// (test/harness/terminal.c).
//
// One of them has the keys at a time (setupflow.panel). Its keys come
// through setupflow_feed, on the boards from inside the USB stack: only
// drawing is done there, anything slow or touching the card, the flash or
// the RTC is noted and done by setupflow_poll, from the main loop. Keys that
// come while such work waits are dropped.
//
// One for the program; core 0's. Cold code (ld/), so the main loop calls
// setupflow_poll only when setupflow_due.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "clockpanel.h"
#include "displayask.h"
#include "drivepanel.h"
#include "fwpanel.h"
#include "hwlist.h"
#include "printpanel.h"
#include "screen.h"
#include "settings.h"
#include "setup.h"
#include "telnetpanel.h"
#include "term.h"
#include "videopanel.h"

#define SETUPFLOW_TOP (SCREEN_ROWS - 1 - SETUP_ROWS) // the first of SET-UP's rows, above the status line
// The saved rows' size (screen_stash_init) for both who keep some: the main
// screen while the alternate one is up (the terminal's rows at up to 132
// columns), and the rows under SET-UP. At 80 columns both fit at once; at
// 132, SET-UP over the alternate screen has no room and leaves its rows
// blank.
#define SETUPFLOW_STASH_MAX(a, b) ((a) > (b) ? (a) : (b))
#define SETUPFLOW_STASH_BYTES SETUPFLOW_STASH_MAX(SCREEN_STASH_BYTES(SCREEN_ROWS - 1, 132), \
	SCREEN_STASH_BYTES(SCREEN_ROWS - 1 + SETUP_ROWS, 80))
#define SETUPFLOW_DEMO_MS 5000 // at each of the demo's widths

typedef enum {
	SETUPFLOW_MAIN, // SET-UP's own page
	SETUPFLOW_VIDEO,
	SETUPFLOW_CLOCK,
	SETUPFLOW_PRINTER,
	SETUPFLOW_TELNET,
	SETUPFLOW_MODEM,
	SETUPFLOW_DRIVES,
	SETUPFLOW_FIRMWARE,
	SETUPFLOW_HARDWARE, // the hardware found, until Escape
	SETUPFLOW_DEMO, // the whole screen, until a key
	SETUPFLOW_ASK,  // the Video panel's: whether to keep the display mode
	SETUPFLOW_PANELS
} setupflow_id_t;

// One of them. input and tick return its own actions, where 0 is nothing
// and SETUPFLOW_REDRAW (every panel's ..._REDRAW) draws it again.
#define SETUPFLOW_REDRAW 1
typedef struct {
	uint8_t rows;   // drawn at the bottom of SET-UP's, blank ones above; 0: it draws the whole screen
	uint32_t later; // the actions (bit a: action a) that wait for the main loop
	void (*draw)(screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border);
	int (*input)(uint8_t c, uint32_t now_ms);
	int (*tick)(uint32_t now_ms); // each main-loop pass without an action waiting
	void (*run)(int action);      // do any other action; it draws what there is then
} setupflow_panel_t;

// The calls of the Telnet panel. Texts: what it says then.
typedef struct {
	const char *(*type)(void);             // the terminal type's name without an override
	const char *(*call)(void);             // the host of the call that is up, NULL: none
	const char *(*dial)(const settings_t *s); // by s, saved or not; NULL: dialed, else why not
	const char *(*hang_up)(void);
} setupflow_telnet_t;

// CP/M mode: the machine stands still while SET-UP is open.
typedef struct {
	const drivepanel_program_t *drives;
	// SET-UP is closed. reset: by W, the machine starts again. changed: the
	// Drives panel changed the drives or the disks; restart: so that the
	// machine cannot go on.
	void (*closed)(bool reset, bool changed, bool restart);
} setupflow_machine_t;

typedef struct {
	screen_t *screen;
	term_t *term;
	screen_stash_t *stash; // for the rows under SET-UP
	const char *title;     // after "SET-UP" on its first line
	const settings_t *settings; // as saved (store changes them)
	// Show this Display setting's mode, the screen rendered for it. At first,
	// and whenever SET-UP is closed, it is the saved one.
	void (*set_display)(uint8_t display);
	bool no_rtscts;         // the board has no CTS/RTS pins
	bool has_dac;           // it has a DAC
	uint32_t (*now)(void);  // a millisecond clock
	void (*show)(void);     // show the screen now, during long work
	void (*busy)(void);     // called during long work (the hang check)
	void (*restart)(void);  // restart the board; does not return there
	bool (*store)(const settings_t *s); // save them; false: it failed
	void (*apply)(const settings_t *s); // use them, the width apart
	// The demo screen at that width, what on its status line.
	void (*demo)(unsigned cols, const char *what);
	// What an edited setting looks and sounds like, before it is saved.
	void (*palette)(const settings_t *s); // each pass
	void (*bell_level)(uint8_t level);
	void (*bell)(void);
	void (*sound_level)(uint8_t level);
	void (*sound_stereo)(uint8_t layout);
	// The sound chip, for the demo's tune and the chime.
	bool (*sound_present)(void);
	void (*sound_attach)(bool on);
	void (*sound_write)(uint8_t reg, uint8_t value);
	uint8_t (*sound_read)(uint8_t reg);
	// The clock; kept: the board keeps it over power-off.
	uint32_t (*time)(void);
	void (*set_time)(uint32_t secs);
	bool (*time_kept)(void);
	void (*printer_last)(char *text, size_t size); // what the last job did
	const setupflow_telnet_t *telnet;
	hwlist_fn hardware; // the rows of H
	void (*hardware_look)(void); // before they are first shown (NULL: nothing)
	const fwpanel_platform_t *firmware; // its show: setupflow_show_firmware
	// The WiFi modem's panel, the program's own, and what opens it, before
	// it is drawn (NULL: none).
	const setupflow_panel_t *modem;
	void (*modem_open)(const settings_t *edited);
	// SET-UP left without saving (not to dial): the modem goes back to the
	// saved network if the panel gave it another (NULL: nothing).
	void (*modem_unsaved)(void);
} setupflow_config_t;

typedef struct {
	bool active;          // open
	bool from_host;       // opened by the host, whose bytes are keys then
	setupflow_id_t panel; // what has the keys
	setup_t ui;           // SET-UP's page, with the settings as edited
	// The rest is the flow's own.
	const setupflow_config_t *config;
	const setupflow_machine_t *machine; // NULL: terminal mode
	enum { SETUPFLOW_NO_REQUEST, SETUPFLOW_OPEN, SETUPFLOW_DIAL } request; // a key's
	bool leave;          // the SET-UP key: close, without the open panel's changes
	int work;            // the panel's action for the main loop, 0: none
	uint32_t saved_reverse;
	bool saved_cursor;
	uint8_t bell_heard, sound_heard, stereo_heard; // the levels and the layout last set
	bool drives_changed, drives_restart; // since it was opened
	bool telnet_direct;  // the Telnet panel opened by F11: leaving it leaves SET-UP too
	uint8_t display; // the mode in use
	displayask_t ask;
	uint8_t ask_previous; // the mode before the question
	unsigned cols;      // the terminal's width, though fewer may show
	unsigned demo_cols;
	uint32_t demo_switch; // ms: when the demo changes its width
	uint32_t hardware_next; // ms: when the hardware is listed again
	unsigned hardware_first; // the row of the list on top
	// The open panel's.
	union {
		videopanel_t video;
		clockpanel_t clock;
		struct {
			printpanel_t print;
			char print_last[64]; // what its last line shows
		};
		telnetpanel_t telnet;
		drivepanel_t drives;
		fwpanel_t fw;
	};
} setupflow_t;

extern setupflow_t setupflow;

// Closed, for this terminal. machine: CP/M mode, NULL in terminal mode.
// Both stay in use.
void setupflow_init(const setupflow_config_t *config, const setupflow_machine_t *machine);

// Open it with the modes as they are now, whatever set them.
void setupflow_open(bool from_host);

// Key bytes while it is open.
void setupflow_feed(const uint8_t *data, size_t len);

// The SET-UP key: opens it, or leaves it, from a panel too, dropping what
// was changed in that; with other changes it asks (the demo: back to SET-UP). F11 in terminal mode: opens the Telnet panel at the host. Both
// for the main loop to do, and both any key for the question (in CP/M mode
// too: F11 comes here while SET-UP is open).
void setupflow_setup_key(void);
void setupflow_dial_key(void);

// Each main-loop pass, if due: what waits, the panels' time.
static inline bool setupflow_due(void) {
	return setupflow.active || setupflow.request != SETUPFLOW_NO_REQUEST;
}
void setupflow_poll(void);

// For the modem's panel: draw the open panel, and go back to SET-UP's page.
void setupflow_draw(void);
void setupflow_main(const char *message);

// The firmware platform's show.
void setupflow_show_firmware(const fwpanel_t *p);

#endif
