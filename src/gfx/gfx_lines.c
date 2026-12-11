#include "gfx_lines.h"

#include <stddef.h>

#define ONE 65536 // 1.0 in 16.16

void gfx_line_set(gfx_line_t *l, unsigned x0, unsigned y0, unsigned x1, unsigned y1, uint16_t color) {
	if (y0 > y1) {
		unsigned x = x0, y = y0;
		x0 = x1;
		y0 = y1;
		x1 = x;
		y1 = y;
	}
	l->y0 = (uint16_t)y0;
	l->y1 = (uint16_t)y1;
	l->x_min = (uint16_t)(x0 < x1 ? x0 : x1);
	l->x_max = (uint16_t)(x0 < x1 ? x1 : x0);
	l->color = color;
	l->x = (int32_t)x0 * ONE + ONE / 2; // so that x >> 16 rounds
	// Even, so that half a step each way from one scanline's middle ends
	// exactly where the next one's starts. A flat line: a step that covers
	// it all, clipped to its ends.
	int32_t wide = (int32_t)x1 - (int32_t)x0;
	l->dx = y0 == y1 ? (int32_t)(l->x_max - l->x_min + 1) * 2 * ONE : wide * ONE / (int32_t)(y1 - y0) & ~1;
	int32_t half = (l->dx < 0 ? -l->dx : l->dx) / 2;
	l->half = half > ONE / 2 ? half : 0;
}

void gfx_lines_show(gfx_lines_t *g, const gfx_line_list_t *list) {
	__atomic_thread_fence(__ATOMIC_RELEASE); // the list before core 1 sees it
	g->next = list;
}

bool gfx_lines_free(const gfx_lines_t *g) {
	return g->used == g->next;
}

// From here on core 1's: SRAM only, no tables, no switch statements.

void gfx_lines_frame(void *ctx, uint32_t frame_no) {
	(void)frame_no;
	gfx_lines_t *g = ctx;
	g->used = g->next;
}

// Pixels a to b - 1 of o in color c, two at a time where they can be.
static void span(uint16_t *o, int a, int b, uint16_t c) {
	if (a & 1) {
		o[a++] = c;
	}
	uint32_t *w = (uint32_t *)(void *)(o + a);
	const uint32_t cc = c | (uint32_t)c << 16;
	for (; a + 1 < b; a += 2) {
		*w++ = cc;
	}
	if (a < b) {
		o[a] = c;
	}
}

void gfx_lines_line(void *ctx, uint32_t *px, const uint32_t *prev, unsigned y) {
	(void)prev;
	const gfx_lines_t *g = ctx;
	uint32_t *w = px, *end = px + g->w / 2;
	for (; w + 4 <= end; w += 4) {
		w[0] = 0;
		w[1] = 0;
		w[2] = 0;
		w[3] = 0;
	}
	while (w < end) {
		*w++ = 0;
	}
	const gfx_line_list_t *list = g->used;
	if (!list) {
		return;
	}
	uint16_t *o = (uint16_t *)(void *)px;
	int left = g->max_pixels ? g->max_pixels : INT32_MAX;
	// One pass, as little as possible per line: all of them may cross this
	// scanline (about 2 cycles an instruction, bd c0e.4).
	for (const gfx_line_t *l = list->line, *stop = l + list->n; l < stop; ++l) {
		if (y < l->y0 || y > l->y1) {
			continue;
		}
		const int32_t x = l->x + (int32_t)(y - l->y0) * l->dx, half = l->half;
		if (!half) { // steep: one pixel a scanline
			o[x >> 16] = l->color;
			continue;
		}
		int a = (x - half) >> 16, b = (x + half) >> 16;
		a = a < l->x_min ? l->x_min : a;
		a = a > l->x_max ? l->x_max : a;
		b = b > l->x_max ? l->x_max + 1 : b;
		b = b <= a ? a + 1 : b; // an end's scanline the rounded step just misses
		left -= b - a;
		if (left < 0) {
			return;
		}
		span(o, a, b, l->color);
	}
}
