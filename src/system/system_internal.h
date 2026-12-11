#ifndef SYSTEM_INTERNAL_H
#define SYSTEM_INTERNAL_H

// What dvt_system's own files share (system.h is the programs').

extern const char *system_name; // system_config_t.name

void usblog_poll(void); // usblog.c: from system_poll

#endif
