// See pc_host.h.

#include "pc_host.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "diskio_ram.h"
#include "drives.h"
#include "ff.h"

// What the tests stand on: without it they stop here. (test.h's CHECK would
// count the failure in this file, where tests_done does not look.)
#define NEED(cond) do { \
	if (!(cond)) { \
		fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #cond); \
		exit(1); \
	} \
} while (0)

#define VOLUME_SECTORS 16384u // 8 MB, FAT16
#define RAM_SIZE (4u << 20)

static const drives_geometry_t geometry[] = {
	DRIVES_GEOMETRY("360 KB", "360", 40, 2, 9, 512, 1, true), DRIVES_GEOMETRY("720 KB", "720", 80, 2, 9, 512, 1, true),
	DRIVES_GEOMETRY("1.2 MB", "1.2", 80, 2, 15, 512, 1, true), DRIVES_GEOMETRY("1.44 MB", "1.44", 80, 2, 18, 512, 1, true),
	{.name = "hard disk", .short_name = "HD", .tracks = 1, .sides = 1, .sectors = 1, .sector_size = 512,
		.size = 512, .any_size = true},
};
#define FLOPPY (DRIVES_TAKES(1) | DRIVES_TAKES(2) | DRIVES_TAKES(3) | DRIVES_TAKES(4))
static const drives_slot_t slots[] = {
	{"C", DRIVES_TAKES(5), .unit = 0x80, .fixed = true}, {"D", DRIVES_TAKES(5), .unit = 0x81, .fixed = true},
	{"A", FLOPPY, .unit = 0}, {"B", FLOPPY, .unit = 1},
};
static const drives_config_t disks = {.dir = "/LETNIPC", .ext = "IMG", .drives = 4, .formats = 5,
	.geometry = geometry, .slots = slots};

uint64_t pc_now_us;
unsigned pc_clock_step_us = 2;
bool pc_floppies;
int pc_second = -1;
uint8_t pc_sound_card = PC_SOUND_SB16;
static uint8_t *ram, *bios, *vgabios;
static uint32_t bios_size, vgabios_size;
static FATFS fs;
static uint8_t scratch[4096];

