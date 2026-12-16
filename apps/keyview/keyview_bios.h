#ifndef KEYVIEW_BIOS_H
#define KEYVIEW_BIOS_H

// keyview's set-up (bd o62.1): the test bed of bios-ui's frame and the
// platform's widgets (docs/ideas/bios-setup.md step 1 on). Portable, so the
// host harness runs the same (test/harness's keyview machine).

#include <stdbool.h>

#include "bios.h"
#include "settings_store.h"

extern const bios_config_t keyview_bios;

// Its settings in the store (bd o62.7.2), in slots: the board's spare pair
// (NVFLASH_PAIR_SPARE) until every firmware shares one record (bd o62.7),
// RAM in the harness. Every widget's defaults, then what was saved; false:
// nothing was. A save writes them there from now on.
bool keyview_bios_load(const settings_slots_t *slots);

#endif
