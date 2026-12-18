#ifndef KEYROUTE_H
#define KEYROUTE_H

// Key events (hidkeys.h) between a guest and the platform menu (bd
// c0e.6.4). Portable C (no pico-sdk), host-tested (test_keyroute).
//
// A program running a guest (a machine, keyview's event list) gives the
// keys either to the guest or to its menu, a text UI over the guest
// (usually through vtkeys.c's VT100 encoder in ANSI mode and bios_keys.h's
// decoder). How the menu opens is the program's business, not the
// platform's (user, 2026-12-08): a hot key during its boot window, a write
// to one of its ports, a key while it runs; it calls keyroute_menu. Each
// side sees whole key presses only: switching sends the side losing the
// keys an up for every key it saw go down and has not seen go up, and a
// side never gets an up without its down (the key that opened the menu,
// keys held over a switch). Each event's modifiers are the receiving
// side's own: the modifier keys it has seen go down.
//
// The escape: one chord every guest can be left with, also when it hangs
// (a boot-time key or a port write cannot open the menu then). The program
// sets it (keyroute_set_escape): a key with the modifiers it needs, at once
// or after a hold, passed to the guest or not; or none. The default,
// KEYROUTE_ESCAPE_DEFAULT, is Ctrl+Alt+Del held for 2 s, passed on: on a
// PC Ctrl+Alt+Del is the guest's own (the BIOS's warm boot), so a short
// press stays the guest's. When it fires the menu has the keys and the
// program is told (its escaped callback) to show the menu. A chord not
// passed on keeps its key's down from the guest until the hold is over; a
// press too short (or another key meanwhile) then gives the guest the down
// after all.

#include <stdbool.h>
#include <stdint.h>

#include "hidkeys.h"

#define KEYROUTE_USAGE_DELETE 0x4c // the Delete key (Del)
#define KEYROUTE_USAGE_F11 0x44
#define KEYROUTE_USAGE_F12 0x45
#define KEYROUTE_USAGE_PAUSE 0x48
#define KEYROUTE_ESCAPE_HOLD_MS 2000

typedef struct {
	uint8_t usage;     // the chord's key; 0: no escape
	uint8_t modifiers; // HIDKEYS_MOD_* it needs held, either side counting
	uint16_t hold_ms;  // 0: at once; else held this long
	bool pass;         // the guest sees the chord's key (else only if it does not fire)
} keyroute_escape_t;

#define KEYROUTE_ESCAPE_DEFAULT \
	((keyroute_escape_t){KEYROUTE_USAGE_DELETE, HIDKEYS_MOD_CTRL | HIDKEYS_MOD_ALT, KEYROUTE_ESCAPE_HOLD_MS, true})

typedef void (*keyroute_escaped_fn)(void *ctx);

typedef struct {
	key_event_fn guest;
	void *guest_ctx;
	key_event_fn menu;
	void *menu_ctx;
	keyroute_escape_t escape;
	keyroute_escaped_fn escaped;
	void *escaped_ctx;

	bool to_menu;          // the menu has the keys
	uint8_t down[2][32];   // the keys each side (0 guest, 1 menu) has seen go down, not up
	bool armed;            // the escape's chord is down, its hold running
	uint32_t armed_ms;
	bool withheld;         // ... and its key's down kept from the guest (not passed on)
	key_event_t withheld_ev;
} keyroute_t;

// Keys to the guest; no escape.
void keyroute_init(keyroute_t *r, key_event_fn guest, void *guest_ctx, key_event_fn menu, void *menu_ctx);

// The escape (NULL: none) and whom to tell when it fires.
void keyroute_set_escape(keyroute_t *r, const keyroute_escape_t *escape, keyroute_escaped_fn escaped, void *ctx);

// A key event from the keyboard (usbkbd's callback).
void keyroute_event(keyroute_t *r, const key_event_t *ev);

// Call regularly: a held escape fires once its hold is over.
void keyroute_tick(keyroute_t *r, uint32_t now_ms);

// Give the keys to the menu (open) or back to the guest at now_ms; the
// side losing them gets its ups. Nothing if that side has them already.
void keyroute_menu(keyroute_t *r, bool open, uint32_t now_ms);

static inline bool keyroute_menu_open(const keyroute_t *r) {
	return r->to_menu;
}

#endif
