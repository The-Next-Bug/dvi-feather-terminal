#include <string.h>

#include "hidkeys.h"
#include "test.h"
#include "vtkeys.h"

// The old keyboard.c's tests (test_keyboard.c), the reports now going
// through the key event decoder (hidkeys.c) into the encoder: the bytes
// must be the same.

#define LCTRL 0x01
#define LSHIFT 0x02
#define LALT 0x04
#define RSHIFT 0x20

static vtkeys_t k;
static hidkeys_t h;
static vtkeys_modes_t modes;
static bool leds_changed;
static char out[256];
static uint32_t now;

static void on_output(void *ctx, const uint8_t *data, size_t len) {
	(void)ctx;
	size_t room = sizeof out - strlen(out) - 1;
	strncat(out, (const char *)data, len < room ? len : room);
}

static void setup(void) {
	vtkeys_init(&k, on_output, NULL);
	hidkeys_init(&h);
	memset(&modes, 0, sizeof modes);
	out[0] = 0;
	now = 1000;
}

static void on_event(void *ctx, const key_event_t *ev) {
	(void)ctx;
	if (vtkeys_key(&k, ev, &modes)) {
		leds_changed = true;
	}
}

// A whole report through the decoder; true if the LEDs changed.
static bool raw_report(const uint8_t r[8]) {
	leds_changed = false;
	hidkeys_report(&h, r, now, on_event, NULL);
	return leds_changed;
}

// Send a report with up to two keys down.
static bool report(uint8_t modifiers, uint8_t key1, uint8_t key2) {
	uint8_t r[8] = {modifiers, 0, key1, key2, 0, 0, 0, 0};
	return raw_report(r);
}

// Press and release one key; return what it sent.
static const char *tap(uint8_t modifiers, uint8_t key) {
	out[0] = 0;
	report(modifiers, key, 0);
	report(modifiers, 0, 0);
	return out;
}

static void test_letters_and_shift(void) {
	setup();
	CHECK(!strcmp(tap(0, 0x04), "a"));
	CHECK(!strcmp(tap(LSHIFT, 0x04), "A"));
	CHECK(!strcmp(tap(RSHIFT, 0x1d), "Z"));
	CHECK(!strcmp(tap(0, 0x1e), "1"));
	CHECK(!strcmp(tap(LSHIFT, 0x1f), "@"));
	CHECK(!strcmp(tap(0, 0x2c), " "));
	CHECK(!strcmp(tap(LSHIFT, 0x38), "?"));
	CHECK(!strcmp(tap(LSHIFT, 0x34), "\""));
	CHECK(!strcmp(tap(0, 0x31), "\\"));
	CHECK(!strcmp(tap(LSHIFT, 0x35), "~"));
}

static void test_caps_lock(void) {
	setup();
	out[0] = 0;
	CHECK(report(0, 0x39, 0)); // LEDs change
	CHECK(!report(0, 0, 0));
	CHECK_EQ(vtkeys_leds(&k), HIDKEYS_LED_NUM_LOCK | HIDKEYS_LED_CAPS_LOCK);
	CHECK(!strcmp(out, ""));
	CHECK(!strcmp(tap(0, 0x04), "A"));
	CHECK(!strcmp(tap(LSHIFT, 0x04), "a"));
	CHECK(!strcmp(tap(0, 0x1e), "1")); // letters only
	report(0, 0x39, 0);
	report(0, 0, 0);
	CHECK_EQ(vtkeys_leds(&k), HIDKEYS_LED_NUM_LOCK);
	CHECK(!strcmp(tap(0, 0x04), "a"));
}

static void test_control_and_alt(void) {
	setup();
	CHECK(!strcmp(tap(LCTRL, 0x06), "\x03"));       // ^C
	CHECK(!strcmp(tap(LCTRL | LSHIFT, 0x06), "\x03"));
	CHECK(!strcmp(tap(LCTRL, 0x2f), "\x1b"));       // ^[
	CHECK_EQ(tap(LCTRL, 0x2c)[0], 0);              // ^space: NUL (not visible to strcmp)
	CHECK(!strcmp(tap(LCTRL, 0x23), "\x1e"));       // ^6
	CHECK(!strcmp(tap(LCTRL, 0x2d), "\x1f"));       // ^-
	CHECK(!strcmp(tap(LALT, 0x04), "\x1b" "a"));
	CHECK(!strcmp(tap(LALT | LCTRL, 0x04), "\x1b\x01"));
}

