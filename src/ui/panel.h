#ifndef PANEL_H
#define PANEL_H

// What the boxes drawn over the screen share (bd 3fc.3): the drives'
// panel (drivepanel.c; no firmware opens it now, set-up's Storage tab has its
// jobs, but the host tests and docgen drive its logic through it), the
// firmware update's box (fwpanel.c), the shell's menu and the hardware list.
// Portable C, host-tested through them and test_panel.
//
// The key decoder is bios-ui's (bios_keys.h). Here: a row's name with the
// selection mark, a typed text's keys, and the lines at the bottom.
//
// Every set-up screen is bios-ui's frame now (bios.h, bd o62): its rules (a
// PC BIOS's) are at the top of bios.h. Flash is written only by its save.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "bios_keys.h" // the key decoder (bd o62.1: bios-ui's, used here too)
#include "screen.h"

// The panels' text starts inside their box (screen_frame).
#define PANEL_LEFT 1
// A setting's row: its name in this many columns, then its value.
#define PANEL_NAME_WIDTH 18
#define PANEL_VALUE_COL (PANEL_LEFT + 3 + PANEL_NAME_WIDTH)

// Return (CR or LF), Backspace (BS or DEL).
static inline bool panel_is_enter(uint8_t c) {
	return c == '\r' || c == '\n';
}
static inline bool panel_is_backspace(uint8_t c) {
	return c == 0x08 || c == 0x7f;
}

typedef enum {
	PANEL_TEXT_IGNORED, // not a key for the text
	PANEL_TEXT_CHANGED, // added or taken off
	PANEL_TEXT_FULL,    // a key for it, but it is at its longest
} panel_text_t;

// A key for a text of at most max characters (its buffer max + 1):
// Backspace takes the last one off, c is added at the end if accept.
panel_text_t panel_text_key(char *text, size_t max, uint8_t c, bool accept);

// A row's name from PANEL_LEFT, the selected one marked with '>' and in
// bold.
void panel_draw_name(screen_t *s, unsigned row, const char *name, bool selected, uint8_t fg, uint8_t bg);

// The last lines in a box of rows rows from top: the message, if any, and
// two lines of keys (an empty one: "").
#define PANEL_FOOT_ROWS 4 // with the bottom line
void panel_foot_draw(screen_t *s, unsigned top, unsigned rows, const char *message, const char *keys1,
	const char *keys2, uint8_t fg, uint8_t bg);

#endif
