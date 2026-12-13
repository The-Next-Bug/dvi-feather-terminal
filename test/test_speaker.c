// The speaker (src/sound/speaker.c, bd c0e.9.1) with a machine writing in
// slices and the mixer reading blocks of 8 ms, each on its own clock.
#include <stdlib.h>
#include <string.h>

#include "mixer.h"
#include "speaker.h"
#include "test.h"

#define RATE MIXER_RATE
#define BLOCK MIXER_MAX_FRAMES
#define MS 1000000ull // ns
#define BLOCK_NS (BLOCK * (uint64_t)SPEAKER_SAMPLE_NS)
#define SECONDS 4 // the most kept

static speaker_t sp;
static int32_t heard[SECONDS * RATE + BLOCK];
static unsigned heard_n;
static uint64_t machine_ns; // the machine's time
static uint64_t wall_ns;    // the reader's, in which blocks are due
static uint64_t block_at, block_ns;

// A square wave (or pulses: on for on_ns of each period); 0: the level stays.
static uint64_t period_ns, on_ns, edge_at;
static bool edge_on;

static void start(void) {
	speaker_init(&sp);
	heard_n = 0;
	machine_ns = wall_ns = 0;
	block_at = block_ns = BLOCK_NS;
	period_ns = on_ns = edge_at = 0;
	edge_on = false;
}

static void tone(uint64_t period, uint64_t on) {
	period_ns = period;
	on_ns = on;
	edge_at = machine_ns;
	edge_on = false;
}

static void read_block(void) {
	static int32_t lost[BLOCK];
	bool keep = heard_n + BLOCK <= sizeof heard / sizeof heard[0];
	speaker_render(&sp, keep ? heard + heard_n : lost, BLOCK);
	heard_n += keep ? BLOCK : 0;
}

// Time passes without the machine running.
static void wait(uint64_t ns) {
	wall_ns += ns;
	while (block_at <= wall_ns) {
		read_block();
		block_at += block_ns;
	}
}

// The machine runs ns of its time at once.
static void machine(uint64_t ns) {
	uint64_t end = machine_ns + ns;
	while (period_ns && edge_at <= end) {
		edge_on = !edge_on;
		speaker_level(&sp, edge_at, edge_on ? SPEAKER_ONE : 0);
		edge_at += edge_on ? on_ns : period_ns - on_ns;
	}
	machine_ns = end;
	speaker_advance(&sp, end);
}

// ns in slices: as the main loop runs it.
static void run(uint64_t ns, uint64_t slice) {
	for (uint64_t done = 0; done < ns; done += slice) {
		wait(slice);
		machine(slice);
	}
}

static unsigned rises(unsigned from, unsigned to) {
	unsigned n = 0;
	for (unsigned f = from + 1; f < to; ++f) {
		n += heard[f - 1] < 0 && heard[f] >= 0;
	}
	return n;
}

static int32_t biggest(unsigned from, unsigned to) {
	int32_t most = 0;
	for (unsigned f = from; f < to; ++f) {
		int32_t v = abs(heard[f]);
		most = v > most ? v : most;
	}
	return most;
}

// The biggest change between two samples.
static int32_t steepest(unsigned from, unsigned to) {
	int32_t most = 0;
	for (unsigned f = from + 1; f < to; ++f) {
		int32_t v = abs(heard[f] - heard[f - 1]);
		most = v > most ? v : most;
	}
	return most;
}

// Frequencies come out right whatever the slice, at half the step each
// side of 0, without a gap or a lost sample.
static void test_square(void) {
	static const unsigned hz[] = {100, 440, 1000, 3500};
	static const uint64_t slices[] = {100000, MS, 7 * MS, 10 * MS};
	for (unsigned i = 0; i < sizeof hz / sizeof hz[0]; ++i) {
		for (unsigned k = 0; k < sizeof slices / sizeof slices[0]; ++k) {
			start();
			uint64_t period = 1000000000u / hz[i];
			tone(period, period / 2);
			run(2100 * MS, slices[k]);
			unsigned got = rises(RATE, 2 * RATE);
			unsigned off = 1 + hz[i] / 2000; // the distance being corrected
			CHECK(got + off >= hz[i] && got <= hz[i] + off);
			if (got + off < hz[i] || got > hz[i] + off) {
				fprintf(stderr, "  %u Hz in slices of %u us: %u\n", hz[i], (unsigned)(slices[k] / 1000), got);
			}
			CHECK_EQ(sp.dry, 0);
			CHECK_EQ(sp.dropped, 0);
			int32_t peak = biggest(RATE, 2 * RATE);
			CHECK(peak > SPEAKER_ONE * 2 / 5 && peak < SPEAKER_ONE * 2 / 3);
		}
	}
}

