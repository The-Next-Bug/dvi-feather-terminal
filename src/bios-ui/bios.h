#ifndef BIOS_H
#define BIOS_H

// bios-ui's frame (bd o62.1; docs/ideas/bios-setup.md sections 3 and 4): the
// one set-up screen of every firmware on the platform, as a PC BIOS has it
// (AMI, Phoenix). Portable C, host-tested (test_bios); cold code in the
// firmware.
//
//   row 0       the title bar
//   row 1       the tabs: Main, Display, Clock & Sound, Line, Storage,
//               Machine, Diagnostics, Exit; a tab with nothing on it is
//               not shown
//   rows 2-22   a box: the pane (the rows of the tab, or of a sub-pane) on
//               the left, the help for the selected row and the keys on
//               the right
//   row 23      the message line: what a key did, a question, or that
//               there are changes
//   row 24      the status line, left to the program
//
// What is on a tab are widgets (bios_widget_t): a pane of rows each, for one
// piece of hardware or one function. The platform's are in
// bios_widgets.h; a firmware lists the ones it takes, and its own, in its
// bios_config_t. A widget's rows (bios_field_t) say where their values are
// in the widget's working struct: set-up edits those structs, the values in
// use (rows marked BIOS_LIVE are shown at once through the widget's apply),
// and keeps a copy of each as it was when set-up opened, to tell what changed
// and to put it back.
//
// The keys (bios_keys.h decodes them; the shell's key encoder sends Shift+Tab
// as ESC [ Z):
//   Tab, Shift+Tab   the next or previous tab, round
//   Up, Down         the row, round, past those that cannot be changed
//   Left, Right, Space  the row's choice (a list row's: the widget's step)
//   printable keys, Backspace  a text or address row's text
//   Return           an action, or a sub-pane opened
//   Esc              back one level; on a tab, leave (asking first, if
//                    something changed)
//   F9               every widget's defaults (not saved until F10)
//   F10              save and leave
// The Exit tab is the frame's own: save and leave, leave without saving,
// the defaults, a restart, and Clear all saved settings where the firmware
// has it (asked twice).
//
// Saving calls the firmware's save, which keeps the working structs where
// they last (flash). A row that restarts the board (BIOS_RESTARTS) says so,
// and after a save with such a change the frame asks its driver for the
// restart. The frame draws itself into the screen it was given; the driver
// (the shell, SET-UP) feeds it the key bytes and the time, from the main
// loop, and does what the events it returns say.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "bios_keys.h"
#include "firmware_id.h"
#include "fwflow.h"
#include "screen.h"

// A field's offset: member m of the working struct type.
#define BIOS_AT(type, m) ((uint16_t)offsetof(type, m))

// The tabs, in the order they are shown.
typedef enum {
	BIOS_TAB_MAIN,
	BIOS_TAB_DISPLAY,
	BIOS_TAB_CLOCK, // Clock & Sound
	BIOS_TAB_LINE,
	BIOS_TAB_STORAGE,
	BIOS_TAB_MACHINE,
	BIOS_TAB_DIAG,
	BIOS_TAB_EXIT, // the frame's own
	BIOS_TABS,
} bios_tab_t;

// The frame's rows (above).
#define BIOS_TITLE_ROW 0
#define BIOS_TABS_ROW 1
#define BIOS_BOX_TOP 2
#define BIOS_PANE_TOP (BIOS_BOX_TOP + 1)
#define BIOS_PANE_ROWS 19
#define BIOS_BOX_BOTTOM (BIOS_PANE_TOP + BIOS_PANE_ROWS)
#define BIOS_MESSAGE_ROW (BIOS_BOX_BOTTOM + 1)
#define BIOS_ROWS (BIOS_MESSAGE_ROW + 1) // covered: all but the status line
// The help column's width, the box's lines not counted, at 80 columns.
#define BIOS_HELP_WIDTH 24
// A row's name takes this many columns, its value comes after.
#define BIOS_NAME_WIDTH 24
#define BIOS_TEXT_MAX 63 // the longest text row

// A row's choices: the values stored, each with its label.
#define BIOS_CHOICES_MAX 16
typedef struct {
	uint8_t n;
	uint8_t values[BIOS_CHOICES_MAX];
	const char *labels[BIOS_CHOICES_MAX];
} bios_choice_t;

