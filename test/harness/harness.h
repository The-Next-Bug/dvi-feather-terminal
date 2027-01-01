#ifndef HARNESS_H
#define HARNESS_H

// Runs a machine in the platform's shell on the host (bd c0e.10.4), as a
// board's main.c does: the start screen, set-up, the card
// and a USB stick as RAM volumes, scripted keys, the picture the DVI output
// would show (picture.h), and the sound the DAC would get (mixer.h). A script says what happens; the clock is
// simulated and moves only with it, so a script does the same every time.
//
// A script is lines of words; "..." is one word, # starts a comment:
//
//   machine NAME           which one: the first line ("terminal": the
//                          terminal itself, with a made-up host)
//   mode WxH               the video mode (1024x600 if not given)
//   board NAME             what set-up's widgets find fitted (host, sock:
//                          no RTC chip and no DAC, frankless, adalogger: no
//                          DAC, no RTS/CTS); before the machine is on
//   card [FILE...]         an SD card with FILEs in the machine's directory
//   nocard                 no SD card, as at first
//   disk DRIVE NAME [FORMAT]  the disk NAME.<ext> on the card in DRIVE; with
//                          FORMAT, its short name, a new one; blank: a hard
//                          disk as FreHD's programs make them
//   stick [FILE...]        plug in a USB stick with FILEs
//   unplug                 pull it out
//   key CHORD [N]          press and let go a key, N times: a, return, f1,
//                          ctrl+alt+del, shift+1
//   hold CHORD MS          the same, held for MS
//   type "text"            the keys for text (a US keyboard)
//   send "text"            the terminal's host, or the other end of the
//                          TRS-80's RS-232 port, sends text; in it \e is
//                          Escape, and \r, \n, \a and \\ as in C
//   run MS                 let MS pass
//   wait "text" MS         ... until text shows, MS at most
//   expect "text"          text shows, or the script fails
//   absent "text"          it does not
//   lit "A" MS             goes on until A is lit on the status line (a drive)
//   dark "A" MS            until it is not
//   shot NAME              write the picture to NAME.ppm
//   cellshot NAME          the same, the screen's rows drawn as cells (a
//                          guest program's renderer, video_cells.c)
//   printed "text"         the TRS-80's printer got this, as send has it, since
//                          the last printed, and nothing else
//   sent "text"            the same for what its RS-232 port sent
//   text                   print the screen as text
//   tone HZ MS             let time pass until a tone of HZ sounds, MS at most
//   silence MS             let MS pass, in which nothing may sound
//   record [NAME]          the sound from now on to NAME.wav, until the next
//                          record or the script's end
//
// FILE is a file's name in the directory for files, or FILE=PATH to have it
// under another name (directories in PATH are made). The machine is switched
// on by the first command that needs it; mode, and disk, only before. A
// card can be put in later while none is mounted.
//
// "Shows" is the text in the screen's rows that are shown, and all of the
// machine's own, also under set-up. A tone "sounds" when it makes up most
// of 48 ms: what a key does is heard about 25 ms later, as on a board.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "bios.h"
#include "drives.h"
#include "hidkeys.h"
#include "mixer.h"
#include "picture.h"
#include "settings_store.h"
#include "shell.h"
#include "speaker.h"
#include "video.h"

// A program without the shell, whose screen is all text: the terminal.
typedef struct {
	// Start it, again after harness_restart. new_board: nothing is saved.
	void (*power_on)(screen_t *screen, mixer_t *mix, bool new_board);
	void (*pass)(void); // of its main loop
	key_event_fn key;
	void (*host)(const uint8_t *data, size_t len); // its host sends this
	void (*look)(picture_t *picture); // set how its screen is shown: hue, mono
} harness_program_t;

