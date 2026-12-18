// A tune on the borrowed sound chip (chiptune.h). Cold: main loop only, as
// tune.c.
#include "chiptune.h"

#include <stddef.h>

#include "ay8910.h"
#include "tune.h"

static const chip_io_t *chip; // borrowed from; NULL: nothing plays
static bool was_attached;
static uint8_t saved[AY_STEREO_REG + 1];
static tune_t tune;

void chiptune_play(const chip_io_t *io, uint8_t piece) {
	if (!chip) {
		chip = io;
		for (uint8_t r = 0; r <= AY_STEREO_REG; ++r) {
			saved[r] = io->read(r);
		}
		io->write(AY_STEREO_REG, 0);
		was_attached = io->attach(true);
	}
	tune_start(&tune, piece, chip->write, chip->now());
}

void chiptune_stop(void) {
	if (!chip) {
		return;
	}
	for (uint8_t r = 0; r <= AY_STEREO_REG; ++r) {
		chip->write(r, saved[r]);
	}
	chip->attach(was_attached);
	chip = NULL;
}

void chiptune_poll(void) {
	if (chip && !tune_poll(&tune, chip->now())) {
		chiptune_stop();
	}
}
