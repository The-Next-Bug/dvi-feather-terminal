#include "fm.h"

#include <stdatomic.h>

#define SAMPLE_QUARTERS 125u // us / 4: 32 kHz
#define BEHIND_US 20000u     // more is dropped (nobody played)

void fm_write(fm_t *fm, uint8_t reg, uint8_t value) {
	const uint32_t head = fm->head;
	if (head - fm->tail >= FM_QUEUE) {
		++fm->lost;
		return;
	}
	fm->queue[head % FM_QUEUE] = (uint16_t)(reg << 8 | value);
	atomic_thread_fence(memory_order_release);
	fm->head = head + 1;
}

bool fm_play(fm_t *fm, uint32_t now_us) {
	if (!fm->started) {
		fm->started = true;
		fm->last_us = now_us;
	}
	const uint32_t gone = now_us - fm->last_us;
	fm->last_us = now_us;
	fm->due += (gone > BEHIND_US ? BEHIND_US : gone) * 4;
	if (fm->due < SAMPLE_QUARTERS) {
		return false;
	}
	fm->due -= SAMPLE_QUARTERS;
	uint32_t tail = fm->tail;
	const uint32_t head = fm->head;
	atomic_thread_fence(memory_order_acquire);
	for (; tail != head; ++tail) {
		const uint16_t w = fm->queue[tail % FM_QUEUE];
		opl2_write(&fm->chip, (uint8_t)(w >> 8), (uint8_t)w);
	}
	fm->tail = tail;
	// Four full operators fill the range; more at once are rare, and clipped.
	const int32_t v = opl2_sample(&fm->chip);
	speaker_sample(&fm->out, v > 16383 ? 32767 : v < -16383 ? -32767 : v * 2);
	return true;
}
