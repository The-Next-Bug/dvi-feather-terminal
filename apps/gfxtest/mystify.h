#ifndef MYSTIFY_H
#define MYSTIFY_H

// gfxtest's Mystify page (bd c0e.5.6): two four-cornered figures whose
// corners bounce off the edges of the picture, each with a trail of where
// it was, in slowly changing colors, after the classic screen saver.
// Drawn by gfx_lines.h's composer at the output's own resolution.

#include "gfx_lines.h"

// Start over, for a w x h picture. Not while core 1 shows it.
void mystify_start(unsigned w, unsigned h);

// The picture, for video_guest_t (gfx_lines_frame, gfx_lines_line).
gfx_lines_t *mystify_lines(void);

// From the main loop: the next step, if the last one is on the screen (so
// one a frame at most).
void mystify_poll(void);

#endif
