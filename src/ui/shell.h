#ifndef SHELL_H
#define SHELL_H

// The platform's shell around a guest program (bd c0e.3.4): what keyview
// and gfxtest share, for any program whose guest (an event list, test
// pages, an emulated machine) has the keyboard most of the time.
//   - At start, the program's logo if it has one (logo), for the first
//     SHELL_LOGO_MS, then a screen for the rest of SHELL_START_MS, the boot
//     window: B, under the logo too, or there opens the program's set-up
//     (bios.h, bd o62.1), whatever is missing: no card, no ROM, nothing
//     saved. Its Exit tab installs FIRMWARE.UF2 from the SD card or a USB
//     stick, the way back to the terminal without a PC, and the only place
//     that does (bd o62.12.6); closed, the guest starts. Any
//     other key, or the time running out, starts the
//     guest. Under that the hardware found, with a machine's card and
//     drives. The status line counts keyboards and says whether a stick is
//     mounted, under such a set-up too; a crash report the last run ended
//     with is shown.
//   - While the guest runs, its escape (Ctrl+Alt+Del held for 2 s,
//     KEYROUTE_ESCAPE_DEFAULT, or the program's own) opens set-up
//     over every row but the status line, the guest standing still;
//     closed, it goes back to the guest. Its Exit tab's restart is the
//     shell's.
// The keys go to the guest or to the shell (keyroute.c): the shell's
// through the VT100 encoder (vtkeys.c, ANSI) and bios-ui's decoder
// (bios_keys.h). Everything is drawn into the program's
// screen; over a running guest set-up covers rows, which
// the program is told about (cover, uncover), so it can keep them (a
// stash). A guest's picture is taken off the screen then, and made again
// after it, for the output as it is by then (picture): set-up may have
// changed the video mode, or whether there is a status line (bd wxr).
//
// Around a machine with disks (shell_machine_t, bd c0e.10.2) the SD card is
// the shell's (diskcard.h): mounted, and the drives with it, for the start
// screen and again before the guest starts, then kept mounted, and only
// written back and let go before an update is installed or the board
// restarts. Its drives, disks and ROMs are set-up's Storage tab's
// (w_storage.h: bios_storage_widget in the program's set-up, given the
// machine's disks here). The boards
// cannot notice another card by themselves: the Storage tab's "Look at the
// card again" does, and the update where there are no drives or before the start.
//
// A machine whose ROMs the user has to supply (romslots.h, bd c0e.10.3,
// c0e.10.6) starts only once the files of those it needs are on the card, in
// the drives' directory. Until then a screen says what is missing; C or
// Return there looks at the card again, B opens set-up (its Storage tab picks
// and copies ROMs, its Exit tab has the update) and R is the restart. ROMs once loaded stay
// otherwise: a card changed later needs none.
//
// A program may have a page of its own (shell_page_t), such as the TRS-80's
// keyboard, which one of its set-up's widgets asks for (bios_page): it covers
// the rows above the status line and has every key event as it comes, Esc
// too, until F12 or Pause goes back to set-up, which is as it was, its tab
// and what was edited. The guest stands still meanwhile, as under set-up.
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
#include "romslots.h"
#include "screen.h"

#define SHELL_START_MS 10000 // as the terminal's logo: monitors take seconds to show a new signal
#define SHELL_LOGO_MS 5000   // the logo's share of it, at most
#define SHELL_STATUS_ROW (SCREEN_ROWS - 1)
#define SHELL_START_HINT_ROW 2
#define SHELL_START_COUNT_ROW 6
#define SHELL_START_CRASH_ROW 7 // and the row below it
#define SHELL_START_HARDWARE_ROW 10 // what was found, to above the status line

