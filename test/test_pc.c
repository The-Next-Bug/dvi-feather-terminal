// letni-pc's machine (src/pc, bd adn.2) with SeaBIOS (lib/seabios, built
// by src/pc/seabios/build.sh into PC_BIOS_DIR): its POST to the VGA BIOS's
// text and "no bootable device", and a hard disk image of any size, on a
// RAM card, whose boot sector prints through the BIOS and echoes a key.
// The clock is the test's own: it moves on with every look at it, and by
// half a millisecond each pass the CPU waits in HLT.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "diskio_ram.h"
#include "drives.h"
#include "ff.h"
#include "pc.h"
#include "test.h"

#define VOLUME_SECTORS 16384u // 8 MB, FAT16
#define RAM_SIZE (4u << 20)

static const drives_geometry_t geometry[] = {
	{.name = "hard disk", .short_name = "HD", .tracks = 1, .sides = 1, .sectors = 1, .sector_size = 512,
		.size = 512, .any_size = true},
};
static const drives_slot_t slots[] = {{"C", DRIVES_TAKES(1), .unit = 0x80, .fixed = true}};
static const drives_config_t disks = {.dir = "/LETNIPC", .ext = "IMG", .drives = 1, .formats = 1,
	.geometry = geometry, .slots = slots};

static uint64_t now_us;
static uint8_t *ram, *bios, *vgabios;
static uint32_t bios_size, vgabios_size;
static FATFS fs;
static uint8_t scratch[4096];

static uint64_t clock_us(void) {
	return now_us += 2;
}

static uint8_t *load(const char *name, uint32_t *size) {
	char path[512];
	snprintf(path, sizeof path, "%s/%s", PC_BIOS_DIR, name);
	FILE *f = fopen(path, "rb");
	if (!f) {
		fprintf(stderr, "%s: missing\n", path);
		return NULL;
	}
	uint8_t *buf = malloc(256 * 1024);
	*size = (uint32_t)fread(buf, 1, 256 * 1024, f);
	fclose(f);
	return buf;
}

// The screen's text, rows joined by newlines.
static void screen(char *out) {
	for (unsigned r = 0; r < PC_ROWS; ++r) {
		for (unsigned c = 0; c < PC_COLS; ++c) {
			char ch = pc_char(c, r);
			*out++ = ch >= ' ' && ch < 127 ? ch : ' ';
		}
		*out++ = '\n';
	}
	*out = 0;
}

static char text[PC_ROWS * (PC_COLS + 1) + 1];

// Run until the screen shows what, at most seconds of the machine's time.
static bool run_until(const char *what, unsigned seconds) {
	uint64_t end = now_us + seconds * 1000000ull;
	while (now_us < end) {
		pc_run(10000);
		if (pc_halted()) {
			now_us += 500; // the clock runs on while the CPU waits
		}
		screen(text);
		if (strstr(text, what)) {
			return true;
		}
	}
	fprintf(stderr, "no \"%s\" on the screen (POST %02x, %llu instructions):\n%s", what, pc_post_code(),
		(unsigned long long)pc_instructions(), text);
	return false;
}

static void debug_out(uint8_t c) {
	if (getenv("PC_DEBUG")) {
		fputc(c, stderr);
	}
}

static pc_config_t config;
static uint8_t vram[160u * 1024u]; // the VGA's planes: up to 640x480x16

static void start(int drive) {
	config = (pc_config_t){
		.ram = ram, .ram_size = RAM_SIZE, .bios = bios, .bios_size = bios_size, .vgabios = vgabios,
		.vgabios_size = vgabios_size, .clock_us = clock_us, .debug_out = debug_out, .ide = {drive, -1},
		.vram = vram, .vram_size = sizeof vram,
	};
	pc_init(&config);
	pc_video(800, 600, 0);
}

// A RAM card with /LETNIPC/BOOT.IMG, sectors sectors, its first one boot.
static void card(const uint8_t *boot, uint32_t sectors) {
	drives_unmount_all();
	f_unmount("");
	diskio_ram_init(VOLUME_SECTORS);
	const MKFS_PARM opt = {.fmt = FM_FAT, .au_size = 512};
	CHECK_EQ(f_mkfs("", &opt, scratch, sizeof scratch), FR_OK);
	CHECK_EQ(f_mount(&fs, "", 1), FR_OK);
	drives_init(&disks);
	CHECK(drives_make_dir());
	FIL f;
	CHECK_EQ(f_open(&f, "/LETNIPC/BOOT.IMG", FA_WRITE | FA_CREATE_NEW), FR_OK);
	UINT n;
	memset(scratch, 0, 512);
	memcpy(scratch, boot, 512);
	CHECK_EQ(f_write(&f, scratch, 512, &n), FR_OK);
	memset(scratch, 0xe5, 512);
	for (uint32_t i = 1; i < sectors; ++i) {
		CHECK_EQ(f_write(&f, scratch, 512, &n), FR_OK);
	}
	CHECK_EQ(f_close(&f), FR_OK);
	CHECK_EQ(drives_mount(0, "BOOT"), DRIVES_OK);
}

