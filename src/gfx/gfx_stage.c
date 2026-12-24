// A VGA's lines fetched ahead of core 1 (gfx_stage.h).

#include "gfx_stage.h"

#include <stddef.h>

#include "gfx_internal.h"

void gfx_stage_init(gfx_stage_t *s, bool (*busy)(void), void (*fetch)(uint32_t *to, uint32_t from, unsigned n)) {
	*s = (gfx_stage_t){.busy = busy, .fetch = fetch, .last_line = -1, .least = GFX_STAGE_SLOTS};
}

static const gfx_place_t *place_of(const gfx_vga_t *g) {
	return g->packed_shown ? &g->packed.place : &g->text.place;
}

// The guest lines on the screen.
static unsigned lines_of(const gfx_place_t *p) {
	if (p->y0 >= p->out_h || !p->ys) {
		return 0;
	}
	const unsigned fit = (p->out_h - p->y0 + p->ys - 1u) / p->ys;
	return p->h < fit ? p->h : fit;
}

// What guest line gy reads, and how many lines from it on read the same.
// Returns 0 if it reads nothing.
static unsigned run_of(const gfx_vga_t *g, unsigned gy, gfx_stage_run_t *r) {
	unsigned same;
	if (g->packed_shown) {
		const gfx_vga_packed_t *k = &g->packed;
		const unsigned char_h = k->char_h, cols = k->cols;
		const uint32_t bank = k->bank;
		if (!char_h || !cols) {
			return 0;
		}
		const unsigned row = gy / char_h, in_row = gy - row * char_h;
		r->wrap = k->mask & ~bank;
		r->bank = in_row & 1u ? bank : 0;
		r->limit = bank ? bank : k->mask + 1u;
		r->at = (k->start + row * k->stride) & r->wrap;
		r->n = gfx_visible(&k->place, cols, k->bpp == 8 ? 4 : 8);
		same = bank ? 1u : char_h - in_row;
	} else {
		const gfx_vga_text_t *t = &g->text;
		const unsigned char_h = t->char_h;
		if (!char_h || gy / char_h >= t->rows) {
			return 0;
		}
		const unsigned row = gy / char_h;
		r->wrap = t->mask;
		r->bank = 0;
		r->limit = t->mask + 1u;
		r->at = (t->start + row * t->stride) & r->wrap;
		r->n = gfx_visible(&t->place, t->cols, t->cell_w);
		same = char_h - (gy - row * char_h);
	}
	if (r->n > GFX_STAGE_WORDS) {
		r->n = GFX_STAGE_WORDS;
	}
	return r->n ? same : 0;
}

static bool same_run(const gfx_stage_run_t *a, const gfx_stage_run_t *b) {
	return a->at == b->at && a->bank == b->bank && a->n == b->n && a->wrap == b->wrap;
}

static gfx_stage_slot_t *slot(gfx_stage_t *s, unsigned i) {
	return &s->slots[(s->first + i) % GFX_STAGE_SLOTS];
}

// Only the newest slot can be unfinished.
static void count_ready(gfx_stage_t *s) {
	s->ready = s->whole ? GFX_STAGE_SLOTS : s->count && !slot(s, s->count - 1u)->ready ? s->count - 1u : s->count;
}

// A new frame: what is left of the last one's may have been written since. A
// copy still running goes on, but matches no line.
static void new_frame(gfx_stage_t *s, uint32_t frame) {
	s->frame = frame;
	s->next_line = 0;
	s->last_line = -1;
	s->whole = false;
	if (s->count) {
		s->first = (s->first + s->count - 1u) % GFX_STAGE_SLOTS;
		s->count = 1;
		gfx_stage_slot_t *k = slot(s, 0);
		k->run.n = k->done;
		k->run.at = UINT32_MAX;
	}
	count_ready(s);
}

void gfx_stage_pump(gfx_stage_t *s, const gfx_vga_t *g) {
	if (g->frames != s->frame) {
		new_frame(s, g->frames);
	}
	if (s->busy()) {
		return;
	}
	gfx_stage_slot_t *k = s->count ? slot(s, s->count - 1u) : NULL;
	if (k && k->done == k->run.n) {
		k->ready = true;
		count_ready(s);
		k = NULL;
	}
	if (!k) {
		if (s->count == GFX_STAGE_SLOTS) {
			return;
		}
		const unsigned lines = lines_of(place_of(g));
		k = slot(s, s->count);
		const unsigned same = s->next_line < lines ? run_of(g, s->next_line, &k->run) : 0;
		if (!same) {
			s->whole = true;
			count_ready(s);
			return;
		}
		s->next_line += same;
		k->done = 0;
		k->ready = false;
		++s->count;
	}
	const uint32_t from = gfx_stage_address(&k->run, k->done);
	const uint32_t room = k->run.limit - (from & (k->run.limit - 1u));
	const unsigned left = k->run.n - k->done, n = left < room ? left : (unsigned)room;
	uint32_t *to = k->words + k->done;
	k->done += n;
	s->fetch(to, from, n);
}

const uint32_t *gfx_stage_line(gfx_stage_t *s, const gfx_vga_t *g, unsigned y, gfx_stage_run_t *run) {
	const gfx_place_t *p = place_of(g);
	if (g->frames != s->frame) {
		new_frame(s, g->frames);
	}
	if (y < p->y0 || !p->ys) {
		return NULL;
	}
	const unsigned gy = (y - p->y0) / p->ys;
	if (gy >= lines_of(p) || (int)gy == s->last_line) {
		return NULL;
	}
	s->last_line = (int)gy;
	const unsigned same = run_of(g, gy, run);
	if (!same) {
		return NULL;
	}
	gfx_stage_pump(s, g); // notes a copy that has ended
	// The slots before this line's are done with. One being filled stays: its
	// copy cannot be called back.
	while (s->count > 1 && !same_run(&slot(s, 0)->run, run)) {
		s->first = (s->first + 1u) % GFX_STAGE_SLOTS;
		--s->count;
	}
	count_ready(s);
	gfx_stage_slot_t *k = slot(s, 0);
	if (!s->count || !same_run(&k->run, run)) {
		++s->missed;
		s->next_line = gy + same;
		s->whole = false;
		return NULL;
	}
	if (!k->ready) {
		++s->late;
		s->least = 0;
		return NULL;
	}
	if (s->ready < s->least) {
		s->least = s->ready;
	}
	return k->words;
}
