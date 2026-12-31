#ifndef SERIAL_GLUE_H
#define SERIAL_GLUE_H

// The board's serial line for the TRS-80: its RS-232 port, its printer
// or both (serial_glue.c).

#include <stdbool.h>
#include <stddef.h>

#include "model4.h"
#include "settings.h"

// For model4_start.
extern const model4_io_t serial_glue_io;

// Once, after system_start: s is the platform's settings (the terminal's
// settings_t, kept in step with set-up's), which have the line and the
// printer; they must outlive the program.
void serial_glue_init(const settings_t *s);

// Whether the line is the printer's and the RS-232 port's (model4_printing,
// model4_rs232), at the start and when
// it or the line's and printer's settings may have changed: the line given
// to the printer, or back, its settings put on the UART where they changed.
void serial_glue_apply(bool printer, bool rs232);

// Each main-loop pass: the WiFi modem starting, a print job going on.
void serial_glue_poll(void);

// What the WiFi modem or the printer is doing, for the status line: NULL,
// nothing to say.
const char *serial_glue_status(void);

// How the last print job went, for set-up's Line widget
// (system_bios_t.print_job); false: none yet.
bool serial_glue_print_job(char *text, size_t n);

#endif
