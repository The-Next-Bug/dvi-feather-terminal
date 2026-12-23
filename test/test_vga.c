// The guest's VGA (lib/tiny386/vga.c, bd adn.11): its registers and the
// four planes as the CPU reaches them, checked against the VGA's
// documented behavior (IBM's VGA Technical Reference: the sequencer's map
// mask and memory mode, the graphics controller's write modes 0-3,
// set/reset, rotate and function, bit mask, read modes 0-1, memory map;
// the DAC; the attribute controller's flip-flop; the CRTC's protection).
// The planes are interleaved: address a's byte of plane p at ram[a * 4 + p].

#include <string.h>

#include "test.h"
#include "vga.h"

#define VRAM (160u * 1024u)

static VGAState vga;
static uint8_t ram[VRAM];
static uint32_t uticks;

uint32_t get_uticks(void);
uint32_t get_uticks(void) {
	return uticks;
}

static void seq(unsigned i, unsigned v) {
	vga_ioport_write(&vga, 0x3c4, i);
	vga_ioport_write(&vga, 0x3c5, v);
}

static void gc(unsigned i, unsigned v) {
	vga_ioport_write(&vga, 0x3ce, i);
	vga_ioport_write(&vga, 0x3cf, v);
}

static void planes(uint32_t a, uint8_t p0, uint8_t p1, uint8_t p2, uint8_t p3) {
	memcpy(&ram[a * 4], (uint8_t[4]){p0, p1, p2, p3}, 4);
}

static bool planes_are(uint32_t a, uint8_t p0, uint8_t p1, uint8_t p2, uint8_t p3) {
	return ram[a * 4] == p0 && ram[a * 4 + 1] == p1 && ram[a * 4 + 2] == p2 && ram[a * 4 + 3] == p3;
}

// Mode 12h's memory set-up (640x480x16): planar, A0000h for 64 KB, all
// planes written, write mode 0 with nothing applied.
static void planar(void) {
	vga_init(&vga, ram, VRAM);
	memset(ram, 0, sizeof ram);
	seq(2, 0x0f);    // map mask: all planes
	seq(4, 0x06);    // memory mode: extended memory, no odd/even, no chain 4
	gc(0, 0x00);     // set/reset value
	gc(1, 0x00);     // set/reset enable
	gc(3, 0x00);     // no rotate, function replace
	gc(4, 0x00);     // read plane 0
	gc(5, 0x00);     // write mode 0, read mode 0, no odd/even
	gc(6, 0x05);     // graphics, A0000h 64 KB
	gc(7, 0x0f);     // color don't care: all count
	gc(8, 0xff);     // bit mask: all from the CPU
}

static void test_text_odd_even(void) {
	vga_init(&vga, ram, VRAM);
	memset(ram, 0, sizeof ram);
	// Mode 3 as vga_init leaves it: B8000h, odd/even: characters in plane
	// 0, attributes in plane 1. A VGA keeps cell n at offset 2n of both
	// planes (address bit 0 picks the plane); QEMU's layout, which vga.c
	// has, packs it at address n, as the CRTC's word mode reads it. Only a
	// program that reads text back through the planes sees the difference.
	vga_mem_write(&vga, 0xb8000, 'A');
	vga_mem_write(&vga, 0xb8001, 0x1f);
	vga_mem_write(&vga, 0xb8002, 'B');
	vga_mem_write(&vga, 0xb8003, 0x2e);
	CHECK(planes_are(0, 'A', 0x1f, 0, 0));
	CHECK(planes_are(1, 'B', 0x2e, 0, 0));
	CHECK_EQ(vga_mem_read(&vga, 0xb8002), 'B');
	CHECK_EQ(vga_mem_read(&vga, 0xb8003), 0x2e);
	// The color modes' window is B8000h: A0000h and B0000h are not it.
	vga_mem_write(&vga, 0xa0000, 0x55);
	vga_mem_write(&vga, 0xb0000, 0x55);
	CHECK(planes_are(0, 'A', 0x1f, 0, 0));
	CHECK_EQ(vga_mem_read(&vga, 0xa0000), 0xff);
}