static void test_basic_controls(void) {
	setup();
	CHECK(!strcmp(tap(0, 0x28), "\r"));
	CHECK(!strcmp(tap(0, 0x29), "\x1b"));
	CHECK(!strcmp(tap(0, 0x2a), "\x7f"));
	CHECK(!strcmp(tap(LCTRL, 0x2a), "\b"));
	modes.backspace_bs = true; // DECBKM: the other way round
	CHECK(!strcmp(tap(0, 0x2a), "\b"));
	CHECK(!strcmp(tap(LCTRL, 0x2a), "\x7f"));
	modes.backspace_bs = false;
	CHECK(!strcmp(tap(0, 0x2b), "\t"));
	CHECK(!strcmp(tap(LSHIFT, 0x2b), "\t")); // as a VT100's
	modes.backtab = true; // the set-up screens' (bd o62.1)
	CHECK(!strcmp(tap(LSHIFT, 0x2b), "\x1b[Z"));
	CHECK(!strcmp(tap(0, 0x2b), "\t"));
	modes.backtab = false;
	modes.newline_mode = true;
	CHECK(!strcmp(tap(0, 0x28), "\r\n"));
	CHECK(!strcmp(tap(0, 0x58), "\r\n"));
}

static void test_cursor_keys(void) {
	setup();
	CHECK(!strcmp(tap(0, 0x52), "\x1b[A"));
	CHECK(!strcmp(tap(0, 0x51), "\x1b[B"));
	CHECK(!strcmp(tap(0, 0x4f), "\x1b[C"));
	CHECK(!strcmp(tap(0, 0x50), "\x1b[D"));
	CHECK(!strcmp(tap(0, 0x4a), "\x1b[H"));
	modes.cursor_keys_app = true;
	CHECK(!strcmp(tap(0, 0x52), "\x1bOA"));
	CHECK(!strcmp(tap(0, 0x50), "\x1bOD"));
	CHECK(!strcmp(tap(0, 0x4d), "\x1bOF"));
}

static void test_function_and_editing_keys(void) {
	setup();
	CHECK(!strcmp(tap(0, 0x3a), "\x1bOP"));
	CHECK(!strcmp(tap(0, 0x3d), "\x1bOS"));
	CHECK(!strcmp(tap(0, 0x3e), "\x1b[15~"));
	CHECK(!strcmp(tap(0, 0x44), "\x1b[23~"));
	CHECK(!strcmp(tap(0, 0x45), "")); // F12 is SET-UP
	CHECK(!strcmp(tap(0, 0x49), "\x1b[2~"));
	CHECK(!strcmp(tap(0, 0x4c), "\x1b[3~"));
	CHECK(!strcmp(tap(0, 0x4b), "\x1b[5~"));
	CHECK(!strcmp(tap(0, 0x4e), "\x1b[6~"));
	CHECK(!strcmp(tap(0, 0x46), ""));  // Print Screen: nothing
	CHECK(!strcmp(tap(0, 0xe0), ""));  // a modifier usage in a key slot
}

static void test_keypad(void) {
	setup();
	CHECK(!strcmp(tap(0, 0x59), "1"));
	CHECK(!strcmp(tap(0, 0x62), "0"));
	CHECK(!strcmp(tap(0, 0x63), "."));
	CHECK(!strcmp(tap(0, 0x56), "-"));
	CHECK(!strcmp(tap(0, 0x57), "+"));
	CHECK(!strcmp(tap(0, 0x58), "\r"));

	modes.keypad_app = true;
	CHECK(!strcmp(tap(0, 0x59), "\x1bOq"));
	CHECK(!strcmp(tap(0, 0x62), "\x1bOp"));
	CHECK(!strcmp(tap(0, 0x63), "\x1bOn"));
	CHECK(!strcmp(tap(0, 0x56), "\x1bOm"));
	CHECK(!strcmp(tap(0, 0x57), "\x1bOl"));
	CHECK(!strcmp(tap(0, 0x58), "\x1bOM"));

	// Num Lock off: the keypad is the editing keys, and 5 does nothing.
	report(0, 0x53, 0);
	report(0, 0, 0);
	CHECK_EQ(vtkeys_leds(&k), 0);
	CHECK(!strcmp(tap(0, 0x60), "\x1b[A")); // keypad 8
	CHECK(!strcmp(tap(0, 0x5d), ""));       // keypad 5
	CHECK(!strcmp(tap(0, 0x63), "\x1b[3~"));
}

