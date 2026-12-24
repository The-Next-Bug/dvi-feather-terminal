// A VGA's text modes (gfx.h's gfx_vga_text, bd adn.5.5) and graphics modes
// (gfx_vga_packed, bd adn.5.2, adn.5.3, adn.5.4) drawn straight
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

// Cells from to to (exclusive) at q, cw pixels each, xs times across, a
// pixel at a time: the cursor's cell, and the odd cases.
static __attribute__((noinline)) uint16_t *any_cells(const vga_run_t *r, uint16_t *q, unsigned from, unsigned to,
	unsigned cw, unsigned xs) {
	for (unsigned col = from; col < to; ++col) {
		const vga_cell_t c = cell_at(r, col);
		for (unsigned x = 0; x < cw; ++x) {
			const uint16_t px16 = (uint16_t)(c.bits >> (8u - x) & 1u ? c.ff : c.bb);
			for (unsigned s = 0; s < xs; ++s) {
				*q++ = px16;
			}
		}
	}
	return q;
}

// The usual cases go through these: a cell's work is what costs (80 of
// them a line), so what holds for the whole line is decided before it, the
// cursor is drawn over it afterwards, and an attribute's colors are worked
// out again only where the attribute changes (bd adn.5.17). Each is its own
// function: inlined together, they leave the compiler no registers.
typedef struct {
	// An attribute's colors for two pixels, by their bits, the first
	// pixel's the higher (attribute_pairs). First here: the loops' pointer
	// to this is then the table's too, an instruction less for each pair.
	uint32_t pairs[4];
	const uint32_t *cells;  // the row's, one after the other
	const uint8_t *glyphs;  // font A's glyph 0's row, in plane 2
	uint32_t to_b;          // bytes from there to font B's
	const uint32_t *colors;
	unsigned bg_mask, hide; // of an attribute: its background, what hides the glyph now
	unsigned dup;           // the character code's top three bits that repeat
	                        // their eighth column; 8: none
	bool underline;         // on this line
} fast_run_t;

static inline __attribute__((always_inline)) void attribute_pairs(fast_run_t *r, unsigned at) {
	unsigned fg = at & 15u;
	const unsigned bg = at >> 4 & r->bg_mask;
	if (at & r->hide) {
		fg = bg;
	}
	const uint32_t f = r->colors[fg];
	// Underlined: all foreground, whatever the glyph.
	const uint32_t b = r->underline && (at & 0x77u) == 0x01u ? f : r->colors[bg];
	r->pairs[0] = b;
	r->pairs[1] = (b & 0xffffu) | (f & 0xffff0000u);
	r->pairs[2] = (f & 0xffffu) | (b & 0xffff0000u);
	r->pairs[3] = f;
}

// The cell's glyph row, bit 7 the leftmost pixel.
static inline __attribute__((always_inline)) unsigned glyph_row(const uint8_t *glyphs, uint32_t to_b, uint32_t cell) {
	const uint8_t *g = glyphs + (cell & 255u) * (GFX_VGA_GLYPH_ROWS * 4u);
	if (cell & 0x800u) {
		g += to_b;
	}
	return *g;
}

// The same with the ninth column as bit 0.
static inline __attribute__((always_inline)) unsigned nine_bits(unsigned bits, uint32_t cell, unsigned dup) {
	return bits << 1 | ((cell >> 5 & 7u) == dup ? bits & 1u : 0);
}

static __attribute__((noinline)) uint32_t *fast_cells_8(fast_run_t *r, uint32_t *w, unsigned n) {
	const uint32_t *cell = r->cells, *const end = cell + n;
	const uint8_t *const glyphs = r->glyphs;
	const uint32_t to_b = r->to_b;
	unsigned last = *cell >> 8 & 255u;
	attribute_pairs(r, last);
	while (cell != end) {
		const uint32_t c = *cell++;
		const unsigned at = c >> 8 & 255u;
		if (at != last) {
			attribute_pairs(r, at);
			last = at;
		}
		const unsigned bits = glyph_row(glyphs, to_b, c);
		w[0] = r->pairs[bits >> 6];
		w[1] = r->pairs[bits >> 4 & 3u];
		w[2] = r->pairs[bits >> 2 & 3u];
		w[3] = r->pairs[bits & 3u];
		w += 4;
	}
	return w;
}

