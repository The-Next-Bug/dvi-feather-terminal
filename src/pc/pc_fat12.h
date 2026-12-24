#ifndef PC_FAT12_H
#define PC_FAT12_H

// A new floppy's sectors, formatted as DOS's FORMAT leaves them (bd
// adn.3.3): drives_config_t's fresh. A hard disk's stay blank: FDISK's.
// Cold code.

#include <stdint.h>

#include "drives.h"

void pc_fat12_fresh(const drives_geometry_t *g, uint32_t lba, uint8_t *buf);

#endif
