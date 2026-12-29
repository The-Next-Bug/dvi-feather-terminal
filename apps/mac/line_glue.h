#ifndef LINE_GLUE_H
#define LINE_GLUE_H

// The board's serial line, or its WiFi modem, as the Mac's modem port
// (line_glue.c, bd isx.7).

#include "mac.h"
#include "settings.h"

extern const mac_serial_t line_glue_port; // for maclc_serial

// Once, after system_start: s is the platform's settings, kept in step with
// set-up's; they must outlive the program. Starts the WiFi modem where the
// line is on it.
void line_glue_init(const settings_t *s);
// The line's settings may have changed.
void line_glue_apply(void);
// Each main-loop pass: the WiFi modem starting.
void line_glue_poll(void);

#endif
