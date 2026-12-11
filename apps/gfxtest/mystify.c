#include "mystify.h"

#include "pico/stdlib.h"

#define FIGURES 2
#define CORNERS 4
#define TRAIL 8      // copies of a figure, the newest included
#define TRAIL_STEP 5 // frames from one copy to the next
#define HISTORY (TRAIL * TRAIL_STEP)
_Static_assert(FIGURES * CORNERS * TRAIL <= GFX_LINES_MAX, "the lines fit the list");

// See gfx_lines_t.max_pixels. Never reached in 1.7 million scanlines tried
// on the host, with longer trails: the most was 1232.
#define MAX_LINE_PIXELS 2000

// Positions and speeds in 1/16 pixel.
typedef struct {
	int x, y, vx, vy;
} corner_t;

typedef struct {
	uint16_t x[CORNERS], y[CORNERS], color;
} shape_t;

static corner_t corners[FIGURES][CORNERS];
static shape_t history[FIGURES][HISTORY]; // a ring, history[][at] the newest
static unsigned at;
static unsigned hue[FIGURES]; // 0 to HUES - 1
static gfx_line_list_t lists[2];
static unsigned shown; // the list last handed over
static gfx_lines_t lines;
static uint32_t seed;

#define HUES 1536 // six ramps of 256

static uint32_t rnd(void) { // xorshift32
	seed ^= seed << 13;
	seed ^= seed >> 17;
	seed ^= seed << 5;
	return seed;
}

// A speed of 1.5 to 5 pixels a frame.
static int speed(void) {
	return 24 + (int)(rnd() % 57);
}

// The fully saturated color at h, RGB565.
static uint16_t hue_color(unsigned h) {
	unsigned up = h & 255, dn = 255 - up, s = h >> 8;
	unsigned r = s == 0 || s == 5 ? 255 : s == 1 ? dn : s == 4 ? up : 0;
	unsigned g = s == 1 || s == 2 ? 255 : s == 0 ? up : s == 3 ? dn : 0;
	unsigned b = s == 3 || s == 4 ? 255 : s == 2 ? up : s == 5 ? dn : 0;
	return (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | b >> 3);
}

// One coordinate on by its speed v; off the edge at 0 or max, back in at a
// new speed, so the figures never repeat.
static int bounce(int p, int *v, int max) {
	p += *v;
	if (p < 0) {
		p = 0;
		*v = speed();
	} else if (p > max) {
		p = max;
		*v = -speed();
	}
	return p;
}

static void step(void) {
	at = (at + 1) % HISTORY;
	for (unsigned f = 0; f < FIGURES; ++f) {
		shape_t *s = &history[f][at];
		for (unsigned i = 0; i < CORNERS; ++i) {
			corner_t *c = &corners[f][i];
			c->x = bounce(c->x, &c->vx, (lines.w - 1) * 16);
			c->y = bounce(c->y, &c->vy, (lines.h - 1) * 16);
			s->x[i] = (uint16_t)(c->x / 16);
			s->y[i] = (uint16_t)(c->y / 16);
		}
		hue[f] = (hue[f] + 2) % HUES;
		s->color = hue_color(hue[f]);
	}
}

// The figures and their trails, the newest on top.
static void draw(gfx_line_list_t *list) {
	gfx_line_t *l = list->line;
	for (unsigned t = TRAIL; t-- > 0;) {
		for (unsigned f = 0; f < FIGURES; ++f) {
			const shape_t *s = &history[f][(at + HISTORY - t * TRAIL_STEP) % HISTORY];
			for (unsigned i = 0; i < CORNERS; ++i) {
				unsigned j = (i + 1) % CORNERS;
				gfx_line_set(l++, s->x[i], s->y[i], s->x[j], s->y[j], s->color);
			}
		}
	}
	list->n = (unsigned)(l - list->line);
}

void mystify_start(unsigned w, unsigned h) {
	lines = (gfx_lines_t){.w = (uint16_t)w, .h = (uint16_t)h, .max_pixels = MAX_LINE_PIXELS};
	seed = time_us_32() | 1;
	for (unsigned f = 0; f < FIGURES; ++f) {
		hue[f] = (rnd() % HUES / 2 + f * HUES / 2) % HUES; // apart
		for (unsigned i = 0; i < CORNERS; ++i) {
			corners[f][i] = (corner_t){
				.x = (int)(rnd() % w) * 16, .y = (int)(rnd() % h) * 16,
				.vx = rnd() & 1 ? speed() : -speed(), .vy = rnd() & 1 ? speed() : -speed(),
			};
		}
	}
	for (unsigned i = 0; i < HISTORY; ++i) {
		step(); // a whole trail from the first frame
	}
	shown = 0;
	draw(&lists[0]);
	gfx_lines_show(&lines, &lists[0]);
}

gfx_lines_t *mystify_lines(void) {
	return &lines;
}

void mystify_poll(void) {
	if (!gfx_lines_free(&lines)) {
		return;
	}
	step();
	shown ^= 1;
	draw(&lists[shown]);
	gfx_lines_show(&lines, &lists[shown]);
}
