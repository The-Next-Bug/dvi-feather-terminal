#ifndef TRS80_BOOT_H
#define TRS80_BOOT_H

// What starts LDOS or LS-DOS from hard disk 0 (bd k3o.20.5): made from
// dos/hdboot1.asm and dos/hdboot.asm by dos/boot_gen.py. trs80_frehd.h says
// when the machine has them.

#include <stdint.h>

extern const unsigned trs80_boot_track_len;
extern const uint8_t trs80_boot_track[]; // the sector as a DMK image's one track
extern const uint8_t trs80_boot_sector[256];
extern const uint8_t trs80_boot_loader[2048];

#endif