// VT52 mode: cursor and PF keys ESC x, the alternate keypad ESC ? x.
static void test_vt52_keys(void) {
	setup();
	modes.vt52 = true;
	CHECK(!strcmp(tap(0, 0x52), "\x1b" "A"));
	CHECK(!strcmp(tap(0, 0x51), "\x1b" "B"));
	CHECK(!strcmp(tap(0, 0x4f), "\x1b" "C"));
	CHECK(!strcmp(tap(0, 0x50), "\x1b" "D"));
	modes.cursor_keys_app = true; // DECCKM does not apply
	CHECK(!strcmp(tap(0, 0x52), "\x1b" "A"));
	CHECK(!strcmp(tap(0, 0x3a), "\x1bP"));
	CHECK(!strcmp(tap(0, 0x3d), "\x1bS"));
	// Keys a VT52 does not have: nothing.
	CHECK(!strcmp(tap(0, 0x4a), "")); // Home
	CHECK(!strcmp(tap(0, 0x4d), "")); // End
	CHECK(!strcmp(tap(0, 0x49), "")); // Insert
	CHECK(!strcmp(tap(0, 0x4c), "")); // Delete
	CHECK(!strcmp(tap(0, 0x4b), "")); // Page Up
	CHECK(!strcmp(tap(0, 0x4e), "")); // Page Down
	CHECK(!strcmp(tap(0, 0x3e), "")); // F5
	CHECK(!strcmp(tap(0, 0x44), "")); // F11
	CHECK(!strcmp(tap(0, 0x59), "1"));
	modes.keypad_app = true;
	CHECK(!strcmp(tap(0, 0x59), "\x1b?q"));
	CHECK(!strcmp(tap(0, 0x63), "\x1b?n"));
	CHECK(!strcmp(tap(0, 0x58), "\x1b?M"));
	report(0, 0x53, 0); // Num Lock off: keypad 8 is up, keypad 7 (Home) nothing
	report(0, 0, 0);
	CHECK(!strcmp(tap(0, 0x60), "\x1b" "A"));
	CHECK(!strcmp(tap(0, 0x5f), ""));
}

// ADM-3A: the cursor keys are the controls that move its cursor.
static void test_adm3a_keys(void) {
	setup();
	modes.adm3a = true;
	CHECK(!strcmp(tap(0, 0x52), "\x0b"));
	CHECK(!strcmp(tap(0, 0x51), "\n"));
	CHECK(!strcmp(tap(0, 0x4f), "\x0c"));
	CHECK(!strcmp(tap(0, 0x50), "\x08"));
	CHECK(!strcmp(tap(0, 0x4a), "\x1e")); // Home
	CHECK(!strcmp(tap(0, 0x4d), ""));     // End
	CHECK(!strcmp(tap(0, 0x4c), ""));     // Delete
	CHECK(!strcmp(tap(0, 0x3a), ""));     // F1
	CHECK(!strcmp(tap(0, 0x3e), ""));     // F5
	CHECK(!strcmp(tap(0, 0x59), "1"));    // keypad
	CHECK(!strcmp(tap(0, 0x58), "\r"));
	CHECK(!strcmp(tap(0, 0x2a), "\x7f")); // Backspace as set
	report(0, 0x53, 0); // Num Lock off: keypad 8 is up
	report(0, 0, 0);
	CHECK(!strcmp(tap(0, 0x60), "\x0b"));
}

