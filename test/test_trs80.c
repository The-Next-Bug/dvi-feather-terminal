// The TRS-80 (src/trs80, bd k3o.3): small programs of ours in place of its
// ROM; and the real ROM (lib/trs80-roms/model4.rom) to BASIC's READY.

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "speaker.h"
#include "test.h"
#include "trs80_internal.h"
#include "trs80_typing.h"

static uint8_t rom[TRS80_ROM_SIZE], ram[128 * 1024];
static uint64_t now_us;

static uint64_t clock_us(void) {
	return now_us;
}

static uint8_t keys_down[8]; // the matrix, from the start on

// The machine switched on with that program at 0000.
static void boot_kb(unsigned ram_kb, const uint8_t *code, size_t size) {
	memset(rom, 0xff, sizeof rom);
	memcpy(rom, code, size);
	memset(ram, 0xee, sizeof ram);
	trs80_start(&(trs80_config_t){.clock_us = clock_us, .rom = rom, .ram = ram, .ram_kb = ram_kb});
	for (unsigned row = 0; row < 8; ++row) {
		trs80_key_row(row, keys_down[row]);
	}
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
	keys_down[0] = 0x01;
	keys_down[3] = 0x80;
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
	keys_down[0] = 0;
	keys_down[3] = 0;
}

// Map 1: RAM in the ROM's place, the keyboard and video where they were.
static void test_map_iii_ram(void) {
	keys_down[0] = 0x04;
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
	keys_down[0] = 0;
}