// The board, as the shell sees it.
typedef struct {
	uint32_t (*now)(void); // a millisecond clock
	unsigned (*keyboards)(void);
	bool (*stick)(void); // a USB stick is mounted as volume 1
	const char *(*card_info)(void); // the card the last mount found, NULL: none
	const char *card_pins;          // said when there is none
	hwlist_fn hardware; // the board's rows on the start screen (NULL: none)
	void (*show)(screen_t *s); // show the screen now, during long work
	void (*output)(unsigned *w, unsigned *h); // the output's size in the mode in use
	void (*picture_off)(void); // no guest's picture: every row is the screen's
	void (*busy)(void);        // called during long work: the hang check, the keyboards (usbkbd_poll)
	// Not idle: called by each shell_poll that leaves the keys with the shell,
	// so the screen does not blank under set-up or its update (NULL: nothing).
	void (*keep_lit)(void);
	void (*restart)(void);     // restart the board; does not return there
	// Set-up's firmware update, as fwflow_platform_t's.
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
// where shell_poll returned SHELL_GUEST: it stands still under set-up.
typedef struct {
	// Set-up's Storage tab's (bios_storage_init): the built-in disks, if any.
	// Where card_problem, card, format and look_again are NULL they are the
	// shell's.
	drivepanel_program_t disks;
	// Start the machine again: as its reset button does, and as from
	// power-on (NULL: reset). From shell_poll, set-up closed.
	void (*reset)(void);
	void (*cold_boot)(void);
	// Close what the machine has open on the card besides the drives:
	// before the card is let go (NULL: nothing).
	void (*closing)(void);
	// Its ROMs from the card (NULL: none): in their memory before guest_start,
	// and before the cold boot (reset without one) after others were picked.
	const romslots_config_t *roms;
	// For a machine whose own keyboard has no F11, F12 or Pause: while it
	// runs, F11 resets it and F12 or Pause opens set-up (and is its Esc),
	// at once, as in the terminal. The machine never sees them; the escape
	// works too.
	bool hot_keys;
} shell_machine_t;

// A program's page, over its set-up (above), only once the guest has started.
// Each is called from shell_poll but key, which is called inside usbkbd_poll.
typedef struct {
	void (*open)(void);
	void (*key)(const key_event_t *ev); // every one but F12's and Pause's downs
	// Each pass: draw rows 0 .. rows - 1 where they changed (all of them
	// after open).
	void (*draw)(screen_t *s, unsigned rows);
	void (*close)(void);
} shell_page_t;

typedef struct {
	screen_t *screen;   // 80 columns at least
	const char *title;  // the start screen's first line, e.g. "keyview: USB key events on <board>"
	const char *starts_now; // "Any other key starts keyview now."
	const char *countdown;  // with one %u, the seconds left: "keyview starts in %u s."
	const char *previous_crash; // system_start's: shown on the start screen, or NULL
	uint8_t box_bg;     // the boxes' frame (settings_colors' status_bg)
	uint8_t box_fg;     // text on it, in the set-up frame's bars (settings_colors' status_fg)
	// The guest's key events (inside usbkbd_poll).
	key_event_fn guest_key;
	void *guest_ctx;
	const keyroute_escape_t *escape; // what opens set-up while it runs; NULL: KEYROUTE_ESCAPE_DEFAULT
	// The guest starts (the start screen is over, its rows cleared): draw
	// its screen. From shell_poll; a machine's card is mounted, if it can
	// be (diskcard_problem).
	void (*guest_start)(void);
	// Make the guest's picture for an output of w x h and show it, with the
	// text rows over it (video_set_guest, video_set_text_rows). None is shown
	// when it is called: after guest_start, and after each uncover. NULL: the
	// guest is text in the screen's rows. So a program need not look at the
	// video mode, unless it changes the mode itself.
	void (*picture)(unsigned w, unsigned h);
	// Set-up, or the ROMs' screen, is about to cover rows top .. top + rows -
	// 1 of the running guest's screen, its picture off already; uncover: it
	// is closed, its rows cleared. Once each, whatever was opened from
	// there. NULL: nothing to do.
	void (*cover)(unsigned top, unsigned rows);
	void (*uncover)(void);
	const shell_machine_t *machine; // NULL: no disks, the card left alone
	const shell_page_t *page; // what its set-up's bios_page shows; NULL: none
	// Its logo at the start (bd k3o.23; NULL: none), over every row above the
	// status line while the start screen is drawn under it, until
	// SHELL_LOGO_MS are over or a key: B is set-up, as on that screen,
	// another key only takes the logo off. Shown from the first shell_poll
	// (the program's video has started); false: it cannot be (an output too
	// low for it), and the start screen shows at once. logo_end takes it off.
	bool (*logo)(void);
	void (*logo_end)(void);
	const bios_config_t *bios; // its set-up, which every program has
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
	SHELL_START,  // the start screen: B or the countdown
	SHELL_ROMS,   // a ROM is missing: the machine does not run
	SHELL_PAGE,   // the program's page, over set-up
	SHELL_GUEST,  // the guest has the keys
	SHELL_BIOS,   // the set-up frame, over the guest or before it starts
} shell_mode_t;

// Set up the key routes (the shell's side first) and show the start
// screen. Both must stay. Before usbkbd_init(shell_usb_key, NULL).
void shell_init(const shell_config_t *config, const shell_platform_t *platform);

// usbkbd.h's key handler for usbkbd_init: every event through the route.
void shell_usb_key(void *ctx, const key_event_t *ev);

// Each main-loop pass: the escape's hold, the shell side's keys and the
// start screen and set-up; a machine's written data flushed to the
// card (drives_poll). Returns what has the keys now.
shell_mode_t shell_poll(void);

#endif
