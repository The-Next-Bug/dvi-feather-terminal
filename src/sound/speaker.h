#ifndef SPEAKER_H
#define SPEAKER_H

// A machine's speaker (bd c0e.9.1): an output level that its program
// switches at points of the machine's time (a PC's port 61h, a TRS-80's
// port 90h, a small DAC, a cassette output), as samples for the mixer. The
// samples are made when the level changes, each the level's average over
// its time, so a tone made by pulse width comes out right, and the memory
// is the same however busy the speaker is.
//
// One writer, the machine in the main loop (speaker_level, speaker_advance),
// and one reader, the mixer in the audio engine's refill interrupt
// (speaker_render), on the same core or another: neither ever waits for the
// other.
// Between them are 20 to 30 ms of sound, as the machine runs in slices of
// up to 10 ms and the reader takes 8 ms at a time:
// - nothing is played until SPEAKER_START samples are there;
// - run dry (the machine stands still: a menu, a slow disk), the last level
//   is held, which the high-pass behind it turns to silence without a click,
//   until SPEAKER_START are there again;
// - full (nobody reads: no DAC), new samples are dropped;
// - the DAC's clock is not the machine's: the reader repeats or skips a
//   sample now and then to keep the distance.
//
// Portable; SRAM code (it runs in the interrupt).

#include <stdint.h>

#define SPEAKER_SAMPLE_NS 31250u    // a sample's time: 32 kHz (MIXER_RATE)
#define SPEAKER_RING 1024u          // samples: 32 ms
#define SPEAKER_START 704u          // samples there before it plays
#define SPEAKER_KEEP 640u           // those to be there, at the least, when the reader comes
#define SPEAKER_SLACK 32u           // either way, before it is corrected
#define SPEAKER_WINDOW 8u           // reads between corrections of one sample
#define SPEAKER_JUMP_NS 20000000u   // a longer step of the time is not played in full
#define SPEAKER_ONE 10922           // a level for the 1 of a one-bit speaker: as loud as an AY channel

typedef struct speaker {
	// The writer's.
	uint64_t at;     // the machine's time, ns, up to which the level is in
	int32_t sum;     // the sample being made: level x ns
	uint32_t filled; // ns of it
	int32_t level;
	uint32_t dropped; // samples, no room for them
	// Between the two: counts of samples, never wrapped to the ring's size.
	int16_t ring[SPEAKER_RING];
	volatile uint32_t head; // written
	volatile uint32_t tail; // read
	// The reader's.
	int32_t last;   // the last sample
	int32_t high;   // the high-pass's output, 1/256ths
	uint32_t dry;   // how often it ran dry
	uint32_t low;   // the fewest samples there in this window
	uint8_t reads;  // of this window
	volatile uint8_t playing;
} speaker_t;

// Silent, at level 0 and time 0. Before the mixer has it.
void speaker_init(speaker_t *s);

// The level from the machine's time t_ns on (runner_time): 0 and
// SPEAKER_ONE, or anything in between for a DAC, -32768 to 32767 at most. A
// time a little before the last one counts as that one; one long before it
// is a clock that started again.
void speaker_level(speaker_t *s, uint64_t t_ns, int16_t level);

// The level stays until t_ns. After every runner_run, with the runner's
// time_ns: a level that does not change needs samples too.
void speaker_advance(speaker_t *s, uint64_t t_ns);

// Instead of levels: the next sample itself, by a writer that makes them at
// SPEAKER_SAMPLE_NS (fm.h).
void speaker_sample(speaker_t *s, int32_t sample);

// The reader's: the next frames samples, centered on 0 (twice an int16_t's
// range at most).
void speaker_render(speaker_t *s, int32_t *out, unsigned frames);

#endif
