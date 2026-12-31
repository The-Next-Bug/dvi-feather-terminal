#ifndef STATUSFIELDS_H
#define STATUSFIELDS_H

// The board's part of the status line (src/ui/statusline.h, bd c0e.13), for
// every program: the USB stick, and the debug choice's figures as a field.
// Its clock is system_status_clock (bios_board.h).

#include "statusline.h"

// statusline_config_t's usb.
void system_status_usb(statusline_usb_t *usb);

// Core 1's lines since the last call, for system_status_video: for
// statusline_config_t's measure. late: lines late for another reason (a
// stage's), added to those core 1 did not compose in time.
void system_status_measure(unsigned long late);

// The figures as a field, "core 1 45%  late 0  stack 1234/2048": the longest
// line's share of a line's time, the lines not ready in time, how much of
// core 0's stack was ever used.
void system_status_video(void);

// The WiFi modem starting, or its firmware's write and how far it is; nothing
// else. First on the line, or the clock could cut it.
void system_status_modem(void);

#endif