// The CGA modes' memory (bd adn.11), the registers as the VGA BIOS sets
// them: 04h and 05h odd/even, even bytes in plane 0 and odd ones in plane
// 1, packed as in text (see above), so the odd lines' bank (offset 2000h)
// is at address 1000h; 06h all in plane 0, a byte an address.
static void test_cga_memory(void) {
	vga_init(&vga, ram, VRAM);
	memset(ram, 0, sizeof ram);
	seq(2, 0x03);
	seq(4, 0x02);
	gc(5, 0x30);
	gc(6, 0x0f);
	vga_mem_write(&vga, 0xb8000, 0x1b);
	vga_mem_write(&vga, 0xb8001, 0xe4);
	vga_mem_write(&vga, 0xba000, 0x55);
	vga_mem_write16(&vga, 0xbbffe, 0xaa99);
	CHECK(planes_are(0, 0x1b, 0xe4, 0, 0));
	CHECK(planes_are(0x1000, 0x55, 0, 0, 0));
	CHECK(planes_are(0x1fff, 0x99, 0xaa, 0, 0));
	CHECK_EQ(vga_mem_read(&vga, 0xb8001), 0xe4);
	CHECK_EQ(vga_mem_read(&vga, 0xba000), 0x55);
	memset(ram, 0, sizeof ram);
	seq(2, 0x01);
	seq(4, 0x06);
	gc(5, 0x00);
	gc(6, 0x0d);
	vga_mem_write(&vga, 0xb8001, 0xe4);
	vga_mem_write(&vga, 0xba000, 0x55);
	CHECK(planes_are(1, 0xe4, 0, 0, 0));
	CHECK(planes_are(0x2000, 0x55, 0, 0, 0));
	CHECK_EQ(vga_mem_read(&vga, 0xba000), 0x55);
}

static void test_font_plane(void) {
	vga_init(&vga, ram, VRAM);
	memset(ram, 0, sizeof ram);
	// How a VGA BIOS loads a font: plane 2 alone, sequential, A0000h.
	seq(2, 0x04);
	seq(4, 0x07);
	gc(4, 0x02);
	gc(5, 0x00);
	gc(6, 0x04);
	vga_mem_write(&vga, 0xa0000 + 'A' * 32 + 3, 0x7e);
	CHECK_EQ(ram[('A' * 32 + 3) * 4 + 2], 0x7e);
	CHECK_EQ(ram[('A' * 32 + 3) * 4], 0);
	CHECK_EQ(vga_mem_read(&vga, 0xa0000 + 'A' * 32 + 3), 0x7e);
}

static void test_chain4(void) {
	vga_init(&vga, ram, VRAM);
	memset(ram, 0, sizeof ram);
	// Mode 13h: chain 4, A0000h 64 KB: each byte of the window a pixel,
	// in plane (address & 3).
	seq(2, 0x0f);
	seq(4, 0x0e);
	gc(5, 0x40);
	gc(6, 0x05);
	vga_mem_write(&vga, 0xa0005, 0x77);
	CHECK_EQ(ram[5], 0x77);
	CHECK_EQ(vga_mem_read(&vga, 0xa0005), 0x77);
	vga_mem_write16(&vga, 0xa0100, 0x1234);
	CHECK_EQ(ram[0x100], 0x34);
	CHECK_EQ(ram[0x101], 0x12);
	vga_mem_write32(&vga, 0xa0200, 0xdeadbeef);
	CHECK_EQ(vga_mem_read(&vga, 0xa0203), 0xde);
	// The map mask still picks the planes: plane 1 off.
	seq(2, 0x0d);
	vga_mem_write(&vga, 0xa0009, 0x99);
	vga_mem_write(&vga, 0xa0008, 0x88);
	CHECK_EQ(ram[9], 0);
	CHECK_EQ(ram[8], 0x88);
}

static void test_write_mode0(void) {
	planar();
	vga_mem_write(&vga, 0xa0000, 0xaa);
	CHECK(planes_are(0, 0xaa, 0xaa, 0xaa, 0xaa));
	// Map mask: planes 0 and 2.
	seq(2, 0x05);
	vga_mem_write(&vga, 0xa0000, 0x55);
	CHECK(planes_are(0, 0x55, 0xaa, 0x55, 0xaa));
	seq(2, 0x0f);
	// Set/reset: enabled planes take the value's bit in every pixel.
	gc(0, 0x03);
	gc(1, 0x0f);
	vga_mem_write(&vga, 0xa0001, 0x12);
	CHECK(planes_are(1, 0xff, 0xff, 0x00, 0x00));
	// Enabled for plane 3 only: the others take the CPU's byte.
	gc(0, 0x08);
	gc(1, 0x08);
	vga_mem_write(&vga, 0xa0002, 0x3c);
	CHECK(planes_are(2, 0x3c, 0x3c, 0x3c, 0xff));
	gc(1, 0x00);
	// Rotate right by 4 before anything else.
	gc(3, 0x04);
	vga_mem_write(&vga, 0xa0003, 0x0f);
	CHECK(planes_are(3, 0xf0, 0xf0, 0xf0, 0xf0));
}

