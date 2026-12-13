// The TRS-80 (src/trs80, bd k3o.3): small programs of ours in place of its
// ROM.

#include <string.h>

#include "test.h"
#include "trs80.h"

static uint8_t rom[TRS80_ROM_SIZE], ram[128 * 1024];
static uint64_t now_us;

static uint64_t clock_us(void) {
	return now_us;
}

// The machine switched on with that program at 0000.
static void boot_kb(unsigned ram_kb, const uint8_t *code, size_t size) {
	memset(rom, 0xff, sizeof rom);
	memcpy(rom, code, size);
	memset(ram, 0xee, sizeof ram);
	trs80_start(&(trs80_config_t){.clock_us = clock_us, .rom = rom, .ram = ram, .ram_kb = ram_kb});
}

#define BOOT(...) do { \
	static const uint8_t code_[] = {__VA_ARGS__}; \
	boot_kb(128, code_, sizeof code_); \
} while (0)

// The main loop's passes for ms, at 1000 a second.
static void run_ms(unsigned ms) {
	for (unsigned i = 0; i < ms; ++i) {
		now_us += 1000;
		trs80_run(1000);
	}
}

static void test_cpu_runs(void) {
	BOOT(
		0x31, 0x00, 0x80,       // LD SP,8000
		0x21, 0x00, 0x00,       // LD HL,0000
		0x11, 0x00, 0xc0,       // LD DE,C000
		0x01, 0x00, 0x10,       // LD BC,1000
		0xed, 0xb0,             // LDIR
		0x3e, 0x5a,             // LD A,5A
		0x32, 0xff, 0xff,       // LD (FFFF),A
		0x32, 0x00, 0x00,       // LD (0000),A: lost
		0x3a, 0x00, 0x00,       // LD A,(0000)
		0x32, 0xfe, 0xff,       // LD (FFFE),A
		0xcd, 0x20, 0x00,       // CALL 0020
		0x76,                   // HALT
		0x3e, 0xa5,             // 0020: LD A,A5
		0x32, 0xfd, 0xff,       // LD (FFFD),A
		0xc9);                  // RET
	CHECK_EQ(ram[0x8000], 0); // a cold boot clears it
	CHECK_EQ(ram[0x1ffff], 0);
	run_ms(100);
	CHECK(memcmp(ram + 0xc000, rom, 0x1000) == 0);
	CHECK_EQ(rom[0], 0x31);
	CHECK_EQ(ram[0xffff], 0x5a);
	CHECK_EQ(ram[0xfffe], 0x31);
	CHECK_EQ(ram[0xfffd], 0xa5);
	CHECK_EQ(ram[0x7ffe], 0x1f); // the call's return address
}

// An opcode a Z80 has nothing for is passed over, and takes time.
static void test_unknown_opcodes(void) {
	BOOT(
		0xed, 0x00,             // nothing
		0x3e, 0x01,             // LD A,1
		0x32, 0x00, 0x80,       // LD (8000),A
		0xed, 0x77,             // nothing
		0x3c,                   // INC A
		0x32, 0x01, 0x80,       // LD (8001),A
		0x18, 0xfe);            // JR $
	run_ms(2);
	CHECK_EQ(ram[0x8000], 1);
	CHECK_EQ(ram[0x8001], 2);
	memset(rom, 0xed, sizeof rom); // and nothing but those: the run ends
	trs80_reset();
	run_ms(5);
}

int main(void) {
	RUN(test_cpu_runs);
	RUN(test_unknown_opcodes);
	return tests_done();
}
