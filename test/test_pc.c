// letni-pc's machine (src/pc, bd adn.2) with SeaBIOS (lib/seabios, built
// by src/pc/seabios/build.sh into PC_BIOS_DIR): its POST to the VGA BIOS's
// text and "no bootable device", and a hard disk image of any size, on a
// RAM card, whose boot sector prints through the BIOS and echoes a key.
// The machine around it is pc_host.c's.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pc.h"
#include "fm.h"
#include "pc_fat12.h"
#include "pc_host.h"
#include "pc_internal.h"
#include "speaker.h"
#include "test.h"

static void test_post(void) {
	pc_card((const uint8_t[512]){0}, 2048); // no boot signature
	pc_start(0);
	CHECK(pc_run_until("SeaBIOS", 5));
	CHECK(pc_run_until("No bootable device", 20));
}

// Prints its message through INT 10h, then echoes each key (INT 16h).
static const uint8_t echo[] = {
	0x31, 0xc0,             // xor ax, ax
	0x8e, 0xd8,             // mov ds, ax
	0x31, 0xdb,             // xor bx, bx
	0xbe, 0x1e, 0x7c,       // mov si, msg
	0xac,                   // next: lodsb
	0x08, 0xc0,             // or al, al
	0x74, 0x06,             // jz wait
	0xb4, 0x0e,             // mov ah, 0Eh
	0xcd, 0x10,             // int 10h
	0xeb, 0xf5,             // jmp next
	0x31, 0xc0,             // wait: xor ax, ax
	0xcd, 0x16,             // int 16h
	0xb4, 0x0e,             // mov ah, 0Eh
	0xcd, 0x10,             // int 10h
	0xeb, 0xf6,             // jmp wait
	'B', 'O', 'O', 'T', 'E', 'D', ' ', 'F', 'R', 'O', 'M', ' ', 'C', ':', ' ', 0, // msg
};

static void test_boot(void) {
	uint8_t mbr[512] = {0};
	memcpy(mbr, echo, sizeof echo);
	mbr[510] = 0x55;
	mbr[511] = 0xaa;
	pc_card(mbr, 6000); // 3 MB less a little: any size
	pc_start(0);
	CHECK(pc_run_until("BOOTED FROM C: ", 30));
	pc_press(0x1b); // X
	pc_press(0x1e); // 1
	CHECK(pc_run_until("BOOTED FROM C: x1", 2));
}

// The 8x8 font loaded (80 x 50), then a message on the last row.
static const uint8_t rows50[] = {
	0xb8, 0x12, 0x11,       // mov ax, 1112h: the 8x8 font, 50 rows
	0x31, 0xdb,             // xor bx, bx
	0xcd, 0x10,             // int 10h
	0xb4, 0x02,             // mov ah, 02h: the cursor to
	0xba, 0x00, 0x31,       // mov dx, 3100h: row 49, column 0
	0xcd, 0x10,             // int 10h
	0x31, 0xc0,             // xor ax, ax
	0x8e, 0xd8,             // mov ds, ax
	0xbe, 0x23, 0x7c,       // mov si, msg
	0xac,                   // next: lodsb
	0x08, 0xc0,             // or al, al
	0x74, 0x06,             // jz done
	0xb4, 0x0e,             // mov ah, 0Eh
	0xcd, 0x10,             // int 10h
	0xeb, 0xf5,             // jmp next
	0xf4,                   // done: hlt
	0xeb, 0xfd,             // jmp done
	'R', 'O', 'W', ' ', '5', '0', 0, // msg
};

// Lines of w x h that differ from the model, the cursor shown (at row 1,
// column 3) and an underline at scan line 7 (mode 03h's is out of the cell).
static unsigned picture_diffs(unsigned w, unsigned h, unsigned bottom) {
	gfx_vga_t *v = pc_video(w, h, bottom);
	gfx_vga_begin(v); // the address and the view of the next image
	gfx_vga_text_t *t = &v->text;
	t->cursor_hidden = false;
	t->cursor_row = 1;
	t->cursor_col = 3;
	t->cursor_top = 2;
	t->cursor_bottom = 5;
	t->underline_row = 7;
	return pc_text_diffs(t);
}

// Every character in every attribute, in mode (01h: 40 columns, 03h: 80).
static void fill_screen(uint8_t mode, uint16_t cells) {
	const uint8_t prog[] = {
		0xb8, mode, 0x00,       // mov ax, mode
		0xcd, 0x10,             // int 10h
		0xb8, 0x00, 0xb8,       // mov ax, B800h
		0x8e, 0xc0,             // mov es, ax
		0x31, 0xff,             // xor di, di
		0xb9, (uint8_t)cells, (uint8_t)(cells >> 8), // mov cx, cells
		0x31, 0xc0,             // xor ax, ax
		0xab,                   // next: stosw
		0xfe, 0xc0,             // inc al
		0x80, 0xc4, 0x07,       // add ah, 7
		0xe2, 0xf8,             // loop next
		0xf4,                   // done: hlt
		0xeb, 0xfd,             // jmp done
	};
	uint8_t mbr[512] = {0};
	memcpy(mbr, prog, sizeof prog);
	mbr[510] = 0x55;
	mbr[511] = 0xaa;
	pc_card(mbr, 6000);
	pc_start(0);
	pc_video(800, 600, 0);
	for (int i = 0; i < 300; ++i) {
		pc_run(10000);
		pc_now_us += 10000;
	}
}

// The text as core 1 draws it, straight from the planes: every character
// in every attribute at each output size, 80 columns (9-pixel cells where
// they fit, 8 in 640) and 40 (doubled).
static void test_planes_picture(void) {
	fill_screen(0x03, 2000);
	gfx_vga_text_t *t = &pc_video(720, 400, 0)->text;
	CHECK_EQ(t->rows, 25);
	CHECK_EQ(t->cols, 80);
	CHECK_EQ(t->char_h, 16);
	CHECK_EQ(t->cell_w, 9);
	CHECK(t->line_dup);
	CHECK(t->blink_attr);
	CHECK_EQ(picture_diffs(720, 400, 0), 0);
	CHECK_EQ(picture_diffs(640, 480, 20), 0);
	CHECK_EQ(picture_diffs(800, 600, 24), 0);
	CHECK_EQ(picture_diffs(1024, 600, 24), 0);
	CHECK_EQ(picture_diffs(720, 576, 23), 0);
	pc_video(720, 400, 0)->text.blink_hidden ^= 1; // the other blink phase
	CHECK_EQ(picture_diffs(720, 400, 0), 0);
	fill_screen(0x01, 1000);
	CHECK_EQ(pc_video(720, 400, 0)->text.place.xs, 2);
	CHECK_EQ(picture_diffs(720, 400, 0), 0);
	CHECK_EQ(picture_diffs(1024, 600, 24), 0);
	CHECK_EQ(picture_diffs(640, 480, 20), 0);
}

// What the loops of gfx_vga_text_line treat apart (bd adn.5.17): anything
// in the planes, a row over the end of the memory, two fonts, both blink
// phases or bright backgrounds, underlines, the cursor at the edges and
// between two cells, at each cell width and 80 or 40 columns.
static void test_text_cases(void) {
	static const uint16_t outputs[][2] = {{800, 600}, {640, 480}, {1024, 600}};
	static const uint32_t starts[] = {0, 0xffd7, 0xfff0}; // the last two: rows 0 or 1 wrap
	static const int16_t cursors[] = {-1, 0, 1, 38, 39, 79};
	for (uint8_t mode = 0x01; mode <= 0x03; mode += 2) {
		fill_screen(mode, 1000);
		uint32_t v = 0x2545f491;
		for (uint32_t i = 0; i < sizeof pc_vram; ++i) {
			v ^= v << 13;
			v ^= v >> 17;
			v ^= v << 5;
			pc_vram[i] = (uint8_t)v;
		}
		static uint8_t fonts[3][256 * 32];
		for (unsigned i = 0; i < sizeof fonts; ++i) {
			fonts[i / sizeof fonts[0]][i % sizeof fonts[0]] = pc_vram[i * 4 + 2];
		}
		for (unsigned i = 0; i < 36; ++i) {
			gfx_vga_text_t *t = &pc_video(outputs[i % 3][0], outputs[i % 3][1], 0)->text;
			t->mask = 0xffff;
			t->start = starts[i / 3 % 3];
			t->font_a = fonts[i & 1];
			t->font_b = fonts[i & 2 ? 2 : i & 1]; // above, below or the same
			t->blink_attr = i % 5 != 0;
			t->blink_hidden = i & 4;
			t->line_dup = i % 7 != 0;
			t->underline_row = i & 8 ? 14 : 0;
			t->cursor_hidden = false;
			t->cursor_row = i & 1;
			t->cursor_col = cursors[i % 6] < t->cols ? cursors[i % 6] : -1;
			t->cursor_top = 3;
			t->cursor_bottom = 14;
			CHECK_EQ(pc_line_diffs(t), 0);
		}
	}
}

// A byte of the fonts as a program loads it: plane 2 alone, addressed in
// sequence at A0000h (the VGA BIOS's INT 10h AH=11h does the same).
static const uint8_t load_fonts[] = {
	0xb8, 0x03, 0x00,       // mov ax, 0003h
	0xcd, 0x10,             // int 10h
	0xb8, 0x00, 0xb8,       // mov ax, B800h
	0x8e, 0xc0,             // mov es, ax
	0x31, 0xff,             // xor di, di
	0xb9, 0xd0, 0x07,       // mov cx, 2000
	0x31, 0xc0,             // xor ax, ax
	0xab,                   // cell: stosw
	0xfe, 0xc0,             // inc al
	0x80, 0xc4, 0x07,       // add ah, 7
	0xe2, 0xf8,             // loop cell
	0x31, 0xc0,             // xor ax, ax
	0xcd, 0x16,             // int 16h: a key
	0xba, 0xc4, 0x03,       // mov dx, 3C4h
	0xb8, 0x02, 0x04,       // mov ax, 0402h: plane 2
	0xef,                   // out dx, ax
	0xb8, 0x04, 0x07,       // mov ax, 0704h: in sequence
	0xef,                   // out dx, ax
	0xb2, 0xce,             // mov dl, CEh
	0xb8, 0x05, 0x00,       // mov ax, 0005h: no odd and even
	0xef,                   // out dx, ax
	0xb8, 0x06, 0x04,       // mov ax, 0406h: at A0000h
	0xef,                   // out dx, ax
	0xb8, 0x00, 0xa0,       // mov ax, A000h
	0x8e, 0xc0,             // mov es, ax
	0xbf, 0x00, 0x40,       // mov di, 4000h: slot 1
	0xb9, 0x00, 0x20,       // mov cx, 2000h
	0x89, 0xf8,             // row: mov ax, di
	0x30, 0xe0,             // xor al, ah
	0x34, 0x5a,             // xor al, 5Ah
	0xaa,                   // stosb
	0xe2, 0xf7,             // loop row
	0xb8, 0x05, 0x10,       // mov ax, 1005h: as mode 03h has them
	0xef,                   // out dx, ax
	0xb8, 0x06, 0x0e,       // mov ax, 0E06h
	0xef,                   // out dx, ax
	0xb2, 0xc4,             // mov dl, C4h
	0xb8, 0x02, 0x03,       // mov ax, 0302h
	0xef,                   // out dx, ax
	0xb8, 0x04, 0x02,       // mov ax, 0204h
	0xef,                   // out dx, ax
	0xb8, 0x03, 0x04,       // mov ax, 0403h: B from slot 1, A from 0
	0xef,                   // out dx, ax
	0x31, 0xc0,             // xor ax, ax
	0xcd, 0x16,             // int 16h
	0xb8, 0x03, 0x01,       // mov ax, 0103h: the two swapped
	0xef,                   // out dx, ax
	0x31, 0xc0,             // xor ax, ax
	0xcd, 0x16,             // int 16h
	0xb8, 0x03, 0x05,       // mov ax, 0503h: both slot 1
	0xef,                   // out dx, ax
	0x31, 0xc0,             // xor ax, ax
	0xcd, 0x16,             // int 16h
	0xb8, 0x13, 0x00,       // mov ax, 0013h: all planes written over
	0xcd, 0x10,             // int 10h
	0xb8, 0x03, 0x00,       // mov ax, 0003h: and the BIOS's font again
	0xcd, 0x10,             // int 10h
	0xf4,                   // done: hlt
	0xeb, 0xfd,             // jmp done
};

static void next_step(void) {
	pc_press(0x04); // A
	for (int i = 0; i < 100; ++i) {
		pc_run(10000);
		pc_now_us += 10000;
	}
}

// The copies of the fonts follow the guest's: a program's own, two at once,
// swapped, both the same, and after a graphics mode (bd adn.30.7).
static void test_fonts(void) {
	uint8_t mbr[512] = {0};
	memcpy(mbr, load_fonts, sizeof load_fonts);
	mbr[510] = 0x55;
	mbr[511] = 0xaa;
	pc_card(mbr, 6000);
	pc_start(0);
	gfx_vga_text_t *t = &pc_video(800, 600, 0)->text;
	for (int i = 0; i < 300; ++i) {
		pc_run(10000);
		pc_now_us += 10000;
	}
	CHECK(t->font_a == t->font_b);
	CHECK_EQ(pc_text_diffs(t), 0);
	next_step();
	CHECK_EQ(pc_font_address(false), 0);
	CHECK_EQ(pc_font_address(true), 0x4000); // bits 2, 3 and 5: attribute bit 3 set
	CHECK_EQ(t->font_b[5 * 32 + 3], 0xa3 ^ 0x40 ^ 0x5a);
	CHECK_EQ(pc_text_diffs(t), 0);
	const uint8_t *a = t->font_a, *b = t->font_b;
	next_step();
	CHECK(t->font_a == b && t->font_b == a); // nothing copied
	CHECK_EQ(pc_text_diffs(t), 0);
	next_step();
	CHECK(t->font_a == t->font_b);
	CHECK_EQ(pc_text_diffs(t), 0);
	next_step();
	CHECK_EQ(pc_font_address(true), 0);
	CHECK(t->font_a[0x41 * 32 + 7] != 0);
	CHECK_EQ(pc_text_diffs(t), 0);
}

static void test_rows50(void) {
	uint8_t mbr[512] = {0};
	memcpy(mbr, rows50, sizeof rows50);
	mbr[510] = 0x55;
	mbr[511] = 0xaa;
	pc_card(mbr, 6000);
	pc_start(0);
	gfx_vga_text_t *t = &pc_video(640, 480, 20)->text;
	CHECK(pc_run_until("ROW 50", 30));
	CHECK_EQ(pc_char(0, 49), 'R');
	for (int i = 0; i < 10; ++i) { // the picture follows at most 60 times a second
		pc_run(10000);
		pc_now_us += 10000;
	}
	// The VGA BIOS's 8x8 font in plane 2, as the picture shows it: 50 rows
	// of 8 lines, 80 columns of 8 pixels in 640 (the ninth column goes).
	CHECK_EQ(t->rows, 50);
	CHECK_EQ(t->char_h, 8);
	CHECK_EQ(t->cols * t->cell_w, 640);
	unsigned lit = 0;
	for (unsigned r = 0; r < 8; ++r) {
		lit += pc_vram[(pc_font_address(false) + 'R' * 32 + r) * 4 + 2] != 0;
	}
	CHECK(lit >= 5); // R's glyph, from the guest's font
	CHECK_EQ(picture_diffs(640, 480, 20), 0);
	CHECK_EQ(picture_diffs(1024, 768, 24), 0);
	t = &pc_video(1024, 768, 24)->text; // 9-pixel cells fit
	CHECK_EQ(t->cell_w, 9);
	CHECK_EQ(t->char_h, 8);
}

// Mode 07h, the MDA's 80 x 25 (its memory at B0000h, the CRTC at 3B4h),
// two palette registers set through the VGA BIOS (it once reset the
// attribute controller's flip-flop through 3DAh, which a VGA in monochrome
// mode does not answer: the second write went astray and blanked the
// screen; and it wrote the CRTC before moving it to 3B4h, leaving mode
// 03h's underline row), then a message on the first row.
static const uint8_t mode7[] = {
	0xb8, 0x07, 0x00,       // mov ax, 0007h
	0xcd, 0x10,             // int 10h
	0xb8, 0x00, 0x10,       // mov ax, 1000h: a palette register
	0xbb, 0x01, 0x08,       // mov bx, 0801h: 1 = 08h
	0xcd, 0x10,             // int 10h
	0xb8, 0x00, 0x10,       // mov ax, 1000h: and another (each leaves the
	0xbb, 0x02, 0x08,       // mov bx, 0802h: flip-flop the other way)
	0xcd, 0x10,             // int 10h
	0x31, 0xc0,             // xor ax, ax
	0x8e, 0xd8,             // mov ds, ax
	0xbe, 0x2a, 0x7c,       // mov si, msg
	0xac,                   // next: lodsb
	0x08, 0xc0,             // or al, al
	0x74, 0x06,             // jz done
	0xb4, 0x0e,             // mov ah, 0Eh
	0xcd, 0x10,             // int 10h
	0xeb, 0xf5,             // jmp next
	0xf4,                   // done: hlt
	0xeb, 0xfd,             // jmp done
	'M', 'D', 'A', 0,       // msg
};

static void test_mode7(void) {
	uint8_t mbr[512] = {0};
	memcpy(mbr, mode7, sizeof mode7);
	mbr[510] = 0x55;
	mbr[511] = 0xaa;
	pc_card(mbr, 6000);
	pc_start(0);
	gfx_vga_text_t *t = &pc_video(800, 600, 20)->text;
	CHECK(pc_run_until("MDA", 30));
	for (int i = 0; i < 10; ++i) { // the picture follows at most 60 times a second
		pc_run(10000);
		pc_now_us += 10000;
	}
	// Shown (not blanked): 25 rows of the VGA's 9x16 font, the message lit,
	// and underlines at the glyphs' last row.
	CHECK_EQ(t->rows, 25);
	CHECK_EQ(t->char_h, 16);
	unsigned at = pc_vram[(t->start & t->mask) * 4 + 1];
	CHECK(t->colors[at & 15] != t->colors[at >> 4 & 7]);
	CHECK_EQ(t->underline_row, 16); // CR14h 0Fh, mode 07h's (not 03h's 1Fh)
	CHECK_EQ(picture_diffs(800, 600, 20), 0);
	CHECK_EQ(picture_diffs(720, 400, 0), 0);
}

