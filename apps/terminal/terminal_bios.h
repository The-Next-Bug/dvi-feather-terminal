#ifndef TERMINAL_BIOS_H
#define TERMINAL_BIOS_H

// The terminal's set-up (bd o62.5): the set-up frame's config, opened by the
// SET-UP key (setupflow.h), with the platform's widgets, the Line widget with
// the machine's uses of the line, the terminal's own widget on the Machine
// tab and the demo on the Exit tab, kept in the settings store's Z80_CPM
// section (C001) and the platform's; and the call window (bd o62.5.3), a
// bios-ui dialog F11 opens in terminal mode. Portable: the harness runs the
// same (test/harness/terminal.c).
//
// The line's uses (docs/ideas/bios-setup.md 2b): in terminal mode one, the
// terminal's host, with its own rows on the Line tab: Telnet, the telnet
// terminal type, and in the WiFi modem's mode the defaults of a call (host,
// protocol, the SSH login), which those pages never dial; in CP/M mode TTY2
// as a serial port (AUX:, MP/M's console 1) or the printer (LST:, ports 5/6,
// through the modem's AT+PRINT). The use is kept under key 09.
//
// The call window opens with the call's defaults; what it is changed to is
// used for that call only and never saved (the user, 2026-12-17).

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "bios.h"
#include "settings.h"

// C001's keys (docs/ideas/bios-setup.md 2d): never reused or given another
// meaning.
#define TERMINAL_BIOS_MODE 0x01
#define TERMINAL_BIOS_SPEED 0x02
#define TERMINAL_BIOS_COLUMNS 0x03
#define TERMINAL_BIOS_BACKSPACE 0x04
#define TERMINAL_BIOS_ECHO 0x05
#define TERMINAL_BIOS_NEWLINE 0x06
#define TERMINAL_BIOS_TYPE 0x07
#define TERMINAL_BIOS_CHARSET 0x08
#define TERMINAL_BIOS_USE 0x09 // the Line widget's Use (BIOS_MACHINE)
#define TERMINAL_BIOS_TELNET 0x0A
#define TERMINAL_BIOS_PROTOCOL 0x0B
#define TERMINAL_BIOS_TELNET_TYPE 0x0C
#define TERMINAL_BIOS_HOST 0x0D
#define TERMINAL_BIOS_SSH_USER 0x0E // WIFI_MODEM builds
#define TERMINAL_BIOS_SSH_PASSWORD 0x0F

// The uses' values (the Use row's, stored under TERMINAL_BIOS_USE): CP/M
// mode's; terminal mode has its one use, 0, and keeps CP/M mode's as saved.
#define TERMINAL_USE_TTY2 0
#define TERMINAL_USE_PRINTER 1

// The terminal widget's values, one byte each with settings_t's meaning, in
// the keys' order.
typedef struct {
	uint8_t mode;      // SETTINGS_MODE_*: a new one restarts the board
	uint8_t speed;     // cpu_speed
	uint8_t columns;   // 80 or 132
	uint8_t backspace; // 0x7f or 0x08
	uint8_t echo;      // local_echo
	uint8_t newline;   // LNM
	uint8_t type;      // term_type
	uint8_t charset;   // SETTINGS_CHARSET_*
} terminal_bios_t;

// A call to a host through the modem (ATD, ATDS), and the terminal's host's
// rows on the Line tab, which are its defaults (keys 0A-0F).
typedef struct {
	uint8_t telnet; // SETTINGS_TELNET_*: the host's bytes outside a call (the Line tab's only)
	uint8_t proto;  // SETTINGS_PROTO_*
	char type[SETTINGS_TYPE_MAX + 1]; // TTYPE's name (SSH: the pty's); empty: the Terminal type's
	char host[SETTINGS_HOST_MAX + 1]; // host[:port]
#if WIFI_MODEM
	char user[SETTINGS_SSH_USER_MAX + 1];
	char password[SETTINGS_SSH_PASSWORD_MAX + 1];
#endif
} terminal_call_t;

// The program's calls, for the call window. Texts: what it says then.
typedef struct {
	const char *(*type)(void);  // the terminal type's name without an override ("VT100")
	const char *(*call)(void);  // the host of the call that is up, NULL: none
	const char *(*dial)(const terminal_call_t *c); // NULL: dialed, else why not
	const char *(*hang_up)(void);
} terminal_calls_t;

// What the terminal's widgets need of the program, set before the frame
// opens. The Storage widget is the program's to start (bios_storage_init).
typedef struct {
	// The program's settings in use: what fixes a row (the display mode),
	// the line's mode (the call window dials in the modem's only).
	const settings_t *settings;
	bool cpm;                // CP/M mode, running: its uses, its reset row
	void (*width)(const settings_t *s); // the terminal's width as Columns changes (setupflow_width)
	const terminal_calls_t *calls;      // NULL: the call window dials nothing
	void (*demo)(void);                 // the Exit tab's demo (setupflow_demo); NULL: none
} terminal_bios_board_t;

extern const bios_config_t terminal_bios;
extern terminal_bios_t terminal_bios_values;
extern terminal_call_t terminal_bios_host; // the terminal's host's rows (the call's defaults)
extern const bios_config_t terminal_call;   // the call window (bios_dialog_open)

void terminal_bios_init(const terminal_bios_board_t *board);

// The terminal's values (its widget's, its host's, the use) into the
// program's settings_t, after the store was read (and the line with it:
// bios_store_to_settings) and whenever the frame closes: the telnet and call
// rows, and the CP/M printer on when TTY2's use is the printer, in the
// modem's mode.
void terminal_bios_to_settings(settings_t *s);

// The old record's values for the terminal's own rows and the use, while the
// settings store has none (system_config_t.bios_from_record): an upgrade
// keeps them.
void terminal_bios_from_record(const settings_t *s);

// Only its line rows' (the use, the call's defaults): for a store saved
// before the Line widget (system_config_t.bios_line_from_record).
void terminal_bios_line_from_record(const settings_t *s);

// Whether the user, password and host can go into ATDS"user:password@host":
// Zimodem splits at the first '@' and the user's first ':', refuses a comma,
// and a quote ends the text. A user is needed.
bool terminal_ssh_sendable(const char *user, const char *password, const char *host);

// The SSH pty's terminal type for AT&S"41=...": type (the override), else
// fallback (the personality's), in lower case as terminfo names it
// ("vt100"). False, out empty, when it has a quote or does not fit.
bool terminal_ssh_term(const char *type, const char *fallback, char *out, size_t size);

#endif
