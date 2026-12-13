#ifndef HARNESS_H
#define HARNESS_H

// Runs a machine in the platform's shell on the host (bd c0e.10.4), as a
// board's main.c does: the start screen, the menu and its panels, the card
// and a USB stick as RAM volumes, scripted keys, the picture the DVI output
// would show (picture.h), and the sound the DAC would get (mixer.h). A script says what happens; the clock is
// simulated and moves only with it, so a script does the same every time.
//
// A script is lines of words; "..." is one word, # starts a comment:
//
//   machine NAME           which one: the first line
//   mode WxH               the video mode (1024x600 if not given)
//   card [FILE...]         an SD card with FILEs in the machine's directory
//   nocard                 no SD card, as at first
//   disk DRIVE NAME FORMAT a new disk NAME.<ext> on the card, in DRIVE;
//                          FORMAT is its short name
//   stick [FILE...]        plug in a USB stick with FILEs
//   unplug                 pull it out
//   key CHORD [N]          press and let go a key, N times: a, return, f1,
//                          ctrl+alt+del, shift+1
//   hold CHORD MS          the same, held for MS
//   type "text"            the keys for text (a US keyboard)
//   run MS                 let MS pass
//   wait "text" MS         ... until text shows, MS at most
//   expect "text"          text shows, or the script fails
//   absent "text"          it does not
//   shot NAME              write the picture to NAME.ppm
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
// machine's own, also under the menu. A tone "sounds" when it makes up most
// of 48 ms: what a key does is heard about 25 ms later, as on a board.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "drives.h"
#include "hidkeys.h"
#include "optionpanel.h"
#include "shell.h"
#include "speaker.h"
#include "video.h"

// A machine, as its program on a board has it.
typedef struct {
	const char *name; // "demobox"
	const shell_machine_t *machine;
	const drives_config_t *disks;
	const char *files; // where its FILEs are, unless harness_run is told
	// Once its ROMs are loaded: switch it on, clock_us the platform's clock.
	void (*start)(uint64_t (*clock_us)(void));
	// Its settings, or NULL: save and set_display are machines.c's (the
	// latter's harness_mode). power_on: read what was saved, nothing on a new
	// board; before start.
	const optionpanel_program_t *options;
	void (*power_on)(bool new_board);
	// Its picture for an output of w x h pixels, bottom lines left free for
	// the status line; after start.
	void (*video)(video_guest_t *guest, unsigned w, unsigned h, unsigned bottom);
	// Whether there is a status line in an output of h lines, its rows row_h
	// high; NULL: always. Without one it shows only with the menu.
	bool (*status)(unsigned h, unsigned row_h);
	// Run what is due, for max_us at most.
	void (*run)(uint32_t max_us);
	key_event_fn key;
	// Its screen as text, for expect; NULL if it has none.
	char (*character)(unsigned col, unsigned row);
	unsigned cols, rows;
	speaker_t *(*speaker)(void); // its speaker, after start; NULL if it has none
} harness_machine_t;

// Have the output in this mode, the machine's picture placed for it.
void harness_mode(unsigned w, unsigned h);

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
