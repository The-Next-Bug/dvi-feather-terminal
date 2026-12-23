#ifndef VIDEO_INTERNAL_H
#define VIDEO_INTERNAL_H

// Between the parts of src/video: the engine (video.c), the startup logo
// (video_splash.c) and the text renderer, which draws the screen's rows.
// Not for programs: video.h is theirs.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// ---- the engine's, for the others

// Core 0: wait until core 1 has finished a frame after this call, so any
// frame it composes next latched the current state.
void video_wait_frame(void);

// Core 1: a black line, the output's width.
void video_black_line(uint32_t *px);

// ---- the splash's, for the engine (core 1, SRAM only)

// At a frame's start: latch the splash's state for the frame. Returns
// whether it covers the text rows this frame (black or the image).
bool video_splash_frame(void);

// Line y of the text rows (below splash_height()) while it covers them.
void video_splash_line(uint32_t *px, unsigned y);

// ---- the text renderer's, for the splash (core 0)

// Lend the splash `size` bytes of SRAM that core 1 may read, for as long
// as it shows; NULL if the renderer has none that large. The status line
// must still show meanwhile (the raster lends the text rows' memory, the
// last slot excepted, and stops rendering those rows).
uint8_t *video_text_lend(size_t size);

// The memory back: every text row is rendered again.
void video_text_reclaim(void);

#endif