static void test_held_keys_and_rollover(void) {
	setup();
	out[0] = 0;
	report(0, 0x04, 0);
	report(0, 0x04, 0x05); // a still held, b pressed
	report(0, 0, 0x05);
	CHECK(!strcmp(out, "ab"));

	// ErrorRollOver: ignored, so the held key is not pressed again after it.
	out[0] = 0;
	uint8_t rollover[8] = {0, 0, 1, 1, 1, 1, 1, 1};
	raw_report(rollover);
	report(0, 0, 0x05);
	CHECK(!strcmp(out, ""));
}

static void test_repeat(void) {
	setup();
	out[0] = 0;
	report(0, 0x04, 0);
	now += VTKEYS_REPEAT_DELAY_MS - 1;
	vtkeys_tick(&k, &modes, now);
	CHECK(!strcmp(out, "a"));
	now += 1;
	vtkeys_tick(&k, &modes, now);
	CHECK(!strcmp(out, "aa"));
	now += VTKEYS_REPEAT_INTERVAL_MS;
	vtkeys_tick(&k, &modes, now);
	CHECK(!strcmp(out, "aaa"));
	// Late: one repeat, not a burst.
	now += 10 * VTKEYS_REPEAT_INTERVAL_MS;
	vtkeys_tick(&k, &modes, now);
	vtkeys_tick(&k, &modes, now);
	CHECK(!strcmp(out, "aaaa"));

	// Shift pressed while held: the repeat follows it.
	report(LSHIFT, 0x04, 0);
	now += VTKEYS_REPEAT_INTERVAL_MS;
	vtkeys_tick(&k, &modes, now);
	CHECK(!strcmp(out, "aaaaA"));

	// The last key pressed repeats; releasing it stops the repeat.
	out[0] = 0;
	report(0, 0x04, 0x05);
	now += VTKEYS_REPEAT_DELAY_MS;
	vtkeys_tick(&k, &modes, now);
	CHECK(!strcmp(out, "bb"));
	report(0, 0x04, 0);
	now += VTKEYS_REPEAT_DELAY_MS;
	vtkeys_tick(&k, &modes, now);
	CHECK(!strcmp(out, "bb"));

	// Unplugged while held.
	out[0] = 0;
	report(0, 0x06, 0);
	hidkeys_release(&h, now, on_event, NULL);
	now += VTKEYS_REPEAT_DELAY_MS;
	vtkeys_tick(&k, &modes, now);
	CHECK(!strcmp(out, "c"));

	// Lock keys do not repeat.
	out[0] = 0;
	report(0, 0, 0);
	report(0, 0x39, 0);
	now += 2 * VTKEYS_REPEAT_DELAY_MS;
	vtkeys_tick(&k, &modes, now);
	CHECK(!strcmp(out, ""));
	CHECK_EQ(vtkeys_leds(&k), HIDKEYS_LED_NUM_LOCK | HIDKEYS_LED_CAPS_LOCK);
}

static int setup_presses;

static void on_setup(void *ctx) {
	(void)ctx;
	++setup_presses;
}

// F12 and Pause are the SET-UP key: they send nothing and do not repeat.
static void test_setup_key(void) {
	setup();
	CHECK(!strcmp(tap(0, 0x45), "")); // no callback set: nothing happens
	vtkeys_set_setup_key(&k, on_setup);
	setup_presses = 0;
	for (uint8_t key = 0x45; key <= 0x48; key += 3) { // F12, Pause
		report(0, key, 0);
		now += VTKEYS_REPEAT_DELAY_MS + 10 * VTKEYS_REPEAT_INTERVAL_MS;
		vtkeys_tick(&k, &modes, now);
		report(0, 0, 0);
	}
	CHECK_EQ(setup_presses, 2);
	CHECK(!strcmp(out, ""));
}

static int reset_presses;

static void on_reset(void *ctx) {
	(void)ctx;
	++reset_presses;
}