typedef enum {
	BIOS_FIELD_CHOICE,  // a byte, one of choice's values
	BIOS_FIELD_TEXT,    // char[max + 1]: printable ASCII, NUL-padded
	BIOS_FIELD_SECRET,  // the same, shown as stars
	BIOS_FIELD_ADDRESS, // uint8_t[4]: an IPv4 address, typed as a.b.c.d
	BIOS_FIELD_ACTION,  // Return: the widget's action(id)
	BIOS_FIELD_PANE,    // Return: pane, a sub-pane over the same struct
	BIOS_FIELD_INFO,    // read only: the widget's info(id); too long beside its name, under it, wrapped
	// A choice among the widget's own (the images on the card, a slot's ROM
	// files), not stored: shown as its info(id), Left, Right and Space are its
	// step, Return its action(id).
	BIOS_FIELD_LIST,
} bios_field_kind_t;

#define BIOS_RESTARTS 0x01 // takes effect only after a restart: a save with it changed restarts the board
#define BIOS_LIVE 0x02     // shown at once: the widget's apply after each change
#define BIOS_SPACES 0x04   // a text that takes spaces
#define BIOS_WIDE 0x08     // an info row without its name: its text across the pane, wrapped
#define BIOS_ENTER 0x10    // a choice, text or secret row whose Return is the widget's action(id) (the display mode's try)
#define BIOS_SHOWS 0x20    // an action row with a value: the widget's info(id) (the clock's Date and Time)
// A row kept in the machine's section (bios_config_t.machine) under the key
// the config's line gives (bios_line_uses_t.key), not its own key and
// section: the Line widget's Use, whose list and key are each machine's
// (bd o62.3.4). Without them it is not stored.
#define BIOS_MACHINE 0x40

typedef struct bios_pane bios_pane_t;

// One row of a pane.
typedef struct {
	bios_field_kind_t kind;
	const char *name;
	const char *help;  // the help column's text while it is selected (NULL: none)
	uint16_t offset;   // where its value is in the widget's working struct: BIOS_AT
	uint8_t max;       // a text's longest (at most BIOS_TEXT_MAX)
	uint8_t flags;     // BIOS_RESTARTS, BIOS_LIVE, BIOS_SPACES
	uint8_t id;        // an action's or an info row's number, for the widget
	uint16_t key;      // the settings store's key for it (bd o62.7); 0: not stored
	uint16_t section;  // the store's section it is kept in, when not its widget's (0: the widget's)
	const bios_choice_t *choice;
	const bios_pane_t *pane;
} bios_field_t;

struct bios_pane {
	const char *title;
	const bios_field_t *fields;
	uint8_t n;
};

typedef struct bios bios_t;
typedef struct bios_widget bios_widget_t;
typedef struct bios_line_uses bios_line_uses_t; // the Line widget's (bios_widgets.h)

