#ifndef TRS80_INTERNAL_H
#define TRS80_INTERNAL_H

// Between trs80.c and trs80_memory.c.

#include "trs80.h"

// The memory of config, as after a reset.
void trs80_memory_init(const trs80_config_t *config);

// Clear the RAM.
void trs80_memory_clear(void);

#endif
