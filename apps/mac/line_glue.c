// The board's serial line as the Mac's modem port (bd isx.7), as set-up's Line
// tab has it: the terminal's UART at the rate a Mac program sets, or the managed
// WiFi modem, whose line stays at its own rate whatever the program sets, with
// its DCD and DTR (Hayes commands dial). While the modem starts or is flashed
// the line is its own: the Mac gets nothing, and what it sends waits.
//
// Or, as the tab's Use has it, the printer port's LocalTalk through the modem
// (ltlink.h, bd isx.19); the modem port has nothing on it then.
//
// Cold (in flash, ld/): from the main loop, at the line's rate at most, never on
// core 1 or while the flash is written.

#include "line_glue.h"

#include <stdio.h>

#include "pico/time.h"

#include "diskcard.h"
#include "ltlink.h"
#include "maclc.h"
#include "modem_lines.h"
#include "serial.h"
#include "system.h"
#include "usbmsc.h"
#include "wifimodem.h"

static const settings_t *settings;
static settings_t applied; // the line's settings last put on the UART
static bool dtr = true;    // as the Mac has it
static bool dtr_shown = true;
static bool talks;   // LocalTalk has the line
static bool linked;  // and its link was started

static bool line_get(uint8_t *c) {
	return !talks && !wifimodem_owns_line && serial_read(c, 1) == 1;
}

static bool line_put(uint8_t c) {
	return talks || (!wifimodem_owns_line && serial_tx_room() > 0 && serial_write(&c, 1) == 1);
}

static bool line_carrier(void) {
	return !talks && (!settings_wifi(settings) || wifimodem_carrier());
}

static void line_dtr(bool on) {
	dtr = on;
	if (settings_wifi(settings) && !talks && !wifimodem_owns_line && dtr != dtr_shown) {
		modem_set_dtr(dtr);
		dtr_shown = dtr;
	}
}

static void line_set(unsigned baud, unsigned data_bits, char parity, unsigned stop_bits) {
	if (talks || settings_wifi(settings)) {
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

// ---- LocalTalk

static uint32_t now(void) {
	return to_ms_since_boot(get_absolute_time());
}

static size_t link_read(uint8_t *buf, size_t max) {
	return serial_read(buf, max);
}

static void link_write(const uint8_t *data, size_t n) {
	serial_write(data, n);
}

static void link_dtr(bool on) {
	if (settings_wifi(settings)) {
		modem_set_dtr(on);
		dtr_shown = on;
	}
}

static const ltlink_io_t link_io = {.read = link_read, .room = serial_tx_room, .write = link_write, .dtr = link_dtr};

static void link_poll(void) {
	if (wifimodem_owns_line) {
		linked = false; // it is reset, or was
		return;
	}
	if (talks && !linked) {
		ltlink_start(&link_io, now());
	} else if (!talks && linked) {
		ltlink_stop();
	}
	linked = talks;
	if (linked) {
		ltlink_poll(now());
	}
}

static void frame_send(const uint8_t *frame, unsigned n) {
	if (linked && !wifimodem_owns_line) {
		ltlink_send(frame, n);
	}
}

// Each ms of the Mac's: between the main loop's passes too.
static unsigned frame_get(uint8_t *frame) {
	link_poll();
	return linked ? (unsigned)ltlink_get(frame) : 0;
}

const mac_localtalk_t line_glue_localtalk = {.send = frame_send, .get = frame_get};

// Short: some 20 columns are left for it.
const char *line_glue_status(void) {
	static char text[24];
	if (!talks) {
		return NULL;
	}
	if (!linked) {
		return "AppleTalk waits";
	}
	switch (ltlink_state()) {
	case LTLINK_ON:
		if (ltlink_damaged()) {
			snprintf(text, sizeof text, "AppleTalk %u bad", ltlink_damaged() % 100000u);
			return text;
		}
		return "AppleTalk on";
	case LTLINK_REFUSED:
		return "AppleTalk refused";
	case LTLINK_SILENT:
		return "AppleTalk: no modem";
	default:
		return "AppleTalk starting";
	}
}

// ---- the modem and the settings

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
	talks = maclc_appletalk();
}

void line_glue_poll(void) {
	if (wifimodem_owns_line) {
		wifimodem_poll();
	}
	link_poll();
	if (!wifimodem_owns_line) {
		line_dtr(dtr); // what the Mac did meanwhile
	}
}
