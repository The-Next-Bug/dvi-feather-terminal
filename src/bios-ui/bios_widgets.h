#ifndef BIOS_WIDGETS_H
#define BIOS_WIDGETS_H

// The platform's widgets (bd o62.1, o62.2; docs/ideas/bios-setup.md section
// 2): one for each piece of the board's hardware, which a firmware lists in
// its bios_config_t or leaves out, and never makes a copy of its own.

#include "bios.h"

// Main: the firmware running, its version and board (bios_board_t's
// firmware). Nothing to change.
extern const bios_widget_t bios_main_widget;

// Display (bd o62.2.1): the video mode (applied, then kept on a key), Colors,
// Palette, Blank after, the Status line (shown, hidden, or a debug line where
// the board has one). The board's for every firmware: the settings store's
// DISPLAY section (machine_tag.h), its keys below. bios_display is the values
// in use; the firmware fills it at start (the store, bd o62.7).
typedef struct {
	uint8_t display;     // SETTINGS_DISPLAY_* (settings.h)
	uint8_t colors;      // PALETTE_HUE_*
	uint8_t palette;     // 1: mono
	uint8_t blank_after; // minutes; 0: never
	uint8_t status_line; // settings_t's: 1 shown; 0 hidden; SETTINGS_STATUS_DEBUG(_USB, _SERIAL) a debug line
} bios_display_t;
#define BIOS_DISPLAY_MODE 0x01
#define BIOS_DISPLAY_COLORS 0x02
#define BIOS_DISPLAY_PALETTE 0x03
#define BIOS_DISPLAY_BLANK 0x04
#define BIOS_DISPLAY_STATUS 0x05
extern bios_display_t bios_display;
void bios_display_defaults(bios_display_t *d);
extern const bios_widget_t bios_display_widget;

// Clock (bd o62.2.2), on the Clock & Sound tab: the Date and Time, set at
// once (the board's, never stored: Esc does not undo them), the chip keeping
// them, and the status line's clock, the board's for every firmware: the
// store's CLOCK section. Left out where the board keeps no time
// (bios_board_t's time). bios_time_widget is the Main tab's Date and Time.
typedef struct {
	uint8_t clock;   // SETTINGS_CLOCK_*: 24 h, 12 h, off
	uint8_t seconds; // 1: with the seconds
	uint8_t date;    // SETTINGS_DATE_*: the date before the time, or none
} bios_clock_t;
#define BIOS_CLOCK_CLOCK 0x01
#define BIOS_CLOCK_SECONDS 0x02
#define BIOS_CLOCK_DATE 0x03
extern bios_clock_t bios_clock;
void bios_clock_defaults(bios_clock_t *c);
extern const bios_widget_t bios_clock_widget;
extern const bios_widget_t bios_time_widget;

// Sound (bd o62.2.3), on the Clock & Sound tab: the bell's and the sound
// chip's levels, the DAC fitted, the chip's stereo, heard at once; the
// board's for every firmware: the store's SOUND section. Left out on a board
// without a DAC (bios_board_t's dac).
typedef struct {
	uint8_t bell;   // 0 (off) to SETTINGS_BELL_MAX
	uint8_t chip;   // the AY-3-8910's: 0 (off) to SETTINGS_SOUND_MAX
	uint8_t dac;    // 1: the board's DAC is fitted; 0: no sound at all
	uint8_t stereo; // SETTINGS_STEREO_*
} bios_sound_t;
#define BIOS_SOUND_BELL 0x01
#define BIOS_SOUND_CHIP 0x02
#define BIOS_SOUND_DAC 0x03
#define BIOS_SOUND_STEREO 0x04
extern bios_sound_t bios_sound;
void bios_sound_defaults(bios_sound_t *s);
extern const bios_widget_t bios_sound_widget;

// Diagnostics (bd o62.2.4), on its tab: the USB log; the board's for every
// firmware: the store's DIAG section.
typedef struct {
	uint8_t usb_log; // SETTINGS_USB_LOG_*
} bios_diag_t;
// 0x01 was the status line's debug, now Display's Status line: not used again.
#define BIOS_DIAG_USB_LOG 0x02
extern bios_diag_t bios_diag;
void bios_diag_defaults(bios_diag_t *g);
extern const bios_widget_t bios_diag_widget;

// Hardware (bd o62.2.5): the hardware found (bios_board_t's hardware rows,
// as hwlist.h's) in a sub-pane of the Diagnostics tab, read only; and
// bios_summary_widget, a few of them on the Main tab (CPU, flash, PSRAM, the
// card, the RTC, USB). Nothing stored.
extern const bios_widget_t bios_hardware_widget;
extern const bios_widget_t bios_summary_widget;

// Firmware, on the Exit tab: the update (fwflow.h) as a sub-pane. Shown
// where the board has one (bios_board_t's update).
extern const bios_widget_t bios_firmware_widget;

// Every platform widget, for a firmware's bios_config_t: list them all, so a
// widget added here comes to every firmware, and none drops another's section
// on save (a widget whose hardware is missing is left out of the screen, its
// values still kept). The Storage widget (src/ui/w_storage.h) and the
// machine's own come after.
#define BIOS_PLATFORM_WIDGETS \
	&bios_main_widget, &bios_time_widget, &bios_summary_widget, &bios_display_widget, &bios_clock_widget, \
	&bios_sound_widget, &bios_diag_widget, &bios_hardware_widget, &bios_firmware_widget

#endif
