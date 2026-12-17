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

#include "bios.h"
#include "drives.h"
#include "settings.h"
#include "shell.h"
#include "trs80.h"

extern const drives_config_t model4_disks;   // for drives_init
extern const shell_machine_t model4_machine; // for shell_config_t
extern const shell_page_t model4_keys_page;  // its keyboard (model4_keys.c), for shell_config_t

// The settings, a byte each, as kept in its own old record in flash: append
// only, as the values, none of which may be 0xff (nothing saved). Nothing is
// written there any more and nothing but the Serial port is read, once, for a
// board whose settings store does not have its use yet (model4_bios_line_
// from_record): everything moved to the settings store (bd o62.8.1,
// o62.8.4). Display, Colors, Status line and Blank after are the platform's
// (bios_display), Picture and Z80 speed model4_bios_values, the Serial port
// the Line widget's use (bios_serial.use).
enum {
	MODEL4_DISPLAY, // moved: bios_display
	MODEL4_STRETCH, // moved: model4_bios_values.picture
	MODEL4_COLORS,  // moved: bios_display
	MODEL4_STATUS,  // moved: bios_display
	MODEL4_SPEED,   // moved: model4_bios_values.speed
	MODEL4_BLANK,   // moved: bios_display
	MODEL4_SERIAL,  // moved: the Line widget's use (MODEL4_SERIAL_*)
	MODEL4_SETTINGS
};
#define MODEL4_SPEED_OWN 0 // what the program chooses
#define MODEL4_SPEED_FREE 100

// Its set-up (model4_bios.c, bd o62.8): the platform's widgets, the Line with
// its uses, Storage, and the Model 4's own on the Machine tab, kept in the
// store's TRS80_M4 section.
typedef struct {
	uint8_t picture; // 1: the picture fills the output (trs80_picture.h)
	uint8_t speed;   // MHz, MODEL4_SPEED_*
} model4_bios_t;
#define MODEL4_BIOS_PICTURE 0x01
#define MODEL4_BIOS_SPEED 0x02
#define MODEL4_BIOS_USE 0x03 // the line's use (bios_serial.use), MODEL4_SERIAL_*
extern model4_bios_t model4_bios_values; // in use
extern const bios_config_t model4_bios;
void model4_bios_defaults(model4_bios_t *m);
// Called when set-up changed one of them: model4_apply again (NULL: nothing).
extern void (*model4_bios_changed)(void);
// The board has one serial line (bd k3o.17, k3o.18): the RS-232 port's
// (ports E8h-EBh), or the printer's (port F8h), which prints through a
// Zimodem on it, as the CP/M machine's TTY2 does. The other one is not there.
// The Line widget's uses, in this order.
#define MODEL4_SERIAL_RS232 0
#define MODEL4_SERIAL_PRINTER 1

// The use from the old record's Serial port (serial: its byte, 0xff or
// another value none), for a store that has not got it (bd o62.8.4).
// With the line just taken from the terminal's old record too
// (system_config_t's bios_from_record and bios_line_from_record): a printer
// had a Zimodem on the line, so the line's mode is the modem's. Else, the
// store holding a line (another firmware's save, without the TRS-80's
// section): the use only, the line left as it is.
void model4_bios_line_from_record(uint8_t serial);
void model4_bios_use_from_record(uint8_t serial);
// Whether the store bound at the start (saved: bios_store_bind's result)
// held a line but not the TRS-80's section, its use then missing.
bool model4_bios_use_missing(bool saved);

// Whether the line is the printer's: its use, where the line's mode prints.
bool model4_printing(void);

// The board's serial line, as the RS-232 port and as the printer (NULL:
// none of either).
typedef struct {
	const trs80_serial_t *serial;
	const trs80_printer_t *printer;
} model4_io_t;

// The old record as read (0xff where nothing was saved).
extern uint8_t model4_settings[MODEL4_SETTINGS];

// The Display setting's mode as the machine uses it: 720x400 is too low for
// its 80x24, so 720x480 then.
uint8_t model4_display(uint8_t display);

// The settings that the machine and its picture have: the speed, the serial
// line's use (model4_printing), the color,
// the stretch and the lines left for a status line. h and row_h: the
// output's lines, and a text row's. At the start, after a setting or the
// output changed.
void model4_apply(unsigned h, unsigned row_h);

// Whether the status line shows while the machine runs: the setting, where
// the output has room for it.
bool model4_status_shown(unsigned h, unsigned row_h);

// Switch it on, with this RAM (64 or 128 KB), once its ROM is loaded
// (romslots_load). clock_us: the platform's clock; io: the board's serial
// line (NULL: none), for model4_apply to give the machine.
void model4_start(uint64_t (*clock_us)(void), uint8_t *ram, unsigned ram_kb, const model4_io_t *io);

// What it is doing, for a status line: "Model 4 (MODEL4.ROM)  64x16  2 MHz".
void model4_status(char *text, size_t n);

#endif