// The samples themselves: the level averaged over each one's time, also
// with many changes within one.
static void test_average(void) {
	start();
	speaker_level(&sp, 0, 1000);
	speaker_advance(&sp, 2 * SPEAKER_SAMPLE_NS); // two whole ones
	speaker_level(&sp, 2 * SPEAKER_SAMPLE_NS + SPEAKER_SAMPLE_NS / 2, 0);
	speaker_level(&sp, 3 * SPEAKER_SAMPLE_NS, -32768);
	speaker_advance(&sp, 4 * SPEAKER_SAMPLE_NS);
	CHECK_EQ(sp.head, 4);
	CHECK_EQ(sp.ring[0], 1000);
	CHECK_EQ(sp.ring[1], 1000);
	CHECK_EQ(sp.ring[2], 500);
	CHECK_EQ(sp.ring[3], -32768);
	uint64_t t = 4 * SPEAKER_SAMPLE_NS;
	for (unsigned i = 0; i < 10; ++i) { // ten pulses in one sample, 1/5 of the time
		speaker_level(&sp, t + i * 3125u, 32767);
		speaker_level(&sp, t + i * 3125u + 625, 0);
	}
	speaker_advance(&sp, t + SPEAKER_SAMPLE_NS);
	CHECK_EQ(sp.head, 5);
	CHECK_EQ(sp.ring[4], 32767 / 5);
}

// A tone made by the width of 20 kHz pulses, as speech on a PC's speaker:
// the tone is there, the pulses are not.
static void test_pulse_width(void) {
	start();
	const uint64_t pulse = 50000; // ns
	for (unsigned ms = 0; ms < 2000; ++ms) {
		wait(MS);
		bool loud = ms / 2 % 2; // 250 Hz between 3/4 and 1/4
		for (uint64_t t = 0; t < MS; t += pulse) {
			speaker_level(&sp, machine_ns + t, SPEAKER_ONE);
			speaker_level(&sp, machine_ns + t + (loud ? pulse * 3 / 4 : pulse / 4), 0);
		}
		machine_ns += MS;
		speaker_advance(&sp, machine_ns);
	}
	unsigned periods = 0; // of the smoothed signal: a pulse is 1.6 samples
	int32_t before = 0, most = 0;
	for (unsigned f = RATE / 2; f < RATE * 3 / 2; ++f) {
		int32_t mean = 0;
		for (unsigned i = 0; i < 8; ++i) { // 8 samples: 5 pulses
			mean += heard[f + i] / 8;
		}
		periods += before < 0 && mean >= 0;
		before = mean;
		most = mean > most ? mean : most;
	}
	CHECK_EQ(periods, 250);
	// Half the speaker's step between them: a quarter each side.
	CHECK(most > SPEAKER_ONE / 5 && most < SPEAKER_ONE * 2 / 5);
}

// A level that stays, on or off, is silence, exactly.
static void test_still(void) {
	start();
	run(200 * MS, 5 * MS);
	CHECK_EQ(biggest(0, heard_n), 0);
	speaker_level(&sp, machine_ns, SPEAKER_ONE);
	run(1000 * MS, 5 * MS);
	CHECK(biggest(0, heard_n) > SPEAKER_ONE * 9 / 10); // one click
	CHECK_EQ(biggest(heard_n - RATE / 2, heard_n), 0);
	speaker_level(&sp, machine_ns, 0);
	run(1000 * MS, 5 * MS);
	CHECK_EQ(biggest(heard_n - RATE / 2, heard_n), 0);
	CHECK_EQ(sp.dry, 0);
}

// The machine stands still with its speaker on: no step bigger than the
// tone's own, silence, and the tone again after it.
static void test_dry(void) {
	start();
	tone(MS, MS / 2);
	run(500 * MS, 10 * MS);
	int32_t step = steepest(0, heard_n);
	for (unsigned i = 0; i < 4; ++i) { // at other points of the wave
		unsigned from = heard_n;
		wait(300 * MS + i * 131000);
		CHECK_EQ(sp.dry, i + 1);
		CHECK_EQ(biggest(heard_n - RATE / 10, heard_n), 0);
		run(300 * MS + i * MS / 4, MS / 4);
		CHECK(rises(heard_n - RATE / 10, heard_n) >= 99);
		CHECK(steepest(from, heard_n) <= step + 1);
	}
	// A pause it can catch up with is not heard, once the distance is right
	// for these slices.
	run(8000 * MS, 5 * MS);
	uint32_t dry = sp.dry;
	for (unsigned i = 0; i < 50; ++i) {
		run(30 * MS, 5 * MS);
		wait(15 * MS);
		machine(15 * MS);
	}
	CHECK_EQ(sp.dry, dry);
	CHECK_EQ(sp.dropped, 0);
}

