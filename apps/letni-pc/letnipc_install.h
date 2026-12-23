#ifndef LETNIPC_INSTALL_H
#define LETNIPC_INSTALL_H

// letni-pc's ROMs and disks from the firmware onto the card (bd adn.19):
// set-up's "Install the built-in disks" (drivepanel_program_t's hooks). So a
// new firmware's BIOS gets onto the card with the card in the machine.
// Cold: apps/letni-pc/ld.

#include "drives.h"
#include "romfile.h"

// The firmware's BIOS.BIN and VGABIOS.BIN, as romslots' known ROMs: set-up
// says whether the card has them, or others. Filled by letnipc_roms_init.
extern rom_t letnipc_roms[2];
void letnipc_roms_init(void);

bool letnipc_is_builtin(const char *name);
// What to ask before letnipc_install, if the card has other ROMs under
// those names; NULL: nothing.
const char *letnipc_replaces(void);
// The ROMs that are not the firmware's, also over those there, and the disks.
drives_installed_t letnipc_install(uint8_t *buf, drives_step_t step, void *ctx);

#endif
