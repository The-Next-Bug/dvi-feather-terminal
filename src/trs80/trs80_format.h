#ifndef TRS80_FORMAT_H
#define TRS80_FORMAT_H

// A new hard disk's sectors, formatted as LS-DOS 6.3.1's and LDOS 5.3.1's
// FORMAT leave them (bd k3o.20.8), for both: drives_config_t's fresh. Cold
// code.

#include <stdint.h>

#include "drives.h"

void trs80_format_fresh(const drives_geometry_t *g, uint32_t lba, uint8_t *buf);

#endif
