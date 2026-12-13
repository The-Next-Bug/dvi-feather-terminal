#include "trs80_picture.h"

#include <stddef.h>

#include "trs80.h"
#include "trs80_font.h"

#define CELL_W 8
#define ROWS_64 12 // lines of a cell, at 64x16 and at 80x24
#define ROWS_80 10

#define NORMAL 0x01 // attributes: the text's color on the background
#define INVERSE 0x10

static uint16_t lut[16] = {0x0000, 0xffff};

static uint16_t font[TRS80_GLYPHS * ROWS_64];
static uint32_t codes[256];
static uint32_t decoded[80 * 24];

static unsigned out_w, out_h, out_bottom;

// The layout core 1 draws from, and the next, which is core 0's until it
// posts it and again once core 1 has taken it.
static gfx_cells_t live, next;
static volatile uint32_t posted, taken;
static trs80_video_t shown; // what next is for

bool trs80_picture_status(unsigned h, unsigned row_h) {
	return h >= 480 + row_h;
}

static void copy_font(const uint16_t *from, unsigned rows) {
	for (unsigned i = 0; i < TRS80_GLYPHS * rows; ++i) {
		font[i] = from[i];
	}
}

// What each code shows.
static void make_codes(const trs80_video_t *v, unsigned rows) {
	for (unsigned c = 0; c < 256; ++c) {
		unsigned glyph = c, attr = NORMAL;
		if (v->inverse && c >= 0x80) {
			glyph = c - 0x80;
			attr = INVERSE;
		} else if (v->alternate && c >= 0xc0) {
			glyph = c + TRS80_GLYPH_ALTERNATE;
		}
		codes[c] = gfx_cell_word(glyph, rows, attr);
	}
}

// next for this mode; shown is the one before.
static void make_layout(const trs80_video_t *v) {
	const unsigned cell_rows = v->cols80 ? ROWS_80 : ROWS_64;
	const unsigned cols = v->cols80 ? 80 : 64, rows = v->cols80 ? 24 : 16;
	if (!next.font || v->cols80 != shown.cols80) {
		copy_font(v->cols80 ? trs80_font_10 : trs80_font_12, cell_rows);
	}
	make_codes(v, cell_rows);
	const unsigned step = v->wide ? 2 : 1;
	const unsigned height = out_h - out_bottom;
	const bool large = !v->cols80 && out_w >= 1024 && height >= 576;
	next = (gfx_cells_t){
		.mem = v->mem, .mem_mask = TRS80_VIDEO_SIZE - 1, .start = v->start,
		.cols = (uint16_t)(cols / step), .rows = (uint16_t)rows, .stride = (uint16_t)cols,
		.cell_bytes = (uint8_t)step, .codes = codes,
		.font = font, .font_rows = (uint8_t)cell_rows, .glyph_w = CELL_W, .cell_w = CELL_W,
		.cursor_row = -1, .cursor_col = -1, .lut = lut, .decoded = decoded,
	};
	gfx_place_center(&next.place, out_w, height, cols / step * CELL_W, rows * cell_rows, (large ? 2 : 1) * step,
		large ? 3 : 2);
	next.place.out_h = (uint16_t)out_h;
	next.place.border = lut[0];
	shown = *v;
}

gfx_cells_t *trs80_picture_init(unsigned w, unsigned h, unsigned bottom) {
	out_w = w;
	out_h = h;
	out_bottom = bottom;
	const trs80_video_t v = trs80_video();
	next.font = NULL;
	make_layout(&v);
	gfx_cells_refresh(&next);
	live = next;
	taken = posted = 0;
	return &live;
}

void trs80_picture_update(void) {
	const trs80_video_t v = trs80_video();
	const bool same = v.cols80 == shown.cols80 && v.inverse == shown.inverse && v.wide == shown.wide &&
		v.alternate == shown.alternate;
	if (!same && taken == posted) { // else core 1 may be copying it: next time
		make_layout(&v);
		gfx_cells_refresh(&next);
		__atomic_thread_fence(__ATOMIC_RELEASE);
		posted = posted + 1;
		return;
	}
	next.start = v.start; // only refresh's
	gfx_cells_refresh(&next);
}

void trs80_picture_frame(void *ctx, uint32_t frame_no) {
	(void)ctx;
	(void)frame_no;
	const uint32_t p = posted;
	if (p != taken) {
		__atomic_thread_fence(__ATOMIC_ACQUIRE);
		live = next;
		__atomic_thread_fence(__ATOMIC_RELEASE);
		taken = p;
	}
}

char trs80_picture_char(unsigned col, unsigned row) {
	const trs80_video_t v = trs80_video();
	const unsigned cols = v.cols80 ? 80 : 64;
	if (col >= cols || row >= (v.cols80 ? 24u : 16u)) {
		return 0;
	}
	const uint8_t c = v.mem[(v.start + row * cols + col) % TRS80_VIDEO_SIZE];
	return (char)(c ? c : ' ');
}
