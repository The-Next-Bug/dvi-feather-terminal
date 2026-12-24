#include "textcells.h"

#include <string.h>

#include "font.h"
#include "textrows.h"

// Each size's font as generated (in flash on the board), by text_size_t:
// the raster's 80-column normal faces.
typedef struct {
	const void *table;
	bool wide;     // 16-bit rows (otherwise 8-bit)
	uint8_t rows;  // per glyph
	uint8_t width; // pixels: the cell's
} cells_font_t;

static const cells_font_t fonts[TEXT_SIZES] = {
	[TEXT_SIZE_800] = {font_10x20, true, FONT_10X20_HEIGHT, 10},
	[TEXT_SIZE_1024] = {font_12x24, true, FONT_12X24_HEIGHT, 12},
	[TEXT_SIZE_640] = {font_8x16, false, FONT_8X16_HEIGHT, 8},
	[TEXT_SIZE_720] = {font_9x16, true, FONT_8X16_HEIGHT, 9},
};

// The font in SRAM: glyph g's scanline sy of a text row at
// font[g * text_row_height() + sy].
_Static_assert(TEXTCELLS_FONT_WORDS == FONT_GLYPHS * (TEXT_MAX_HEIGHT / SCREEN_ROWS), "every glyph");
_Static_assert(TEXTCELLS_FONT_WORDS <= GFX_CELL_OFFSET_LIMIT, "glyph offsets fit gfx_cells' words");
static uint16_t *font;
static uint32_t *decoded;
// The glyphs in font: from font_first on.
static unsigned font_first = 0, font_glyphs = FONT_GLYPHS;
// What font holds: a size and row height; row height 0: nothing yet.
static uint8_t font_size, font_row_height;

static gfx_cells_t cells;

// With the last row only: ASCII's glyphs, a blank row and that one.
#define ASCII_FIRST 0x20u
#define ASCII_GLYPHS 95u
enum { ROW_BLANK, ROW_LAST, ROWS_KEPT };
static bool last_row_only;
static uint8_t last_row_map[SCREEN_ROWS]; // core 1's too

// The font is copied in later (textcells_select_font): this may run before
// the flash can be read. Until then nothing of it shows: fg and bg are one.
static void use(uint16_t *new_font, uint32_t *new_decoded, unsigned rows) {
	font = new_font;
	decoded = new_decoded;
	font_row_height = 0;
	for (unsigned i = 0; i < rows * TEXTCELLS_COLS; ++i) {
		decoded[i] = 0;
	}
	cells.font = font;
	__atomic_thread_fence(__ATOMIC_SEQ_CST); // all of it before core 1 may look
	cells.decoded = decoded;
}

void textcells_use(textcells_memory_t *memory) {
	last_row_only = false;
	font_first = 0;
	font_glyphs = FONT_GLYPHS;
	use(memory->font, memory->decoded, SCREEN_ROWS);
}

// Its memory is its own, so the linker drops both from a program that never
// calls it.
void textcells_use_last_row(void) {
	static struct {
		uint16_t font[ASCII_GLYPHS * (TEXT_MAX_HEIGHT / SCREEN_ROWS)];
		uint32_t decoded[ROWS_KEPT * TEXTCELLS_COLS];
	} own;
	last_row_only = true;
	last_row_map[SCREEN_ROWS - 1] = ROW_LAST; // the others ROW_BLANK
	font_first = ASCII_FIRST;
	font_glyphs = ASCII_GLYPHS;
	use(own.font, own.decoded, ROWS_KEPT);
}

bool textcells_last_row_only(void) {
	return last_row_only;
}

void textcells_stop(void) {
	cells.decoded = NULL; // gfx_cells_line: the border's black
	__atomic_thread_fence(__ATOMIC_SEQ_CST);
}

static unsigned source_row(const cells_font_t *f, unsigned i) {
	return f->wide ? ((const uint16_t *)f->table)[i] : ((const uint8_t *)f->table)[i];
}

const uint8_t *textcells_row_map(const uint8_t *map) {
	return last_row_only ? last_row_map : map;
}

static const cells_font_t *size_font(void) {
	return &fonts[text_size()];
}

gfx_cells_t *textcells_cells(void) {
	return &cells;
}

