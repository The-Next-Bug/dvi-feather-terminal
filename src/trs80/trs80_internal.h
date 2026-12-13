#ifndef TRS80_INTERNAL_H
#define TRS80_INTERNAL_H

// Between trs80.c and trs80_memory.c.

#include "trs80.h"

#define TRS80_PRINTER_READY 0x30 // selected, with paper, not busy, no fault

extern uint8_t trs80_video_ram[TRS80_VIDEO_SIZE];

// Use config's memory; trs80_memory_reset before the CPU runs.
void trs80_memory_init(const trs80_config_t *config);

// Port 84h at 0.
void trs80_memory_reset(void);

// Port 84h: the map, the bank and the video page in value; a write that
// changes none of them costs nothing.
void trs80_memory_map(uint8_t value);

// Clear the RAM, the video's too.
void trs80_memory_clear(void);

#endif
