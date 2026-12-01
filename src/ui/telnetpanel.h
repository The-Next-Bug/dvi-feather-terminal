#ifndef TELNETPANEL_H
#define TELNETPANEL_H

// SET-UP's Telnet panel (N in terminal mode, or F11 straight to its Host
// row, bd xir.10): telnet for a host reached through a Zimodem with
// ATD"host:port" (raw TCP; telnet.h), or in WIFI_MODEM builds SSH with
// ATDS"user:password@host" (bd xir.17.12: the XH-C3F's Zimodem; the
// Protocol row, then User and Password). Portable C, host-tested; the
// terminal (apps/terminal/setup_glue.c, telnet_glue.c) opens it over
// SET-UP's rows.
//
// Up/Down select a row, skipping those the protocol does not use (telnet's
// under SSH, the login under telnet). Protocol and Telnet step through
// their choices with Left/Right or Space. On Terminal type, Host and User
// printable characters (no spaces) are added at the end, on Password any
// printable (shown as stars), and Backspace (BS or DEL) takes the last one
// off.
// Return on Host dials it (TELNETPANEL_DIAL: the panel's choices are saved
// first), on Call hangs up (TELNETPANEL_HANGUP), elsewhere keeps the
// choices in SET-UP's edited settings (TELNETPANEL_APPLY); Escape goes back
// without changes.

#include <stdbool.h>
#include <stdint.h>

#include "screen.h"
#include "settings.h"

// SSH (its rows and the dial) in builds that keep its login.
#define TELNETPANEL_SSH WIFI_MODEM

// In a box: the title line, (Protocol,) Telnet, Terminal type, Host, (User,
// Password,) Call, a gap, three lines of what it means, a gap, message, 2
// help lines, the bottom line.
#define TELNETPANEL_ROWS (14 + 3 * TELNETPANEL_SSH)
#define TELNETPANEL_ESC_TIMEOUT_MS 100

typedef enum {
	TELNETPANEL_NONE,
	TELNETPANEL_REDRAW,
	TELNETPANEL_APPLY,  // Return: the choices into SET-UP's, then close
	TELNETPANEL_DIAL,   // Return on Host: save the choices, dial values.telnet_host (by values.call_proto)
	TELNETPANEL_HANGUP, // Return on Call while one is up
	TELNETPANEL_CANCEL, // Escape
} telnetpanel_action_t;

// The rows, top to bottom (PROTO, USER and PASSWORD only with SSH).
#define TELNETPANEL_PROTO 0
#define TELNETPANEL_MODE 1
#define TELNETPANEL_TYPE 2
#define TELNETPANEL_HOST 3
#define TELNETPANEL_USER 4
#define TELNETPANEL_PASSWORD 5
#define TELNETPANEL_CALL 6
#define TELNETPANEL_LINES 7

// Whether the user, password and host can go into ATDS"user:password@host":
// Zimodem splits at the first '@' and the user's first ':', refuses a
// comma, and a quote ends the text. A user is needed.
bool telnetpanel_ssh_sendable(const char *user, const char *password, const char *host);

// The SSH pty's terminal type for AT&S"41=...": type (the override), else
// fallback (the personality's), in lower case as terminfo names it
// ("vt100"). False, out empty, when it has a quote or does not fit.
bool telnetpanel_ssh_term(const char *type, const char *fallback, char *out, size_t size);

typedef struct {
	settings_t values;  // SET-UP's edited settings, telnet's changed here
	unsigned line;      // TELNETPANEL_*
	uint8_t esc;        // 0, 1 after ESC, 2 inside ESC [ / ESC O
	uint32_t esc_ms;
	const char *message;
	const char *type_default; // the Terminal type's name (shown when no override); the owner's
	const char *call;   // the host of the call dialed from here, NULL: none; the owner's
} telnetpanel_t;

// Opened at line (TELNETPANEL_HOST from F11, TELNETPANEL_CALL in a call),
// or the next row the protocol uses.
void telnetpanel_open(telnetpanel_t *p, const settings_t *values, unsigned line);

telnetpanel_action_t telnetpanel_input(telnetpanel_t *p, uint8_t c, uint32_t now_ms);
// Call regularly: a lone ESC becomes TELNETPANEL_CANCEL after the timeout.
telnetpanel_action_t telnetpanel_tick(telnetpanel_t *p, uint32_t now_ms);

// Draw it like SET-UP (setup_draw): a box in border, text in fg on bg.
void telnetpanel_draw(const telnetpanel_t *p, screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border);

#endif