static void test_post(void) {
	card((const uint8_t[512]){0}, 2048); // no boot signature
	start(0);
	CHECK(run_until("SeaBIOS", 5));
	CHECK(run_until("No bootable device", 20));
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

static void key(uint8_t usage) {
	key_event_t ev = {.usage = usage, .down = true};
	pc_key(NULL, &ev);
	ev.down = false;
	pc_key(NULL, &ev);
}

static void test_boot(void) {
	uint8_t mbr[512] = {0};
	memcpy(mbr, echo, sizeof echo);
	mbr[510] = 0x55;
	mbr[511] = 0xaa;
	card(mbr, 6000); // 3 MB less a little: any size
	start(0);
	CHECK(run_until("BOOTED FROM C: ", 30));
	key(0x1b); // X
	key(0x1e); // 1
	CHECK(run_until("BOOTED FROM C: x1", 2));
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

// The picture a VGA would show, a pixel at a time from the planes (vram),
// with the geometry gfx_vga_text_t says (bd adn.5.5): what
// gfx_vga_text_line must make.
static uint16_t model_pixel(const gfx_vga_text_t *t, unsigned x, unsigned y) {
	const gfx_place_t *p = &t->place;
	if (y < p->y0 || x < p->x0 || (y - p->y0) / p->ys >= p->h || (x - p->x0) / p->xs >= p->w) {
		return p->border;
	}
	unsigned gx = (x - p->x0) / p->xs, gy = (y - p->y0) / p->ys;
	unsigned col = gx / t->cell_w, px = gx % t->cell_w, row = gy / t->char_h, line = gy % t->char_h;
	if (!t->rows || row >= t->rows || col >= t->cols) {
		return p->border;
	}
	uint32_t a = (t->start + row * t->stride + col) & t->mask;
	unsigned ch = vram[a * 4], at = vram[a * 4 + 1];
	unsigned fg = at & 15, bg = at >> 4;
	if (t->blink_attr) {
		bg &= 7;
		if (at & 0x80 && t->blink_hidden) {
			fg = bg;
		}
	}
	uint32_t g = (at & 8 ? t->font_b : t->font_a) + ch * 32 + line;
	unsigned glyph = g * 4 + 2 < sizeof vram ? vram[g * 4 + 2] : 0;
	bool on;
	if (px < 8) {
		on = glyph >> (7 - px) & 1;
	} else {
		on = t->line_dup && ch >= 0xc0 && ch <= 0xdf && (glyph & 1);
	}
	if (line + 1 == t->underline_row && (at & 0x77) == 0x01) {
		on = true;
	}
	if (!t->cursor_hidden && (int)row == t->cursor_row && (int)col == t->cursor_col && line >= t->cursor_top &&
		line <= t->cursor_bottom) {
		on = true;
	}
	return (uint16_t)t->colors[on ? fg : bg];
}

// Lines of w x h drawn by gfx_vga_text_line that differ from the model,
// the cursor shown (at row 1, column 3) and an underline at scan line 7
// (mode 03h's is out of the cell).
static unsigned picture_diffs(unsigned w, unsigned h, unsigned bottom) {
	static uint32_t line[1024];
	gfx_vga_text_t *t = &pc_video(w, h, bottom)->text;
	t->cursor_hidden = false;
	t->cursor_row = 1;
	t->cursor_col = 3;
	t->cursor_top = 2;
	t->cursor_bottom = 5;
	t->underline_row = 7;
	unsigned diffs = 0;
	for (unsigned y = 0; y < h; ++y) {
		memset(line, 0x55, sizeof line);
		gfx_vga_text_line(t, line, NULL, y);
		const uint16_t *got = (const uint16_t *)(const void *)line;
		for (unsigned x = 0; x < w; ++x) {
			if (got[x] != model_pixel(t, x, y)) {
				if (diffs < 5) {
					fprintf(stderr, "  %ux%u: (%u, %u): %04x, not %04x\n", w, h, x, y, got[x], model_pixel(t, x, y));
				}
				++diffs;
				break; // a line at most once
			}
		}
	}
	return diffs;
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
	card(mbr, 6000);
	start(0);
	pc_video(800, 600, 0);
	for (int i = 0; i < 300; ++i) {
		pc_run(10000);
		now_us += 10000;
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

static void test_rows50(void) {
	uint8_t mbr[512] = {0};
	memcpy(mbr, rows50, sizeof rows50);
	mbr[510] = 0x55;
	mbr[511] = 0xaa;
	card(mbr, 6000);
	start(0);
	gfx_vga_text_t *t = &pc_video(640, 480, 20)->text;
	CHECK(run_until("ROW 50", 30));
	CHECK_EQ(pc_char(0, 49), 'R');
	for (int i = 0; i < 10; ++i) { // the picture follows at most 60 times a second
		pc_run(10000);
		now_us += 10000;
	}
	// The VGA BIOS's 8x8 font in plane 2, as the picture shows it: 50 rows
	// of 8 lines, 80 columns of 8 pixels in 640 (the ninth column goes).
	CHECK_EQ(t->rows, 50);
	CHECK_EQ(t->char_h, 8);
	CHECK_EQ(t->cols * t->cell_w, 640);
	unsigned lit = 0;
	for (unsigned r = 0; r < 8; ++r) {
		lit += vram[(t->font_a + 'R' * 32 + r) * 4 + 2] != 0;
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
	card(mbr, 6000);
	start(0);
	gfx_vga_text_t *t = &pc_video(800, 600, 20)->text;
	CHECK(run_until("MDA", 30));
	for (int i = 0; i < 10; ++i) { // the picture follows at most 60 times a second
		pc_run(10000);
		now_us += 10000;
	}
	// Shown (not blanked): 25 rows of the VGA's 9x16 font, the message lit,
	// and underlines at the glyphs' last row.
	CHECK_EQ(t->rows, 25);
	CHECK_EQ(t->char_h, 16);
	unsigned at = vram[(t->start & t->mask) * 4 + 1];
	CHECK(t->colors[at & 15] != t->colors[at >> 4 & 7]);
	CHECK_EQ(t->underline_row, 16); // CR14h 0Fh, mode 07h's (not 03h's 1Fh)
	CHECK_EQ(picture_diffs(800, 600, 20), 0);
	CHECK_EQ(picture_diffs(720, 400, 0), 0);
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
	card(mbr, 6000);
	start(0);
	for (int i = 0; i < 3000 && pc_post_code() != CGA_DONE; ++i) {
		pc_run(10000);
		if (pc_halted()) {
			now_us += 500;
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

// FNV-1a of the last frame cga_diffs drew: pinned once looked at, so a
// change to the model above cannot hide one of the picture.
static uint64_t frame_hash;

// Pixels of a w x h output that differ from the 640 x 400 picture centered
// above the bottom lines (over them where it does not fit), black around.
static unsigned cga_diffs(unsigned w, unsigned h, unsigned bottom, unsigned bpp, unsigned first,
	const uint16_t *colors) {
	static uint32_t lines[2][1024];
	gfx_vga_t *v = pc_video(w, h, bottom);
	const unsigned room = h - bottom >= 400 ? h - bottom : h, x0 = (w - 640) / 2, y0 = (room - 400) / 2;
	unsigned diffs = 0;
	frame_hash = 0xcbf29ce484222325u;
	for (unsigned y = 0; y < h; ++y) {
		uint32_t *line = lines[y & 1];
		memset(line, 0x55, sizeof lines[0]);
		gfx_vga_line(v, line, y ? lines[~y & 1] : NULL, y); // doubled lines are copies
		const uint16_t *got = (const uint16_t *)(const void *)line;
		for (unsigned x = 0; x < w; ++x) {
			uint16_t want = 0;
			if (x >= x0 && x < x0 + 640 && y >= y0 && y < y0 + 400) {
				unsigned gx = bpp == 2 ? (x - x0) / 2 : x - x0;
				want = colors[cga_pixel(bpp, first, gx, (y - y0) / 2)];
			}
			if (got[x] != want) {
				if (diffs < 5) {
					fprintf(stderr, "  %ux%u: (%u, %u): %04x, not %04x\n", w, h, x, y, got[x], want);
				}
				++diffs;
			}
			frame_hash = (frame_hash ^ got[x]) * 0x100000001b3u;
		}
	}
	return diffs;
}

// PC_PICTURES=DIR: the frame as DIR/name.ppm too, to look at.
static void cga_picture(const char *name) {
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
		cga_picture(mode == 4 ? "cga-04h" : "cga-05h");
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
	cga_picture("cga-06h");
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

// Ctrl+Alt+Del: SeaBIOS asks the keyboard controller for a reset, then
// triple-faults; either way the machine starts again (it once aborted).
static void test_ctrl_alt_del(void) {
	uint8_t mbr[512] = {0};
	memcpy(mbr, echo, sizeof echo);
	mbr[510] = 0x55;
	mbr[511] = 0xaa;
	card(mbr, 6000);
	start(0);
	CHECK(run_until("BOOTED FROM C: ", 30));
	key(0x1b); // X
	CHECK(run_until("BOOTED FROM C: x", 2));
	static const uint8_t chord[] = {0xe0, 0xe2, 0x4c}; // left Ctrl, left Alt, Delete
	for (unsigned i = 0; i < sizeof chord; ++i) {
		pc_key(NULL, &(key_event_t){.usage = chord[i], .down = true});
	}
	for (unsigned i = sizeof chord; i-- > 0;) {
		pc_key(NULL, &(key_event_t){.usage = chord[i], .down = false});
	}
	CHECK(run_until("BOOTED FROM C:  ", 30)); // the x gone: booted again
}

// A RAM card (FAT32) with the image at path as /LETNIPC/name.IMG, mounted
// as drive 0.
static bool card_image(const char *path, const char *name) {
	FILE *in = fopen(path, "rb");
	CHECK(in);
	if (!in) {
		return false;
	}
	drives_unmount_all();
	f_unmount("");
	diskio_ram_init(0x30000); // 96 MB, FAT32
	const MKFS_PARM opt = {.fmt = FM_FAT32, .au_size = 512};
	CHECK_EQ(f_mkfs("", &opt, scratch, sizeof scratch), FR_OK);
	CHECK_EQ(f_mount(&fs, "", 1), FR_OK);
	drives_init(&disks);
	CHECK(drives_make_dir());
	char file[64];
	snprintf(file, sizeof file, "/LETNIPC/%s.IMG", name);
	FIL f;
	CHECK_EQ(f_open(&f, file, FA_WRITE | FA_CREATE_NEW), FR_OK);
	size_t got;
	while ((got = fread(scratch, 1, sizeof scratch, in)) > 0) {
		UINT n;
		CHECK_EQ(f_write(&f, scratch, (UINT)got, &n), FR_OK);
	}
	fclose(in);
	CHECK_EQ(f_close(&f), FR_OK);
	CHECK_EQ(drives_mount(0, name), DRIVES_OK);
	return true;
}

// Text typed at the keyboard: letters (as capitals: no Shift), digits,
// space and Enter ('\r').
static void type(const char *s) {
	for (; *s; ++s) {
		uint8_t usage = *s == '\r' ? 0x28 : *s == ' ' ? 0x2c : *s >= '1' && *s <= '9' ? (uint8_t)(0x1e + *s - '1')
			: *s == '0' ? 0x27 : (uint8_t)(0x04 + (*s | 0x20) - 'a');
		key(usage);
		for (int i = 0; i < 3; ++i) {
			pc_run(10000);
			now_us += 2000;
		}
	}
}

// FreeDOS from our small boot disk (test/freedos/mkboot.py, out of the
// LiteUSB zip): the kernel, FreeCOM, AUTOEXEC.BAT, the prompt, and DIR.
static void test_dos(void) {
	if (!card_image(PC_DOS_IMG, "DOS")) {
		return;
	}
	start(0);
	CHECK(run_until("FreeDOS boot disk", 30));
	CHECK(run_until("C:\\>", 10));
	type("DIR\r");
	CHECK(run_until("4 file(s)", 10));
	CHECK(run_until("COMMAND  COM", 1));
	CHECK(!strstr(text, "suspect partition")); // the disk's geometry is the drive's
}

// FreeDOS from the image PC_FREEDOS_IMG names (FD14LITE.img, out of
// assets/pc/FD14-LiteUSB.zip, say), to its first words; skipped
// without one.
static void test_freedos(void) {
	const char *path = getenv("PC_FREEDOS_IMG");
	if (!path || !*path || !card_image(path, "FREEDOS")) {
		return;
	}
	start(0);
	const char *want = getenv("PC_FREEDOS_TEXT");
	CHECK(run_until(want && *want ? want : "FreeDOS", 120));
	screen(text);
	fputs(text, stderr);
}

int main(void) {
	ram = malloc(RAM_SIZE);
	bios = load("BIOS.BIN", &bios_size);
	vgabios = load("VGABIOS.BIN", &vgabios_size);
	if (!bios || !vgabios) {
		return 1;
	}
	RUN(test_post);
	RUN(test_boot);
	RUN(test_planes_picture);
	RUN(test_rows50);
	RUN(test_mode7);
	RUN(test_cga_320);
	RUN(test_cga_640);
	RUN(test_cga_palette);
	RUN(test_cga_start);
	RUN(test_cga_pixel);
	RUN(test_ctrl_alt_del);
	RUN(test_dos);
	RUN(test_freedos);
	drives_unmount_all();
	diskio_ram_free();
	free(ram);
	free(bios);
	free(vgabios);
	return tests_done();
}
