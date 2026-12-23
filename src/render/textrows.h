#ifndef TEXTROWS_H
#define TEXTROWS_H

// The text rows' geometry for the output size in use: the size, which of
// the sizes the text has fonts for it is, and the rows' height. Whatever
// draws the screen's rows (the raster, or the cells of a guest program,
// bd adn.20) and whatever places a picture around them reads it here, so
// asking for the row height links no renderer. Portable C, host-tested.
//
// The sizes: 800x600 and 1024x600 (the terminal's), 640x480 and 720 x
// 400, 480 or 576 (PCs and capture devices, bd c0e.5.2). 25 text rows as
// high as fit: 24 scanlines at 600, 16 at 400, 19 at 480, 23 at 576; the
// few lines left below (5 at 480, 1 at 576) belong to no row.

#include <stdint.h>

#define TEXT_WIDTH_800 800
#define TEXT_WIDTH_1024 1024
#define TEXT_MAX_WIDTH TEXT_WIDTH_1024
#define TEXT_MAX_HEIGHT 600

// Which size it is, for choosing its fonts.
typedef enum {
	TEXT_SIZE_800,
	TEXT_SIZE_1024,
	TEXT_SIZE_640,
	TEXT_SIZE_720,
	TEXT_SIZES
} text_size_t;

// The size in use (text_set_size). Not const: core 1 reads them.
extern uint16_t text_active_width, text_active_height;
extern uint8_t text_active_row_height, text_active_size;

static inline unsigned text_width(void) {
	return text_active_width;
}

static inline unsigned text_height(void) {
	return text_active_height;
}

// Scanlines per text row.
static inline unsigned text_row_height(void) {
	return text_active_row_height;
}

static inline text_size_t text_size(void) {
	return (text_size_t)text_active_size;
}

// Use a w x h picture: w 640, 720, 800 or 1024, h 400 to 600 (600 for the
// last two, whose fonts are taller; anything else is 800x600). While no
// row is drawn (at boot, in tests, in video_set_mode): every row drawn
// before has to be drawn again.
void text_set_size(unsigned w, unsigned h);

#endif
