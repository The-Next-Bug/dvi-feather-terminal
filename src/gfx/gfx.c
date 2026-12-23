#include "gfx.h"
#include "gfx_internal.h"

// Core 1's: see gfx.h. A line is made in two steps where that is quicker:
// the guest line's colors first (one per guest pixel), then those
// widened into the output a word (two pixels) at a time, with a loop for
// each common scale; the image starts on a whole word (x0 is even).
// Odd cases fall back to a pixel at a time.

void gfx_place_center(gfx_place_t *p, unsigned out_w, unsigned out_h, unsigned w, unsigned h, unsigned xs,
	unsigned ys) {
	xs = xs ? xs : 1;
	ys = ys ? ys : 1;
	unsigned iw = w * xs, ih = h * ys;
	iw = iw < out_w ? iw : out_w;
	ih = ih < out_h ? ih : out_h;
	p->out_w = (uint16_t)out_w;
	p->out_h = (uint16_t)out_h;
	p->x0 = (uint16_t)((out_w - iw) / 2 & ~1u);
	p->y0 = (uint16_t)((out_h - ih) / 2);
	p->w = (uint16_t)w;
	p->h = (uint16_t)h;
	p->xs = (uint8_t)xs;
	p->ys = (uint8_t)ys;
}

static inline uint32_t pair(unsigned a, unsigned b) {
	return a | (uint32_t)b << 16;
}

void gfx_fill(uint16_t *o, unsigned from, unsigned to, uint16_t c) {
	unsigned i = from;
	if (i & 1 && i < to) {
		o[i++] = c;
	}
	uint32_t *w = (uint32_t *)(void *)(o + i);
	uint32_t cc = pair(c, c);
	for (; i + 1 < to; i += 2) {
		*w++ = cc;
	}
	if (i < to) {
		o[i] = c;
	}
}

static void copy_words(uint32_t *to, const uint32_t *from, unsigned n) {
	unsigned i = 0;
	for (; i + 4 <= n; i += 4) {
		uint32_t a = from[i], b = from[i + 1], c = from[i + 2], d = from[i + 3];
		to[i] = a;
		to[i + 1] = b;
		to[i + 2] = c;
		to[i + 3] = d;
	}
	for (; i < n; ++i) {
		to[i] = from[i];
	}
}

// The guest line output line y shows, or -1 outside the image (border);
// *repeat: the line above showed the same guest line.
static int guest_line(const gfx_place_t *p, unsigned y, bool *repeat) {
	if (y < p->y0) {
		return -1;
	}
	unsigned d = y - p->y0, gy = d / p->ys;
	if (gy >= p->h || d >= (unsigned)(p->out_h - p->y0)) {
		return -1;
	}
	*repeat = d % p->ys != 0;
	return (int)gy;
}

// Guest units (pixels or cells, each `unit` guest pixels wide) of n that
// fit from x0 to the output's right edge.
unsigned gfx_visible(const gfx_place_t *p, unsigned n, unsigned unit) {
	unsigned fit = (unsigned)(p->out_w - p->x0) / (unit * p->xs);
	return n < fit ? n : fit;
}

// The common start of a line: the border all along, a copy of the line
// above, or the left border drawn and the image to do (returns true).
bool gfx_line_start(const gfx_place_t *p, uint32_t *px, const uint32_t *prev, unsigned y, unsigned *gy) {
	uint16_t *o = (uint16_t *)(void *)px;
	bool repeat = false;
	int l = guest_line(p, y, &repeat);
	if (l < 0) {
		gfx_fill(o, 0, p->out_w, p->border);
		return false;
	}
	if (repeat && prev) {
		copy_words(px, prev, p->out_w / 2u);
		return false;
	}
	gfx_fill(o, 0, p->x0, p->border);
	*gy = (unsigned)l;
	return true;
}

// One guest line's colors (the slow path's first step; core 1 only).
static uint16_t colors[1024];
// One guest line's bytes when they wrap round the end of the memory.
static uint8_t line_bytes[1024];

