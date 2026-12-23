#include "trs80_picture.h"

#include <stddef.h>

#include "dvt_macros.h"
#include "trs80.h"
#include "trs80_font.h"

#define CELL_ROWS_MAX 12

#define NORMAL 0x01 // attributes: the text's color on the background
#define INVERSE 0x10

static uint16_t lut[16] = {0x0000, 0xffff};

// Cells of w x h pixels and what each pixel is in the output.
typedef struct {
	const uint16_t *font;
	uint8_t w, h, xs, ys;
} cells_t;

// The first whose picture fits; the last is for any output.
static const cells_t tube_64[] = {{trs80_font_8x12, 8, 12, 2, 3}, {trs80_font_8x12, 8, 12, 1, 2}};
static const cells_t tube_80[] = {{trs80_font_8x10, 8, 10, 1, 2}};
static const cells_t stretched_64[] = {
	{trs80_font_8x12, 8, 12, 2, 3}, {trs80_font_6x12, 6, 12, 2, 3}, {trs80_font_10x12, 10, 12, 1, 2},
};
static const cells_t stretched_80[] = {
	{trs80_font_6x12, 6, 12, 2, 2}, {trs80_font_10x12, 10, 12, 1, 2}, {trs80_font_9x10, 9, 10, 1, 2},
	{trs80_font_8x10, 8, 10, 1, 2},
};

static uint16_t font[TRS80_GLYPHS * CELL_ROWS_MAX];
_Static_assert(TRS80_GLYPHS * CELL_ROWS_MAX <= GFX_CELL_OFFSET_LIMIT, "glyph offsets fit gfx_cells' words");
static const uint16_t *font_from; // which of them
static uint32_t codes[256];
static uint32_t decoded[80 * 24];

static unsigned out_w, out_h;
static trs80_picture_look_t look = {.color = 0xffff};
static bool look_changed;

// The layout core 1 draws from, and the next, which is core 0's until it
// posts it and again once core 1 has taken it.
static gfx_cells_t live, next;
static volatile uint32_t posted, taken;
static trs80_video_t shown; // what next is for

bool trs80_picture_status(unsigned h, unsigned row_h) {
	return h >= 480 + row_h;
}

static void copy_font(const uint16_t *from, unsigned rows) {
	if (from == font_from) {
		return;
	}
	font_from = from;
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

static const cells_t *choose_cells(bool cols80, unsigned cols, unsigned rows, unsigned height) {
	const cells_t *c = cols80 ? tube_80 : tube_64;
	unsigned n = cols80 ? COUNT(tube_80) : COUNT(tube_64);
	if (look.stretch) {
		c = cols80 ? stretched_80 : stretched_64;
		n = cols80 ? COUNT(stretched_80) : COUNT(stretched_64);
	}
	for (; n > 1 && (cols * c->w * c->xs > out_w || rows * c->h * c->ys > height); --n) {
		++c;
	}
	return c;
}

// next for this mode and look.
static void make_layout(const trs80_video_t *v) {
	const unsigned cols = v->cols80 ? 80 : 64, rows = v->cols80 ? 24 : 16;
	const unsigned height = out_h - look.bottom;
	const cells_t *cells = choose_cells(v->cols80, cols, rows, height);
	copy_font(cells->font, cells->h);
	make_codes(v, cells->h);
	lut[1] = look.color;
	const unsigned step = v->wide ? 2 : 1;
	next = (gfx_cells_t){
		.mem = v->mem, .mem_mask = TRS80_VIDEO_SIZE - 1, .start = v->start,
		.cols = (uint16_t)(cols / step), .rows = (uint16_t)rows, .stride = (uint16_t)cols,
		.cell_bytes = (uint8_t)step, .codes = codes,
		.font = font, .font_rows = cells->h, .glyph_w = cells->w, .cell_w = cells->w,
		.cursor_row = -1, .cursor_col = -1, .lut = lut, .decoded = decoded,
	};
	gfx_place_center(&next.place, out_w, height, cols / step * cells->w, rows * cells->h, cells->xs * step,
		cells->ys);
	next.place.out_h = (uint16_t)out_h;
	next.place.border = lut[0];
	shown = *v;
	look_changed = false;
}

void trs80_picture_look(const trs80_picture_look_t *l) {
	look = *l;
	look_changed = true;
}

gfx_cells_t *trs80_picture_init(unsigned w, unsigned h) {
	out_w = w;
	out_h = h;
	const trs80_video_t v = trs80_video();
	make_layout(&v);
	gfx_cells_refresh(&next);
	live = next;
	taken = posted = 0;
	return &live;
}

void trs80_picture_update(void) {
	const trs80_video_t v = trs80_video();
	const bool same = !look_changed && v.cols80 == shown.cols80 && v.inverse == shown.inverse && v.wide == shown.wide &&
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
