#ifndef GFX_INTERNAL_H
#define GFX_INTERNAL_H

// gfx.c's helpers shared by the library's other composers (gfx_vga.c):
// not for its users.

#include <stdbool.h>
#include <stdint.h>

#include "gfx.h"

// Output pixels from to to (exclusive) in color c.
void gfx_fill(uint16_t *o, unsigned from, unsigned to, uint16_t c);

// Guest units (pixels or cells, each unit guest pixels wide) of n that fit
// from x0 to the output's right edge.
unsigned gfx_visible(const gfx_place_t *p, unsigned n, unsigned unit);

// The common start of a line: the border all along, a copy of the line
// above, or the left border drawn and the image to do (returns true, the
// guest line in *gy).
bool gfx_line_start(const gfx_place_t *p, uint32_t *px, const uint32_t *prev, unsigned y, unsigned *gy);

#endif
