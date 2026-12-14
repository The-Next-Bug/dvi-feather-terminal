#ifndef PANEL_H
#define PANEL_H

// What the panels drawn over the screen share (bd 3fc.3): SET-UP and its
// Clock, Printer, Telnet, Modem and Drives panels, the CP/M machine's
// monitor, and a program's own menu (keyview's). Portable C, host-tested
// through the panels (test_setup, test_machine) and test_panel.
//
// The key decoder: panels take keys as the bytes a VT100 keyboard sends
// (vtkeys.c in ANSI mode, or a host), and need the cursor and editing keys
// out of their escape sequences. A lone ESC is the Escape key only once
// PANEL_ESC_TIMEOUT_MS pass without the rest of a sequence (panel_keys_tick),
// or when the next byte starts none (that byte is then dropped: ESC x is
// Alt+x, not x). With escape_at_once (the monitor, which has no tick) ESC
// is the Escape key at once, a sequence after it is still swallowed, and
// any other byte after it counts as itself.
//
// The rows: a name with the selection mark, a text field with its block
// cursor, a choice in reverse when it is the current one, a value fixed
// by something else, as SET-UP has drawn them since the start. A whole list
// of them, with its keys: panelrows.h.
//
// The rules every set-up screen keeps, in any firmware (bd c0e.12.5; as a PC
// BIOS; not yet so: the Telnet and the Modem panel write flash themselves, bd
// c0e.12.4). The main page is SET-UP's own (setup.h), or the shell's menu
// (shell.h):
//   - Up/Down select a row, round, past those that cannot be changed;
//     Left/Right and Space step a choice; texts are typed.
//   - Flash is written only by the main page's save, F10 or S. The main page
//     has a working copy of the settings: a panel's Return keeps its choices
//     there and goes back, its Escape puts back what the panel changed.
//   - While something was changed and not saved the main page says so, and
//     Escape, F12 or Pause there ask whether to save (panel_answer); without
//     changes they leave. F12 and Pause in a panel are its Escape first.
//     What the host set (the width, say) is shown and saved, but is no change.
//   - Return on the main page opens the row's panel, where it has one.
//   - What can be shown at once is (colors, the picture, levels).
//   - What is kept on the SD card (disks, drive sets, ROMs) its own panel
//     writes, at once, and says so; abandoning does not undo it. So with the
//     clock's time.
//   - The display mode changes at once and stays only if a key is pressed;
//     it too is written only by the main page's save.
//   - A setting that restarts the board says so on its row, and what resets
//     a machine on its panel.
//   - A row fixed by something else shows the value in use and why.
//   - V is the video and other settings, D the disks, U the update, R the
//     restart (without saving), everywhere; M is the machine's own page. C in
//     the disks' panel looks at the card again.
//   - A message stands above the two lines of keys until the next key.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "screen.h"
#include "settings.h"

#define PANEL_ESC_TIMEOUT_MS 100

// The panels' text starts inside their box (screen_frame).
#define PANEL_LEFT 1
// A setting's row: its name in this many columns, then its value.
#define PANEL_NAME_WIDTH 18
#define PANEL_VALUE_COL (PANEL_LEFT + 3 + PANEL_NAME_WIDTH)
// Settings with more choices than this show only the current one, as
// "< value >", so the row fits in 80 columns.
#define PANEL_INLINE_CHOICES 4

typedef enum {
	PANEL_KEY_NONE,      // nothing yet: part of a sequence (ESC itself, ESC [, its parameters)
	PANEL_KEY_BYTE,      // an ordinary byte: the panel's own (letters, digits, Return, Backspace, Tab ...)
	PANEL_KEY_ESCAPE,    // the Escape key
	PANEL_KEY_UP,        // ESC [ A or ESC O A
	PANEL_KEY_DOWN,      // ... B
	PANEL_KEY_RIGHT,     // ... C
	PANEL_KEY_LEFT,      // ... D
	PANEL_KEY_HOME,      // ESC [ H, ESC O H, ESC [ 1 ~, ESC [ 7 ~
	PANEL_KEY_END,       // ESC [ F, ESC O F, ESC [ 4 ~, ESC [ 8 ~
	PANEL_KEY_INSERT,    // ESC [ 2 ~
	PANEL_KEY_DELETE,    // ESC [ 3 ~
	PANEL_KEY_PAGE_UP,   // ESC [ 5 ~
	PANEL_KEY_PAGE_DOWN, // ESC [ 6 ~
	PANEL_KEY_F10,       // ESC [ 21 ~
	PANEL_KEY_OTHER,     // any other sequence (the other function keys, ...): ignored
} panel_key_t;

