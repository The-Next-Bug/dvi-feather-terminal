#ifndef VIDEOPANEL_H
#define VIDEOPANEL_H

// SET-UP's Video panel (V, or Return on the Display row; bd c0e.7): the
// DVI mode, the width, the colors with their preview, and the blanking time
// (settings.h's SETTINGS_PAGE_VIDEO fields, after Display, which is a row of
// SET-UP's own too). Portable C, host-tested; the terminal
// (apps/terminal/setup_glue.c) opens it over SET-UP's rows.
//
// Up/Down select a row, Left/Right or Space step its choice; the owner shows
// the edited Colors and Palette (p->values) while it is open. Return keeps
// the choices in SET-UP's edited settings (videopanel_keep), which SET-UP's
// Return saves; Escape goes back without them.

#include <stdbool.h>
#include <stdint.h>

#include "panel.h"
#include "screen.h"
#include "settings.h"

#define VIDEOPANEL_LINES 5 // Display, Columns, Colors, Palette, Blank after
// In a box: the title line, the lines with two preview rows under Palette,
// a gap, 2 help lines, the bottom line.
#define VIDEOPANEL_ROWS (VIDEOPANEL_LINES + 7)
#define VIDEOPANEL_ESC_TIMEOUT_MS PANEL_ESC_TIMEOUT_MS

typedef enum {
	VIDEOPANEL_NONE,
	VIDEOPANEL_REDRAW,
	VIDEOPANEL_APPLY,  // Return: videopanel_keep, then close
	VIDEOPANEL_CANCEL, // Escape
} videopanel_action_t;

typedef struct {
	settings_t values;     // SET-UP's edited settings, the video ones changed here
	uint8_t saved_display; // the Display in use: another restarts the board
	unsigned line;         // the selected row
	panel_keys_t keys;     // the key decoder
} videopanel_t;

// With SET-UP's edited settings and the Display saved (and in use).
void videopanel_open(videopanel_t *p, const settings_t *values, uint8_t saved_display);

videopanel_action_t videopanel_input(videopanel_t *p, uint8_t c, uint32_t now_ms);
// Call regularly: a lone ESC becomes VIDEOPANEL_CANCEL after the timeout.
videopanel_action_t videopanel_tick(videopanel_t *p, uint32_t now_ms);

// After VIDEOPANEL_APPLY: the panel's settings into s; whether any changed.
bool videopanel_keep(const videopanel_t *p, settings_t *s);

// The settings field of a line (settings_fields' index).
unsigned videopanel_field(unsigned line);

// Draw it like SET-UP (setup_draw): a box in border, text in fg on bg.
void videopanel_draw(const videopanel_t *p, screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border);

#endif
