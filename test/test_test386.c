// test386.asm (lib/test386, Marco Bortolin and Jeff Parsons, GPL-3.0) on
// Tiny386's core, as the only thing in a bare machine: a ROM that checks the
// 386's protected mode, paging, faults, V86 mode and task switches. It says
// where it is on port 80h (its README lists the codes), stops where a check
// fails, and at EE prints the results of arithmetic, compared here with a
// real 386's.
#include "test.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "i386.h"

#define MEM_SIZE (4u << 20)
#define ROM_SIZE 0x20000u
#define ROM_AT 0xe0000u
#define POST_PORT 0x80
#define OUT_PORT 0x7a // test386/configuration.asm

// Without a POST code or a character for this many instructions, it is stuck.
#define QUIET_MAX 2000000L
#define SLICE 10000

static uint8_t *mem;
static CPUI386 *cpu;
static FILE *reference;
static int post, quiet;
static bool down;
static long line, column, wrong;

static void result(int c) {
	int want;
	do {
		want = fgetc(reference);
	} while (want == '\r');
	if (c != want && !wrong++) {
		fprintf(stderr, "test386: results differ at line %ld, column %ld\n", line + 1, column + 1);
	}
	column++;
	if (c == '\n') {
		line++;
		column = 0;
	}
}

static u8 io_read8(void *o, int a) {
	(void)o;
	(void)a;
	return 0xff;
}

static u16 io_read16(void *o, int a) {
	(void)o;
	(void)a;
	return 0xffff;
}

static u32 io_read32(void *o, int a) {
	(void)o;
	(void)a;
	return 0xffffffffu;
}

static void io_write8(void *o, int a, u8 v) {
	(void)o;
	if (a == POST_PORT) {
		post = v;
		quiet = 0;
	} else if (a == OUT_PORT && v != '\r') {
		result(v);
		quiet = 0;
	}
}

static void io_write16(void *o, int a, u16 v) {
	(void)o;
	(void)a;
	(void)v;
}

static void io_write32(void *o, int a, u32 v) {
	(void)o;
	(void)a;
	(void)v;
}

static int pic_read_irq(void *o) {
	(void)o;
	return -1;
}

// Above the RAM there is only the ROM's copy below 4 GB, where the CPU starts.
static u8 mem_read8(void *o, uword a) {
	(void)o;
	return a >= 0u - ROM_SIZE ? mem[a & 0xfffff] : 0xff;
}

static u16 mem_read16(void *o, uword a) {
	return (u16)(mem_read8(o, a) | mem_read8(o, a + 1) << 8);
}

static u32 mem_read32(void *o, uword a) {
	return mem_read16(o, a) | (u32)mem_read16(o, a + 2) << 16;
}

static void mem_write8(void *o, uword a, u8 v) {
	(void)o;
	(void)a;
	(void)v;
}

static void mem_write16(void *o, uword a, u16 v) {
	(void)o;
	(void)a;
	(void)v;
}

static void mem_write32(void *o, uword a, u32 v) {
	(void)o;
	(void)a;
	(void)v;
}

// What the machine supplies in the firmware (src/pc/pc.c).
uint64_t cpui386_nticks(void) {
	return 0;
}

void cpui386_shutdown(CPUI386 *c, int code) {
	(void)c;
	fprintf(stderr, "test386: the CPU shut down (%d)\n", code);
	down = true;
}

static void test_test386(void) {
	mem = calloc(1, MEM_SIZE);
	FILE *rom = fopen(TEST386_ROM, "rb");
	reference = fopen(TEST386_REFERENCE, "rb");
	CHECK(mem && rom && reference);
	if (!mem || !rom || !reference) {
		return;
	}
	CHECK_EQ(fread(mem + ROM_AT, 1, ROM_SIZE, rom), ROM_SIZE);
	fclose(rom);

	CPU_CB *cb;
	cpu = cpui386_new(3, (char *)mem, MEM_SIZE, &cb);
	cb->io_read8 = io_read8;
	cb->io_read16 = io_read16;
	cb->io_read32 = io_read32;
	cb->io_write8 = io_write8;
	cb->io_write16 = io_write16;
	cb->io_write32 = io_write32;
	cb->pic_read_irq = pic_read_irq;
	cb->iomem_read8 = mem_read8;
	cb->iomem_read16 = mem_read16;
	cb->iomem_read32 = mem_read32;
	cb->iomem_write8 = mem_write8;
	cb->iomem_write16 = mem_write16;
	cb->iomem_write32 = mem_write32;
	cpui386_reset(cpu);
	while (!down && post != 0xff && quiet < QUIET_MAX / SLICE && !cpui386_waiting(cpu)) {
		cpui386_step(cpu, SLICE);
		quiet++;
	}
	if (post != 0xff) {
		CPUI386_State s;
		cpui386_get_state(cpu, &s);
		fprintf(stderr, "test386: stopped in POST %02X, last at %x:%x, CR2 %x\n", (unsigned)post,
			(unsigned)s.seg[1], (unsigned)s.ip, (unsigned)s.cr2);
	}
	CHECK_EQ(post, 0xff);
	CHECK_EQ(wrong, 0);
	int rest;
	do {
		rest = fgetc(reference);
	} while (rest == '\r' || rest == '\n');
	CHECK_EQ(rest, EOF);
	fclose(reference);
}

int main(void) {
	RUN(test_test386);
	return tests_done();
}