// A T in the top left corner, the cursor hidden on row 25, below the
// screen, and three bells (INT 10h AH=0Eh): the VGA BIOS once scrolled the
// screen up a line at each (bd adn.17: CheckIt, on Tab).
#define BELL_DONE 0xb7
static const uint8_t bells[] = {
	0xb8, 0x03, 0x00,       // mov ax, 0003h
	0xcd, 0x10,             // int 10h
	0xb8, 'T', 0x0e,        // mov ax, 0E54h
	0xcd, 0x10,             // int 10h
	0xb4, 0x02,             // mov ah, 02h: the cursor to
	0x31, 0xdb,             // xor bx, bx
	0xba, 0x00, 0x19,       // mov dx, 1900h: row 25, column 0
	0xcd, 0x10,             // int 10h
	0xb9, 0x03, 0x00,       // mov cx, 3
	0xb8, 0x07, 0x0e,       // next: mov ax, 0E07h: a bell
	0xcd, 0x10,             // int 10h
	0xe2, 0xf9,             // loop next
	0xb0, BELL_DONE,        // mov al, BELL_DONE
	0xe6, 0x80,             // out 80h, al
	0xf4,                   // done: hlt
	0xeb, 0xfd,             // jmp done
};

static void test_bell(void) {
	uint8_t mbr[512] = {0};
	memcpy(mbr, bells, sizeof bells);
	mbr[510] = 0x55;
	mbr[511] = 0xaa;
	pc_card(mbr, 6000);
	pc_start(0);
	for (int i = 0; i < 3000 && pc_post_code() != BELL_DONE; ++i) {
		pc_run(10000);
		if (pc_halted()) {
			pc_now_us += 500;
		}
	}
	CHECK_EQ(pc_post_code(), BELL_DONE);
	CHECK_EQ(pc_char(0, 0), 'T');
}

// ---- the CGA modes (bd adn.5.2, adn.11), set through the VGA BIOS

// A boot sector: mode set, more (its own few instructions), then all 16 KB
// at B8000h written, offset o with cga_byte(o), and POST code CGA_DONE.
#define CGA_DONE 0xc6
static uint8_t cga_byte(unsigned o) {
	return (uint8_t)(o ^ o >> 8);
}

static void cga_screen(uint8_t mode, const uint8_t *more, size_t more_size) {
	const uint8_t set[] = {
		0xb8, mode, 0x00,       // mov ax, mode
		0xcd, 0x10,             // int 10h
	};
	static const uint8_t fill[] = {
		0xb8, 0x00, 0xb8,       // mov ax, B800h
		0x8e, 0xc0,             // mov es, ax
		0x31, 0xff,             // xor di, di
		0xb9, 0x00, 0x40,       // mov cx, 4000h
		0x89, 0xf8,             // next: mov ax, di
		0x30, 0xe0,             // xor al, ah
		0xaa,                   // stosb
		0xe2, 0xf9,             // loop next
	};
	static const uint8_t end[] = {
		0xb0, CGA_DONE,         // mov al, CGA_DONE
		0xe6, 0x80,             // out 80h, al
		0xf4,                   // done: hlt
		0xeb, 0xfd,             // jmp done
	};
	uint8_t mbr[512] = {0};
	size_t n = 0;
	memcpy(mbr, set, sizeof set);
	n += sizeof set;
	memcpy(mbr + n, fill, sizeof fill);
	n += sizeof fill;
	if (more_size) {
		memcpy(mbr + n, more, more_size);
		n += more_size;
	}
	memcpy(mbr + n, end, sizeof end);
	mbr[510] = 0x55;
	mbr[511] = 0xaa;
	pc_card(mbr, 6000);
	pc_start(0);
	for (int i = 0; i < 3000 && pc_post_code() != CGA_DONE; ++i) {
		pc_run(10000);
		if (pc_halted()) {
			pc_now_us += 500;
		}
	}
	CHECK_EQ(pc_post_code(), CGA_DONE);
}

// What a CGA shows at guest pixel (x, y) with cga_byte's memory, as its
// manual says: even lines from offset 0, odd ones from 2000h, 80 bytes a
// line, the leftmost pixel in the high bits; first: the first byte shown.
static unsigned cga_pixel(unsigned bpp, unsigned first, unsigned x, unsigned y) {
	unsigned per = 8 / bpp;
	unsigned o = ((first + y / 2 * 80 + x / per) & 0x1fff) | (y & 1) << 13;
	return cga_byte(o) >> (bpp * (per - 1 - x % per)) & ((1u << bpp) - 1);
}

// A picture as it should be: w x h guest pixels, each xs x ys, pixel(x, y)
// its color.
typedef struct {
	unsigned w, h, xs, ys;
	uint16_t (*pixel)(const void *ctx, unsigned x, unsigned y);
	const void *ctx;
} model_t;

// FNV-1a of the last frame frame_diffs drew: pinned once looked at, so a
// change to a model cannot hide one of the picture.
static uint64_t frame_hash;

// Pixels of an out_w x out_h output that differ from the model centered
// above the bottom lines (ending at them where it does not fit), black around.
static unsigned frame_diffs(unsigned out_w, unsigned out_h, unsigned bottom, const model_t *m) {
	static uint32_t lines[2][1024];
	gfx_vga_t *v = pc_video(out_w, out_h, bottom);
	const unsigned w = m->w * m->xs, h = m->h * m->ys;
	const unsigned room = out_h - bottom >= h ? out_h - bottom : out_h, x0 = (out_w - w) / 2,
		y0 = room > h ? (room - h) / 2 : 0;
	unsigned diffs = 0;
	frame_hash = 0xcbf29ce484222325u;
	for (unsigned y = 0; y < out_h; ++y) {
		uint32_t *line = lines[y & 1];
		memset(line, 0x55, sizeof lines[0]);
		gfx_vga_line(v, line, y ? lines[~y & 1] : NULL, y); // doubled lines are copies
		const uint16_t *got = (const uint16_t *)(const void *)line;
		for (unsigned x = 0; x < out_w; ++x) {
			uint16_t want = 0;
			if (x >= x0 && x < x0 + w && y >= y0 && y < y0 + h && y < out_h - bottom) {
				want = m->pixel(m->ctx, (x - x0) / m->xs, (y - y0) / m->ys);
			}
			if (got[x] != want) {
				if (diffs < 5) {
					fprintf(stderr, "  %ux%u: (%u, %u): %04x, not %04x\n", out_w, out_h, x, y, got[x], want);
				}
				++diffs;
			}
			frame_hash = (frame_hash ^ got[x]) * 0x100000001b3u;
		}
	}
	return diffs;
}

typedef struct {
	unsigned bpp, first;
	const uint16_t *colors;
} cga_view_t;

static uint16_t cga_color(const void *ctx, unsigned x, unsigned y) {
	const cga_view_t *c = ctx;
	return c->colors[cga_pixel(c->bpp, c->first, x, y)];
}

static unsigned cga_diffs(unsigned w, unsigned h, unsigned bottom, unsigned bpp, unsigned first,
	const uint16_t *colors) {
	const cga_view_t c = {bpp, first, colors};
	return frame_diffs(w, h, bottom, &(model_t){640 / bpp, 200, bpp, 2, cga_color, &c});
}

// PC_PICTURES=DIR: the frame as DIR/name.ppm too, to look at.
static void save_picture(const char *name) {
	const char *dir = getenv("PC_PICTURES");
	if (!dir || !*dir) {
		return;
	}
	char path[512];
	snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
	FILE *f = fopen(path, "wb");
	if (!f) {
		perror(path);
		return;
	}
	static uint32_t line[400];
	gfx_vga_t *v = pc_video(800, 600, 24);
	fprintf(f, "P6\n800 600\n255\n");
	for (unsigned y = 0; y < 600; ++y) {
		gfx_vga_line(v, line, NULL, y);
		for (unsigned x = 0; x < 800; ++x) {
			unsigned c = line[x / 2] >> (x & 1) * 16 & 0xffff;
			fputc((int)(c >> 11 << 3), f);
			fputc((int)((c >> 5 & 63) << 2), f);
			fputc((int)((c & 31) << 3), f);
		}
	}
	fclose(f);
}

// Black, bright cyan, bright magenta, white; and the other palette's
// black, bright green, bright red, yellow.
static const uint16_t cga_palette1[] = {0x0000, 0x57ff, 0xfabf, 0xffff};
static const uint16_t cga_palette0[] = {0x0000, 0x57ea, 0xfaaa, 0xffea};
static const uint16_t cga_two[] = {0x0000, 0xffff};

static void test_cga_320(void) {
	for (uint8_t mode = 4; mode <= 5; ++mode) { // the same on a VGA
		cga_screen(mode, NULL, 0);
		CHECK(pc_video(800, 600, 24)->packed_shown);
		CHECK_EQ(pc_char(0, 0), 0); // no text to read
		CHECK_EQ(cga_diffs(640, 480, 20, 2, 0, cga_palette1), 0);
		CHECK_EQ(cga_diffs(720, 400, 16, 2, 0, cga_palette1), 0);
		CHECK_EQ(cga_diffs(800, 600, 24, 2, 0, cga_palette1), 0);
		CHECK_EQ(cga_diffs(1024, 600, 24, 2, 0, cga_palette1), 0);
		CHECK_EQ(frame_hash, 0x58ea601568fb5d25u);
		save_picture(mode == 4 ? "cga-04h" : "cga-05h");
	}
}

static void test_cga_640(void) {
	cga_screen(6, NULL, 0);
	CHECK(pc_video(800, 600, 24)->packed_shown);
	CHECK_EQ(cga_diffs(640, 480, 20, 1, 0, cga_two), 0);
	CHECK_EQ(cga_diffs(720, 400, 16, 1, 0, cga_two), 0);
	CHECK_EQ(cga_diffs(800, 600, 24, 1, 0, cga_two), 0);
	CHECK_EQ(cga_diffs(1024, 600, 24, 1, 0, cga_two), 0);
	CHECK_EQ(frame_hash, 0x8d343a725cfdc4a5u);
	save_picture("cga-06h");
}

// INT 10h AH=0Bh: the green, red and yellow palette, then a blue background.
static void test_cga_palette(void) {
	static const uint8_t palette0[] = {
		0xb4, 0x0b,             // mov ah, 0Bh
		0xbb, 0x00, 0x01,       // mov bx, 0100h: palette 0
		0xcd, 0x10,             // int 10h
	};
	cga_screen(4, palette0, sizeof palette0);
	CHECK_EQ(cga_diffs(800, 600, 24, 2, 0, cga_palette0), 0);
	static const uint8_t blue[] = {
		0xb4, 0x0b,             // mov ah, 0Bh
		0xbb, 0x11, 0x00,       // mov bx, 0011h: background 1, bright colors
		0xcd, 0x10,             // int 10h
	};
	cga_screen(4, blue, sizeof blue);
	uint16_t colors[4];
	memcpy(colors, cga_palette1, sizeof colors);
	colors[0] = 0x0015; // blue, 2/3
	CHECK_EQ(cga_diffs(800, 600, 24, 2, 0, colors), 0);
}

// The CRTC's start address: each bank wraps in its own 8 KB.
static void test_cga_start(void) {
	static const uint8_t scroll[] = {
		0xba, 0xd4, 0x03,       // mov dx, 3D4h
		0xb8, 0x0c, 0x0f,       // mov ax, 0F0Ch
		0xef,                   // out dx, ax
		0xb8, 0x0d, 0xf0,       // mov ax, F00Dh: word 0FF0h
		0xef,                   // out dx, ax
	};
	cga_screen(4, scroll, sizeof scroll);
	CHECK_EQ(cga_diffs(800, 600, 24, 2, 0x0ff0 * 2, cga_palette1), 0);
}

// Pixels written by the BIOS (INT 10h AH=0Ch) land where they show, and
// going back to text brings the text back.
static void test_cga_pixel(void) {
	static const uint8_t dot[] = {
		0xb8, 0x04, 0x00,       // mov ax, 0004h: again, a clear screen
		0xcd, 0x10,             // int 10h
		0xb8, 0x02, 0x0c,       // mov ax, 0C02h: color 2
		0x31, 0xdb,             // xor bx, bx
		0xb9, 0x3f, 0x01,       // mov cx, 319
		0xba, 0xc7, 0x00,       // mov dx, 199
		0xcd, 0x10,             // int 10h
	};
	cga_screen(4, dot, sizeof dot);
	gfx_vga_t *v = pc_video(640, 400, 0);
	static uint32_t line[320];
	unsigned lit = 0;
	for (unsigned y = 0; y < 400; ++y) {
		gfx_vga_line(v, line, NULL, y);
		for (unsigned x = 0; x < 320; ++x) {
			lit += line[x] != 0;
		}
	}
	CHECK_EQ(lit, 2); // one pixel, on two lines
	CHECK_EQ(line[319], 0xfabffabfu);
	static const uint8_t back[] = {
		0xb8, 0x03, 0x00,       // mov ax, 0003h
		0xcd, 0x10,             // int 10h
		0xb8, 0x41, 0x0e,       // mov ax, 0E41h: A
		0xcd, 0x10,             // int 10h
	};
	cga_screen(4, back, sizeof back);
	CHECK(!pc_video(800, 600, 24)->packed_shown);
	CHECK_EQ(pc_char(0, 0), 'A');
	CHECK_EQ(picture_diffs(800, 600, 24), 0);
}

// ---- EGA's modes (bd adn.5.10) and VGA's 12h, driven a BIOS call at a time

// A boot sector that makes the INT 10h calls the test asks for: int10 puts
// the registers in its mailbox at 7D00h, the guest makes the call and puts
// back what it returned.
#define CALL_BOX 0x7d00u
#define CALL_DATA 0x8000u // room for the calls' tables and strings (ES 0)
static const uint8_t caller[] = {
	0x31, 0xc0,                   // xor ax, ax
	0x8e, 0xd8,                   // mov ds, ax
	0x80, 0x3e, 0x00, 0x7d, 0x00, // wait: cmp byte [7D00h], 0
	0x74, 0xf9,                   // jz wait
	0xa1, 0x02, 0x7d,             // mov ax, [7D02h]
	0x8b, 0x1e, 0x04, 0x7d,       // mov bx, [7D04h]
	0x8b, 0x0e, 0x06, 0x7d,       // mov cx, [7D06h]
	0x8b, 0x16, 0x08, 0x7d,       // mov dx, [7D08h]
	0x8b, 0x2e, 0x0a, 0x7d,       // mov bp, [7D0Ah]
	0x8e, 0x06, 0x0c, 0x7d,       // mov es, [7D0Ch]
	0xcd, 0x10,                   // int 10h
	0xa3, 0x02, 0x7d,             // mov [7D02h], ax
	0x89, 0x1e, 0x04, 0x7d,       // mov [7D04h], bx
	0x89, 0x0e, 0x06, 0x7d,       // mov [7D06h], cx
	0x89, 0x16, 0x08, 0x7d,       // mov [7D08h], dx
	0xc6, 0x06, 0x00, 0x7d, 0x00, // mov byte [7D00h], 0
	0xeb, 0xca,                   // jmp wait
};

typedef struct {
	uint16_t ax, bx, cx, dx;
} regs_t;

static uint16_t ram16(uint32_t a) {
	const uint8_t *p = pc_ram_at(a);
	return (uint16_t)(p[0] | p[1] << 8);
}

static void set_ram16(uint32_t a, uint16_t v) {
	uint8_t *p = pc_ram_at(a);
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
}

// ES:BP is 0:CALL_DATA, for AH=13h's string.
static regs_t int10(uint16_t ax, uint16_t bx, uint16_t cx, uint16_t dx) {
	const uint16_t box[] = {ax, bx, cx, dx, CALL_DATA, 0};
	for (unsigned i = 0; i < 6; ++i) {
		set_ram16(CALL_BOX + 2 + i * 2, box[i]);
	}
	*pc_ram_at(CALL_BOX) = 1;
	const uint64_t end = pc_now_us + 10000000u;
	while (*pc_ram_at(CALL_BOX) && pc_now_us < end) {
		pc_run(10); // short: the guest only spins once it is back
	}
	if (*pc_ram_at(CALL_BOX)) {
		fprintf(stderr, "INT 10h AX=%04x did not return\n", ax);
		CHECK(!"INT 10h");
	}
	return (regs_t){ram16(CALL_BOX + 2), ram16(CALL_BOX + 4), ram16(CALL_BOX + 6), ram16(CALL_BOX + 8)};
}

// The guest up and waiting for calls, with all of a VGA's memory.
static void start_caller(void) {
	uint8_t mbr[512] = {0};
	memcpy(mbr, caller, sizeof caller);
	mbr[510] = 0x55;
	mbr[511] = 0xaa;
	pc_card(mbr, 6000);
	pc_start_vram(0, PC_HOST_VRAM_MAX);
	const uint64_t end = pc_now_us + 30000000u;
	while (memcmp(pc_ram_at(0x7c00), caller, sizeof caller) != 0 && pc_now_us < end) {
		pc_run(10000);
		if (pc_halted()) {
			pc_now_us += 500;
		}
	}
	CHECK_EQ(int10(0x0f00, 0, 0, 0).ax, 0x5003); // it answers: mode 03h, 80 columns
}

// The VGA's registers through its ports, as a program reads them (the
// guest waits in its loop, its index registers not in use).
static uint8_t seq_reg(uint8_t i) {
	pc_vga_write(0x3c4, i);
	return pc_vga_read(0x3c5);
}

