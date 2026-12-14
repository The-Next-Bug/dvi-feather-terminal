#ifndef PANELROWS_H
#define PANELROWS_H

// The rows of a set-up screen (bd c0e.12.2): a list of settings, texts and
// actions with the selection moving over them, so that every such screen
// takes the same keys and looks the same (the rules are in panel.h). What
// Return, Escape and the save mean stays the panel's. Portable C,
// host-tested (test_panelrows).
//
// The panel describes a row when asked (panel_rows_fn): what it is and where
// its value is. It is asked again for every key and drawing, so a row may
// come, go or be fixed as other rows change. panel_rows_input takes the keys
// and says what happened; panel_rows_draw draws one row, as a panel may
// leave gaps or put something of its own between them.
//
// Up/Down select a row, round, past those that cannot be changed;
// Left/Right and Space step a choice; on a text row printable characters
// are added at the end and Backspace takes the last off. Other keys are the
// panel's (PANEL_ROWS_KEY). A text too long for its row shows its end.

#include <stdbool.h>
#include <stdint.h>

#include "panel.h"
#include "screen.h"
#include "settings.h"

typedef enum {
	PANEL_ROW_GONE,   // not there: nothing drawn
	PANEL_ROW_CHOICE, // field, value
	PANEL_ROW_TEXT,   // text
	PANEL_ROW_SECRET, // text, shown as stars
	PANEL_ROW_ACTION, // Return does something: note says what
	PANEL_ROW_OWN,    // the panel's: its name drawn here, its value and all its keys there
} panel_row_kind_t;

// All but kind and name may stay zero where it does not apply.
typedef struct {
	panel_row_kind_t kind;
	const char *name;
	const char *fixed; // why it cannot be changed (then it is not selected), NULL: it can
	const char *note;  // fixed: the value in use, NULL: only the why. An action: what Return does
	const char *hint;  // after the value
	// A choice: the field (its name unless name is set), its value, and the
	// choices not offered (bit n: choice n).
	const settings_field_t *field;
	uint8_t *value;
	unsigned skip;
	bool all; // every choice shown, though they are many (the levels: a scale)
	// A text of at most max characters (its buffer max + 1), those that
	// accept allows (NULL: printable ASCII without spaces).
	char *text;
	unsigned max;
	bool (*accept)(uint8_t c);
	const char *none; // shown while it is empty
	const char *full; // the message at its longest (NULL: none)
} panel_row_t;

// Fills in row line (*row is all zero) of the panel ctx.
typedef void (*panel_rows_fn)(void *ctx, unsigned line, panel_row_t *row);

typedef struct {
	panel_rows_fn row;
	void *ctx;
	unsigned n;    // rows
	unsigned line; // the selected one
	const char *message; // until the next key; the panel may set it
	bool cleared;  // the last key took a message away: draw again whatever else it did
	panel_key_t key; // after PANEL_ROWS_KEY: the key, and its byte
	uint8_t byte;
	panel_keys_t keys;
} panel_rows_t;

typedef enum {
	PANEL_ROWS_NONE,
	PANEL_ROWS_REDRAW,  // another row selected, or a message gone
	PANEL_ROWS_CHANGED, // the selected row's value is another: draw it too
	PANEL_ROWS_ENTER,   // Return on the selected row
	PANEL_ROWS_ESCAPE,
	PANEL_ROWS_KEY,     // key and byte: not one of the list's
} panel_rows_event_t;

// With the selection on line, or the next row that can be changed. ctx must
// stay where it is.
void panel_rows_open(panel_rows_t *r, panel_rows_fn row, void *ctx, unsigned n, unsigned line);

panel_rows_event_t panel_rows_input(panel_rows_t *r, uint8_t c, uint32_t now_ms);
// Call regularly: PANEL_ROWS_ESCAPE once a lone ESC is the Escape key.
panel_rows_event_t panel_rows_tick(panel_rows_t *r, uint32_t now_ms);

// Whether to draw again after it, where the panel had no other use for it.
static inline bool panel_rows_redraw(const panel_rows_t *r, panel_rows_event_t event) {
	return event == PANEL_ROWS_REDRAW || event == PANEL_ROWS_CHANGED || r->cleared;
}

// Row line on the screen's row; returns the column after its value.
unsigned panel_rows_draw(const panel_rows_t *r, screen_t *s, unsigned line, unsigned row, uint8_t fg, uint8_t bg);

// The last lines in a box of rows rows from top: the message, if any, and
// two lines of keys (an empty one: "").
#define PANEL_FOOT_ROWS 4 // with the bottom line
// The second, of a panel whose Return only keeps its choices.
#define PANEL_KEYS_KEEP "Return keep the choices (SET-UP's F10 or S saves them)   Esc back"
void panel_foot_draw(screen_t *s, unsigned top, unsigned rows, const char *message, const char *keys1,
	const char *keys2, uint8_t fg, uint8_t bg);

// A choice row for settings field f of v: fixed, with the value in use,
// where other settings decide it (settings_field_fixed).
void panel_row_setting(panel_row_t *row, settings_t *v, unsigned f);

#endif