// Nobody reads: the writer goes on, and what was there first is heard.
static void test_full(void) {
	start();
	tone(MS, MS / 2);
	for (unsigned i = 0; i < 500; ++i) {
		machine(10 * MS);
	}
	CHECK_EQ(sp.head - sp.tail, SPEAKER_RING);
	CHECK_EQ(sp.dropped, 5 * RATE - SPEAKER_RING);
	tone(0, 0);
	run(500 * MS, 10 * MS); // a reader again
	CHECK(rises(0, SPEAKER_RING) >= 30);
	CHECK_EQ(biggest(heard_n - RATE / 10, heard_n), 0);
}

// Minutes with the DAC's clock off: never dry, never full, the distance
// kept, at the frankless's 11 ppm and at 200 either way.
static void test_drift(void) {
	static const int ppm[] = {11, 200, -200};
	for (unsigned i = 0; i < sizeof ppm / sizeof ppm[0]; ++i) {
		start();
		block_ns = (uint64_t)((int64_t)BLOCK_NS - (int64_t)BLOCK_NS * ppm[i] / 1000000);
		tone(MS, MS / 2);
		uint32_t least = SPEAKER_RING, most = 0;
		for (unsigned s = 0; s < 600; ++s) {
			run(1000 * MS, 5 * MS);
			uint32_t there = sp.head - sp.tail;
			least = there < least ? there : least;
			most = there > most ? there : most;
		}
		CHECK_EQ(sp.dry, 0);
		CHECK_EQ(sp.dropped, 0);
		// At the least what was there before a read less what it took.
		CHECK(least >= SPEAKER_KEEP - 2 * SPEAKER_SLACK - BLOCK);
		CHECK(most < SPEAKER_RING);
		if (most >= SPEAKER_RING || least < SPEAKER_KEEP - 2 * SPEAKER_SLACK - BLOCK) {
			fprintf(stderr, "  %d ppm: %u to %u samples\n", ppm[i], least, most);
		}
	}
}

// The machine's clock from 0 again (a program's start), a time a little
// back, and a jump ahead.
static void test_clock(void) {
	start();
	tone(MS, MS / 2);
	run(1000 * MS, 5 * MS);
	machine_ns = 0;
	tone(MS, MS / 2);
	run(1000 * MS, 5 * MS);
	CHECK(rises(heard_n - RATE / 2, heard_n) >= 499);
	CHECK_EQ(sp.dry, 0);

	start();
	speaker_level(&sp, 10 * MS, 100);
	uint32_t head = sp.head;
	speaker_level(&sp, 10 * MS - 5000, 200); // counts as 10 ms
	CHECK_EQ(sp.head, head);
	CHECK(sp.at == 10 * MS);
	speaker_advance(&sp, 10 * MS + SPEAKER_SAMPLE_NS);
	CHECK_EQ(sp.ring[head], 200);
	speaker_advance(&sp, 3600000 * MS); // no hour of samples
	CHECK_EQ(sp.head, head + 1 + SPEAKER_JUMP_NS / SPEAKER_SAMPLE_NS);
	CHECK_EQ(sp.dropped, 0);
}

// In the mix: on both sides, by its gain, under the bell, clipped.
static void test_mixer(void) {
	static mixer_t mix;
	static uint32_t words[BLOCK];
	start();
	mixer_init(&mix);
	mix.speaker = &sp;
	mix.speaker_gain = 16384; // a half
	for (unsigned i = 0; i < 4; ++i) {
		machine(5 * MS);
	}
	speaker_level(&sp, machine_ns, 8000);
	machine(5 * MS);
	mixer_fill(&mix, words, BLOCK);
	mixer_fill(&mix, words, BLOCK);
	CHECK_EQ(words[0], 0);
	mixer_fill(&mix, words, BLOCK); // frame 640 of 512 on
	CHECK_EQ(words[127], 0);
	CHECK_EQ(words[128], 4000u << 16 | 4000u);
	mix.speaker_gain = 32767;
	mix.bell_amp = 0x2000;
	mixer_ring(&mix);
	speaker_level(&sp, machine_ns, 32767);
	machine(20 * MS);
	mixer_fill(&mix, words, BLOCK);
	bool clipped = false;
	for (unsigned f = 0; f < BLOCK; ++f) {
		clipped |= words[f] == (32767u << 16 | 32767u);
		CHECK_EQ(words[f] >> 16, words[f] & 0xffff);
	}
	CHECK(clipped);
	mix.speaker = NULL;
	mix.bell_left = 0;
	mixer_fill(&mix, words, BLOCK);
	CHECK_EQ(words[BLOCK - 1], 0);
}

int main(void) {
	RUN(test_square);
	RUN(test_average);
	RUN(test_pulse_width);
	RUN(test_still);
	RUN(test_dry);
	RUN(test_full);
	RUN(test_drift);
	RUN(test_clock);
	RUN(test_mixer);
	return tests_done();
}
