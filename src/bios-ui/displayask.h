#ifndef DISPLAYASK_H
#define DISPLAYASK_H

// The question after a change of the video mode (bd cpx.6, c0e.12.1): a box
// in the middle of the screen, "Press any key to keep it", as the monitor may
// not show the new mode. Without a key in time it is the old one's again.
// Portable C, host-tested (test_displayask). What keeping and going back mean
// is its owner's: SET-UP's (setupflow.h), a guest program's settings
// (optionpanel.h), and the terminal's start with a record of older firmware.

#include <stdbool.h>
#include <stdint.h>

#include "screen.h"

// Long enough for a capture device that needs the signal's second start
// (video_set_mode), and a look at it.
#define DISPLAYASK_MS 20000

// Its box's size.
#define DISPLAYASK_COLS 40
#define DISPLAYASK_ROWS 6
#define DISPLAYASK_TOP ((SCREEN_ROWS - 1 - DISPLAYASK_ROWS) / 2)

typedef enum {
	DISPLAYASK_NONE,
	DISPLAYASK_REDRAW, // another second gone (and at first): displayask_draw
	DISPLAYASK_KEEP,   // a key
	DISPLAYASK_BACK,   // none in time
} displayask_action_t;

typedef struct {
	const char *name, *previous; // the modes: "800x600"
	uint32_t end_ms;
	unsigned seconds; // left, as drawn
} displayask_t;

// The mode name is shown, previous was; both stay in use.
void displayask_open(displayask_t *a, const char *name, const char *previous, uint32_t now_ms);

// Regularly; key: one was pressed since it was opened.
displayask_action_t displayask_poll(displayask_t *a, bool key, uint32_t now_ms);

// The box, its line in border. The rest of its rows is left as it is.
void displayask_draw(const displayask_t *a, screen_t *s, uint8_t fg, uint8_t bg, uint8_t border);

#endif