// Maps 2 and 3, straight from one to the other and by way of 0.
static void test_map_4(void) {
	keys_down[1] = 0x02;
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
	keys_down[1] = 0;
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
	keys_down[0] = 0x10;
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
	keys_down[0] = 0;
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

// ---- interrupts. A program with its handlers where they are: the main
// part at 0000 (to 0037), the interrupt's at 0038, the NMI's at 0066.

#define INC_AT(addr) 0x21, (addr) & 0xff, (addr) >> 8, 0x34 // LD HL,addr; INC (HL)

static void boot_handlers(const uint8_t *start, size_t start_size, const uint8_t *irq, size_t irq_size,
		const uint8_t *nmi, size_t nmi_size) {
	static uint8_t code[0x80];
	memset(code, 0, sizeof code);
	memcpy(code, start, start_size);
	memcpy(code + 0x38, irq, irq_size);
	memcpy(code + 0x66, nmi, nmi_size);
	boot_kb(128, code, sizeof code);
}

#define BYTES(...) (const uint8_t[]){__VA_ARGS__}, sizeof((const uint8_t[]){__VA_ARGS__})

#define START 0x31, 0x00, 0x80, 0xed, 0x56 // LD SP,8000; IM 1
#define COUNT16 /* at 9000, the registers kept */ \
	0xe5, 0x2a, 0x00, 0x90, 0x23, 0x22, 0x00, 0x90, 0xe1
#define NMI_COUNTS 0xe5, INC_AT(0x9002), 0xe1, 0xed, 0x45 // RETN

static unsigned counted(void) {
	return ram[0x9000] | (unsigned)ram[0x9001] << 8;
}

// The timer: 30 a second at 2 MHz, 60 at 4, each taken once.
static void test_timer(void) {
	for (unsigned fast = 0; fast < 2; ++fast) {
		const uint8_t mode = fast ? 0x40 : 0x00;
		boot_handlers(
			BYTES(START, 0x3e, mode, 0xd3, 0xec, // LD A,mode; OUT (EC),A
				0x3e, 0x04, 0xd3, 0xe0, 0xfb,    // LD A,4; OUT (E0),A; EI
				0x76, 0x18, 0xfd),               // HALT; JR to it
			BYTES(0xf5, 0xdb, 0xe0, 0x32, 0x04, 0x90, // PUSH AF; IN A,(E0); LD (9004),A
				0xdb, 0xec,                           // IN A,(EC)
				0xdb, 0xe0, 0x32, 0x05, 0x90,         // IN A,(E0); LD (9005),A
				COUNT16, 0xf1, 0xfb, 0xc9),           // POP AF; EI; RET
			BYTES(NMI_COUNTS));
		run_ms(1000);
		CHECK_EQ(trs80_khz(), fast ? 4055 : 2028);
		CHECK(counted() >= (fast ? 59 : 29) && counted() <= (fast ? 60 : 30));
		CHECK_EQ(ram[0x9004], 0xfb); // pending
		CHECK_EQ(ram[0x9005], 0xff);
		CHECK_EQ(ram[0x9002], 0);
	}
}

// Not taken back (no read of EC) it is there again after each EI, the very
// next instruction.
static void test_interrupt_level(void) {
	boot_handlers(
		BYTES(START, 0x3e, 0x04, 0xd3, 0xe0, 0xfb, // timer on, EI
			0x2a, 0x06, 0x90, 0x23,                // 000A: LD HL,(9006); INC HL
			0x22, 0x06, 0x90, 0x18, 0xf7),         // LD (9006),HL; JR 000A
		BYTES(0xf5, COUNT16, 0x2a, 0x06, 0x90,     // the loop's count to 9008
			0x22, 0x08, 0x90, 0xf1, 0xfb, 0xc9),
		BYTES(NMI_COUNTS));
	run_ms(100);
	// One of the loop's instructions between two interrupts, of some 150
	// T-states together: none was left out.
	CHECK(counted() > 900);
}

// Masked, it only shows in E0; let through later, it is taken then.
static void test_interrupt_mask(void) {
	boot_handlers(
		BYTES(START, 0xfb,                  // EI, E0 0 from the reset
			0xdb, 0xe0, 0x32, 0x04, 0x90,   // 0006: IN A,(E0); LD (9004),A
			0x3a, 0x00, 0xa0, 0xd3, 0xe0,   // LD A,(A000); OUT (E0),A
			0x18, 0xf4),                    // JR 0006
		BYTES(0xf5, COUNT16, 0xdb, 0xec, 0xf1, 0xfb, 0xc9),
		BYTES(NMI_COUNTS));
	run_ms(100);
	CHECK_EQ(counted(), 0);
	CHECK_EQ(ram[0x9004], 0xfb);
	ram[0xa000] = 0xfb; // all but the timer
	run_ms(100);
	CHECK_EQ(counted(), 0);
	ram[0xa000] = 0x04;
	run_ms(1);
	CHECK_EQ(counted(), 1);
	trs80_reset();
	CHECK_EQ(ram[0xa000], 4);
	run_ms(100);
	CHECK(counted() >= 3 && counted() <= 5);
}

// HALT with interrupts off waits for an NMI, whatever else is pending; the
// machine's time goes on.
static void test_nmi(void) {
	boot_handlers(
		BYTES(START, 0x3e, 0x04, 0xd3, 0xe0, // timer on, but no EI
			0x3e, 0x80, 0xd3, 0xe4,          // LD A,80; OUT (E4),A: INTRQ
			0x76, INC_AT(0x9003),            // 000D: HALT; INC (9003)
			0x18, 0xf9),                     // JR 000D
		BYTES(COUNT16, 0xc9),
		BYTES(0xf5, 0xdb, 0xe4, 0x32, 0x04, 0x90, 0xf1, NMI_COUNTS));
	run_ms(100);
	CHECK_EQ(ram[0x9003], 0);
	trs80_nmi(TRS80_NMI_MOTOR_OFF, true); // not let through
	run_ms(5);
	CHECK_EQ(ram[0x9002], 0);
	trs80_nmi(TRS80_NMI_INTRQ, true);
	run_ms(5);
	CHECK_EQ(ram[0x9002], 1); // once, though it stays up
	CHECK_EQ(ram[0x9003], 1);
	CHECK_EQ(ram[0x9004], 0x3e);
	trs80_nmi(TRS80_NMI_INTRQ, true);
	run_ms(5);
	CHECK_EQ(ram[0x9002], 1);
	trs80_nmi(TRS80_NMI_INTRQ, false);
	run_ms(5);
	CHECK_EQ(ram[0x9002], 1);
	trs80_nmi(TRS80_NMI_INTRQ, true);
	run_ms(5);
	CHECK_EQ(ram[0x9002], 2);
	CHECK_EQ(ram[0x9003], 2);
	CHECK_EQ(counted(), 0);
}

// An NMI pending when the program lets it through is taken then.
static void test_nmi_mask(void) {
	boot_handlers(
		BYTES(START, 0x3a, 0x00, 0xa0, 0xd3, 0xe4, 0x18, 0xf9), // 0005: LD A,(A000); OUT (E4),A; JR 0005
		BYTES(0xc9),
		BYTES(NMI_COUNTS));
	trs80_nmi(TRS80_NMI_MOTOR_OFF, true);
	run_ms(5);
	CHECK_EQ(ram[0x9002], 0);
	ram[0xa000] = 0x40;
	run_ms(5);
	CHECK_EQ(ram[0x9002], 1);
}

// A loop of 34 T-states counts for 400 ms at each speed.
static void test_speed(void) {
	for (unsigned fast = 0; fast < 2; ++fast) {
		const uint8_t code[] = {
			0x3e, fast ? 0x40 : 0x00, 0xd3, 0xec, // LD A,mode; OUT (EC),A
			0x21, 0x00, 0x00,                     // LD HL,0
			0x22, 0x00, 0x90, 0x23,               // LD (9000),HL; INC HL
			0x18, 0xfa,                           // JR to it
		};
		boot_kb(128, code, sizeof code);
		run_ms(400);
		const unsigned want = (fast ? 4055u : 2028u) * 400 / 34;
		CHECK(counted() > want - 10 && counted() <= want);
		// From the instruction on, not from the end of the run it is in.
		boot_kb(128, code, sizeof code);
		now_us += 20000;
		trs80_run(20000);
		CHECK(counted() > want / 20 - 10 && counted() <= want / 20);
	}
}

// At a speed the user set it does not matter what the program chooses; with
// none the CPU runs as long as there is time.
static void test_set_speed(void) {
	const uint8_t code[] = {
		0x3e, 0x40, 0xd3, 0xec, // LD A,40; OUT (EC),A: the fast one
		0x21, 0x00, 0x00,       // LD HL,0
		0x22, 0x00, 0x90, 0x23, // LD (9000),HL; INC HL
		0x18, 0xfa,             // JR to it
	};
	static const unsigned khz[] = {TRS80_SLOW_KHZ, 8000};
	for (unsigned i = 0; i < 2; ++i) {
		trs80_set_speed(khz[i]);
		boot_kb(128, code, sizeof code);
		run_ms(200);
		CHECK_EQ(trs80_khz(), khz[i]);
		const unsigned want = khz[i] * 200 / 34;
		CHECK(counted() > want - 10 && counted() <= want);
	}
	trs80_set_speed(TRS80_SPEED_OWN); // while it runs
	CHECK_EQ(trs80_khz(), TRS80_FAST_KHZ);
	const unsigned before = counted();
	run_ms(200);
	const unsigned own = TRS80_FAST_KHZ * 200 / 34;
	CHECK((uint16_t)(counted() - before) > own - 10 && (uint16_t)(counted() - before) <= own + 10);
	trs80_reset();
	CHECK_EQ(trs80_khz(), TRS80_SLOW_KHZ);
}

// The ports that only keep or tell something.
static void test_ports(void) {
	BOOT(
		0x21, 0x27, 0x00,       // LD HL,0027: pairs of port and value
		0x06, 0x06,             // LD B,6
		0x4e, 0x23,             // 0005: LD C,(HL); INC HL
		0x7e, 0x23,             // LD A,(HL); INC HL
		0xed, 0x79,             // OUT (C),A
		0x10, 0xf8,             // DJNZ 0005
		0x11, 0x00, 0x90,       // LD DE,9000
		0x06, 0x0a,             // LD B,10
		0x4e, 0x23,             // 0012: LD C,(HL); INC HL
		0xed, 0x78,             // IN A,(C)
		0x12, 0x13,             // LD (DE),A; INC DE
		0x10, 0xf8,             // DJNZ 0012
		0x18, 0xfe,             // JR $
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		0x88, 12, 0x89, 0x0c,   // 0027: the picture starts at 0C05, so 405
		0x8a, 13, 0x8b, 0x05,
		0xef, 0x8d,             // EC: wide, special characters
		0xe3, 0x00,
		0xf0, 0xe8, 0xc0, 0x84, 0xe4, 0xf8, 0xfb, 0xff, 0xfc, 0x00);
	run_ms(5);
	static const uint8_t want[] = {0xff, 0xff, 0xff, 0xff, 0xfe, 0x30, 0x30, 0x0c, 0x0c, 0xff};
	CHECK(memcmp(ram + 0x9000, want, sizeof want) == 0);
	trs80_video_t v = trs80_video();
	CHECK_EQ(v.start, 0x405);
	CHECK(v.wide && !v.alternate && !v.inverse);
	trs80_reset();
	v = trs80_video();
	CHECK(v.start == 0 && !v.wide && v.alternate);
}

// ---- the RS-232 port and the printer (bd k3o.17, k3o.18)

static char line_in[64], line_out[64];
static unsigned in_at, in_len, out_len, line_baud, line_bits, line_stops, line_calls;
static char line_parity;
static bool line_full; // no room on the line

static bool serial_get(uint8_t *c) {
	if (in_at == in_len) {
		return false;
	}
	*c = (uint8_t)line_in[in_at++];
	return true;
}
static bool serial_put(uint8_t c) {
	if (line_full || out_len == sizeof line_out - 1) {
		return false;
	}
	line_out[out_len++] = (char)c;
	return true;
}
static void serial_line(unsigned baud, unsigned bits, char parity, unsigned stops) {
	++line_calls;
	line_baud = baud;
	line_bits = bits;
	line_parity = parity;
	line_stops = stops;
}
static const trs80_serial_t serial = {.get = serial_get, .put = serial_put, .line = serial_line};

static void arrives(const char *text) {
	snprintf(line_in, sizeof line_in, "%s", text);
	in_at = 0;
	in_len = (unsigned)strlen(text);
}

// What arrives is echoed, at the rate the program set: 4800 baud, 8N1, a
// character in 2.08 ms.
static void test_serial_echo(void) {
	memset(line_out, 0, sizeof line_out);
	out_len = line_calls = 0;
	line_full = false;
	arrives("");
	trs80_set_serial(&serial);
	BOOT(
		0x3e, 0xcc, 0xd3, 0xe9, // LD A,CC; OUT (E9),A: 4800 each way
		0x21, 0x00, 0x90,       // LD HL,9000
		0xdb, 0xea, 0xe6, 0x80, // 0007: IN A,(EA); AND 80
		0x28, 0xfa,             // JR Z,0007
		0xdb, 0xeb, 0x77, 0x23, // IN A,(EB); LD (HL),A; INC HL
		0x47,                   // LD B,A
		0xdb, 0xea, 0xe6, 0x40, // 0012: IN A,(EA); AND 40
		0x28, 0xfa,             // JR Z,0012
		0x78, 0xd3, 0xeb,       // LD A,B; OUT (EB),A
		0x18, 0xea);            // JR 0007
	CHECK_EQ(line_baud, 0); // the reset: the board's own line
	run_ms(1);
	CHECK_EQ(line_baud, 4800);
	CHECK(line_bits == 8 && line_parity == 'N' && line_stops == 1);
	arrives("HELLO");
	run_ms(5);
	CHECK(in_at >= 2 && in_at <= 3); // not faster than the line
	run_ms(20);
	CHECK(memcmp(ram + 0x9000, "HELLO", 5) == 0);
	CHECK(strcmp(line_out, "HELLO") == 0);

	// No room on the line: the byte waits, and the program with it.
	line_full = true;
	arrives("AB");
	run_ms(20);
	CHECK(strcmp(line_out, "HELLO") == 0);
	CHECK_EQ(in_at, 2); // B waits in the UART meanwhile
	line_full = false;
	run_ms(20);
	CHECK(strcmp(line_out, "HELLOAB") == 0);

	// 7 bits, even parity, 2 stop bits; the reset puts the board's back.
	trs80_uart_control_out(0xb8 & ~0x08); // even, 7 bits, 2 stop bits
	CHECK(line_bits == 7 && line_parity == 'E' && line_stops == 2);
	trs80_reset();
	CHECK_EQ(line_baud, 0);
	trs80_set_serial(NULL);
}

// The latch has its bits: a byte to read (5), room to send (4).
static void test_serial_interrupts(void) {
	trs80_set_serial(&serial);
	arrives("");
	BOOT(
		0xdb, 0xea,             // IN A,(EA): the port is used
		0xdb, 0xe0, 0x32, 0x00, 0x91, // 0002: IN A,(E0); LD (9100),A
		0x18, 0xf9);            // JR 0002
	run_ms(5);
	CHECK_EQ(ram[0x9100] & 0x30, 0x20); // sent: pending (0), nothing received
	arrives("x");
	run_ms(5);
	CHECK_EQ(ram[0x9100] & 0x30, 0x00);
	CHECK_EQ(trs80_uart_data_in(), 'x');
	run_ms(1);
	CHECK_EQ(ram[0x9100] & 0x30, 0x20);
	trs80_set_serial(NULL);
	run_ms(1);
	CHECK_EQ(ram[0x9100] & 0x30, 0x30); // no board: no interrupts
	CHECK_EQ(trs80_uart_status_in(), 0xff);
}

static char printed[16];
static unsigned printed_n;
static bool printer_busy;

static bool printer_ready(void) {
	return !printer_busy;
}
static void printer_put(uint8_t c) {
	printed[printed_n++ % sizeof printed] = (char)c;
}
static const trs80_printer_t printer = {.ready = printer_ready, .put = printer_put};

// Port F8: busy while the printer is; a byte sent then is lost.
static void test_printer(void) {
	trs80_set_printer(&printer);
	printed_n = 0;
	printer_busy = false;
	BOOT(
		0xdb, 0xf8, 0x32, 0x00, 0x91, // 0000: IN A,(F8); LD (9100),A
		0x3a, 0x00, 0xa0, 0xd3, 0xf8, // LD A,(A000); OUT (F8),A
		0x76);                        // HALT
	ram[0xa000] = 'P';
	run_ms(1);
	CHECK_EQ(ram[0x9100], 0x30);
	CHECK(printed_n == 1 && printed[0] == 'P');
	printer_busy = true;
	trs80_reset();
	run_ms(1);
	CHECK_EQ(ram[0x9100], 0xb0);
	CHECK_EQ(printed_n, 1);
	trs80_set_printer(NULL);
	trs80_reset();
	run_ms(1);
	CHECK_EQ(ram[0x9100], 0x30);
}

// Port 90h, bit 0: a tone of the program's, at its pitch; silent after a
// reset (bd k3o.7).
static void test_speaker(void) {
	static speaker_t speaker;
	static int32_t heard[32000];
	speaker_init(&speaker);
	trs80_set_speaker(&speaker);
	// Each half 13 x 78 + 11 + 7 + 7 + 12 - 5 = 1046 T: 969 Hz at 2.02752 MHz.
	BOOT(
		0x3e, 0x00,       // LD A,0
		0xd3, 0x90,       // 0002: OUT (90),A
		0xee, 0x01,       // XOR 1
		0x06, 0x4e,       // LD B,78
		0x10, 0xfe,       // DJNZ
		0x18, 0xf6);      // JR 0002
	unsigned n = 0, rises = 0;
	for (unsigned i = 0; i < 1000; ++i) {
		run_ms(1);
		speaker_render(&speaker, heard + n, 32);
		n += 32;
	}
	int32_t most = 0;
	for (unsigned i = n / 2 + 1; i < n; ++i) { // half a second
		rises += heard[i - 1] < 0 && heard[i] >= 0;
		most = heard[i] > most ? heard[i] : most;
	}
	CHECK(rises >= 482 && rises <= 487);
	CHECK(most > SPEAKER_ONE / 3 && most < SPEAKER_ONE);
	CHECK_EQ(speaker.dropped, 0);
	// Another port, another program: the reset's level stays.
	BOOT(0x3e, 0x01, 0xd3, 0x93, 0x76); // LD A,1; OUT (93),A; HALT
	run_ms(1);
	CHECK_EQ(speaker.level, SPEAKER_ONE);
	rom[0] = 0x76; // HALT at once
	trs80_reset();
	CHECK_EQ(speaker.level, 0);
	run_ms(1);
	CHECK_EQ(speaker.level, 0);
	trs80_set_speaker(NULL);
}

// The share of the power of n samples, centered on 0, that is at hz.
static double share(const int32_t *v, unsigned n, double hz) {
	double power = 0, re = 0, im = 0;
	for (unsigned i = 0; i < n; ++i) {
		const double angle = 2 * 3.14159265358979 * hz * i / 32000;
		power += (double)v[i] * v[i];
		re += v[i] * cos(angle);
		im += v[i] * sin(angle);
	}
	return power > 0 ? 2 * (re * re + im * im) / n / power : 0;
}

// The cassette output (port FFh, bits 0 and 1) with the motor off, as games
// play through it: two voices, a bit each; with the motor on, a recording,
// silence (bd k3o.34).
static void test_cassette_sound(void) {
	static speaker_t speaker;
	static int32_t heard[16000];
	speaker_init(&speaker);
	trs80_set_speaker(&speaker);
	// 55 T a pass, 6 more for each turn of a voice: bit 0 turns every 30
	// passes (1659.6 T), bit 1 every 50 (2766 T).
	BOOT(
		0x21, 0x1e, 0x32,       // LD HL,321E: the passes a half, H bit 1's, L bit 0's
		0x54, 0x5d,             // LD D,H; LD E,L
		0x3e, 0x00,             // LD A,0
		0x1d,                   // 0007: DEC E
		0x20, 0x03,             // JR NZ,+3
		0x5d, 0xee, 0x01,       // LD E,L; XOR 1
		0x15,                   // DEC D
		0x20, 0x03,             // JR NZ,+3
		0x54, 0xee, 0x02,       // LD D,H; XOR 2
		0xd3, 0xff,             // OUT (FF),A
		0x18, 0xf0);            // JR 0007
	const double voice0 = 2027520 / (2 * 1659.6), voice1 = 2027520 / (2 * 2766.0);
	unsigned n = 0;
	for (unsigned i = 0; i < 500; ++i) {
		run_ms(1);
		speaker_render(&speaker, heard + n, 32);
		n += 32;
	}
	int32_t most = 0;
	for (unsigned i = n / 2; i < n; ++i) {
		most = heard[i] > most ? heard[i] : most;
	}
	// Each a square wave, 81 % of it at its pitch, and half of the sound;
	// nothing where they would mix, were the levels not their sum.
	CHECK(share(heard + n / 2, n / 2, voice0) > 0.36);
	CHECK(share(heard + n / 2, n / 2, voice1) > 0.36);
	CHECK(share(heard + n / 2, n / 2, voice0 + voice1) < 0.01);
	CHECK(share(heard + n / 2, n / 2, voice0 - voice1) < 0.01);
	CHECK(most > SPEAKER_ONE / 3 && most < SPEAKER_ONE);
	CHECK_EQ(speaker.dropped, 0);

	// Its levels, at each of its addresses, with the speaker's port.
	static const struct {
		uint8_t port, data, speaker;
		int32_t level;
	} levels[] = {
		{0xff, 0, 0, 0}, {0xff, 1, 0, SPEAKER_ONE / 2}, {0xfe, 2, 0, -SPEAKER_ONE / 2}, {0xfd, 3, 0, 0},
		{0xfc, 0xfd, 0, SPEAKER_ONE / 2}, {0xff, 0, 1, SPEAKER_ONE}, {0xff, 1, 1, SPEAKER_ONE * 3 / 2},
		{0xff, 2, 1, SPEAKER_ONE / 2},
	};
	for (unsigned i = 0; i < sizeof levels / sizeof levels[0]; ++i) {
		const uint8_t code[] = {0x3e, levels[i].speaker, 0xd3, 0x90, // LD A,n; OUT (90),A
			0x3e, levels[i].data, 0xd3, levels[i].port, 0x76};       // LD A,n; OUT (port),A; HALT
		boot_kb(128, code, sizeof code);
		CHECK_EQ(speaker.level, 0); // whatever the program before left
		run_ms(1);
		CHECK_EQ(speaker.level, levels[i].level);
	}

	// The motor on leaves the level as it was, whatever is written then; off
	// again, the next write is heard.
	BOOT(
		0x3e, 0x01, 0xd3, 0xff, // LD A,1; OUT (FF),A
		0x3e, 0x02, 0xd3, 0xec, // LD A,2; OUT (EC),A: the motor
		0xd3, 0xff,             // 0008: OUT (FF),A
		0xee, 0x03,             // XOR 3
		0x06, 0x4e, 0x10, 0xfe, // LD B,78; DJNZ
		0x18, 0xf6);            // JR 0008
	for (unsigned i = 0; i < 500; ++i) {
		run_ms(1);
		CHECK_EQ(speaker.level, SPEAKER_ONE / 2);
		speaker_render(&speaker, heard, 32);
	}
	for (unsigned i = 0; i < 32; ++i) {
		CHECK(abs(heard[i]) < 16);
	}
	// Wanted (bd k3o.35), the same recording is heard, from where it is.
	trs80_set_tape_sound(true);
	int32_t low = 0, high = 0;
	for (unsigned i = 0; i < 100; ++i) {
		run_ms(1);
		speaker_render(&speaker, heard, 32);
		for (unsigned k = 0; i >= 50 && k < 32; ++k) {
			low = heard[k] < low ? heard[k] : low;
			high = heard[k] > high ? heard[k] : high;
		}
	}
	CHECK(high > SPEAKER_ONE / 4 && low < -SPEAKER_ONE / 4);
	trs80_set_tape_sound(false);
	rom[0] = 0x76; // HALT at once
	trs80_reset();
	CHECK_EQ(speaker.level, 0);
	BOOT(
		0x3e, 0x02, 0xd3, 0xec, // LD A,2; OUT (EC),A: on
		0xd3, 0xff,             // OUT (FF),A
		0xaf, 0xd3, 0xec,       // XOR A; OUT (EC),A: off
		0x3c, 0xd3, 0xff,       // INC A; OUT (FF),A
		0x76);                  // HALT
	run_ms(1);
	CHECK_EQ(speaker.level, SPEAKER_ONE / 2);
	trs80_reset();
	trs80_set_speaker(NULL);
}

// ---- the real ROM

static bool load_rom(void) {
	FILE *f = fopen(MODEL4_ROM, "rb");
	CHECK(f != NULL);
	if (!f) {
		return false;
	}
	size_t n = fread(rom, 1, sizeof rom, f);
	fclose(f);
	CHECK_EQ(n, sizeof rom);
	return n == sizeof rom;
}

static bool on_screen(const char *text) {
	trs80_video_t v = trs80_video();
	char screen[16 * 64 + 1];
	for (unsigned i = 0; i < sizeof screen - 1; ++i) {
		uint8_t c = v.mem[(v.start + i) % TRS80_VIDEO_SIZE];
		screen[i] = c ? (char)c : ' ';
	}
	screen[sizeof screen - 1] = 0;
	return strstr(screen, text) != NULL;
}

static bool wait_for(const char *text, unsigned ms) {
	for (unsigned i = 0; i < ms && !on_screen(text); i += 10) {
		run_ms(10);
	}
	return on_screen(text);
}

// All of it at once: the keyboard's queue hands it on.
static void type(const char *text) {
	for (; *text; ++text) {
		bool shift;
		const uint8_t usage = usage_of(*text, &shift);
		event(SHIFT, shift);
		event(usage, true);
		event(usage, false);
	}
	event(SHIFT, false);
}

static void test_rom_to_ready(void) {
	if (!load_rom()) {
		return;
	}
	for (unsigned ram_kb = 64; ram_kb <= 128; ram_kb += 64) {
		trs80_start(&(trs80_config_t){.clock_us = clock_us, .rom = rom, .ram = ram, .ram_kb = ram_kb});
		CHECK(wait_for("Cass ?", 3000));
		type("\n");
		CHECK(wait_for("Memory Size?", 3000));
		CHECK(!on_screen("READY"));
		type("\n");
		CHECK(wait_for("READY", 3000));
		type("PRINT 99-57\n");
		CHECK(wait_for(" 42 ", 3000));
		type("? CHR$(34); (2+3)*4\n");
		CHECK(wait_for("\" 20 ", 4000));
		type("rem Abc\n");
		CHECK(wait_for("REM ABC", 3000));
		event(0x39, true); // Caps Lock, which is on at first
		event(0x39, false);
		type("rem Abc\n");
		CHECK(wait_for("rem Abc", 3000));
		trs80_reset();
		run_ms(10);
		CHECK(wait_for("Cass ?", 3000));
		CHECK(!on_screen("READY"));
	}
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
	RUN(test_timer);
	RUN(test_interrupt_level);
	RUN(test_interrupt_mask);
	RUN(test_nmi);
	RUN(test_nmi_mask);
	RUN(test_speed);
	RUN(test_set_speed);
	RUN(test_ports);
	RUN(test_serial_echo);
	RUN(test_serial_interrupts);
	RUN(test_printer);
	RUN(test_speaker);
	RUN(test_cassette_sound);
	RUN(test_rom_to_ready);
	return tests_done();
}
