// textcells (bd adn.20): the screen's rows as cells for gfx_cells_line
// look as the raster draws them, pixel for pixel, at every size; bold
// cells, which the raster draws in a bold face, are the normal glyph
// emboldened.
#include <stdio.h>
#include <string.h>

#include "gfx.h"
#include "raster.h"
#include "screen.h"
#include "test.h"
#include "textcells.h"
#include "textrows.h"

static screen_t screen = {.lines = SCREEN_LINES};
static raster_line_t raster[SCREEN_ROWS];
static uint32_t colors[256];
static uint32_t by_raster[TEXT_MAX_WIDTH / 2], by_cells[TEXT_MAX_WIDTH / 2];

// Color c: 0x8000 + c, never the border's 0.
static void colors_init(void) {
	for (unsigned c = 0; c < 256; ++c) {
		colors[c] = (0x8000u + c) * 0x10001u;
	}
}

// Every glyph, many colors; attributes by row.
static void fill_screen(uint8_t row_attr[SCREEN_ROWS]) {
	screen_init(&screen, 80, 7, 0);
	for (unsigned r = 0; r < SCREEN_ROWS; ++r) {
		for (unsigned c = 0; c < 80; ++c) {
			unsigned g = (r * 80 + c) & 255;
			screen_put_attr(&screen, c, r, (uint8_t)g, (uint8_t)(r * 7 + c), (uint8_t)(200 + c % 50 + r),
				row_attr[r]);
		}
	}
	// A box of line drawing across rows, to join between them.
	for (unsigned r = 18; r < 22; ++r) {
		screen_put(&screen, 40, r, GLYPH_DEC_GRAPHICS('x'), 15, 1);
		screen_put(&screen, 41, r, GLYPH_DOUBLE_V, 15, 1);
		screen_put(&screen, 42, r, GLYPH_SHADE_MEDIUM, 15, 1);
	}
	screen_set_reverse_rows(&screen, 1u << 7 | 1u << 20);
	screen.cursor_visible = true;
	screen.cursor_row = 9;
	screen.cursor_col = 33;
	// Rotate the slots: row r shows slot r + 1.
	screen_scroll_up(&screen, 0, SCREEN_ROWS - 1, 7, 0);
	for (unsigned c = 0; c < 80; ++c) {
		screen_put(&screen, c, SCREEN_ROWS - 1, (uint8_t)('A' + c % 26), 3, 4);
	}
}

// Both renderers' state from the screen, blink phase off or on.
static void render_both(bool blink_off) {
	const raster_layout_t layout = raster_layout(screen.cols);
	textcells_set_size();
	gfx_cells_t *g = textcells_cells();
	g->palette = colors;
	g->row_map = screen.row_map;
	g->cursor_row = (int16_t)screen.cursor_row;
	g->cursor_col = (int16_t)screen.cursor_col;
	for (unsigned row = 0; row < SCREEN_ROWS; ++row) {
		const unsigned slot = screen.row_map[row];
		const bool reverse = screen.reverse_rows >> row & 1;
		raster_render_line(&raster[slot], &screen.lines[slot], layout,
			(reverse ? RASTER_REVERSE : 0) | (blink_off ? RASTER_BLINK_OFF : 0));
		textcells_decode(slot, &screen.lines[slot], reverse, blink_off);
	}
}

static void line_both(unsigned y) {
	const raster_layout_t layout = raster_layout(screen.cols);
	const unsigned rh = text_row_height(), row = y / rh;
	memset(by_raster, 0xa5, sizeof by_raster);
	memset(by_cells, 0x5a, sizeof by_cells);
	raster_compose(by_raster, &raster[screen.row_map[row]], layout, raster_stored_row(layout, y - row * rh),
		row == screen.cursor_row ? (int)screen.cursor_col : -1, colors);
	gfx_cells_line(textcells_cells(), by_cells, NULL, y);
}