// A widget: a pane of rows on a tab, over a working struct. All but title,
// tab and pane may be NULL or 0 where they do not apply.
struct bios_widget {
	const char *title;
	bios_tab_t tab;
	bios_pane_t pane;
	uint16_t section; // the settings store's section of its work (machine_tag.h; bd o62.7), 0: none
	void *work;      // the values, in use
	void *opened;    // as big: the values when set-up opened (the frame's)
	uint16_t size;   // of each
	bool (*present)(const bios_t *b); // the hardware is there (NULL: always)
	void (*defaults)(void *work);
	// Why a row cannot be changed as things are (NULL: it can), and the
	// value in use then, in in_use (left empty: the stored value).
	const char *(*fixed)(const bios_t *b, const bios_widget_t *w, const bios_field_t *f, char *in_use, size_t n);
	bool (*shown)(const bios_t *b, const bios_widget_t *w, const bios_field_t *f); // NULL: always
	void (*apply)(bios_t *b, const bios_widget_t *w); // the work in use, for BIOS_LIVE rows
	void (*action)(bios_t *b, const bios_widget_t *w, uint8_t id);
	void (*info)(const bios_t *b, const bios_widget_t *w, uint8_t id, char *text, size_t n);
	// What it keeps besides work (the card's files, the clock's time):
	// changed since set-up opened, and put back (leaving without saving).
	bool (*changed)(const bios_t *b, const bios_widget_t *w);
	void (*put_back)(bios_t *b, const bios_widget_t *w);
	// One of its sub-panes opened (open) or left: by Esc, another tab, or
	// set-up closing.
	void (*pane_open)(bios_t *b, const bios_widget_t *w, const bios_pane_t *pane, bool open);
	// Slow work (the card, flash), from the main loop through bios_poll;
	// true: it did some, and the frame is drawn again.
	bool (*poll)(bios_t *b, const bios_widget_t *w);
	// Set-up opened: work is what is in use now.
	void (*open)(bios_t *b, const bios_widget_t *w);
	// A remark after a choice, list or text row's value, the row still
	// changed as any (NULL or returning NULL: none): "Return tries it".
	const char *(*note)(const bios_t *b, const bios_widget_t *w, const bios_field_t *f);
	// Whether a choice row offers value (NULL: all its choices): Left,
	// Right and Space pass over the others.
	bool (*offered)(const bios_t *b, const bios_widget_t *w, const bios_field_t *f, uint8_t value);
	// Before a save: false refuses it, nothing saved; the widget's bios_message says why.
	bool (*before_save)(bios_t *b, const bios_widget_t *w);
	// While it holds the frame (bios_hold): every key (key, with its byte c
	// for BIOS_KEY_BYTE) and the time (key BIOS_KEY_NONE); true: draw
	// again. draw_held draws over the frame meanwhile (bios_selected_row:
	// where the row it is about is).
	bool (*held)(bios_t *b, const bios_widget_t *w, bios_key_t key, uint8_t c, uint32_t now_ms);
	void (*draw_held)(const bios_t *b, const bios_widget_t *w);
	// A BIOS_FIELD_LIST row's next (step 1) or previous (-1) choice.
	void (*step)(bios_t *b, const bios_widget_t *w, const bios_field_t *f, int step);
	// A row's name as things are (a drive's label), into text; NULL or left
	// empty: its name.
	void (*label)(const bios_t *b, const bios_widget_t *w, const bios_field_t *f, char *text, size_t n);
};

// The hardware list's row texts, as hwlist.h's (HWLIST_NAME_MAX,
// HWLIST_TEXT_MAX).
#define BIOS_HW_NAME_MAX 18
#define BIOS_HW_TEXT_MAX 128

// The managed WiFi modem's network, as the Line widget's Network sub-pane has
// it (edited, saved or not), for the board's modem hooks.
typedef struct {
	const char *ssid;     // "": the module keeps its own
	const char *password;
	bool fixed;           // a static address: address[]
	const uint8_t (*address)[4]; // the IP address, subnet mask, gateway, DNS server (SETTINGS_ADDR_*)
} bios_network_t;

// The managed WiFi modem as the board sees it now (its strings the board's,
// until the next call; NULL or "": not known).
typedef struct {
	bool started;        // the firmware started it (it does, from the board's start, in the modem's mode)
	bool busy;           // its start-up, a join or a firmware write has the line: other work waits
	const char *state;   // its step: "ready", "joining the network", ...
	bool joined;         // on a network: ssid, ip
	const char *ssid;
	const char *ip;
	bool fixed;          // a static address
	const char *version; // Zimodem's
	const char *module;  // what is fitted: "ESP32-C3 (xhc3f)"
	const char *problem; // its start-up's last problem
	const char *message; // how the last work went, as it goes ("Updated: Zimodem 4.0.3")
	uint32_t done, total; // writing its firmware: bytes; total 0 when not
} bios_modem_t;

