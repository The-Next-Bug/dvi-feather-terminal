#ifndef LINE_GLUE_H
#define LINE_GLUE_H

// The board's serial line, or its WiFi modem, as the Mac's modem port
// (line_glue.c, bd isx.7), or as its printer port's LocalTalk (bd isx.19).

#include "mac.h"
#include "settings.h"

extern const mac_serial_t line_glue_port; // for maclc_serial
extern const mac_localtalk_t line_glue_localtalk; // for maclc_localtalk

// Once, after system_start: s is the platform's settings, kept in step with
// set-up's; they must outlive the program. Starts the WiFi modem where the
// line is on it.
void line_glue_init(const settings_t *s);
// The line's settings may have changed.
void line_glue_apply(void);
// Each main-loop pass: the WiFi modem starting, LocalTalk's link.
void line_glue_poll(void);
// How AppleTalk does, for the status line; NULL: the line is not for it.
const char *line_glue_status(void);

#endif
