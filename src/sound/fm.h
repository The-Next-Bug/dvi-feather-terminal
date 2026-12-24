#ifndef FM_H
#define FM_H

// An OPL2 (opl2.h) that plays on a core of its own (bd adn.6.2): the
// machine's core queues register writes, the player makes a sample whenever
// one is due by the clock, and the mixer takes them from a speaker_t's ring.
// The player is core 1's, between the lines of the picture, or the main
// loop's. A write is heard from the player's next sample on; a player in the
// main loop makes samples in runs, so it hears writes at their ends.
//
// One writer, one player, one reader; nobody waits. SRAM code.

#include <stdbool.h>
#include <stdint.h>

#include "opl2.h"
#include "speaker.h"

#define FM_QUEUE 256u // register writes

typedef struct fm {
	opl2_t chip;
	speaker_t out;
	uint16_t queue[FM_QUEUE]; // register << 8 | value
	volatile uint32_t head, tail; // counts: written, taken
	uint32_t last_us, due; // the player's: the clock seen, quarters of a us not yet played
	volatile uint32_t lost; // writes, no room for them
	volatile bool started;
} fm_t;

// Silent. Neither player nor reader may have it.
void fm_init(fm_t *fm);
// The machine's.
void fm_write(fm_t *fm, uint8_t reg, uint8_t value);
// The player's: at the clock's now_us, one sample if one is due. Whether
// it made one (call again).
bool fm_play(fm_t *fm, uint32_t now_us);

#endif
