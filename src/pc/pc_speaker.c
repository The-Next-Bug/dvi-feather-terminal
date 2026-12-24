// The PC's speaker (bd adn.6.1): the timer's channel 2 and port 61h's bits 0
// (its gate) and 1 (to the speaker), as levels over the machine's time for
// pc_sound.c and src/sound's speaker.h. Its edges are worked out here, not taken from the
// timer when the CPU has got that far, so a tone is steady however the CPU
// runs, and what programs do with it beyond tones comes out too: clicks
// through bit 1 alone, and samples by the length of mode 0's pulses, which
// speaker.h averages.
//
// Tones too high for the output, which programs use for silence, are the
// steady level they average to.

#include "i8254.h"
#include "pc_internal.h"

#define NEVER UINT64_MAX
#define TICK_PS 838095u      // the timer's, picoseconds
#define COUNT_MIN 80u        // of a tone: 14.9 kHz, under half the output's rate
#define BEHIND_NS 20000000u  // more than this is not played in full (speaker.h's jump)

static struct {
	PITState *pit;
	uint32_t loads;  // counts loaded into the channel, seen
	int mode;
	uint64_t edge;   // the output's next change
	uint32_t half;   // ns between them; 0: only that one
	bool out, gate, on, steady;
} sp = {.edge = NEVER};

static void level(uint64_t t) {
	pc_sound_speaker(t, !sp.on ? 0 : sp.steady ? 1 : sp.out ? 2 : 0);
}

// The output's changes up to t.
static void catch_up(uint64_t t) {
	if (sp.edge != NEVER && t > sp.edge && t - sp.edge > BEHIND_NS) {
		sp.edge = t;
	}
	while (sp.edge <= t) {
		sp.out = !sp.out;
		level(sp.edge);
		sp.edge = sp.half ? sp.edge + sp.half : NEVER;
	}
}

static uint32_t ticks_ns(uint32_t ticks) {
	return (uint32_t)((uint64_t)ticks * TICK_PS / 1000u);
}

// A count, or the gate, starts the channel. A new count while a tone sounds
// is taken from its next change on.
static void begin(uint64_t t, bool again) {
	const uint32_t count = (uint32_t)pit_get_initial_count(sp.pit, 2);
	sp.steady = false;
	switch (sp.mode) {
	case 3:
		if (!sp.gate) {
			sp.out = true;
			sp.edge = NEVER;
			break;
		}
		sp.steady = count < COUNT_MIN;
		sp.half = ticks_ns(count) / 2;
		if (sp.steady) {
			sp.edge = NEVER;
		} else if (again || sp.edge == NEVER) {
			sp.out = true;
			sp.edge = t + sp.half;
		}
		break;
	case 0: // low for the count, then high
	case 1:
		sp.out = false;
		sp.half = 0;
		sp.edge = t + ticks_ns(count);
		break;
	default: // pulses of one tick: high
		sp.out = true;
		sp.edge = NEVER;
		break;
	}
	level(t);
}

void pc_speaker_timer(void) {
	const uint64_t t = pc_time_ns();
	catch_up(t);
	const int mode = pit_get_mode(sp.pit, 2);
	const uint32_t loads = pit_get_loads(sp.pit, 2);
	if (mode != sp.mode) {
		sp.mode = mode;
		sp.out = mode != 0; // the control word's
		sp.steady = false;
		sp.edge = NEVER;
		level(t);
	}
	if (loads != sp.loads) {
		sp.loads = loads;
		if (sp.mode != 1) { // that waits for the gate
			begin(t, false);
		}
	}
}

void pc_speaker_port61(uint8_t value) {
	const bool gate = value & 1, on = value & 2;
	if (gate == sp.gate && on == sp.on) {
		return;
	}
	const uint64_t t = pc_time_ns();
	catch_up(t);
	const bool rose = gate && !sp.gate, fell = !gate && sp.gate;
	sp.gate = gate;
	sp.on = on;
	if (sp.loads && ((rose && (sp.mode == 1 || sp.mode == 3)) || (fell && sp.mode == 3))) {
		begin(t, true);
	}
	level(t);
}

void pc_speaker_advance(uint64_t t) {
	catch_up(t);
}

void pc_speaker_reset(PITState *pit) {
	sp.pit = pit;
	sp.loads = pit_get_loads(pit, 2);
	sp.mode = pit_get_mode(pit, 2);
	sp.edge = NEVER;
	sp.half = 0;
	sp.out = true;
	sp.gate = sp.on = sp.steady = false;
	level(pc_time_ns());
}
