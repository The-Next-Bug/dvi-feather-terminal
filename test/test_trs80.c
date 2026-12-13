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

// A program for the maps: it runs at 9000 (RAM in all of them, and kept out
// of the bank at 8000 by not using that one), copied there by the ROM.
static uint8_t moved[256];
static size_t moved_size;

static void op1(uint8_t a) {
	moved[moved_size++] = a;
}

static void op3(uint8_t a, unsigned word) {
	op1(a);
	op1((uint8_t)word);
	op1((uint8_t)(word >> 8));
}

static void out84(uint8_t value) {
	op1(0x3e); // LD A,value
	op1(value);
	op1(0xd3); // OUT (84),A
	op1(0x84);
}

static void store(unsigned addr, uint8_t value) {
	op1(0x3e);
	op1(value);
	op3(0x32, addr);
}

// The byte at addr to ram[to].
static void fetch(unsigned addr, unsigned to) {
	op3(0x3a, addr);
	op3(0x32, to);
}

// The program so far, from its start, on a machine of ram_kb.
static void run_moved(unsigned ram_kb) {
	op1(0x18); // JR $
	op1(0xfe);
	static uint8_t code[0x40 + sizeof moved] = {
		0x31, 0x00, 0x98,       // LD SP,9800
		0x21, 0x40, 0x00,       // LD HL,0040
		0x11, 0x00, 0x90,       // LD DE,9000
		0x01, 0x00, 0x01,       // LD BC,0100
		0xed, 0xb0,             // LDIR
		0xc3, 0x00, 0x90,       // JP 9000
	};
	memcpy(code + 0x40, moved, sizeof moved);
	boot_kb(ram_kb, code, sizeof code);
	run_ms(20);
	moved_size = 0;
}

static void test_map_iii(void) {
	trs80_key_row(0, 0x01);
	trs80_key_row(3, 0x80);
	store(0x0123, 0x11); // the ROM: lost
	store(0x3801, 0x22); // the keyboard: lost
	store(0x3c05, 0x33); // the video
	store(0x4000, 0x44);
	store(0xffff, 0x55);
	fetch(0x3bff, 0xa000); // every row
	fetch(0x3801, 0xa001);
	fetch(0x3808, 0xa002);
	fetch(0x3802, 0xa003);
	fetch(0x37e8, 0xa004);
	fetch(0x37e9, 0xa005);
	fetch(0x37ea, 0xa006);
	fetch(0x3c05, 0xa007);
	run_moved(128);
	CHECK_EQ(rom[0x0123], moved[0x0123 - 0x40]);
	CHECK_EQ(ram[0x0123], 0);
	CHECK_EQ(ram[0x3801], 0);
	CHECK_EQ(ram[0x3c05], 0);
	CHECK_EQ(trs80_video().mem[5], 0x33);
	CHECK(!trs80_video().cols80 && !trs80_video().inverse);
	CHECK_EQ(ram[0x4000], 0x44);
	CHECK_EQ(ram[0xffff], 0x55);
	static const uint8_t want[] = {0x81, 0x01, 0x80, 0x00, 0x30, 0x30, 0xff, 0x33};
	CHECK(memcmp(ram + 0xa000, want, sizeof want) == 0);
	trs80_key_row(0, 0);
	trs80_key_row(3, 0);
}

// Map 1: RAM in the ROM's place, the keyboard and video where they were.
static void test_map_iii_ram(void) {
	trs80_key_row(0, 0x04);
	out84(0x01);
	store(0x0000, 0x11);
	store(0x37e8, 0x22);
	store(0x3c00, 0x33);
	fetch(0x0000, 0xa000);
	fetch(0x37e8, 0xa001);
	fetch(0x3801, 0xa002);
	fetch(0x3c00, 0xa003);
	out84(0x00);
	fetch(0x0000, 0xa004);
	run_moved(128);
	CHECK_EQ(ram[0x0000], 0x11);
	CHECK_EQ(ram[0x37e8], 0x22);
	CHECK_EQ(ram[0x3c00], 0);
	static const uint8_t want[] = {0x11, 0x22, 0x04, 0x33, 0x31};
	CHECK(memcmp(ram + 0xa000, want, sizeof want) == 0);
	trs80_key_row(0, 0);
}

