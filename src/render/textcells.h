#ifndef TEXTCELLS_H
#define TEXTCELLS_H

// The screen's rows as character cells for gfx_cells_line (bd adn.20):
// the renderer of guest programs, in place of the raster (raster.h), whose
// memory goes to the guest. Portable C, host-tested.
//
// 80 columns (a wider screen shows its first 80), one font in SRAM for the
// size in use (textrows.h): the raster's normal face for that size, with
// every scanline of a text row in it, so core 1 decides nothing per cell:
// the padding above and below the glyph blank, or the glyph's edge rows
// repeated for line drawing, blocks and shades (glyph_is_connector), as
// the raster does. Bold is drawn emboldened (no bold face); the rest
// shows as the raster shows it.
//
// Core 0 decodes changed slots (textcells_decode) into a word per cell,
// reverse video and blink applied; core 1 composes lines from the words
// with textcells_cells(), whose palette, cursor and row_map it sets per
// frame (video_cells.c).

#include <stdbool.h>
#include <stdint.h>

#include "gfx.h"
#include "screen.h"

#define TEXTCELLS_COLS 80

// The composer's state: place, font and decoded words for the size in use
// (textcells_set_size). Core 1 sets palette, row_map and the cursor's
// fields at each frame and calls gfx_cells_line with it.
gfx_cells_t *textcells_cells(void);

// The size in use changed (text_set_size): place the rows. While no line
// is composed; every slot has to be decoded again.
void textcells_set_size(void);

// Copy the size's font from flash into SRAM; nothing if it is there.
// Core 0, once the flash reads at the final clock (nvflash_retime).
// textcells_decode does it itself; calling it first keeps the copy out of
// a decode's time.
void textcells_select_font(void);

// Decode line into slot's words: reverse swaps fg and bg (DECSCNM),
// blink_off hides blinking cells' glyphs and underlines. Returns whether
// any cell blinks (the slot then needs decoding at each phase).
bool textcells_decode(unsigned slot, const screen_line_t *line, bool reverse, bool blink_off);

// Make slot a blank row all in color, at once (a scroll's recycled slot).
void textcells_blank(unsigned slot, uint8_t color);

#endif
