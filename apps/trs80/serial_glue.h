#ifndef SERIAL_GLUE_H
#define SERIAL_GLUE_H

// The board's serial line for the TRS-80: its RS-232 port or its printer
// (serial_glue.c).

#include <stdint.h>

#include "model4.h"
#include "settings.h"

// For model4_start.
extern const model4_io_t serial_glue_io;

// Once, after system_start: s is the terminal's settings, which have the
// line and the printer; they must outlive the program.
void serial_glue_init(const settings_t *s);

// The Serial port setting (MODEL4_SERIAL_*), at the start and when it or
// the terminal's line and printer settings may have changed: the line given
// to the printer, or back, its settings put on the UART where they changed.
void serial_glue_apply(uint8_t use);

// Each main-loop pass: the WiFi modem starting, a print job going on.
void serial_glue_poll(void);

// What the WiFi modem or the printer is doing, for the status line: NULL,
// nothing to say.
const char *serial_glue_status(void);

// How the last print job went, for P's panel: NULL, none yet.
const char *serial_glue_last_job(void);
// The same into text, for set-up's Line widget (system_bios_t.print_job);
// false: none yet.
bool serial_glue_print_job(char *text, size_t n);

#endif
