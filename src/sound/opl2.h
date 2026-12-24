#ifndef OPL2_H
#define OPL2_H

// A YM3812 (OPL2), the AdLib's FM chip (bd adn.6.4): nine channels of two
// operators, four waveforms, the rhythm mode; its timers are the machine's
// (src/pc/pc_opl.c). It makes one sample at a time, at the mixer's rate:
// its operators step at that rate instead of the chip's 49716 Hz, its
// envelopes and vibrato keep the chip's.
//
// Portable; no const data, so that core 1 can run it (opl2_init,
// cold, copies its tables). About 50 instructions an operator that sounds.

#include <stdbool.h>
#include <stdint.h>

#define OPL2_ENV_MAX 511
enum { OPL2_ATTACK, OPL2_DECAY, OPL2_SUSTAIN, OPL2_RELEASE, OPL2_OFF };

typedef struct {
	uint32_t phase, step; // a turn is 2^32
	int32_t out, before;  // its last two samples (before: for the feedback)
	uint16_t env;         // 0 (loudest) to 511
	uint16_t level;       // total level and key scaling, as env
	uint8_t state;        // OPL2_ATTACK..OPL2_OFF
	uint8_t wave;
	bool tremolo;
	uint8_t rate;         // of its state, key scaling in it: 0-63
	uint8_t r20, r40, r60, r80; // its registers
} opl2_slot_t;

typedef struct {
	opl2_slot_t slot[18]; // channel n's modulator and carrier: 2n, 2n + 1
	uint16_t fnum[9];
	uint8_t block[9], key[9], feedback[9];
	bool add[9];
	uint8_t rhythm;    // register BDh's
	bool waves, notesel;
	uint32_t clock;    // the chip's samples
	uint32_t part;     // and the fraction of one, of 2^16
	uint32_t noise;
	uint8_t tremolo, tremolo_at, vibrato_at;
	uint16_t sine[256]; // a quarter: -log2, 1/256ths
	uint16_t power[256]; // 2^x
} opl2_t;

void opl2_init(opl2_t *o);
void opl2_write(opl2_t *o, uint8_t reg, uint8_t value);
// The next sample: nine channels of +-4084 at the most.
int32_t opl2_sample(opl2_t *o);

#endif