static uint8_t gc_reg(uint8_t i) {
	pc_vga_write(0x3ce, i);
	return pc_vga_read(0x3cf);
}

static uint8_t crtc_reg(uint8_t i) {
	pc_vga_write(0x3d4, i);
	return pc_vga_read(0x3d5);
}

static uint8_t attr_reg(uint8_t i) {
	(void)pc_vga_read(0x3da);
	pc_vga_write(0x3c0, i | 0x20); // bit 5: the screen stays on
	const uint8_t v = pc_vga_read(0x3c1);
	(void)pc_vga_read(0x3da);
	return v;
}

static uint32_t dac_reg(uint8_t i) { // r, g, b, 0-63 each, as 0xrrggbb
	pc_vga_write(0x3c7, i);
	const uint32_t r = pc_vga_read(0x3c9), g = pc_vga_read(0x3c9), b = pc_vga_read(0x3c9);
	return r << 16 | g << 8 | b;
}

typedef struct {
	uint8_t mode, char_h, pages;
	uint16_t w, h, page_size;
	uint8_t misc, clocking, max_scan; // misc output, SR01h, CR09h
} ega_mode_t;

// 200 lines are each scanned twice, 350 are the monitor's own.
static const ega_mode_t ega_modes[] = {
	{0x0d, 8, 8, 320, 200, 0x2000, 0x63, 0x09, 0xc0},
	{0x0e, 8, 4, 640, 200, 0x4000, 0x63, 0x01, 0xc0},
	{0x10, 14, 2, 640, 350, 0x8000, 0xa3, 0x01, 0x40},
	{0x12, 16, 1, 640, 480, 0xa000, 0xe3, 0x01, 0x40},
};
#define EGA_MODES (sizeof ega_modes / sizeof ega_modes[0])

// What the planes should hold, laid out as pc_vram: each test draws in it
// what it asks the BIOS for.
static uint8_t planes[PC_HOST_VRAM_MAX];

static unsigned planes_diffs(const ega_mode_t *m, const char *what) {
	unsigned diffs = 0;
	for (uint32_t i = 0; i < sizeof planes; ++i) {
		if (pc_vram[i] != planes[i] && diffs++ < 4) {
			fprintf(stderr, "  mode %02x, %s: plane %u at %04x holds %02x, not %02x\n", m->mode, what,
				(unsigned)(i & 3), (unsigned)(i >> 2), pc_vram[i], planes[i]);
		}
	}
	return diffs;
}

static uint32_t page_at; // the model draws in the page here

static uint32_t pixel_address(const ega_mode_t *m, unsigned x, unsigned y) {
	return page_at + y * (m->w / 8u) + x / 8;
}

static void plot(const ega_mode_t *m, unsigned x, unsigned y, unsigned color) {
	for (unsigned p = 0; p < 4; ++p) {
		uint8_t *b = &planes[pixel_address(m, x, y) * 4 + p];
		const uint8_t bit = (uint8_t)(0x80 >> x % 8);
		*b = (uint8_t)(color >> p & 1 ? *b | bit : *b & ~bit);
	}
}

static unsigned plotted(const ega_mode_t *m, unsigned x, unsigned y) {
	unsigned v = 0;
	for (unsigned p = 0; p < 4; ++p) {
		v |= (planes[pixel_address(m, x, y) * 4 + p] >> (7 - x % 8) & 1u) << p;
	}
	return v;
}

// A character in the font at INT 43h; color bit 7: exclusive or.
static void plot_char(const ega_mode_t *m, unsigned col, unsigned row, uint8_t ch, unsigned color) {
	const uint8_t *glyph = pc_ram_at(ram16(0x43 * 4 + 2) * 16u + ram16(0x43 * 4) + ch * m->char_h);
	for (unsigned y = 0; y < m->char_h; ++y) {
		for (unsigned x = 0; x < 8; ++x) {
			const unsigned gx = col * 8 + x, gy = row * m->char_h + y;
			const unsigned ink = glyph[y] >> (7 - x) & 1 ? color & 15 : 0;
			plot(m, gx, gy, color & 0x80 ? plotted(m, gx, gy) ^ ink : ink);
		}
	}
}

// Something else in every byte near another, in the planes and the model.
static void noise(void) {
	uint32_t v = 0x2545f491;
	for (uint32_t i = 0; i < sizeof planes; ++i) {
		v ^= v << 13;
		v ^= v >> 17;
		v ^= v << 5;
		planes[i] = (uint8_t)v;
	}
	memcpy(pc_vram, planes, sizeof planes);
}

static void ega_set(const ega_mode_t *m) {
	int10(m->mode, 0, 0, 0);
	memset(planes, 0, sizeof planes);
}

// The sixteen colors of a CGA, as the DAC holds them.
static uint32_t ega_color(unsigned c) {
	const uint32_t low = c & 8 ? 0x15 : 0, on = c & 8 ? 0x3f : 0x2a;
	return c == 6 ? 0x2a1500 : (c & 4 ? on : low) << 16 | (c & 2 ? on : low) << 8 | (c & 1 ? on : low);
}

// The mode sets: the registers, the BIOS's own variables, the colors, and
// the memory, cleared or (bit 7 of the mode) kept.
static void test_ega_modes(void) {
	start_caller();
	for (unsigned i = 0; i < EGA_MODES; ++i) {
		const ega_mode_t *m = &ega_modes[i];
		noise();
		ega_set(m);
		CHECK_EQ(planes_diffs(m, "cleared"), 0);
		const regs_t r = int10(0x0f00, 0xffff, 0, 0);
		CHECK_EQ(r.ax, m->w / 8 << 8 | m->mode);
		CHECK_EQ(r.bx >> 8, 0);
		CHECK_EQ(*pc_ram_at(0x449), m->mode);
		CHECK_EQ(ram16(0x44a), m->w / 8);
		CHECK_EQ(ram16(0x44c), m->page_size);
		CHECK_EQ(ram16(0x44e), 0);
		CHECK_EQ(*pc_ram_at(0x484), m->h / m->char_h - 1);
		CHECK_EQ(ram16(0x485), m->char_h);

		CHECK_EQ(pc_vga_read(0x3cc), m->misc);
		CHECK_EQ(seq_reg(1), m->clocking);
		CHECK_EQ(seq_reg(2), 0x0f); // all planes written
		CHECK_EQ(seq_reg(4), 0x06); // 256 KB, no odd/even, no chain 4
		CHECK_EQ(gc_reg(0), 0);
		CHECK_EQ(gc_reg(1), 0);
		CHECK_EQ(gc_reg(3), 0);
		CHECK_EQ(gc_reg(4), 0);
		CHECK_EQ(gc_reg(5), 0);    // write mode 0, read mode 0
		CHECK_EQ(gc_reg(6), 0x05); // graphics, A0000h for 64 KB
		CHECK_EQ(gc_reg(7), 0x0f);
		CHECK_EQ(gc_reg(8), 0xff);
		CHECK_EQ(crtc_reg(0x01) + 1, m->w / 8);
		CHECK_EQ(crtc_reg(0x13) * 2, m->w / 8);
		CHECK_EQ(crtc_reg(0x09), m->max_scan);
		CHECK_EQ(crtc_reg(0x0c) << 8 | crtc_reg(0x0d), 0);
		CHECK_EQ(crtc_reg(0x17), 0xe3); // bytes, no CGA banks
		const unsigned lines = (crtc_reg(0x12) | (crtc_reg(7) & 0x02) << 7 | (crtc_reg(7) & 0x40) << 3) + 1u;
		CHECK_EQ(lines, m->h == 200 ? 400 : m->h);
		CHECK_EQ(attr_reg(0x10), 0x01); // graphics, no blink
		CHECK_EQ(attr_reg(0x12), 0x0f);
		CHECK_EQ(attr_reg(0x13), 0);
		CHECK_EQ(attr_reg(0x14), 0);
		CHECK_EQ(pc_vga_read(0x3c6), 0xff);
		for (unsigned c = 0; c < 16; ++c) {
			CHECK_EQ(dac_reg(attr_reg((uint8_t)c)), ega_color(c));
		}
		CHECK_EQ(pc_char(0, 0), 0); // no text to read

		noise();
		int10(m->mode | 0x80, 0, 0, 0);
		CHECK_EQ(planes_diffs(m, "kept"), 0);
		CHECK_EQ(int10(0x0f00, 0, 0, 0).ax, m->w / 8 << 8 | 0x80 | m->mode);
	}
	// Back to text: its characters, and its font in plane 2 again.
	int10(0x0003, 0, 0, 0);
	int10(0x0e41, 0, 0, 0);
	CHECK(!pc_video(800, 600, 24)->packed_shown);
	CHECK_EQ(pc_char(0, 0), 'A');
	CHECK_EQ(pc_vram[('A' * 32 + 7) * 4 + 2], 0xfe); // its bar
	CHECK_EQ(picture_diffs(800, 600, 24), 0);
}

// AH=0Ch and 0Dh: every color, at the corners and across a byte, over
// what was there; bit 7 is exclusive or. The other pixels stay.
static void test_ega_pixels(void) {
	start_caller();
	for (unsigned i = 0; i < EGA_MODES; ++i) {
		const ega_mode_t *m = &ega_modes[i];
		ega_set(m);
		noise();
		const uint16_t right = m->w - 1, bottom = m->h - 1;
		const uint16_t at[][2] = {{0, 0}, {right, 0}, {0, bottom}, {right, bottom}, {m->w / 2, m->h / 2}};
		for (unsigned k = 0; k < sizeof at / sizeof at[0]; ++k) {
			for (uint8_t c = 0; c < 16; ++c) {
				int10(0x0c00 | c, 0, at[k][0], at[k][1]);
				plot(m, at[k][0], at[k][1], c);
				CHECK_EQ(int10(0x0d00, 0, at[k][0], at[k][1]).ax & 0xff, c);
			}
			int10(0x0c8a, 0, at[k][0], at[k][1]); // 15 ^ 10
			plot(m, at[k][0], at[k][1], 5);
			CHECK_EQ(int10(0x0d00, 0, at[k][0], at[k][1]).ax & 0xff, 5);
		}
		for (uint16_t x = 0; x < 16; ++x) {
			int10(0x0c00 | x, 0, 100 + x, 50);
			plot(m, 100u + x, 50, x);
		}
		CHECK_EQ(planes_diffs(m, "pixels"), 0);
		// Read back from memory the BIOS did not write.
		unsigned bad = 0;
		for (uint16_t k = 0; k < 64; ++k) {
			const uint16_t x = (uint16_t)(k * 37 % m->w), y = (uint16_t)(k * 53 % m->h);
			bad += (int10(0x0d00, 0, x, y).ax & 0xff) != plotted(m, x, y);
		}
		CHECK_EQ(bad, 0);
	}
}

// AH=09h, 0Ah, 0Eh and 13h: the font's glyphs in a color on black, or
// exclusive or; the cursor; AH=08h reads them back.
static void test_ega_text(void) {
	start_caller();
	for (unsigned i = 0; i < EGA_MODES; ++i) {
		const ega_mode_t *m = &ega_modes[i];
		const unsigned cols = m->w / 8u, rows = m->h / m->char_h;
		ega_set(m);
		noise();
		int10(0x0200, 0, 0, 0x0305); // row 3, column 5
		int10(0x0941, 0x000e, 3, 0); // AAA, yellow; the cursor stays
		CHECK_EQ(int10(0x0300, 0, 0, 0).dx, 0x0305);
		for (unsigned k = 0; k < 3; ++k) {
			plot_char(m, 5 + k, 3, 'A', 0x0e);
		}
		CHECK_EQ(int10(0x0800, 0, 0, 0).ax & 0xff, 'A');
		int10(0x0a67, 0x0089, 1, 0); // g, exclusive or
		plot_char(m, 5, 3, 'g', 0x89);
		int10(0x0967, 0x0089, 1, 0); // and again: the A back
		plot_char(m, 5, 3, 'g', 0x89);
		CHECK_EQ(int10(0x0800, 0, 0, 0).ax & 0xff, 'A');
		CHECK_EQ(planes_diffs(m, "characters"), 0);

		int10(0x0200, 0, 0, (uint16_t)(0x0600 | (cols - 2))); // teletype, over the line's end
		for (const char *s = "Ega"; *s; ++s) {
			int10((uint16_t)(0x0e00 | (uint8_t)*s), 0x0003, 0, 0);
		}
		plot_char(m, cols - 2, 6, 'E', 3);
		plot_char(m, cols - 1, 6, 'g', 3);
		plot_char(m, 0, 7, 'a', 3);
		CHECK_EQ(int10(0x0300, 0, 0, 0).dx, 0x0701);

		memcpy(pc_ram_at(CALL_DATA), "String", 6);
		int10(0x1301, 0x000c, 6, 0x0903); // at row 9, column 3, the cursor moved
		for (unsigned k = 0; k < 6; ++k) {
			plot_char(m, 3 + k, 9, (uint8_t)"String"[k], 0x0c);
		}
		CHECK_EQ(int10(0x0300, 0, 0, 0).dx, 0x0909);
		CHECK_EQ(planes_diffs(m, "teletype and string"), 0);

		// A line feed on the last row: up a row, the new one black.
		int10(0x0200, 0, 0, (uint16_t)((rows - 1) << 8 | 2));
		int10(0x0e0a, 0x0007, 0, 0);
		const uint32_t row = m->char_h * cols * 4u;
		memmove(planes, planes + row, row * (rows - 1));
		memset(planes + row * (rows - 1), 0, row);
		CHECK_EQ(int10(0x0300, 0, 0, 0).dx, (rows - 1) << 8 | 2);
		CHECK_EQ(planes_diffs(m, "line feed"), 0);
	}
}

// A window scrolled by lines (up; down if negative; 0: cleared), as the
// model's planes should be: whole character cells, all four planes.
static void scroll(const ega_mode_t *m, unsigned left, unsigned top, unsigned right, unsigned bottom, int lines,
	unsigned color) {
	static uint8_t before[sizeof planes];
	memcpy(before, planes, sizeof before);
	for (unsigned y = top * m->char_h; y < (bottom + 1) * m->char_h; ++y) {
		const int from = (int)y + lines * m->char_h;
		const bool moved = lines && from >= (int)(top * m->char_h) && from < (int)((bottom + 1) * m->char_h);
		for (unsigned c = left; c <= right; ++c) {
			for (unsigned p = 0; p < 4; ++p) {
				planes[pixel_address(m, c * 8, y) * 4 + p] = moved
					? before[pixel_address(m, c * 8, (unsigned)from) * 4 + p]
					: color >> p & 1 ? 0xff : 0;
			}
		}
	}
}

static void test_ega_scroll(void) {
	start_caller();
	for (unsigned i = 0; i < EGA_MODES; ++i) {
		const ega_mode_t *m = &ega_modes[i];
		const unsigned right = m->w / 8u - 1, bottom = m->h / m->char_h - 1u;
		const uint16_t corner = (uint16_t)(bottom << 8 | right);
		ega_set(m);
		noise();
		int10(0x0601, 0x0000, 0x0000, corner); // the screen, up a row
		scroll(m, 0, 0, right, bottom, 1, 0);
		CHECK_EQ(planes_diffs(m, "up"), 0);
		int10(0x0702, 0x0900, 0x0000, corner); // down two, blue below
		scroll(m, 0, 0, right, bottom, -2, 9);
		CHECK_EQ(planes_diffs(m, "down"), 0);
		int10(0x0603, 0x0600, 0x0407, 0x0c15); // a window
		scroll(m, 7, 4, 21, 12, 3, 6);
		CHECK_EQ(planes_diffs(m, "window up"), 0);
		int10(0x0701, 0x0500, 0x0407, 0x0c15);
		scroll(m, 7, 4, 21, 12, -1, 5);
		CHECK_EQ(planes_diffs(m, "window down"), 0);
		int10(0x0600, 0x0a00, 0x0203, 0x0505); // and one cleared
		scroll(m, 3, 2, 5, 5, 0, 10);
		CHECK_EQ(planes_diffs(m, "window cleared"), 0);
	}
}

// ---- text modes through the VGA BIOS: their scan lines and fonts

// Plane 2's glyphs from first on in a font block (INT 10h AH=11h's BL), against
// char_h bytes each at font.
static unsigned block_diffs(unsigned block, const uint8_t *font, unsigned first, unsigned count, unsigned char_h) {
	const uint32_t at = (block & 3u) << 14 | (block & 4u) << 11;
	unsigned diffs = 0;
	for (unsigned c = 0; c < count; ++c) {
		for (unsigned r = 0; r < char_h; ++r) {
			diffs += pc_vram[(at + (first + c) * 32 + r) * 4 + 2] != font[c * char_h + r];
		}
	}
	return diffs;
}

static const uint8_t *rom_font(void) { // INT 43h's
	return pc_ram_at(ram16(0x43 * 4 + 2) * 16u + ram16(0x43 * 4));
}

// The text shown is rows of char_h lines, by the BIOS's variables, the CRTC
// and the picture.
static void check_text(unsigned cols, unsigned rows, unsigned char_h) {
	CHECK_EQ(ram16(0x44a), cols);
	CHECK_EQ(*pc_ram_at(0x484) + 1, rows);
	CHECK_EQ(ram16(0x485), char_h);
	const uint16_t crtc = ram16(0x463); // 3B4h in monochrome
	pc_vga_write(crtc, 9);
	CHECK_EQ((pc_vga_read(crtc + 1u) & 31) + 1, char_h);
	const gfx_vga_text_t *t = &pc_video(800, 600, 24)->text;
	CHECK_EQ(t->cols, cols);
	CHECK_EQ(t->rows, rows);
	CHECK_EQ(t->char_h, char_h);
	CHECK_EQ(picture_diffs(800, 600, 24), 0);
	CHECK_EQ(picture_diffs(640, 480, 19), 0);
}

