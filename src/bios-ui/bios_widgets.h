#ifndef BIOS_WIDGETS_H
#define BIOS_WIDGETS_H

// The platform's widgets (bd o62.1, o62.2; docs/ideas/bios-setup.md section
// 2): one for each piece of the board's hardware, which a firmware lists in
// its bios_config_t or leaves out, and never makes a copy of its own.

#include "bios.h"

// Main: the firmware running, its version and board (bios_board_t's
// firmware). Nothing to change.
extern const bios_widget_t bios_main_widget;

// Display (bd o62.2.1): the video mode (tried, then kept on a key), Colors,
// Palette, Blank after, Status line shown. The board's for every firmware:
// the settings store's DISPLAY section (machine_tag.h), its keys below.
// bios_display is the values in use; the firmware fills it at start (the
// store, bd o62.7).
typedef struct {
	uint8_t display;     // SETTINGS_DISPLAY_* (settings.h)
	uint8_t colors;      // PALETTE_HUE_*
	uint8_t palette;     // 1: mono
	uint8_t blank_after; // minutes; 0: never
	uint8_t status_line; // 1: shown; 0: hidden (the Diagnostics' debug wins over it)
} bios_display_t;
#define BIOS_DISPLAY_MODE 0x01
#define BIOS_DISPLAY_COLORS 0x02
#define BIOS_DISPLAY_PALETTE 0x03
#define BIOS_DISPLAY_BLANK 0x04
#define BIOS_DISPLAY_STATUS 0x05
extern bios_display_t bios_display;
void bios_display_defaults(bios_display_t *d);
extern const bios_widget_t bios_display_widget;

// Firmware, on the Exit tab: the update (fwflow.h) as a sub-pane. Shown
// where the board has one (bios_board_t's update).
extern const bios_widget_t bios_firmware_widget;

#endif