static void test_bit_mask_latch(void) {
	planar();
	planes(10, 0x11, 0x22, 0x44, 0x88);
	// A read loads the latches; the bit mask's 0 bits write them back.
	(void)vga_mem_read(&vga, 0xa000a);
	gc(8, 0x0f);
	vga_mem_write(&vga, 0xa000a, 0xff);
	CHECK(planes_are(10, 0x1f, 0x2f, 0x4f, 0x8f));
	// The functions combine the CPU's byte with the latches: AND, OR, XOR.
	gc(8, 0xff);
	planes(11, 0xf0, 0xf0, 0xf0, 0xf0);
	(void)vga_mem_read(&vga, 0xa000b);
	gc(3, 0x08); // AND
	vga_mem_write(&vga, 0xa000b, 0x3c);
	CHECK(planes_are(11, 0x30, 0x30, 0x30, 0x30));
	planes(11, 0xf0, 0xf0, 0xf0, 0xf0);
	(void)vga_mem_read(&vga, 0xa000b);
	gc(3, 0x10); // OR
	vga_mem_write(&vga, 0xa000b, 0x3c);
	CHECK(planes_are(11, 0xfc, 0xfc, 0xfc, 0xfc));
	planes(11, 0xf0, 0xf0, 0xf0, 0xf0);
	(void)vga_mem_read(&vga, 0xa000b);
	gc(3, 0x18); // XOR
	vga_mem_write(&vga, 0xa000b, 0x3c);
	CHECK(planes_are(11, 0xcc, 0xcc, 0xcc, 0xcc));
}

static void test_write_mode1(void) {
	planar();
	planes(20, 0x12, 0x34, 0x56, 0x78);
	// Write mode 1 copies the latches whole: a screen-to-screen move.
	(void)vga_mem_read(&vga, 0xa0014);
	gc(5, 0x01);
	gc(8, 0x00); // the bit mask does not apply
	vga_mem_write(&vga, 0xa0015, 0x00);
	CHECK(planes_are(21, 0x12, 0x34, 0x56, 0x78));
	// The map mask does.
	seq(2, 0x03);
	vga_mem_write(&vga, 0xa0016, 0x00);
	CHECK(planes_are(22, 0x12, 0x34, 0x00, 0x00));
}

static void test_write_mode2(void) {
	planar();
	planes(30, 0xff, 0xff, 0xff, 0xff);
	// Write mode 2: the CPU's low nibble is a color for every pixel the
	// bit mask lets through.
	gc(5, 0x02);
	vga_mem_write(&vga, 0xa001e, 0x05);
	CHECK(planes_are(30, 0xff, 0x00, 0xff, 0x00));
	(void)vga_mem_read(&vga, 0xa001e);
	gc(8, 0x80); // one pixel, the leftmost
	vga_mem_write(&vga, 0xa001e, 0x0a);
	CHECK(planes_are(30, 0x7f, 0x80, 0x7f, 0x80));
}

static void test_write_mode3(void) {
	planar();
	planes(40, 0x00, 0x00, 0x00, 0x00);
	// Write mode 3: the set/reset value is the color, the CPU's byte
	// (rotated) ANDed with the bit mask says which pixels.
	gc(5, 0x03);
	gc(0, 0x09);
	(void)vga_mem_read(&vga, 0xa0028);
	vga_mem_write(&vga, 0xa0028, 0xf0);
	CHECK(planes_are(40, 0xf0, 0x00, 0x00, 0xf0));
	gc(8, 0x30);
	planes(41, 0x00, 0x00, 0x00, 0x00);
	(void)vga_mem_read(&vga, 0xa0029);
	vga_mem_write(&vga, 0xa0029, 0xf0);
	CHECK(planes_are(41, 0x30, 0x00, 0x00, 0x30));
}

