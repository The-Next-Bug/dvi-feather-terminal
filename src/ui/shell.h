#ifndef SHELL_H
#define SHELL_H

// The platform's shell around a guest program (bd c0e.3.4): what keyview
// and gfxtest share, for any program whose guest (an event list, test
// pages, an emulated machine) has the keyboard most of the time.
//   - At start, the program's logo if it has one (logo), for the first
//     SHELL_LOGO_MS, then a screen for the rest of SHELL_START_MS, the boot
//     window: U, under the logo too, or there
//     installs FIRMWARE.UF2 from the SD card or a USB stick (the firmware
//     panel, fwpanel.c), the way back to the terminal without a PC; any
//     other key, or the time running out, starts the
//     guest. Under that the hardware found, with a machine's card and
//     drives. The status line counts keyboards and says whether a stick is
//     mounted, so U is seen in time; a crash report the last run ended
//     with is shown.
//   - While the guest runs, its escape (Ctrl+Alt+Del held for 2 s,
//     KEYROUTE_ESCAPE_DEFAULT) opens the menu: V the program's settings if
//     it has any (optionpanel.h), U the update, R a restart,
//     Esc or Return back to the guest.
// The menu is the program's main page, by panel.h's rules: what V changed is
// in use at once, F10 or S there saves it and goes back to the guest, and the
// menu left otherwise, also by a reset, asks whether to save. A restart does
// not save.
// The keys go to the guest or to the shell (keyroute.c): the shell's
// through the VT100 encoder (vtkeys.c, ANSI) and the panels' decoder
// (panel.c), as SET-UP's do. Everything is drawn into the program's
// screen; over a running guest the menu and the panels cover rows, which
// the program is told about (cover, uncover), so it can keep them (a
// stash) or show them as text rows over its picture.
//
// Around a machine with disks (shell_machine_t, bd c0e.10.2) the SD card is
// the shell's (diskcard.h): mounted, and the drives with it, for the start
// screen and again before the guest starts, then kept mounted, and only
// written back and let go before an update is installed or the board restarts. The menu then also has D
// the disks (the mount panel, drivepanel.c; not for a machine without
// drives), W a reset and C a cold boot. The boards cannot notice another
// card by themselves: C in the mount panel looks at it again, and without
// drives the ROM panel and the update do when they are opened.
// When a disk was changed that the machine cannot have changed under it (a
// fixed drive's, drives.h), closing the menu resets it.
//
// A machine whose ROMs the user has to supply (romslots.h, bd c0e.10.3,
// c0e.10.6) starts only once the files of those it needs are on the card, in
// the drives' directory. Until then a screen says what is missing; C or Return there looks at the card again, M picks ROM files
// (rompanel.h), U is the update and R the restart. M is in the menu too:
// other ROMs are loaded, and the machine booted cold, when it closes. ROMs
// once loaded stay otherwise: a card changed later needs none.
//
// A program may have panels of its own in the menu (shell_panel_t), such as
// the TRS-80's serial port and WiFi modem, and a page of its own (shell_page_t), such as
// the TRS-80's keyboard: it covers the rows above the status line and has
// every key event as it comes, Esc too, until F12 or Pause goes back to the
// menu. The guest stands still meanwhile, as under the menu.
//
// A program with a set-up frame (bios.h, bd o62.1; shell_config_t's bios) has
// that instead of the menu: the escape opens it over every row but the status
// line, the guest standing still, and it closes back to the guest; its Exit
// tab's restart is the shell's. The start screen stays as it is.
//
// Portable C, host-tested (test_shell): the board is a shell_platform_t,
// shell_board.h's on the boards. Core 0's, from the main loop; cold code
// (ld/).

#include <stdbool.h>
#include <stdint.h>

#include "bios.h"
#include "drivepanel.h"
#include "firmware_id.h"
#include "hwlist.h"
#include "keyroute.h"
#include "optionpanel.h"
#include "romslots.h"
#include "screen.h"

#define SHELL_START_MS 10000 // as the terminal's logo: monitors take seconds to show a new signal
#define SHELL_LOGO_MS 5000   // the logo's share of it, at most
#define SHELL_STATUS_ROW (SCREEN_ROWS - 1)
#define SHELL_START_HINT_ROW 2
#define SHELL_START_COUNT_ROW 6
#define SHELL_START_CRASH_ROW 7 // and the row below it
#define SHELL_START_HARDWARE_ROW 10 // what was found, to above the status line
#define SHELL_FW_TOP 8 // the firmware and disk panels' boxes, to above the status line
#define SHELL_MENU_TOP 8 // the menu's box
#define SHELL_MENU_ROWS 7
#define SHELL_MENU_MACHINE_ROWS 14 // at most, with a machine's entries and a page
#define SHELL_PANELS_MAX 2         // the program's own panels (shell_panel_t), a menu line each