// The board, as the platform's widgets see it (bd o62.2: each widget adds
// what it needs). Filled in by the driver (the shell); the RP2350's
// hardware behind it is bd o62.9, the harness fakes it.
typedef struct {
	const firmware_id_t *firmware; // the one running (NULL: not known)
	// The firmware update (w_firmware.c), NULL: none. Its show is the
	// widget's own.
	const fwpanel_platform_t *update;
	// Put the screen on the display now, during long work in a poll (NULL:
	// the main loop does).
	void (*show)(void);
	// The Display widget's (w_display.c), each NULL where the board does
	// not do it (the value is then only kept). SETTINGS_DISPLAY_* modes.
	void (*colors)(uint8_t colors, uint8_t palette); // the palette shown now
	void (*video_mode)(uint8_t display);              // the video mode now: retunes the output
	uint8_t (*video_mode_in_use)(void);               // what the output shows (NULL: the setting)
	void (*status_line)(uint8_t line); // settings_t's status_line: 1 shown, 0 hidden, SETTINGS_STATUS_DEBUG*
	void (*blank_after)(uint8_t minutes); // 0: never
	// The Clock widget's (w_clock.c). time NULL: the board keeps no time,
	// and the widget is left out.
	uint32_t (*time)(void);          // now: datetime.h's seconds
	void (*set_time)(uint32_t secs); // at once, the chip too (NULL: it cannot be set)
	const char *(*clock_chip)(void); // the chip keeping the time ("DS3231"); NULL or returning NULL: none
	void (*clock_format)(uint8_t clock, uint8_t seconds, uint8_t date); // the status line's clock now
	// The Sound widget's (w_sound.c). dac NULL or false: the board has no
	// DAC (nothing sounds), and the widget is left out.
	bool (*dac)(void);
	void (*levels)(uint8_t bell, uint8_t chip, uint8_t stereo, bool fitted); // in use now
	void (*bell)(void);  // ring the bell at its level
	void (*chime)(void); // a few notes on the sound chip at its level and stereo
	// Whether the status line can show the debug line SETTINGS_STATUS_DEBUG*
	// (NULL: none): the Display widget's Status line offers those it can.
	bool (*status_debug)(uint8_t debug);
	// The Diagnostics widget's (w_diag.c).
	void (*usb_log)(bool on);            // the USB host's log to the card from now (its writes the board's)
	// The Hardware widget's (w_hardware.c): row i of the hardware found, as
	// hwlist.h's hwlist_fn has it (an empty name: nothing in this one;
	// false: no more); NULL: none, and the widget is left out.
	bool (*hardware)(unsigned i, char name[BIOS_HW_NAME_MAX + 1], char text[BIOS_HW_TEXT_MAX]);
	unsigned (*keyboards)(void); // USB keyboards (NULL: not known)
	bool (*stick)(void);         // a USB stick mounted
	// The Line widget's (w_line.c), each NULL where the board has none.
	bool (*managed_modem)(void); // the WiFi modem the firmware starts and flashes (WIFI_MODEM boards)
	bool (*rtscts)(void);        // the serial port's CTS and RTS pins
	// The printer's last job, as a line ("2 KB, printed") into text; NULL or
	// returning false: none yet, and its row is left out.
	bool (*print_job)(char *text, size_t n);
	// The managed modem's (the Network sub-pane, bd o62.3.2), where
	// managed_modem says the board has it; modem NULL: none of them. Each
	// returns NULL once its work is started (the state says how it goes), or
	// why it was not. The network given is the edited one, saved or not.
	void (*modem)(bios_modem_t *m);                          // its state now
	const char *(*modem_join)(const bios_network_t *n);      // join it
	const char *(*modem_reset)(const bios_network_t *n);     // reset the module, then set it up with n
	const char *(*modem_defaults)(const bios_network_t *n);  // its factory settings, then ours and n
	// Find ZIMODEM.ZMI (the card, then a stick) and check all of it: true, it
	// is for the module and what it is into text ("SD card: Zimodem 4.0.3
	// for xhc3f"); false, why not into text. Slow: from a poll.
	bool (*modem_update_check)(char *text, size_t n);
	const char *(*modem_update)(void); // write the file checked last into the module
	// Set-up left without saving: a module given another network than
	// saved joins saved again.
	void (*modem_put_back)(const bios_network_t *saved);
} bios_board_t;

// A firmware's set-up.
typedef struct {
	const char *title; // the title bar's: "keyview set-up"
	const bios_widget_t *const *widgets; // each on its tab, in the order listed there
	unsigned n;
	// Keep the working structs (flash). False: it failed, and set-up stays
	// open, saying so.
	bool (*save)(bios_t *b);
	const char *save_note; // the Exit tab's help on saving, or NULL
	bool clear_all; // the Exit tab offers Clear all saved settings (BIOS_EVENT_CLEAR_ALL: the driver erases, restarts)
	// The machine's tag (machine_tag.h): its section,
	// SETTINGS_SECTION_MACHINE(machine), is written even with nothing in it,
	// so the record says who wrote it (bios_store.h). 0: none.
	uint16_t machine;
	// The Display modes the machine cannot use (bit SETTINGS_DISPLAY_*): not
	// offered, and one set by another firmware says which it uses instead.
	uint32_t display_without;
	// The machine's uses of the serial line, for the Line widget (bd
	// o62.3.4); NULL: none, and it shows the line and the modem only.
	const bios_line_uses_t *line;
	// A dialog's (bios_dialog_open) line of keys under its rows; NULL: the
	// usual ones.
	const char *foot;
} bios_config_t;

