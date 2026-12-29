// The board's serial line as the Mac's modem port (bd isx.7), as set-up's Line
// tab has it: the terminal's UART at the rate a Mac program sets, or the managed
// WiFi modem, whose line stays at its own rate whatever the program sets, with
// its DCD and DTR (Hayes commands dial). While the modem starts or is flashed
// the line is its own: the Mac gets nothing, and what it sends waits.
//
// Cold (in flash, ld/): from the main loop, at the line's rate at most, never on
// core 1 or while the flash is written.

#include "line_glue.h"

#include <stdio.h>

#include "diskcard.h"
#include "modem_lines.h"
#include "serial.h"
#include "system.h"
#include "usbmsc.h"
#include "wifimodem.h"

static const settings_t *settings;
static settings_t applied; // the line's settings last put on the UART
static bool dtr = true;    // as the Mac has it
static bool dtr_shown = true;

static bool line_get(uint8_t *c) {
	return !wifimodem_owns_line && serial_read(c, 1) == 1;
}

static bool line_put(uint8_t c) {
	return !wifimodem_owns_line && serial_tx_room() > 0 && serial_write(&c, 1) == 1;
}

static bool line_carrier(void) {
	return !settings_wifi(settings) || wifimodem_carrier();
}

static void line_dtr(bool on) {
	dtr = on;
	if (settings_wifi(settings) && !wifimodem_owns_line && dtr != dtr_shown) {
		modem_set_dtr(dtr);
		dtr_shown = dtr;
	}
}

static void line_set(unsigned baud, unsigned data_bits, char parity, unsigned stop_bits) {
	if (settings_wifi(settings)) {
		return; // the modem's own rate
	}
	if (baud && serial_baud_possible(baud)) {
		serial_configure(baud, data_bits, parity, stop_bits);
	}
}

const mac_serial_t line_glue_port = {
	.get = line_get,
	.put = line_put,
	.carrier = line_carrier,
	.dtr = line_dtr,
	.line = line_set,
};

// ZIMODEM.ZMI for the modem's firmware: the card is the shell's, mounted while
// the machine runs; else a USB stick.
static bool files_mount(char *info, size_t n) {
	if (diskcard_mounted() || diskcard_mount()) {
		return true;
	}
	snprintf(info, n, "no SD card");
	return false;
}

static void files_unmount(void) {
}

static bool files_stick(void) {
	return usbmsc_status().mounted;
}

void line_glue_init(const settings_t *s) {
	static const wifimodem_files_t files = {.mount = files_mount, .unmount = files_unmount, .stick = files_stick};
	settings = s;
	applied = *s; // system_serial's
	wifimodem_start(s, true, &files); // Hayes's echo and codes, for the Mac's programs
}

void line_glue_apply(void) {
	const settings_t *a = settings, *b = &applied;
	if (a->baud != b->baud || a->framing != b->framing || a->flow != b->flow || a->port != b->port) {
		system_serial_apply(settings);
		applied = *settings;
	}
}

void line_glue_poll(void) {
	if (wifimodem_owns_line) {
		wifimodem_poll();
	} else {
		line_dtr(dtr); // what the Mac did meanwhile
	}
}
