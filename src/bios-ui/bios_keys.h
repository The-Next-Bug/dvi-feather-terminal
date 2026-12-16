#ifndef BIOS_KEYS_H
#define BIOS_KEYS_H

// The key decoder of every set-up screen (bd 3fc.3; bios-ui's since bd
// o62.1, the old panels' too, so its names are still panel_*): set-up
// screens take keys as the bytes a VT100 keyboard sends (vtkeys.c in ANSI
// mode, or a host), and need the cursor, editing and function keys out of
// their escape sequences. A lone ESC is the Escape key only once
// PANEL_ESC_TIMEOUT_MS pass without the rest of a sequence
// (panel_keys_tick), or when the next byte starts none (that byte is then
// dropped: ESC x is Alt+x, not x). Portable C, host-tested (test_panel).

#include <stdbool.h>
#include <stdint.h>

#define PANEL_ESC_TIMEOUT_MS 100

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
	PANEL_KEY_F1,        // ESC O P (PF1, as the keyboard sends it), ESC [ 11 ~
	PANEL_KEY_F9,        // ESC [ 20 ~
	PANEL_KEY_F10,       // ESC [ 21 ~
	PANEL_KEY_BACKTAB,   // ESC [ Z: Shift+Tab
	PANEL_KEY_OTHER,     // any other sequence (the other function keys, ...): ignored
} panel_key_t;

typedef struct {
	uint8_t state;   // 0, 1 after ESC, 2 inside ESC [ / ESC O
	uint8_t param;   // the first parameter, up to 255
	bool more;       // past the first parameter (after a ';')
	uint32_t esc_ms; // when the ESC came
} panel_keys_t;

// Forget a sequence begun.
void panel_keys_reset(panel_keys_t *k);

// One byte at now_ms.
panel_key_t panel_keys_input(panel_keys_t *k, uint8_t c, uint32_t now_ms);

// Call regularly: true once a lone ESC has waited out the timeout (the
// Escape key).
bool panel_keys_tick(panel_keys_t *k, uint32_t now_ms);

#endif
