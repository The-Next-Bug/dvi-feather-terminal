#ifndef TRS80_FONT_H
#define TRS80_FONT_H

// The character generator, font_gen.py's: in flash, trs80_picture.c copies the
// one in use to SRAM. A glyph's rows follow each other, bit 0 the leftmost
// pixel.

#include "font.h" // FONT_FLASH_DATA

#define TRS80_GLYPHS 320u // codes 00-FF, then the alternate C0-FF
#define TRS80_GLYPH_ALTERNATE 64u // from a code C0-FF to its alternate

extern const uint16_t trs80_font_8x12[TRS80_GLYPHS * 12]; // the machine's cells: 64x16's
extern const uint16_t trs80_font_8x10[TRS80_GLYPHS * 10]; // and 80x24's
extern const uint16_t trs80_font_6x12[TRS80_GLYPHS * 12]; // the stretched picture's
extern const uint16_t trs80_font_9x10[TRS80_GLYPHS * 10];
extern const uint16_t trs80_font_10x12[TRS80_GLYPHS * 12];

#endif
