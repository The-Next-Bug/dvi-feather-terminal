#ifndef ROMBROWSER_H
#define ROMBROWSER_H

// The ROM panel's browser over a USB stick (bd c0e.10.7), to copy ROM files
// into the machine's directory on the SD card: the directories, and the
// files that can be ROMs of the machine. Portable C over FatFs (volume 1 is
// the stick), host-tested through the panel.
//
// Up/Down and Page Up/Down select, Return enters a directory or copies a
// file, D deletes a file from the stick, Left or Backspace goes up a
// directory, Escape is back to the panel. A file is deleted, and one already
// on the card replaced, only after Y.

#include <stdbool.h>
#include <stdint.h>

#include "panel.h"
#include "romfile.h"
#include "screen.h"

#define ROMBROWSER_PATH 80 // the longest directory it goes into
#define ROMBROWSER_LINES 8 // entries shown at a time

typedef enum {
	ROMBROWSER_NONE,
	ROMBROWSER_REDRAW,
	ROMBROWSER_COPIED, // the file selected is on the card now
	ROMBROWSER_CLOSE,
} rombrowser_action_t;

typedef struct {
	rom_file_t *files; // the entries, the caller's memory, for max of them
	unsigned max, n;
	char dir[ROMBROWSER_PATH + 1]; // "1:", "1:/ROMS"
	unsigned at, top; // selected, and the first shown
	enum {ROMBROWSER_ASK_NOTHING, ROMBROWSER_ASK_REPLACE, ROMBROWSER_ASK_DELETE} asking;
	const char *message;
	char message_buf[72];
} rombrowser_t;

// At the stick's top directory. files is the browser's until it closes.
void rombrowser_open(rombrowser_t *b, rom_file_t *files, unsigned max);

// A key decoded by the panel (c: PANEL_KEY_BYTE's).
rombrowser_action_t rombrowser_key(rombrowser_t *b, panel_key_t key, uint8_t c);

// The panel's rows inside its box: the directory at top, then the entries,
// a message and two lines of help (rows in all).
void rombrowser_draw(const rombrowser_t *b, screen_t *s, unsigned top, unsigned rows, uint8_t fg, uint8_t bg);

#endif