static void test_read_modes(void) {
	planar();
	planes(50, 0x0f, 0x33, 0x55, 0xff);
	// Read mode 0: the plane the read map select names.
	for (unsigned p = 0; p < 4; ++p) {
		gc(4, p);
		CHECK_EQ(vga_mem_read(&vga, 0xa0032), ram[50 * 4 + p]);
	}
	// Read mode 1: a 1 for each pixel of the compare color, over the
	// planes color don't care counts; pixel x's color bit p is plane p's
	// bit 7 - x.
	gc(5, 0x08);
	uint8_t want = 0;
	unsigned compare = 0x0d;
	for (unsigned x = 0; x < 8; ++x) {
		unsigned color = 0;
		for (unsigned p = 0; p < 4; ++p) {
			color |= (unsigned)((ram[50 * 4 + p] >> (7 - x)) & 1) << p;
		}
		if (color == compare) {
			want |= (uint8_t)(0x80 >> x);
		}
	}
	gc(2, compare);
	CHECK_EQ(vga_mem_read(&vga, 0xa0032), want);
	// Planes 1 and 3 not counted: only bits 0 and 2 compared.
	gc(7, 0x05);
	want = 0;
	for (unsigned x = 0; x < 8; ++x) {
		unsigned b0 = (ram[50 * 4] >> (7 - x)) & 1, b2 = (ram[50 * 4 + 2] >> (7 - x)) & 1;
		if (b0 == (compare & 1) && b2 == ((compare >> 2) & 1)) {
			want |= (uint8_t)(0x80 >> x);
		}
	}
	CHECK_EQ(vga_mem_read(&vga, 0xa0032), want);
}

static void test_memory_maps(void) {
	planar();
	// Map 0: A0000h for 128 KB; map 2: B0000h 32 KB; map 3: B8000h 32 KB.
	gc(6, 0x01);
	vga_mem_write(&vga, 0xa9007, 0x11);
	CHECK(planes_are(0x9007, 0x11, 0x11, 0x11, 0x11));
	// Past the planes we hold (VRAM / 4 addresses): dropped, read as FFh.
	vga_mem_write(&vga, 0xb0007, 0x11);
	CHECK_EQ(vga_mem_read(&vga, 0xb0007), 0xff);
	gc(6, 0x09);
	vga_mem_write(&vga, 0xb0008, 0x22);
	CHECK(planes_are(8, 0x22, 0x22, 0x22, 0x22));
	vga_mem_write(&vga, 0xa0009, 0x33);
	CHECK(planes_are(9, 0, 0, 0, 0));
	gc(6, 0x0d);
	vga_mem_write(&vga, 0xb8009, 0x44);
	CHECK(planes_are(9, 0x44, 0x44, 0x44, 0x44));
	// Misc output bit 1 off: the CPU reaches no video memory.
	vga_ioport_write(&vga, 0x3c2, 0x65);
	vga_mem_write(&vga, 0xb800a, 0x55);
	CHECK(planes_are(10, 0, 0, 0, 0));
	CHECK_EQ(vga_mem_read(&vga, 0xb8009), 0xff);
}

static void test_dac(void) {
	vga_init(&vga, ram, VRAM);
	// Three writes a color from the write index on, which then steps.
	vga_ioport_write(&vga, 0x3c8, 0x10);
	for (unsigned i = 0; i < 6; ++i) {
		vga_ioport_write(&vga, 0x3c9, 10 + i);
	}
	CHECK_EQ(vga_ioport_read(&vga, 0x3c8), 0x12);
	CHECK_EQ(vga.palette[0x10 * 3], 10);
	CHECK_EQ(vga.palette[0x11 * 3 + 2], 15);
	// Reads from the read index on, three a color.
	vga_ioport_write(&vga, 0x3c7, 0x11);
	CHECK_EQ(vga_ioport_read(&vga, 0x3c7), 3); // the DAC state: reading
	CHECK_EQ(vga_ioport_read(&vga, 0x3c9), 13);
	CHECK_EQ(vga_ioport_read(&vga, 0x3c9), 14);
	CHECK_EQ(vga_ioport_read(&vga, 0x3c9), 15);
	vga_ioport_write(&vga, 0x3c8, 0x00);
	CHECK_EQ(vga_ioport_read(&vga, 0x3c7), 0);
	vga_ioport_write(&vga, 0x3c6, 0x0f);
	CHECK_EQ(vga_ioport_read(&vga, 0x3c6), 0x0f);
}

