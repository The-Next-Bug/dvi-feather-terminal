// The TRS-80's keyboard: USB key events (hidkeys.h) to its matrix of 8 rows
// of 8 keys, as docs/ideas/trs80.md, section 3.
//
// A key is looked up by the character it makes on a US keyboard, and the
// Shift the program sees is forced up or down where the machine has that
// character elsewhere: PC Shift+2 is @, a key without Shift here. The
// characters and their keys, also those the matrix has no key for ([ \ ] ^
// _ { | } ~, which the drivers decode all the same), follow xtrs's
// ascii_key_table (trs_keyboard.c, Copyright (C) 1992 Clarendon Hill
// Software, permissive; portions copyright (c) 1996-2020, Timothy P. Mann,
// MIT-style; docs/licenses/xtrs.txt).
//
// The program looks at the matrix 30 or 60 times a second, some twice to be
// sure, and some go wrong when two keys change at once. So the changes wait
// in a queue, and the next one comes only when the program has had time to
// see the last. How long that is comes from Lawrence Kesteloot's
// trs80-emulator, as a figure (none of its code).

#include "trs80_internal.h"

#include <string.h>

// ---- the keys

#define KEY(row, bit) ((uint8_t)((row) << 4 | (bit)))
#define LETTER(c) KEY(((c) - '@') / 8, ((c) - '@') % 8)
#define DIGIT(d) KEY(4 + (d) / 8, (d) % 8)
#define AT KEY(0, 0)
#define BRACKET_LEFT KEY(3, 3) // not on the keyboard, as the next four
#define BACKSLASH KEY(3, 4)
#define BRACKET_RIGHT KEY(3, 5)
#define CARET KEY(3, 6)
#define UNDERSCORE KEY(3, 7)
#define COLON KEY(5, 2)
#define SEMICOLON KEY(5, 3)
#define COMMA KEY(5, 4)
#define MINUS KEY(5, 5)
#define PERIOD KEY(5, 6)
#define SLASH KEY(5, 7)
#define ENTER KEY(6, 0)
#define CLEAR KEY(6, 1)
#define BREAK KEY(6, 2)
#define UP KEY(6, 3)
#define DOWN KEY(6, 4)
#define LEFT KEY(6, 5)
#define RIGHT KEY(6, 6)
#define SPACE KEY(6, 7)

#define ROW_7 7 // and the bits there:
#define LEFT_SHIFT 0x01
#define RIGHT_SHIFT 0x02
#define SHIFTS (LEFT_SHIFT | RIGHT_SHIFT)
#define CONTROL 0x04
#define CAPS KEY(7, 3)
#define F1 KEY(7, 4)
#define F2 KEY(7, 5)
#define F3 KEY(7, 6)

typedef enum { AS_IS, SHIFT_UP, SHIFT_DOWN } shift_t;

// What a USB key is, without and with Shift. at 0 with AS_IS: no key (@
// always has its Shift forced).
typedef struct {
	uint8_t at;
	uint8_t shift; // shift_t
} usb_key_t;

#define SAME(key) {{key, AS_IS}, {key, AS_IS}}
#define FIRST_USAGE 0x04
#define LAST_USAGE 0x63

