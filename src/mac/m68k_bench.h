#ifndef M68K_BENCH_H
#define M68K_BENCH_H

// The speed trial's 68k programs (bench_gen.py, bd isx.1) on Musashi, a 68000
// or a 68020: the host test checks what they compute, apps/mactrial times
// them on a board. The machine is bare: RAM at 0 and the LC's video memory
// at F40000h.

#include <stdbool.h>
#include <stdint.h>

#define M68K_BENCH_RAM_SIZE 0x400000u
#define M68K_BENCH_VRAM_SIZE 0x80000u

typedef enum {
	M68K_BENCH_COPY,
	M68K_BENCH_SIEVE,
	M68K_BENCH_CALLS,
	M68K_BENCH_MATH,
	M68K_BENCH_WALK,
	M68K_BENCH_FILL,
	M68K_BENCHES
} m68k_bench_t;

const char *m68k_bench_name(m68k_bench_t b);

// The memory (the sizes above; any contents) and the CPU's tables.
void m68k_bench_init(uint8_t *ram, uint8_t *vram);

// Program b from its start, on a 68020 or a 68000.
void m68k_bench_start(m68k_bench_t b, bool cpu020);

// About that many of the CPU's own cycles of it.
void m68k_bench_run(int cycles);

// Instructions run since m68k_bench_init, wrapping.
uint32_t m68k_bench_instructions(void);

// Times the program has got to its end since its start, and whether it is
// well: no exception, no access outside the memory, and the right result.
uint32_t m68k_bench_rounds(void);
bool m68k_bench_ok(void);

#endif