static void test_attribute_flip_flop(void) {
	vga_init(&vga, ram, VRAM);
	// Reading input status 1 sets the flip-flop to index; then index,
	// data, index, data.
	(void)vga_ioport_read(&vga, 0x3da);
	vga_ioport_write(&vga, 0x3c0, 0x05);
	vga_ioport_write(&vga, 0x3c0, 0x2a);
	CHECK_EQ(vga.ar[5], 0x2a);
	vga_ioport_write(&vga, 0x3c0, 0x06);
	vga_ioport_write(&vga, 0x3c0, 0x3f);
	CHECK_EQ(vga.ar[6], 0x3f);
	// Halfway (index written), a read of 3DAh starts again at an index.
	vga_ioport_write(&vga, 0x3c0, 0x07);
	(void)vga_ioport_read(&vga, 0x3da);
	vga_ioport_write(&vga, 0x3c0, 0x08);
	vga_ioport_write(&vga, 0x3c0, 0x15);
	CHECK_EQ(vga.ar[8], 0x15);
	// Bit 5 of the index (palette address source) set: the screen shows.
	vga_ioport_write(&vga, 0x3c0, 0x20);
	CHECK_EQ(vga_ioport_read(&vga, 0x3c0), 0x20);
	CHECK_EQ(vga_ioport_read(&vga, 0x3c1), vga.ar[0]);
}

static void test_crtc(void) {
	vga_init(&vga, ram, VRAM);
	// Mode 3 is a color mode: the CRTC at 3D4h/3D5h, not 3B4h/3B5h.
	vga_ioport_write(&vga, 0x3d4, 0x0e);
	vga_ioport_write(&vga, 0x3d5, 0x01);
	vga_ioport_write(&vga, 0x3d4, 0x0f);
	vga_ioport_write(&vga, 0x3d5, 0x23);
	CHECK_EQ(vga.cr[0x0e], 0x01);
	CHECK_EQ(vga.cr[0x0f], 0x23);
	vga_ioport_write(&vga, 0x3b4, 0x0e);
	vga_ioport_write(&vga, 0x3b5, 0x77);
	CHECK_EQ(vga.cr[0x0e], 0x01);
	CHECK_EQ(vga_ioport_read(&vga, 0x3b5), 0xff);
	// CR11 bit 7 protects CR0-CR7, except CR7's bit 4 (line compare 8).
	vga_ioport_write(&vga, 0x3d4, 0x11);
	vga_ioport_write(&vga, 0x3d5, vga.cr[0x11] | 0x80);
	uint8_t h = vga.cr[1], o = vga.cr[7];
	vga_ioport_write(&vga, 0x3d4, 0x01);
	vga_ioport_write(&vga, 0x3d5, 0x10);
	CHECK_EQ(vga.cr[1], h);
	vga_ioport_write(&vga, 0x3d4, 0x07);
	vga_ioport_write(&vga, 0x3d5, 0xff);
	CHECK_EQ(vga.cr[7], (uint8_t)((o & ~0x10) | 0x10));
	// The CRTC moves with misc output's I/O address select.
	vga_ioport_write(&vga, 0x3c2, 0x66);
	vga_ioport_write(&vga, 0x3b4, 0x0e);
	vga_ioport_write(&vga, 0x3b5, 0x09);
	CHECK_EQ(vga.cr[0x0e], 0x09);
	CHECK_EQ(vga_ioport_read(&vga, 0x3cc), 0x66);
}

static void test_retrace(void) {
	vga_init(&vga, ram, VRAM);
	// Status 1's bits 0 and 3 rise and fall with time, so programs that
	// wait for a retrace go on.
	bool seen_retrace = false, seen_active = false;
	for (unsigned t = 0; t < 100; ++t) {
		uticks += 500;
		(void)vga_step(&vga);
		uint8_t st = (uint8_t)vga_ioport_read(&vga, 0x3da);
		seen_retrace |= (st & 0x08) != 0;
		seen_active |= (st & 0x08) == 0;
	}
	CHECK(seen_retrace);
	CHECK(seen_active);
}

int main(void) {
	RUN(test_text_odd_even);
	RUN(test_cga_memory);
	RUN(test_font_plane);
	RUN(test_chain4);
	RUN(test_write_mode0);
	RUN(test_bit_mask_latch);
	RUN(test_write_mode1);
	RUN(test_write_mode2);
	RUN(test_write_mode3);
	RUN(test_read_modes);
	RUN(test_memory_maps);
	RUN(test_dac);
	RUN(test_attribute_flip_flop);
	RUN(test_crtc);
	RUN(test_retrace);
	return tests_done();
}