// n colors, each xs pixels wide, from o (a whole word); returns the end.
static uint16_t *widen(uint16_t *o, const uint16_t *c, unsigned n, unsigned xs) {
	uint32_t *w = (uint32_t *)(void *)o;
	unsigned i = 0;
	if (xs == 1) {
		for (; i + 1 < n; i += 2) {
			*w++ = pair(c[i], c[i + 1]);
		}
	} else if (xs == 3) {
		for (; i + 1 < n; i += 2) {
			unsigned a = c[i], b = c[i + 1];
			w[0] = pair(a, a);
			w[1] = pair(a, b);
			w[2] = pair(b, b);
			w += 3;
		}
	} else if (!(xs & 1)) {
		const unsigned words = xs / 2;
		for (; i < n; ++i) {
			uint32_t cc = pair(c[i], c[i]);
			for (unsigned k = 0; k < words; ++k) {
				*w++ = cc;
			}
		}
	}
	// The rest (odd scales, an odd pixel at the end), a pixel at a time.
	uint16_t *q = (uint16_t *)(void *)w;
	for (; i < n; ++i) {
		for (unsigned s = 0; s < xs; ++s) {
			*q++ = c[i];
		}
	}
	return q;
}

void gfx_packed_prepare(gfx_packed_t *g, uint32_t *table) {
	const unsigned bpp = g->bpp, xs = g->place.xs ? g->place.xs : 1;
	const uint16_t *lut = g->lut;
	unsigned words = 0;
	if (bpp == 8) {
		for (unsigned c = 0; c < 256; ++c) {
			table[c] = pair(lut[c], lut[c]);
		}
	} else {
		const unsigned per = 8u / bpp, mask = (1u << bpp) - 1;
		words = per * xs / 2; // per is even: whole words
		if (words <= GFX_EXPAND_MAX) {
			for (unsigned v = 0; v < 256; ++v) {
				uint16_t *q = (uint16_t *)(void *)(table + v * words);
				for (unsigned k = 0; k < per; ++k) {
					uint16_t c = lut[v >> (8 - bpp * (k + 1)) & mask];
					for (unsigned s = 0; s < xs; ++s) {
						*q++ = c;
					}
				}
			}
		} else {
			words = 0; // drawn a pixel at a time
		}
	}
	g->expand_words = (uint8_t)words;
	__atomic_thread_fence(__ATOMIC_RELEASE); // the table before core 1 sees it
	g->expand = table;
}

// k words from e to w, k a constant in each caller's branch (unrolled).
static inline uint32_t *put_words(uint32_t *w, const uint32_t *e, unsigned k) {
	for (unsigned j = 0; j < k; ++j) {
		w[j] = e[j];
	}
	return w + k;
}

// Bytes to output words through the table, k words a byte.
static uint32_t *expand_bytes(uint32_t *w, const uint8_t *b, unsigned n, const uint32_t *t, unsigned k) {
	if (k == 4) {
		for (unsigned i = 0; i < n; ++i) {
			w = put_words(w, t + b[i] * 4u, 4);
		}
	} else if (k == 6) {
		for (unsigned i = 0; i < n; ++i) {
			w = put_words(w, t + b[i] * 6u, 6);
		}
	} else if (k == 2) {
		for (unsigned i = 0; i < n; ++i) {
			w = put_words(w, t + b[i] * 2u, 2);
		}
	} else if (k == 12) {
		for (unsigned i = 0; i < n; ++i) {
			w = put_words(w, t + b[i] * 12u, 12);
		}
	} else {
		for (unsigned i = 0; i < n; ++i) {
			w = put_words(w, t + b[i] * k, k);
		}
	}
	return w;
}

// 8 bpp: d is each color in both halves of a word.
static uint16_t *expand_8bpp(uint16_t *o, const uint8_t *b, unsigned n, const uint32_t *d, unsigned xs) {
	uint32_t *w = (uint32_t *)(void *)o;
	unsigned i = 0;
	if (xs == 1) {
		for (; i + 1 < n; i += 2) {
			*w++ = (d[b[i]] & 0xffff) | (d[b[i + 1]] & 0xffff0000);
		}
	} else if (xs == 2) {
		for (; i < n; ++i) {
			*w++ = d[b[i]];
		}
	} else if (xs == 3) {
		for (; i + 1 < n; i += 2) {
			uint32_t A = d[b[i]], B = d[b[i + 1]];
			w[0] = A;
			w[1] = (A & 0xffff) | (B & 0xffff0000);
			w[2] = B;
			w += 3;
		}
	} else if (!(xs & 1)) {
		for (; i < n; ++i) {
			uint32_t A = d[b[i]];
			for (unsigned k = 0; k < xs / 2; ++k) {
				*w++ = A;
			}
		}
	}
	uint16_t *q = (uint16_t *)(void *)w;
	for (; i < n; ++i) {
		for (unsigned s = 0; s < xs; ++s) {
			*q++ = (uint16_t)d[b[i]];
		}
	}
	return q;
}