static const usb_key_t keys[LAST_USAGE - FIRST_USAGE + 1][2] = {
#define U(usage) [(usage) - FIRST_USAGE]
	U(0x04) = SAME(LETTER('A')), U(0x05) = SAME(LETTER('B')), U(0x06) = SAME(LETTER('C')),
	U(0x07) = SAME(LETTER('D')), U(0x08) = SAME(LETTER('E')), U(0x09) = SAME(LETTER('F')),
	U(0x0a) = SAME(LETTER('G')), U(0x0b) = SAME(LETTER('H')), U(0x0c) = SAME(LETTER('I')),
	U(0x0d) = SAME(LETTER('J')), U(0x0e) = SAME(LETTER('K')), U(0x0f) = SAME(LETTER('L')),
	U(0x10) = SAME(LETTER('M')), U(0x11) = SAME(LETTER('N')), U(0x12) = SAME(LETTER('O')),
	U(0x13) = SAME(LETTER('P')), U(0x14) = SAME(LETTER('Q')), U(0x15) = SAME(LETTER('R')),
	U(0x16) = SAME(LETTER('S')), U(0x17) = SAME(LETTER('T')), U(0x18) = SAME(LETTER('U')),
	U(0x19) = SAME(LETTER('V')), U(0x1a) = SAME(LETTER('W')), U(0x1b) = SAME(LETTER('X')),
	U(0x1c) = SAME(LETTER('Y')), U(0x1d) = SAME(LETTER('Z')),
	U(0x1e) = {{DIGIT(1), SHIFT_UP}, {DIGIT(1), SHIFT_DOWN}},    // 1 !
	U(0x1f) = {{DIGIT(2), SHIFT_UP}, {AT, SHIFT_UP}},            // 2 @
	U(0x20) = {{DIGIT(3), SHIFT_UP}, {DIGIT(3), SHIFT_DOWN}},    // 3 #
	U(0x21) = {{DIGIT(4), SHIFT_UP}, {DIGIT(4), SHIFT_DOWN}},    // 4 $
	U(0x22) = {{DIGIT(5), SHIFT_UP}, {DIGIT(5), SHIFT_DOWN}},    // 5 %
	U(0x23) = {{DIGIT(6), SHIFT_UP}, {CARET, SHIFT_UP}},         // 6 ^
	U(0x24) = {{DIGIT(7), SHIFT_UP}, {DIGIT(6), SHIFT_DOWN}},    // 7 &
	U(0x25) = {{DIGIT(8), SHIFT_UP}, {COLON, SHIFT_DOWN}},       // 8 *
	U(0x26) = {{DIGIT(9), SHIFT_UP}, {DIGIT(8), SHIFT_DOWN}},    // 9 (
	U(0x27) = {{DIGIT(0), SHIFT_UP}, {DIGIT(9), SHIFT_DOWN}},    // 0 )
	U(0x28) = SAME(ENTER),
	U(0x29) = SAME(BREAK), // Esc
	U(0x2a) = SAME(LEFT),  // Backspace
	U(0x2b) = SAME(RIGHT), // Tab
	U(0x2c) = SAME(SPACE),
	U(0x2d) = {{MINUS, SHIFT_UP}, {UNDERSCORE, SHIFT_UP}},       // - _
	U(0x2e) = {{MINUS, SHIFT_DOWN}, {SEMICOLON, SHIFT_DOWN}},    // = +
	U(0x2f) = {{BRACKET_LEFT, SHIFT_UP}, {BRACKET_LEFT, SHIFT_DOWN}},   // [ {
	U(0x30) = {{BRACKET_RIGHT, SHIFT_UP}, {BRACKET_RIGHT, SHIFT_DOWN}}, // ] }
	U(0x31) = {{BACKSLASH, SHIFT_UP}, {BACKSLASH, SHIFT_DOWN}},  // \ |
	U(0x32) = {{BACKSLASH, SHIFT_UP}, {BACKSLASH, SHIFT_DOWN}},  // the same on other keyboards
	U(0x33) = {{SEMICOLON, SHIFT_UP}, {COLON, SHIFT_UP}},        // ; :
	U(0x34) = {{DIGIT(7), SHIFT_DOWN}, {DIGIT(2), SHIFT_DOWN}},  // ' "
	U(0x35) = {{AT, SHIFT_DOWN}, {CARET, SHIFT_DOWN}},           // ` ~
	U(0x36) = {{COMMA, SHIFT_UP}, {COMMA, SHIFT_DOWN}},          // , <
	U(0x37) = {{PERIOD, SHIFT_UP}, {PERIOD, SHIFT_DOWN}},        // . >
	U(0x38) = {{SLASH, SHIFT_UP}, {SLASH, SHIFT_DOWN}},          // / ?
	U(0x39) = SAME(CAPS),
	U(0x3a) = SAME(F1), U(0x3b) = SAME(F2), U(0x3c) = SAME(F3),
	U(0x4a) = SAME(CLEAR), // Home; Alt is CLEAR too (want_clear)
	U(0x4f) = SAME(RIGHT), U(0x50) = SAME(LEFT), U(0x51) = SAME(DOWN), U(0x52) = SAME(UP),
	// The keypad, whose digits have the Shift that is held: Shift+0 there is
	// the machine's own.
	U(0x53) = SAME(CLEAR), // Num Lock
	U(0x54) = {{SLASH, SHIFT_UP}, {SLASH, SHIFT_UP}},
	U(0x55) = {{COLON, SHIFT_DOWN}, {COLON, SHIFT_DOWN}},         // *
	U(0x56) = {{MINUS, SHIFT_UP}, {MINUS, SHIFT_UP}},
	U(0x57) = {{SEMICOLON, SHIFT_DOWN}, {SEMICOLON, SHIFT_DOWN}}, // +
	U(0x58) = SAME(ENTER),
	U(0x59) = SAME(DIGIT(1)), U(0x5a) = SAME(DIGIT(2)), U(0x5b) = SAME(DIGIT(3)),
	U(0x5c) = SAME(DIGIT(4)), U(0x5d) = SAME(DIGIT(5)), U(0x5e) = SAME(DIGIT(6)),
	U(0x5f) = SAME(DIGIT(7)), U(0x60) = SAME(DIGIT(8)), U(0x61) = SAME(DIGIT(9)),
	U(0x62) = SAME(DIGIT(0)), U(0x63) = SAME(PERIOD),
#undef U
};

