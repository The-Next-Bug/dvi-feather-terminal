#ifndef OPTIONPANEL_H
#define OPTIONPANEL_H

// A program's own settings over its screen (bd k3o.13), as SET-UP has the
// terminal's: rows of choices from a table the program gives, opened from the
// shell's menu with V (shell.h). Portable C, host-tested.
//
// Up/Down select a row, Left/Right or Space step its choice, which takes
// effect at once; Return saves them all, Escape puts back what was there.
// One row may be the video mode: it changes only with Return, and is kept
// only if a key is pressed in time, as the monitor may not show it
// (displayask.h, alone over the program's picture). Without one it goes back,
// and the panel stays open. Nothing is saved before that key, so a board
// switched off meanwhile starts in the old mode.

#include <stdbool.h>
#include <stdint.h>

#include "displayask.h"
#include "panelrows.h"
#include "screen.h"
#include "settings.h"

#define OPTIONPANEL_MAX 9 // fields
// In a box: the title line, the rows, a gap, a message, 2 help lines, the
// bottom line.
#define OPTIONPANEL_ROWS(n) ((n) + 2 + PANEL_FOOT_ROWS)

typedef struct {
	const char *title; // the box's, e.g. "TRS-80 settings"
	const char *menu;  // the menu's line after the key: "the settings: display, colors"
	const settings_field_t *fields; // page not used
	unsigned n;
	uint8_t *values; // in use, one a field; each is one of its choices
	unsigned display; // the field that is the video mode, or n: none
	// The values are others now, the video mode's apart: have them take
	// effect. From the main loop, as all of these.
	void (*changed)(void);
	// Show the video mode of values[display].
	void (*set_display)(void);
	bool (*save)(void); // false: it failed
} optionpanel_program_t;

typedef enum {
	OPTIONPANEL_NONE,
	OPTIONPANEL_REDRAW,
	OPTIONPANEL_MODE,  // the video mode changed: other rows are the panel's now (asking), to be drawn
	OPTIONPANEL_CLOSE, // saved, or put back
} optionpanel_action_t;

typedef struct {
	const optionpanel_program_t *program;
	uint8_t before[OPTIONPANEL_MAX]; // as they were when it opened
	panel_rows_t rows;
	bool asking;          // whether to keep the video mode: ask has the rows then
	displayask_t ask;
	const char *result;   // after OPTIONPANEL_CLOSE: " Settings saved.", or NULL
} optionpanel_t;

void optionpanel_open(optionpanel_t *p, const optionpanel_program_t *program);
optionpanel_action_t optionpanel_input(optionpanel_t *p, uint8_t c, uint32_t now_ms);
// Call regularly: the Escape key's timeout, and the question's.
optionpanel_action_t optionpanel_tick(optionpanel_t *p, uint32_t now_ms);
// A key that does not come as bytes: the question's any key, else none.
optionpanel_action_t optionpanel_other_key(optionpanel_t *p);
// Asking, only the question's box, at DISPLAYASK_TOP.
void optionpanel_draw(const optionpanel_t *p, screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border);

#endif