void gfx_packed_line(void *ctx, uint32_t *px, const uint32_t *prev, unsigned y) {
	const gfx_packed_t *g = ctx;
	const gfx_place_t *p = &g->place;
	uint16_t *o = (uint16_t *)(void *)px;
	unsigned gy;
	if (!gfx_line_start(p, px, prev, y, &gy)) {
		return;
	}
	const uint32_t *t = g->expand;
	if (!t) {
		gfx_fill(o, p->x0, p->out_w, p->border);
		return;
	}
	uint32_t base = g->start;
	if (gy >= g->split) {
		base = 0;
		gy -= g->split;
	}
	unsigned bank_shift = g->banks == 4 ? 2u : g->banks == 2 ? 1u : 0u;
	uint32_t a = base + (gy & ((1u << bank_shift) - 1)) * g->bank_size + (gy >> bank_shift) * g->stride;
	const uint32_t m = g->mem_mask;
	const unsigned bpp = g->bpp, per = 8u / bpp;
	unsigned n = gfx_visible(p, p->w, 1);
	n = n < sizeof colors / sizeof colors[0] ? n : sizeof colors / sizeof colors[0];
	// The line's bytes in one run: in place, or copied out where they wrap.
	unsigned nbytes = (n + per - 1) / per;
	const uint8_t *b = g->mem + (a & m);
	if ((a & m) + nbytes > m + 1) {
		for (unsigned i = 0; i < nbytes; ++i) {
			line_bytes[i] = g->mem[(a + i) & m];
		}
		b = line_bytes;
	}
	uint16_t *end;
	if (bpp == 8) {
		end = expand_8bpp(o + p->x0, b, n, t, p->xs);
	} else if (g->expand_words && n % per == 0) {
		end = (uint16_t *)(void *)expand_bytes((uint32_t *)(void *)(o + p->x0), b, nbytes, t, g->expand_words);
	} else {
		// A pixel at a time: past the table's scales, or part of a byte.
		const uint16_t *lut = g->lut;
		const unsigned pmask = (1u << bpp) - 1;
		for (unsigned i = 0, j = 0; i < n; ++j) {
			unsigned v = b[j];
			for (unsigned k = 0; k < per && i < n; ++k, ++i) {
				v <<= bpp; // the leftmost pixel in the high bits
				colors[i] = lut[v >> 8 & pmask];
			}
		}
		end = widen(o + p->x0, colors, n, p->xs);
	}
	gfx_fill(o, (unsigned)(end - o), p->out_w, p->border);
}

void gfx_cells_refresh(gfx_cells_t *g) {
	for (unsigned i = 0; i < 16; ++i) {
		g->colors[i] = pair(g->lut[i], g->lut[i]);
	}
	const uint8_t *mem = g->mem;
	const uint32_t m = g->mem_mask;
	uint32_t *d = g->decoded;
	for (unsigned r = 0; r < g->rows; ++r) {
		uint32_t a = g->start + r * g->stride;
		if (g->codes) {
			for (unsigned c = 0; c < g->cols; ++c, a += g->cell_bytes) {
				*d++ = g->codes[mem[a & m]];
			}
			continue;
		}
		for (unsigned c = 0; c < g->cols; ++c, a += g->cell_bytes) {
			unsigned ch = mem[a & m];
			unsigned at = g->cell_bytes == 2 ? mem[(a + 1) & m] : g->attr;
			unsigned fg = at & 15, bg = at >> 4;
			if (g->blink_attr) {
				bg &= 7;
				if (at & 0x80 && g->blink_hidden) {
					fg = bg;
				}
			}
			bool dup = g->line_dup && ch >= 0xC0 && ch <= 0xDF;
			*d++ = gfx_cell_word(ch, g->font_rows, bg << 4 | fg) | (dup ? GFX_CELL_DUP : 0);
		}
	}
}

// The pixel-pair masks of two bits (bit 0: the first pixel). Not const:
// core 1 reads it.
static uint32_t pair_masks[4] = {0, 0xffff, 0xffff0000, 0xffffffff};

// A cell's bits as pixel pairs, n pairs (a constant in each caller).
static inline __attribute__((always_inline)) uint32_t *cell_pairs(uint32_t *w, unsigned bits, uint32_t bb,
	uint32_t diff, unsigned n) {
	for (unsigned x = 0; x < n; ++x, bits >>= 2) {
		w[x] = bb ^ (diff & pair_masks[bits & 3]);
	}
	return w + n;
}

// What a line's cells share, for the loops below.
typedef struct {
	const uint32_t *d;      // the row's decoded cells
	const uint16_t *rows;   // the font from the line's glyph row on
	const uint32_t *colors; // each color in both halves of a word
	unsigned n;             // cells shown
	unsigned gw, gmask;     // glyph width, its mask
} cells_run_t;