typedef struct {
	uint8_t state;       // 0, 1 after ESC, 2 inside ESC [ / ESC O
	uint8_t param;       // the first parameter, up to 255
	bool more;           // past the first parameter (after a ';')
	bool escape_at_once; // the owner's: ESC is the Escape key at once (above)
	uint32_t esc_ms;     // when the ESC came
} panel_keys_t;

// Forget a sequence begun (escape_at_once is kept).
void panel_keys_reset(panel_keys_t *k);

// One byte at now_ms.
panel_key_t panel_keys_input(panel_keys_t *k, uint8_t c, uint32_t now_ms);

// Call regularly: true once a lone ESC has waited out the timeout (the
// Escape key).
bool panel_keys_tick(panel_keys_t *k, uint32_t now_ms);

// Return (CR or LF), Backspace (BS or DEL).
static inline bool panel_is_enter(uint8_t c) {
	return c == '\r' || c == '\n';
}
static inline bool panel_is_backspace(uint8_t c) {
	return c == 0x08 || c == 0x7f;
}

// The main page's save: F10 or S.
bool panel_is_save(panel_key_t key, uint8_t c);

// Its question when it is left with changes, and what a key says to it.
#define PANEL_ASK_SAVE "Save the changes? Y / N, Esc: back"
typedef enum {
	PANEL_ANSWER_NONE, // no answer: go on asking
	PANEL_ANSWER_YES,
	PANEL_ANSWER_NO,
	PANEL_ANSWER_BACK, // neither: the page again
} panel_answer_t;
panel_answer_t panel_answer(panel_key_t key, uint8_t c);

typedef enum {
	PANEL_TEXT_IGNORED, // not a key for the text
	PANEL_TEXT_CHANGED, // added or taken off
	PANEL_TEXT_FULL,    // a key for it, but it is at its longest
} panel_text_t;

// A key for a text of at most max characters (its buffer max + 1):
// Backspace takes the last one off, c is added at the end if accept.
panel_text_t panel_text_key(char *text, size_t max, uint8_t c, bool accept);

// The next (step 1) or previous (-1) choice of settings field f, round;
// a value that is none of them becomes the first.
void panel_step_choice(settings_t *v, unsigned f, int step);
// The same for one value of a field of any table (optionpanel.h).
void panel_step_value(const settings_field_t *it, uint8_t *value, int step);

// A row's name from PANEL_LEFT, the selected one marked with '>' and in
// bold.
void panel_draw_name(screen_t *s, unsigned row, const char *name, bool selected, uint8_t fg, uint8_t bg);

// A text at col, or none when it is empty and not selected; while
// selected a block cursor after it.
void panel_draw_text(screen_t *s, unsigned col, unsigned row, const char *text, const char *none, bool selected,
	uint8_t fg, uint8_t bg);

// A choice " label " at col, reversed when on; returns the column after it.
unsigned panel_draw_choice(screen_t *s, unsigned col, unsigned row, const char *label, bool on, uint8_t fg,
	uint8_t bg);

// A value fixed by something else: " label " reversed, then "(why)".
void panel_draw_fixed(screen_t *s, unsigned col, unsigned row, const char *label, const char *why, uint8_t fg,
	uint8_t bg);

// Settings field f's row: its name, then every choice but those in skip
// (bit n: the field's choice n), the current one reversed; only the current
// one of many, as "< value >"; or, where other settings decide it
// (settings_field_fixed), the value in use and why. Returns the column after
// it.
unsigned panel_draw_setting(screen_t *s, unsigned row, const settings_t *values, unsigned f, bool selected,
	unsigned skip, uint8_t fg, uint8_t bg);
// The same for one value of a field of any table, never a fixed one.
unsigned panel_draw_field(screen_t *s, unsigned row, const settings_field_t *it, uint8_t value, bool selected,
	unsigned skip, uint8_t fg, uint8_t bg);

#endif