static const unsigned sizes[][2] = {{640, 480}, {720, 400}, {720, 576}, {800, 600}, {1024, 600}};

// Every pixel of every text row, at each size and blink phase.
static void test_same_as_raster(void) {
	colors_init();
	uint8_t attr[SCREEN_ROWS] = {0};
	attr[3] = SCREEN_ATTR_UNDERLINE;
	attr[5] = SCREEN_ATTR_BLINK;
	attr[6] = SCREEN_ATTR_BLINK | SCREEN_ATTR_UNDERLINE;
	attr[11] = SCREEN_ATTR_UNDERLINE;
	for (unsigned s = 0; s < sizeof sizes / sizeof sizes[0]; ++s) {
		text_set_size(sizes[s][0], sizes[s][1]);
		for (unsigned phase = 0; phase < 2; ++phase) {
			fill_screen(attr);
			render_both(phase);
			unsigned bad = 0;
			for (unsigned y = 0; y < SCREEN_ROWS * text_row_height(); ++y) {
				line_both(y);
				for (unsigned i = 0; i < text_width() / 2; ++i) {
					if (by_raster[i] != by_cells[i] && bad++ < 4) {
						printf("  %ux%u phase %u: y %u word %u: raster %08x cells %08x\n", sizes[s][0],
							sizes[s][1], phase, y, i, (unsigned)by_raster[i], (unsigned)by_cells[i]);
					}
				}
			}
			CHECK_EQ(bad, 0u);
		}
	}
}

// With the last row only (bd adn.30.11): that row as before, its ASCII at
// least, all else blank, whatever slot it is in; then all of it again.
static void test_last_row_only(void) {
	colors_init();
	const uint8_t plain[SCREEN_ROWS] = {0};
	static textcells_memory_t other;
	for (unsigned s = 0; s < sizeof sizes / sizeof sizes[0]; ++s) {
		text_set_size(sizes[s][0], sizes[s][1]);
		const unsigned rh = text_row_height(), last = SCREEN_ROWS - 1;
		uint8_t attr[SCREEN_ROWS];
		memcpy(attr, plain, sizeof attr);
		fill_screen(attr);
		screen.cursor_visible = false;
		screen.cursor_row = 0;
		for (unsigned c = 0; c < 80; ++c) {
			screen_put(&screen, c, last, (uint8_t)(' ' + c), 3, 4);
		}
		render_both(false);
		textcells_cells()->cursor_col = -1;
		static uint32_t want[24][TEXT_MAX_WIDTH / 2];
		for (unsigned y = 0; y < rh; ++y) {
			gfx_cells_line(textcells_cells(), want[y], NULL, last * rh + y);
		}

		textcells_stop();
		gfx_cells_line(textcells_cells(), by_cells, NULL, last * rh + rh / 2);
		for (unsigned i = 0; i < text_width() / 2; ++i) {
			CHECK_EQ(by_cells[i], 0u);
		}
		textcells_use_last_row();
		CHECK(textcells_last_row_only());
		const uint8_t *map = textcells_row_map(screen.row_map);
		textcells_cells()->row_map = map;
		textcells_blank(screen.row_map[3], 9); // a scroll's: no such row now
		textcells_decode(screen.row_map[last], screen_line(&screen, last), false, false);
		unsigned bad = 0;
		for (unsigned y = 0; y < SCREEN_ROWS * rh; ++y) {
			gfx_cells_line(textcells_cells(), by_cells, NULL, y);
			if (y >= last * rh) {
				bad += memcmp(by_cells, want[y - last * rh], text_width() * 2) != 0;
				continue;
			}
			const uint16_t *px = (const uint16_t *)(const void *)by_cells;
			const unsigned cw = textcells_cells()->cell_w, x0 = textcells_cells()->place.x0;
			for (unsigned x = 0; x < 80 * cw; ++x) {
				bad += px[x0 + x] != 0x8000u; // color 0
			}
		}
		CHECK_EQ(bad, 0u);

		textcells_use(&other);
		CHECK(!textcells_last_row_only());
		CHECK(textcells_row_map(screen.row_map) == screen.row_map);
		render_both(false);
		textcells_cells()->cursor_col = -1;
		for (unsigned y = 0; y < rh; ++y) {
			gfx_cells_line(textcells_cells(), by_cells, NULL, last * rh + y);
			bad += memcmp(by_cells, want[y], text_width() * 2) != 0;
		}
		CHECK_EQ(bad, 0u);
	}
}

