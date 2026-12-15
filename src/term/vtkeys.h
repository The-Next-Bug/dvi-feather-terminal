#ifndef VTKEYS_H
#define VTKEYS_H

// The terminal's keys: key events (hidkeys.h, the keyboard's interface) to
// the bytes a VT100 sends. Portable C, host-tested.
//
// US layout. Letters honor Caps Lock, Ctrl makes control characters, Alt
// prefixes ESC (meta). Cursor keys follow DECCKM (ESC [ A or ESC O A), the
// keypad follows DECKPAM/DECKPNM while Num Lock is on (it is navigation
// otherwise, as on a PC), F1-F4 are PF1-PF4 (ESC O P..S), and Return sends
// CR, or CR LF in LNM. Backspace sends DEL, as Unix hosts expect, or BS in
// DECBKM (Ctrl-Backspace sends the other one). The editing
// keys and F5-F11 send the VT220/xterm sequences (ESC [ n ~).
//
// F12 (the VT100 has none) and Pause (for full-size keyboards) are the
// SET-UP key: they send nothing and call the setup callback
// (vtkeys_set_setup_key) instead. With a reset callback set
// (vtkeys_set_reset_key: the Z80 machine's reset in CP/M mode, the Telnet
// panel's dial in terminal mode), F11 calls it instead of sending its
// sequence.
//
// Caps Lock and Num Lock are the terminal's state (vtkeys_leds gives the
// LEDs to show). Boot keyboards do not repeat keys themselves: the last key
// pressed repeats after VTKEYS_REPEAT_DELAY_MS, every
// VTKEYS_REPEAT_INTERVAL_MS, until it goes up (vtkeys_tick).

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hidkeys.h"

#define VTKEYS_REPEAT_DELAY_MS 500
#define VTKEYS_REPEAT_INTERVAL_MS 33 // about 30 characters a second

typedef void (*vtkeys_output_t)(void *ctx, const uint8_t *data, size_t len);
typedef void (*vtkeys_action_t)(void *ctx);

// The terminal modes that change what keys send.
typedef struct {
	bool cursor_keys_app; // DECCKM
	bool keypad_app;      // DECKPAM
	bool newline_mode;    // LNM
	bool backspace_bs;    // DECBKM
	bool vt52;            // VT52 mode: cursor keys ESC x, PF keys ESC P-S, keypad ESC ? x;
	                      // Home, End, Insert, Delete, Page Up/Down, F5-F11 send nothing
	bool adm3a;           // ADM-3A: cursor keys ^K ^J ^H ^L, Home ^^, no function keys
	bool backtab;         // Shift+Tab sends ESC [ Z (xterm's CBT; the set-up screens', bd o62.1), else Tab
} vtkeys_modes_t;

typedef struct {
	uint8_t modifiers; // from the last event
	bool caps_lock, num_lock;
	uint8_t repeat_key; // 0: none
	uint32_t repeat_at; // ms, when it next repeats

	vtkeys_output_t output;
	vtkeys_action_t setup; // the SET-UP key; NULL: none
	vtkeys_action_t reset; // F11 as the reset key; NULL: F11 sends ESC [ 2 3 ~
	void *output_ctx;      // for all three
} vtkeys_t;

// Num Lock starts on, so the keypad sends digits (or DECKPAM codes).
void vtkeys_init(vtkeys_t *k, vtkeys_output_t output, void *ctx);

// Call setup (with the output ctx) when the SET-UP key is pressed.
void vtkeys_set_setup_key(vtkeys_t *k, vtkeys_action_t setup);

// Make F11 call reset (with the output ctx) instead of sending a sequence;
// NULL: F11 is a function key again.
void vtkeys_set_reset_key(vtkeys_t *k, vtkeys_action_t reset);

// Handle a key event. Returns true if the lock LEDs changed (see
// vtkeys_leds).
bool vtkeys_key(vtkeys_t *k, const key_event_t *ev, const vtkeys_modes_t *modes);

// Send auto-repeats that are due. Call regularly.
void vtkeys_tick(vtkeys_t *k, const vtkeys_modes_t *modes, uint32_t now_ms);

// The lock LEDs (HIDKEYS_LED_*) for the current lock state.
uint8_t vtkeys_leds(const vtkeys_t *k);

#endif
