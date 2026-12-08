#include "keyroute.h"

#include <string.h>

#define GUEST 0
#define MENU 1

void keyroute_init(keyroute_t *r, key_event_fn guest, void *guest_ctx, key_event_fn menu, void *menu_ctx) {
	memset(r, 0, sizeof *r);
	r->guest = guest;
	r->guest_ctx = guest_ctx;
	r->menu = menu;
	r->menu_ctx = menu_ctx;
}

void keyroute_set_escape(keyroute_t *r, const keyroute_escape_t *escape, keyroute_escaped_fn escaped, void *ctx) {
	r->escape = escape ? *escape : (keyroute_escape_t){0};
	r->escaped = escaped;
	r->escaped_ctx = ctx;
	r->armed = r->withheld = false;
}

static bool is_down(const keyroute_t *r, unsigned side, uint8_t usage) {
	return r->down[side][usage >> 3] & (1u << (usage & 7));
}

// The modifier bits of the modifier keys a side has seen go down.
static uint8_t side_modifiers(const keyroute_t *r, unsigned side) {
	return r->down[side][HIDKEYS_LEFT_CTRL >> 3];
}

// An event for one side: a down marks the key, an up it never saw down is
// dropped; the modifiers are the side's.
static void deliver(keyroute_t *r, unsigned side, const key_event_t *ev) {
	uint8_t bit = (uint8_t)(1u << (ev->usage & 7));
	if (ev->down) {
		r->down[side][ev->usage >> 3] |= bit;
	} else if (is_down(r, side, ev->usage)) {
		r->down[side][ev->usage >> 3] &= (uint8_t)~bit;
	} else {
		return;
	}
	key_event_t out = *ev;
	out.modifiers = side_modifiers(r, side);
	if (side == MENU) {
		r->menu(r->menu_ctx, &out);
	} else {
		r->guest(r->guest_ctx, &out);
	}
}

// An up for every key a side has down: the other keys first, then the
// modifiers (so a key's up still comes with its Shift, as hidkeys_release).
static void release_all(keyroute_t *r, unsigned side, uint32_t now_ms) {
	for (unsigned pass = 0; pass < 2; ++pass) {
		for (unsigned u = 0; u < 256; ++u) {
			bool modifier = u >= HIDKEYS_LEFT_CTRL && u <= HIDKEYS_RIGHT_GUI;
			if (modifier == (pass == 1) && is_down(r, side, (uint8_t)u)) {
				key_event_t up = {.usage = (uint8_t)u, .down = false, .time_ms = now_ms};
				deliver(r, side, &up);
			}
		}
	}
}

void keyroute_menu(keyroute_t *r, bool open, uint32_t now_ms) {
	if (r->to_menu == open) {
		return;
	}
	r->armed = r->withheld = false;
	release_all(r, open ? GUEST : MENU, now_ms);
	r->to_menu = open;
}

static void fire(keyroute_t *r, uint32_t now_ms) {
	r->armed = r->withheld = false; // a withheld down is dropped: the guest never sees the chord
	keyroute_menu(r, true, now_ms);
	if (r->escaped) {
		r->escaped(r->escaped_ctx);
	}
}

// Every modifier the chord needs is held (left or right).
static bool chord_modifiers(const keyroute_escape_t *e, uint8_t modifiers) {
	static const uint8_t groups[] = {HIDKEYS_MOD_CTRL, HIDKEYS_MOD_SHIFT, HIDKEYS_MOD_ALT, HIDKEYS_MOD_GUI};
	for (unsigned i = 0; i < sizeof groups; ++i) {
		if ((e->modifiers & groups[i]) && !(modifiers & groups[i])) {
			return false;
		}
	}
	return true;
}

// The guest gets the chord's key down it was kept from, after all.
static void give_withheld(keyroute_t *r) {
	if (r->withheld) {
		r->withheld = false;
		deliver(r, GUEST, &r->withheld_ev);
	}
}

void keyroute_tick(keyroute_t *r, uint32_t now_ms) {
	if (r->armed && now_ms - r->armed_ms >= r->escape.hold_ms) {
		fire(r, now_ms);
	}
}

void keyroute_event(keyroute_t *r, const key_event_t *ev) {
	keyroute_tick(r, ev->time_ms); // a hold over before this event fires first
	const keyroute_escape_t *e = &r->escape;
	if (!r->to_menu && e->usage) {
		if (ev->usage == e->usage && ev->down && chord_modifiers(e, ev->modifiers)) {
			if (e->pass) {
				deliver(r, GUEST, ev);
			}
			if (e->hold_ms == 0) {
				fire(r, ev->time_ms);
				return;
			}
			r->armed = true;
			r->armed_ms = ev->time_ms;
			if (!e->pass) {
				r->withheld = true;
				r->withheld_ev = *ev;
			}
			return;
		}
		if (r->armed) {
			// The chord let go before its time, or another key: no escape
			// (this time), and the guest gets the key it was kept from.
			bool let_go = (ev->usage == e->usage && !ev->down) || !chord_modifiers(e, ev->modifiers);
			if (let_go) {
				r->armed = false;
			}
			give_withheld(r);
		}
	}
	deliver(r, r->to_menu ? MENU : GUEST, ev);
}