// Maps 2 and 3, straight from one to the other and by way of 0.
static void test_map_4(void) {
	trs80_key_row(1, 0x02);
	out84(0x86); // 80x24, the pages in order
	store(0xf800, 0x11);
	store(0xffff, 0x22);
	store(0x0000, 0x33);
	store(0x3800, 0x44);
	store(0xf402, 0x55); // lost
	fetch(0xf402, 0xa000);
	out84(0x87);
	fetch(0xf800, 0xa001); // RAM, still 0
	store(0xf402, 0x66);
	store(0xf800, 0x77);
	store(0xffff, 0x88);
	out84(0x86);
	fetch(0xf800, 0xa002);
	fetch(0xf402, 0xa003);
	out84(0x00);
	fetch(0xf402, 0xa004);
	fetch(0xf800, 0xa005);
	out84(0x8e);
	fetch(0xffff, 0xa006);
	run_moved(128);
	static const uint8_t want[] = {0x02, 0x00, 0x11, 0x02, 0x66, 0x77, 0x22};
	CHECK(memcmp(ram + 0xa000, want, sizeof want) == 0);
	CHECK_EQ(trs80_video().mem[0], 0x11);
	CHECK_EQ(trs80_video().mem[0x7ff], 0x22);
	CHECK_EQ(ram[0x0000], 0x33);
	CHECK_EQ(ram[0x3800], 0x44);
	CHECK_EQ(ram[0xffff], 0x88);
	CHECK(trs80_video().cols80 && trs80_video().inverse);
	trs80_key_row(1, 0);
}

// Bit 7: which page is at 3C00, and the two in the other order in map 2.
static void test_video_page(void) {
	store(0x3c00, 0x11);
	out84(0x80);
	store(0x3c00, 0x22);
	out84(0x81);
	fetch(0x3c00, 0xa000);
	out84(0x02);
	fetch(0xf800, 0xa001);
	fetch(0xfc00, 0xa002);
	out84(0x82);
	fetch(0xf800, 0xa003);
	fetch(0xfc00, 0xa004);
	out84(0x00);
	fetch(0x3c00, 0xa005);
	run_moved(128);
	CHECK_EQ(trs80_video().mem[0], 0x11);
	CHECK_EQ(trs80_video().mem[0x400], 0x22);
	static const uint8_t want[] = {0x22, 0x22, 0x11, 0x11, 0x22, 0x11};
	CHECK(memcmp(ram + 0xa000, want, sizeof want) == 0);
}

// The banks of the second 64 KB at 0000-7FFF, under what the map has there.
// (At 8000 the program itself is.)
static void banks_low(void) {
	out84(0x03);
	store(0x1000, 0x11);
	out84(0x63); // the lower bank
	store(0x1000, 0x22);
	out84(0x73); // the upper
	store(0x1000, 0x33);
	store(0x7fff, 0x44);
	store(0xc000, 0x55); // not banked
	out84(0x53); // bit 5 off: none
	fetch(0x1000, 0xa000);
	out84(0x70); // the ROM, keyboard and video on top
	fetch(0x1000, 0xa001);
	fetch(0x3801, 0xa002);
	store(0x3c00, 0x66);
	store(0x5000, 0x77);
}

