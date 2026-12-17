#ifndef SYSTEM_H
#define SYSTEM_H

// The platform's start-up and services for every program (bd c0e.3): the
// bring-up order the hardware needs, done once in system_start, so a new
// program (apps/<name>) gets the clocks, the flash, the video, the crash
// reports and, if it asks, the RTC, the audio and the WiFi modem's lines,
// the way the terminal does.
//
// A program's main() is then:
//   system_start(&config, &start);   // the hardware, the saved settings
//   ...its own set-up, usbkbd_init(...), screen_init, video_start...
//   for (;;) {
//       usbkbd_poll(); ...its work...;
//       system_poll();               // the services every pass needs
//       video_update(&screen);
//   }
//
// Core 0's, from main() and the main loop.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "bios.h"
#include "ff.h"
#include "record.h"
#include "settings.h"
#include "settings_store.h"
#include "video_mode.h"

// A program's own settings (bd c0e.2), apart from the terminal's, which
// every program starts with: its pair of flash sectors (nvflash.h's
// NVFLASH_PAIR_*, not the terminal's) and its kind of record.
typedef struct {
	unsigned pair;
	record_kind_t kind;
	void *data; // the program's bytes, in RAM; only ever appended to
	uint8_t len;
} system_record_t;

typedef struct {
	// The program, for the USB log's header (its build, e.g. "dvi_terminal
	// v0.17.0 (abc1234)").
	const char *name;
	// The board's extras, for a program that uses them (the terminal:
	// its SET-UP has their settings). Each is the function below that
	// starts it, or NULL: a function, not a flag, so a program that leaves
	// one out does not link its code at all (the RTC chip's driver and
	// I2C, the audio engine and the AY, the UART's). Left out, or on a
	// board without the part, the part stays as the reset left it.
	void (*serial)(const settings_t *s); // system_serial
	void (*rtc)(void);                   // system_rtc
	void (*sound)(const settings_t *s);  // system_sound
	void (*modem)(void);                 // system_modem
	// The program's own settings, or NULL: system_start puts what is saved
	// in record->data, which it leaves alone where nothing is.
	const system_record_t *record;
	// The video mode to start in (a video_mode_t), or -1 for the Display
	// setting's; called once the records are read. NULL: Display's.
	int (*video_mode)(void);
	// The program's set-up (bios.h, bd o62.7.5), or NULL: its widgets'
	// values are read from the settings store (system_settings_slots,
	// bios_store_bind), and its saves go there. Those of the platform's
	// sections it has moved (bios_moved, bios_store.h's BIOS_MOVED_*) then
	// replace the old record's in start's settings.
	const bios_config_t *bios;
	unsigned bios_moved;
	// With the store empty but the old record there (the program's own
	// settings from before the move, bd o62.5.1): the moved sections' widgets
	// take its values (bios_store_from_settings), and this, if not NULL, gives
	// the program's own widgets theirs. So an upgrade keeps them, until the
	// first save puts them in the store. NULL: the store's defaults.
	void (*bios_from_record)(const settings_t *s);
	// With the store saved by a build from before the Line widget (no LINE
	// section in it: bios_store_bound_found) and bios_moved naming the line:
	// the Line widget takes the old record's line (bios_store_from_settings,
	// BIOS_MOVED_LINE), and this, if not NULL, gives the program's line rows
	// theirs (its use, its call's defaults). The rest stays as saved.
	void (*bios_line_from_record)(const settings_t *s);
} system_config_t;

typedef struct {
	settings_t settings;         // as saved (defaults if no record is valid)
	size_t psram;                // the PSRAM's size (PSRAM_BANKS builds), 0: none
	const char *previous_crash;  // the report the last run ended with (crash.h), or NULL
	bool bios_saved;             // config.bios: the store held a valid record (else its defaults)
	bool record_found;           // the old record held a valid record (settings: else the defaults)
} system_start_t;