// ---- the changes, and what the program has seen of them

// In the CPU's cycles after the program's first look at the row, as
// TRSDOS 2.8 looks again 38,000 and 70,000 later (Kesteloot).
#define PRESS_CYCLES 100000u
#define RELEASE_CYCLES 20000u
// Shift and Ctrl, which a driver may look at only with another key down:
// this long before and after that, seen or not.
#define MODIFIER_CYCLES 20000u
#define MODIFIERS (SHIFTS | CONTROL)
#define UNSEEN_TICKS 3 // timer interrupts until nobody is waited for

#define QUEUE 64 // a power of two

typedef struct {
	uint8_t row, value; // the row's new keys
	bool modifiers;     // only those
} change_t;

static struct {
	uint8_t rows[8]; // as the program sees them
	change_t queue[QUEUE];
	unsigned head, count;
	// The last change the program saw, or is to see:
	bool waiting;
	bool seen;      // since since_ns
	uint8_t row;
	uint64_t since_ns, since_cycles;
	uint32_t hold_cycles;
	unsigned ticks; // unseen so far
	bool looked;    // at any row, since the last tick
	// The keys as they are:
	uint8_t wanted[8];
	uint8_t held[LAST_USAGE + 1]; // what each USB key was pressed as, + 1
	uint8_t modifier_keys;        // the USB Shifts and Ctrls, as key_event_t's
	uint8_t force;                // shift_t, while the key below is down
	uint8_t force_usage;
} k;

void trs80_keyboard_init(void) {
	memset(&k, 0, sizeof k);
}

static void hold_from_now(void) {
	k.since_ns = trs80_time_ns();
	k.since_cycles = trs80_cycles();
}

// Long enough: the program's loops count cycles. At no set speed there are
// hardly any while it waits in HALT; then as long as at the slow speed.
static bool held(void) {
	return trs80_cycles() - k.since_cycles >= k.hold_cycles ||
		trs80_time_ns() - k.since_ns >= (uint64_t)k.hold_cycles * 1000000u / TRS80_SLOW_KHZ;
}

// The next change the program sees.
static void take(void) {
	const change_t c = k.queue[k.head];
	k.head = (k.head + 1) % QUEUE;
	--k.count;
	if (k.rows[c.row] == c.value) {
		return;
	}
	const bool press = c.value & ~k.rows[c.row];
	k.rows[c.row] = c.value;
	k.waiting = true;
	k.seen = c.modifiers;
	k.row = c.row;
	hold_from_now();
	k.hold_cycles = c.modifiers ? MODIFIER_CYCLES : press ? PRESS_CYCLES : RELEASE_CYCLES;
	k.ticks = 0;
}

static void advance(void) {
	for (;;) {
		if (k.waiting && (!k.seen || !held())) {
			return;
		}
		k.waiting = false;
		if (!k.count) {
			return;
		}
		take();
	}
}

uint8_t trs80_keyboard_read(uint8_t rows) {
	if (k.count || k.waiting) {
		advance();
		if (k.waiting && !k.seen && (rows >> k.row & 1)) {
			k.seen = true;
			hold_from_now();
		}
	}
	k.looked = true;
	uint8_t down = 0;
	for (unsigned row = 0; row < 8; ++row) {
		if (rows >> row & 1) {
			down |= k.rows[row];
		}
	}
	return down;
}

void trs80_keyboard_tick(void) {
	const bool looked = k.looked;
	k.looked = false;
	if (!k.waiting || k.seen || ++k.ticks < UNSEEN_TICKS) {
		return;
	}
	k.waiting = false;
	if (looked) {
		advance(); // it looks, but not at that row
		return;
	}
	while (k.count) { // it does not look: it will find the keys as they are
		take();
	}
	k.waiting = false;
}

