#ifndef CHIPTUNE_H
#define CHIPTUNE_H

// A tune (tune.h) on the board's sound chip while set-up is open: the chime
// for a new Sound chip level or Stereo (bios-ui's w_sound.c, every
// firmware's) and the terminal's demo (setupflow.c). The machine stands
// still then, so its chip is borrowed: attached if no machine has it, its
// registers kept and put back when the piece ends or is stopped. One tune at
// a time, from the main loop only.

#include <stdbool.h>
#include <stdint.h>

// The chip, as the board has it (audio.h's AY-3-8910).
typedef struct {
	uint32_t (*now)(void);   // a millisecond clock
	bool (*attach)(bool on); // heard or not; whether it was before
	void (*write)(uint8_t reg, uint8_t value);
	uint8_t (*read)(uint8_t reg);
} chip_io_t;

// Piece (TUNE_*) from its start, in place of one still playing. The program's
// own choice of stereo (AY_STEREO_REG) is set aside: the Stereo setting's is
// heard.
void chiptune_play(const chip_io_t *io, uint8_t piece);
// What is due, each main-loop pass; the chip is given back after the last note.
void chiptune_poll(void);
// Over now, the chip given back (nothing if none plays).
void chiptune_stop(void);

#endif