static void test_banks_low(void) {
	trs80_key_row(0, 0x10);
	banks_low();
	run_moved(128);
	CHECK_EQ(ram[0x1000], 0x11);
	CHECK_EQ(ram[0x11000], 0x22);
	CHECK_EQ(ram[0x19000], 0x33);
	CHECK_EQ(ram[0x1ffff], 0x44);
	CHECK_EQ(ram[0xc000], 0x55);
	CHECK_EQ(ram[0x1d000], 0x77);
	CHECK_EQ(ram[0x1bc00], 0);
	CHECK_EQ(trs80_video().mem[0], 0x66);
	CHECK_EQ(ram[0xa000], 0x11);
	CHECK_EQ(ram[0xa001], 0xff);
	CHECK_EQ(ram[0xa002], 0x10);

	banks_low(); // and without them
	run_moved(64);
	CHECK_EQ(ram[0x1000], 0x33);
	CHECK_EQ(ram[0x7fff], 0x44);
	CHECK_EQ(ram[0x5000], 0x77);
	CHECK_EQ(ram[0x11000], 0xee); // not its memory
	trs80_key_row(0, 0);
}

// At 8000-FFFF, from a program in the RAM below.
static void test_banks_high(void) {
	BOOT(
		0x21, 0x10, 0x00,       // LD HL,0010
		0x11, 0x00, 0x50,       // LD DE,5000
		0x01, 0x80, 0x00,       // LD BC,0080
		0xed, 0xb0,             // LDIR
		0xc3, 0x00, 0x50,       // JP 5000
		0x00, 0x00,
		0x3e, 0x23, 0xd3, 0x84, // 0010: the lower bank, map 3
		0x32, 0x00, 0x80,       // LD (8000),A
		0x32, 0x00, 0xf8,       // LD (F800),A
		0x3e, 0x33, 0xd3, 0x84, // the upper
		0x32, 0x00, 0x80,
		0x32, 0x00, 0xf8,
		0x3e, 0x32, 0xd3, 0x84, // map 2: the video over it
		0x32, 0xff, 0xff,
		0x3e, 0x33, 0xd3, 0x84, // and the bank there again
		0x3a, 0x00, 0xf8,       // LD A,(F800)
		0x32, 0x00, 0x60,       // LD (6000),A
		0x3e, 0x03, 0xd3, 0x84, // none
		0x32, 0x00, 0x80,
		0x18, 0xfe);            // JR $
	run_ms(20);
	CHECK_EQ(ram[0x10000], 0x23);
	CHECK_EQ(ram[0x17800], 0x23);
	CHECK_EQ(ram[0x18000], 0x33);
	CHECK_EQ(ram[0x1f800], 0x33);
	CHECK_EQ(ram[0x1ffff], 0);
	CHECK_EQ(trs80_video().mem[0x3ff], 0x32);
	CHECK_EQ(ram[0x6000], 0x33);
	CHECK_EQ(ram[0x8000], 0x03);
}

static void test_reset(void) {
	out84(0x8f);
	store(0x405b, 0x11);
	store(0x4000, 0x22);
	run_moved(128);
	CHECK_EQ(ram[0x405b], 0x11);
	CHECK(trs80_video().cols80);
	static const uint8_t again[] = {
		0x3e, 0x77,             // LD A,77
		0x32, 0x01, 0x40,       // LD (4001),A
		0x18, 0xfe,             // JR $
	};
	memcpy(rom, again, sizeof again);
	trs80_reset();
	CHECK_EQ(ram[0x405b], 0);
	CHECK_EQ(ram[0x4000], 0x22); // the rest stays
	CHECK(!trs80_video().cols80 && !trs80_video().inverse);
	run_ms(5);
	CHECK_EQ(ram[0x4001], 0x77); // from 0000, and that is the ROM
	trs80_cold_boot();
	CHECK_EQ(ram[0x4000], 0);
}

int main(void) {
	RUN(test_cpu_runs);
	RUN(test_unknown_opcodes);
	RUN(test_map_iii);
	RUN(test_map_iii_ram);
	RUN(test_map_4);
	RUN(test_video_page);
	RUN(test_banks_low);
	RUN(test_banks_high);
	RUN(test_reset);
	return tests_done();
}