// ---- the events

static void want(unsigned row, uint8_t value) {
	const uint8_t changed = k.wanted[row] ^ value;
	if (!changed) {
		return;
	}
	k.wanted[row] = value;
	const bool modifiers = row == ROW_7 && !(changed & (uint8_t)~MODIFIERS);
	if (k.count && modifiers) {
		// Shift down, then forced up for the key: the program need not see the
		// first.
		change_t *last = &k.queue[(k.head + k.count - 1) % QUEUE];
		if (last->modifiers) {
			last->value = value;
			return;
		}
	}
	if (k.count == QUEUE) { // nobody can have followed
		while (k.count) {
			take();
		}
		k.waiting = false;
	}
	k.queue[(k.head + k.count++) % QUEUE] = (change_t){(uint8_t)row, value, modifiers};
}

static void want_modifiers(void) {
	uint8_t v = k.wanted[ROW_7] & (uint8_t)~MODIFIERS;
	uint8_t shifts = (k.modifier_keys & 0x02 ? LEFT_SHIFT : 0) | (k.modifier_keys & 0x20 ? RIGHT_SHIFT : 0);
	if (k.force == SHIFT_UP) {
		shifts = 0;
	} else if (k.force == SHIFT_DOWN && !shifts) {
		shifts = LEFT_SHIFT;
	}
	v |= shifts;
	if (k.modifier_keys & HIDKEYS_MOD_CTRL) {
		v |= CONTROL;
	}
	want(ROW_7, v);
}

// CLEAR while Home, Num Lock or an Alt is down. Alt holds it as Ctrl holds
// CTRL: on keyboards with layers Home may be where no letter is, and
// programs take CLEAR with a key (TED's CLEAR+= leaves it).
static void want_clear(void) {
	const unsigned row = CLEAR >> 4;
	const uint8_t bit = (uint8_t)(1u << (CLEAR & 15));
	const bool down = (k.modifier_keys & HIDKEYS_MOD_ALT) || memchr(k.held, CLEAR + 1, sizeof k.held);
	want(row, down ? k.wanted[row] | bit : k.wanted[row] & (uint8_t)~bit);
}

static void press(uint8_t usage) {
	const usb_key_t *key = &keys[usage - FIRST_USAGE][k.modifier_keys & HIDKEYS_MOD_SHIFT ? 1 : 0];
	if (k.held[usage] || (key->at == 0 && key->shift == AS_IS)) {
		return;
	}
	k.held[usage] = (uint8_t)(key->at + 1);
	k.force = key->shift;
	k.force_usage = usage;
	want_modifiers();
	const unsigned row = key->at >> 4;
	want(row, k.wanted[row] | (uint8_t)(1u << (key->at & 15)));
}

static void release(uint8_t usage) {
	if (!k.held[usage]) {
		return;
	}
	const uint8_t held = k.held[usage], at = held - 1;
	k.held[usage] = 0;
	if (at == CLEAR) {
		want_clear(); // an Alt may hold it still
	} else if (!memchr(k.held, held, sizeof k.held)) { // no other key is the same here
		want(at >> 4, k.wanted[at >> 4] & (uint8_t)~(1u << (at & 15)));
	}
	if (k.force_usage == usage) {
		k.force = AS_IS;
		want_modifiers();
	}
}

void trs80_key(void *ctx, const key_event_t *ev) {
	(void)ctx;
	if (ev->usage >= HIDKEYS_LEFT_CTRL && ev->usage <= HIDKEYS_RIGHT_GUI) {
		const uint8_t bit = (uint8_t)(1u << (ev->usage - HIDKEYS_LEFT_CTRL));
		k.modifier_keys = ev->down ? k.modifier_keys | bit : k.modifier_keys & (uint8_t)~bit;
		want_modifiers();
		want_clear();
	} else if (ev->usage >= FIRST_USAGE && ev->usage <= LAST_USAGE) {
		if (ev->down) {
			press(ev->usage);
		} else {
			release(ev->usage);
		}
	}
}

void trs80_keyboard_keys(uint8_t rows[8]) {
	memcpy(rows, k.wanted, sizeof k.wanted);
}

void trs80_keyboard_clear(void) {
	trs80_keyboard_init();
}

void trs80_key_row(unsigned row, uint8_t down) {
	k.rows[row] = k.wanted[row] = down;
}