// Two cells, 18 pixels, in 9 words: the middle one is the first's ninth
// pixel and the second's first. n is even.
static __attribute__((noinline)) uint32_t *fast_cells_9(fast_run_t *r, uint32_t *w, unsigned n) {
	const uint32_t *cell = r->cells, *const end = cell + n;
	const uint8_t *const glyphs = r->glyphs;
	const uint32_t to_b = r->to_b;
	const unsigned dup = r->dup;
	unsigned last = *cell >> 8 & 255u;
	attribute_pairs(r, last);
	while (cell != end) {
		uint32_t c = cell[0];
		unsigned at = c >> 8 & 255u;
		if (at != last) {
			attribute_pairs(r, at);
			last = at;
		}
		unsigned bits = nine_bits(glyph_row(glyphs, to_b, c), c, dup);
		w[0] = r->pairs[bits >> 7];
		w[1] = r->pairs[bits >> 5 & 3u];
		w[2] = r->pairs[bits >> 3 & 3u];
		w[3] = r->pairs[bits >> 1 & 3u];
		const uint32_t ninth = r->pairs[bits << 1 & 3u]; // its first pixel
		c = cell[1];
		cell += 2;
		at = c >> 8 & 255u;
		if (at != last) {
			attribute_pairs(r, at);
			last = at;
		}
		bits = nine_bits(glyph_row(glyphs, to_b, c), c, dup);
		w[4] = (ninth & 0xffffu) | (r->pairs[bits >> 8] & 0xffff0000u); // its second
		w[5] = r->pairs[bits >> 6 & 3u];
		w[6] = r->pairs[bits >> 4 & 3u];
		w[7] = r->pairs[bits >> 2 & 3u];
		w[8] = r->pairs[bits & 3u];
		w += 9;
	}
	return w;
}

