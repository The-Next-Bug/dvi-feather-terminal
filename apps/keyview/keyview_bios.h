#ifndef KEYVIEW_BIOS_H
#define KEYVIEW_BIOS_H

// keyview's set-up (bd o62.1): the test bed of bios-ui's frame and the
// platform's widgets (docs/ideas/bios-setup.md step 1 on). Portable, so the
// host harness runs the same (test/harness's keyview machine).

#include <stdbool.h>

#include "bios.h"

extern const bios_config_t keyview_bios;

// Its settings are in the store (bd o62.7.2): bios_store_bind(&keyview_bios,
// slots) at its start (system_start does it on a board), slots the record
// every firmware shares (system_settings_slots, bd o62.7.3; RAM in the
// harness). The platform's sections are every firmware's; its own section
// (KEYVIEW, C003h: the Line's demo use) replaces the last writer's machine
// section.

// Its section's keys, never reused.
#define KEYVIEW_LINE_USE 0x01 // the Line widget's Use: keyview_bios.c's demo uses

#endif
