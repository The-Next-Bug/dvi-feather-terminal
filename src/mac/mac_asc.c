// The V8's sound: the Apple Sound Chip's first FIFO, and little else (mac.h).
// What it does is from MAME's asc.cpp (R. Belmont, Tim Douglas;
// BSD-3-Clause), the code ours.

#include <string.h>

#include "mac_internal.h"

#define FIFO 0x400u
#define SAMPLE_NS 44930u // 22257 a second
#define BATCH 32u

enum { REG_VERSION = 0, REG_MODE, REG_CONTROL, REG_FIFO_MODE, REG_STATUS, REG_WAVE, REG_VOLUME, REG_CLOCK };
#define STATUS_HALF 1u  // half empty, or more
#define STATUS_EMPTY 2u // or, being written, full

static uint8_t fifo[FIFO];
static unsigned out, count;
static uint8_t regs[0x800];
static runner_event_t event;
static uint8_t played[1024];
static unsigned played_n;

static void play(void) {
	for (unsigned i = 0; i < BATCH; ++i) {
		static uint8_t sample = 0x80;
		if (count) {
			sample = fifo[out];
			out = (out + 1u) % FIFO;
			--count;
		}
		if (played_n < sizeof played) {
			played[played_n++] = sample;
		}
	}
	regs[REG_STATUS] = (uint8_t)((count < FIFO / 2u ? STATUS_HALF : 0) | (count ? 0 : STATUS_EMPTY));
	if (regs[REG_STATUS] & STATUS_HALF) {
		mac_sound_irq(true);
	}
}

unsigned mac_sound(uint8_t *samples, unsigned n) {
	n = n < played_n ? n : played_n;
	memcpy(samples, played, n);
	memmove(played, played + n, played_n - n);
	played_n -= n;
	return n;
}

uint8_t mac_asc_read(unsigned at) {
	if (at < 0x800u) {
		return fifo[at % FIFO];
	}
	switch (at - 0x800u) {
	case REG_VERSION:
		return 0xe8;
	case REG_MODE:
	case REG_CONTROL:
	case REG_FIFO_MODE:
		return 1;
	case REG_WAVE:
	case REG_CLOCK:
		return 0;
	case REG_STATUS:
		if (!(regs[REG_STATUS] & STATUS_HALF)) {
			mac_sound_irq(false);
		}
		return regs[REG_STATUS];
	default:
		return regs[at - 0x800u];
	}
}

void mac_asc_write(unsigned at, uint8_t v) {
	if (at < FIFO) {
		if (count < FIFO) {
			fifo[(out + count++) % FIFO] = v;
		}
		regs[REG_STATUS] = (uint8_t)((count < FIFO / 2u ? STATUS_HALF : 0) | (count == FIFO ? STATUS_EMPTY : 0));
		if (!regs[REG_STATUS]) {
			mac_sound_irq(false);
		}
		return;
	}
	if (at < 0x800u) {
		return; // no second one
	}
	at -= 0x800u;
	if (at == REG_FIFO_MODE && v & 0x80u) {
		out = count = 0;
		regs[REG_STATUS] = STATUS_HALF | STATUS_EMPTY;
	}
	if (at != REG_STATUS) {
		regs[at] = v;
	}
}

void mac_asc_init(void) {
	memset(&event, 0, sizeof event);
	event.fn = play;
	runner_at(&mac_runner, &event, BATCH * SAMPLE_NS, BATCH * SAMPLE_NS);
}

void mac_asc_reset(void) {
	memset(regs, 0, sizeof regs);
	out = count = played_n = 0;
	regs[REG_STATUS] = STATUS_EMPTY;
}
