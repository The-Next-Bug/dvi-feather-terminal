#ifndef HIDKEYS_H
#define HIDKEYS_H

// USB HID boot keyboard reports to key events: the keyboard's one
// interface (bd c0e.6). Portable C (no pico-sdk, no TinyUSB),
// host-tested; usbkbd.c runs one decoder per keyboard and hands every
// event to a single callback. What a key means is the consumer's business:
// the terminal's VT100 encoding (src/term/vtkeys.c) or a guest machine's
// keyboard (a TRS-80's matrix, a PC's scan codes).
//
// An event is one key going down or up, named by its HID usage (USB HID
// Usage Tables, page 07h: 04h 'a' .. 65h, keypad, F13-F24, ...). The eight
// modifier bits of the report are keys too, usages E0h-E7h (left Ctrl,
// Shift, Alt, GUI, then the right ones), with events of their own. Each
// event also carries the modifier bits as they stand after it and the
// report's time. Lock keys are plain keys (their state is the consumer's),
// and nothing repeats: a held key is one down, then one up.

#include <stdbool.h>
#include <stdint.h>

#define HIDKEYS_REPORT_KEYS 6

// Usages a consumer often needs.
#define HIDKEYS_ERROR_ROLLOVER 0x01 // in every key slot: too many keys down
#define HIDKEYS_FIRST_KEY 0x04      // usages below it in a key slot are not keys
#define HIDKEYS_LEFT_CTRL 0xe0      // the modifier keys: 0xe0 + bit number
#define HIDKEYS_RIGHT_GUI 0xe7

// Boot report modifier bits (the byte, and key_event_t.modifiers).
#define HIDKEYS_MOD_CTRL 0x11  // left, right
#define HIDKEYS_MOD_SHIFT 0x22
#define HIDKEYS_MOD_ALT 0x44
#define HIDKEYS_MOD_GUI 0x88

// Boot protocol output report bits (the lock LEDs).
#define HIDKEYS_LED_NUM_LOCK 0x01
#define HIDKEYS_LED_CAPS_LOCK 0x02
#define HIDKEYS_LED_SCROLL_LOCK 0x04

typedef struct {
	uint8_t usage;     // page 07h
	bool down;         // false: up
	uint8_t modifiers; // the modifier bits after this event
	uint32_t time_ms;  // when the report came
} key_event_t;

typedef void (*key_event_fn)(void *ctx, const key_event_t *ev);

// One keyboard's last report: what is held.
typedef struct {
	uint8_t modifiers;
	uint8_t keys[HIDKEYS_REPORT_KEYS];
} hidkeys_t;

// Nothing held.
void hidkeys_init(hidkeys_t *h);

// An 8-byte boot report (modifiers, reserved, 6 key codes) received at
// now_ms: an event for every change since the last, in this order:
// modifiers (bit 0 first; so a key pressed together with Shift comes
// after Shift's down), keys released, keys pressed (in slot order). A
// report with ErrorRollOver leaves everything as it was. Usages below
// HIDKEYS_FIRST_KEY and modifier usages in key slots are ignored.
void hidkeys_report(hidkeys_t *h, const uint8_t report[8], uint32_t now_ms, key_event_fn fn, void *ctx);

// The keyboard has gone (unplugged, the USB host restarted): an up for
// every key and modifier still held, then nothing is.
void hidkeys_release(hidkeys_t *h, uint32_t now_ms, key_event_fn fn, void *ctx);

#endif