// Where and how it draws, from its driver.
typedef struct {
	screen_t *screen;
	uint8_t fg, bg;         // the text
	uint8_t dim;            // a row that cannot be changed, the keys' names
	uint8_t bar_fg, bar_bg; // the title bar, the tab and the row selected: the status line's colors
	const bios_board_t *board;
} bios_host_t;

typedef enum {
	BIOS_EVENT_NONE,
	BIOS_EVENT_CLOSE,     // set-up is over: saved, or left without
	BIOS_EVENT_RESTART,   // restart the board (saved first, if asked to)
	BIOS_EVENT_CLEAR_ALL, // erase every saved setting, then restart
	BIOS_EVENT_RESET,     // set-up is over, and the machine resets (a fixed drive's disk changed)
	BIOS_EVENT_COLD_BOOT, // set-up is over, and the machine boots cold with its ROMs loaded again
	// A widget asked for the program's own page (bios_page): set-up stays
	// open as it is, and the driver shows the page over it, then bios_draw.
	BIOS_EVENT_PAGE,
} bios_event_t;

// What the machine needs once set-up closes (bios_after), whether saved or
// not: its close event is then BIOS_EVENT_RESET or _COLD_BOOT, the latter
// winning; a restart of the board covers both.
#define BIOS_AFTER_RESET 0x01
#define BIOS_AFTER_COLD_BOOT 0x02

// A view's line: a widget's title, a row, or a gap.
typedef struct {
	uint8_t kind;   // BIOS_LINE_*
	uint8_t widget; // in the config's list; n: the Exit tab's
	uint8_t field;  // in the pane
	uint8_t part;   // an info row's text wrapped: its line (0 the first; a named row's name, then the text's)
} bios_line_t;
#define BIOS_LINE_TITLE 0
#define BIOS_LINE_FIELD 1
#define BIOS_LINE_GAP 2
#define BIOS_LINES_MAX 48 // in one view
#define BIOS_DEPTH 4      // a tab and its sub-panes

typedef enum {
	BIOS_ASK_NONE,
	BIOS_ASK_SAVE,   // leaving with changes
	BIOS_ASK_CLEAR,  // Clear all, the first time
	BIOS_ASK_CLEAR2, // and the second
	BIOS_ASK_WIDGET, // a widget's question (bios_ask)
} bios_ask_t;

struct bios {
	const bios_config_t *config;
	bios_host_t host;
	uint8_t tab;
	uint8_t depth; // 0: the tab; more: sub-panes
	struct {
		uint8_t widget;           // a sub-pane's
		const bios_pane_t *pane;  // NULL: the tab
		uint8_t line, top;        // the selected line, the first shown
		uint8_t sel_widget;       // the selected line's row, found again when
		const bios_field_t *sel;  // rows come and go (NULL: none yet)
	} level[BIOS_DEPTH];
	const char *message; // until the next key
	bios_ask_t asking;
	const bios_widget_t *ask_widget; // BIOS_ASK_WIDGET: whose, its question and its action's id on Y
	const char *ask_text;
	uint8_t ask_id;
	const bios_field_t *help; // F1's box: this row's whole help, until a key
	bool editing; // an address row being typed
	char edit[16];
	const bios_widget_t *holder; // bios_hold's, or NULL
	uint8_t after; // BIOS_AFTER_*
	bool dialog;   // bios_dialog_open's: a box over the screen, not the frame
	bool closing;  // a dialog's bios_close: the key's event is BIOS_EVENT_CLOSE
	bool page;     // bios_page: the key's event is BIOS_EVENT_PAGE
	bios_keys_t keys;
};

// Open over the host's screen: the working structs as they are now are what
// set-up compares with. Draws it all.
void bios_open(bios_t *b, const bios_config_t *config, const bios_host_t *host);

