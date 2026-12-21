#ifndef HIDMOUSE_H
#define HIDMOUSE_H

// USB HID mouse reports to mouse events: the mouse's one interface (bd
// c0e.11), as hidkeys.h is the keyboard's. Portable C (no pico-sdk, no
// TinyUSB), host-tested; usbmouse.c runs one decoder per mouse and hands
// every event to a single callback.
//
// A mouse's reports are laid out by its report descriptor, which
// hidmouse_parse reads: up to eight buttons (trackballs often have four),
// X and Y of up to 16 bits, the wheel and the horizontal wheel (AC Pan).
// A mouse whose descriptor cannot be read (too large for the USB host's
// buffer, or nothing a mouse would have) is read in boot protocol
// (hidmouse_boot): three buttons, two more most mice put in the bits
// beside them, 8-bit X and Y, and the wheel many send in a fourth byte.
//
// Every report that moves, scrolls or changes a button is one event, with
// every button's state after it: nothing is merged, so a click between a
// consumer's polls is never lost. A consumer that sends the motion on in
// packets of its own (a PS/2 or Mac mouse of a guest machine) adds the
// deltas up while the buttons stay as they are, and starts a new packet
// when they change.

#include <stdbool.h>
#include <stdint.h>

#define HIDMOUSE_BUTTONS 8

// Buttons (mouse_event_t.buttons), by the HID button page's numbers.
#define HIDMOUSE_LEFT 0x01   // button 1
#define HIDMOUSE_RIGHT 0x02  // button 2
#define HIDMOUSE_MIDDLE 0x04 // button 3
#define HIDMOUSE_BACK 0x08   // button 4
#define HIDMOUSE_FORWARD 0x10 // button 5

typedef struct {
	int16_t dx, dy;   // the motion: right and down are positive
	int8_t wheel;     // away from the user is positive
	int8_t pan;       // right is positive
	uint8_t buttons;  // held after this report: bit n is button n + 1
	uint8_t changed;  // the buttons this report changed
	uint32_t time_ms; // when the report came
} mouse_event_t;

typedef void (*mouse_event_fn)(void *ctx, const mouse_event_t *ev);

// Where a field is in a report, in bits after the report ID; size 0: the
// mouse has none.
typedef struct {
	uint16_t offset;
	uint8_t size;
	bool is_signed;
} hidmouse_field_t;

typedef struct {
	uint8_t report_id; // 0: the mouse's reports have no ID byte
	uint8_t buttons;   // how many, from button 1 (one bit each)
	uint16_t button_offset;
	hidmouse_field_t x, y, wheel, pan;
} hidmouse_layout_t;

// One mouse: its layout and the buttons its last report held.
typedef struct {
	hidmouse_layout_t layout;
	uint8_t buttons;
} hidmouse_t;

// The layout of the mouse's input reports from its report descriptor (the
// first application collection that is a mouse or a pointer, the report
// with its X and Y). False if there is none, or its X and Y are absolute (a
// tablet's or a KVM's pointer, not handled): then *layout is left as it was.
bool hidmouse_parse(hidmouse_layout_t *layout, const uint8_t *desc, uint16_t len);

// The boot protocol's layout: buttons 1-5 in the first byte, X and Y in the
// next, the wheel in a fourth if the report has one.
void hidmouse_boot(hidmouse_layout_t *layout);

// Nothing held, reports laid out as layout says.
void hidmouse_init(hidmouse_t *m, const hidmouse_layout_t *layout);

// A report as it came (with its ID byte, if the layout has one) at now_ms:
// one event if it moves, scrolls or changes a button, else none (nor for
// another report ID's). Fields past the end of a short report read as 0.
void hidmouse_report(hidmouse_t *m, const uint8_t *report, uint16_t len, uint32_t now_ms, mouse_event_fn fn,
	void *ctx);

// The mouse has gone: an event releasing every button it still held.
void hidmouse_release(hidmouse_t *m, uint32_t now_ms, mouse_event_fn fn, void *ctx);

#endif
