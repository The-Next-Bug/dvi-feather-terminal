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
#include "textrows.h"

#define TEXTCELLS_COLS 80

// The font's words: every glyph (font.h's 256) at the tallest text row.
#define TEXTCELLS_FONT_WORDS (256u * (TEXT_MAX_HEIGHT / SCREEN_ROWS))

// What every row needs, about 20 KB, which core 1 reads: SRAM.
typedef struct textcells_memory {
	uint16_t font[TEXTCELLS_FONT_WORDS];
	uint32_t decoded[SCREEN_ROWS * TEXTCELLS_COLS];
} textcells_memory_t;

// The memory it starts with: a static of its own (textcells_memory.c),
// unless the program defines this function (letni-pc, which has it lie in
// its guest's video memory while the guest stands still, bd adn.30.11).
textcells_memory_t *textcells_memory(void);

// Use memory from now on; or about 5 KB of its own for the last row only,
// in ASCII (a status line), the other rows blank. While no line is composed, or
// after textcells_stop and a frame's end; every slot has to be decoded again.
void textcells_use(textcells_memory_t *memory);
void textcells_use_last_row(void);
bool textcells_last_row_only(void);

// Compose black until textcells_use: once the frame being composed is over,
// core 1 has left the memory.
void textcells_stop(void);

// The decoded row that text row r shows, for the composer's row_map: map, but
// with the last row only.
const uint8_t *textcells_row_map(const uint8_t *map);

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

// Decode line into slot's words (with the last row only, that row's: call it
// for no other): reverse swaps fg and bg (DECSCNM),
// blink_off hides blinking cells' glyphs and underlines. Returns whether
// any cell blinks (the slot then needs decoding at each phase).
bool textcells_decode(unsigned slot, const screen_line_t *line, bool reverse, bool blink_off);

// Make slot a blank row all in color, at once (a scroll's recycled slot).
// Nothing with the last row only.
void textcells_blank(unsigned slot, uint8_t color);

#endif