// AH=12h BL=30h: 200, 350 or 400 scan lines for the text modes set after it,
// until another choice; graphics modes keep their own (bd adn.5.8).
static void test_text_lines(void) {
	static const struct {
		uint8_t lines, char_h, rows8; // AL; rows with the 8-line font
	} choices[] = {{0, 8, 25}, {1, 14, 43}, {2, 16, 50}};
	static const uint8_t modes[] = {0, 1, 2, 3, 7};
	start_caller();
	CHECK_EQ(int10(0x1200, 0x0010, 0, 0).cx & 0xff, 9);
	for (unsigned i = 0; i < 3; ++i) {
		CHECK_EQ(int10(0x1200 | choices[i].lines, 0x0030, 0, 0).ax & 0xff, 0x12);
		for (unsigned k = 0; k < sizeof modes; ++k) {
			const uint8_t mode = modes[k];
			const unsigned char_h = mode == 7 && i == 0 ? 14 : choices[i].char_h; // no 200 lines there
			int10(mode, 0, 0, 0);
			for (const char *s = "Lines"; *s; ++s) {
				int10((uint16_t)(0x0e00 | (uint8_t)*s), 0x0007, 0, 0);
			}
			check_text(mode < 2 ? 40 : 80, 25, char_h);
			CHECK_EQ(pc_char(4, 0), 's');
			CHECK_EQ(block_diffs(0, rom_font(), 0, 256, char_h), 0);
			const gfx_vga_text_t *t = &pc_video(800, 600, 24)->text;
			CHECK_EQ(t->place.ys, char_h == 8 ? 2 : 1);
			CHECK_EQ(t->cell_w, mode != 7 && i < 2 ? 8 : 9);
			CHECK_EQ(int10(0x1200, 0x0010, 0, 0).cx & 0xff, i ? 9 : 8);
		}
		int10(0x0003, 0, 0, 0);
		int10(0x1112, 0, 0, 0); // 80x43 at 350 lines
		check_text(80, choices[i].rows8, 8);
		int10(0x0010, 0, 0, 0);
		CHECK_EQ(*pc_ram_at(0x485), 14);
		CHECK_EQ(pc_video(800, 600, 24)->packed.place.h, 350);
		CHECK_EQ(crtc_reg(0x12), 0x5d);
	}
}

// AH=11h: a program's font and the ROM's, loaded alone (AL=00h-04h) or with the
// rows made to fit (10h-14h), in each block; two shown at once by attribute bit
// 3 (03h) (bd adn.5.15).
static void test_text_fonts(void) {
	static const struct {
		uint8_t al, char_h, rows;
	} own[] = {{0x02, 8, 50}, {0x01, 14, 28}, {0x04, 16, 25}};
	static uint8_t rom[3][256 * 16], user[256 * 16];
	start_caller();
	for (unsigned i = 0; i < 3; ++i) { // the ROM's three, by the modes that use them
		int10((uint16_t)(0x1200 | i), 0x0030, 0, 0);
		int10(0x0003, 0, 0, 0);
		memcpy(rom[i], rom_font(), 256u * own[i].char_h);
	}
	for (unsigned i = 0; i < sizeof user; ++i) {
		user[i] = (uint8_t)(i * 151 >> 3 ^ i);
	}
	memcpy(pc_ram_at(CALL_DATA), user, sizeof user);
	for (unsigned i = 0; i < 3; ++i) {
		const uint8_t char_h = own[i].char_h;
		int10(0x0003, 0, 0, 0);
		for (uint8_t block = 1; block < 8; ++block) { // loaded, not shown
			int10(0x1100 | own[i].al, block, 0, 0);
			CHECK_EQ(block_diffs(block, rom[i], 0, 256, char_h), 0);
		}
		check_text(80, 25, 16);
		CHECK_EQ(block_diffs(0, rom[2], 0, 256, 16), 0);
		int10(0x1110 | own[i].al, 0, 0, 0); // shown, the rows by its height
		CHECK_EQ(block_diffs(0, rom[i], 0, 256, char_h), 0);
		check_text(80, own[i].rows, char_h);
		CHECK_EQ(ram16(0x44c) >= 160u * own[i].rows, 1); // a page holds them
		int10(0x0200, 0, 0, (uint16_t)((own[i].rows - 1) << 8)); // the last row is one
		int10(0x0e5a, 0x0007, 0, 0);
		CHECK_EQ(pc_char(0, own[i].rows - 1u), 'Z');

		// Ten of a program's own from 'A' on, alone; then all of them.
		int10(0x1100, (uint16_t)(char_h << 8), 10, 'A');
		CHECK_EQ(block_diffs(0, user, 'A', 10, char_h), 0);
		CHECK_EQ(block_diffs(0, rom[i], 0, 'A', char_h), 0);
		CHECK_EQ(block_diffs(0, rom[i] + ('A' + 10) * char_h, 'A' + 10, 246 - 'A', char_h), 0);
		check_text(80, own[i].rows, char_h);
		int10(0x0003, 0, 0, 0);
		int10(0x1110, (uint16_t)(char_h << 8), 256, 0);
		CHECK_EQ(block_diffs(0, user, 0, 256, char_h), 0);
		check_text(80, own[i].rows, char_h);

		// The program's in block 5 for bright characters, the ROM's for the rest.
		int10(0x0003, 0, 0, 0);
		int10(0x1100, (uint16_t)(char_h << 8 | 5), 256, 0);
		int10(0x1110 | own[i].al, 0, 0, 0);
		int10(0x1103, 0x0024, 0, 0); // SR03h: 5 for bit 3 set (bits 5, 3 and 2), 0 for clear
		CHECK_EQ(seq_reg(3), 0x24);
		CHECK_EQ(pc_font_address(false), 0);
		CHECK_EQ(pc_font_address(true), 0x6000);
		int10(0x0200, 0, 0, 0);
		int10(0x0941, 0x0007, 5, 0);
		int10(0x0200, 0, 0, 5);
		int10(0x0941, 0x000f, 5, 0);
		check_text(80, own[i].rows, char_h);
		const gfx_vga_text_t *t = &pc_video(800, 600, 24)->text;
		for (unsigned r = 0; r < char_h; ++r) {
			CHECK_EQ(t->font_a['A' * 32 + r], rom[i]['A' * char_h + r]);
			CHECK_EQ(t->font_b['A' * 32 + r], user['A' * char_h + r]);
		}
	}
}

// AH=05h shows each page the mode has, and changes no memory; the cursors
// are each page's own.
static void test_ega_pages(void) {
	start_caller();
	for (unsigned i = 0; i < EGA_MODES; ++i) {
		const ega_mode_t *m = &ega_modes[i];
		ega_set(m);
		noise();
		for (uint16_t p = 0; p < m->pages; ++p) {
			int10(0x0200, (uint16_t)(p << 8), 0, (uint16_t)(0x0101 * (p + 1)));
		}
		for (uint16_t p = m->pages; p-- > 0;) {
			int10(0x0500 | p, 0, 0, 0);
			CHECK_EQ(crtc_reg(0x0c) << 8 | crtc_reg(0x0d), p * m->page_size);
			CHECK_EQ(ram16(0x44e), p * m->page_size);
			CHECK_EQ(int10(0x0f00, 0, 0, 0).bx >> 8, p);
			CHECK_EQ(int10(0x0300, (uint16_t)(p << 8), 0, 0).dx, 0x0101 * (p + 1));
		}
		CHECK_EQ(planes_diffs(m, "pages"), 0);
	}
}

// Drawing goes to the page in BH (pixels, characters, strings) or the one shown
// (teletype, scrolls), and to no other; the first, if the mode has no such page
// in its 64 KB (bd adn.5.16).
static void test_ega_page_drawing(void) {
	start_caller();
	for (unsigned i = 0; i < EGA_MODES; ++i) {
		const ega_mode_t *m = &ega_modes[i];
		const unsigned right = m->w / 8u - 1, bottom = m->h / m->char_h - 1u;
		ega_set(m);
		noise();
		for (uint16_t p = 0; p <= m->pages; ++p) {
			const uint16_t bh = (uint16_t)(p << 8), other = p ? 0 : (uint16_t)(m->pages - 1u);
			page_at = p < m->pages ? (uint32_t)p * m->page_size : 0;
			int10(0x0500 | other, 0, 0, 0); // another one shown, if there is
			int10(0x0c0b, bh, m->w - 1u, m->h - 1u);
			plot(m, m->w - 1u, m->h - 1u, 11);
			CHECK_EQ(int10(0x0d00, bh, m->w - 1u, m->h - 1u).ax & 0xff, 11);
			if (p > 7) {
				continue; // no cursor of its own
			}
			int10(0x0200, bh, 0, 0x0305);
			int10(0x0941, bh | 0x0e, 2, 0);
			plot_char(m, 5, 3, 'A', 0x0e);
			plot_char(m, 6, 3, 'A', 0x0e);
			CHECK_EQ(int10(0x0800, bh, 0, 0).ax & 0xff, 'A');
			int10(0x0a67, bh | 0x89, 1, 0);
			plot_char(m, 5, 3, 'g', 0x89);
			memcpy(pc_ram_at(CALL_DATA), "Page", 4);
			int10(0x1300, bh | 0x0c, 4, 0x0903);
			for (unsigned k = 0; k < 4; ++k) {
				plot_char(m, 3 + k, 9, (uint8_t)"Page"[k], 0x0c);
			}
			CHECK_EQ(planes_diffs(m, "a page not shown"), 0);
			if (p == m->pages) {
				continue;
			}
			int10(0x0500 | p, 0, 0, 0);
			int10(0x0e54, 0x0003, 0, 0); // T, at the page's cursor
			plot_char(m, 5, 3, 'T', 3);
			int10(0x0602, 0x0900, 0x0000, (uint16_t)(bottom << 8 | right));
			scroll(m, 0, 0, right, bottom, 2, 9);
			CHECK_EQ(planes_diffs(m, "the page shown"), 0);
		}
		page_at = 0;
	}
}

// AH=10h: the attribute controller's palette, the border, the DAC and its
// pages, set and read back, by the call and in the registers.
static void test_ega_palette(void) {
	start_caller();
	uint8_t *data = pc_ram_at(CALL_DATA);
	for (unsigned i = 0; i < EGA_MODES; ++i) {
		const ega_mode_t *m = &ega_modes[i];
		ega_set(m);
		const uint8_t two = attr_reg(2);
		int10(0x1000, 0x2a03, 0, 0); // one register
		CHECK_EQ(attr_reg(3), 0x2a);
		CHECK_EQ(attr_reg(2), two);
		CHECK_EQ(int10(0x1007, 0x0003, 0, 0).bx, 0x2a03);
		int10(0x1001, 0x1500, 0, 0); // the border
		CHECK_EQ(attr_reg(0x11), 0x15);
		CHECK_EQ(int10(0x1008, 0, 0, 0).bx >> 8, 0x15);

		for (unsigned c = 0; c < 17; ++c) { // all sixteen, and the border
			data[c] = (uint8_t)(0x3f - c * 3);
		}
		int10(0x1002, 0, 0, CALL_DATA);
		for (unsigned c = 0; c < 17; ++c) {
			CHECK_EQ(attr_reg((uint8_t)(c < 16 ? c : 0x11)), 0x3f - c * 3);
		}
		memset(data, 0xee, 18);
		int10(0x1009, 0, 0, CALL_DATA);
		for (unsigned c = 0; c < 17; ++c) {
			CHECK_EQ(data[c], 0x3f - c * 3);
		}
		CHECK_EQ(data[17], 0xee);

		int10(0x1003, 0x0001, 0, 0); // blink, or bright backgrounds
		CHECK_EQ(attr_reg(0x10), 0x09);
		int10(0x1003, 0x0000, 0, 0);
		CHECK_EQ(attr_reg(0x10), 0x01);

		const uint32_t next = dac_reg(0x15);
		int10(0x1010, 0x0014, 0x2b0c, 0x3f00); // a DAC register: DH, CH, CL
		CHECK_EQ(dac_reg(0x14), 0x3f2b0c);
		CHECK_EQ(dac_reg(0x15), next);
		const regs_t r = int10(0x1015, 0x0014, 0, 0);
		CHECK_EQ(r.dx >> 8, 0x3f);
		CHECK_EQ(r.cx, 0x2b0c);
		for (unsigned c = 0; c < 12; ++c) { // four of them
			data[c] = (uint8_t)(c * 5);
		}
		int10(0x1012, 0x0080, 4, CALL_DATA);
		CHECK_EQ(dac_reg(0x80), 0x00050a);
		CHECK_EQ(dac_reg(0x83), 0x2d3237);
		memset(data, 0xee, 13);
		int10(0x1017, 0x0080, 4, CALL_DATA);
		for (unsigned c = 0; c < 12; ++c) {
			CHECK_EQ(data[c], c * 5);
		}
		CHECK_EQ(data[12], 0xee);

		int10(0x1013, 0x0201, 0, 0); // four pages of 64: the third
		CHECK_EQ(attr_reg(0x14), 0x08);
		CHECK_EQ(int10(0x101a, 0, 0, 0).bx, 0x0200);
		int10(0x1013, 0x0100, 0, 0); // sixteen pages of 16
		CHECK_EQ(attr_reg(0x10), 0x81);
		int10(0x1013, 0x0b01, 0, 0);
		CHECK_EQ(attr_reg(0x14), 0x0b);
		CHECK_EQ(int10(0x101a, 0, 0, 0).bx, 0x0b01);

		int10(0x1018, 0x000f, 0, 0); // the DAC's mask
		CHECK_EQ(pc_vga_read(0x3c6), 0x0f);
		CHECK_EQ(int10(0x1019, 0, 0, 0).bx & 0xff, 0x0f);

		int10(0x1010, 0x0020, 0x0000, 0x3f00); // red, and its gray: 30 percent
		int10(0x101b, 0x0020, 1, 0);
		CHECK_EQ(dac_reg(0x20), 0x131313);
		CHECK_EQ(dac_reg(0x14), 0x3f2b0c);

		// The next mode set puts all of it back.
		int10(m->mode, 0, 0, 0);
		CHECK_EQ(pc_vga_read(0x3c6), 0xff);
		CHECK_EQ(attr_reg(0x10), 0x01);
		CHECK_EQ(attr_reg(0x11), 0);
		CHECK_EQ(attr_reg(0x14), 0);
		for (unsigned c = 0; c < 16; ++c) {
			CHECK_EQ(dac_reg(attr_reg((uint8_t)c)), ega_color(c));
		}
	}
}

// ---- EGA's pictures (bd adn.5.11)

// The mode's picture from the planes as they are (pc_vram), start its
// first byte's address (64 KB, around its end), in these colors.
typedef struct {
	const ega_mode_t *m;
	unsigned start;
	uint16_t colors[16];
} ega_view_t;

static uint16_t ega_view_color(const void *ctx, unsigned x, unsigned y) {
	const ega_view_t *e = ctx;
	const uint8_t *at = &pc_vram[((e->start + pixel_address(e->m, x, y)) & 0xffff) * 4];
	unsigned v = 0;
	for (unsigned p = 0; p < 4; ++p) {
		v |= (at[p] >> (7 - x % 8) & 1u) << p;
	}
	return e->colors[v];
}

static uint16_t ega_rgb565(uint32_t rgb) { // the DAC's 0-63 each
	return (uint16_t)((rgb >> 17 & 31) << 11 | (rgb >> 8 & 63) << 5 | (rgb >> 1 & 31));
}

static ega_view_t ega_view(const ega_mode_t *m) {
	ega_view_t e = {.m = m};
	for (unsigned c = 0; c < 16; ++c) {
		e.colors[c] = ega_rgb565(ega_color(c));
	}
	return e;
}

static unsigned ega_diffs(unsigned w, unsigned h, unsigned bottom, const ega_view_t *e) {
	const model_t model = {e->m->w, e->m->h, 640u / e->m->w, e->m->h == 200 ? 2 : 1, ega_view_color, e};
	return frame_diffs(w, h, bottom, &model);
}

// Bars of the sixteen colors with a line of text, made by the BIOS, then
// noise: every pixel at each output size.
static void test_ega_picture(void) {
	static const uint64_t pinned[EGA_MODES] = {0xfcd2b11d015c4a1du, 0x49bffb08bf8dd0f9u,
		0x426329ec78bcb845u, 0x19dade204287e92eu};
	static const char *const names[EGA_MODES] = {"ega-0dh", "ega-0eh", "ega-10h", "vga-12h"};
	start_caller();
	for (unsigned i = 0; i < EGA_MODES; ++i) {
		const ega_mode_t *m = &ega_modes[i];
		const ega_view_t e = ega_view(m);
		const unsigned cols = m->w / 8u, rows = m->h / m->char_h, wide = cols / 16;
		ega_set(m);
		for (unsigned c = 0; c < 16; ++c) {
			int10(0x0600, (uint16_t)(c << 8), (uint16_t)(0x0200 | c * wide),
				(uint16_t)((rows - 1) << 8 | (c * wide + wide - 1)));
		}
		memcpy(pc_ram_at(CALL_DATA), "Sixteen colors", 14);
		int10(0x1300, 0x000f, 14, 0);
		CHECK(pc_video(800, 600, 24)->packed_shown);
		CHECK_EQ(ega_diffs(800, 600, 24, &e), 0);
		CHECK_EQ(ega_diffs(1024, 600, 24, &e), 0);
		CHECK_EQ(frame_hash, pinned[i]);
		save_picture(names[i]);
		noise();
		CHECK_EQ(ega_diffs(640, 480, 20, &e), 0);
		CHECK_EQ(ega_diffs(720, 400, 16, &e), 0);
		CHECK_EQ(ega_diffs(720, 576, 23, &e), 0);
		CHECK_EQ(ega_diffs(800, 600, 24, &e), 0);
		CHECK_EQ(ega_diffs(1024, 600, 24, &e), 0);
	}
}

