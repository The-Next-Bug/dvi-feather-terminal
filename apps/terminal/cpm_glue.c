// CP/M mode (terminal.h): the screen and keyboard are the console of the
// Z80 machine (machine.c), run in slices from the main loop (cpm_step);
// the machine's platform, its start and its stops (cpmboot.h).

#include <stdio.h>

#include "pico/stdlib.h"
#include "audio.h"

#include "board.h"
#include "rtc.h"
#include "sdcard.h"
#include "serial.h"
#include "system.h"
#include "terminal.h"
#include "usbmsc.h"
#include "video.h"
#include "xfer.h"

#define CPU_SLICE_US 10000 // the Z80 runs at most this long between the other work

cpm_state_t cpm;

static uint64_t cpm_clock_us(void) {
	return time_us_64();
}

static void cpm_console_out(uint8_t c) {
	term_write(&term, &c, 1);
}

// SIO2 is the terminal UART, unless the Printer setting gives that to the
// printer (printer_glue.c): then nothing arrives and what is sent goes
// nowhere, at once (a BIOS waiting on SIO2 must not hang).
// Likewise while the WiFi modem starts (modem_glue.c): the line is its own.
static bool aux_elsewhere(void) {
	return printer_has_tty2() || modem_glue_busy();
}

static void cpm_aux_out(uint8_t c) {
	if (!aux_elsewhere()) {
		serial_write(&c, 1);
	}
}

static bool cpm_aux_in(uint8_t *c) {
	return !aux_elsewhere() && serial_read(c, 1) == 1;
}

// SIO2's transmitter ready: room in the TX queue (bd qtq). Without it a
// Z80 writing faster than the baud rate (PIP PUN:, AUX:) lost bytes.
static bool cpm_aux_out_ready(void) {
	return aux_elsewhere() || serial_tx_room() > 0;
}

// SIO2's rate for port 14 (bd c2d): CP/M 3's DEVICE TTY2 [9600] through
// DEVINI. Not saved; SET-UP's save and the machine's reset put the saved
// line back.
static unsigned cpm_aux_rate(void) {
	return serial_baud();
}

static uint8_t cpm_disk_read(unsigned drive, unsigned track, unsigned sector, uint8_t *buf) {
	return drives_read(drive, track, sector, buf);
}

static uint8_t cpm_disk_write(unsigned drive, unsigned track, unsigned sector, const uint8_t *buf) {
	return drives_write(drive, track, sector, buf);
}

// The machine from power-on, its screen cleared, the terminal reset and at
// the SET-UP width. Keys typed before were not for this run.
static void cpm_boot(const char *text) {
	static bool crash_said;
	cpmboot_end();
	cpm.key_tail = cpm.key_head;
	drives_flush();
	term_reset(&term);
	if (screen.cols != default_columns) {
		term_set_columns(&term, default_columns); // the status line follows
	}
	if (text) {
		term_puts(&term, text);
	}
	if (cpm_start.crash && !crash_said) { // the start screen is gone in 3 s
		term_puts(&term, "The last run ended with: ");
		term_puts(&term, cpm_start.crash);
		term_puts(&term, "\r\n");
	}
	crash_said = true;
	machine_reset();
	cpm.running = true;
}

static void cpm_stop(const char *reason) {
	cpm.running = false;
	cpm.key_tail = cpm.key_head;
	cpmboot_stopped(reason);
}

static uint8_t cpm_disk_format(unsigned drive) {
	return (uint8_t)drives_format(drive);
}

static uint8_t cpm_disk_mounts(unsigned drive) {
	return drives_mounts(drive);
}

const machine_platform_t cpm_platform = {
	.clock_us = cpm_clock_us,
	.console_out = cpm_console_out,
	.aux_out = cpm_aux_out,
	.aux_in = cpm_aux_in,
	.aux_out_ready = cpm_aux_out_ready,
	.aux_rate = cpm_aux_rate,
	.aux_set_rate = line_rate,
	.printer_out = printer_out,
	.printer_ready = printer_ready,
	.printer_end = printer_end,
	.disk_read = cpm_disk_read,
	.disk_write = cpm_disk_write,
	.disk_format = cpm_disk_format,
	.disk_mounts = cpm_disk_mounts,
	.xfer = xfer_command,
	.hwinfo = cpm_hwinfo,
	.time_get = rtc_now,
	.time_set = rtc_set,
	.sound_write = audio_ay_write,
	.sound_read = audio_ay_read,
};

static void cpm_write(const char *text) {
	term_puts(&term, text);
}

cpmboot_config_t cpm_start = {
	.screen = &screen,
	.hardware = hardware_row,
	.card_info = sdcard_info,
	.card_pins = BOARD_SD_PINS_TEXT,
	.write = cpm_write,
};

// F11, or set-up's Reset the machine: reset the machine and boot from drive A, as the reset
// button of a real one would; with no disk in A, the start screen instead.
// The terminal is reset too (colors, modes, margins, a stuck escape
// sequence) and goes back to the SET-UP width, so a program that left it
// unreadable cannot keep it so.
static void cpm_reset(uint32_t now) {
	cpm.reset_requested = false;
	if (drives_name(0)) {
		cpm_boot("*** Reset\r\n");
		return;
	}
	cpm.running = false;
	cpm.key_tail = cpm.key_head;
	drives_flush();
	term_reset(&term);
	cpmboot_show(now);
}

// SET-UP closed: the machine under it starts again where set-up asked
// (its Reset, or the Storage tab's drives changed); the start screen is
// shown again with the drives as they are now.
void cpm_setup_closed(bool reset) {
	if (reset) {
		cpm.reset_requested = true;
	} else if (cpmboot_shown()) {
		cpmboot_show(to_ms_since_boot(get_absolute_time()));
	}
}

// Run the CPU for a slice, or the start screen.
void cpm_step(void) {
	uint32_t now = to_ms_since_boot(get_absolute_time());
	if (cpm.reset_requested) {
		cpm_reset(now);
	}
	while (cpm.running && cpm.key_tail != cpm.key_head && machine_key(cpm.keys[cpm.key_tail % CPM_KEY_QUEUE])) {
		++cpm.key_tail; // as many as it has room for
	}
	if (!setupflow.active) {
		if (cpm.running) {
			if (machine_run(CPU_SLICE_US) == MACHINE_STOPPED) {
				cpm_stop(machine_stop_reason());
			}
		} else {
			const int key = cpm.key_tail != cpm.key_head ? cpm.keys[cpm.key_tail % CPM_KEY_QUEUE] : CPMBOOT_NO_KEY;
			cpm.key_tail = cpm.key_head;
			if (cpmboot_shown() && cpmboot_poll(key, now)) {
				cpm_boot(NULL);
			}
		}
	}
	drives_poll(now);
}