void textcells_set_size(void) {
	if (!font) {
		textcells_use(textcells_memory());
	}
	const cells_font_t *f = size_font();
	const unsigned rh = text_row_height(), pad = (rh - f->rows) / 2;
	const uint32_t *palette = cells.palette;
	cells = (gfx_cells_t){
		.place = {
			.out_w = (uint16_t)text_width(), .out_h = (uint16_t)text_height(),
			// From the top, centered across (the raster's places).
			.x0 = (uint16_t)((text_width() - TEXTCELLS_COLS * f->width) / 2), .y0 = 0,
			.w = (uint16_t)(TEXTCELLS_COLS * f->width), .h = (uint16_t)(SCREEN_ROWS * rh),
			.xs = 1, .ys = 1, .border = 0,
		},
		.cols = TEXTCELLS_COLS, .rows = SCREEN_ROWS,
		.font = font, .font_rows = (uint8_t)rh, .glyph_w = f->width, .cell_w = f->width,
		.cursor_row = -1, .cursor_col = -1, .cursor_top = 0, .cursor_bottom = (uint8_t)(rh - 1),
		.cursor_invert = true,
		.underline_row = (uint8_t)(pad + f->rows), // the glyph's bottom row
		.decoded = decoded,
		.palette = palette,
	};
}

void textcells_select_font(void) {
	const unsigned rh = text_row_height();
	if (font_size == text_size() && font_row_height == rh) {
		return;
	}
	const cells_font_t *f = size_font();
	const unsigned rows = f->rows, pad = (rh - rows) / 2;
	const unsigned mask = (1u << f->width) - 1;
	for (unsigned i = 0; i < font_glyphs; ++i) {
		const unsigned g = font_first + i;
		const bool connector = glyph_is_connector((uint8_t)g);
		const unsigned first = source_row(f, g * rows) & mask, last = source_row(f, g * rows + rows - 1) & mask;
		uint16_t *o = &font[i * rh];
		for (unsigned sy = 0; sy < rh; ++sy) {
			unsigned bits;
			if (sy < pad) {
				bits = connector ? first : 0;
			} else if (sy < pad + rows) {
				bits = source_row(f, g * rows + sy - pad) & mask;
			} else {
				bits = connector ? last : 0;
			}
			o[sy] = (uint16_t)bits;
		}
	}
	font_size = (uint8_t)text_size();
	font_row_height = (uint8_t)rh;
}

bool textcells_decode(unsigned slot, const screen_line_t *line, bool reverse, bool blink_off) {
	textcells_select_font();
	const unsigned rh = text_row_height();
	uint32_t *d = &decoded[(last_row_only ? (unsigned)ROW_LAST : slot) * TEXTCELLS_COLS];
	bool any_blink = false;
	for (unsigned c = 0; c < TEXTCELLS_COLS; ++c) {
		const uint8_t fg = reverse ? line->bg[c] : line->fg[c], bg = reverse ? line->fg[c] : line->bg[c];
		uint8_t g = line->glyph[c];
		const uint8_t attr = line->attr[c];
		const bool blink = attr & SCREEN_ATTR_BLINK;
		any_blink |= blink;
		uint32_t flags = 0;
		if (blink && blink_off) {
			g = 0; // blank, underline too
		} else {
			// Line drawing keeps its shape in bold, so it still joins.
			if (attr & SCREEN_ATTR_BOLD && !glyph_is_connector(g)) {
				flags |= GFX_CELL_BOLD;
			}
			if (attr & SCREEN_ATTR_UNDERLINE) {
				flags |= GFX_CELL_UNDERLINE;
			}
		}
		const unsigned i = g - font_first; // wraps below it
		d[c] = gfx_cell_colors(i < font_glyphs ? i : 0, rh, fg, bg) | flags;
	}
	return any_blink;
}

void textcells_blank(unsigned slot, uint8_t color) {
	if (last_row_only) {
		return;
	}
	uint32_t *d = &decoded[slot * TEXTCELLS_COLS];
	const uint32_t blank = gfx_cell_colors(0, 0, color, color);
	for (unsigned c = 0; c < TEXTCELLS_COLS; ++c) {
		d[c] = blank;
	}
}
