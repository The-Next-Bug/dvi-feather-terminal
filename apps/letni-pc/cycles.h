#ifndef CYCLES_H
#define CYCLES_H

// For measuring (bd adn.30.14), only in a LETNIPC_CYCLE_STATS build: where
// core 0's cycles go while the 386 runs, by the M33's DWT counters, and how
// busy the SRAM is, by the RP2350's bus counters.
//
// The linker puts this in front of cpui386_step (--wrap), so a build without
// the option has the same code as ever. Every slice's cycles are counted. The
// other DWT counters have 8 bits only, so once a slice one and then two guest
// instructions are run by themselves: the difference is an instruction's
// cost, without that of going in and out of the core.
//
// While BENCH runs its two phases (POST codes B1 and B3) the picture goes off
// and on every two seconds: off, core 1 sleeps between the DMA's interrupts,
// though the signal (its DMA) goes on. When BENCH is done a table of the four
// comes up over the picture's last rows.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "screen.h"

// Core 0, before the machine starts: turns the counters on, and times a few
// known instructions with them (the table's last row).
void cycles_init(void);

// The time since the last call, for the status line: at most n characters.
void cycles_text(char *text, size_t n);

// From the main loop: whether BENCH wants the picture off now.
bool cycles_picture_off(uint32_t now_ms);

// The table's rows, a bit each, 0 while there is none; cycles_table writes them.
uint32_t cycles_table_rows(void);
void cycles_table(screen_t *s);

// Core 1, the guest's picture (video_guest_t, its ctx a gfx_vga_t) while it is off, and in place of
// video_set_idle's work: whether it is off (asleep until the next interrupt).
void cycles_no_line(void *ctx, uint32_t *px, const uint32_t *prev, unsigned y);
bool cycles_no_idle(void);

#endif
