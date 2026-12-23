#include "picture.h"

#include <stdio.h>

#include "gfx.h"
#include "palette.h"
#include "textcells.h"

static uint32_t lines[TEXT_MAX_HEIGHT][RASTER_LINE_WORDS];

const uint32_t (*picture_compose(const picture_t *p))[RASTER_LINE_WORDS] {
	static uint16_t table[PALETTE_SIZE];
	static uint32_t words[PALETTE_SIZE];
	static raster_line_t raster[SCREEN_ROWS];
	palette_build(table, p->hue, p->mono);
	for (unsigned c = 0; c < PALETTE_SIZE; ++c) {
		words[c] = table[c] | (uint32_t)table[c] << 16;
	}
	const screen_t *s = p->screen;
	const raster_layout_t layout = raster_layout(s->cols);
	gfx_cells_t *cells = NULL;
	if (p->cells) {
		textcells_set_size();
		cells = textcells_cells();
		cells->palette = words;
		for (unsigned row = 0; row < SCREEN_ROWS; ++row) {
			textcells_decode(row, screen_line(s, row), s->reverse_rows >> row & 1, false);
		}
	} else {
		raster_select_font(layout);
		for (unsigned row = 0; row < SCREEN_ROWS; ++row) {
			raster_render_line(&raster[row], screen_line(s, row), layout,
				s->reverse_rows >> row & 1 ? RASTER_REVERSE : 0);
		}
	}
	if (p->guest && p->guest->frame) {
		p->guest->frame(p->guest->ctx, p->frame_no);
	}
	bool guest_prev = false;
	for (unsigned y = 0; y < text_height(); ++y) {
		const unsigned row = y / text_row_height();
		uint32_t *px = lines[y];
		if (p->guest && (row >= SCREEN_ROWS || !(p->text_rows >> row & 1))) {
			p->guest->line(p->guest->ctx, px, guest_prev ? lines[y - 1] : NULL, y);
			guest_prev = true;
			continue;
		}
		guest_prev = false;
		if (row >= SCREEN_ROWS) { // below the last row
			for (unsigned i = 0; i < text_width() / 2; ++i) {
				px[i] = 0;
			}
			continue;
		}
		int cursor_col = p->cursor && s->cursor_visible && row == s->cursor_row ? (int)s->cursor_col : -1;
		if (cells) {
			cells->cursor_row = (int16_t)s->cursor_row;
			cells->cursor_col = (int16_t)cursor_col;
			gfx_cells_line(cells, px, NULL, y);
			continue;
		}
		raster_compose(px, &raster[row], layout, raster_stored_row(layout, y % text_row_height()), cursor_col, words);
	}
	return (const uint32_t (*)[RASTER_LINE_WORDS])lines;
}

uint16_t picture_pixel(unsigned x, unsigned y) {
	return (uint16_t)(lines[y][x / 2] >> 16 * (x & 1));
}

bool picture_write(const picture_t *p, const char *path) {
	FILE *f = fopen(path, "wb");
	if (!f) {
		return false;
	}
	(void)picture_compose(p);
	fprintf(f, "P6\n%u %u\n255\n", text_width(), text_height());
	for (unsigned y = 0; y < text_height(); ++y) {
		for (unsigned x = 0; x < text_width(); ++x) {
			unsigned v = picture_pixel(x, y);
			unsigned r = v >> 11 & 0x1f, g = v >> 5 & 0x3f, b = v & 0x1f;
			fputc((int)(r << 3 | r >> 2), f);
			fputc((int)(g << 2 | g >> 4), f);
			fputc((int)(b << 3 | b >> 2), f);
		}
	}
	bool ok = !ferror(f);
	return fclose(f) == 0 && ok;
}
