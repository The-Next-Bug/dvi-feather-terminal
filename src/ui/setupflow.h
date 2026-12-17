#ifndef SETUPFLOW_H
#define SETUPFLOW_H

// The terminal's set-up as it runs (bd c0e.12.6, o62.5): the set-up frame
// (bios.h) over the terminal, opened by the SET-UP key or the host's
// CSI ? 999 ~ (bd o62.5.5: there is no page of SET-UP's own any more), the
// demo screen from its Exit tab, and the call window (bd o62.5.3: a bios-ui
// dialog, F11 in terminal mode): opening and closing them, the rows they
// cover and the cursor put back, the restart a setting needs, the width.
//
// The frame and the call window cover every row but the status line (the
// call window draws only its box: the rest stays as it was). Their bytes are
// taken in a queue and fed to them from the main loop (the frame's saves
// write flash, its widgets touch the card and the RTC).
//
// Portable C: the board is a setupflow_config_t (the terminal's is
// apps/terminal/setup_glue.c), so the host harness runs the same
// (test/harness/terminal.c).
//
// One of them has the keys at a time (setupflow.panel). Its keys come
// through setupflow_feed, on the boards from inside the USB stack: only the
// queue and the demo's end are done there; the rest is done by
// setupflow_poll, from the main loop.
//
// One for the program; core 0's. Cold code (ld/), so the main loop calls
// setupflow_poll only when setupflow_due.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "bios.h"
#include "fwpanel.h"
#include "hwlist.h"
#include "screen.h"
#include "settings.h"
#include "term.h"

// The saved rows' size (screen_stash_init) for both who keep some: the main
// screen while the alternate one is up (the terminal's rows at up to 132
// columns), and the rows under the frame. At 80 columns both fit at once; at
// 132, the frame over the alternate screen has no room and leaves its rows
// blank.
#define SETUPFLOW_STASH_MAX(a, b) ((a) > (b) ? (a) : (b))
#define SETUPFLOW_STASH_BYTES SETUPFLOW_STASH_MAX(SCREEN_STASH_BYTES(SCREEN_ROWS - 1, 132), \
	SCREEN_STASH_BYTES(SCREEN_ROWS - 1 + BIOS_ROWS, 80))
#define SETUPFLOW_BIOS_QUEUE 64 // the frame's key bytes, until the main loop (a power of two)
#define SETUPFLOW_DEMO_MS 5000 // at each of the demo's widths

typedef enum {
	SETUPFLOW_BIOS, // the set-up frame: every row but the status line
	SETUPFLOW_CALL, // the call window, a dialog over the terminal
	SETUPFLOW_DEMO, // the whole screen, until a key; then the frame again
} setupflow_id_t;

// CP/M mode: the machine stands still while set-up is open.
typedef struct {
	// Set-up is closed. reset: the frame asked for it (its Machine tab's
	// Reset, or the Storage tab's drives changed), the machine starts again.
	void (*closed)(bool reset);
} setupflow_machine_t;

typedef struct {
	screen_t *screen;
	term_t *term;
	screen_stash_t *stash; // for the rows under the frame
	const settings_t *settings; // in use: the colors, the sound chip's level for the demo's tune
	uint32_t (*now)(void);  // a millisecond clock
	void (*show)(void);     // show the screen now, during long work
	void (*busy)(void);     // called during long work (the hang check)
	void (*restart)(void);  // restart the board; does not return there
	// The demo screen at that width, what on its status line.
	void (*demo)(unsigned cols, const char *what);
	// The sound chip, for the demo's tune.
	bool (*sound_present)(void);
	void (*sound_attach)(bool on);
	void (*sound_write)(uint8_t reg, uint8_t value);
	uint8_t (*sound_read)(uint8_t reg);
	// The set-up frame: the firmware's widgets, the board's hooks
	// (bios_board.h), and what fills in the rest of bios_board_t: the
	// hardware list, the firmware update (its show: setupflow_show_firmware),
	// the keyboards and the stick.
	const bios_config_t *bios;
	const bios_board_t *bios_board;
	hwlist_fn hardware;
	void (*hardware_look)(void); // before the list is first shown (NULL: nothing)
	const fwpanel_platform_t *firmware;
	unsigned (*keyboards)(void);
	bool (*stick)(void);
	// The frame closed, its rows put back: what it changed in the program's
	// own widgets into settings (the platform's are in use already, through
	// the board's hooks), and the width set (setupflow_width). NULL: nothing.
	void (*bios_closed)(void);
	void (*bios_opening)(void); // before the frame opens (NULL: nothing)
	void (*clear_settings)(void); // erase every saved setting (the frame's Clear all)
	// The call window (bios_dialog_open's config; F11 in terminal mode),
	// NULL: none, F11 does nothing.
	const bios_config_t *call;
} setupflow_config_t;