// The board, as the shell sees it.
typedef struct {
	uint32_t (*now)(void); // a millisecond clock
	unsigned (*keyboards)(void);
	bool (*stick)(void); // a USB stick is mounted as volume 1
	const char *(*card_info)(void); // the card the last mount found, NULL: none
	const char *card_pins;          // said when there is none
	hwlist_fn hardware; // the board's rows on the start screen (NULL: none)
	void (*show)(screen_t *s); // show the screen now, during long work
	void (*busy)(void);        // called during long work (the hang check)
	void (*restart)(void);     // restart the board; does not return there
	// The firmware update, as fwpanel_platform_t's.
	const firmware_id_t *firmware;
	bool (*check)(const char *path, firmware_id_t *id, char *info, size_t n);
	bool (*stage)(const char *path, void (*progress)(void *ctx, uint32_t done, uint32_t total), void *ctx,
		char *info, size_t n);
	void (*commit)(void);
	// The hardware as the set-up frame's widgets see it (bios.h; its
	// firmware, update and show are the shell's). NULL: none of it.
	const bios_board_t *bios;
	// Erase every saved setting, for set-up's Clear all (bd o62.7.4); the
	// board restarts after it. NULL: only the restart.
	void (*clear_settings)(void);
} shell_platform_t;

// A guest that is a machine with disks. The program describes the drives
// (drives_init) before shell_init, and runs the machine only in passes
// where shell_poll returned SHELL_GUEST: it stands still under the menu.
typedef struct {
	// The mount panel: its titles and the built-in disks, if any. Where
	// card_problem, card and format are NULL they are the shell's.
	drivepanel_program_t disks;
	// Start the machine again: as its reset button does, and as from
	// power-on (NULL: no such entry). From shell_poll, the menu closed.
	void (*reset)(void);
	void (*cold_boot)(void);
	// Close what the machine has open on the card besides the drives:
	// before the card is let go (NULL: nothing).
	void (*closing)(void);
	// Its ROMs from the card (NULL: none): in their memory before guest_start,
	// and before the cold boot (reset without one) after others were picked.
	const romslots_config_t *roms;
	// For a machine whose own keyboard has no F11, F12 or Pause: while it
	// runs, F11 resets it and F12 or Pause opens the menu (and closes it), at
	// once, as in the terminal. The machine never sees them; the escape works
	// too.
	bool hot_keys;
} shell_machine_t;

// A program's page, from its menu (above). Each is called from shell_poll
// but key, which is called inside usbkbd_poll.
typedef struct {
	char letter;      // its key in the menu, lower case
	const char *line; // its menu line: " K  ..."
	void (*open)(void);
	void (*key)(const key_event_t *ev); // every one but F12's and Pause's downs
	// Each pass: draw rows 0 .. rows - 1 where they changed (all of them
	// after open).
	void (*draw)(screen_t *s, unsigned rows);
	void (*close)(void);
} shell_page_t;

// A panel of the program's own, from its menu (bd k3o.17; the TRS-80's
// serial port and WiFi modem were, until set-up's Line tab took them, bd
// o62.8.4): over the guest's rows, its box
// as tall as rows and ending above the status line. It decodes its own key
// bytes (panelrows.h); what it changes the program keeps in the settings that
// shell_config_t's changed and put_back are about, so that the menu's save
// and its question cover them.
typedef enum {
	SHELL_PANEL_NONE,
	SHELL_PANEL_REDRAW,
	SHELL_PANEL_CLOSE, // back to the menu
} shell_panel_action_t;

typedef struct {
	char letter;      // its key in the menu, lower case
	const char *line; // its menu line: " P  ..."
	unsigned rows;    // its box's, at most SHELL_STATUS_ROW
	void (*open)(void);
	// A key's byte, and the time going by (a lone ESC, its work). From
	// shell_poll, as all of these.
	shell_panel_action_t (*input)(uint8_t c, uint32_t now_ms);
	shell_panel_action_t (*tick)(uint32_t now_ms);
	void (*draw)(screen_t *s, unsigned top);
} shell_panel_t;