// A cell's pixel bits on this line: its glyph row, and with dup (a
// constant in each caller) the ninth column carried on.
static inline __attribute__((always_inline)) unsigned cell_bits(const cells_run_t *r, uint32_t v, bool dup) {
	unsigned bits = r->rows[v & (GFX_CELL_OFFSET_LIMIT - 1)] & r->gmask;
	if (dup && v & GFX_CELL_DUP) {
		bits |= bits >> (r->gw - 1) & 1 ? ~0u << r->gw : 0;
	}
	return bits;
}

// Cells np pairs wide at x1 (np and dup constants: each call its own loop).
static inline __attribute__((always_inline)) uint32_t *cells_pairs(const cells_run_t *r, uint32_t *w, unsigned np,
	bool dup) {
	for (unsigned col = 0; col < r->n; ++col) {
		uint32_t v = r->d[col];
		uint32_t bb = r->colors[v >> 24], diff = r->colors[v >> 16 & 255] ^ bb;
		w = cell_pairs(w, cell_bits(r, v, dup), bb, diff, np);
	}
	return w;
}

// Cells 9 pixels wide at x1 (VGA text at 720 pixels, bd c0e.5.4), two at a
// time: nine words, the middle one a pixel of each.
static inline __attribute__((always_inline)) uint32_t *cells_nines(const cells_run_t *r, uint32_t *w, bool dup) {
	for (unsigned col = 0; col + 1 < r->n; col += 2) {
		uint32_t v = r->d[col], u = r->d[col + 1];
		uint32_t bg0 = r->colors[v >> 24], diff0 = r->colors[v >> 16 & 255] ^ bg0;
		uint32_t bg1 = r->colors[u >> 24], diff1 = r->colors[u >> 16 & 255] ^ bg1;
		unsigned b0 = cell_bits(r, v, dup), b1 = cell_bits(r, u, dup);
		w = cell_pairs(w, b0, bg0, diff0, 4);
		*w++ = ((bg0 ^ (diff0 & pair_masks[b0 >> 8 & 1])) & 0xffff) |
			((bg1 ^ (diff1 & pair_masks[(b1 & 1) << 1])) & 0xffff0000);
		w = cell_pairs(w, b1 >> 1, bg1, diff1, 4);
	}
	return w;
}

// Cells cw (8 or 6) pixels wide, each pixel `words` words (x2 and x4: a
// TRS-80's 64 and 80 columns at 1024 pixels, and half as many), both
// constants in each caller, without a test a pixel.
static inline __attribute__((always_inline)) uint32_t *cells_words(const cells_run_t *r, uint32_t *w, unsigned cw,
	unsigned words) {
	for (unsigned col = 0; col < r->n; ++col) {
		uint32_t v = r->d[col];
		uint32_t bb = r->colors[v >> 24], diff = r->colors[v >> 16 & 255] ^ bb;
		unsigned bits = cell_bits(r, v, false);
#pragma GCC unroll 8
		for (unsigned x = 0; x < cw; ++x) {
			uint32_t c = bb ^ (diff & (0u - (bits >> x & 1)));
#pragma GCC unroll 2
			for (unsigned k = 0; k < words; ++k) {
				*w++ = c;
			}
		}
	}
	return w;
}

// A cell's bits as shown, bold included (the passes after the first).
static unsigned shown_bits(const cells_run_t *r, uint32_t v, bool dup, unsigned cw) {
	unsigned bits = cell_bits(r, v, dup);
	if (v & GFX_CELL_BOLD) {
		bits = (bits | bits << 1) & ((1u << cw) - 1);
	}
	return bits;
}

// Cell col's pixels from q with these bits, at any width and scale (the
// slow path, and the cursor's cell drawn again).
static uint16_t *cell_pixels(uint16_t *q, uint32_t v, unsigned bits, const cells_run_t *r, unsigned cw,
	unsigned xs) {
	uint16_t bb = (uint16_t)r->colors[v >> 24], ff = (uint16_t)r->colors[v >> 16 & 255];
	for (unsigned x = 0; x < cw; ++x, bits >>= 1) {
		uint16_t c = bits & 1 ? ff : bb;
		for (unsigned s = 0; s < xs; ++s) {
			*q++ = c;
		}
	}
	return q;
}

