// The board's serial line for the TRS-80 (bd k3o.17, k3o.18), as set-up's
// Line tab has it (bd o62.8.4; its use, model4_printing): the RS-232 port on
// the terminal UART, at the rates the program sets, or the printer, through a
// Zimodem on that line (src/printer's print jobs, as the terminal's
// printer_glue.c has them for the CP/M machine's TTY2), or both
// (src/printer/lineshare.h, bd k3o.29). The line starts as
// the platform's settings have it (its rate, framing, flow control and Port);
// the printer's target, kind and idle time are the platform's too. With the
// managed WiFi modem (Port WIFI), the line stays at the modem's rate whatever
// the program sets, and while the modem starts or is flashed (wifimodem.h)
// the line is its own.
//
// Cold (in flash, ld/): it runs from the main loop and the Z80's ports, at
// the line's rate at most, never on core 1 or while the flash is written.

#include "serial_glue.h"

#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"

#include "lineshare.h"
#include "printjob.h"
#include "serial.h"
#include "system.h"
#include "wifimodem.h"

static const settings_t *terminal;
static bool printing; // the line is the printer's
static bool shared;   // and the RS-232 port's
static settings_t line_applied; // the line's settings last put on the UART

// ---- the RS-232 port

// While the WiFi modem starts (or is flashed) the line is its own: the
// machine's port has nothing, and what it sends waits.
static bool line_get(uint8_t *c) {
	return !wifimodem_owns_line && serial_read(c, 1) == 1;
}

static bool line_put(uint8_t c) {
	return !wifimodem_owns_line && serial_tx_room() > 0 && serial_write(&c, 1) == 1;
}

// The terminal's line on the UART.
static void line_apply(void) {
	system_serial_apply(terminal);
	line_applied = *terminal;
}

static void line_set(unsigned baud, unsigned data_bits, char parity, unsigned stop_bits) {
	if (settings_wifi(terminal) || shared) {
		return; // the modem's own rate, or the one the printer needs too
	}
	if (baud && serial_baud_possible(baud)) {
		serial_configure(baud, data_bits, parity, stop_bits);
	} else {
		line_apply();
	}
}

static bool port_get(uint8_t *c) {
	return shared ? !wifimodem_owns_line && lineshare_get(c) : line_get(c);
}

static bool port_put(uint8_t c) {
	return shared ? !wifimodem_owns_line && lineshare_put(c) : line_put(c);
}

static const trs80_serial_t rs232 = {.get = port_get, .put = port_put, .line = line_set};

// ---- the printer

static void job_put(uint8_t c) {
	serial_write(&c, 1);
}

// The WiFi modem's DCD (bd xir.17.5): the job's connection is open.
static bool job_carrier(void) {
	return wifimodem_carrier();
}

static const printjob_io_t job_io = {
	.room = serial_tx_room,
	.put = job_put,
	.get = line_get,
	.drained = serial_tx_drained,
	.carrier = WIFI_MODEM ? job_carrier : NULL,
};

static bool printer_ready(void) {
	if (!wifimodem_owns_line) {
		lineshare_poll(time_us_64()); // a program waiting on port F8h keeps the job going
	}
	return lineshare_ready();
}

static void printer_put(uint8_t c) {
	lineshare_print(c, time_us_64());
}

static const trs80_printer_t printer = {.ready = printer_ready, .put = printer_put};

// ---- the program's side

const model4_io_t serial_glue_io = {.serial = &rs232, .printer = &printer};

void serial_glue_init(const settings_t *s) {
	terminal = s;
	line_applied = *s; // system_serial's
	lineshare_init(&job_io);
}

// Whether the line's own settings differ from those on the UART.
static bool line_changed(void) {
	const settings_t *a = terminal, *b = &line_applied;
	return a->baud != b->baud || a->framing != b->framing || a->flow != b->flow || a->port != b->port;
}

void serial_glue_apply(bool printer, bool port) {
	printjob_config_t cfg = {
		.kind = printer ? PRINTJOB_IPP : PRINTJOB_OFF,
		.text = terminal->printer_text != 0,
		.cr_ends = terminal->printer_text != 0, // as Tandy's printers; raw data goes as it is
		.idle_s = terminal->printer_idle,
	};
	snprintf(cfg.target, sizeof cfg.target, "%s", terminal->printer_target);
	static printjob_config_t in_use; // kind PRINTJOB_OFF at first
	const bool share = printer && port;
	if (cfg.kind != in_use.kind || cfg.text != in_use.text || cfg.idle_s != in_use.idle_s ||
		strcmp(cfg.target, in_use.target) != 0 || share != shared) {
		lineshare_configure(&cfg, share); // a job under way ends
		in_use = cfg;
	}
	shared = share;
	if ((cfg.kind != PRINTJOB_OFF && !printing) || line_changed()) {
		line_apply(); // the rate a program set is not the printer's; or the line's settings changed
	}
	printing = cfg.kind != PRINTJOB_OFF;
}

void serial_glue_poll(void) {
	if (wifimodem_owns_line) {
		wifimodem_poll();
	} else if (printing) {
		lineshare_poll(time_us_64());
	}
}

// How the last print job went: NULL, none yet.
static const char *last_job(void) {
	static char text[64];
	const printjob_t *job = lineshare_job();
	if (!job->jobs) {
		return NULL;
	}
	const char *how = job->state == PRINTJOB_OPENING ? "opening"
		: job->state == PRINTJOB_PRINTING || job->state == PRINTJOB_CLOSING ? "printing"
		: job->state == PRINTJOB_FAILED || job->error != PRINTJOB_ERR_NONE ? printjob_error_name(job->error) : "OK";
	snprintf(text, sizeof text, "%s (%lu jobs, %lu failed, %lu bytes)", how, (unsigned long)job->jobs,
		(unsigned long)job->failed, (unsigned long)job->bytes);
	return text;
}

bool serial_glue_print_job(char *text, size_t n) {
	const char *last = last_job();
	snprintf(text, n, "%s", last ? last : "");
	return last != NULL;
}

const char *serial_glue_status(void) {
	const char *modem = wifimodem_notice();
	if (modem) {
		return modem; // starting: the line is its own
	}
	if (!printing) {
		return NULL;
	}
	const printjob_t *job = lineshare_job();
	if (job->state == PRINTJOB_FAILED || (job->state == PRINTJOB_IDLE && job->error != PRINTJOB_ERR_NONE)) {
		static char text[32];
		snprintf(text, sizeof text, "printer: %s", printjob_error_name(job->error));
		return text;
	}
	return lineshare_paused() ? "printing, line waits" : job->state == PRINTJOB_IDLE ? NULL : "printing";
}
