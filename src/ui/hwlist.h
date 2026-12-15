#ifndef HWLIST_H
#define HWLIST_H

// The hardware found, as a PC BIOS lists it (bd c0e.12.7): rows of a name
// and what was found, given by the program. At the start of CP/M mode
// (cpmboot.h), on the shell's start screen (shell.h) and as a page of SET-UP
// (H, setupflow.h). Portable C, host-tested.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "screen.h"

#define HWLIST_NAME_MAX 18
#define HWLIST_TEXT_MAX 128
#define HWLIST_REFRESH_MS 500 // how often a list on screen is drawn again: sticks and cards come and go

// Row i, its texts of at most the sizes above (NUL included for the text,
// not for the name). An empty name: nothing in this one. False: no more.
typedef bool (*hwlist_fn)(unsigned i, char name[HWLIST_NAME_MAX + 1], char text[HWLIST_TEXT_MAX]);

// The list in rows rows from top, inside a box's sides, the rows after it
// left as they are. A long text goes on in a second row while every row of
// the list still has its place. Returns the rows used.
unsigned hwlist_draw(screen_t *s, hwlist_fn row, unsigned top, unsigned rows, uint8_t fg, uint8_t bg);

// A page of the list in rows rows from top: every text whole, over as many
// rows as it takes, from row *first of them all, which is brought into range
// (ask for UINT_MAX: the end). ^ and v at the left say that there is more.
void hwlist_draw_page(screen_t *s, hwlist_fn row, unsigned *first, unsigned top, unsigned rows, uint8_t fg,
	uint8_t bg);

// A clear row of the box, then name and text in it, the way the list's are.
void hwlist_draw_row(screen_t *s, unsigned row, const char *name, const char *text, uint8_t fg, uint8_t bg);

#endif
