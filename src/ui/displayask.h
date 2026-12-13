#ifndef DISPLAYASK_H
#define DISPLAYASK_H

// The question after a change of the video mode (bd cpx.6): "Press any key
// to keep it", in the middle of the screen, as the monitor may not show the
// new mode. Without a key in time it is the old one's again. Portable C,
// host-tested (test_displayask); what keeping and going back mean is the
// program's: the terminal's main.c asks at the start after a new Display.

#include <stdbool.h>
#include <stdint.h>

#include "screen.h"

#define DISPLAYASK_MS 20000

typedef enum {
	DISPLAYASK_NONE,
	DISPLAYASK_REDRAW, // another second gone (and at first): displayask_draw
	DISPLAYASK_KEEP,   // a key
	DISPLAYASK_BACK,   // none in time
} displayask_action_t;

typedef struct {
	uint8_t display, previous; // SETTINGS_DISPLAY_*
	uint32_t end_ms;
	unsigned seconds; // left, as drawn
} displayask_t;

// display is shown, previous was.
void displayask_open(displayask_t *a, uint8_t display, uint8_t previous, uint32_t now_ms);

// Regularly; key: one was pressed since it was opened.
displayask_action_t displayask_poll(displayask_t *a, bool key, uint32_t now_ms);

// Over the rows around the middle.
void displayask_draw(const displayask_t *a, screen_t *s);

#endif
