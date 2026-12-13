#ifndef TRS80_PICTURE_H
#define TRS80_PICTURE_H

// The machine's screen for the scanout (video.h's video_guest_t): frame is
// trs80_picture_frame, line gfx_cells_line, ctx trs80_picture_init's.
//
// 80x24 is the machine's 640x240 with its lines doubled; 64x16, as wide on
// its tube, 1024x576 (x2, its lines x3) where the output has room for that,
// else 512x384. Centered above the lines left free for a status line.
// Wide characters are every other cell at twice the width.
//
// The program can change between them at any time. Core 0 then makes the
// new layout beside the one in use, and core 1 takes it at the start of a
// frame, never half of it. The font and the decoded cells are there once
// only: what is left of the frame at a change may have wrong characters.
//
// The characters: docs/ideas/trs80.md, section 4; font_gen.py.

#include <stdbool.h>
#include <stdint.h>

#include "gfx.h"

// Whether an output of h lines, rows of row_h, has room for a status line
// besides the picture: not in the modes of 480 lines, whose picture has them
// all (user, 2026-12-13).
bool trs80_picture_status(unsigned h, unsigned row_h);

// The picture for an output of w x h pixels, its bottom lines left free: the
// ctx of the two functions below. Core 1 is not to use it meanwhile. After
// trs80_start.
gfx_cells_t *trs80_picture_init(unsigned w, unsigned h, unsigned bottom);

// Core 0, after each trs80_run: what the program wrote since.
void trs80_picture_update(void);

// Core 1, at the start of a frame (SRAM code).
void trs80_picture_frame(void *ctx, uint32_t frame_no);

// The character at a cell of the text as it is now, for the tests; 0
// outside of it.
char trs80_picture_char(unsigned col, unsigned row);

#endif
