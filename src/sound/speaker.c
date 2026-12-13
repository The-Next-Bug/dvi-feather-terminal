#include "speaker.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <string.h>

#define HIGH_PASS_SHIFT 8 // 1 - 1/256 a sample: 20 Hz

// The interrupt is on the writer's core, so keeping the compiler from
// moving the ring's accesses past the counts' is enough.
#define barrier() atomic_signal_fence(memory_order_acq_rel)

void speaker_init(speaker_t *s) {
	memset(s, 0, sizeof *s);
}

// ---- the writer

static void put(speaker_t *s, int32_t sample) {
	uint32_t head = s->head;
	if (head - s->tail >= SPEAKER_RING) {
		++s->dropped;
		return;
	}
	s->ring[head % SPEAKER_RING] = (int16_t)sample;
	barrier();
	s->head = head + 1;
}

void speaker_advance(speaker_t *s, uint64_t t_ns) {
	if (t_ns <= s->at) {
		if (s->at - t_ns > SPEAKER_JUMP_NS) {
			s->at = t_ns;
		}
		return;
	}
	uint64_t gone = t_ns - s->at;
	uint32_t ns = gone > SPEAKER_JUMP_NS ? SPEAKER_JUMP_NS : (uint32_t)gone;
	s->at = t_ns;
	while (ns >= SPEAKER_SAMPLE_NS - s->filled) {
		uint32_t part = SPEAKER_SAMPLE_NS - s->filled;
		put(s, (s->sum + s->level * (int32_t)part) / (int32_t)SPEAKER_SAMPLE_NS);
		ns -= part;
		s->sum = 0;
		s->filled = 0;
	}
	s->sum += s->level * (int32_t)ns;
	s->filled += ns;
}

void speaker_level(speaker_t *s, uint64_t t_ns, int16_t level) {
	speaker_advance(s, t_ns);
	s->level = level;
}

// ---- the reader

// Keep the distance to the writer: 1 to skip a sample, -1 to repeat one.
// By the fewest samples there over a window, as the writer comes in bursts.
// One in 8 reads is 0.05 %, far more than two crystals differ by and
// nothing one hears.
static int correction(speaker_t *s, uint32_t there) {
	if (there < s->low) {
		s->low = there;
	}
	if (++s->reads < SPEAKER_WINDOW) {
		return 0;
	}
	uint32_t low = s->low;
	s->reads = 0;
	s->low = SPEAKER_RING;
	return low > SPEAKER_KEEP + SPEAKER_SLACK ? 1 : low < SPEAKER_KEEP - SPEAKER_SLACK ? -1 : 0;
}

void speaker_render(speaker_t *s, int32_t *out, unsigned frames) {
	uint32_t tail = s->tail, there = s->head - tail;
	barrier();
	if (!s->playing && there >= SPEAKER_START) {
		s->playing = 1;
		s->reads = 0;
		s->low = SPEAKER_RING;
	}
	unsigned hold = frames; // samples of the last level before the ring's
	if (s->playing) {
		int c = correction(s, there);
		hold = c < 0 ? 1 : 0;
		if (c > 0) {
			++tail;
			--there;
		}
	}
	int32_t last = s->last, high = s->high;
	for (unsigned f = 0; f < frames; ++f) {
		int32_t sample = last;
		if (f >= hold && there) {
			sample = s->ring[tail % SPEAKER_RING];
			++tail;
			--there;
		} else if (f >= hold && s->playing) {
			s->playing = 0;
			++s->dry;
		}
		// The speaker's own high-pass: a level that stays is silence.
		high += (sample - last) * (1 << HIGH_PASS_SHIFT) - (high >> HIGH_PASS_SHIFT);
		last = sample;
		out[f] = high >> HIGH_PASS_SHIFT;
	}
	s->last = last;
	s->high = high;
	barrier();
	s->tail = tail;
}
