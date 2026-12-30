// The Macintosh LC (src/mac) without Apple's ROM: small 68k programs of our
// own in its place, and its chips asked as the ROM asks them.
#include "test.h"

#include "m68k.h"
#include "mac_host.h"
#include "mac_internal.h"
#include "speaker.h"

#define RAM (mac_host_ram + (2u << 20)) // address 0, once the overlay is off

static void put16(uint8_t *p, unsigned v) {
	p[0] = (uint8_t)(v >> 8);
	p[1] = (uint8_t)v;
}

static void put32(uint8_t *p, uint32_t v) {
	put16(p, v >> 16);
	put16(p + 2, v & 0xffffu);
}

static uint32_t get32(const uint8_t *p) {
	return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

// A Mac whose ROM starts with a program: its words at A00100h.
static void boot(const uint16_t *words, unsigned n) {
	memset(mac_host_rom, 0, MAC_ROM_SIZE);
	put32(mac_host_rom, 0x8000);
	put32(mac_host_rom + 4, 0xa00100);
	for (unsigned i = 0; i < n; ++i) {
		put16(mac_host_rom + 0x100 + 2u * i, words[i]);
	}
	mac_init(&mac_host);
	mac_host_run(1);
}

static const uint16_t spin[] = {0x46fc, 0x2000, 0x60fe}; // interrupts on; bra *

static void boot_spin(void) {
	mac_host_defaults();
	boot(spin, 3);
}

static uint8_t peek(uint32_t a) {
	return (uint8_t)m68k_fast_read_8(a);
}

static void poke(uint32_t a, uint8_t v) {
	m68k_fast_write_8(a, v);
}

// ---- memory

static void test_overlay(void) {
	mac_host_defaults();
	boot(spin, 0);
	mac_init(&mac_host); // nothing run yet
	CHECK_EQ(m68k_fast_read_32(0), 0x8000);
	poke(0, 0x55); // the ROM's
	CHECK_EQ(peek(0), 0);
	(void)peek(0xa00000);
	CHECK_EQ(peek(0), 0);
	poke(0, 0x55);
	CHECK_EQ(RAM[0], 0x55);
	CHECK_EQ(m68k_fast_read_32(0xa80004), 0xa00100); // it repeats
	mac_reset();
	CHECK_EQ(m68k_fast_read_32(4), 0xa00100);
	CHECK_EQ(RAM[0], 0x55);
}

static void test_ram_config(void) {
	boot_spin();
	RAM[0x100] = 1;             // the SIMMs'
	mac_host_ram[0x100] = 2;    // the board's
	CHECK_EQ(peek(0x800100), 2);
	poke(0xf26001, 0x40 | 0x20); // SIMMs of 2 MB, then the board's
	CHECK_EQ(peek(0x100), 1);
	CHECK_EQ(peek(0x200100), 2);
	CHECK_EQ(peek(0x400100), 0);
	CHECK_EQ(peek(0xf26001), 0x64);
	poke(0xf26001, 0x00); // no SIMMs
	CHECK_EQ(peek(0x100), 2);
	poke(0x300000, 9); // nothing there: no harm
	CHECK_EQ(peek(0x300000), 0);
	m68k_fast_write_32(0x1ffffe, 0x11223344); // over a page's end, and the memory's
	CHECK_EQ(m68k_fast_read_16(0x1ffffe), 0x1122);
	m68k_fast_write_32(0xffffe, 0x11223344);
	CHECK_EQ(m68k_fast_read_32(0xffffe), 0x11223344);
}

static void test_bus_error(void) {
	// Reads an expansion card's address; the handler, at 1000h, counts and
	// turns 24-bit addresses on, where it is plain memory; back again.
	static const uint16_t code[] = {
		0x2039, 0x8000, 0x2000, // move.l $80002000, d0
		0x21c0, 0x2008,         // move.l d0, $2008.w
		0x60fe,
	};
	static const uint16_t handler[] = {
		0x52b8, 0x2004,         // addq.l #1, $2004.w
		0x21ef, 0x0010, 0x200c, // move.l $10(a7), $200c.w: the address
		0x31ef, 0x0006, 0x2010, // move.w 6(a7), $2010.w: the frame's kind
		0x4239, 0x00f2, 0x6000, // clr.b $f26000
		0x4e73,
	};
	mac_host_defaults();
	mac_host.khz = MAC_KHZ;
	memset(mac_host_rom, 0, MAC_ROM_SIZE);
	boot(spin, 3); // clears the RAM
	put32(RAM + 8, 0x1000);
	put32(RAM + 0x2000, 0xcafebabe);
	for (unsigned i = 0; i < sizeof handler / sizeof handler[0]; ++i) {
		put16(RAM + 0x1000 + 2u * i, handler[i]);
	}
	for (unsigned i = 0; i < sizeof code / sizeof code[0]; ++i) {
		put16(RAM + 0x3000 + 2u * i, code[i]);
	}
	poke(0xf26000, 0x08); // 32-bit addresses
	m68k_set_reg(M68K_REG_PC, 0x3000);
	mac_host_run(1);
	CHECK_EQ(get32(RAM + 0x2004), 1);
	CHECK_EQ(get32(RAM + 0x200c), 0x80002000);
	CHECK_EQ(get32(RAM + 0x2010) >> 16, 0xb008);
	CHECK_EQ(get32(RAM + 0x2008), 0xcafebabe);
	CHECK(!mac_halted());
}

static void test_no_fpu(void) {
	// The ROM's question: MOVES in the CPU's space, where an FPU would be.
	static const uint16_t code[] = {
		0x7207,                 // moveq #7, d1
		0x4e7b, 0x1000,         // movec d1, sfc
		0x0e79, 0x1000, 0x0002, 0x2000, // moves.w $22000, d1
		0x21fc, 0x0000, 0x0001, 0x2000, // move.l #1, $2000.w: it was there
		0x60fe,
	};
	boot_spin();
	put32(RAM + 8, 0x1000);
	put32(RAM + 0x1000, 0x52b82004); // addq.l #1, $2004.w
	put16(RAM + 0x1004, 0x60fe);
	for (unsigned i = 0; i < sizeof code / sizeof code[0]; ++i) {
		put16(RAM + 0x3000 + 2u * i, code[i]);
	}
	m68k_set_reg(M68K_REG_PC, 0x3000);
	mac_host_run(1);
	CHECK_EQ(get32(RAM + 0x2000), 0);
	CHECK_EQ(get32(RAM + 0x2004), 1);
}

// ---- time

// Level n's handler at 1000h + 100h * n: counts at 2000h + 4n, and writes `ack` to
// the address `at`.
static void handler(unsigned level, uint32_t at, uint8_t ack) {
	uint8_t *p = RAM + 0x1000u + 0x100u * level;
	put32(RAM + 0x60 + 4u * level, 0x1000u + 0x100u * level);
	put32(p, 0x52b82000u + 4u * level); // addq.l #1, $20xx.w
	put32(p + 4, 0x13fc0000u + ack);   // move.b #ack, at
	put32(p + 8, at);
	put16(p + 12, 0x4e73);
}

static void test_interrupts(void) {
	boot_spin();
	handler(1, 0xf01a00, 0x02); // VIA1's 60.15 Hz
	handler(2, 0xf26002, 0x40); // the picture's end
	poke(0xf01c00, 0x82);
	mac_host_run(1000);
	CHECK(get32(RAM + 0x2004) >= 59 && get32(RAM + 0x2004) <= 61);
	CHECK_EQ(get32(RAM + 0x2008), 0);
	poke(0xf26012, 0xc0);
	poke(0xf26013, 0x82);
	mac_host_run(1000);
	CHECK(get32(RAM + 0x2008) >= 66 && get32(RAM + 0x2008) <= 68);
}

static void test_timers(void) {
	boot_spin();
	poke(0xf01000, 0xff); // T2, 65535 ticks: 83.7 ms
	poke(0xf01200, 0xff);
	mac_host_run(40);
	CHECK(peek(0xf01200) >= 0x84 && peek(0xf01200) <= 0x87); // about half
	mac_host_run(40);
	CHECK(!(peek(0xf01a00) & 0x20));
	mac_host_run(5);
	CHECK(peek(0xf01a00) & 0x20);
	(void)peek(0xf01000);
	CHECK(!(peek(0xf01a00) & 0x20));
	handler(1, 0xf01a00, 0x40); // T1 again and again: 1 ms
	poke(0xf01600, 0x40);
	poke(0xf01c00, 0xc0);
	poke(0xf00800, 0x0d);
	poke(0xf00a00, 0x03);
	mac_host_run(100);
	CHECK(get32(RAM + 0x2004) >= 98 && get32(RAM + 0x2004) <= 101);
}

// ---- the picture

static void test_picture(void) {
	boot_spin();
	const mac_picture_t *p = mac_picture();
	CHECK_EQ(p->w, 640);
	CHECK_EQ(p->h, 480);
	CHECK_EQ(p->bpp, 1);
	CHECK_EQ(peek(0xf26010) >> 3 & 7, 6);
	poke(0xf24000, 0x7f); // the color of a 0
	poke(0xf24001, 0x12);
	poke(0xf24001, 0x34);
	poke(0xf24001, 0x56);
	poke(0xf40000, 0x80);
	CHECK_EQ(mac_host_pixel(1, 0), 0x123456);
	CHECK_EQ(mac_host_pixel(0, 0), 0);
	poke(0xf26010, 3); // 256 colors
	CHECK_EQ(p->bpp, 8);
	CHECK_EQ(p->stride, 1024);
	poke(0xf40000 + 1024 + 5, 0x7f);
	CHECK_EQ(mac_host_pixel(5, 1), 0x123456);
	mac_host.monitor = MAC_MONITOR_12;
	mac_init(&mac_host);
	CHECK_EQ(p->w, 512);
	CHECK_EQ(p->h, 384);
}

// ---- Egret, spoken to as the ROM does

static bool shifted(void) {
	for (unsigned i = 0; i < 20; ++i) {
		if (peek(0xf01a00) & 0x04) {
			return true;
		}
		mac_host_run(1);
	}
	return false;
}

static void lines(uint8_t v) { // SYS_SESSION 20h, VIA_FULL 10h
	poke(0xf00000, v);
}

static void send(const uint8_t *packet, unsigned n) {
	poke(0xf00400, 0x30);
	poke(0xf01600, 0x1c); // the shift register out
	lines(0x20);
	for (unsigned i = 0; i < n; ++i) {
		poke(0xf01400, packet[i]);
		lines(0x30);
		CHECK(shifted());
		(void)peek(0xf01400);
		lines(0x20);
	}
	poke(0xf01600, 0x0c); // in
	lines(0);
}

// At most n bytes of an answer.
static unsigned receive(uint8_t *packet, unsigned n) {
	unsigned got = 0;
	if (!shifted()) {
		return 0;
	}
	CHECK(!(peek(0xf00000) & 0x08));
	(void)peek(0xf01400);
	lines(0x20);
	while (got < n) {
		if (!shifted()) {
			break;
		}
		packet[got++] = peek(0xf01400);
		const bool last = peek(0xf00000) & 0x08;
		lines(0x30);
		lines(0x20);
		if (last) {
			break;
		}
	}
	lines(0);
	return got;
}

static unsigned ask(uint8_t *answer, unsigned most, const uint8_t *packet, unsigned n) {
	send(packet, n);
	return receive(answer, most);
}
#define ASK(answer, most, ...) ask(answer, most, (const uint8_t[]){__VA_ARGS__}, sizeof(uint8_t[]){__VA_ARGS__})

static void test_egret(void) {
	uint8_t a[16] = {0};
	boot_spin();
	CHECK_EQ(ASK(a, 16, 1, 3), 7); // the time
	CHECK_EQ(a[0], 1);
	CHECK_EQ(a[1], 0);
	CHECK_EQ(a[2], 3);
	CHECK(get32(a + 3) - (1546125600u + 2335219200u) < 2);
	CHECK_EQ(ASK(a, 16, 1, 9, 0x10, 0x20, 0x30, 0x40), 3); // another
	CHECK_EQ(ASK(a, 16, 1, 3), 7);
	CHECK(get32(a + 3) - 0x10203040u < 2);
	CHECK_EQ(ASK(a, 16, 1, 0x0c, 0, 0x10, 0xa8, 0x55), 3); // the parameter RAM
	CHECK_EQ(mac_host_pram[0x10], 0xa8);
	CHECK_EQ(mac_host_pram[0x11], 0x55);
	CHECK_EQ(ASK(a, 5, 1, 7, 0, 0x10), 5); // as much of it as is wanted
	CHECK_EQ(a[3], 0xa8);
	CHECK_EQ(a[4], 0x55);
}

static void test_adb(void) {
	uint8_t a[16] = {0};
	boot_spin();
	CHECK_EQ(ASK(a, 16, 0, 0x2f), 5); // talk to the keyboard: register 3
	CHECK_EQ(a[0], 0);
	CHECK_EQ(a[3] & 15, 2);
	CHECK_EQ(ASK(a, 16, 0, 0x5f), 3); // nobody
	CHECK_EQ(a[1], 0x02);
	CHECK_EQ(ASK(a, 16, 0, 0x3b, 0x03, 0xfe), 3); // the mouse's stays 3
	CHECK_EQ(ASK(a, 16, 0, 0x3f), 5);
	CHECK_EQ(a[3] & 15, 3);

	CHECK_EQ(ASK(a, 16, 1, 1, 1), 3); // polling on
	mac_key(&(key_event_t){.usage = 4, .down = true});
	CHECK_EQ(receive(a, 16), 5); // A
	CHECK_EQ(a[1], 0x40);
	CHECK_EQ(a[2], 0x2c);
	CHECK_EQ(a[3], 0x00);
	CHECK_EQ(a[4], 0xff);
	mac_key(&(key_event_t){.usage = 4, .down = true}); // a repeat
	mac_key(&(key_event_t){.usage = 4, .down = false});
	CHECK_EQ(receive(a, 16), 5);
	CHECK_EQ(a[3], 0x80);
	mac_mouse(5, -3, true);
	CHECK_EQ(receive(a, 16), 5);
	CHECK_EQ(a[2], 0x3c);
	CHECK_EQ(a[3], 0x7d); // the button, and up 3
	CHECK_EQ(a[4], 0x85);
	CHECK_EQ(receive(a, 16), 0);
}

// Both start at once: the Mac's packet is heard, Egret's comes later.
static void test_egret_collision(void) {
	uint8_t a[16] = {0};
	boot_spin();
	CHECK_EQ(ASK(a, 16, 1, 1, 1), 3);
	mac_key(&(key_event_t){.usage = 5, .down = true});
	for (unsigned i = 0; i < 30 && peek(0xf00000) & 0x08; ++i) {
		mac_host_run(1);
	}
	CHECK(!(peek(0xf00000) & 0x08));
	(void)peek(0xf01400);
	CHECK_EQ(ASK(a, 16, 1, 3), 7);
	CHECK_EQ(a[2], 3);
	CHECK_EQ(receive(a, 16), 5);
	CHECK_EQ(a[2], 0x2c);
	CHECK_EQ(a[3], 0x0b);
}

// ---- SCSI, by the 5380's registers and the pseudo-DMA

#define SCSI 0xf10000u

static bool select_id(unsigned id) {
	poke(SCSI + 0x30, 0);
	poke(SCSI + 0x00, (uint8_t)(0x80u | 1u << id));
	poke(SCSI + 0x10, 0x05); // SEL, the data bus
	if (!(peek(SCSI + 0x40) & 0x40)) {
		poke(SCSI + 0x10, 0);
		return false;
	}
	poke(SCSI + 0x10, 0);
	return true;
}

static uint8_t byte_in(void) {
	CHECK(peek(SCSI + 0x40) & 0x20);
	const uint8_t v = peek(SCSI);
	poke(SCSI + 0x10, 0x10);
	CHECK(!(peek(SCSI + 0x40) & 0x20));
	poke(SCSI + 0x10, 0);
	return v;
}

static void byte_out(uint8_t v) {
	CHECK(peek(SCSI + 0x40) & 0x20);
	poke(SCSI, v);
	poke(SCSI + 0x10, 0x11);
	poke(SCSI + 0x10, 0x01);
}

// A command, its data in or out; returns its status, FFh for no target.
static uint8_t command(unsigned id, const uint8_t *c, unsigned c_n, uint8_t *data, unsigned n, bool out) {
	if (!select_id(id)) {
		return 0xff;
	}
	poke(SCSI + 0x30, 2);
	CHECK_EQ(peek(SCSI + 0x40) >> 2 & 7, 2);
	for (unsigned i = 0; i < c_n; ++i) {
		byte_out(c[i]);
	}
	if (n && (peek(SCSI + 0x40) >> 2 & 7) == (out ? 0 : 1)) {
		poke(SCSI + 0x30, out ? 0 : 1);
		poke(SCSI + 0x20, 2);
		poke(SCSI + (out ? 0x50 : 0x70), 0);
		CHECK(peek(SCSI + 0x50) & 0x40);
		for (unsigned i = 0; i < n; ++i) {
			if (out) {
				poke(0xf06000, data[i]);
			} else {
				data[i] = peek(0xf06000);
			}
		}
		poke(SCSI + 0x20, 0);
	}
	poke(SCSI + 0x30, 3);
	CHECK_EQ(peek(SCSI + 0x40) >> 2 & 7, 3);
	const uint8_t status = byte_in();
	CHECK_EQ(peek(SCSI + 0x40) >> 2 & 7, 7);
	CHECK_EQ(byte_in(), 0);
	CHECK(!(peek(SCSI + 0x40) & 0x40)); // free
	return status;
}
#define COMMAND(id, data, n, out, ...) \
	command(id, (const uint8_t[]){__VA_ARGS__}, sizeof(uint8_t[]){__VA_ARGS__}, data, n, out)

static unsigned sense(unsigned id) {
	uint8_t d[18] = {0};
	CHECK_EQ(COMMAND(id, d, 18, false, 3, 0, 0, 0, 18, 0), 0);
	return (unsigned)d[2] << 8 | d[12];
}

static void test_scsi_disk(void) {
	static uint8_t d[40 * 512], e[40 * 512];
	mac_host_defaults();
	mac_host_blank(2, 4096);
	boot(spin, 3);
	CHECK_EQ(COMMAND(0, NULL, 0, false, 0, 0, 0, 0, 0, 0), 0xff);
	CHECK_EQ(COMMAND(2, NULL, 0, false, 0, 0, 0, 0, 0, 0), 0);
	CHECK_EQ(COMMAND(2, d, 36, false, 0x12, 0, 0, 0, 36, 0), 0);
	CHECK_EQ(d[0], 0);
	CHECK_EQ(COMMAND(2, d, 8, false, 0x25, 0, 0, 0, 0, 0, 0, 0, 0, 0), 0);
	CHECK_EQ(get32(d), 4095);
	CHECK_EQ(get32(d + 4), 512);
	for (unsigned i = 0; i < sizeof d; ++i) {
		d[i] = (uint8_t)(i * 7 + i / 512);
	}
	CHECK_EQ(COMMAND(2, d, sizeof d, true, 0x2a, 0, 0, 0, 0, 9, 0, 0, 40, 0), 0); // more than its buffer
	CHECK_EQ(COMMAND(2, e, sizeof e, false, 0x28, 0, 0, 0, 0, 9, 0, 0, 40, 0), 0);
	CHECK(!memcmp(d, e, sizeof d));
	CHECK_EQ(COMMAND(2, e, 512, false, 0x08, 0, 0, 10, 1, 0), 0);
	CHECK(!memcmp(d + 512, e, 512));
	CHECK_EQ(COMMAND(2, e, 512, false, 0x08, 0, 0x10, 0, 1, 0), 2); // past its end
	CHECK_EQ(sense(2), 0x521);
	CHECK_EQ(COMMAND(2, NULL, 0, false, 0xee, 0, 0, 0, 0, 0, 0, 0, 0, 0), 2);
	CHECK_EQ(sense(2), 0x520);
	CHECK_EQ(sense(2), 0); // told once
}

// What Apple's disk set-up asks before it takes a disk.
static void test_scsi_apple(void) {
	uint8_t d[36] = {0};
	mac_host_defaults();
	mac_host_blank(0, 4096);
	boot(spin, 3);
	CHECK_EQ(COMMAND(0, d, 36, false, 0x1a, 0, 0x30, 0, 36, 0), 0);
	CHECK_EQ(d[12], 0x30);
	CHECK(!memcmp(d + 14, "APPLE COMPUTER, INC   ", 22));
}

static bool cd_read(const mac_disk_t *disk, uint32_t block, unsigned count, uint8_t *buf) {
	(void)disk;
	for (unsigned i = 0; i < count * 2048u; ++i) {
		buf[i] = (uint8_t)((block * 4u + i / 512u) * 3u);
	}
	return true;
}

static void test_scsi_cd(void) {
	static uint8_t d[20 * 512];
	static const mac_disk_t cd = {.read = cd_read, .blocks = 1000, .cd = true};
	static const mac_disk_t none = {.read = cd_read, .cd = true};
	mac_host_defaults();
	mac_host.scsi[3] = &cd;
	mac_host.scsi[4] = &none;
	boot(spin, 3);
	CHECK_EQ(COMMAND(3, d, 36, false, 0x12, 0, 0, 0, 36, 0), 0);
	CHECK_EQ(d[0], 5);
	CHECK_EQ(COMMAND(3, d, 8, false, 0x25, 0, 0, 0, 0, 0, 0, 0, 0, 0), 0);
	CHECK_EQ(get32(d), 999);
	CHECK_EQ(get32(d + 4), 2048);
	CHECK_EQ(COMMAND(3, d, 2048, false, 0x28, 0, 0, 0, 0, 5, 0, 0, 1, 0), 0);
	CHECK_EQ(d[0], (uint8_t)(20 * 3));
	CHECK_EQ(d[2047], (uint8_t)(23 * 3));
	// Mac OS's driver asks for blocks of 512.
	uint8_t mode[12] = {0, 0, 0, 8, 0, 0, 0, 0, 0, 0, 2, 0};
	CHECK_EQ(COMMAND(3, mode, 12, true, 0x15, 0x10, 0, 0, 12, 0), 0);
	CHECK_EQ(COMMAND(3, d, 8, false, 0x25, 0, 0, 0, 0, 0, 0, 0, 0, 0), 0);
	CHECK_EQ(get32(d), 3999);
	CHECK_EQ(COMMAND(3, d, sizeof d, false, 0x28, 0, 0, 0, 0, 21, 0, 0, 20, 0), 0);
	for (unsigned i = 0; i < 20; ++i) {
		CHECK_EQ(d[i * 512], (uint8_t)((21 + i) * 3));
	}
	CHECK_EQ(COMMAND(3, d, 512, true, 0x0a, 0, 0, 0, 1, 0), 2);
	CHECK_EQ(sense(3), 0x727);
	CHECK_EQ(COMMAND(4, NULL, 0, false, 0, 0, 0, 0, 0, 0), 2);
	CHECK_EQ(sense(4), 0x23a);
	// Apple's CD driver takes a drive without a disc by its mode page 30h.
	CHECK_EQ(COMMAND(4, d, 36, false, 0x1a, 0, 0x30, 0, 36, 0), 0);
	CHECK(memcmp(d + 14, "APPLE COMPUTER, INC", 19) == 0);
	// Another disc: told once.
	CHECK_EQ(COMMAND(3, NULL, 0, false, 0, 0, 0, 0, 0, 0), 0);
	mac_disc_changed(3);
	CHECK_EQ(COMMAND(3, NULL, 0, false, 0, 0, 0, 0, 0, 0), 2);
	CHECK_EQ(sense(3), 0x628);
	CHECK_EQ(COMMAND(3, NULL, 0, false, 0, 0, 0, 0, 0, 0), 0);
}

// ---- sound

// ---- the floppy drive

#define FLOPPY_BLOCKS 2880u
static uint8_t floppy_data[2][FLOPPY_BLOCKS * 512u];
static unsigned floppy_in; // which of them

static bool floppy_read(const mac_disk_t *disk, uint32_t block, unsigned count, uint8_t *buf) {
	CHECK(block + count <= disk->blocks);
	memcpy(buf, floppy_data[floppy_in] + block * 512u, count * 512u);
	return true;
}

static bool floppy_write(const mac_disk_t *disk, uint32_t block, unsigned count, const uint8_t *buf) {
	CHECK(block + count <= disk->blocks);
	memcpy(floppy_data[floppy_in] + block * 512u, buf, count * 512u);
	return true;
}

static mac_disk_t floppy = {.read = floppy_read, .write = floppy_write};

static void put_in(unsigned which, unsigned blocks) {
	floppy_in = which;
	floppy.blocks = blocks;
	mac_floppy_changed();
}

// A Mac with floppy 0, of blocks, in its drive; every byte of it another than its
// neighbors. Floppy 1 is blank.
static void boot_floppy(unsigned blocks) {
	mac_host_defaults();
	mac_host.floppy = &floppy;
	for (unsigned i = 0; i < sizeof floppy_data[0]; ++i) {
		floppy_data[0][i] = (uint8_t)(i * 7u + (i >> 9) * 13u);
	}
	memset(floppy_data[1], 0, sizeof floppy_data[1]);
	boot(spin, 3);
	put_in(0, blocks);
}

// The drive's lines: which of its 16 signals or commands.
static void iwm_line(unsigned l) {
	for (unsigned i = 0; i < 3; ++i) {
		(void)mac_swim_read(2u * i + (l >> i & 1u));
	}
	mac_swim_head(l & 8u);
}

static bool iwm_sense(unsigned l) {
	iwm_line(l);
	(void)mac_swim_read(13);
	const bool on = mac_swim_read(14) & 0x80u;
	(void)mac_swim_read(12);
	return on;
}

static void iwm_command(unsigned l) {
	iwm_line(l);
	(void)mac_swim_read(7);
	(void)mac_swim_read(6);
}

static void iwm_on(void) {
	(void)mac_swim_read(10); // the first drive
	(void)mac_swim_read(9);
	iwm_command(2); // its motor
}

// 800 KB: a track read, and what was read written to another disk.
static void test_floppy_gcr(void) {
	static uint8_t raw[12000];
	boot_floppy(1600);
	iwm_on();
	CHECK(!iwm_sense(7) && !iwm_sense(8) && iwm_sense(9) && iwm_sense(15)); // drive, disk, writable, not 1.4 MB
	CHECK(!iwm_sense(10));
	iwm_command(0);
	for (unsigned track = 0; track < 80; ++track) {
		const unsigned sectors = 12u - track / 16u;
		for (unsigned side = 0; side < 2; ++side) {
			put_in(0, 1600);
			iwm_line(side ? 12 : 4);
			(void)mac_swim_read(14);
			unsigned heads = 0;
			for (unsigned i = 0; i < sizeof raw; ++i) {
				raw[i] = mac_swim_read(12);
				CHECK(raw[i] & 0x80u);
				heads += i >= 2 && raw[i - 2] == 0xd5 && raw[i - 1] == 0xaa && raw[i] == 0x96;
			}
			CHECK(heads >= sectors);
			put_in(1, 1600);
			(void)mac_swim_read(13);
			mac_swim_write(15, 0xff);
			for (unsigned i = 0; i < sizeof raw; ++i) {
				mac_swim_write(13, raw[i]);
			}
			(void)mac_swim_read(14);
			(void)mac_swim_read(12);
		}
		iwm_command(1);
	}
	CHECK(iwm_sense(10));
	CHECK(memcmp(floppy_data[0], floppy_data[1], 1600u * 512u) == 0);

	// Track 0's first header: track, sector, side, format 22h, and their sum.
	static const uint8_t header[] = {0xd5, 0xaa, 0x96, 0x96, 0x96, 0x96, 0xd9, 0xd9, 0xde, 0xaa};
	boot_floppy(1600);
	iwm_on();
	iwm_line(4);
	(void)mac_swim_read(14);
	uint8_t v = 0;
	for (unsigned i = 0; i < 100 && v != 0xd5; ++i) {
		v = mac_swim_read(12);
	}
	for (unsigned i = 1; i < sizeof header; ++i) {
		CHECK_EQ(mac_swim_read(12), header[i]);
	}
}

static void ism_on(void) {
	static const uint8_t knock[4] = {0x57, 0x17, 0x57, 0x57};
	(void)mac_swim_read(8);
	(void)mac_swim_read(13);
	for (unsigned i = 0; i < 4; ++i) {
		mac_swim_write(15, knock[i]);
	}
	mac_swim_write(4, 0xf5);
	CHECK_EQ(mac_swim_read(4), 0xf5);
	mac_swim_write(7, 0x82); // the first drive
	mac_swim_write(4, 0xf2);
	mac_swim_write(4, 0xfa); // its motor
	mac_swim_write(4, 0xf4);
}

// 1.4 MB: the marks, the header and its CRC as every PC writes them; a track
// formatted from one index pulse to the next.
static void test_floppy_mfm(void) {
	boot_floppy(2880);
	ism_on();
	static const uint8_t header[] = {0xa1, 0xa1, 0xa1, 0xfe, 0, 0, 1, 2, 0xca, 0x6f};
	mac_swim_write(7, 0x08);
	for (unsigned i = 0; i < sizeof header; ++i) {
		const uint8_t hand = mac_swim_read(7);
		CHECK_EQ(hand & 0x81u, i < 3 ? 0x81 : 0x80);
		CHECK_EQ(hand & 2u, i == 9 ? 0 : 2);
		CHECK_EQ(mac_swim_read(1), header[i]);
	}
	mac_swim_write(6, 0x08);
	mac_swim_write(7, 0x08); // on to the data
	for (unsigned i = 0; i < 3; ++i) {
		CHECK_EQ(mac_swim_read(1), 0xa1);
	}
	CHECK_EQ(mac_swim_read(0), 0xfb);
	CHECK_EQ(mac_swim_read(0), floppy_data[0][0]);
	CHECK_EQ(mac_swim_read(2), 0); // no error
	mac_swim_write(6, 0x08);

	put_in(1, 2880);
	mac_swim_write(7, 0x18);
	unsigned waited = 0;
	while (mac_swim_read(7) & 0x08u && waited < 13500) {
		mac_swim_write(0, 0x4e);
		++waited;
	}
	CHECK(waited < 13500);
	for (unsigned s = 1; s <= 18; ++s) {
		static const uint8_t marks[2] = {0xfe, 0xfb};
		for (unsigned k = 0; k < 2; ++k) {
			for (unsigned i = 0; i < 3; ++i) {
				mac_swim_write(1, 0xa1);
			}
			mac_swim_write(0, marks[k]);
			const uint8_t id[4] = {0, 0, (uint8_t)s, 2};
			for (unsigned i = 0; i < (k ? 512u : 4u); ++i) {
				mac_swim_write(0, k ? (uint8_t)s : id[i]);
			}
			mac_swim_write(2, 0);
			mac_swim_write(0, 0x4e);
		}
	}
	mac_swim_write(6, 0x18);
	for (unsigned s = 0; s < 18; ++s) {
		CHECK_EQ(floppy_data[1][s * 512u], s + 1u);
		CHECK_EQ(floppy_data[1][s * 512u + 511u], s + 1u);
	}
	CHECK_EQ(floppy_data[1][18u * 512u], 0);
}

static void test_floppy_eject(void) {
	boot_floppy(1600);
	floppy.write = NULL;
	iwm_on();
	CHECK(!iwm_sense(9)); // locked
	floppy.write = floppy_write;
	iwm_command(7);
	CHECK(mac_floppy_ejected() && iwm_sense(8));
	mac_reset();
	CHECK(mac_floppy_ejected());
	put_in(1, 1600);
	iwm_on();
	CHECK(!mac_floppy_ejected() && !iwm_sense(8) && iwm_sense(3)); // another disk
	iwm_command(12);
	CHECK(!iwm_sense(3));
}

// ---- the modem port

static uint8_t line_in[600], line_out[600];
static unsigned line_in_n, line_in_at, line_out_n, line_out_room, line_baud;
static bool line_dcd, line_dtr;

static bool line_get(uint8_t *c) {
	if (line_in_at == line_in_n) {
		return false;
	}
	*c = line_in[line_in_at++];
	return true;
}

static bool line_put(uint8_t c) {
	if (line_out_n == line_out_room) {
		return false;
	}
	line_out[line_out_n++] = c;
	return true;
}

static bool line_carrier(void) {
	return line_dcd;
}

static void line_set_dtr(bool on) {
	line_dtr = on;
}

static void line_set(unsigned baud, unsigned data_bits, char parity, unsigned stop_bits) {
	CHECK(data_bits == 8 && parity == 'N' && stop_bits == 1);
	line_baud = baud;
}

static void scc(unsigned reg, uint8_t v) {
	mac_scc_write(false, true, (uint8_t)reg);
	mac_scc_write(false, true, v);
}

static uint8_t scc_status(bool channel_a, unsigned reg) {
	mac_scc_write(false, channel_a, (uint8_t)reg);
	return mac_scc_read(false, channel_a);
}

// Bytes both ways by interrupts, the vector told by port B, the rate, DTR and DCD.
static void test_serial(void) {
	static const mac_serial_t serial = {line_get, line_put, line_carrier, line_set_dtr, line_set};
	mac_host_defaults();
	mac_host.serial = &serial;
	line_in_n = line_in_at = line_out_n = line_out_room = line_baud = 0;
	line_dcd = line_dtr = false;
	boot(spin, 3);
	handler(4, 0x1100, 0);
	scc(9, 0x80);
	scc(4, 0x44); // x16, 1 stop bit
	scc(3, 0xc1);
	scc(5, 0xea); // 8 bits, DTR, RTS, on
	scc(11, 0x50);
	scc(12, 10); // 9600
	scc(13, 0);
	scc(14, 1);
	scc(15, 0x08);
	mac_host_run(3);
	CHECK_EQ(line_baud, 9600);
	CHECK(line_dtr);
	CHECK_EQ(scc_status(true, 0) & 0x2d, 0x24); // room, CTS; no byte, no DCD

	// 300 bytes come, more than the port keeps: none is lost.
	for (unsigned i = 0; i < 300; ++i) {
		line_in[i] = (uint8_t)(i * 3u);
	}
	line_in_n = 300;
	scc(1, 0x13);
	scc(9, 0x08);
	mac_host_run(3);
	CHECK_EQ(scc_status(true, 3), 0x20);
	CHECK_EQ(scc_status(false, 2) & 0x0e, 0x0c); // A's byte
	for (unsigned i = 0; i < 300; ++i) {
		if (!(scc_status(true, 0) & 1u)) {
			mac_host_run(2);
		}
		CHECK_EQ(mac_scc_read(true, true), (uint8_t)(i * 3u));
	}
	CHECK(!(scc_status(true, 0) & 1u));
	CHECK_EQ(scc_status(true, 3), 0);

	// However fast the line is, they come at the rate set: about one a ms.
	line_in_at = 0;
	mac_host_run(50);
	CHECK(line_in_at >= 45 && line_in_at <= 60);
	line_in_at = line_in_n;
	while (scc_status(true, 0) & 1u) {
		mac_scc_read(true, true);
	}

	// The line takes nothing at first, then all of it.
	unsigned sent = 0;
	while (scc_status(true, 0) & 4u && sent < 300) {
		mac_scc_write(true, true, (uint8_t)(sent++ * 5u));
	}
	CHECK(sent > 1 && sent < 300);
	CHECK(!(scc_status(true, 1) & 1u));
	CHECK_EQ(scc_status(true, 3), 0);
	line_out_room = sizeof line_out;
	mac_host_run(3);
	CHECK_EQ(line_out_n, sent);
	CHECK(line_out[1] == 5 && line_out[sent - 1] == (uint8_t)((sent - 1) * 5u));
	CHECK_EQ(scc_status(true, 3), 0x10); // room again
	CHECK_EQ(scc_status(false, 2) & 0x0e, 0x08);
	mac_scc_write(false, true, 0x28);
	CHECK_EQ(scc_status(true, 3), 0);

	line_dcd = true;
	mac_host_run(3);
	CHECK_EQ(scc_status(true, 3), 0x08);
	CHECK(scc_status(true, 0) & 8u);
	mac_scc_write(false, true, 0x10);
	CHECK_EQ(scc_status(true, 3), 0);
	scc(5, 0x6a);
	mac_host_run(3);
	CHECK(!line_dtr);

	// Loopback stays inside.
	scc(14, 0x11);
	mac_scc_write(true, true, 0x5a);
	CHECK_EQ(mac_scc_read(true, true), 0x5a);
	mac_host_run(3);
	CHECK_EQ(line_out_n, sent);
	mac_host.serial = NULL;
}

// Half the FIFO at one level and half at another: how long each is heard, in the
// speaker's samples; the last one stays.
#define HALF_HEARD (512u * 44930u / SPEAKER_SAMPLE_NS)
static speaker_t speaker;
static unsigned heard_high, heard_low;

static void write_two_levels(void) {
	speaker_init(&speaker);
	mac_set_sound(&speaker);
	mac_run(1); // to the machine's time
	speaker.tail = speaker.head;
	heard_high = heard_low = 0;
	for (unsigned i = 0; i < 1024; ++i) {
		poke(0xf14000 + i % 4u, i < 512 ? 0xc0 : 0x40);
	}
}

static void hear(void) {
	for (; speaker.tail != speaker.head; ++speaker.tail) {
		const int16_t v = speaker.ring[speaker.tail % SPEAKER_RING];
		heard_high += v == 0x4000;
		heard_low += v == -0x4000;
	}
}

static void test_sound(void) {
	boot_spin();
	CHECK_EQ(peek(0xf14800), 0xe8);
	poke(0xf14806, 0xe0);
	write_two_levels();
	CHECK_EQ(peek(0xf14804) & 1, 0); // more than half full
	for (unsigned ms = 0; ms < 20; ++ms) {
		mac_host_run(1);
		hear();
	}
	CHECK_EQ(peek(0xf14804) & 3, 0);
	CHECK(!(peek(0xf26003) & 0x10));
	for (unsigned ms = 20; ms < 40; ++ms) {
		mac_host_run(1);
		hear();
	}
	CHECK_EQ(peek(0xf14804) & 3, 1);
	CHECK(peek(0xf26003) & 0x10);
	CHECK(heard_high >= HALF_HEARD - 1 && heard_high <= HALF_HEARD);
	const unsigned low = heard_low;
	for (unsigned ms = 0; ms < 40; ++ms) {
		mac_host_run(1);
		hear();
	}
	CHECK_EQ(peek(0xf14804) & 3, 3);
	CHECK_EQ(heard_low - low, 1280); // 40 ms: not a sample left out
	// A reset is silence.
	mac_reset();
	mac_host_run(1);
	hear();
	heard_low = 0;
	mac_host_run(5);
	hear();
	CHECK_EQ(heard_low, 0);
	mac_set_sound(NULL);
}

// The volume register's upper three bits, as Mac OS's slider and Mute write them.
static void test_sound_volume(void) {
	static const struct {
		uint8_t reg;
		int16_t level;
	} volumes[] = {{0xe0, 0x4000}, {0x60, 0x4000 * 3 / 7}, {0x20, 0x4000 / 7}, {0x00, 0}};
	for (unsigned i = 0; i < 4; ++i) {
		boot_spin();
		poke(0xf14806, volumes[i].reg);
		write_two_levels();
		mac_host_run(5);
		CHECK_EQ(speaker.ring[(speaker.head - 1) % SPEAKER_RING], volumes[i].level);
	}
	mac_set_sound(NULL);
}

// The Mac runs only now and then (a slow disk): what was due is all played.
static uint64_t late_us;

static uint64_t late_clock(void) {
	return late_us++;
}

static void test_sound_late(void) {
	mac_host_defaults();
	mac_host.khz = 0;
	mac_host.clock_us = late_clock;
	boot(spin, 3);
	poke(0xf14806, 0xe0);
	write_two_levels();
	const uint32_t dropped = speaker.dropped;
	for (unsigned i = 0; i < 6; ++i) {
		late_us += 12000;
		mac_run(100);
		hear();
	}
	CHECK_EQ(speaker.dropped, dropped);
	CHECK(heard_high >= HALF_HEARD - 1 && heard_high <= HALF_HEARD);
	CHECK(heard_low > HALF_HEARD);
	mac_set_sound(NULL);
}

// As on a board: the machine's time is the clock's.
static void test_free_running(void) {
	mac_host_defaults();
	mac_host_free_running(3);
	boot(spin, 3);
	handler(1, 0xf01a00, 0x02);
	poke(0xf01c00, 0x82);
	mac_host_run(1000);
	CHECK(get32(RAM + 0x2004) >= 59 && get32(RAM + 0x2004) <= 61);
	CHECK(mac_instructions() > 2900000 && mac_instructions() < 3100000);
}

// ---- LocalTalk on the printer port

static uint8_t lt_in[4][MAC_LLAP_MAX], lt_out[MAC_LLAP_MAX];
static unsigned lt_in_n[4], lt_in_at, lt_in_count, lt_out_n, lt_sent_count;

static void lt_link_send(const uint8_t *frame, unsigned n) {
	memcpy(lt_out, frame, n);
	lt_out_n = n;
	++lt_sent_count;
}

static unsigned lt_link_get(uint8_t *frame) {
	if (lt_in_at == lt_in_count) {
		return 0;
	}
	memcpy(frame, lt_in[lt_in_at], lt_in_n[lt_in_at]);
	return lt_in_n[lt_in_at++];
}

static void lt_arrives(const uint8_t *frame, unsigned n) {
	memcpy(lt_in[lt_in_count], frame, n);
	lt_in_n[lt_in_count++] = n;
}

static void sccb(unsigned reg, uint8_t v) {
	mac_scc_write(false, false, (uint8_t)reg);
	mac_scc_write(false, false, v);
}

// A frame as Apple's driver sends it, to when it listens again.
static void driver_sends(const uint8_t *frame, unsigned n) {
	sccb(5, 0x6b);
	sccb(3, 0xd0);
	mac_scc_write(false, false, 0x80);
	for (unsigned i = 0; i < n; ++i) {
		CHECK(scc_status(false, 0) & 4u);
		mac_scc_write(true, false, frame[i]);
	}
	mac_scc_write(false, false, 0xc0);
	unsigned looks = 0;
	while (!(scc_status(false, 0) & 0x40u) && looks < 10) {
		++looks;
	}
	CHECK(looks && looks < 10); // its end shows, but not at once
	sccb(5, 0x60);
	sccb(3, 0xc0);
	mac_scc_read(true, false);
	mac_scc_write(false, false, 0x30);
	sccb(3, 0xdd);
}

// What the driver reads of a frame, 0: nothing came.
static unsigned driver_reads(uint8_t *frame) {
	unsigned n = 0;
	while (scc_status(false, 0) & 1u && n < MAC_LLAP_MAX + 2) {
		const bool last = scc_status(false, 1) & 0x80u;
		frame[n++] = mac_scc_read(true, false);
		if (last) {
			CHECK(n > 2);
			CHECK(!(scc_status(false, 0) & 1u));
			mac_scc_write(false, false, 0x30);
			return n - 2; // its check bytes
		}
	}
	CHECK_EQ(n, 0);
	return 0;
}

static void test_localtalk(void) {
	static const mac_localtalk_t link = {lt_link_send, lt_link_get};
	mac_host_defaults();
	mac_host.localtalk = &link;
	lt_in_at = lt_in_count = lt_out_n = lt_sent_count = 0;
	boot(spin, 3);
	handler(4, 0x1100, 0);
	sccb(9, 0x40);
	sccb(4, 0x20); // SDLC
	sccb(6, 5);
	sccb(3, 0xdd); // on, frames to node 5 or all
	sccb(1, 0x09); // an interrupt at the first byte
	sccb(9, 0x0a);
	uint8_t got[MAC_LLAP_MAX + 2];

	// Is 5 taken? Asked over and over: passed on once in a while.
	static const uint8_t enq[3] = {5, 5, 0x81};
	driver_sends(enq, 3);
	driver_sends(enq, 3);
	CHECK_EQ(lt_sent_count, 1);
	CHECK(lt_out_n == 3 && memcmp(lt_out, enq, 3) == 0);
	CHECK_EQ(driver_reads(got), 0);
	// Its owner answers late: the next time there is an answer at once.
	static const uint8_t ack[3] = {5, 5, 0x82};
	lt_arrives(ack, 3);
	mac_host_run(5);
	CHECK_EQ(driver_reads(got), 0);
	driver_sends(enq, 3);
	CHECK_EQ(driver_reads(got), 3);
	CHECK(memcmp(got, ack, 3) == 0);
	CHECK_EQ(lt_sent_count, 1);

	// Data to a node: its RTS gets a CTS here. To all: none.
	sccb(6, 6);
	static const uint8_t rts[3] = {9, 6, 0x84}, cts[3] = {6, 9, 0x85}, rts_all[3] = {0xff, 6, 0x84};
	driver_sends(rts, 3);
	CHECK_EQ(driver_reads(got), 3);
	CHECK(memcmp(got, cts, 3) == 0);
	uint8_t frame[MAC_LLAP_MAX] = {9, 6, 1};
	for (unsigned i = 3; i < sizeof frame; ++i) {
		frame[i] = (uint8_t)(i * 7u);
	}
	driver_sends(frame, sizeof frame);
	CHECK_EQ(lt_sent_count, 2);
	CHECK(lt_out_n == sizeof frame && memcmp(lt_out, frame, sizeof frame) == 0);
	mac_host_run(5);
	driver_sends(rts_all, 3);
	CHECK_EQ(driver_reads(got), 0);
	CHECK_EQ(lt_sent_count, 2);

	// Frames come: another node's is not ours, one a time, with its interrupt.
	lt_arrives(frame, 20);
	frame[0] = 6;
	lt_arrives(frame, sizeof frame);
	frame[0] = 0xff;
	lt_arrives(frame, 30);
	mac_host_run(5);
	CHECK_EQ(scc_status(true, 3), 0x04);
	CHECK_EQ(scc_status(false, 2) & 0x0e, 0x04); // B's byte
	// The driver is off for a moment before it has read any: it comes again.
	sccb(3, 0xc0);
	CHECK(!(scc_status(false, 0) & 1u));
	sccb(3, 0xdd);
	CHECK_EQ(driver_reads(got), sizeof frame);
	CHECK(got[0] == 6 && memcmp(got + 1, frame + 1, sizeof frame - 1) == 0);
	CHECK_EQ(scc_status(true, 3), 0);
	mac_host_run(5);
	CHECK_EQ(driver_reads(got), 30);
	CHECK_EQ(got[0], 0xff);
	mac_host.localtalk = NULL;
}

int main(void) {
	RUN(test_overlay);
	RUN(test_ram_config);
	RUN(test_bus_error);
	RUN(test_no_fpu);
	RUN(test_interrupts);
	RUN(test_timers);
	RUN(test_picture);
	RUN(test_egret);
	RUN(test_adb);
	RUN(test_egret_collision);
	RUN(test_scsi_disk);
	RUN(test_scsi_apple);
	RUN(test_scsi_cd);
	RUN(test_floppy_gcr);
	RUN(test_floppy_mfm);
	RUN(test_floppy_eject);
	RUN(test_serial);
	RUN(test_localtalk);
	RUN(test_sound);
	RUN(test_sound_volume);
	RUN(test_sound_late);
	RUN(test_free_running);
	return tests_done();
}