typedef struct {
	screen_t *screen;   // 80 columns at least
	const char *title;  // the start screen's first line, e.g. "keyview: USB key events on <board>"
	const char *menu_title; // its menu's box, e.g. "keyview menu"
	const char *menu_note;  // the menu's last line: about the guest
	const char *starts_now; // "Any other key starts keyview now."
	const char *countdown;  // with one %u, the seconds left: "keyview starts in %u s."
	const char *previous_crash; // system_start's: shown on the start screen, or NULL
	uint8_t box_bg;     // the boxes' frame (settings_colors' status_bg)
	uint8_t box_fg;     // text on it, in the set-up frame's bars (settings_colors' status_fg)
	// The guest's key events (inside usbkbd_poll).
	key_event_fn guest_key;
	void *guest_ctx;
	// The guest starts (the start screen is over, its rows cleared): draw
	// its screen. From shell_poll; a machine's card is mounted, if it can
	// be (diskcard_problem).
	void (*guest_start)(void);
	// The menu or the panel is about to cover rows top .. top + rows - 1
	// of the running guest's screen (again, with other rows, when the
	// panel opens from the menu); uncover: they are closed, their rows
	// cleared. NULL: nothing to do.
	void (*cover)(unsigned top, unsigned rows);
	void (*uncover)(void);
	const shell_machine_t *machine; // NULL: no disks, the card left alone
	// Its settings, V in the menu (none with n 0: then only its save, for
	// the panels' settings); NULL: none.
	const optionpanel_program_t *options;
	const shell_page_t *page; // its page in the menu; NULL: none
	// Its own panels, a menu line each, after the page's (n_panels at most
	// SHELL_PANELS_MAX). Settings they change besides options' values:
	// whether they differ from what is saved, and as saved again (an answer
	// No); options' save keeps them too. NULL: none.
	const shell_panel_t *const *panels;
	unsigned n_panels;
	bool (*changed)(void);
	void (*put_back)(void);
	// Its logo at the start (bd k3o.23; NULL: none), over every row above the
	// status line while the start screen is drawn under it, until
	// SHELL_LOGO_MS are over or a key: U is the update, as on that screen,
	// another key only takes the logo off. Shown from the first shell_poll
	// (the program's video has started); false: it cannot be (an output too
	// low for it), and the start screen shows at once. logo_end takes it off.
	bool (*logo)(void);
	void (*logo_end)(void);
	// Its set-up frame, opened by the escape in place of the menu (NULL:
	// the menu); with bios_in_menu, by the menu's B instead, the menu
	// staying for what the frame has not (the TRS-80's keyboard page, bd
	// o62.8).
	const bios_config_t *bios;
	bool bios_in_menu;
	// The frame closed, saved or not (its values as they are now in use):
	// what the program takes from them only then, such as its serial line
	// (NULL: nothing). Before the guest starts or goes on.
	void (*bios_closed)(void);
	// No settings were saved (the store held no record: system_start_t's
	// bios_saved false; a new board, or Clear all): the frame opens before
	// the guest starts, saying so, and the guest starts when it closes (bd
	// o62.7.4). Again at each start, until it saves.
	bool bios_unsaved;
} shell_config_t;

typedef enum {
	SHELL_START,  // the start screen: U or the countdown
	SHELL_ROMS,   // a ROM is missing: the machine does not run
	SHELL_ROM_PANEL, // picking ROMs, from there or from the menu
	SHELL_UPDATE, // the firmware panel
	SHELL_MENU,   // the menu over the guest
	SHELL_DISKS,  // the mount panel, from the menu
	SHELL_OPTIONS, // the program's settings, likewise
	SHELL_PAGE,    // the program's page, likewise
	SHELL_GUEST,  // the guest has the keys
	SHELL_PANEL,  // one of the program's panels, from the menu
	SHELL_BIOS,   // the set-up frame over the guest
} shell_mode_t;

// Set up the key routes (the shell's side first) and show the start
// screen. Both must stay. Before usbkbd_init(shell_usb_key, NULL).
void shell_init(const shell_config_t *config, const shell_platform_t *platform);

// usbkbd.h's key handler for usbkbd_init: every event through the route.
void shell_usb_key(void *ctx, const key_event_t *ev);

// Each main-loop pass: the escape's hold, the menu side's keys and the
// start screen, menu and panels; a machine's written data flushed to the
// card (drives_poll). Returns what has the keys now.
shell_mode_t shell_poll(void);

#endif
