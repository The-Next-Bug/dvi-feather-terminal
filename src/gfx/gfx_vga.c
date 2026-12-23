// A VGA's text modes (gfx.h's gfx_vga_text, bd adn.5.5), CGA modes and
// 16-color planar modes (gfx_vga_packed, bd adn.5.2, adn.5.3) drawn straight
// from its planes: what the card's CRTC and attribute controller do each
// scan line, on core 1, with nothing decoded ahead, so the picture needs no
// memory beyond the VGA's own.

#include "gfx.h"
#include "gfx_internal.h"

// The pixel-pair masks of two glyph bits, the first pixel the higher bit
// (a VGA glyph row's bit 7 is its leftmost pixel). Not const: core 1
// reads it.
static uint32_t msb_pairs[4] = {0, 0xffff0000u, 0x0000ffffu, 0xffffffffu};

// One cell as core 1 draws it: its 9 pixels (bit 8 the leftmost, bit 0 the
// ninth column) and its colors.
typedef struct {
	unsigned bits;
	uint32_t ff, bb;
} vga_cell_t;

// The line's state, worked out once.
typedef struct {
	const uint32_t *planes, *colors;
	uint32_t mask, limit, row, font_a, font_b;
	int cursor; // the column the cursor covers on this line, or -1
	bool underline, blink_attr, blink_hidden, dup;
} vga_run_t;

static inline __attribute__((always_inline)) vga_cell_t cell_at(const vga_run_t *r, unsigned col) {
	const uint32_t w = r->planes[(r->row + col) & r->mask];
	const unsigned ch = w & 255u, at = w >> 8 & 255u;
	unsigned fg = at & 15u, bg = at >> 4;
	if (r->blink_attr) {
		bg &= 7u;
		if (at & 0x80u && r->blink_hidden) {
			fg = bg;
		}
	}
	const uint32_t ga = (at & 8u ? r->font_b : r->font_a) + ch * GFX_VGA_GLYPH_ROWS;
	unsigned bits = ga < r->limit ? (r->planes[ga] >> 15 & 0x1feu) : 0;
	if (r->dup && ch - 0xc0u < 0x20u) {
		bits |= bits >> 1 & 1u; // line graphics: the eighth column again
	}
	// The VGA underlines foreground x001 on background x000 (blink and
	// intensity aside); the cursor's lines are all foreground.
	if ((r->underline && (at & 0x77u) == 0x01u) || (int)col == r->cursor) {
		bits = 0x1ffu;
	}
	return (vga_cell_t){bits, r->colors[fg], r->colors[bg]};
}

// Two pixels, the higher of the two bits at shift the first.
static inline __attribute__((always_inline)) uint32_t pixel_pair(const vga_cell_t *c, unsigned shift) {
	return c->bb ^ ((c->bb ^ c->ff) & msb_pairs[c->bits >> shift & 3u]);
}

// Cells doubled across (40 columns: xs 2), cw pixels each (a constant in
// each caller): a pixel is a whole word.
static inline __attribute__((always_inline)) uint32_t *doubled_cells(const vga_run_t *r, uint32_t *w, unsigned n,
	unsigned cw) {
	for (unsigned col = 0; col < n; ++col) {
		const vga_cell_t c = cell_at(r, col);
		const uint32_t diff = c.ff ^ c.bb;
#pragma GCC unroll 9
		for (unsigned x = 0; x < cw; ++x) {
			w[x] = c.bb ^ (diff & (0u - (c.bits >> (8u - x) & 1u)));
		}
		w += cw;
	}
	return w;
}