static uint64_t clock_us(void) {
	return pc_now_us += pc_clock_step_us;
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

uint8_t *pc_ram_at(uint32_t a) {
	NEED(a < RAM_SIZE);
	return ram + a;
}

uint8_t pc_vram[PC_HOST_VRAM_MAX];
static uint8_t fonts[PC_FONTS_SIZE];
char pc_text[PC_ROWS * (PC_COLS + 1) + 1];

// The screen's text, rows joined by newlines.
void pc_screen(char *out) {
	for (unsigned r = 0; r < PC_ROWS; ++r) {
		for (unsigned c = 0; c < PC_COLS; ++c) {
			char ch = pc_char(c, r);
			*out++ = ch >= ' ' && ch < 127 ? ch : ' ';
		}
		*out++ = '\n';
	}
	*out = 0;
}

// Run until the screen shows what, at most seconds of the machine's time.
bool pc_run_until(const char *what, unsigned seconds) {
	uint64_t end = pc_now_us + seconds * 1000000ull;
	while (pc_now_us < end) {
		pc_run(10000);
		if (pc_halted()) {
			pc_now_us += 500; // the clock runs on while the CPU waits
		}
		pc_screen(pc_text);
		if (strstr(pc_text, what)) {
			return true;
		}
	}
	fprintf(stderr, "no \"%s\" on the screen (POST %02x, %llu instructions):\n%s", what, pc_post_code(),
		(unsigned long long)pc_instructions(), pc_text);
	return false;
}

static void debug_out(uint8_t c) {
	if (getenv("PC_DEBUG")) {
		fputc(c, stderr);
	}
}

static pc_config_t config;

void pc_start_vram(int drive, uint32_t vram_size) {
	config = (pc_config_t){
		.ram = ram, .ram_size = RAM_SIZE, .bios = bios, .bios_size = bios_size, .vgabios = vgabios,
		.vgabios_size = vgabios_size, .clock_us = clock_us, .debug_out = debug_out, .ide = {drive, pc_second},
		.floppy = {pc_floppies ? 2 : -1, pc_floppies ? 3 : -1}, .boot_floppy = pc_floppies, .sound_card = pc_sound_card,
		.vram = pc_vram, .vram_size = vram_size, .fonts = fonts,
	};
	pc_init(&config);
	pc_video(800, 600, 0);
}

// Picked in set-up while the PC runs.
void pc_pick_sound(uint8_t card) {
	config.sound_card = pc_sound_card = card;
}

void pc_start(int drive) {
	pc_start_vram(drive, 160u * 1024u); // up to 640x480x16
}

// A RAM card with /LETNIPC/BOOT.IMG, sectors sectors, its first one boot.
void pc_card(const uint8_t *boot, uint32_t sectors) {
	drives_unmount_all();
	f_unmount("");
	diskio_ram_init(VOLUME_SECTORS);
	const MKFS_PARM opt = {.fmt = FM_FAT, .au_size = 512};
	NEED(f_mkfs("", &opt, scratch, sizeof scratch) == FR_OK);
	NEED(f_mount(&fs, "", 1) == FR_OK);
	drives_init(&disks);
	NEED(drives_make_dir());
	FIL f;
	NEED(f_open(&f, "/LETNIPC/BOOT.IMG", FA_WRITE | FA_CREATE_NEW) == FR_OK);
	UINT n;
	memset(scratch, 0, 512);
	memcpy(scratch, boot, 512);
	NEED(f_write(&f, scratch, 512, &n) == FR_OK);
	memset(scratch, 0xe5, 512);
	for (uint32_t i = 1; i < sectors; ++i) {
		NEED(f_write(&f, scratch, 512, &n) == FR_OK);
	}
	NEED(f_close(&f) == FR_OK);
	NEED(drives_mount(0, "BOOT") == DRIVES_OK);
}

void pc_card_large(const uint8_t *boot, uint32_t sectors) {
	drives_unmount_all();
	f_unmount("");
	diskio_ram_init(sectors + 0x8000);
	const MKFS_PARM opt = {.fmt = FM_FAT32, .au_size = 4096};
	NEED(f_mkfs("", &opt, scratch, sizeof scratch) == FR_OK);
	NEED(f_mount(&fs, "", 1) == FR_OK);
	drives_init(&disks);
	NEED(drives_make_dir());
	FIL f;
	UINT n;
	NEED(f_open(&f, "/LETNIPC/BOOT.IMG", FA_WRITE | FA_CREATE_NEW) == FR_OK);
	NEED(f_expand(&f, (FSIZE_t)sectors * 512, 1) == FR_OK);
	NEED(f_write(&f, boot, 512, &n) == FR_OK && n == 512);
	NEED(f_close(&f) == FR_OK);
	NEED(drives_mount(0, "BOOT") == DRIVES_OK);
}

// A RAM card (FAT32) with the image at path as /LETNIPC/name.IMG, mounted
// as drive 0.
bool pc_card_image(const char *path, const char *name) {
	FILE *in = fopen(path, "rb");
	if (!in) {
		perror(path);
		return false;
	}
	drives_unmount_all();
	f_unmount("");
	diskio_ram_init(0x30000); // 96 MB, FAT32
	const MKFS_PARM opt = {.fmt = FM_FAT32, .au_size = 512};
	NEED(f_mkfs("", &opt, scratch, sizeof scratch) == FR_OK);
	NEED(f_mount(&fs, "", 1) == FR_OK);
	drives_init(&disks);
	NEED(drives_make_dir());
	char file[64];
	snprintf(file, sizeof file, "/LETNIPC/%s.IMG", name);
	FIL f;
	NEED(f_open(&f, file, FA_WRITE | FA_CREATE_NEW) == FR_OK);
	size_t got;
	while ((got = fread(scratch, 1, sizeof scratch, in)) > 0) {
		UINT n;
		NEED(f_write(&f, scratch, (UINT)got, &n) == FR_OK);
	}
	fclose(in);
	NEED(f_close(&f) == FR_OK);
	NEED(drives_mount(0, name) == DRIVES_OK);
	return true;
}

void pc_add_image(unsigned drive, const char *name, const uint8_t *data, uint32_t size) {
	char file[64];
	snprintf(file, sizeof file, "/LETNIPC/%s.IMG", name);
	FIL f;
	UINT n;
	NEED(f_open(&f, file, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK);
	NEED(f_write(&f, data, size, &n) == FR_OK && n == size);
	NEED(f_close(&f) == FR_OK);
	NEED(drives_mount(drive, name) == DRIVES_OK);
}

void pc_press(uint8_t usage) {
	key_event_t ev = {.usage = usage, .down = true};
	pc_key(NULL, &ev);
	ev.down = false;
	pc_key(NULL, &ev);
}

// The picture a VGA would show, a pixel at a time from the planes (pc_vram),
// with the geometry gfx_vga_text_t says (bd adn.5.5): what
// gfx_vga_text_line must make.
static uint16_t model_pixel(const gfx_vga_text_t *t, unsigned x, unsigned y) {
	const gfx_place_t *p = &t->place;
	if (y < p->y0 || x < p->x0 || (y - p->y0) / p->ys >= p->h || (x - p->x0) / p->xs >= p->w) {
		return p->border;
	}
	unsigned gx = (x - p->x0) / p->xs, gy = (y - p->y0) / p->ys;
	if (!t->rows) {
		return p->border;
	}
	// Moved: below the split from address 0 on, panned there only if it says so.
	const gfx_vga_view_t *v = &t->view;
	const bool below = v->split && gy >= v->split;
	gx += below && !v->split_pans ? 0 : v->pan;
	gy = below ? gy - v->split : gy + v->row;
	const uint32_t from = below ? (v->split_pans ? v->bytes : 0u) : t->start;
	const int cursor_row = below ? t->split_cursor_row : t->cursor_row,
		cursor_col = below ? t->split_cursor_col : t->cursor_col;
	unsigned col = gx / t->cell_w, px = gx % t->cell_w, row = gy / t->char_h, line = gy % t->char_h;
	uint32_t a = (from + row * t->stride + col) & t->mask;
	unsigned ch = pc_vram[a * 4], at = pc_vram[a * 4 + 1];
	unsigned fg = at & 15, bg = at >> 4;
	if (t->blink_attr) {
		bg &= 7;
		if (at & 0x80 && t->blink_hidden) {
			fg = bg;
		}
	}
	unsigned glyph = (at & 8 ? t->font_b : t->font_a)[ch * 32 + line];
	bool on;
	if (px < 8) {
		on = glyph >> (7 - px) & 1;
	} else {
		on = t->line_dup && ch >= 0xc0 && ch <= 0xdf && (glyph & 1);
	}
	if (line + 1 == t->underline_row && (at & 0x77) == 0x01) {
		on = true;
	}
	if (!t->cursor_hidden && (int)row == cursor_row && (int)col == cursor_col && line >= t->cursor_top &&
		line <= t->cursor_bottom) {
		on = true;
	}
	return (uint16_t)t->colors[on ? fg : bg];
}

unsigned pc_line_diffs(gfx_vga_text_t *t) {
	static uint32_t line[1024];
	const unsigned w = t->place.out_w, h = t->place.out_h;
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

unsigned pc_text_diffs(gfx_vga_text_t *t) {
	unsigned diffs = 0;
	for (unsigned b = 0; b < 2; ++b) {
		const uint8_t *font = b ? t->font_b : t->font_a;
		const uint32_t from = pc_font_address(b);
		for (unsigned i = 0; i < 256 * 32; ++i) {
			const uint32_t at = (from + i) * 4 + 2;
			const uint8_t want = at < config.vram_size ? pc_vram[at] : 0;
			if (i % 32 < t->char_h && font[i] != want && diffs++ < 5) {
				fprintf(stderr, "  font %c: glyph %02x row %u: %02x, not %02x\n", b ? 'B' : 'A', i / 32, i % 32,
					font[i], want);
			}
		}
	}
	return diffs + pc_line_diffs(t);
}

bool pc_host_begin(void) {
	ram = malloc(RAM_SIZE);
	bios = load("BIOS.BIN", &bios_size);
	vgabios = load("VGABIOS.BIN", &vgabios_size);
	if (!bios || !vgabios) {
		return false;
	}
	return true;
}

void pc_host_end(void) {
	drives_unmount_all();
	diskio_ram_free();
	free(ram);
	free(bios);
	free(vgabios);
}