typedef struct {
	bool active;          // open
	bool from_host;       // opened by the host, whose bytes are keys then
	setupflow_id_t panel; // what has the keys
	// The rest is the flow's own.
	const setupflow_config_t *config;
	const setupflow_machine_t *machine; // NULL: terminal mode
	enum { SETUPFLOW_NO_REQUEST, SETUPFLOW_OPEN, SETUPFLOW_DIAL } request; // a key's
	bool leave;          // the SET-UP key: as Esc in the frame or the call window
	bool demo_over;      // a key in the demo: back to the frame
	bool demo_asked;     // the frame's Exit tab asked for the demo
	bool redraw;         // the frame drawn again at the next pass (a new width)
	uint32_t saved_reverse;
	bool saved_cursor;
	uint8_t cover_top, cover_rows; // the rows saved under it
	unsigned cols;        // the terminal's width, though fewer may show
	unsigned opened_cols; // the width the settings gave when it opened
	unsigned demo_cols;
	uint32_t demo_switch; // ms: when the demo changes its width
	// The frame's key bytes, from the USB stack to the main loop.
	uint8_t bios_queue[SETUPFLOW_BIOS_QUEUE];
	unsigned bios_head, bios_tail;
} setupflow_t;

extern setupflow_t setupflow;
extern bios_t setupflow_bios; // the frame, or the call window, while open

// Closed, for this terminal. machine: CP/M mode, NULL in terminal mode.
// Both stay in use.
void setupflow_init(const setupflow_config_t *config, const setupflow_machine_t *machine);

// Open the frame with the modes as they are now, whatever set them.
void setupflow_open(bool from_host);

// Open it, saying message there (NULL: nothing); from the main loop.
void setupflow_open_bios(const char *message);

// Key bytes while it is open.
void setupflow_feed(const uint8_t *data, size_t len);

// The SET-UP key: opens the frame, or is its Escape (with changes it asks),
// the call window's (it closes), the demo's end. F11 in terminal mode: the
// call window, while nothing is open. Both for the main loop to do.
void setupflow_setup_key(void);
void setupflow_dial_key(void);

// For the frame's Exit tab (a widget's action, from the main loop): the
// demo screen until a key, then the frame again.
void setupflow_demo(void);

// Each main-loop pass, if due: what waits, the time.
static inline bool setupflow_due(void) {
	return setupflow.active || setupflow.request != SETUPFLOW_NO_REQUEST;
}
void setupflow_poll(void);

// The terminal's width for settings s, while the frame is open or as it
// closes: the width they give (Columns, the display mode, the terminal type)
// if that differs from the one they gave when it opened, else the width the
// host had set then, where the display mode has room for it. A new width
// clears the screen, as DECCOLM does, and what the frame covers with it; the
// frame is drawn again at once.
void setupflow_width(const settings_t *s);

// The width the terminal is to have with s (Columns as edited, the host's
// if Columns is as set-up found it), at most what s's Display mode has room
// for: what a new Display mode shows while set-up is open.
unsigned setupflow_columns(const settings_t *s);

// The firmware platform's show.
void setupflow_show_firmware(const fwpanel_t *p);

#endif