// The start address: each page AH=05h shows, and a picture that goes over
// the end of the 64 KB to their start.
static void test_ega_start(void) {
	start_caller();
	for (unsigned i = 0; i < EGA_MODES; ++i) {
		const ega_mode_t *m = &ega_modes[i];
		ega_view_t e = ega_view(m);
		ega_set(m);
		noise();
		for (uint16_t p = 0; p < m->pages; ++p) {
			int10(0x0500 | p, 0, 0, 0);
			e.start = p * m->page_size;
			CHECK_EQ(ega_diffs(800, 600, 24, &e), 0);
		}
		pc_vga_write(0x3d4, 0x0c);
		pc_vga_write(0x3d5, 0xf1);
		pc_vga_write(0x3d4, 0x0d);
		pc_vga_write(0x3d5, 0x23);
		e.start = 0xf123;
		CHECK_EQ(ega_diffs(800, 600, 24, &e), 0);
	}
}

// A page flip as games do it: they wait for the retrace to begin, set the
// address of the page just drawn and draw in the other at once. So the address
// set in the retrace must show in the very next image, and none may change
// within one.
static void draw_lines(gfx_vga_t *v, unsigned from, unsigned to) {
	static uint32_t line[512];
	for (unsigned y = from; y < to; ++y) {
		gfx_vga_line(v, line, NULL, y);
	}
}

// Whether a retrace begins in that time (one that is on ends first).
static bool retrace_within(unsigned us) {
	const uint64_t end = pc_now_us + us;
	bool was = pc_vga_read(0x3da) & 8;
	while (pc_now_us < end) {
		pc_run(100);
		if (pc_halted()) {
			pc_now_us += 100;
		}
		const bool on = pc_vga_read(0x3da) & 8;
		if (on && !was) {
			return true;
		}
		was = on;
	}
	return false;
}

static void set_start(uint16_t start) {
	pc_vga_write(0x3d4, 0x0c);
	pc_vga_write(0x3d5, (uint8_t)(start >> 8));
	pc_vga_write(0x3d4, 0x0d);
	pc_vga_write(0x3d5, (uint8_t)start);
}

static void test_page_flip(void) {
	start_caller();
	ega_set(&ega_modes[0]);
	gfx_vga_t *v = pc_video(800, 600, 24); // the image: lines 88 to 487
	uint16_t shown = 0;
	draw_lines(v, 0, 600);
	CHECK(pc_vga_read(0x3da) & 8); // by the picture's frames from here, at once
	for (unsigned i = 0; i < 6; ++i) {
		const uint16_t next = shown ? 0 : 0x2000;
		set_start(next); // in the retrace
		draw_lines(v, 0, 89);
		CHECK_EQ(v->packed.start, next);
		CHECK(!retrace_within(8000));
		set_start(0x1234); // in the middle of the image: not in this one
		draw_lines(v, 89, 487);
		CHECK_EQ(v->packed.start, next);
		CHECK(!retrace_within(4000));
		draw_lines(v, 487, 488); // its last line
		CHECK(pc_vga_read(0x3da) & 8);
		draw_lines(v, 488, 576);
		shown = next;
	}
	// No picture at all: by the clock again.
	CHECK(retrace_within(60000));
	CHECK(retrace_within(30000));
}

// Colors changed while the picture stays: a palette register, a DAC
// register, and planes switched off (AR12h).
static void test_ega_colors(void) {
	start_caller();
	for (unsigned i = 0; i < EGA_MODES; ++i) {
		const ega_mode_t *m = &ega_modes[i];
		ega_view_t e = ega_view(m);
		ega_set(m);
		noise();
		int10(0x1000, 0x0409, 0, 0); // color 9: red
		e.colors[9] = ega_rgb565(ega_color(4));
		CHECK_EQ(ega_diffs(800, 600, 24, &e), 0);
		int10(0x1010, 0x0001, 0x2010, 0x3000); // color 1's DAC register
		e.colors[1] = ega_rgb565(0x302010);
		CHECK_EQ(ega_diffs(800, 600, 24, &e), 0);
		int10(0x1000, 0x0512, 0, 0); // planes 0 and 2
		ega_view_t two = e;
		for (unsigned c = 0; c < 16; ++c) {
			two.colors[c] = e.colors[c & 5];
		}
		CHECK_EQ(ega_diffs(800, 600, 24, &two), 0);
		int10(0x1000, 0x0f12, 0, 0);
		CHECK_EQ(ega_diffs(800, 600, 24, &e), 0);
	}
}

// ---- VGA's 256 colors: mode 13h by the BIOS (bd adn.5.12), mode X by the
// registers, and their pictures (adn.5.13)

// Pixels of both, in the planes as vga.c keeps them: four to an address,
// plane 0's the first; mode 13h's CPU addresses are then pc_vram's bytes.
typedef struct {
	unsigned w, start, stride; // start and stride in addresses
	uint16_t colors[256];
} view_256_t;

static uint16_t color_256(const void *ctx, unsigned x, unsigned y) {
	const view_256_t *v = ctx;
	return v->colors[pc_vram[((v->start + y * v->stride + x / 4) & 0xffff) * 4 + x % 4]];
}

static unsigned diffs_256(unsigned w, unsigned h, unsigned bottom, const view_256_t *v, unsigned lines) {
	const model_t model = {v->w, lines, 2, lines <= 240 ? 2 : 1, color_256, v};
	return frame_diffs(w, h, bottom, &model);
}

static view_256_t view_256(unsigned w) { // the DAC's colors, as they are
	view_256_t v = {.w = w, .stride = w / 4};
	for (unsigned c = 0; c < 256; ++c) {
		v.colors[c] = ega_rgb565(dac_reg((uint8_t)c));
	}
	return v;
}

static unsigned bytes_diffs(const char *what) { // planes, 13h's 64 KB
	static const ega_mode_t mode13 = {.mode = 0x13};
	return planes_diffs(&mode13, what);
}

static void test_vga_13h(void) {
	start_caller();
	noise();
	int10(0x0013, 0, 0, 0);
	memset(planes, 0, 0x10000); // what chain 4 reaches: the rest stays
	CHECK_EQ(bytes_diffs("cleared"), 0);
	CHECK_EQ(int10(0x0f00, 0xffff, 0, 0).ax, 0x2813);
	CHECK_EQ(ram16(0x44a), 40);
	CHECK_EQ(*pc_ram_at(0x484), 24);
	CHECK_EQ(ram16(0x485), 8);
	CHECK_EQ(pc_vga_read(0x3cc), 0x63);
	CHECK_EQ(seq_reg(1), 0x01);
	CHECK_EQ(seq_reg(2), 0x0f);
	CHECK_EQ(seq_reg(4), 0x0e); // chain 4
	CHECK_EQ(gc_reg(5), 0x40);  // 256 colors
	CHECK_EQ(gc_reg(6), 0x05);
	CHECK_EQ(crtc_reg(0x09), 0x41); // each line twice
	CHECK_EQ(crtc_reg(0x13), 0x28);
	CHECK_EQ(crtc_reg(0x14), 0x40); // double words
	CHECK_EQ(attr_reg(0x10), 0x41);
	for (unsigned c = 0; c < 16; ++c) { // the sixteen, then sixteen grays
		CHECK_EQ(attr_reg((uint8_t)c), c);
		CHECK_EQ(dac_reg((uint8_t)c), ega_color(c));
		const uint32_t gray = dac_reg((uint8_t)(16 + c));
		CHECK_EQ(gray, (gray & 0xff) * 0x010101);
	}

	noise();
	static const uint16_t at[][2] = {{0, 0}, {319, 0}, {0, 199}, {319, 199}, {161, 100}};
	for (unsigned k = 0; k < 5; ++k) {
		for (unsigned c = 0; c < 256; c += 51) { // bit 7 is a color's, no exclusive or
			int10((uint16_t)(0x0c00 | c), 0, at[k][0], at[k][1]);
			CHECK_EQ(int10(0x0d00, 0, at[k][0], at[k][1]).ax & 0xff, c);
			planes[at[k][1] * 320 + at[k][0]] = (uint8_t)c;
		}
	}
	CHECK_EQ(bytes_diffs("pixels"), 0);

	int10(0x0200, 0, 0, 0x0305); // a character, row 3, column 5
	int10(0x0941, 0x00c8, 1, 0);
	const uint8_t *glyph = pc_ram_at(ram16(0x43 * 4 + 2) * 16u + ram16(0x43 * 4) + 'A' * 8);
	for (unsigned i = 0; i < 64; ++i) {
		planes[(24 + i / 8) * 320 + 40 + i % 8] = glyph[i / 8] >> (7 - i % 8) & 1 ? 0xc8 : 0;
	}
	CHECK_EQ(int10(0x0800, 0, 0, 0).ax & 0xff, 'A');
	CHECK_EQ(bytes_diffs("character"), 0);

	int10(0x0601, 0x9c00, 0x0000, 0x1827); // the screen, up a row
	memmove(planes, planes + 2560, 320 * 192);
	memset(planes + 320 * 192, 0x9c, 2560);
	CHECK_EQ(bytes_diffs("up"), 0);
	int10(0x0701, 0x3300, 0x0204, 0x0609); // a window, down
	for (unsigned y = 55; y >= 16; --y) {
		if (y >= 24) {
			memcpy(planes + y * 320 + 32, planes + (y - 8) * 320 + 32, 48);
		} else {
			memset(planes + y * 320 + 32, 0x33, 48);
		}
	}
	CHECK_EQ(bytes_diffs("window down"), 0);
}

// Mode 13h's picture: the BIOS's 256 colors as blocks, then noise at each
// output size, and the colors changed under it.
static void test_vga_13h_picture(void) {
	start_caller();
	int10(0x0013, 0, 0, 0);
	for (unsigned c = 0; c < 256; ++c) {
		const unsigned row = c / 16 + 4, col = c % 16 * 2 + 4;
		int10(0x0600, (uint16_t)(c << 8), (uint16_t)(row << 8 | col), (uint16_t)(row << 8 | (col + 1)));
	}
	memcpy(pc_ram_at(CALL_DATA), "256 colors", 10);
	int10(0x1300, 0x000f, 10, 0x0204);
	view_256_t v = view_256(320);
	CHECK_EQ(diffs_256(1024, 600, 24, &v, 200), 0);
	CHECK_EQ(frame_hash, 0x5aff1b1cdec817c9u);
	save_picture("vga-13h");
	noise();
	CHECK_EQ(diffs_256(640, 480, 20, &v, 200), 0);
	CHECK_EQ(diffs_256(720, 400, 16, &v, 200), 0);
	CHECK_EQ(diffs_256(720, 576, 23, &v, 200), 0);
	CHECK_EQ(diffs_256(800, 600, 24, &v, 200), 0);
	CHECK_EQ(diffs_256(1024, 600, 24, &v, 200), 0);

	uint8_t *data = pc_ram_at(CALL_DATA); // a fade's: all of the DAC
	for (unsigned i = 0; i < 768; ++i) {
		data[i] = (uint8_t)(i * 7 % 64);
	}
	int10(0x1012, 0, 256, CALL_DATA);
	for (unsigned c = 0; c < 256; ++c) {
		v.colors[c] = ega_rgb565((uint32_t)data[c * 3] << 16 | (uint32_t)data[c * 3 + 1] << 8 | data[c * 3 + 2]);
	}
	CHECK_EQ(diffs_256(800, 600, 24, &v, 200), 0);
	int10(0x1018, 0x003f, 0, 0); // the DAC's mask
	view_256_t masked = v;
	for (unsigned c = 0; c < 256; ++c) {
		masked.colors[c] = v.colors[c & 0x3f];
	}
	CHECK_EQ(diffs_256(800, 600, 24, &masked, 200), 0);

	// To sixteen colors and back: the two share a table.
	int10(0x0012, 0, 0, 0);
	noise();
	const ega_view_t e = ega_view(&ega_modes[3]);
	CHECK_EQ(ega_diffs(800, 600, 24, &e), 0);
	int10(0x0013, 0, 0, 0);
	noise();
	v = view_256(320);
	CHECK_EQ(diffs_256(800, 600, 24, &v, 200), 0);
	int10(0x0012, 0, 0, 0); // the same sixteen as the last time
	noise();
	CHECK_EQ(ega_diffs(800, 600, 24, &e), 0);
}

static void set_reg(uint16_t port, uint8_t index, uint8_t v) {
	pc_vga_write(port, index);
	pc_vga_write(port + 1u, v);
}

// Mode X as programs make it from 13h: chain 4 off, bytes for the CRTC,
// 240 lines of its own timing. Then its pages, and 360 x 480.
static void test_vga_mode_x(void) {
	start_caller();
	int10(0x0013, 0, 0, 0);
	const view_256_t dac = view_256(320);
	set_reg(0x3c4, 4, 0x06);
	set_reg(0x3d4, 0x14, 0x00);
	set_reg(0x3d4, 0x17, 0xe3);
	pc_vga_write(0x3c2, 0xe3);
	static const uint8_t crtc[][2] = {{0x11, 0x2c}, {0x06, 0x0d}, {0x07, 0x3e}, {0x10, 0xea}, {0x11, 0xac},
		{0x12, 0xdf}, {0x15, 0xe7}, {0x16, 0x06}};
	for (unsigned i = 0; i < sizeof crtc / sizeof crtc[0]; ++i) {
		set_reg(0x3d4, crtc[i][0], crtc[i][1]);
	}
	noise();
	view_256_t v = dac;
	CHECK_EQ(diffs_256(640, 480, 20, &v, 240), 0);
	CHECK_EQ(diffs_256(800, 600, 24, &v, 240), 0);
	CHECK_EQ(diffs_256(1024, 600, 24, &v, 240), 0);
	// The CPU's side: address 80 y + x / 4, the plane by the map mask.
	set_reg(0x3c4, 2, 1 << (201 % 4));
	pc_vga_mem_write(0xa0000 + 100 * 80 + 201 / 4, 0x2c);
	planes[(100 * 80 + 201 / 4) * 4 + 201 % 4] = 0x2c;
	CHECK_EQ(bytes_diffs("mode X pixel"), 0);
	set_reg(0x3c4, 2, 0x0f); // and four at once
	pc_vga_mem_write(0xa0000 + 0x4b00, 0x51);
	memset(&planes[0x4b00 * 4], 0x51, 4);
	CHECK_EQ(bytes_diffs("mode X four pixels"), 0);
	for (unsigned page = 0x4b00; page < 0x10000; page += 0x4b00) { // the last goes over the end
		set_reg(0x3d4, 0x0c, (uint8_t)(page >> 8));
		set_reg(0x3d4, 0x0d, (uint8_t)page);
		v.start = page;
		CHECK_EQ(diffs_256(800, 600, 24, &v, 240), 0);
	}
	// 360 pixels: 90 columns, 28 MHz; 480 lines, each once.
	pc_vga_write(0x3c2, 0xe7);
	set_reg(0x3d4, 0x11, 0x2c);
	set_reg(0x3d4, 0x01, 0x59);
	set_reg(0x3d4, 0x13, 0x2d);
	set_reg(0x3d4, 0x09, 0x40);
	v.w = 360;
	v.stride = 90;
	CHECK_EQ(diffs_256(800, 600, 24, &v, 480), 0);
	CHECK_EQ(diffs_256(1024, 600, 24, &v, 480), 0);
}

// Ctrl+Alt+Del: SeaBIOS asks the keyboard controller for a reset, then
// triple-faults; either way the machine starts again (it once aborted).
// ---- the split screen and panning (bd adn.5.7, adn.5.14)

typedef struct {
	uint8_t mode, bpp, per;         // bits a pixel, 0: text; pixels an address
	uint8_t char_h, doubled;        // lines of a row; whether each is shown twice
	uint16_t w, h, xs;
	uint32_t stride, bank;          // addresses a row; CGA's bank
} moved_mode_t;

typedef struct {
	const moved_mode_t *m;
	unsigned start, bytes, row, pan, compare; // pan: AR13h's
	bool fixed;                               // AR10h bit 5: nothing below the split pans
	const gfx_vga_t *v;                       // its colors, tested elsewhere
} moved_t;

// The color a VGA would show at (x, y), from its memory and what the test set.
static uint16_t moved_color(const void *ctx, unsigned x, unsigned y) {
	const moved_t *k = ctx;
	const moved_mode_t *m = k->m;
	const unsigned ys = m->doubled ? 2 : 1;
	const bool below = y * ys > k->compare;
	const unsigned line = below ? y - (k->compare / ys + 1) : y + k->row;
	if (!below || !k->fixed) {
		x += m->bpp == 8 ? k->pan / 2 : m->per == 9 ? (k->pan + 1) % 9 : k->pan;
	}
	uint32_t a = (below ? 0 : k->start) + (below && k->fixed ? 0 : k->bytes) + line / m->char_h * m->stride + x / m->per;
	const unsigned in = line % m->char_h, at = x % m->per;
	if (m->bank) {
		a = (a & (m->bank - 1)) | (in & 1 ? m->bank : 0);
	}
	const uint8_t *b = &pc_vram[(a & 0xffff) * 4];
	switch (m->bpp) {
	case 0: {
		const unsigned glyph = pc_vram[(b[0] * 32u + in) * 4 + 2];
		const bool on = at < 8 ? glyph >> (7 - at) & 1 : b[0] >= 0xc0 && b[0] <= 0xdf && (glyph & 1);
		return (uint16_t)k->v->text.colors[on ? b[1] & 15 : b[1] >> 4];
	}
	case 2:
		return (uint16_t)k->v->packed.colors[b[at / 4] >> (6 - at % 4 * 2) & 3];
	case 4: {
		unsigned c = 0;
		for (unsigned p = 0; p < 4; ++p) {
			c |= (b[p] >> (7 - at) & 1u) << p;
		}
		return (uint16_t)k->v->packed.colors[c];
	}
	default:
		return (uint16_t)k->v->packed.pairs[b[at]];
	}
}