// F11 sends ESC [ 2 3 ~ until it is made the reset key; then it calls that
// instead, once per press (no repeat).
static void test_reset_key(void) {
	setup();
	CHECK(!strcmp(tap(0, 0x44), "\x1b[23~"));
	vtkeys_set_reset_key(&k, on_reset);
	reset_presses = 0;
	out[0] = '\0';
	report(0, 0x44, 0);
	now += VTKEYS_REPEAT_DELAY_MS + 10 * VTKEYS_REPEAT_INTERVAL_MS;
	vtkeys_tick(&k, &modes, now);
	report(0, 0, 0);
	CHECK_EQ(reset_presses, 1);
	CHECK(!strcmp(out, ""));
	vtkeys_set_reset_key(&k, NULL);
	CHECK(!strcmp(tap(0, 0x44), "\x1b[23~"));
}

// Events fed straight in: a modifier sends nothing and leaves the repeat
// running, with the new modifiers; lock keys change the LEDs on the down
// only; ups send nothing.
static void test_events(void) {
	setup();
	key_event_t ev = {.usage = 0x04, .down = true, .time_ms = now};
	CHECK(!vtkeys_key(&k, &ev, &modes));
	CHECK(!strcmp(out, "a"));
	ev = (key_event_t){.usage = 0xe1, .down = true, .modifiers = LSHIFT, .time_ms = now};
	CHECK(!vtkeys_key(&k, &ev, &modes));
	CHECK(!strcmp(out, "a"));
	now += VTKEYS_REPEAT_DELAY_MS;
	vtkeys_tick(&k, &modes, now);
	CHECK(!strcmp(out, "aA"));
	ev = (key_event_t){.usage = 0xe1, .down = false, .time_ms = now};
	vtkeys_key(&k, &ev, &modes);
	now += VTKEYS_REPEAT_INTERVAL_MS;
	vtkeys_tick(&k, &modes, now);
	CHECK(!strcmp(out, "aAa"));
	ev = (key_event_t){.usage = 0x04, .down = false, .time_ms = now};
	CHECK(!vtkeys_key(&k, &ev, &modes));
	now += VTKEYS_REPEAT_DELAY_MS;
	vtkeys_tick(&k, &modes, now);
	CHECK(!strcmp(out, "aAa"));

	ev = (key_event_t){.usage = 0x39, .down = true, .time_ms = now};
	CHECK(vtkeys_key(&k, &ev, &modes));
	ev.down = false;
	CHECK(!vtkeys_key(&k, &ev, &modes));
	CHECK_EQ(vtkeys_leds(&k), HIDKEYS_LED_NUM_LOCK | HIDKEYS_LED_CAPS_LOCK);
	CHECK(!strcmp(out, "aAa"));
}

// Two keyboards, each with its own decoder: the last key pressed on
// either repeats, and its release stops the repeat.
static void test_two_keyboards(void) {
	setup();
	hidkeys_t h2;
	hidkeys_init(&h2);
	out[0] = 0;
	report(0, 0x04, 0);                      // a on the first
	uint8_t b[8] = {0, 0, 0x05, 0, 0, 0, 0, 0};
	hidkeys_report(&h2, b, now, on_event, NULL); // b on the second
	report(0, 0x04, 0);                      // the first again: a still held, nothing new
	now += VTKEYS_REPEAT_DELAY_MS;
	vtkeys_tick(&k, &modes, now);
	CHECK(!strcmp(out, "abb"));
	uint8_t none[8] = {0};
	hidkeys_report(&h2, none, now, on_event, NULL);
	now += VTKEYS_REPEAT_DELAY_MS;
	vtkeys_tick(&k, &modes, now);
	CHECK(!strcmp(out, "abb"));
	report(0, 0, 0);
}

int main(void) {
	RUN(test_events);
	RUN(test_two_keyboards);
	RUN(test_letters_and_shift);
	RUN(test_setup_key);
	RUN(test_reset_key);
	RUN(test_caps_lock);
	RUN(test_control_and_alt);
	RUN(test_basic_controls);
	RUN(test_cursor_keys);
	RUN(test_function_and_editing_keys);
	RUN(test_keypad);
	RUN(test_vt52_keys);
	RUN(test_adm3a_keys);
	RUN(test_held_keys_and_rollover);
	RUN(test_repeat);
	return tests_done();
}
