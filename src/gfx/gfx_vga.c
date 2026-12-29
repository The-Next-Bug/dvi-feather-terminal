// A VGA's text modes (gfx.h's gfx_vga_text, bd adn.5.5) and graphics modes
// (gfx_vga_packed, bd adn.5.2, adn.5.3, adn.5.4) drawn from its planes: what
// the card's CRTC and attribute controller do each scan line, on core 1, with
// nothing decoded ahead. A line is drawn from the words it reads of the
// planes, whoever got them (gfx.h).

#include "gfx.h"

#include <stddef.h>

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
	const uint32_t *cells, *colors;
	const uint8_t *font_a, *font_b; // glyph 0's byte for this line
	int cursor; // the column the cursor covers on this line, or -1
	bool underline, blink_attr, blink_hidden, dup;
} vga_run_t;

static inline __attribute__((always_inline)) vga_cell_t cell_at(const vga_run_t *r, unsigned col) {
	const uint32_t w = r->cells[col];
	const unsigned ch = w & 255u, at = w >> 8 & 255u;
	unsigned fg = at & 15u, bg = at >> 4;
	if (r->blink_attr) {
		bg &= 7u;
		if (at & 0x80u && r->blink_hidden) {
			fg = bg;
		}
	}
	unsigned bits = (unsigned)(at & 8u ? r->font_b : r->font_a)[ch * GFX_VGA_GLYPH_ROWS] << 1;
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
	const uint8_t *glyphs;  // font A's glyph 0's row
	uintptr_t to_b;         // bytes from there to font B's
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
static inline __attribute__((always_inline)) unsigned glyph_row(const uint8_t *glyphs, uintptr_t to_b, uint32_t cell) {
	uintptr_t g = (uintptr_t)glyphs + (cell & 255u) * GFX_VGA_GLYPH_ROWS;
	if (cell & 0x800u) {
		g += to_b; // wraps if B is the lower one
	}
	return *(const uint8_t *)g;
}

// The same with the ninth column as bit 0.
static inline __attribute__((always_inline)) unsigned nine_bits(unsigned bits, uint32_t cell, unsigned dup) {
	return bits << 1 | ((cell >> 5 & 7u) == dup ? bits & 1u : 0);
}

static __attribute__((noinline)) uint32_t *fast_cells_8(fast_run_t *r, uint32_t *w, unsigned n) {
	const uint32_t *cell = r->cells, *const end = cell + n;
	const uint8_t *const glyphs = r->glyphs;
	const uintptr_t to_b = r->to_b;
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
	const uintptr_t to_b = r->to_b;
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

// Where guest line gy is in the memory, by the image's view.
typedef struct {
	uint32_t start;     // its part's first address
	unsigned row, line; // character row there, and the line in it
	unsigned same;      // lines from it on in the same row and part
	unsigned pan;
	bool below; // the split
} vga_spot_t;

static vga_spot_t spot_of(const gfx_vga_view_t *v, uint32_t start, unsigned char_h, unsigned gy) {
	const bool below = v->split && gy >= v->split;
	const unsigned y = below ? gy - v->split : gy + (v->row < char_h ? v->row : 0);
	const unsigned row = y / char_h, line = y - row * char_h, left = char_h - line;
	return (vga_spot_t){
		.start = !below ? start : v->split_pans ? v->bytes : 0,
		.row = row,
		.line = line,
		.same = !below && v->split && v->split - gy < left ? v->split - gy : left,
		.pan = below && !v->split_pans ? 0 : v->pan,
		.below = below,
	};
}

// A panned line shows a part of one more address than fit; two in text, as
// cells of 9 pixels are drawn in pairs. Always read, as the pan may change.
#define PAN_TEXT 2u
#define PAN_PACKED 1u

// A panned line is drawn here first: the widest, and what is more.
static uint32_t panned[(1024 + 2 * 18) / 2];

// n pixels to `to` from pixel `by` of `from` on.
static void pan_copy(uint32_t *to, const uint32_t *from, unsigned by, unsigned n) {
	from += by / 2u;
	uint32_t *const end = to + (n + 1u) / 2u;
	if (by & 1) {
		uint32_t v = *from++;
		while (to != end) {
			const uint32_t next = *from++;
			*to++ = v >> 16 | next << 16;
			v = next;
		}
	} else {
		while (to != end) {
			*to++ = *from++;
		}
	}
}

static unsigned text_run(const gfx_vga_text_t *t, unsigned gy, gfx_vga_run_t *r) {
	const unsigned char_h = t->char_h;
	if (!char_h || !t->rows || gy >= t->place.h) {
		return 0;
	}
	const vga_spot_t at = spot_of(&t->view, t->start, char_h, gy);
	const unsigned n = gfx_visible(&t->place, t->cols, t->cell_w) + PAN_TEXT;
	r->wrap = t->mask;
	r->bank = 0;
	r->limit = t->mask + 1u;
	r->at = (at.start + at.row * t->stride) & r->wrap;
	r->n = n < GFX_VGA_WORDS ? n : GFX_VGA_WORDS;
	return t->cols ? at.same : 0;
}

// Pixels an address.
static unsigned pixels_per(const gfx_vga_packed_t *k) {
	return k->bpp == 8 ? 4u : k->chunky ? 32u / k->bpp : 8u;
}

static unsigned packed_run(const gfx_vga_packed_t *k, unsigned gy, gfx_vga_run_t *r) {
	const unsigned char_h = k->char_h, cols = k->cols;
	const uint32_t bank = k->bank;
	if (!char_h || !cols) {
		return 0;
	}
	const vga_spot_t at = spot_of(&k->view, k->start, char_h, gy);
	const unsigned n = gfx_visible(&k->place, cols, pixels_per(k)) + PAN_PACKED;
	r->wrap = k->mask & ~bank;
	r->bank = at.line & 1u ? bank : 0;
	r->limit = bank ? bank : k->mask + 1u;
	r->at = (at.start + at.row * k->stride) & r->wrap;
	r->n = n < GFX_VGA_WORDS ? n : GFX_VGA_WORDS;
	return !r->n ? 0 : bank ? 1u : at.same;
}

// A line without words: the one above again, or the border.
static void no_words(const gfx_place_t *p, uint32_t *px, const uint32_t *prev) {
	if (!prev) {
		gfx_fill((uint16_t *)(void *)px, 0, p->out_w, p->border);
		return;
	}
	for (unsigned i = 0; i < p->out_w / 2u; ++i) {
		px[i] = prev[i];
	}
}

static void draw_text(const gfx_vga_text_t *g, const uint32_t *words, uint32_t *px, const uint32_t *prev,
	unsigned y) {
	const gfx_place_t *p = &g->place;
	uint16_t *o = (uint16_t *)(void *)px;
	unsigned gy;
	if (!gfx_line_start(p, px, prev, y, &gy)) {
		return;
	}
	gfx_vga_run_t run;
	if (!text_run(g, gy, &run)) {
		gfx_fill(o, p->x0, p->out_w, p->border);
		return;
	}
	if (!words) {
		no_words(p, px, prev);
		return;
	}
	const vga_spot_t at = spot_of(&g->view, g->start, g->char_h, gy);
	const unsigned frow = at.line, cw = g->cell_w, xs = p->xs;
	const unsigned shown = run.n - PAN_TEXT, n = at.pan ? run.n : shown;
	const int cursor_col = at.below ? g->split_cursor_col : g->cursor_col;
	const bool cursor_line = !g->cursor_hidden &&
		(int)at.row == (at.below ? g->split_cursor_row : g->cursor_row) && frow >= g->cursor_top &&
		frow <= g->cursor_bottom;
	const vga_run_t r = {
		.cells = words,
		.colors = g->colors,
		.font_a = g->font_a + frow,
		.font_b = g->font_b + frow,
		.cursor = cursor_line ? cursor_col : -1,
		.underline = frow + 1u == g->underline_row,
		.blink_attr = g->blink_attr,
		.blink_hidden = g->blink_hidden,
		.dup = cw == 9 && g->line_dup,
	};
	uint16_t *q = at.pan ? (uint16_t *)(void *)panned : o + p->x0;
	const bool plain = (xs == 1 && (cw == 8 || (cw == 9 && !(n & 1)))) || (xs == 2 && (cw == 8 || cw == 9));
	if (!plain) {
		q = any_cells(&r, q, 0, n, cw, xs);
	} else {
		fast_run_t f = {
			.cells = words,
			.glyphs = r.font_a,
			.to_b = (uintptr_t)r.font_b - (uintptr_t)r.font_a,
			.colors = r.colors,
			.bg_mask = r.blink_attr ? 7u : 15u,
			.hide = r.blink_attr && r.blink_hidden ? 0x80u : 0,
			.dup = r.dup ? 6u : 8u, // C0h-DFh
			.underline = r.underline,
		};
		uint32_t *w = (uint32_t *)(void *)q;
		w = xs == 2 ? fast_cells_doubled(&f, w, n, cw) : cw == 8 ? fast_cells_8(&f, w, n) : fast_cells_9(&f, w, n);
		if (r.cursor >= 0 && (unsigned)r.cursor < n) {
			const unsigned col = (unsigned)r.cursor;
			any_cells(&r, q + col * cw * xs, col, col + 1u, cw, xs);
		}
		q = (uint16_t *)(void *)w;
	}
	if (at.pan) {
		const unsigned width = shown * cw * xs;
		pan_copy((uint32_t *)(void *)(o + p->x0), panned, at.pan * xs, width);
		q = o + p->x0 + width;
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

void gfx_vga_packed_chunky(gfx_vga_packed_t *g, const uint16_t *colors) {
	g->pairs_made = false;
	if (g->bpp == 8) {
		for (unsigned v = 0; v < 256; ++v) {
			g->pairs[v] = colors[v] * 0x10001u;
		}
		return;
	}
	const unsigned mask = (1u << g->bpp) - 1u;
	for (unsigned i = 0; i < 1u << 2u * g->bpp; ++i) {
		g->pairs[i] = colors[i >> g->bpp] | (uint32_t)colors[i & mask] << 16;
	}
}

// The planes' bits of two pixels, at shift in each byte of v, side by side:
// an index of gfx_vga_packed_t's pairs. The product's bytes add up without
// carries: each plane's two bits land in places of their own.
static inline __attribute__((always_inline)) uint32_t planar_pair(uint32_t v, unsigned shift) {
	return (v >> shift & 0x03030303u) * 0x01041040u >> 24;
}

static void draw_packed(const gfx_vga_packed_t *g, const uint32_t *words, uint32_t *px, const uint32_t *prev,
	unsigned y) {
	const gfx_place_t *p = &g->place;
	uint16_t *o = (uint16_t *)(void *)px;
	unsigned gy;
	if (!gfx_line_start(p, px, prev, y, &gy)) {
		return;
	}
	gfx_vga_run_t run;
	if (!packed_run(g, gy, &run)) {
		gfx_fill(o, p->x0, p->out_w, p->border);
		return;
	}
	if (!words) {
		no_words(p, px, prev);
		return;
	}
	const vga_spot_t at = spot_of(&g->view, g->start, g->char_h, gy);
	const unsigned xs = p->xs, shown = run.n - PAN_PACKED;
	const uint32_t *colors = g->colors, *const end = words + (at.pan ? run.n : shown);
	uint32_t *w = at.pan ? panned : (uint32_t *)(void *)(o + p->x0);
	if (g->chunky && g->bpp != 8) {
		// Two pixels a word, by their bits in the byte.
		const uint32_t *pairs = g->pairs;
		const unsigned two = 2u * g->bpp;
		if (two == 8) {
			for (; words != end; ++words) {
				const uint32_t v = *words;
				w[0] = pairs[v & 255u];
				w[1] = pairs[v >> 8 & 255u];
				w[2] = pairs[v >> 16 & 255u];
				w[3] = pairs[v >> 24];
				w += 4;
			}
		} else if (two == 4) {
			for (; words != end; ++words) {
				const uint32_t v = *words;
#pragma GCC unroll 4
				for (unsigned x = 0; x < 4; ++x) {
					w[2 * x] = pairs[v >> (8u * x + 4u) & 15u];
					w[2 * x + 1] = pairs[v >> 8u * x & 15u];
				}
				w += 8;
			}
		} else {
			for (; words != end; ++words) {
				const uint32_t v = *words;
#pragma GCC unroll 4
				for (unsigned x = 0; x < 4; ++x) {
					w[0] = pairs[v >> (8u * x + 6u) & 3u];
					w[1] = pairs[v >> (8u * x + 4u) & 3u];
					w[2] = pairs[v >> (8u * x + 2u) & 3u];
					w[3] = pairs[v >> 8u * x & 3u];
					w += 4;
				}
			}
		}
	} else if (g->bpp == 2 && xs == 2) {
		// 320 pixels, a word each.
		for (; words != end; ++words) {
			const uint32_t v = *words;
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
		for (; words != end; ++words) {
			const uint32_t v = *words;
			w[0] = bb ^ (diff & msb_pairs[v >> 6 & 3u]);
			w[1] = bb ^ (diff & msb_pairs[v >> 4 & 3u]);
			w[2] = bb ^ (diff & msb_pairs[v >> 2 & 3u]);
			w[3] = bb ^ (diff & msb_pairs[v & 3u]);
			w += 4;
		}
	} else if (g->bpp == 4 && xs == 1) {
		// 640 pixels of 16 colors, two a word.
		const uint32_t *pairs = g->pairs;
		for (; words != end; ++words) {
			const uint32_t v = *words;
			w[0] = pairs[planar_pair(v, 6)];
			w[1] = pairs[planar_pair(v, 4)];
			w[2] = pairs[planar_pair(v, 2)];
			w[3] = pairs[planar_pair(v, 0)];
			w += 4;
		}
	} else if (g->bpp == 4 && xs == 2) {
		// 320 pixels, a word each.
		const uint32_t *pairs = g->pairs;
		for (; words != end; ++words) {
			const uint32_t v = *words;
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
		for (; words != end; ++words) {
			const uint32_t v = *words;
			w[0] = lut[v & 255u];
			w[1] = lut[v >> 8 & 255u];
			w[2] = lut[v >> 16 & 255u];
			w[3] = lut[v >> 24];
			w += 4;
		}
	} else if (g->bpp == 8 && xs == 1) {
		// 640 pixels of 256 colors (a Mac's), two a word: each color is in
		// both halves of its own.
		const uint32_t *lut = g->pairs;
		for (; words != end; ++words) {
			const uint32_t v = *words;
			w[0] = (lut[v & 255u] & 0xffffu) | (lut[v >> 8 & 255u] & 0xffff0000u);
			w[1] = (lut[v >> 16 & 255u] & 0xffffu) | (lut[v >> 24] & 0xffff0000u);
			w += 2;
		}
	} else if (g->bpp == 8) {
		uint16_t *q = (uint16_t *)(void *)w;
		for (; words != end; ++words) {
			const uint32_t v = *words;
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
		for (; words != end; ++words) {
			const uint32_t all = *words;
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
	if (at.pan) {
		const unsigned width = shown * pixels_per(g) * xs;
		w = (uint32_t *)(void *)(o + p->x0);
		pan_copy(w, panned, at.pan * xs, width);
		w += width / 2u;
	}
	gfx_fill(o, (unsigned)((uint16_t *)(void *)w - o), p->out_w, p->border);
}

// The words of a run from the planes; valid until the next call.
static const uint32_t *gather(const uint32_t *planes, const gfx_vga_run_t *run) {
	static uint32_t words[GFX_VGA_WORDS];
	for (unsigned i = 0; i < run->n; ++i) {
		words[i] = planes[gfx_vga_address(run, i)];
	}
	return words;
}

// Output line y's guest line; the picture's first for one outside it.
static unsigned guest_line(const gfx_place_t *p, unsigned y) {
	return y < p->y0 || !p->ys ? 0 : (y - p->y0) / p->ys;
}

void gfx_vga_text_line(void *ctx, uint32_t *px, const uint32_t *prev, unsigned y) {
	const gfx_vga_text_t *g = ctx;
	gfx_vga_run_t run;
	const bool any = text_run(g, guest_line(&g->place, y), &run) != 0;
	draw_text(g, any ? gather(g->planes, &run) : NULL, px, prev, y);
}

void gfx_vga_packed_line(void *ctx, uint32_t *px, const uint32_t *prev, unsigned y) {
	const gfx_vga_packed_t *g = ctx;
	gfx_vga_run_t run;
	const bool any = packed_run(g, guest_line(&g->place, y), &run) != 0;
	draw_packed(g, any ? gather(g->planes, &run) : NULL, px, prev, y);
}

const gfx_place_t *gfx_vga_place(const gfx_vga_t *g) {
	return g->packed_shown ? &g->packed.place : &g->text.place;
}

unsigned gfx_vga_run(const gfx_vga_t *g, unsigned gy, gfx_vga_run_t *run) {
	return g->packed_shown ? packed_run(&g->packed, gy, run) : text_run(&g->text, gy, run);
}

static void end_image(gfx_vga_t *g) {
	g->drawing = false;
	++g->ended;
	if (!g->retraced) {
		++g->retraces;
	}
}

static void begin_image(gfx_vga_t *g) {
	const uint32_t start = g->next_start;
	const gfx_vga_view_t view = {g->next_view.split, g->next_view.row, g->next_view.pan,
		g->next_view.bytes, g->next_view.split_pans};
	g->text.start = start;
	g->packed.start = start;
	g->text.view = view;
	g->packed.view = view;
	g->retraced = false;
	g->drawing = true;
	++g->begun;
}

void gfx_vga_begin(gfx_vga_t *g) {
	if (!g->drawing) {
		begin_image(g);
		g->last_y = 0; // the next line is a new frame's
	}
}

void gfx_vga_enter(gfx_vga_t *g, unsigned y) {
	const gfx_place_t *p = gfx_vga_place(g);
	const unsigned first = p->y0 > GFX_VGA_LEAD ? p->y0 - GFX_VGA_LEAD : 0;
	if (y < g->last_y && g->drawing) {
		end_image(g); // it went on past the lines drawn here
	}
	// Once a frame, at the line itself or, the place having moved, after it.
	if (!g->drawing && y >= first && (y < g->last_y || g->last_y < first || y == first)) {
		begin_image(g);
	}
	if (g->drawing && !g->retraced && (y < p->y0 || p->ys < 2 || (y - p->y0) % p->ys == 0)) {
		// The pan at once, as a VGA, a doubled line's copy aside. In the
		// retrace it is the next image's.
		const uint8_t pan = g->next_view.pan;
		g->text.view.pan = pan;
		g->packed.view.pan = pan;
	}
	g->last_y = (uint16_t)y;
}

void gfx_vga_leave(gfx_vga_t *g, unsigned y) {
	const gfx_place_t *p = gfx_vga_place(g);
	if (!g->drawing) {
		return;
	}
	const unsigned low = p->y0 + (unsigned)p->h * p->ys, out = p->out_h - g->covered;
	const unsigned end = low < out ? low : out;
	if (y + 1u >= end) {
		end_image(g);
	} else if (!g->retraced && y + 1u + GFX_VGA_EARLY >= end && p->out_h - end + p->y0 < 2u * GFX_VGA_EARLY) {
		g->retraced = true;
		++g->retraces;
	}
}

void gfx_vga_draw(const gfx_vga_t *g, const uint32_t *words, uint32_t *px, const uint32_t *prev, unsigned y) {
	if (g->packed_shown) {
		draw_packed(&g->packed, words, px, prev, y);
	} else {
		draw_text(&g->text, words, px, prev, y);
	}
}

bool gfx_vga_covered(const gfx_vga_t *g, uint32_t *px, unsigned y) {
	const gfx_place_t *p = gfx_vga_place(g);
	if (!g->covered || y + g->covered < p->out_h) {
		return false;
	}
	gfx_fill((uint16_t *)(void *)px, 0, p->out_w, p->border);
	return true;
}

void gfx_vga_line(void *ctx, uint32_t *px, const uint32_t *prev, unsigned y) {
	gfx_vga_t *g = ctx;
	if (gfx_vga_covered(g, px, y)) {
		return;
	}
	gfx_vga_enter(g, y);
	if (g->packed_shown) {
		gfx_vga_packed_line(&g->packed, px, prev, y);
	} else {
		gfx_vga_text_line(&g->text, px, prev, y);
	}
	gfx_vga_leave(g, y);
}