// A dialog (bd o62.5.3): the rows of the config's widgets on the first one's
// tab in a box over what the screen shows (a terminal, say), drawn as F1's
// help box is and as high as its rows, centered on the rows above the status
// line, the config's title (or the first widget's) in its top line and its
// foot under the rows. The frame's keys for rows: Up, Down, Home, End, Left,
// Right, Space, text, Return (an action, or a choice or text row's
// BIOS_ENTER), F1. Nothing in it is ever saved: no Tab, F9, F10 or Exit tab,
// no question on leaving; Esc closes it (BIOS_EVENT_CLOSE) as it is, its
// widgets' working structs left as edited (each widget's open fills them
// anew; their opened copies are not used and may be NULL). A widget's action
// ends it with bios_close. The driver saves and puts back what is under it,
// and feeds it keys, the time and polls as the frame. The widgets' sections
// and keys mean nothing here: a dialog's config is never bound to the store.
void bios_dialog_open(bios_t *b, const bios_config_t *config, const bios_host_t *host);

// For a dialog's widget's action: the dialog closes after this key
// (BIOS_EVENT_CLOSE). Nothing in the frame.
void bios_close(bios_t *b);

// A key's byte, from the main loop.
bios_event_t bios_input(bios_t *b, uint8_t c, uint32_t now_ms);
// Call regularly: a lone ESC is the Escape key once its time is over.
bios_event_t bios_tick(bios_t *b, uint32_t now_ms);
// Call from the main loop: the widgets' slow work (their poll).
bios_event_t bios_poll(bios_t *b);
// The Escape key from elsewhere (a firmware's set-up key pressed again).
bios_event_t bios_escape(bios_t *b);

// Draw everything again (after something else was over it, or a widget's
// rows changed by themselves).
void bios_draw(bios_t *b);

// Whether something changed since it opened.
bool bios_changed(const bios_t *b);

// For a widget's action: a message until the next key, and the board.
void bios_message(bios_t *b, const char *text);

// What set-up says when a firmware opens it by itself on a board with
// nothing saved (the shell's bios_unsaved, the terminal's first start).
#define BIOS_UNSAVED_MESSAGE "No settings saved yet: set them up and save (F10)."
// For a widget's action: ask a question (Y / N) on the message line; Y is
// w's action(id), N or Esc nothing.
void bios_ask(bios_t *b, const bios_widget_t *w, const char *question, uint8_t id);
const bios_board_t *bios_board(const bios_t *b);
// For a widget: every key and the time are its held's (a question over the
// frame, as the display mode's), until it lets go.
void bios_hold(bios_t *b, const bios_widget_t *w);
void bios_release(bios_t *b);
// For a widget: what the machine needs when set-up closes (BIOS_AFTER_*),
// for what it wrote at once (the card's disks, the ROMs).
void bios_after(bios_t *b, uint8_t what);
// For a widget's action: after this key the driver shows the program's own
// page over set-up (BIOS_EVENT_PAGE; the shell's shell_page_t). Nothing is
// applied, saved or left by it.
void bios_page(bios_t *b);
// Select w's row f, where the view shows it (a row of its going away).
void bios_select(bios_t *b, const bios_widget_t *w, const bios_field_t *f);
// The columns a pane's row has (a BIOS_WIDE row's text at most).
unsigned bios_pane_width(const bios_t *b);
// The screen row of the selected row, and the column its value starts at.
unsigned bios_selected_row(const bios_t *b);
#define BIOS_VALUE_COL (3 + BIOS_NAME_WIDTH)
// The title bar's, tab's and selection's colors from now on (the Colors
// changed).
void bios_bar_colors(bios_t *b, uint8_t fg, uint8_t bg);
const bios_config_t *bios_config(const bios_t *b);

// The tab shown, and whether a tab has anything on it.
bios_tab_t bios_tab(const bios_t *b);
bool bios_tab_shown(const bios_t *b, bios_tab_t tab);
// The tabs' names, as on the tab bar.
const char *bios_tab_name(bios_tab_t tab);

// The value of a choice row in w's working struct, and its label.
uint8_t *bios_value(const bios_widget_t *w, const bios_field_t *f);
const char *bios_choice_label(const bios_choice_t *c, uint8_t value);

#endif