static unsigned moved_diffs(moved_t *k, unsigned w, unsigned h, unsigned bottom) {
	const moved_mode_t *m = k->m;
	set_reg(0x3d4, 0x0c, (uint8_t)(k->start >> 8));
	set_reg(0x3d4, 0x0d, (uint8_t)k->start);
	set_reg(0x3d4, 0x08, (uint8_t)(k->bytes << 5 | k->row));
	set_reg(0x3d4, 0x11, crtc_reg(0x11) & 0x7f); // CR07h can be written
	set_reg(0x3d4, 0x18, (uint8_t)k->compare);
	set_reg(0x3d4, 0x07, (uint8_t)((crtc_reg(7) & ~0x10) | (k->compare >> 4 & 0x10)));
	set_reg(0x3d4, 0x09, (uint8_t)((crtc_reg(9) & ~0x40) | (k->compare >> 3 & 0x40)));
	(void)pc_vga_read(0x3da);
	pc_vga_write(0x3c0, 0x13);
	pc_vga_write(0x3c0, (uint8_t)k->pan);
	const uint8_t control = attr_reg(0x10);
	(void)pc_vga_read(0x3da);
	pc_vga_write(0x3c0, 0x10);
	pc_vga_write(0x3c0, (uint8_t)((control & ~0x20) | (k->fixed ? 0x20 : 0)));
	pc_vga_write(0x3c0, 0x20);
	k->v = pc_video(w, h, bottom);
	return frame_diffs(w, h, bottom, &(model_t){m->w, m->h, m->xs, m->doubled ? 2 : 1, moved_color, k});
}

static void test_moved(void) {
	static const moved_mode_t moved_modes[] = {
		{0x01, 0, 9, 16, 0, 360, 400, 2, 40, 0}, {0x03, 0, 9, 16, 0, 720, 400, 1, 80, 0},
		{0x04, 2, 8, 2, 1, 320, 200, 2, 40, 0x1000}, {0x0d, 4, 8, 1, 1, 320, 200, 2, 40, 0},
		{0x0e, 4, 8, 1, 1, 640, 200, 1, 80, 0}, {0x10, 4, 8, 1, 0, 640, 350, 1, 80, 0},
		{0x12, 4, 8, 1, 0, 640, 480, 1, 80, 0}, {0x13, 8, 4, 2, 0, 320, 400, 2, 80, 0},
	};
	start_caller();
	for (unsigned i = 0; i < sizeof moved_modes / sizeof moved_modes[0]; ++i) {
		const moved_mode_t *m = &moved_modes[i];
		const int before = test_failures;
		int10(m->mode, 0, 0, 0);
		int10(0x0100, 0, 0x2000, 0); // no cursor
		int10(0x1003, 0, 0, 0);      // attribute bit 7 is a color
		uint32_t v = 0x2545f491;
		for (uint32_t a = 0; a < 0x10000; ++a) {
			v ^= v << 13;
			v ^= v >> 17;
			v ^= v << 5;
			memcpy(&pc_vram[a * 4], &v, m->bpp ? 4 : 2); // the fonts stay
		}
		const unsigned none = m->per == 9 ? 8 : 0, most = m->bpp == 8 ? 6 : 7, last = m->h * (m->doubled ? 2u : 1u) - 1;
		moved_t k = {.m = m, .compare = 0x3ff, .pan = none};
		CHECK_EQ(moved_diffs(&k, 800, 600, 24), 0);
		for (unsigned pan = 0; pan <= most; ++pan) { // each step of a smooth scroll
			if (m->bpp != 8 || pan % 2 == 0) {
				k.pan = pan;
				CHECK_EQ(moved_diffs(&k, 800, 600, 24), 0);
			}
		}
		k.start = 0x0321;
		for (unsigned fixed = 0; fixed < 2; ++fixed) {
			static const uint16_t compares[] = {0, 1, 100, 198, 199, 255, 256, 319};
			k.fixed = fixed;
			for (unsigned c = 0; c < sizeof compares / sizeof compares[0]; ++c) {
				k.compare = compares[c];
				k.bytes = c & 3;
				k.pan = c % 3 ? 2 * (c % 3) : none;
				k.row = c % m->char_h;
				CHECK_EQ(moved_diffs(&k, 800, 600, 24), 0);
			}
		}
		k.compare = last - 1; // the last line alone
		CHECK_EQ(moved_diffs(&k, 1024, 768, 24), 0);
		k.compare = last;
		CHECK_EQ(moved_diffs(&k, 1024, 768, 24), 0);
		if (test_failures != before) {
			fprintf(stderr, "  ^ mode %02x\n", m->mode);
		}
	}
}

// A program that waits for the retrace sees it at the first read after core 1
// has counted it, not up to a slice of instructions later: the next image's
// first line may be 9 lines' time away (bd ctn).
static void test_retrace_read(void) {
	start_caller();
	int10(0x000d, 0, 0, 0);
	gfx_vga_t *v = pc_video(720, 400, 0);
	pc_now_us += 100000; // any retrace by the clock is over at the second read
	(void)pc_vga_read(0x3da);
	for (unsigned i = 0; i < 3; ++i) {
		pc_now_us += 1000;
		(void)pc_vga_read(0x3da);
		pc_now_us += 1000;
		(void)pc_vga_read(0x3da);
		CHECK_EQ(pc_vga_read(0x3da) & 8, 0);
		++v->retraces;
		CHECK_EQ(pc_vga_read(0x3da) & 9, 9);
	}
}

// The text cursor in a scrolled image and below its split.
static void test_moved_cursor(void) {
	start_caller();
	int10(0x0003, 0, 0, 0);
	set_reg(0x3d4, 0x0d, 160);  // from the third row on
	set_reg(0x3d4, 0x18, 0x9f); // ten rows, then the memory's start
	set_reg(0x3d4, 0x07, crtc_reg(7) & ~0x10);
	set_reg(0x3d4, 0x09, crtc_reg(9) & ~0x40);
	set_reg(0x3d4, 0x0e, 0);
	set_reg(0x3d4, 0x0f, 165);
	const gfx_vga_text_t *t = &pc_video(800, 600, 24)->text;
	CHECK_EQ(t->view.split, 160);
	CHECK_EQ(t->cursor_row, 0);
	CHECK_EQ(t->cursor_col, 5);
	CHECK_EQ(t->split_cursor_row, 2);
	CHECK_EQ(t->split_cursor_col, 5);
}

static void test_ctrl_alt_del(void) {
	uint8_t mbr[512] = {0};
	memcpy(mbr, echo, sizeof echo);
	mbr[510] = 0x55;
	mbr[511] = 0xaa;
	pc_card(mbr, 6000);
	pc_start(0);
	CHECK(pc_run_until("BOOTED FROM C: ", 30));
	pc_press(0x1b); // X
	CHECK(pc_run_until("BOOTED FROM C: x", 2));
	static const uint8_t chord[] = {0xe0, 0xe2, 0x4c}; // left Ctrl, left Alt, Delete
	for (unsigned i = 0; i < sizeof chord; ++i) {
		pc_key(NULL, &(key_event_t){.usage = chord[i], .down = true});
	}
	for (unsigned i = sizeof chord; i-- > 0;) {
		pc_key(NULL, &(key_event_t){.usage = chord[i], .down = false});
	}
	CHECK(pc_run_until("BOOTED FROM C:  ", 30)); // the x gone: booted again
}

// Text typed at the keyboard: letters (as capitals: no Shift), digits,
// space, / . : and Enter ('\r').
static void type(const char *s) {
	for (; *s; ++s) {
		uint8_t usage = *s == '\r' ? 0x28 : *s == ' ' ? 0x2c : *s >= '1' && *s <= '9' ? (uint8_t)(0x1e + *s - '1')
			: *s == '0' ? 0x27 : *s == '/' ? 0x38 : *s == '.' ? 0x37 : *s == ':' ? 0x33 : (uint8_t)(0x04 + (*s | 0x20) - 'a');
		pc_key(NULL, &(key_event_t){.usage = 0xe1, .down = *s == ':'}); // Shift
		pc_press(usage);
		pc_key(NULL, &(key_event_t){.usage = 0xe1, .down = false});
		for (int i = 0; i < 3; ++i) {
			pc_run(10000);
			pc_now_us += 2000;
		}
	}
}

// FreeDOS from our small boot disk (test/freedos/mkboot.py, out of the
// LiteUSB zip): the kernel, FreeCOM, AUTOEXEC.BAT, the prompt, and DIR.
static void test_dos(void) {
	if (!pc_card_image(PC_DOS_IMG, "DOS")) {
		CHECK(!"the FreeDOS boot disk");
		return;
	}
	pc_start(0);
	CHECK(pc_run_until("FreeDOS boot disk", 30));
	CHECK(pc_run_until("C:\\>", 10));
	type("DIR\r");
	CHECK(pc_run_until("7 file(s)", 10));
	CHECK(pc_run_until("COMMAND  COM", 1));
	CHECK(!strstr(pc_text, "suspect partition")); // the disk's geometry is the drive's
}

// ---- floppies and D: (bd adn.3)

static const drives_geometry_t floppies[] = {
	DRIVES_GEOMETRY("360", "", 40, 2, 9, 512, 1, true), DRIVES_GEOMETRY("720", "", 80, 2, 9, 512, 1, true),
	DRIVES_GEOMETRY("1.2", "", 80, 2, 15, 512, 1, true), DRIVES_GEOMETRY("1.44", "", 80, 2, 18, 512, 1, true),
};
#define A_DRIVE 2
#define B_DRIVE 3
static uint8_t floppy[2880 * 512];

// A floppy with DOS's file system, or its sectors numbered.
static uint32_t make_floppy(const drives_geometry_t *g, bool dos_disk, uint8_t seed) {
	memset(floppy, 0, sizeof floppy);
	for (uint32_t s = 0; s < g->size / 512; ++s) {
		if (dos_disk) {
			pc_fat12_fresh(g, s, floppy + s * 512);
		} else {
			for (unsigned i = 0; i < 512; ++i) {
				floppy[s * 512 + i] = (uint8_t)(s * 3 + i * 7 + (s >> 8) + seed);
			}
		}
	}
	return g->size;
}

// The boot sector's INT 10h made another.
static regs_t bios_call(uint8_t n, uint16_t ax, uint16_t bx, uint16_t cx, uint16_t dx) {
	uint8_t *number = pc_ram_at(0x7c00 + 35);
	CHECK_EQ(number[-1], 0xcd);
	*number = n;
	const regs_t r = int10(ax, bx, cx, dx);
	*number = 0x10;
	return r;
}

// INT 13h on unit: AH's answer (0: done).
static unsigned disk_call(uint8_t ah, uint8_t count, uint32_t buffer, unsigned c, unsigned h, unsigned s, uint8_t unit) {
	return bios_call(0x13, (uint16_t)(ah << 8 | count), (uint16_t)buffer, (uint16_t)(c << 8 | s),
		(uint16_t)(h << 8 | unit)).ax >> 8;
}

// Set-up's new images: a floppy with DOS's file system, a hard disk of its
// full size, blank where a partition table goes (bd adn.3.3).
// How far a new image is: never back, never far at once, to the end.
typedef struct {
	unsigned calls, percent, most;
	bool back;
} steps_t;

static void new_image_step(void *ctx, uint32_t done, uint32_t total) {
	steps_t *s = ctx;
	const unsigned percent = (unsigned)((uint64_t)done * 100 / total);
	s->back |= percent < s->percent;
	s->most = percent - s->percent > s->most ? percent - s->percent : s->most;
	s->percent = percent;
	++s->calls;
}

static void test_new_images(void) {
	static const drives_geometry_t sizes[] = {
		DRIVES_GEOMETRY("1.44 MB floppy", "", 80, 2, 18, 512, 1, true),
		{"20 MB hard disk", "", 40, 16, 63, 512, 1, false, 40u * 16 * 63 * 512, false, true, 0, false, 0, 0, false},
	};
	static const drives_slot_t slot[] = {{"A", DRIVES_TAKES(1) | DRIVES_TAKES(2), .unit = 0}};
	static const drives_config_t config = {.dir = "/LETNIPC", .ext = "IMG", .drives = 1, .formats = 2,
		.geometry = sizes, .slots = slot, .fresh = pc_fat12_fresh};
	static uint8_t buf[4096];
	CHECK(pc_card_image(PC_DOS_IMG, "DOS"));
	drives_init(&config);
	make_floppy(&floppies[3], true, 0);
	CHECK_EQ(drives_create("NEWA", 1, buf, sizeof buf, NULL, NULL), DRIVES_OK);
	steps_t steps = {0};
	CHECK_EQ(drives_create("NEWC", 2, buf, sizeof buf, new_image_step, &steps), DRIVES_OK);
	CHECK(steps.calls >= 5 + 256 && !steps.back && steps.most <= 5); // its clusters 4 MB at a time, then 1 MB written
	CHECK_EQ(steps.percent, 100);
	CHECK_EQ(drives_mount(0, "NEWA"), DRIVES_OK);
	uint8_t s[512];
	bool same = true;
	for (uint32_t k = 0; k < 2880; ++k) {
		same &= drives_read_lba(0, k, 1, s) == DRIVES_ST_OK && memcmp(s, floppy + k * 512, 512) == 0;
	}
	CHECK(same);
	CHECK_EQ(drives_mount(0, "NEWC"), DRIVES_OK);
	CHECK_EQ(drives_format(0), 2);
	CHECK_EQ(drives_read_lba(0, 0, 1, s), DRIVES_ST_OK);
	CHECK(!s[0] && !s[510] && !s[511]);
	CHECK_EQ(drives_write_lba(0, 40u * 16 * 63 - 1, 1, s), DRIVES_ST_OK); // its last sector
	CHECK(drives_read_lba(0, 40u * 16 * 63, 1, s) != DRIVES_ST_OK);
}

// INT 13h reaches all of a disk of more than 1024 cylinders x 16 heads x 63
// (504 MB): the last sector it offers is near the image's end, and is that
// one. It offered 504 MB, and DOS's cylinder 1024 came out as 0 (bd adn.33).
static void test_large_disk(void) {
	static const uint8_t code[] = {
		0x31, 0xc0, 0x8e, 0xd8,       // xor ax, ax; mov ds, ax
		0xb4, 0x08, 0xb2, 0x80,       // mov ah, 8; mov dl, 80h: its geometry
		0xcd, 0x13,                   // int 13h
		0x89, 0x0e, 0x00, 0x06,       // mov [600h], cx
		0x89, 0x16, 0x02, 0x06,       // mov [602h], dx
		0x31, 0xc0, 0x8e, 0xc0,       // xor ax, ax; mov es, ax
		0xbb, 0x00, 0x7c,             // mov bx, 7C00h
		0xb2, 0x80,                   // mov dl, 80h
		0xb8, 0x01, 0x03,             // mov ax, 301h: this sector there
		0xcd, 0x13,                   // int 13h
		0x0f, 0x92, 0x06, 0x04, 0x06, // setc [604h]
		0xc6, 0x06, 0x05, 0x06, 0x5a, // mov byte [605h], 5Ah
		0xfa, 0xf4, 0xeb, 0xfd,       // cli; hlt; jmp to the hlt
	};
	static const uint32_t sizes[] = {500u * 2048, 600u * 2048, 2000u * 2048};
	uint8_t mbr[512] = {0};
	memcpy(mbr, code, sizeof code);
	mbr[510] = 0x55;
	mbr[511] = 0xaa;
	for (unsigned i = 0; i < sizeof sizes / sizeof sizes[0]; ++i) {
		pc_card_large(mbr, sizes[i]);
		pc_start(0);
		const uint8_t *ram = pc_ram_at(0x600);
		const uint64_t end = pc_now_us + 30000000;
		while (ram[5] != 0x5a && pc_now_us < end) {
			pc_run(1000);
		}
		CHECK_EQ(ram[5], 0x5a);
		CHECK_EQ(ram[4], 0);
		const uint32_t cylinder = ram[1] | (ram[0] & 0xc0u) << 2, heads = ram[3] + 1u, sector = ram[0] & 63u;
		const uint32_t lba = (cylinder * heads + ram[3]) * 63 + sector - 1;
		CHECK_EQ(sector, 63);
		CHECK(lba < sizes[i] && lba + 3 * heads * 63 > sizes[i]);
		uint8_t s[512];
		CHECK_EQ(drives_read_lba(0, lba, 1, s), DRIVES_ST_OK);
		CHECK(memcmp(s, mbr, 512) == 0);
	}
}

static void test_floppy_boot(void) {
	uint8_t mbr[512] = {0};
	pc_card(mbr, 2100); // C: is no system
	make_floppy(&floppies[3], true, 0);
	memset(floppy, 0, 510);
	memcpy(floppy, echo, sizeof echo);
	pc_floppies = true;
	pc_add_image(A_DRIVE, "BOOTA", floppy, floppies[3].size);
	pc_start(0);
	CHECK(pc_run_until("BOOTED FROM C: ", 30)); // its message
	// A new blank one says what it is.
	pc_add_image(A_DRIVE, "BLANK", floppy, make_floppy(&floppies[0], true, 0));
	pc_start(0);
	CHECK(pc_run_until("Not a system disk", 30));
	pc_floppies = false;
}