// A machine, as its program on a board has it.
typedef struct {
	const char *name; // "demobox"
	const harness_program_t *program; // NULL: a machine in the shell. Else only files counts below
	const shell_machine_t *machine;
	const drives_config_t *disks;
	const char *files; // where its FILEs are, unless harness_run is told
	// Once its ROMs are loaded: switch it on, clock_us the platform's clock.
	void (*start)(uint64_t (*clock_us)(void));
	const shell_page_t *page; // its page over set-up (NULL: none)
	// Returns whether its set-up's settings were saved (true without a
	// set-up): false opens set-up before the guest starts (shell.h's
	// bios_unsaved).
	bool (*power_on)(bool new_board);
	void (*clear_settings)(void); // erase what it saved (NULL: nothing)
	// Its picture for an output of w x h pixels, bottom lines left free for
	// the status line; after start.
	void (*video)(video_guest_t *guest, unsigned w, unsigned h, unsigned bottom);
	// Whether there is a status line in an output of h lines, its rows row_h
	// high; NULL: always. Without one it shows only with set-up.
	bool (*status)(unsigned h, unsigned row_h);
	// Run what is due, for max_us at most.
	void (*run)(uint32_t max_us);
	void (*host)(const uint8_t *data, size_t len); // its serial line gets this; NULL: it has none
	key_event_fn key;
	// Its screen as text, for expect; NULL if it has none.
	char (*character)(unsigned col, unsigned row);
	unsigned cols, rows;
	speaker_t *(*speaker)(void); // its speaker, after start; NULL if it has none
	// A program whose guest is text in the screen's rows (keyview): no
	// picture (video NULL), every row the screen's; uncover: set-up closed,
	// its rows cleared (NULL: nothing to draw again).
	bool text;
	void (*uncover)(void);
	const bios_config_t *bios; // its set-up (shell_config_t's)
	void (*bios_closed)(void); // the frame closed (shell_config_t's)
	// The set-up frame's board changed the display (colors, status line):
	// the machine's picture made again (NULL: nothing to do).
	void (*bios_changed)(void);
	const keyroute_escape_t *escape; // shell_config_t's
} harness_machine_t;

// Have the output in this mode, a machine's picture taken off.
void harness_mode(unsigned w, unsigned h);

// The settings store's two slots, in RAM, every machine's (as on a board):
// kept across a restart; a new board erases them, as does Clear all.
extern const settings_slots_t harness_store_slots;
void harness_store_clear(void); // erased, as on a new board

// The terminal's frame changed a platform value (terminal.c): its settings
// follow, as bios_board.c makes them on a board.
void terminal_bios_changed(void);

// The same as a Display setting (SETTINGS_DISPLAY_*), and the one it is in.
void harness_set_display(uint8_t display);
uint8_t harness_display(void);

// The screen the shell draws in (a text machine's too).
screen_t *harness_screen(void);

// For a program: a millisecond clock, whether a card and a stick are in, and
// its restart, once its pass is over.
uint32_t harness_ms(void);

// The simulated board's clock for a machine, once the script set it (set-up's
// Clock tab): until then false, as a board without one.
bool harness_clock(uint32_t *secs);
bool harness_card_in(void);
bool harness_stick_in(void);
bool harness_hardware(unsigned i, char name[HWLIST_NAME_MAX + 1], char text[HWLIST_TEXT_MAX]); // hwlist_fn
void harness_restart(void);
// The machine's printer gets a byte (the script's printed).
void harness_printer(uint8_t c);
// Its serial line sends one (the script's sent).
void harness_sent(uint8_t c);
// The board set-up's widgets have (bios_board_t): a program applies what it
// read at its start through it.
const bios_board_t *harness_bios_board(void);

extern const harness_program_t terminal_program; // terminal.c

// The machines there are (machines.c), ended by NULL.
extern const harness_machine_t *const harness_machines[];

typedef struct {
	const char *name;  // the script's, for messages
	const char *files; // the directory for FILEs; NULL: the machine's
	const char *out;   // the directory for pictures and sound
	FILE *print;       // for text; NULL: not printed
} harness_options_t;

// Run script from power-on. False if something in it failed; the rest is not
// run then, and harness_error says what and in which line.
bool harness_run(const char *script, const harness_options_t *options);
const char *harness_error(void);

// The screen as text, as it was when the script ended.
void harness_print(FILE *f);

#endif
