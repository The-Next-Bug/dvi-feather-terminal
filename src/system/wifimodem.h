#ifndef WIFIMODEM_H
#define WIFIMODEM_H

// The board's WiFi modem (WIFI_MODEM boards, bd xir.17) for every program:
// src/modem's start-up on the serial line and the module's RST and BOOT
// lines, from power-on with the Port on the modem; its work for set-up's Line
// widget (join a network, reset, factory settings, through
// src/system/bios_board.c's hooks); and the module's firmware from
// ZIMODEM.ZMI (bd xir.17.10). While busy the line is its own: nothing else
// reads or writes the UART. Without WIFI_MODEM every call is a no-op.
//
// Cold (in flash, ld/): from the main loop only, after nvflash_retime.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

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
// The rate its line is at or meant to be: the settings' (Modem rate), or 921600
// once that failed; 0: not started.
unsigned wifimodem_baud(void);

// ---- set-up's Line widget (bd o62.9.4: bios_board.c's modem hooks; WIFI_MODEM
// builds only): the modem's work, by a network the caller keeps.

typedef struct {
	const char *ssid;     // "": the module keeps its own
	const char *password;
	bool fixed;           // a static address: address
	const uint8_t (*address)[4]; // SETTINGS_ADDRESSES: SETTINGS_ADDR_*
} wifimodem_network_t;

bool wifimodem_started(void); // the board started it (the Port on the modem at power-on)
bool wifimodem_joined(void);
const char *wifimodem_problem(void); // the start-up's last problem, or NULL
// How the last firmware write went ("Updated: Zimodem 4.0.3"), "" nothing to say.
const char *wifimodem_message(void);
// Writing its firmware: true, and how far (bytes).
bool wifimodem_writing(uint32_t *done, uint32_t *total);
// Each NULL once started (wifimodem_poll does the rest), or why not.
const char *wifimodem_join(const wifimodem_network_t *n);
const char *wifimodem_reset(const wifimodem_network_t *n);    // then set up with n
const char *wifimodem_defaults(const wifimodem_network_t *n); // its factory settings, then ours and n
// ZIMODEM.ZMI looked for and checked: true and what it is into text, or
// false and why not. Slow: reads all of it.
bool wifimodem_update_check(char *text, size_t n);
const char *wifimodem_update(void); // write the file checked last
// Left without saving: a module given another network joins saved again.
void wifimodem_put_back(const wifimodem_network_t *saved);

#endif
