#include "gfx.h"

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

static void fill(uint16_t *o, unsigned from, unsigned to, uint16_t c) {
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
	for (unsigned i = 0; i < n; ++i) {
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
static unsigned visible(const gfx_place_t *p, unsigned n, unsigned unit) {
	unsigned fit = (unsigned)(p->out_w - p->x0) / (unit * p->xs);
	return n < fit ? n : fit;
}

// The common start of a line: the border all along, a copy of the line
// above, or the left border drawn and the image to do (returns true).
static bool line_start(const gfx_place_t *p, uint32_t *px, const uint32_t *prev, unsigned y, unsigned *gy) {
	uint16_t *o = (uint16_t *)(void *)px;
	bool repeat = false;
	int l = guest_line(p, y, &repeat);
	if (l < 0) {
		fill(o, 0, p->out_w, p->border);
		return false;
	}
	if (repeat && prev) {
		copy_words(px, prev, p->out_w / 2u);
		return false;
	}
	fill(o, 0, p->x0, p->border);
	*gy = (unsigned)l;
	return true;
}

// One guest line's colors (gfx_packed_line's first step; core 1 only).
static uint16_t colors[1024];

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

void gfx_packed_line(void *ctx, uint32_t *px, const uint32_t *prev, unsigned y) {
	const gfx_packed_t *g = ctx;
	const gfx_place_t *p = &g->place;
	unsigned gy;
	if (!line_start(p, px, prev, y, &gy)) {
		return;
	}
	uint32_t base = g->start;
	if (gy >= g->split) {
		base = 0;
		gy -= g->split;
	}
	unsigned bank_shift = g->banks == 4 ? 2u : g->banks == 2 ? 1u : 0u;
	uint32_t a = base + (gy & ((1u << bank_shift) - 1)) * g->bank_size + (gy >> bank_shift) * g->stride;
	const uint8_t *mem = g->mem;
	const uint16_t *lut = g->lut;
	const uint32_t m = g->mem_mask;
	const unsigned bpp = g->bpp;
	unsigned n = visible(p, p->w, 1);
	n = n < sizeof colors / sizeof colors[0] ? n : sizeof colors / sizeof colors[0];
	if (bpp == 8) {
		for (unsigned i = 0; i < n; ++i) {
			colors[i] = lut[mem[(a + i) & m]];
		}
	} else {
		const unsigned per = 8u / bpp, pmask = (1u << bpp) - 1;
		for (unsigned i = 0; i < n; ++a) {
			unsigned b = mem[a & m];
			for (unsigned k = 0; k < per && i < n; ++k, ++i) {
				b <<= bpp; // the leftmost pixel in the high bits
				colors[i] = lut[b >> 8 & pmask];
			}
		}
	}
	uint16_t *o = (uint16_t *)(void *)px;
	uint16_t *end = widen(o + p->x0, colors, n, p->xs);
	fill(o, (unsigned)(end - o), p->out_w, p->border);
}

// The pixel-pair masks of a cell's next two bits (bit 0: the first pixel).
static inline uint32_t pair_mask(unsigned bits) {
	return (0u - (bits & 1)) >> 16 | (0u - (bits >> 1 & 1)) << 16;
}

void gfx_cells_line(void *ctx, uint32_t *px, const uint32_t *prev, unsigned y) {
	const gfx_cells_t *g = ctx;
	const gfx_place_t *p = &g->place;
	unsigned gy;
	if (!line_start(p, px, prev, y, &gy)) {
		return;
	}
	const unsigned frows = g->font_rows, trow = gy / frows, frow = gy - trow * frows;
	const unsigned cw = g->cell_w, gw = g->glyph_w, xs = p->xs, cb = g->cell_bytes;
	const uint8_t *mem = g->mem;
	const uint16_t *lut = g->lut, *font = g->font;
	const uint32_t m = g->mem_mask;
	const bool cursor_line = !g->cursor_hidden && (int)trow == g->cursor_row && frow >= g->cursor_top &&
		frow <= g->cursor_bottom;
	// Cells a whole number of words wide go a word at a time.
	const bool pairs = xs == 1 && !(cw & 1), doubled = xs == 2;
	const unsigned n = visible(p, g->cols, cw);
	uint32_t a = g->start + trow * g->stride;
	uint16_t *o = (uint16_t *)(void *)px;
	uint16_t *q = o + p->x0;
	for (unsigned col = 0; col < n; ++col, a += cb) {
		unsigned ch = mem[a & m];
		unsigned at = cb == 2 ? mem[(a + 1) & m] : g->attr;
		unsigned bits = font[ch * frows + frow] & ((1u << gw) - 1);
		unsigned bg = at >> 4;
		if (g->blink_attr) {
			bg &= 7;
			if (at & 0x80 && g->blink_hidden) {
				bits = 0;
			}
		}
		// Past the glyph: background, or its last column (line drawing).
		unsigned extra = g->line_dup && ch >= 0xC0 && ch <= 0xDF ? (bits >> (gw - 1) & 1) : 0;
		bits |= extra ? ~0u << gw : 0;
		if (cursor_line && (int)col == g->cursor_col) {
			bits = ~0u;
		}
		uint16_t fgc = lut[at & 15], bgc = lut[bg];
		if (pairs) {
			uint32_t *w = (uint32_t *)(void *)q;
			uint32_t bb = pair(bgc, bgc), diff = pair(fgc, fgc) ^ bb;
			for (unsigned x = 0; x < cw; x += 2, bits >>= 2) {
				*w++ = bb ^ (diff & pair_mask(bits));
			}
			q = (uint16_t *)(void *)w;
		} else if (doubled) {
			uint32_t *w = (uint32_t *)(void *)q;
			uint32_t ff = pair(fgc, fgc), bb = pair(bgc, bgc);
			for (unsigned x = 0; x < cw; ++x, bits >>= 1) {
				*w++ = bits & 1 ? ff : bb;
			}
			q = (uint16_t *)(void *)w;
		} else {
			for (unsigned x = 0; x < cw; ++x, bits >>= 1) {
				uint16_t c = bits & 1 ? fgc : bgc;
				for (unsigned s = 0; s < xs; ++s) {
					*q++ = c;
				}
			}
		}
	}
	fill(o, (unsigned)(q - o), p->out_w, p->border);
}
