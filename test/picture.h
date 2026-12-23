#ifndef PICTURE_H
#define PICTURE_H

// The DVI output's picture on the host (bd c0e.10.4): the screen's text rows
// and a guest's video composed line by line as core 1 does it (video.c's
// compose_line and the text renderers, video_raster.c and video_cells.c;
// keep them alike), at the size in use (text_set_size).
// For the harness (harness.h) and the guide's screenshots (docgen.c).

#include <stdbool.h>
#include <stdint.h>

#include "raster.h"
#include "screen.h"
#include "video.h"

typedef struct {
	const screen_t *screen;
	const video_guest_t *guest; // NULL: every row is the screen's
	uint32_t text_rows;         // with a guest: the screen's rows over it
	uint32_t frame_no;          // for the guest
	bool cursor;                // the screen's cursor lit, if it shows one
	unsigned hue;               // palette_build's
	bool mono;
	bool cells;                 // the rows drawn as cells (video_cells.c, a guest
	                            // program's), not by the raster
} picture_t;

// Compose it: text_height() lines of text_width() RGB565 pixels, two to
// a word, the first in the low half; until the next call.
const uint32_t (*picture_compose(const picture_t *p))[RASTER_LINE_WORDS];

// Pixel x, y of the last one composed.
uint16_t picture_pixel(unsigned x, unsigned y);

// Compose it into a binary PPM (24-bit). False, errno set, if the file
// cannot be written.
bool picture_write(const picture_t *p, const char *path);

#endif