// Cells doubled across (40 columns), cw pixels each: a pixel is a word.
static __attribute__((noinline)) uint32_t *fast_cells_doubled(fast_run_t *r, uint32_t *w, unsigned n, unsigned cw) {
	const uint32_t *cell = r->cells, *const end = cell + n;
	unsigned last = *cell >> 8 & 255u;
	attribute_pairs(r, last);
	while (cell != end) {
		const uint32_t c = *cell++;
		const unsigned at = c >> 8 & 255u;
		if (at != last) {
			attribute_pairs(r, at);
			last = at;
		}
		const unsigned bits = nine_bits(glyph_row(r->glyphs, r->to_b, c), c, r->dup);
		const uint32_t b = r->pairs[0], diff = r->pairs[3] ^ b;
#pragma GCC unroll 8
		for (unsigned x = 0; x < 8; ++x) {
			w[x] = b ^ (diff & (0u - (bits >> (8u - x) & 1u)));
		}
		if (cw == 9) {
			w[8] = b ^ (diff & (0u - (bits & 1u)));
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
	const uint32_t first = r.row & r.mask, last_glyph = 255u * GFX_VGA_GLYPH_ROWS;
	const bool plain = n <= GFX_VGA_COLS && r.font_a + last_glyph < r.limit && r.font_b + last_glyph < r.limit &&
		((xs == 1 && (cw == 8 || (cw == 9 && !(n & 1)))) || (xs == 2 && (cw == 8 || cw == 9)));
	if (!plain) {
		q = any_cells(&r, q, 0, n, cw, xs);
	} else {
		fast_run_t f = {
			.cells = r.planes + first,
			.glyphs = (const uint8_t *)(r.planes + r.font_a) + 2,
			.to_b = (r.font_b - r.font_a) * 4u,
			.colors = r.colors,
			.bg_mask = r.blink_attr ? 7u : 15u,
			.hide = r.blink_attr && r.blink_hidden ? 0x80u : 0,
			.dup = r.dup ? 6u : 8u, // C0h-DFh
			.underline = r.underline,
		};
		if (first + n > r.mask + 1u) {
			// The row goes on at the memory's start: put together.
			static uint32_t row[GFX_VGA_COLS];
			for (unsigned col = 0; col < n; ++col) {
				row[col] = r.planes[(first + col) & r.mask];
			}
			f.cells = row;
		}
		uint32_t *w = (uint32_t *)(void *)q;
		w = xs == 2 ? fast_cells_doubled(&f, w, n, cw) : cw == 8 ? fast_cells_8(&f, w, n) : fast_cells_9(&f, w, n);
		if (r.cursor >= 0 && (unsigned)r.cursor < n) {
			const unsigned col = (unsigned)r.cursor;
			any_cells(&r, q + col * cw * xs, col, col + 1u, cw, xs);
		}
		q = (uint16_t *)(void *)w;
	}
	gfx_fill(o, (unsigned)(q - o), p->out_w, p->border);
}

void gfx_vga_packed_colors(gfx_vga_packed_t *g, const uint32_t colors[16]) {
	bool same = true;
	for (unsigned i = 0; i < 16; ++i) {
		same &= g->colors[i] == colors[i];
		g->colors[i] = colors[i];
	}
	if (same && g->pairs_made) {
		return;
	}
	g->pairs_made = true;
	for (unsigned i = 0; i < 256; ++i) {
		unsigned left = 0, right = 0;
		for (unsigned p = 0; p < 4; ++p) {
			right |= (i >> 2 * p & 1u) << p;
			left |= (i >> (2 * p + 1) & 1u) << p;
		}
		g->pairs[i] = (colors[left] & 0xffffu) | (colors[right] & 0xffff0000u);
	}
}

void gfx_vga_packed_color(gfx_vga_packed_t *g, uint8_t v, uint32_t color) {
	g->pairs_made = false;
	g->pairs[v] = color;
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
	const unsigned row = gy / char_h, xs = p->xs, n = gfx_visible(p, cols, g->bpp == 8 ? 4 : 8);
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
	} else if (g->bpp == 8 && xs == 2) {
		// 320 or 360 pixels of 256 colors, a word each.
		const uint32_t *lut = g->pairs;
		for (unsigned col = 0; col < n; ++col, ++a) {
			const uint32_t v = planes[(a & keep) | bank];
			w[0] = lut[v & 255u];
			w[1] = lut[v >> 8 & 255u];
			w[2] = lut[v >> 16 & 255u];
			w[3] = lut[v >> 24];
			w += 4;
		}
	} else if (g->bpp == 8) {
		uint16_t *q = (uint16_t *)(void *)w;
		for (unsigned col = 0; col < n; ++col, ++a) {
			const uint32_t v = planes[(a & keep) | bank];
			for (unsigned x = 0; x < 4; ++x) {
				const uint16_t c = (uint16_t)g->pairs[v >> 8u * x & 255u];
				for (unsigned s = 0; s < xs; ++s) {
					*q++ = c;
				}
			}
		}
		w = (uint32_t *)(void *)q;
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

static void end_image(gfx_vga_t *g) {
	g->drawing = false;
	++g->ended;
}

static void begin_image(gfx_vga_t *g) {
	const uint32_t start = g->next_start;
	g->text.start = start;
	g->packed.start = start;
	g->drawing = true;
	++g->begun;
}

void gfx_vga_line(void *ctx, uint32_t *px, const uint32_t *prev, unsigned y) {
	gfx_vga_t *g = ctx;
	const bool packed = g->packed_shown;
	const gfx_place_t *p = packed ? &g->packed.place : &g->text.place;
	const unsigned first = p->y0 > GFX_VGA_LEAD ? p->y0 - GFX_VGA_LEAD : 0;
	if (y < g->last_y && g->drawing) {
		end_image(g); // it went on past the lines drawn here
	}
	// Once a frame, at the line itself or, the place having moved, after it.
	if (!g->drawing && y >= first && (y < g->last_y || g->last_y < first || y == first)) {
		begin_image(g);
	}
	g->last_y = (uint16_t)y;
	if (packed) {
		gfx_vga_packed_line(&g->packed, px, prev, y);
	} else {
		gfx_vga_text_line(&g->text, px, prev, y);
	}
	if (g->drawing && y + 1u >= p->y0 + (unsigned)p->h * p->ys) {
		end_image(g);
	}
}
