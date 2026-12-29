// The speed trial's 68k programs (m68k_bench.h).

#include "m68k_bench.h"

#include <stddef.h>

#include "bench_code.h"
#include "m68k.h"

static uint32_t expected;
static uint32_t stray; // accesses where there is no memory

const char *m68k_bench_name(m68k_bench_t b) {
	return bench_programs[b < M68K_BENCH_WALK ? b : b + 1].name;
}

// ---- what is no page: accesses over a page's end, and no memory

unsigned int m68k_slow_read_8(unsigned int a) {
	(void)a;
	++stray;
	return 0xff;
}

unsigned int m68k_slow_read_16(unsigned int a) {
	return m68k_fast_read_8(a) << 8 | m68k_fast_read_8(a + 1);
}

unsigned int m68k_slow_read_32(unsigned int a) {
	return m68k_fast_read_16(a) << 16 | m68k_fast_read_16(a + 2);
}

void m68k_slow_write_8(unsigned int a, unsigned int v) {
	(void)a;
	(void)v;
	++stray;
}

void m68k_slow_write_16(unsigned int a, unsigned int v) {
	m68k_fast_write_8(a, v >> 8);
	m68k_fast_write_8(a + 1, v);
}

void m68k_slow_write_32(unsigned int a, unsigned int v) {
	m68k_fast_write_16(a, v >> 16);
	m68k_fast_write_16(a + 2, v);
}

// ----

static void map(uint32_t at, uint8_t *memory, uint32_t size) {
	for (uint32_t i = 0; i < size; i += M68K_PAGE_SIZE) {
		m68k_read_page[M68K_PAGE_OF(at + i)] = m68k_write_page[M68K_PAGE_OF(at + i)] = memory + i;
	}
}

void m68k_bench_init(uint8_t *ram, uint8_t *vram) {
	for (unsigned i = 0; i < M68K_PAGES; ++i) {
		m68k_read_page[i] = m68k_write_page[i] = NULL;
	}
	map(0, ram, M68K_BENCH_RAM_SIZE);
	map(BENCH_VRAM, vram, M68K_BENCH_VRAM_SIZE);
	for (unsigned i = 0; i < sizeof bench_code / sizeof bench_code[0]; ++i) {
		m68k_fast_write_16(BENCH_CODE + i * 2, bench_code[i]);
	}
	m68k_fast_write_32(BENCH_PHASE, 0x00010203);
	m68k_init();
}

void m68k_bench_start(m68k_bench_t b, bool cpu020) {
	// The 68020 has its own way to multiply, listed after the 68000's.
	const unsigned n = b < M68K_BENCH_MATH || (b == M68K_BENCH_MATH && !cpu020) ? b : b + 1u;
	for (unsigned v = 2; v < 256; ++v) {
		m68k_fast_write_32(v * 4, BENCH_FAULT);
	}
	m68k_fast_write_32(0, BENCH_COUNT);
	m68k_fast_write_32(4, bench_programs[n].entry);
	m68k_fast_write_32(BENCH_COUNT, 0);
	m68k_fast_write_32(BENCH_FAULTS, 0);
	m68k_fast_write_32(BENCH_RESULT, 0);
	expected = bench_programs[n].result;
	stray = 0;
	m68k_set_cpu_type(cpu020 ? M68K_CPU_TYPE_68020 : M68K_CPU_TYPE_68000);
	m68k_pulse_reset();
}

void m68k_bench_run(int cycles) {
	m68k_execute(cycles);
}

uint32_t m68k_bench_instructions(void) {
	return m68ki_instructions;
}

uint32_t m68k_bench_rounds(void) {
	return m68k_fast_read_32(BENCH_COUNT);
}

bool m68k_bench_ok(void) {
	return !stray && !m68k_fast_read_32(BENCH_FAULTS) &&
		(!m68k_bench_rounds() || m68k_fast_read_32(BENCH_RESULT) == expected);
}