// Every size in either drive: whole tracks read and written, a track
// formatted, disks changed under the BIOS, none in the drive.
static void test_floppy_bios(void) {
	pc_floppies = true;
	start_caller();
	const uint32_t buf = 0x9000;
	static const char *const names[] = {"D360", "D720", "D12", "D144"};
	for (unsigned i = 0; i < 8; ++i) {
		const drives_geometry_t *g = &floppies[i & 3];
		const uint8_t unit = i >> 2;
		const unsigned drive = A_DRIVE + unit, n = g->sectors;
		pc_add_image(drive, names[i & 3], floppy, make_floppy(g, false, (uint8_t)i));
		CHECK_EQ(disk_call(0x15, 0, 0, 0, 0, 0, unit), 2); // has a change line
		CHECK_EQ(disk_call(0x16, 0, 0, 0, 0, 0, unit), 6); // on
		CHECK_EQ(disk_call(2, 1, buf, 0, 0, 1, unit), 6);  // told once
		CHECK_EQ(disk_call(0x16, 0, 0, 0, 0, 0, unit), 0);
		static const unsigned heads[] = {0, 1, 0, 1};
		const unsigned cylinders[] = {0, 0, 1, g->tracks - 1u};
		for (unsigned t = 0; t < 4; ++t) {
			const uint32_t lba = (cylinders[t] * 2 + heads[t]) * n;
			memset(pc_ram_at(buf), 0, 18 * 512);
			CHECK_EQ(disk_call(2, (uint8_t)n, buf, cylinders[t], heads[t], 1, unit), 0);
			CHECK(memcmp(pc_ram_at(buf), floppy + lba * 512, n * 512) == 0);
			CHECK_EQ(disk_call(2, 1, buf, cylinders[t], heads[t], n, unit), 0); // the last sector alone
			CHECK(memcmp(pc_ram_at(buf), floppy + (lba + n - 1) * 512, 512) == 0);
		}
		// Written, the image has it, and its neighbors as they were.
		memset(pc_ram_at(buf), 0x5a, 3 * 512);
		CHECK_EQ(disk_call(3, 3, buf, 5, 1, 4, unit), 0);
		uint8_t s[512];
		const uint32_t at = (5 * 2 + 1) * n + 3;
		for (uint32_t k = at - 1; k <= at + 3; ++k) {
			CHECK_EQ(drives_read_lba(drive, k, 1, s), DRIVES_ST_OK);
			CHECK(k >= at && k < at + 3 ? s[0] == 0x5a && s[511] == 0x5a : memcmp(s, floppy + k * 512, 512) == 0);
		}
		// A track formatted: its sectors' C, H, R, N.
		for (unsigned k = 0; k < n; ++k) {
			memcpy(pc_ram_at(buf + k * 4), (const uint8_t[]){7, 0, (uint8_t)(k + 1), 2}, 4);
		}
		CHECK_EQ(disk_call(5, (uint8_t)n, buf, 7, 0, 1, unit), 0);
		CHECK_EQ(drives_read_lba(drive, 7 * 2 * n + n - 1, 1, s), DRIVES_ST_OK);
		CHECK(s[0] == 0xf6 && s[511] == 0xf6);
		CHECK_EQ(drives_read_lba(drive, (7 * 2 + 1) * n, 1, s), DRIVES_ST_OK);
		CHECK(memcmp(s, floppy + (7 * 2 + 1) * n * 512, 512) == 0);
		if (n < 18) { // past the track's end
			CHECK(disk_call(2, 1, buf, 0, 0, n + 1, unit) != 0);
		}
		drives_unmount(drive);
		CHECK_EQ(disk_call(2, 1, buf, 0, 0, 1, unit), 0x80); // no disk: not ready
	}
	CHECK_EQ(bios_call(0x11, 0, 0, 0, 0).ax & 0xc1, 0x41); // two drives
	pc_floppies = false;
}

// The controller's registers by themselves: a reset's four interrupts to
// sense, a seek's end, the change line, a command that is none.
static void test_floppy_registers(void) {
	pc_card((const uint8_t[512]){0}, 2100);
	pc_floppies = true;
	pc_start(-1);
	pc_add_image(A_DRIVE, "D144", floppy, make_floppy(&floppies[3], false, 0));
	pc_fdc_write(0x3f2, 0x00);
	CHECK_EQ(pc_fdc_read(0x3f4), 0); // held in reset
	pc_fdc_write(0x3f2, 0x1c);       // A:'s motor
	for (unsigned u = 0; u < 4; ++u) {
		pc_fdc_write(0x3f5, 0x08);
		CHECK_EQ(pc_fdc_read(0x3f4), 0xd0);
		CHECK_EQ(pc_fdc_read(0x3f5), 0xc0 | u);
		CHECK_EQ(pc_fdc_read(0x3f5), 0);
		CHECK_EQ(pc_fdc_read(0x3f4), 0x80);
	}
	pc_fdc_write(0x3f5, 0x08); // none left
	CHECK_EQ(pc_fdc_read(0x3f5), 0x80);
	CHECK_EQ(pc_fdc_read(0x3f4), 0x80);
	CHECK_EQ(pc_fdc_read(0x3f7), 0x80); // a disk put in
	pc_fdc_write(0x3f5, 0x0f);
	CHECK_EQ(pc_fdc_read(0x3f4), 0x90);
	pc_fdc_write(0x3f5, 0);
	pc_fdc_write(0x3f5, 33);
	CHECK_EQ(pc_fdc_read(0x3f4), 0x10); // at work
	pc_run(5000);
	CHECK_EQ(pc_fdc_read(0x3f4), 0x80);
	pc_fdc_write(0x3f5, 0x08);
	CHECK_EQ(pc_fdc_read(0x3f5), 0x20);
	CHECK_EQ(pc_fdc_read(0x3f5), 33);
	CHECK_EQ(pc_fdc_read(0x3f7), 0); // the step took the change line back
	drives_unmount(A_DRIVE);
	CHECK_EQ(pc_fdc_read(0x3f7), 0x80);
	pc_fdc_write(0x3f5, 0x1f);
	CHECK_EQ(pc_fdc_read(0x3f5), 0x80);
	pc_floppies = false;
}

// FreeDOS with floppies as set-up makes them, one taken out for another,
// and a second hard disk.
#define NEXT(ok) \
	do { \
		const bool ok_ = (ok); \
		CHECK(ok_); \
		if (!ok_) { \
			return; /* the rest would only wait */ \
		} \
	} while (0)
static void floppy_dos(void) {
	if (!pc_card_image(PC_DOS_IMG, "DOS")) {
		CHECK(!"the FreeDOS boot disk");
		return;
	}
	static uint8_t second[8u << 20];
	FILE *f = fopen(PC_DOS_IMG, "rb");
	const uint32_t size = (uint32_t)fread(second, 1, sizeof second, f);
	fclose(f);
	pc_add_image(1, "SECOND", second, size);
	pc_clock_step_us = 40; // as dos()
	pc_floppies = true;
	pc_second = 1;
	pc_add_image(A_DRIVE, "D144", floppy, make_floppy(&floppies[3], true, 0));
	drives_unmount(A_DRIVE); // C: boots
	pc_start(0);
	NEXT(pc_run_until("C:\\>", 40));
	CHECK_EQ(drives_mount(A_DRIVE, "D144"), DRIVES_OK);
	type("COPY FDCONFIG.SYS A:ONE.TXT\r");
	NEXT(pc_run_until("=>> a:one.txt", 20));
	type("CLS\rDIR A:\r");
	NEXT(pc_run_until("1 file(s)", 20));
	NEXT(pc_run_until("1,457,1", 5)); // free, of 1.44 MB
	pc_add_image(A_DRIVE, "D360", floppy, make_floppy(&floppies[0], true, 0));
	type("CLS\rCOPY FDCONFIG.SYS A:TWO.TXT\r");
	NEXT(pc_run_until("=>> a:two.txt", 20));
	type("CLS\rDIR A:\r");
	NEXT(pc_run_until("1 file(s)", 20));
	NEXT(pc_run_until("361,", 5));
	CHECK(strstr(pc_text, "TWO") && !strstr(pc_text, "ONE"));
	type("CLS\rDIR D:\r");
	NEXT(pc_run_until("7 file(s)", 20));
}
#undef NEXT

static void test_floppy_dos(void) {
	floppy_dos();
	pc_floppies = false;
	pc_second = -1;
	pc_clock_step_us = 2;
}

// ---- sound (bd adn.6)

#define SOUND_RATE 32000u
static speaker_t sound_left, sound_right;
static int32_t heard[2][SOUND_RATE]; // the samples of the last listen
static uint64_t listen_from, listened; // us, samples since then

// The machine up, waiting for calls, its sound listened to.
static void start_sound(void) {
	speaker_init(&sound_left);
	speaker_init(&sound_right);
	pc_set_sound(&sound_left, &sound_right);
	pc_clock_step_us = 20;
	start_caller();
	speaker_init(&sound_left); // nobody listened while it started
	speaker_init(&sound_right);
	listen_from = pc_now_us;
	listened = 0;
}

static void end_sound(void) {
	pc_set_sound(NULL, NULL);
	pc_clock_step_us = 2;
}

// The next ms of it, as the mixer takes it. Returns the samples.
static unsigned listen(unsigned ms) {
	unsigned n = 0;
	const unsigned want = ms * (SOUND_RATE / 1000);
	while (n + 256 <= want) {
		while ((pc_now_us - listen_from) * SOUND_RATE / 1000000 < listened + 256) {
			pc_run(2000);
		}
		speaker_render(&sound_left, heard[0] + n, 256);
		speaker_render(&sound_right, heard[1] + n, 256);
		listened += 256;
		n += 256;
	}
	return n;
}

// Of samples from on: the tone's frequency by its rises through 0, and how
// far it goes.
static unsigned hertz(const int32_t *s, unsigned from, unsigned n) {
	unsigned rises = 0, first = 0, last = 0;
	for (unsigned i = from + 1; i < n; ++i) {
		if (s[i - 1] < 0 && s[i] >= 0) {
			first = rises++ ? first : i;
			last = i;
		}
	}
	return rises > 1 ? (rises - 1) * SOUND_RATE / (last - first) : 0;
}

static int32_t loudest(const int32_t *s, unsigned from, unsigned n) {
	int32_t most = 0;
	for (unsigned i = from; i < n; ++i) {
		most = abs(s[i]) > most ? abs(s[i]) : most;
	}
	return most;
}

static bool near(unsigned got, unsigned want) {
	const bool ok = got * 100 >= want * 98 && got * 100 <= want * 102;
	if (!ok) {
		fprintf(stderr, "%u, not %u\n", got, want);
	}
	return ok;
}

static void out(int port, uint8_t value) {
	pc_out(port, value);
}

static void test_speaker(void) {
	start_sound();
	listen(200);
	CHECK_EQ(loudest(heard[0], 3200, 6400), 0);
	out(0x43, 0xb6); // channel 2, a square wave
	static const unsigned tones[] = {100, 440, 1000, 4000};
	for (unsigned i = 0; i < 4; ++i) {
		const unsigned count = 1193182 / tones[i];
		out(0x42, (uint8_t)count);
		out(0x42, (uint8_t)(count >> 8));
		out(0x61, 3);
		unsigned n = listen(400);
		CHECK(near(hertz(heard[0], n / 2, n), tones[i]));
		CHECK(loudest(heard[0], n / 2, n) > SPEAKER_ONE / 3);
		CHECK(memcmp(heard[0], heard[1], n * sizeof heard[0][0]) == 0);
	}
	out(0x42, 20); // 60 kHz: nothing to hear
	out(0x42, 0);
	unsigned n = listen(400);
	CHECK(loudest(heard[0], n / 2, n) < 200);
	out(0x61, 0);
	n = listen(400);
	CHECK(loudest(heard[0], n / 2, n) < 200);
	// By bit 1 alone, every 2 ms or so: what the CPU does comes out.
	for (unsigned i = 0; i < 40; ++i) {
		out(0x61, i & 1 ? 2 : 0);
		pc_run(2000);
	}
	n = listen(40);
	CHECK(loudest(heard[0], 0, n) > SPEAKER_ONE / 3);
	end_sound();
}

static void dsp(uint8_t value) {
	CHECK(!(pc_in(0x22c) & 0x80));
	out(0x22c, value);
}

static void dsp_len(uint8_t cmd, unsigned transfers) {
	dsp(cmd);
	dsp((uint8_t)(transfers - 1));
	dsp((uint8_t)((transfers - 1) >> 8));
}

static void dsp_reset(void) {
	out(0x226, 1);
	out(0x226, 0);
	CHECK_EQ(pc_in(0x22e) & 0x80, 0x80);
	CHECK_EQ(pc_in(0x22a), 0xaa);
}

static uint8_t mixer_reg(uint8_t r) {
	out(0x224, r);
	return pc_in(0x225);
}

// An auto-initialized buffer for channel 1 or 5.
static void dma_buffer(unsigned channel, uint32_t at, unsigned bytes) {
	const unsigned n = channel < 4 ? bytes : bytes / 2;
	const uint32_t a = channel < 4 ? at : at >> 1;
	const int two = channel >= 4, base = two ? 0xc0 : 0, c = (int)(channel & 3) * 2;
	out(two ? 0xd4 : 0x0a, (uint8_t)(4 | (channel & 3)));
	out(two ? 0xd8 : 0x0c, 0);
	out(two ? 0xd6 : 0x0b, (uint8_t)(0x58 | (channel & 3)));
	out(base + (c << two), (uint8_t)a);
	out(base + (c << two), (uint8_t)(a >> 8));
	out(base + ((c + 1) << two), (uint8_t)(n - 1));
	out(base + ((c + 1) << two), (uint8_t)((n - 1) >> 8));
	out(two ? 0x8b : 0x83, (uint8_t)(at >> 16));
	out(two ? 0xd4 : 0x0a, (uint8_t)(channel & 3));
}

// Counts IRQ 5s at 4F0h, taking them at 22Eh and 22Fh.
static void count_irqs(void) {
	static const uint8_t handler[] = {
		0x50, 0x52, 0x1e,             // push ax, dx, ds
		0x31, 0xc0, 0x8e, 0xd8,       // xor ax, ax; mov ds, ax
		0xff, 0x06, 0xf0, 0x04,       // inc word [4F0h]
		0xba, 0x2e, 0x02, 0xec, 0x42, 0xec, // mov dx, 22Eh; in al, dx; inc dx; in al, dx
		0xb0, 0x20, 0xe6, 0x20,       // mov al, 20h; out 20h, al
		0x1f, 0x5a, 0x58, 0xcf,       // pop ds, dx, ax; iret
	};
	memcpy(pc_ram_at(0x7e00), handler, sizeof handler);
	set_ram16(0x0d * 4, 0x7e00);
	set_ram16(0x0d * 4 + 2, 0);
	set_ram16(0x4f0, 0);
	out(0x21, pc_in(0x21) & 0xdf);
}

#define SB_BUF 0x20000u

static void test_sb16(void) {
	start_sound();
	listen(100);
	dsp_reset();
	dsp(0xe1);
	CHECK_EQ(pc_in(0x22a), 4);
	CHECK_EQ(pc_in(0x22a), 5);
	dsp(0xe0);
	dsp(0x55);
	CHECK_EQ(pc_in(0x22a), 0xaa);
	CHECK_EQ(pc_in(0x22e) & 0x80, 0);
	CHECK_EQ(mixer_reg(0x80), 2);
	CHECK_EQ(mixer_reg(0x81), 0x22);
	count_irqs();

	// Every way to play a tone: 8 and 16 bits, mono and stereo (left 500 Hz,
	// right 1000), the older commands and the 16's.
	static const struct {
		uint8_t cmd, mode;
		bool wide, stereo, is_signed;
		unsigned rate;
	} ways[] = {
		{0x1c, 0, false, false, false, 10000},  {0x90, 0, false, false, false, 20000}, {0x90, 0, false, true, false, 20000},
		{0xc6, 0x00, false, false, false, 16000}, {0xc6, 0x30, false, true, true, 22000},
		{0xb6, 0x10, true, false, true, 44000}, {0xb6, 0x30, true, true, true, 44000}, {0xb6, 0x20, true, true, false, 32000},
	};
	for (unsigned w = 0; w < sizeof ways / sizeof ways[0]; ++w) {
		const unsigned one = ways[w].wide ? 2 : 1, sides = ways[w].stereo ? 2 : 1;
		const unsigned frames = ways[w].rate / 50, bytes = frames * one * sides; // 20 ms: whole periods
		for (unsigned i = 0; i < frames; ++i) {
			for (unsigned side = 0; side < sides; ++side) {
				const unsigned period = ways[w].rate / (side ? 1000 : 500);
				const int v = (i % period < period / 2 ? 24000 : -24000) + (ways[w].is_signed ? 0 : 32768);
				uint8_t *p = pc_ram_at(SB_BUF + (i * sides + side) * one);
				if (ways[w].wide) {
					p[0] = (uint8_t)v;
					p[1] = (uint8_t)(v >> 8);
				} else {
					p[0] = (uint8_t)(v >> 8);
				}
			}
		}
		dma_buffer(ways[w].wide ? 5 : 1, SB_BUF, bytes);
		const bool old = ways[w].cmd < 0xb0;
		if (old) {
			out(0x224, 0x0e);
			out(0x225, ways[w].stereo ? 2 : 0);
			dsp(0x40); // both sides' rate
			dsp((uint8_t)(256 - 1000000 / (ways[w].rate * sides)));
			dsp_len(0x48, bytes / 2);
			dsp(ways[w].cmd);
		} else {
			dsp(0x41);
			dsp((uint8_t)(ways[w].rate >> 8));
			dsp((uint8_t)ways[w].rate);
			dsp(ways[w].cmd);
			dsp(ways[w].mode);
			dsp((uint8_t)(bytes / one / 2 - 1));
			dsp((uint8_t)((bytes / one / 2 - 1) >> 8));
		}
		listen(60);
		const uint16_t irqs = ram16(0x4f0);
		const unsigned n = listen(240);
		const unsigned got = ram16(0x4f0) - irqs; // one each half buffer, 10 ms
		CHECK(got >= 22 && got <= 26);
		CHECK(near(hertz(heard[0], n / 2, n), 500));
		CHECK(near(hertz(heard[1], n / 2, n), ways[w].stereo ? 1000 : 500));
		const int32_t most = loudest(heard[0], n / 2, n);
		CHECK(most > 11000 && most < 14000); // half of 24000, and the high-pass's swing
		dsp(ways[w].wide ? 0xd9 : 0xda); // ends after a block
		listen(40);
		const uint16_t ended = ram16(0x4f0);
		listen(60);
		CHECK_EQ(ram16(0x4f0), ended);
		if (test_failures) {
			fprintf(stderr, "way %u: %u interrupts\n", w, got);
			break;
		}
	}
	CHECK_EQ(sound_left.dropped, 0);

	// One block, then nothing; and the volumes.
	out(0x224, 0x22);
	out(0x225, 0x00);
	CHECK_EQ(mixer_reg(0x30), 8);
	out(0x225, 0x00);
	set_ram16(0x4f0, 0);
	dma_buffer(1, SB_BUF, 1000);
	dsp(0x40);
	dsp(156); // 10 kHz
	dsp_len(0x14, 1000); // 100 ms
	listen(90);
	CHECK_EQ(ram16(0x4f0), 0);
	const unsigned n = listen(200);
	CHECK_EQ(ram16(0x4f0), 1);
	CHECK(loudest(heard[0], 0, n) < 500); // the master at its lowest
	dsp(0xf2); // an interrupt by itself, as drivers look for it
	listen(20);
	CHECK_EQ(ram16(0x4f0), 2);
	dsp(0xe2); // the DMA check
	dsp(0x12);
	listen(20);
	end_sound();
}

