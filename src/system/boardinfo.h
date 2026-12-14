#ifndef BOARDINFO_H
#define BOARDINFO_H

// The board as text, for every program's list of hardware (hwlist.h) and the
// Z80 machine's hardware information device. Cold code in flash (ld/): from
// the main loop, after nvflash_retime.

#include <stddef.h>

// "RP2350A at 384 MHz, 4 MB flash, quad reads at 96 MHz"
void boardinfo_cpu(char *text, size_t n);
// "DVI 1024x600 at 60 Hz (reduced blanking)"
void boardinfo_video(char *text, size_t n);

#endif