// Bold cells: each pixel of the normal glyph also to its right; the cells
// around unchanged. Line drawing stays as it is.
static void test_bold(void) {
	colors_init();
	uint8_t plain[SCREEN_ROWS] = {0}, bold[SCREEN_ROWS] = {0};
	bold[12] = SCREEN_ATTR_BOLD; // row 12 shows slot 13: filled as row 13
	bold[13] = SCREEN_ATTR_BOLD;
	for (unsigned s = 0; s < sizeof sizes / sizeof sizes[0]; ++s) {
		text_set_size(sizes[s][0], sizes[s][1]);
		const unsigned rh = text_row_height(), cw = text_width() / 80, x0 = (text_width() - 80 * cw) / 2;
		static uint16_t normal[SCREEN_ROWS * 24][TEXT_MAX_WIDTH];
		fill_screen(plain);
		render_both(false);
		for (unsigned y = 0; y < SCREEN_ROWS * rh; ++y) {
			gfx_cells_line(textcells_cells(), by_cells, NULL, y);
			memcpy(normal[y], by_cells, text_width() * 2);
		}
		fill_screen(bold);
		render_both(false);
		unsigned bad = 0;
		for (unsigned y = 0; y < SCREEN_ROWS * rh; ++y) {
			gfx_cells_line(textcells_cells(), by_cells, NULL, y);
			const uint16_t *px = (const uint16_t *)(const void *)by_cells;
			const unsigned row = y / rh;
			for (unsigned x = 0; x < text_width(); ++x) {
				uint16_t want = normal[y][x];
				const unsigned c = (x - x0) / cw, cx = (x - x0) % cw;
				const screen_line_t *l = screen_line(&screen, row);
				const bool in_cell = x >= x0 && c < 80;
				const bool emboldened = in_cell && row != screen.cursor_row && l->attr[c] & SCREEN_ATTR_BOLD &&
					!glyph_is_connector(l->glyph[c]) && !(screen.reverse_rows >> row & 1);
				if (emboldened && cx > 0 && normal[y][x - 1] == colors[l->fg[c]] >> 16) {
					want = (uint16_t)(colors[l->fg[c]] >> 16);
				}
				if (px[x] != want && bad++ < 4) {
					printf("  %ux%u: y %u x %u: %04x, want %04x\n", sizes[s][0], sizes[s][1], y, x, px[x], want);
				}
			}
		}
		CHECK_EQ(bad, 0u);
	}
}

// A recycled slot is blank in its color at once.
static void test_blank(void) {
	colors_init();
	text_set_size(800, 600);
	uint8_t attr[SCREEN_ROWS] = {0};
	attr[4] = SCREEN_ATTR_BOLD;
	fill_screen(attr);
	render_both(false);
	textcells_cells()->row_map = NULL;
	textcells_blank(3, 9); // slot 3, filled as row 4 (bold)
	textcells_cells()->cursor_row = -1;
	for (unsigned y = 3 * 24; y < 4 * 24; ++y) {
		gfx_cells_line(textcells_cells(), by_cells, NULL, y);
		for (unsigned i = 0; i < 400; ++i) {
			CHECK_EQ(by_cells[i], colors[9]);
		}
	}
}

int main(void) {
	RUN(test_same_as_raster);
	RUN(test_bold);
	RUN(test_last_row_only);
	RUN(test_blank);
	return tests_done();
}
