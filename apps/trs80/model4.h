#ifndef MODEL4_H
#define MODEL4_H

// The TRS-80 Model 4 (src/trs80) as a machine in the platform's shell (bd
// k3o.6): its ROM, which the user puts on the card, its directory there and
// the disks in it (bd k3o.8), its reset and cold boot, and its settings (bd
// k3o.13).
//
// Portable C; main.c is the board's side, test/harness the host's.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "drives.h"
#include "settings.h"
#include "shell.h"
#include "trs80.h"

extern const drives_config_t model4_disks;   // for drives_init
extern const shell_machine_t model4_machine; // for shell_config_t
extern const shell_page_t model4_keys_page;  // its keyboard (model4_keys.c), for shell_config_t

// The settings, a byte each, as kept in flash: append only, as the values,
// none of which may be 0xff (nothing saved).
enum {
	MODEL4_DISPLAY, // SETTINGS_DISPLAY_*, but not 720x400: too low for 80x24
	MODEL4_STRETCH, // 1: the picture fills the output (trs80_picture.h)
	MODEL4_COLORS,  // PALETTE_HUE_*: the text's
	MODEL4_STATUS,  // the status line: 1 shown, 0 not, SETTINGS_STATUS_DEBUG with the timing
	MODEL4_SPEED,   // MHz, MODEL4_SPEED_*
	MODEL4_BLANK,   // minutes without a key, 0: never
	MODEL4_SERIAL,  // what the board's serial line is, MODEL4_SERIAL_*: on the P panel, not V's
	MODEL4_SETTINGS
};
#define MODEL4_OPTIONS MODEL4_SERIAL // the settings on V's panel (optionpanel_program_t's n)
#define MODEL4_SPEED_OWN 0 // what the program chooses
#define MODEL4_SPEED_FREE 100
// The board has one serial line (bd k3o.17, k3o.18): the RS-232 port's
// (ports E8h-EBh), or the printer's (port F8h), which prints through a
// Zimodem on it, as the CP/M machine's TTY2 does. The other one is not there.
#define MODEL4_SERIAL_RS232 0
#define MODEL4_SERIAL_PRINTER 1

// The board's serial line, as the RS-232 port and as the printer (NULL:
// none of either).
typedef struct {
	const trs80_serial_t *serial;
	const trs80_printer_t *printer;
} model4_io_t;

extern uint8_t model4_settings[MODEL4_SETTINGS];
// The panel's table (optionpanel_program_t).
extern const optionpanel_field_t model4_fields[MODEL4_SETTINGS];
#define MODEL4_OPTIONS_TITLE "TRS-80 settings"
#define MODEL4_OPTIONS_MENU "the settings: display mode, picture size, colors, speed ..."

// After what was saved is in model4_settings (0xff where nothing was): what
// has no valid value gets its default, the Display, Colors and Blank after
// from the terminal's settings.
void model4_settings_check(const settings_t *terminal);

// The settings that the machine and its picture have: the speed, the serial
// line's use, the color,
// the stretch and the lines left for a status line. h and row_h: the
// output's lines, and a text row's. At the start, after a setting or the
// output changed.
void model4_apply(unsigned h, unsigned row_h);

// Whether the status line shows while the machine runs: the setting, where
// the output has room for it.
bool model4_status_shown(unsigned h, unsigned row_h);

// The serial port and printer panel (P in the menu, model4_serial.c): the
// Serial port setting with the line's and printer's settings, which are the
// platform's (the terminal's settings_t).
typedef struct {
	settings_t *platform;       // in use, as edited (the menu's save keeps them)
	void (*changed)(void);      // Return kept other values: into use
	const char *(*last_job)(void); // how the last print job went, NULL: none yet
	uint8_t (*box_bg)(void);    // the frame's color
} model4_serial_program_t;
void model4_serial_init(const model4_serial_program_t *board);
extern const shell_panel_t model4_serial_panel;

// Switch it on, with this RAM (64 or 128 KB), once its ROM is loaded
// (romslots_load). clock_us: the platform's clock; io: the board's serial
// line (NULL: none), for model4_apply to give the machine.
void model4_start(uint64_t (*clock_us)(void), uint8_t *ram, unsigned ram_kb, const model4_io_t *io);

// What it is doing, for a status line: "Model 4 (MODEL4.ROM)  64x16  2 MHz".
void model4_status(char *text, size_t n);

#endif
