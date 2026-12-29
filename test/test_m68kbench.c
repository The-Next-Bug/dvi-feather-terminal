// The 68k speed trial's programs (src/mac/m68k_bench.c, bd isx.1) compute
// what they should, on both CPUs, so that apps/mactrial's figures are of a
// CPU that works.
#include "test.h"

#include "m68k_bench.h"

static uint8_t ram[M68K_BENCH_RAM_SIZE], vram[M68K_BENCH_VRAM_SIZE];

static uint32_t long_at(unsigned at) {
	return (uint32_t)vram[at] << 24 | (uint32_t)vram[at + 1] << 16 | (uint32_t)vram[at + 2] << 8 | vram[at + 3];
}

static void run(bool cpu020) {
	m68k_bench_init(ram, vram);
	for (unsigned b = 0; b < M68K_BENCHES; ++b) {
		m68k_bench_start(b, cpu020);
		CHECK_EQ(m68k_bench_rounds(), 0);
		const uint32_t before = m68k_bench_instructions();
		for (unsigned i = 0; i < 400 && m68k_bench_rounds() < 2; ++i) {
			m68k_bench_run(100000);
		}
		if (m68k_bench_rounds() < 2 || !m68k_bench_ok()) {
			fprintf(stderr, "%s, 680%s0: wrong\n", m68k_bench_name(b), cpu020 ? "2" : "0");
		}
		CHECK(m68k_bench_rounds() >= 2);
		CHECK(m68k_bench_ok());
		CHECK(m68k_bench_instructions() - before > 10000);
	}
	CHECK_EQ(ram[0x110000 + 65535], ram[0x100000 + 65535]);
	// The fill's lines are 01010101h apart, in the 68k's byte order.
	CHECK_EQ(long_at(479u * 640 + 636) - long_at(478u * 640), 0x01010101);
}

static void test_68000(void) {
	run(false);
}

static void test_68020(void) {
	run(true);
}

static void test_names(void) {
	CHECK(!strcmp(m68k_bench_name(M68K_BENCH_MATH), "math"));
	CHECK(!strcmp(m68k_bench_name(M68K_BENCH_WALK), "walk"));
	CHECK(!strcmp(m68k_bench_name(M68K_BENCH_FILL), "fill"));
}

int main(void) {
	RUN(test_68000);
	RUN(test_68020);
	RUN(test_names);
	return tests_done();
}
