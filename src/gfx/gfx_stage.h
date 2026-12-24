#ifndef GFX_STAGE_H
#define GFX_STAGE_H

// A VGA's lines fetched ahead of core 1 (bd adn.30.6): the addresses each
// line reads (gfx_vga.h's planes, a word an address) are copied from a
// slower memory into a ring here by a DMA channel, some lines before they are
// drawn. In a text mode a row of cells is fetched once; its fonts are not
// fetched.
//
// A frame's lines are fetched once the frame before has ended (gfx_vga_t's
// frames), when its start address is known.
//
// All of it runs on core 1. gfx_stage_pump, called often (between lines too),
// starts the next copy once the last has ended; it never waits.

#include <stdbool.h>
#include <stdint.h>

#include "gfx.h"

#define GFX_STAGE_SLOTS 16u
#define GFX_STAGE_WORDS 100u // addresses a line at most

typedef struct {
	uint32_t at, bank; // the first address, and the bank bit in all of them
	uint32_t limit;    // addresses run on up to a multiple of it, then wrap
	uint32_t wrap;     // the mask they wrap by
	unsigned n;
} gfx_stage_run_t;

typedef struct {
	gfx_stage_run_t run;
	unsigned done; // words fetched or on their way
	bool ready;
	uint32_t words[GFX_STAGE_WORDS];
} gfx_stage_slot_t;

typedef struct {
	// The copy: n words from address `from` of the planes. Set by the program.
	bool (*busy)(void);
	void (*fetch)(uint32_t *to, uint32_t from, unsigned n);
	gfx_stage_slot_t slots[GFX_STAGE_SLOTS];
	unsigned first, count; // the slots in use, oldest first
	unsigned next_line;    // the guest line to fetch next
	int last_line;         // the one drawn last, -1: none in this frame yet
	uint32_t frame;        // gfx_vga_t's frames: the one being fetched
	bool whole;            // all of its lines are fetched or on their way
	// Since the start; any core may read them.
	volatile uint32_t late;   // lines whose copy had not ended
	volatile uint32_t missed; // not fetched at all: the picture changed
	volatile uint32_t ready;  // slots ready now, all of them once the frame is whole
	volatile uint32_t least;  // slots ready when a line was drawn, at least
} gfx_stage_t;

void gfx_stage_init(gfx_stage_t *s, bool (*busy)(void), void (*fetch)(uint32_t *to, uint32_t from, unsigned n));

// Start what copy can be started.
void gfx_stage_pump(gfx_stage_t *s, const gfx_vga_t *g);

// Output line y is about to be drawn: its words (run says which), or NULL:
// a border, a line again, or one not there (counted in late or missed).
const uint32_t *gfx_stage_line(gfx_stage_t *s, const gfx_vga_t *g, unsigned y, gfx_stage_run_t *run);

// Address i of a run.
static inline uint32_t gfx_stage_address(const gfx_stage_run_t *r, unsigned i) {
	return ((r->at + i) & r->wrap) | r->bank;
}

#endif
