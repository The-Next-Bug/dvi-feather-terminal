#ifndef STATUSLINE_H
#define STATUSLINE_H

// The status line as a widget (bd c0e.13): a program gives the fields its
// machine has, in order, some of them from here (the drives, the USB stick),
// the rest its own, and this lays them out, lights them, puts the clock at
// the right and draws the cells that changed. One per program. Portable and
// cold; core 0 only.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "datetime.h"
#include "screen.h"

// A field puts its texts with statusline_put, or nothing where it has none
// now: then its separator is left out too.
typedef void statusline_field_t(void);

// The USB stick, as usbmsc_status_t has it.
typedef struct {
	bool mounted;               // volume 1 is a stick
	unsigned waiting, unusable; // other sticks in: to take over, not usable
	bool activity;              // read or written since the last call
} statusline_usb_t;

typedef struct {
	screen_t *screen;
	uint8_t row;
	const char *between;  // the fields: "  ", " | "
	uint16_t refresh_ms;  // every field is asked again this often
	// The fields now, NULL after the last (none: a blank line); NULL: the row
	// is not the status line's, nothing is drawn.
	statusline_field_t *const *(*fields)(void);
	// NULL, or what the program has to measure: at each refresh_ms, before the
	// fields. They are asked between those too, when a light changes, so a
	// field never reads what a reading clears.
	void (*measure)(uint32_t now_ms);
	// NULL, or lights of the program's own as bits (any meaning): when they
	// change the line is drawn at once. Asked every STATUSLINE_POLL_MS.
	uint32_t (*lights)(uint32_t now_ms);
	void (*colors)(uint8_t *fg, uint8_t *bg); // NULL: the text's, reversed
	unsigned (*clock)(char text[DATETIME_CLOCK_MAX + 1]); // system_status_clock's; NULL: no clock
	void (*usb)(statusline_usb_t *usb);       // NULL: no sticks
} statusline_config_t;

#define STATUSLINE_POLL_MS 10   // lights and clock are looked at this often
#define STATUSLINE_LIGHT_MS 150 // a drive stays lit this long after an access

void statusline_init(const statusline_config_t *config); // kept

// Each main-loop pass while the row is the program's.
void statusline_poll(uint32_t now_ms);

// Something else drew over the row, or what a field shows changed: all of it
// is drawn at the next poll.
void statusline_redraw(void);

// For fields: text after what is there, lit (reversed) or not. A field's first
// one goes after the separator. Cut off at the clock.
void statusline_put(const char *text, bool lit);

// Fields. The drives by their names (drives_slot_t's label), "-" for one
// without a disk, each lit while it is read or written.
void statusline_drives(void);
// "USB" with a stick as volume 1, lit while it is read or written, "usb" with
// none usable; "+n" others waiting to take over, "?" one that could not be
// used. Nothing without a stick.
void statusline_usb(void);

#endif