// Bring the board up: the pins that must be set first (early_pins.h; the
// WiFi modem's lines with config.modem), the saved settings (read while
// the flash is still in its boot-time setup), video_init with the saved
// Display (clk_sys final from here), the PSRAM and the flash timed for
// it, the wall clock (the RTC chip with config.rtc), the audio with
// config.sound, the serial port with config.serial, the status LED and
// the crash reports
// (crash_init: before the USB host logs anything). The palette, the USB
// host and where crash reports show are the program's
// (system_show_palette, usbkbd_init, crash_set_display), as is
// video_start.
void system_start(const system_config_t *config, system_start_t *start);

// The video driver's mode for a SETTINGS_DISPLAY_*, and back.
video_mode_t system_display_mode(uint8_t display);
uint8_t system_display_setting(video_mode_t mode);

// The extras system_start starts when named in system_config_t, each at
// its place in the order (not to be called by themselves):
// system_serial: the terminal UART (the board's BOARD_UART_*) at s's line
// (system_serial_apply). system_rtc: the time from the board's RTC chip
// (rtc_init); without it the clock starts at rtc.h's default date.
// system_sound: the DAC by the Sound setting (audio_set_fitted,
// bell_init), with the Bell and Sound chip levels; without it bell_ring is
// silent. system_modem: the WiFi
// modem's control lines (modem_lines_init, WIFI_MODEM boards).
void system_serial(const settings_t *s);
void system_rtc(void);
void system_sound(const settings_t *s);
void system_modem(void);
// Whether system_sound started the audio (the program named it), and its
// levels and bell then (nothing without it; the audio engine is linked only
// through system_sound).
bool system_sound_started(void);
void system_sound_levels(uint8_t bell, uint8_t chip, uint8_t stereo, bool fitted);
void system_bell(void);

// Show the palette of s's Colors and Palette settings (from the next
// frame; nothing if those did not change). From the main loop only: it
// may wait for a frame.
void system_show_palette(const settings_t *s);

// The terminal UART at s's line: rate, framing and flow control
// (settings_baud_rate, settings_flow: the WiFi modem's own when the Port
// is the modem). Only after system_serial.
void system_serial_apply(const settings_t *s);

// Save s in flash as the next settings record (the two sectors in turn);
// false if the write failed.
bool system_settings_store(const settings_t *s);

// Save the record system_start was given, likewise.
bool system_record_store(void);

// The settings store's slots (settings_store.h, bd o62.7.2, o62.7.3): the
// record every firmware on the board shares, in NVFLASH_PAIR_SETTINGS; a 1 KB
// record each.
extern const settings_slots_t system_settings_slots;

// Erase every firmware's saved settings (bd o62.7.4): the shared store and
// the old records, every NVFLASH_PAIR_*. Every firmware then starts from its
// defaults. Restart afterwards: the settings in RAM are left as they are.
void system_settings_clear(void);

// ---- the main loop's services ----

// Once every main-loop pass: the hang check's heartbeat (crash.h), a USB
// stick plugged in or pulled (usbmsc_poll), the USB log written to the
// card, the status LED, and the screen blanked after the Blank after time
// (video_set_blank).
void system_poll(void);

// Blank the screen after ms without input (0, the default: never); from
// now, the screen shown again.
void system_set_blank_after(uint32_t ms);
// Input (a key): returns true if it only woke the screen, so the caller
// drops it rather than have it typed blind. Also from the USB stack's key
// callbacks.
bool system_wake(void);
// Not idle (a menu open): the blanking delay starts again.
void system_keep_lit(void);
bool system_blanked(void); // as system_poll last left it

// The USB log (usbkbd.h's events and TinyUSB's messages) appended to
// USBLOG.TXT on the card of fs every few seconds while on; off (the
// default), the text is dropped. mount: the log mounts fs itself when it
// is not mounted (once a minute at most); otherwise it waits for the
// program to mount it.
void system_set_usb_log(FATFS *fs, bool mount, bool on);
#endif
