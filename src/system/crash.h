#ifndef CRASH_H
#define CRASH_H

// Core 0's crash and hang reports (bd xv0; in dvt_system since bd
// c0e.3.2): panics, hard faults and a main loop that stopped are shown on
// a screen row the program names, kept across the reboot they end in,
// and put in the USB log (usbkbd.h) at the next start. All in SRAM.

#include <stdbool.h>
#include <stdint.h>

#include "screen.h"

// system_start calls it, before the USB host logs anything: returns the
// report a crash's reboot kept (NULL if none), also put in the USB log
// with the log text it kept, and starts the hang check.
const char *crash_init(void);

// Where reports are drawn: a row of screen (its status line), in fg on bg,
// and shown at once (video_update). Again when the colors change. Until
// called, or while screen has no columns yet, reports are only kept.
void crash_set_display(screen_t *screen, unsigned row, uint8_t fg, uint8_t bg);

// Core 0 is not stuck: every loop core 0 waits in calls it (system_poll
// does), as do long jobs (writing a big disk image) between their steps.
void crash_heartbeat(void);

// A hang report covered the display row and things move again: the
// program redraws the row (true once per report).
bool crash_redraw_status(void);

#endif
