#ifndef BIOS_KEYS_H
#define BIOS_KEYS_H

// The key decoder of every set-up screen (bd 3fc.3; bios-ui's since bd
// o62.1, named so since o62.12.3; the boxes of src/ui/panel.h use it too):
// set-up screens take keys as the bytes a VT100 keyboard sends (vtkeys.c in
// ANSI mode, or a host), and need the cursor, editing and function keys out of
// their escape sequences. A lone ESC is the Escape key only once
// BIOS_ESC_TIMEOUT_MS pass without the rest of a sequence
// (bios_keys_tick), or when the next byte starts none (that byte is then
// dropped: ESC x is Alt+x, not x). Portable C, host-tested (test_panel).

#include <stdbool.h>
#include <stdint.h>

#define BIOS_ESC_TIMEOUT_MS 100

typedef enum {
	BIOS_KEY_NONE,     // nothing yet: part of a sequence (ESC itself, ESC [, its parameters)
	BIOS_KEY_BYTE,     // an ordinary byte: the screen's own (letters, digits, Return, Backspace, Tab ...)
	BIOS_KEY_ESCAPE,   // the Escape key
	BIOS_KEY_UP,       // ESC [ A or ESC O A
	BIOS_KEY_DOWN,     // ... B
	BIOS_KEY_RIGHT,    // ... C
	BIOS_KEY_LEFT,     // ... D
	BIOS_KEY_HOME,     // ESC [ H, ESC O H, ESC [ 1 ~, ESC [ 7 ~
	BIOS_KEY_END,      // ESC [ F, ESC O F, ESC [ 4 ~, ESC [ 8 ~
	BIOS_KEY_INSERT,   // ESC [ 2 ~
	BIOS_KEY_DELETE,   // ESC [ 3 ~
	BIOS_KEY_PAGE_UP,  // ESC [ 5 ~
	BIOS_KEY_PAGE_DOWN, // ESC [ 6 ~
	BIOS_KEY_F1,       // ESC O P (PF1, as the keyboard sends it), ESC [ 11 ~
	BIOS_KEY_F9,       // ESC [ 20 ~
	BIOS_KEY_F10,      // ESC [ 21 ~
	BIOS_KEY_BACKTAB,  // ESC [ Z: Shift+Tab
	BIOS_KEY_OTHER,    // any other sequence (the other function keys, ...): ignored
} bios_key_t;

typedef struct {
	uint8_t state;   // 0, 1 after ESC, 2 inside ESC [ / ESC O
	uint8_t param;   // the first parameter, up to 255
	bool more;       // past the first parameter (after a ';')
	uint32_t esc_ms; // when the ESC came
} bios_keys_t;

// Forget a sequence begun.
void bios_keys_reset(bios_keys_t *k);

// One byte at now_ms.
bios_key_t bios_keys_input(bios_keys_t *k, uint8_t c, uint32_t now_ms);

// Call regularly: true once a lone ESC has waited out the timeout (the
// Escape key).
bool bios_keys_tick(bios_keys_t *k, uint32_t now_ms);

#endif
