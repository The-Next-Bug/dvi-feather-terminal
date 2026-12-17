#ifndef CPMINSTALL_H
#define CPMINSTALL_H

// Installing the CP/M machine's built-in disks (diskimg.h) and starter
// drive sets on the card: set-up's Storage tab (src/ui/drivepanel.h's
// drivepanel_install, its hooks in cpmboot.c). Portable C (FatFs), host-tested. Cold code.

#include <stdbool.h>
#include <stdint.h>

#include "drives.h"

// Whether name is one of the built-in disks.
bool cpm_is_builtin(const char *name);

// Write the built-in disks, those already on the card only if replace (a
// mounted one is closed meanwhile), the starter sets that are missing, and
// mount the default disks on drives that are empty. buf is LZ_WORK bytes
// of scratch. step, if not NULL, is called after every chunk written.
drives_installed_t cpm_install(bool replace, uint8_t *buf, drives_step_t step, void *ctx);

#endif