void gfx_cells_line(void *ctx, uint32_t *px, const uint32_t *prev, unsigned y) {
	const gfx_cells_t *g = ctx;
	const gfx_place_t *p = &g->place;
	uint16_t *o = (uint16_t *)(void *)px;
	unsigned gy;
	if (!gfx_line_start(p, px, prev, y, &gy)) {
		return;
	}
	const unsigned frows = g->font_rows, trow = gy / frows, frow = gy - trow * frows;
	if (!g->decoded || trow >= g->rows) {
		gfx_fill(o, p->x0, p->out_w, p->border);
		return;
	}
	const unsigned cw = g->cell_w, xs = p->xs;
	const unsigned drow = g->row_map ? g->row_map[trow] : trow;
	const cells_run_t r = {
		.d = g->decoded + drow * g->cols,
		.rows = g->font + frow,
		.colors = g->palette ? g->palette : g->colors,
		.n = gfx_visible(p, g->cols, cw),
		.gw = g->glyph_w,
		.gmask = (1u << g->glyph_w) - 1,
	};
	const bool dup = g->line_dup && cw > r.gw;
	uint16_t *q = o + p->x0;
	uint32_t *w = (uint32_t *)(void *)q;
	if (xs == 1 && cw == 12 && !dup) {
		q = (uint16_t *)(void *)cells_pairs(&r, w, 6, false);
	} else if (xs == 1 && cw == 8 && !dup) {
		q = (uint16_t *)(void *)cells_pairs(&r, w, 4, false);
	} else if (xs == 1 && cw == 10 && !dup) {
		q = (uint16_t *)(void *)cells_pairs(&r, w, 5, false);
	} else if (xs == 1 && cw == 9 && !(r.n & 1)) {
		q = (uint16_t *)(void *)(dup ? cells_nines(&r, w, true) : cells_nines(&r, w, false));
	} else if (xs == 1 && !(cw & 1)) {
		q = (uint16_t *)(void *)cells_pairs(&r, w, cw / 2, dup);
	} else if (xs == 2 && cw == 8 && !dup) {
		q = (uint16_t *)(void *)cells_words(&r, w, 8, 1);
	} else if (xs == 4 && cw == 8 && !dup) {
		q = (uint16_t *)(void *)cells_words(&r, w, 8, 2);
	} else if (xs == 2 && cw == 6 && !dup) {
		q = (uint16_t *)(void *)cells_words(&r, w, 6, 1);
	} else if (xs == 4 && cw == 6 && !dup) {
		q = (uint16_t *)(void *)cells_words(&r, w, 6, 2);
	} else if (xs == 2) {
		for (unsigned col = 0; col < r.n; ++col) {
			uint32_t v = r.d[col];
			uint32_t bb = r.colors[v >> 24], ff = r.colors[v >> 16 & 255];
			unsigned bits = cell_bits(&r, v, dup);
			for (unsigned x = 0; x < cw; ++x, bits >>= 1) {
				*w++ = bits & 1 ? ff : bb;
			}
		}
		q = (uint16_t *)(void *)w;
	} else {
		// Other odd widths and scales: a pixel at a time.
		for (unsigned col = 0; col < r.n; ++col) {
			q = cell_pixels(q, r.d[col], cell_bits(&r, r.d[col], dup), &r, cw, xs);
		}
	}
	gfx_fill(o, (unsigned)(q - o), p->out_w, p->border);
	// Bold cells again, emboldened: only on rows that have them.
	if (drow < 32 && g->bold_rows >> drow & 1) {
		for (unsigned col = 0; col < r.n; ++col) {
			uint32_t v = r.d[col];
			if (v & GFX_CELL_BOLD) {
				cell_pixels(o + p->x0 + col * cw * xs, v, shown_bits(&r, v, dup, cw), &r, cw, xs);
			}
		}
	}
	// Underlined cells again, all foreground: only on their line.
	if (frow + 1u == g->underline_row) {
		for (unsigned col = 0; col < r.n; ++col) {
			if (r.d[col] & GFX_CELL_UNDERLINE) {
				cell_pixels(o + p->x0 + col * cw * xs, r.d[col], ~0u, &r, cw, xs);
			}
		}
	}
	// The cursor's cell again, all foreground: once a line, not a test a cell.
	if (!g->cursor_hidden && (int)trow == g->cursor_row && frow >= g->cursor_top && frow <= g->cursor_bottom &&
		g->cursor_col >= 0 && (unsigned)g->cursor_col < r.n) {
		unsigned c = (unsigned)g->cursor_col;
		uint32_t v = r.d[c];
		cell_pixels(o + p->x0 + c * cw * xs, v, g->cursor_invert ? ~shown_bits(&r, v, dup, cw) : ~0u, &r, cw, xs);
	}
}
