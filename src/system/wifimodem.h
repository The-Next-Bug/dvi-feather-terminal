#ifndef WIFIMODEM_H
#define WIFIMODEM_H

// The board's WiFi modem (WIFI_MODEM boards, bd xir.17) for every program:
// src/modem's start-up on the serial line and the module's RST and BOOT
// lines, from power-on with the Port on the modem; the Modem panel's work
// (modempanel.h: join a network, reset, factory settings); and the module's
// firmware from ZIMODEM.ZMI (bd xir.17.10). The terminal's SET-UP and the
// shell's menus show the same panel (apps/terminal/modem_glue.c,
// apps/trs80). While busy the line is its own: nothing else reads or
// writes the UART. Without WIFI_MODEM every call is a no-op.
//
// Cold (in flash, ld/): from the main loop only, after nvflash_retime.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "screen.h"
#include "settings.h"

// The modem as a status line sees it (bd xir.17.6). What the start-up
// found: the module is not asked again later, so a network lost after it
// still reads WIFI until the next start-up (Reset modem, a reboot).
typedef enum {
	MODEM_STATUS_NONE,     // Port is the serial line (or no WIFI_MODEM)
	MODEM_STATUS_STARTING, // the start-up has the line
	MODEM_STATUS_WIFI,     // set up, on a network (it has an address)
	MODEM_STATUS_NO_WIFI,  // set up, no network
	MODEM_STATUS_FAILED,   // no answer at any rate
} modem_status_t;

// Where ZIMODEM.ZMI is looked for: the card, then a USB stick (volume 1).
typedef struct {
	bool (*mount)(char *info, size_t n); // the card mounted as volume 0; false: why in info
	void (*unmount)(void);               // done with it
	bool (*stick)(void);                 // a USB stick is mounted as volume 1
} wifimodem_files_t;

// In SRAM: read on every byte a program sends or takes on the line.
extern bool wifimodem_owns_line;

// At boot, with the Port on the modem (settings_wifi), else nothing: reset
// the module and set it up with s's network. echo: Hayes's echo and result
// codes for programs that talk to it; off for the terminal itself.
void wifimodem_start(const settings_t *s, bool echo, const wifimodem_files_t *files);

// While busy: each main-loop pass (and while a program waits).
void wifimodem_poll(void);

// While busy, "WiFi modem: <step>" for a status line (so a long start-up
// does not look like a hang); else NULL.
const char *wifimodem_notice(void);

modem_status_t wifimodem_status(void);
bool wifimodem_carrier(void);     // DCD active: the modem has a connection open
bool wifimodem_ssh_capable(void); // not a module known to be an ESP8266

// For a hardware record: the module (found, named, or those the board
// takes), Zimodem's version ("" not known), the network and address.
const char *wifimodem_module(void);
const char *wifimodem_version(void);
const char *wifimodem_ssid(void);
const char *wifimodem_ip(void);
bool wifimodem_fixed(void); // a static address
const char *wifimodem_step(void);

// ---- the Modem panel (modempanel.h), over whichever set-up screen has it

// Open it on the set-up's edited settings.
void wifimodem_panel_open(const settings_t *edited);
// Keys and time: MODEMPANEL_* actions (as int); MODEMPANEL_REDRAW also when
// what it shows of the modem changed.
int wifimodem_panel_input(uint8_t c, uint32_t now);
int wifimodem_panel_tick(uint32_t now);
void wifimodem_panel_draw(screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border);
// The work of an action but MODEMPANEL_CANCEL (the owner closes it then):
// a join puts the network into edited; saved: whether the set-up's settings
// are as saved, asked after that (the message says whether F10 or S is
// still needed).
void wifimodem_panel_run(int action, settings_t *edited, bool (*saved)(void));
// The set-up was left without saving: a module given another network than
// saved's joins saved's again.
void wifimodem_unsaved(const settings_t *saved);

#endif