void gfx_vga_text_line(void *ctx, uint32_t *px, const uint32_t *prev, unsigned y) {
	const gfx_vga_text_t *g = ctx;
	const gfx_place_t *p = &g->place;
	uint16_t *o = (uint16_t *)(void *)px;
	unsigned gy;
	if (!gfx_line_start(p, px, prev, y, &gy)) {
		return;
	}
	const unsigned char_h = g->char_h;
	const unsigned trow = char_h ? gy / char_h : 0, frow = gy - trow * char_h;
	if (!char_h || trow >= g->rows) {
		gfx_fill(o, p->x0, p->out_w, p->border);
		return;
	}
	const unsigned cw = g->cell_w, xs = p->xs, n = gfx_visible(p, g->cols, cw);
	const bool cursor_line = !g->cursor_hidden && (int)trow == g->cursor_row && frow >= g->cursor_top &&
		frow <= g->cursor_bottom;
	const vga_run_t r = {
		.planes = g->planes,
		.colors = g->colors,
		.mask = g->mask,
		.limit = g->addresses,
		.row = g->start + trow * g->stride,
		.font_a = g->font_a + frow,
		.font_b = g->font_b + frow,
		.cursor = cursor_line ? g->cursor_col : -1,
		.underline = frow + 1u == g->underline_row,
		.blink_attr = g->blink_attr,
		.blink_hidden = g->blink_hidden,
		.dup = cw == 9 && g->line_dup,
	};
	uint16_t *q = o + p->x0;
	if (xs == 1 && cw == 8) {
		uint32_t *w = (uint32_t *)(void *)q;
		for (unsigned col = 0; col < n; ++col) {
			const vga_cell_t c = cell_at(&r, col);
			w[0] = pixel_pair(&c, 7);
			w[1] = pixel_pair(&c, 5);
			w[2] = pixel_pair(&c, 3);
			w[3] = pixel_pair(&c, 1);
			w += 4;
		}
		q = (uint16_t *)(void *)w;
	} else if (xs == 1 && cw == 9 && !(n & 1)) {
		// Two cells, 18 pixels, in 9 words: the middle one the first's
		// ninth pixel and the second's first.
		uint32_t *w = (uint32_t *)(void *)q;
		for (unsigned col = 0; col < n; col += 2) {
			const vga_cell_t a = cell_at(&r, col), b = cell_at(&r, col + 1);
			w[0] = pixel_pair(&a, 7);
			w[1] = pixel_pair(&a, 5);
			w[2] = pixel_pair(&a, 3);
			w[3] = pixel_pair(&a, 1);
			w[4] = ((a.bits & 1u ? a.ff : a.bb) & 0xffffu) | ((b.bits & 0x100u ? b.ff : b.bb) & 0xffff0000u);
			w[5] = pixel_pair(&b, 6);
			w[6] = pixel_pair(&b, 4);
			w[7] = pixel_pair(&b, 2);
			w[8] = pixel_pair(&b, 0);
			w += 9;
		}
		q = (uint16_t *)(void *)w;
	} else if (xs == 2 && cw == 9) {
		q = (uint16_t *)(void *)doubled_cells(&r, (uint32_t *)(void *)q, n, 9);
	} else if (xs == 2 && cw == 8) {
		q = (uint16_t *)(void *)doubled_cells(&r, (uint32_t *)(void *)q, n, 8);
	} else {
		// Odd cases: a pixel at a time.
		for (unsigned col = 0; col < n; ++col) {
			const vga_cell_t c = cell_at(&r, col);
			for (unsigned x = 0; x < cw; ++x) {
				const uint16_t px16 = (uint16_t)(c.bits >> (8u - x) & 1u ? c.ff : c.bb);
				for (unsigned s = 0; s < xs; ++s) {
					*q++ = px16;
				}
			}
		}
	}
	gfx_fill(o, (unsigned)(q - o), p->out_w, p->border);
}

void gfx_vga_packed_colors(gfx_vga_packed_t *g, const uint32_t colors[16]) {
	bool same = true;
	for (unsigned i = 0; i < 16; ++i) {
		same &= g->colors[i] == colors[i];
		g->colors[i] = colors[i];
	}
	if (same) {
		return; // all 0 (black) to begin with, as pairs
	}
	for (unsigned i = 0; i < 256; ++i) {
		unsigned left = 0, right = 0;
		for (unsigned p = 0; p < 4; ++p) {
			right |= (i >> 2 * p & 1u) << p;
			left |= (i >> (2 * p + 1) & 1u) << p;
		}
		g->pairs[i] = (colors[left] & 0xffffu) | (colors[right] & 0xffff0000u);
	}
}

// The planes' bits of two pixels, at shift in each byte of v, side by side:
// an index of gfx_vga_packed_t's pairs. The product's bytes add up without
// carries: each plane's two bits land in places of their own.
static inline __attribute__((always_inline)) uint32_t planar_pair(uint32_t v, unsigned shift) {
	return (v >> shift & 0x03030303u) * 0x01041040u >> 24;
}

