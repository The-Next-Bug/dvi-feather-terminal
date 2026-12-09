#ifndef SYSTEM_H
#define SYSTEM_H

// The platform's start-up and services for every program (bd c0e.3): the
// bring-up order the hardware needs, done once in system_start, so a new
// program (apps/<name>) gets the clocks, the flash, the video, the RTC,
// the audio and the crash reports the way the terminal does.
//
// A program's main() is then:
//   system_start(&config, &start);   // the hardware, the saved settings
//   ...its own set-up, usbkbd_init(...), screen_init, video_start...
//   for (;;) { usbkbd_poll(); ...its work...; video_update(&screen); }
//
// Core 0's, from main() and the main loop.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "settings.h"

typedef struct {
	// The terminal UART (the board's BOARD_UART_*), at the saved line
	// (system_serial_apply): programs that talk on it. Without it the
	// pins are left alone.
	bool serial;
} system_config_t;

typedef struct {
	settings_t settings;         // as saved (defaults if no record is valid)
	size_t psram;                // the PSRAM's size (PSRAM_BANKS builds), 0: none
	const char *previous_crash;  // the report the last run ended with (crash.h), or NULL
} system_start_t;

// Bring the board up: the pins that must be set first (PSRAM select, USB
// VBUS, the WiFi modem's lines), the saved settings (read while the flash
// is still in its boot-time setup), video_init with the saved Display
// (clk_sys final from here), the PSRAM and the flash timed for it, the
// RTC, the audio (bell_init), the status LED and the crash reports
// (crash_init: before the USB host logs anything). The palette, the USB
// host and where crash reports show are the program's
// (system_show_palette, usbkbd_init, crash_set_display), as is
// video_start.
void system_start(const system_config_t *config, system_start_t *start);

// Show the palette of s's Colors and Palette settings (from the next
// frame; nothing if those did not change). From the main loop only: it
// may wait for a frame.
void system_show_palette(const settings_t *s);

// The terminal UART at s's line: rate, framing and flow control
// (settings_baud_rate, settings_flow: the WiFi modem's own when the Port
// is the modem). Only with config.serial.
void system_serial_apply(const settings_t *s);

// Save s in flash as the next settings record (the two sectors in turn);
// false if the write failed.
bool system_settings_store(const settings_t *s);

#endif
