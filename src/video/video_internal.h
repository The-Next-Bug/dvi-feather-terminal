#ifndef VIDEO_INTERNAL_H
#define VIDEO_INTERNAL_H

// Between the parts of src/video: the engine (video.c), the startup logo
// (video_splash.c) and the text renderer, which draws the screen's rows:
// video_raster.c (the terminal's) or video_cells.c (guest programs', bd
// adn.20), each an object library, and a program links one of them
// (dvt_program's TEXT_CELLS). Not for programs: video.h is theirs.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "screen.h"

// ---- the engine's, for the others

// Core 0: wait until core 1 has finished a frame after this call, so any
// frame it composes next latched the current state.
void video_wait_frame(void);

// Core 1: a black line, the output's width.
void video_black_line(uint32_t *px);

// Core 0, at the start of video_update: the blink phase (true: blinking
// cells hidden), which flips every half second and then marks
// blink_slots dirty.
bool video_blink_phase(screen_t *screen, uint32_t blink_slots);

// Core 0: a row took us microseconds to draw (video_stats' max_render_us).
void video_render_took(uint32_t us);

// ---- the splash's, for the engine (core 1, SRAM only)

// At a frame's start: latch the splash's state for the frame. Returns
// whether it covers the text rows this frame (black or the image).
bool video_splash_frame(void);

// Line y of the text rows (below splash_height()) while it covers them.
void video_splash_line(uint32_t *px, unsigned y);

// ---- the text renderer's, for the engine (video_update, video.h, too)

// Core 0: the size changed (text_set_size), with no line composed.
void video_text_size(void);

// Core 0, in video_start: the screen it draws (its recycle hook).
void video_text_start(screen_t *screen);

// Core 1, at a frame's start: latch the screen's state for the frame, the
// cursor's column (-1: not shown this frame) and the palette (index c as
// a pixel in both halves of a word).
void video_text_frame(const screen_t *screen, int cursor_col, const uint32_t *palette);

// Core 1: line y, in text row row (below SCREEN_ROWS), into px.
void video_text_line(uint32_t *px, unsigned y, unsigned row);

// ---- the text renderer's, for the splash (core 0)

// Lend the splash `size` bytes of SRAM that core 1 may read, for as long
// as it shows; NULL if the renderer has none that large. The status line
// must still show meanwhile (the raster lends the text rows' memory, the
// last slot excepted, and stops rendering those rows).
uint8_t *video_text_lend(size_t size);

// The memory back: every text row is rendered again.
void video_text_reclaim(void);

#endif
