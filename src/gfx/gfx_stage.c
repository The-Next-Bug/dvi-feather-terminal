// A VGA's picture from lines fetched ahead of core 1 (gfx_stage.h).

#include "gfx_stage.h"

#include <stddef.h>

// Between two frames, how long before the first line an image begins, and
// after the last one's end while the gap is not known. The gap is that between
// the lines' drawing, not the signal's: video.c draws two lines ahead, so a
// picture as high as the output has its first line drawn a line's time (31 us at
// 640x480) after its last, before the blanking (bd adn.30.15).
#define LEAD_US 250u
#define FIRST_GAP_US 500u
#define GAP_MAX_US 20000u // longer: the screen was blank, or a mode changed
// Fewer lines ready are short: while they are drawn, and before the first one
// once the ring had this long to fill. Well under LEAD_US and GFX_VGA_LEAD
// lines' time (211 us at 800x600), or nothing saves the first line.
#define SHORT_BELOW 6u
#define SHORT_AFTER_US 100u

void gfx_stage_start(gfx_stage_t *s, gfx_vga_t *g, bool (*busy)(void),
	void (*fetch)(uint32_t *to, uint32_t from, unsigned n)) {
	gfx_vga_begin(g); // no wait for its first line to fetch it
	*s = (gfx_stage_t){.busy = busy, .fetch = fetch, .g = g, .last_line = -1, .least = GFX_STAGE_SLOTS,
		.frame = g->begun, .ended = g->ended};
}

// The guest lines on the screen.
static unsigned lines_of(const gfx_vga_t *g) {
	const gfx_place_t *p = gfx_vga_place(g);
	const unsigned out_h = p->out_h - g->covered;
	if (p->y0 >= out_h || !p->ys) {
		return 0;
	}
	const unsigned fit = (out_h - p->y0 + p->ys - 1u) / p->ys;
	return p->h < fit ? p->h : fit;
}

static bool same_run(const gfx_vga_run_t *a, const gfx_vga_run_t *b) {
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
	s->stale = false;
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

static void pump(gfx_stage_t *s) {
	const gfx_vga_t *g = s->g;
	if (g->begun != s->frame) {
		new_frame(s, g->begun);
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
		const unsigned lines = lines_of(g);
		k = slot(s, s->count);
		const unsigned same = s->next_line < lines ? gfx_vga_run(g, s->next_line, &k->run) : 0;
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
	const uint32_t from = gfx_vga_address(&k->run, k->done);
	const uint32_t room = k->run.limit - (from & (k->run.limit - 1u));
	const unsigned left = k->run.n - k->done, n = left < room ? left : (unsigned)room;
	uint32_t *to = k->words + k->done;
	k->done += n;
	s->fetch(to, from, n);
}

// Changes with what the lines ahead were worked out from, the start address
// aside: a new mode.
static uint32_t shape_of(const gfx_vga_t *g, const gfx_vga_run_t *run) {
	const gfx_place_t *p = gfx_vga_place(g);
	const uint32_t stride = g->packed_shown ? g->packed.stride : g->text.stride;
	const uint32_t rows = g->packed_shown ? g->packed.char_h + 64u : g->text.char_h;
	return ((((p->y0 * 31u + p->h) * 31u + p->ys) * 31u + rows) * 31u + run->n) * 31u + stride;
}

// The words of output line y, or NULL: not there, or none wanted.
static const uint32_t *words_of(gfx_stage_t *s, unsigned y) {
	const gfx_vga_t *g = s->g;
	const gfx_place_t *p = gfx_vga_place(g);
	if (y < p->y0 || !p->ys) {
		return NULL;
	}
	const unsigned gy = (y - p->y0) / p->ys;
	if (gy >= lines_of(g)) {
		return NULL;
	}
	const bool again = (int)gy == s->last_line;
	if (again && !s->stale) {
		return NULL; // the line above is the same
	}
	if ((int)gy > s->last_line + 1) {
		s->settling = true; // lines were left out: the picture was off, or has moved
	}
	s->last_line = (int)gy;
	gfx_vga_run_t run;
	const unsigned same = gfx_vga_run(g, gy, &run);
	if (!same) {
		s->shape = 0; // blank, as while the palette is loaded: a change too
		return NULL;
	}
	const uint32_t shape = shape_of(g, &run);
	if (shape != s->shape) {
		s->shape = shape;
		s->settling = true;
	}
	pump(s); // notes a copy that has ended
	if (again) { // it may have come since; counted already
		const gfx_stage_slot_t *k = slot(s, 0);
		s->stale = !(s->count && k->ready && same_run(&k->run, &run));
		return s->stale ? NULL : k->words;
	}
	s->stale = false;
	// The slots before this line's are done with. One being filled stays: its
	// copy cannot be called back.
	while (s->count > 1 && !same_run(&slot(s, 0)->run, &run)) {
		s->first = (s->first + 1u) % GFX_STAGE_SLOTS;
		--s->count;
	}
	count_ready(s);
	const gfx_stage_slot_t *k = slot(s, 0);
	const bool there = s->count && same_run(&k->run, &run);
	if (there && k->ready) {
		s->settling = false;
		if (s->ready < s->least) {
			s->least = s->ready;
		}
		return k->words;
	}
	s->stale = true;
	if (s->settling) {
		++s->missed;
	} else {
		++s->late;
		s->late_line = gy;
		s->least = 0;
	}
	if (!there) {
		s->next_line = gy + same; // too late for this one
		s->whole = false;
		count_ready(s);
	}
	return NULL;
}

// No time between the frames to fetch ahead in: the next image begins as soon
// as the last one has ended, and its first line cannot wait for the memory.
static bool no_gap(const gfx_stage_t *s) {
	return s->gap_us && s->gap_us <= 2u * LEAD_US && gfx_vga_place(s->g)->y0 < GFX_VGA_LEAD;
}

void gfx_stage_line(gfx_stage_t *s, uint32_t *px, const uint32_t *prev, unsigned y, uint32_t now_us) {
	gfx_vga_t *g = s->g;
	if (gfx_vga_covered(g, px, y)) {
		return; // the next image may be under way
	}
	if (!y && now_us - s->ended_us < GAP_MAX_US) {
		s->gap_us = now_us - s->ended_us;
	}
	gfx_vga_enter(g, y);
	if (g->begun != s->frame) {
		new_frame(s, g->begun);
	}
	const bool stale = s->stale;
	const uint32_t *words = words_of(s, y);
	pump(s);
	// A doubled line that has come meanwhile is drawn, not copied.
	gfx_vga_draw(g, words, px, stale && words ? NULL : prev, y);
	gfx_vga_leave(g, y);
	if (g->ended != s->ended) {
		s->ended = g->ended;
		s->ended_us = now_us;
	}
}

void gfx_stage_pump(gfx_stage_t *s, uint32_t now_us) {
	gfx_vga_t *g = s->g;
	if (!g->drawing && gfx_vga_place(g)->y0 < GFX_VGA_LEAD) {
		const uint32_t gap = s->gap_us ? s->gap_us : FIRST_GAP_US;
		if (no_gap(s) || now_us - s->ended_us >= gap - LEAD_US) {
			gfx_vga_begin(g);
		}
	}
	pump(s);
}

bool gfx_stage_short(gfx_stage_t *s, uint32_t now_us) {
	if (s->frame != s->seen) {
		s->seen = s->frame;
		s->seen_us = now_us;
	}
	return s->ready < SHORT_BELOW && (s->last_line >= 0 || no_gap(s) || now_us - s->seen_us > SHORT_AFTER_US);
}