void gfx_vga_packed_line(void *ctx, uint32_t *px, const uint32_t *prev, unsigned y) {
	const gfx_vga_packed_t *g = ctx;
	const gfx_place_t *p = &g->place;
	uint16_t *o = (uint16_t *)(void *)px;
	unsigned gy;
	if (!gfx_line_start(p, px, prev, y, &gy)) {
		return;
	}
	const unsigned char_h = g->char_h, cols = g->cols;
	if (!char_h || !cols) {
		gfx_fill(o, p->x0, p->out_w, p->border);
		return;
	}
	const unsigned row = gy / char_h, xs = p->xs, n = gfx_visible(p, cols, 8);
	const uint32_t *planes = g->planes, *colors = g->colors;
	const uint32_t bank = (gy - row * char_h) & 1u ? g->bank : 0, keep = g->mask & ~g->bank;
	uint32_t a = g->start + row * g->stride;
	uint32_t *w = (uint32_t *)(void *)(o + p->x0);
	if (g->bpp == 2 && xs == 2) {
		// 320 pixels, a word each.
		for (unsigned col = 0; col < n; ++col, ++a) {
			const uint32_t v = planes[(a & keep) | bank];
#pragma GCC unroll 4
			for (unsigned x = 0; x < 4; ++x) {
				w[x] = colors[v >> (6u - 2u * x) & 3u];
				w[x + 4] = colors[v >> (14u - 2u * x) & 3u];
			}
			w += 8;
		}
	} else if (g->bpp == 1 && xs == 1) {
		// 640 pixels, two a word.
		const uint32_t bb = colors[0], diff = colors[1] ^ bb;
		for (unsigned col = 0; col < n; ++col, ++a) {
			const uint32_t v = planes[(a & keep) | bank];
			w[0] = bb ^ (diff & msb_pairs[v >> 6 & 3u]);
			w[1] = bb ^ (diff & msb_pairs[v >> 4 & 3u]);
			w[2] = bb ^ (diff & msb_pairs[v >> 2 & 3u]);
			w[3] = bb ^ (diff & msb_pairs[v & 3u]);
			w += 4;
		}
	} else if (g->bpp == 4 && xs == 1) {
		// 640 pixels of 16 colors, two a word.
		const uint32_t *pairs = g->pairs;
		for (unsigned col = 0; col < n; ++col, ++a) {
			const uint32_t v = planes[(a & keep) | bank];
			w[0] = pairs[planar_pair(v, 6)];
			w[1] = pairs[planar_pair(v, 4)];
			w[2] = pairs[planar_pair(v, 2)];
			w[3] = pairs[planar_pair(v, 0)];
			w += 4;
		}
	} else if (g->bpp == 4 && xs == 2) {
		// 320 pixels, a word each.
		const uint32_t *pairs = g->pairs;
		for (unsigned col = 0; col < n; ++col, ++a) {
			const uint32_t v = planes[(a & keep) | bank];
#pragma GCC unroll 4
			for (unsigned x = 0; x < 4; ++x) {
				const uint32_t two = pairs[planar_pair(v, 6u - 2u * x)];
				w[2 * x] = (two & 0xffffu) | two << 16;
				w[2 * x + 1] = (two & 0xffff0000u) | two >> 16;
			}
			w += 8;
		}
	} else {
		// Odd cases (a program's own dot clock): a pixel at a time.
		const unsigned bpp = g->bpp, pmask = (1u << bpp) - 1u;
		uint16_t *q = (uint16_t *)(void *)w;
		for (unsigned col = 0; col < n; ++col, ++a) {
			const uint32_t all = planes[(a & keep) | bank];
			const uint32_t v = bpp == 2 ? (all & 255u) << 8 | (all >> 8 & 255u) : all & 255u;
			for (unsigned x = 0; x < 8; ++x) {
				const uint32_t two = planar_pair(all, 6u - (x & 6u));
				const uint16_t c = bpp == 4 ? (uint16_t)(g->pairs[two] >> (x & 1u) * 16u)
					: (uint16_t)colors[v >> bpp * (7u - x) & pmask];
				for (unsigned s = 0; s < xs; ++s) {
					*q++ = c;
				}
			}
		}
		w = (uint32_t *)(void *)q; // 8 pixels a column: whole words
	}
	gfx_fill(o, (unsigned)((uint16_t *)(void *)w - o), p->out_w, p->border);
}

void gfx_vga_line(void *ctx, uint32_t *px, const uint32_t *prev, unsigned y) {
	gfx_vga_t *g = ctx;
	if (g->packed_shown) {
		gfx_vga_packed_line(&g->packed, px, prev, y);
	} else {
		gfx_vga_text_line(&g->text, px, prev, y);
	}
}