// What a program finds at 330h: an MPU-401 that answers.
static bool finds_mpu(void) {
	if (pc_in(0x331) & 0x40) { // takes no command
		return false;
	}
	out(0x331, 0xff);
	return !(pc_in(0x331) & 0x80) && pc_in(0x330) == 0xfe;
}

// The MIDI port: its answers in the status and once each, none to what it
// does not know nor to MIDI; and no interrupt, so the samples' keep coming.
static void test_mpu401(void) {
	start_sound();
	dsp_reset();
	count_irqs();
	CHECK_EQ(pc_in(0x331) & 0xc0, 0x80); // nothing waits, a byte can go
	CHECK(finds_mpu());
	CHECK_EQ(pc_in(0x331) & 0xc0, 0x80);
	out(0x331, 0x3f); // UART mode
	CHECK_EQ(pc_in(0x331) & 0xc0, 0);
	CHECK_EQ(pc_in(0x330), 0xfe);
	static const uint8_t note[] = {0x90, 0x3c, 0x7f, 0xff};
	for (unsigned i = 0; i < sizeof note; ++i) {
		out(0x330, note[i]);
		CHECK_EQ(pc_in(0x331) & 0xc0, 0x80);
	}
	out(0x331, 0xd0);
	CHECK_EQ(pc_in(0x331) & 0x80, 0x80);
	out(0x331, 0xff); // out of UART mode, its answer left there
	listen(20);
	CHECK_EQ(ram16(0x4f0), 0);
	CHECK_EQ(mixer_reg(0x82), 0);
	dsp(0xf2);
	listen(20);
	CHECK_EQ(ram16(0x4f0), 1);
	end_sound();
}

static fm_t fm;
static uint16_t fm_left, fm_right;

static void set_gain(uint16_t left, uint16_t right) {
	fm_left = left;
	fm_right = right;
}

static void adlib(uint8_t reg, uint8_t value) {
	out(0x388, reg);
	out(0x389, value);
}

// ms of the FM into heard, played by the clock as core 1 does.
static unsigned listen_fm(unsigned ms) {
	unsigned n = 0;
	while (n + 32 <= ms * 32) {
		const uint32_t from = fm.out.head;
		while (fm.out.head - from < 32) {
			pc_run(500);
			for (unsigned i = 0; i < 4 && fm.out.head - from < 32; ++i) {
				fm_play(&fm, (uint32_t)pc_now_us);
			}
		}
		for (unsigned i = 0; i < 32; ++i) {
			heard[0][n + i] = fm.out.ring[(from + i) % SPEAKER_RING];
		}
		fm.out.tail = from + 32;
		n += 32;
	}
	return n;
}

// The AdLib: found by its timers as programs do, a note at 440 Hz, its end;
// its volume by the Sound Blaster's mixer.
static void test_adlib(void) {
	fm_init(&fm);
	pc_set_fm(&fm, set_gain);
	start_sound();
	CHECK_EQ(fm_left, 256);
	listen_fm(100); // the reset's writes taken
	adlib(4, 0x60);
	adlib(4, 0x80);
	CHECK_EQ(pc_in(0x388) & 0xe0, 0);
	adlib(2, 0xff);
	adlib(4, 0x21);
	CHECK_EQ(pc_in(0x388) & 0xe0, 0);
	pc_now_us += 100;
	pc_run(100);
	CHECK_EQ(pc_in(0x388) & 0xe0, 0xc0);
	adlib(4, 0x60);
	adlib(4, 0x80);
	CHECK_EQ(pc_in(0x388), 0x06); // an OPL2
	CHECK_EQ(pc_in(0x228), 0x06); // the card's own ports too

	adlib(0x23, 0x21); // the carrier: itself, held
	adlib(0x43, 0x00);
	adlib(0x63, 0xf0);
	adlib(0x83, 0x05);
	adlib(0x20, 0x21);
	adlib(0x40, 0x3f); // the modulator: silent
	adlib(0xa0, 0x44); // 440 Hz: F 580, block 4
	adlib(0xb0, 0x32);
	unsigned n = listen_fm(500);
	CHECK(near(hertz(heard[0], n / 2, n), 440));
	CHECK(loudest(heard[0], n / 2, n) > 7500);
	adlib(0xb0, 0x12); // the key up
	n = listen_fm(900);
	CHECK(loudest(heard[0], n * 3 / 4, n) < 600);
	CHECK_EQ(fm.lost, 0);
	out(0x224, 0x26);
	out(0x225, 0x80);
	CHECK(fm_left > 0 && fm_left < 60 && fm_right == 0);
	pc_set_fm(NULL, NULL);
	end_sound();
}

// What a program finds at the card's ports.
static bool finds_sb(void) {
	out(0x226, 1);
	out(0x226, 0);
	pc_run(2000);
	return pc_in(0x22a) == 0xaa;
}

static bool finds_opl(int port) {
	out(port, 4);
	out(port + 1, 0x60);
	out(port, 4);
	out(port + 1, 0x80);
	const uint8_t before = pc_in(port);
	out(port, 2);
	out(port + 1, 0xff);
	out(port, 4);
	out(port + 1, 0x21);
	pc_now_us += 100;
	pc_run(100);
	return (before & 0xe0) == 0 && (pc_in(port) & 0xe0) == 0xc0;
}

// Set-up's Sound card: each has its own ports and no others, a change from
// the next reset on, Ctrl+Alt+Del's too.
static void test_sound_cards(void) {
	static const struct {
		uint8_t card;
		bool adlib, sb;
	} cards[] = {{PC_SOUND_SB16, true, true}, {PC_SOUND_ADLIB, true, false}, {PC_SOUND_NONE, false, false}};
	start_sound();
	for (unsigned i = 0; i < 3; ++i) {
		pc_pick_sound(cards[i].card);
		if (i) {
			CHECK_EQ(finds_sb(), cards[i - 1].sb); // not yet
		}
		const uint64_t end = pc_now_us + 30000000u;
		pc_ram_at(0x7c00)[0] ^= 0xff; // loaded again: the PC restarted
		pc_key(NULL, &(key_event_t){.usage = 0xe0, .down = true});
		pc_key(NULL, &(key_event_t){.usage = 0xe2, .down = true});
		pc_press(0x4c);
		pc_key(NULL, &(key_event_t){.usage = 0xe0, .down = false});
		pc_key(NULL, &(key_event_t){.usage = 0xe2, .down = false});
		while (memcmp(pc_ram_at(0x7c00), caller, sizeof caller) != 0 && pc_now_us < end) {
			pc_run(10000);
			if (pc_halted()) {
				pc_now_us += 500;
			}
		}
		CHECK(pc_now_us < end);
		CHECK_EQ(finds_opl(0x388), cards[i].adlib);
		CHECK_EQ(finds_opl(0x220), cards[i].sb);
		CHECK_EQ(finds_opl(0x228), cards[i].sb);
		CHECK_EQ(finds_sb(), cards[i].sb);
		CHECK_EQ(finds_mpu(), cards[i].sb);
	}
	pc_sound_card = PC_SOUND_SB16;
	end_sound();
}

// ---- the mouse, under DOS

static void run_ms(unsigned ms) {
	const uint64_t end = pc_now_us + ms * 1000u;
	while (pc_now_us < end) {
		pc_run(1000);
	}
}

static void mouse(int dx, int dy, int wheel, uint8_t buttons) {
	pc_mouse(NULL, &(mouse_event_t){.dx = (int16_t)dx, .dy = (int16_t)dy, .wheel = (int8_t)wheel, .buttons = buttons});
}

// What the guest's programs keep at 4F0h (test/freedos/mouse.asm, ps2.asm).
static int seen(uint32_t a) {
	return (int16_t)ram16(a);
}

static bool dos(void) {
	if (!pc_card_image(PC_DOS_IMG, "DOS")) {
		CHECK(!"the FreeDOS boot disk");
		return false;
	}
	pc_clock_step_us = 40; // some 5 million instructions a second, as a board; DOS waits busily
	pc_start(0);
	mouse(50, 50, 0, HIDMOUSE_LEFT); // nobody listens yet: dropped
	mouse(0, 0, 0, 0);
	CHECK(pc_run_until("C:\\>", 40));
	return true;
}

// DOS's driver, CuteMouse, over the BIOS's INT 15h C2h, and what INT 33h
// says. It scales the motion its own way: only the directions are checked.
static void test_mouse(void) {
	if (!dos()) {
		return;
	}
	type("CTMOUSE\r");
	CHECK(pc_run_until("Installed at PS/2", 10));
	type("MOUSE\r");
	CHECK(pc_run_until("Mouse test", 10));
	run_ms(200);
	CHECK_EQ(ram16(0x4f0), 0xffff); // there is a driver
	CHECK_EQ(seen(0x4f8), 0);
	CHECK_EQ(*pc_ram_at(0x4fc), 0);

	int x = seen(0x4f4), y = seen(0x4f6);
	mouse(40, 0, 0, 0);
	run_ms(200);
	CHECK(seen(0x4f4) > x && seen(0x4f6) == y);
	x = seen(0x4f4);
	mouse(0, 24, 0, 0); // down the screen
	run_ms(200);
	CHECK(seen(0x4f4) == x && seen(0x4f6) > y);
	y = seen(0x4f6);
	mouse(-20, -12, 0, 0);
	run_ms(200);
	CHECK(seen(0x4f4) < x && seen(0x4f6) < y);

	static const uint8_t buttons[] = {HIDMOUSE_LEFT, HIDMOUSE_RIGHT, HIDMOUSE_LEFT | HIDMOUSE_RIGHT};
	for (unsigned i = 0; i < sizeof buttons; ++i) {
		mouse(0, 0, 0, buttons[i]);
		run_ms(200);
		CHECK_EQ(seen(0x4f2), buttons[i]);
		mouse(0, 0, 0, 0);
		run_ms(200);
		CHECK_EQ(seen(0x4f2), 0);
	}
	CHECK_EQ(*pc_ram_at(0x4fc), 2); // the left one down, and up
	CHECK_EQ(*pc_ram_at(0x4fd), 2);
	mouse(0, 0, 0, HIDMOUSE_LEFT); // a click between two looks of the guest's
	mouse(0, 0, 0, 0);
	run_ms(200);
	CHECK_EQ(*pc_ram_at(0x4fc), 3);
	CHECK_EQ(*pc_ram_at(0x4fd), 3);
	type("\r");
	CHECK(pc_run_until("Bye", 5));
	pc_clock_step_us = 2;
}

// The packets themselves, 40 a second as Windows 3.1 has them: every count
// of the motion and the wheel arrives, and each packet in step.
static void test_mouse_packets(void) {
	if (!dos()) {
		return;
	}
	type("PS2\r");
	CHECK(pc_run_until("Packets", 10));
	CHECK_EQ(seen(0x4f6), 3); // a wheel
	CHECK_EQ(seen(0x4f0), 0);

	mouse(40, 24, 0, 0); // one event alone
	run_ms(100);
	CHECK_EQ(seen(0x4f0), 1);
	CHECK_EQ(seen(0x4f8), 40);
	CHECK_EQ(seen(0x4fa), -24); // up is positive
	mouse(-40, -24, 0, 0);
	run_ms(100);
	CHECK_EQ(seen(0x4f8), 0);
	CHECK_EQ(seen(0x4fa), 0);

	// Faster than the packets, then nothing more: the end arrives too.
	for (int i = 0; i < 100; ++i) {
		mouse(9, -5, 0, 0);
	}
	run_ms(500);
	CHECK_EQ(seen(0x4f8), 900);
	CHECK_EQ(seen(0x4fa), 500);
	const int packets = seen(0x4f0);
	run_ms(200);
	CHECK_EQ(seen(0x4f0), packets); // at rest, silent

	// At the rate asked for, not the USB mouse's.
	const uint64_t from = pc_now_us;
	for (int i = 0; i < 500; ++i) {
		mouse(-1, 1, 0, 0);
		run_ms(2);
	}
	const int due = (int)((pc_now_us - from) * 40 / 1000000u); // in that time
	run_ms(100);
	CHECK_EQ(seen(0x4f8), 400);
	CHECK_EQ(seen(0x4fa), 0);
	const int came = seen(0x4f0) - packets; // a tenth faster is allowed for (i8042.c)
	CHECK(came >= due * 8 / 10 && came <= due * 12 / 10 + 2);

	// A button after motion the guest has not had: the motion first.
	mouse(500, 0, 0, 0);
	mouse(0, 0, 0, HIDMOUSE_LEFT);
	const uint64_t end = pc_now_us + 1000000u;
	while (!seen(0x4f4) && pc_now_us < end) {
		pc_run(10);
	}
	CHECK_EQ(seen(0x4f8), 900);
	mouse(0, 0, 0, 0);
	run_ms(100);
	CHECK_EQ(seen(0x4fc), 2);

	// The wheel, away from the user: negative in a packet.
	mouse(0, 0, 1, 0);
	run_ms(100);
	CHECK_EQ(seen(0x4fe), -1);
	mouse(0, 0, -3, 0);
	run_ms(100);
	CHECK_EQ(seen(0x4fe), 2);

	// Slower and faster (set-up's Mouse speed), nothing lost to rounding.
	const int at_x = seen(0x4f8), at_y = seen(0x4fa);
	pc_mouse_speed(1);
	for (int i = 0; i < 80; ++i) {
		mouse(1, -3, 0, 0);
	}
	run_ms(100);
	CHECK_EQ(seen(0x4f8) - at_x, 10);
	CHECK_EQ(seen(0x4fa) - at_y, 30);
	pc_mouse_speed(12);
	for (int i = 0; i < 20; ++i) {
		mouse(i & 1 ? 0 : -1, 1, 0, 0);
	}
	run_ms(100);
	CHECK_EQ(seen(0x4f8) - at_x, 10 - 15);
	CHECK_EQ(seen(0x4fa) - at_y, 30 - 30);
	pc_mouse_speed(8);
	mouse(5, 0, 0, 0);
	run_ms(100);
	CHECK_EQ(seen(0x4f8), at_x);

	// Keys while a packet is being read, more or less far into it: neither
	// takes the other's bytes. After 30 ms at rest a packet goes at once.
	for (int i = 0; i < 100; ++i) {
		run_ms(30);
		mouse(-8, 4, 0, 0);
		for (int k = 0; k < i / 2; ++k) {
			pc_run(10);
		}
		pc_key(NULL, &(key_event_t){.usage = 0x50, .down = !(i & 1)}); // left arrow: two bytes
	}
	run_ms(200);
	CHECK_EQ(seen(0x4f8), 100);
	CHECK_EQ(seen(0x4fa), -400);
	CHECK_EQ(seen(0x4fe), 2);
	CHECK_EQ(seen(0x4fc), 2);
	CHECK_EQ(seen(0x4f2), 0); // all in step
	type("\r");
	CHECK(pc_run_until("Bye", 5));
	pc_clock_step_us = 2;
}

// FreeDOS from the image PC_FREEDOS_IMG names (FD14LITE.img, out of
// assets/pc/FD14-LiteUSB.zip, say), to its first words; skipped
// without one.
static void test_freedos(void) {
	const char *path = getenv("PC_FREEDOS_IMG");
	if (!path || !*path) {
		return;
	}
	if (!pc_card_image(path, "FREEDOS")) {
		CHECK(!"PC_FREEDOS_IMG");
		return;
	}
	pc_start(0);
	const char *want = getenv("PC_FREEDOS_TEXT");
	CHECK(pc_run_until(want && *want ? want : "FreeDOS", 120));
	pc_screen(pc_text);
	fputs(pc_text, stderr);
}

int main(void) {
	if (!pc_host_begin()) {
		return 1;
	}
	RUN(test_post);
	RUN(test_boot);
	RUN(test_planes_picture);
	RUN(test_text_cases);
	RUN(test_fonts);
	RUN(test_rows50);
	RUN(test_mode7);
	RUN(test_bell);
	RUN(test_cga_320);
	RUN(test_cga_640);
	RUN(test_cga_palette);
	RUN(test_cga_start);
	RUN(test_cga_pixel);
	RUN(test_ega_modes);
	RUN(test_ega_pixels);
	RUN(test_ega_text);
	RUN(test_ega_scroll);
	RUN(test_text_lines);
	RUN(test_text_fonts);
	RUN(test_ega_pages);
	RUN(test_ega_page_drawing);
	RUN(test_ega_palette);
	RUN(test_ega_picture);
	RUN(test_ega_start);
	RUN(test_page_flip);
	RUN(test_ega_colors);
	RUN(test_vga_13h);
	RUN(test_vga_13h_picture);
	RUN(test_vga_mode_x);
	RUN(test_moved);
	RUN(test_moved_cursor);
	RUN(test_retrace_read);
	RUN(test_ctrl_alt_del);
	RUN(test_dos);
	RUN(test_speaker);
	RUN(test_sb16);
	RUN(test_mpu401);
	RUN(test_adlib);
	RUN(test_sound_cards);
	RUN(test_new_images);
	RUN(test_large_disk);
	RUN(test_floppy_boot);
	RUN(test_floppy_bios);
	RUN(test_floppy_registers);
	RUN(test_floppy_dos);
	RUN(test_mouse);
	RUN(test_mouse_packets);
	RUN(test_freedos);
	pc_host_end();
	return tests_done();
}
