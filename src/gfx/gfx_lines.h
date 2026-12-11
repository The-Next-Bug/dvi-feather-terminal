#ifndef GFX_LINES_H
#define GFX_LINES_H

// Line drawings without a frame buffer (bd c0e.5.6): a list of straight
// lines, any colors, at the output's own resolution, drawn by core 1 into
// each scanline as it composes it (a video_guest_t, video.h). 1024x600
// pixels would not fit the SRAM; a hundred lines take 2.4 KB. Portable C (no
// pico-sdk), host-tested; gfxtest's Mystify page uses it.
//
// Core 0 fills a list that is not shown and hands it over with
// gfx_lines_show; core 1 switches at the start of a frame, so no frame mixes
// two pictures. Then the other list is free: gfx_lines_free.

#include <stdbool.h>
#include <stdint.h>

#define GFX_LINES_MAX 128

typedef struct {
	int32_t x, dx;         // 16.16: the line's x on scanline y0 (plus 1/2), its step a scanline
	int32_t half;          // half a step's size; 0: no more than a pixel a scanline
	uint16_t y0, y1;       // the scanlines it is on, y0 <= y1
	uint16_t x_min, x_max; // the pixels it is on
	uint16_t color;        // RGB565
} gfx_line_t;

typedef struct {
	unsigned n;
	gfx_line_t line[GFX_LINES_MAX]; // the last on top
} gfx_line_list_t;

typedef struct {
	uint16_t w, h;       // the output's size (video_width, video_height)
	// The most pixels the flatter lines (more than one a scanline) may take
	// on one scanline, as many that fall together would take longer than
	// core 1 has: the rest of the list is left out there. 0: no limit.
	// Each line costs time too: on a Pico 2 at 1024x600 about 64 may cross
	// one scanline (an estimate, from the instructions).
	uint16_t max_pixels;
	const gfx_line_list_t *volatile next; // gfx_lines_show's
	const gfx_line_list_t *volatile used; // core 1: the current frame's
} gfx_lines_t;

// l: from (x0, y0) to (x1, y1), both ends drawn, all within the output.
void gfx_line_set(gfx_line_t *l, unsigned x0, unsigned y0, unsigned x1, unsigned y1, uint16_t color);

// Core 0: show list from the next frame. It must stay as it is until
// another one has taken its place (gfx_lines_free).
void gfx_lines_show(gfx_lines_t *g, const gfx_line_list_t *list);
// Whether core 1 has switched to the list last shown, so any other one may
// be filled.
bool gfx_lines_free(const gfx_lines_t *g);

// video_guest_t's functions, ctx a gfx_lines_t: core 1's (no flash, no
// tables). The picture is black around the lines.
void gfx_lines_frame(void *ctx, uint32_t frame_no);
void gfx_lines_line(void *ctx, uint32_t *px, const uint32_t *prev, unsigned y);

#endif
