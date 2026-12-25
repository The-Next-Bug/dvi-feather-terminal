#ifndef GFX_STAGE_H
#define GFX_STAGE_H

// A VGA's picture drawn from lines fetched ahead of core 1 (bd adn.30.6,
// adn.30.8): the addresses each line reads (gfx.h's gfx_vga_run, a word an
// address) are copied from a slower memory, which core 1 does not read, into
// a ring here by a DMA channel, some lines before they are drawn. In a text
// mode a row of cells is fetched once.
//
// An image's lines are fetched once it has begun (gfx_vga_t's begun), when
// its start address is known: some lines before its first or, where there are
// none above it, between the frames. A line that has not come in time shows
// the one above it again.
//
// All of it runs on core 1, but gfx_stage_start. Nothing waits.

#include <stdbool.h>
#include <stdint.h>

#include "gfx.h"

#define GFX_STAGE_SLOTS 16u

typedef struct {
	gfx_vga_run_t run;
	unsigned done; // words fetched or on their way
	bool ready;
	uint32_t words[GFX_VGA_WORDS];
} gfx_stage_slot_t;

typedef struct {
	// The copy: n words from address `from` of the planes. Set by the program.
	bool (*busy)(void);
	void (*fetch)(uint32_t *to, uint32_t from, unsigned n);
	gfx_vga_t *g;
	gfx_stage_slot_t slots[GFX_STAGE_SLOTS];
	unsigned first, count; // the slots in use, oldest first
	unsigned next_line;    // the guest line to fetch next
	int last_line;         // the one drawn last, -1: none in this frame yet
	bool stale;            // it was not there: the line above it was drawn
	uint32_t shape;        // of the picture then (shape_of)
	bool settling;         // it has changed, and no line has been there since
	uint32_t frame;        // gfx_vga_t's begun: the image being fetched
	bool whole;            // all of its lines are fetched or on their way
	// An image without lines above it begins between the frames: when the last
	// one ended (gfx_vga_t's ended), and how long after it the next frame's
	// first line was wanted, 0: not known yet.
	uint32_t ended, ended_us, gap_us;
	uint32_t seen, seen_us; // gfx_stage_short's: the image it saw last, since when
	// Since the start; any core may read them.
	volatile uint32_t late;   // lines not there in time
	volatile uint32_t late_line; // the last of them, a guest line
	volatile uint32_t missed; // the same, but as the mode changed under them
	volatile uint32_t ready;  // slots ready now, all of them once the frame is whole
	volatile uint32_t least;  // slots ready when a line was drawn, at least
} gfx_stage_t;

// For the picture g from here on, with its first image begun. While no core
// is in another of these functions with s and no copy runs.
void gfx_stage_start(gfx_stage_t *s, gfx_vga_t *g, bool (*busy)(void),
	void (*fetch)(uint32_t *to, uint32_t from, unsigned n));

// As gfx_vga_line, of every line in order; now: any clock in microseconds.
void gfx_stage_line(gfx_stage_t *s, uint32_t *px, const uint32_t *prev, unsigned y, uint32_t now_us);

// Start what copy can be started, and the next image if it is time. Called
// often, between lines too.
void gfx_stage_pump(gfx_stage_t *s, uint32_t now_us);

// Whether lines run short, so that what keeps the memory busy should stop until
// there are more. After each of the two above.
bool gfx_stage_short(gfx_stage_t *s, uint32_t now_us);

#endif
