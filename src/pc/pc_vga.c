// VGA, text modes only (bd adn.2): the registers the VGA BIOS and DOS
// programs set (sequencer, graphics controller, CRT controller, attribute
// controller, DAC, the status register's retraces) and the text memory,
// shown through gfx_cells with our CP437 fonts. What text mode does not
// need is taken and dropped: the planes other than the text's (the BIOS's
// font uploads), graphics modes, line compare, smooth scrolling. 40-column
// modes show at half width.
//
// The text memory is 32 KB in SRAM (core 1 reads it): what the CPU sees in
// the window the graphics controller maps (B8000h in the color modes,
// B0000h in the monochrome one), a character and an attribute a cell, as
// the odd/even addressing of text mode shows planes 0 and 1.

#include <string.h>

#include "font.h"
#include "pc_internal.h"

#define VRAM_SIZE 0x8000u
#define FONT_MAX (FONT_GLYPHS * 24)

extern const uint8_t pc_font_8x16[FONT_GLYPHS * 16];
extern const uint16_t pc_font_9x16[FONT_GLYPHS * 16];
extern const uint16_t pc_font_10x20[FONT_GLYPHS * 20];
extern const uint16_t pc_font_12x24[FONT_GLYPHS * 24];
extern const uint8_t pc_font_8x14[FONT_GLYPHS * 14];
extern const uint8_t pc_font_8x12[FONT_GLYPHS * 12];
extern const uint8_t pc_font_8x10[FONT_GLYPHS * 10];
extern const uint8_t pc_font_8x9[FONT_GLYPHS * 9];

static struct {
	uint8_t misc;
	uint8_t seq_index, seq[8];
	uint8_t gc_index, gc[16];
	uint8_t crtc_index, crtc[32];
	uint8_t attr_index, attr[32];
	bool attr_data;               // the attribute controller's flip-flop: data next
	uint8_t dac[256][3];
	uint8_t dac_write, dac_read, dac_part, dac_state;
	uint8_t pel_mask;
	uint64_t refreshed_ns;
} vga;

static uint8_t vram[VRAM_SIZE];
static uint16_t lut[16];
static uint16_t font[FONT_MAX];
static uint32_t decoded[PC_COLS * PC_ROWS];
static gfx_cells_t cells;
static unsigned out_w, out_h, out_room, out_bottom; // pc_video's; out_bottom kept for the status line, or 0

// Mode 3 as the VGA BIOS leaves it, for the picture before it runs.
static const uint8_t crtc_mode3[25] = {
	0x5f, 0x4f, 0x50, 0x82, 0x55, 0x81, 0xbf, 0x1f, 0x00, 0x4f, 0x0d, 0x0e, 0x00, 0x00, 0x00, 0x00,
	0x9c, 0x8e, 0x8f, 0x28, 0x1f, 0x96, 0xb9, 0xa3, 0xff,
};
static const uint8_t attr_mode3[21] = {
	0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x14, 0x07, 0x38, 0x39, 0x3a, 0x3b, 0x3c, 0x3d, 0x3e, 0x3f,
	0x0c, 0x00, 0x0f, 0x08, 0x00,
};

void pc_vga_reset(void) {
	memset(&vga, 0, sizeof vga);
	memset(vram, 0, sizeof vram);
	vga.misc = 0x67;
	vga.seq[0] = 0x03;
	vga.seq[1] = 0x00; // 9-dot cells
	vga.seq[2] = 0x03;
	vga.seq[4] = 0x02;
	vga.gc[5] = 0x10;
	vga.gc[6] = 0x0e;  // text, B8000h, odd/even
	vga.gc[7] = 0x0f;
	vga.gc[8] = 0xff;
	memcpy(vga.crtc, crtc_mode3, sizeof crtc_mode3);
	memcpy(vga.attr, attr_mode3, sizeof attr_mode3);
	vga.attr_index = 0x20;
	for (unsigned i = 0; i < 64; ++i) { // the EGA's 64 colors
		vga.dac[i][0] = (uint8_t)((i >> 2 & 1) * 42 + (i >> 5 & 1) * 21);
		vga.dac[i][1] = (uint8_t)((i >> 1 & 1) * 42 + (i >> 4 & 1) * 21);
		vga.dac[i][2] = (uint8_t)((i & 1) * 42 + (i >> 3 & 1) * 21);
	}
	vga.pel_mask = 0xff;
	for (unsigned i = 0; i < PC_COLS * PC_ROWS; ++i) { // blank, gray on black
		vram[2 * i + 1] = 0x07;
	}
}

// ---- the registers

// The status register: vertical retrace the last 1.4 ms of a 70 Hz frame,
// the display off (horizontal retrace) every other 32 us besides.
static uint8_t status(void) {
	uint64_t us = pc_time_ns() / 1000u;
	bool vretrace = us % 14286u >= 12857u;
	bool hretrace = (us >> 5) & 1;
	return (uint8_t)((vretrace ? 0x08 : 0) | (vretrace || hretrace ? 0x01 : 0));
}

uint8_t pc_vga_read(unsigned port) {
	switch (port) {
	case 0x3c0:
		return vga.attr_index;
	case 0x3c1:
		return vga.attr[vga.attr_index & 31];
	case 0x3c2:
		return 0x10; // input status 0: the monitor sense line, a color monitor
	case 0x3c4:
		return vga.seq_index;
	case 0x3c5:
		return vga.seq[vga.seq_index & 7];
	case 0x3c6:
		return vga.pel_mask;
	case 0x3c7:
		return vga.dac_state;
	case 0x3c8:
		return vga.dac_write;
	case 0x3c9: {
		uint8_t v = vga.dac[vga.dac_read][vga.dac_part];
		if (++vga.dac_part == 3) {
			vga.dac_part = 0;
			++vga.dac_read;
		}
		return v;
	}
	case 0x3cc:
		return vga.misc;
	case 0x3ce:
		return vga.gc_index;
	case 0x3cf:
		return vga.gc[vga.gc_index & 15];
	case 0x3b4:
	case 0x3d4:
		return vga.crtc_index;
	case 0x3b5:
	case 0x3d5:
		return vga.crtc[vga.crtc_index & 31];
	case 0x3ba:
	case 0x3da:
		vga.attr_data = false;
		return status();
	default:
		return 0xff;
	}
}

void pc_vga_write(unsigned port, uint8_t value) {
	switch (port) {
	case 0x3c0:
		if (vga.attr_data) {
			if ((vga.attr_index & 31) < 21) {
				vga.attr[vga.attr_index & 31] = value;
			}
		} else {
			vga.attr_index = value & 0x3f;
		}
		vga.attr_data = !vga.attr_data;
		break;
	case 0x3c2:
		vga.misc = value;
		break;
	case 0x3c4:
		vga.seq_index = value;
		break;
	case 0x3c5:
		vga.seq[vga.seq_index & 7] = value;
		break;
	case 0x3c6:
		vga.pel_mask = value;
		break;
	case 0x3c7:
		vga.dac_read = value;
		vga.dac_part = 0;
		vga.dac_state = 0x00;
		break;
	case 0x3c8:
		vga.dac_write = value;
		vga.dac_part = 0;
		vga.dac_state = 0x03;
		break;
	case 0x3c9:
		vga.dac[vga.dac_write][vga.dac_part] = value & 0x3f;
		if (++vga.dac_part == 3) {
			vga.dac_part = 0;
			++vga.dac_write;
		}
		break;
	case 0x3ce:
		vga.gc_index = value;
		break;
	case 0x3cf:
		vga.gc[vga.gc_index & 15] = value;
		break;
	case 0x3b4:
	case 0x3d4:
		vga.crtc_index = value;
		break;
	case 0x3b5:
	case 0x3d5:
		if ((vga.crtc_index & 31) < 25) {
			vga.crtc[vga.crtc_index & 31] = value;
		}
		break;
	default:
		break;
	}
}

// ---- the memory

// addr's offset in the text memory, or -1: outside the window, not text
// mode, or a plane text mode does not show (the font's).
static int32_t text_offset(uint32_t addr, bool write) {
	if (vga.gc[6] & 1) {
		return -1; // graphics
	}
	if (write ? !(vga.seq[2] & 3) : (vga.gc[4] & 3) >= 2) {
		return -1; // planes 2 and 3
	}
	uint32_t base;
	uint32_t size;
	switch (vga.gc[6] >> 2 & 3) {
	case 0:
		base = 0xa0000;
		size = 0x20000;
		break;
	case 1:
		base = 0xa0000;
		size = 0x10000;
		break;
	case 2:
		base = 0xb0000;
		size = 0x8000;
		break;
	default:
		base = 0xb8000;
		size = 0x8000;
		break;
	}
	if (addr < base || addr >= base + size) {
		return -1;
	}
	return (int32_t)((addr - base) & (VRAM_SIZE - 1));
}

uint8_t pc_vga_mem_read(uint32_t addr) {
	int32_t off = text_offset(addr, false);
	return off < 0 ? 0xff : vram[off];
}

void pc_vga_mem_write(uint32_t addr, uint8_t value) {
	int32_t off = text_offset(addr, true);
	if (off >= 0) {
		vram[off] = value;
	}
}

// The text rows the CRTC shows: its display lines over the character's
// height, 1 to PC_ROWS.
static unsigned text_rows(void) {
	unsigned char_h = (vga.crtc[9] & 31u) + 1u;
	unsigned lines = (vga.crtc[0x12] | (vga.crtc[7] & 0x02u) << 7 | (vga.crtc[7] & 0x40u) << 3) + 1u;
	unsigned rows = lines / char_h;
	return rows > PC_ROWS ? PC_ROWS : rows ? rows : 1;
}

char pc_char(unsigned col, unsigned row) {
	unsigned cols = vga.crtc[1] + 1u;
	if (col >= cols || row >= text_rows()) {
		return 0;
	}
	uint32_t start = (uint32_t)(vga.crtc[0x0c] << 8 | vga.crtc[0x0d]) * 2u;
	return (char)vram[(start + row * (vga.crtc[0x13] * 4u) + col * 2u) & (VRAM_SIZE - 1)];
}

// ---- the picture

static uint16_t rgb565(const uint8_t *c) {
	return (uint16_t)((c[0] >> 1) << 11 | c[1] << 5 | c[2] >> 1);
}

// The attribute controller and the DAC: an attribute nibble's color.
static void colors(void) {
	uint8_t mode = vga.attr[0x10];
	uint8_t select = vga.attr[0x14];
	for (unsigned i = 0; i < 16; ++i) {
		uint8_t p = vga.attr[i] & 0x3f;
		uint8_t index = mode & 0x80 ? (uint8_t)((p & 0x0f) | (select & 0x03) << 4) : p;
		index = (uint8_t)((index | (select & 0x0c) << 4) & vga.pel_mask);
		lut[i] = rgb565(vga.dac[index]);
	}
}

// The fonts, largest first: the first whose 80 columns fit the output's
// width and whose rows fit above the status line is shown; failing that,
// over it; failing that, the smallest, its last rows cut off.
// font_gen.py makes fonts 8 pixels wide of bytes, wider ones of words.
static const struct {
	const uint16_t *wide;
	const uint8_t *narrow;
	uint8_t w, cell, rows;
} fonts[] = {
	{pc_font_12x24, NULL, 12, 12, 24},
	{pc_font_10x20, NULL, 10, 10, 20},
	{pc_font_9x16, NULL, 9, 9, 16},
	{NULL, pc_font_8x16, 8, 8, 16},
	{NULL, pc_font_8x14, 8, 8, 14},
	{NULL, pc_font_8x12, 8, 8, 12},
	{NULL, pc_font_8x10, 8, 8, 10},
	{NULL, pc_font_8x9, 8, 8, 9},
};
#define FONTS (sizeof fonts / sizeof fonts[0])
#define FONT_NONE FONTS
#define PC_ROWS_USUAL 25u

static unsigned font_index = FONT_NONE;

static bool font_fits(unsigned f, unsigned rows, unsigned height) {
	return PC_COLS * fonts[f].cell <= out_w && rows * fonts[f].rows <= height;
}

// The font for rows text rows, copied into SRAM (core 1 must not read
// flash) when it changes; out_bottom, the status line's room kept or not.
static void choose_font(unsigned rows) {
	unsigned f = 0;
	while (f < FONTS && !font_fits(f, rows, out_h - out_room)) {
		++f;
	}
	out_bottom = out_room;
	if (f == FONTS) {
		out_bottom = 0;
		f = 0;
		while (f < FONTS - 1 && !font_fits(f, rows, out_h)) {
			++f;
		}
	}
	if (f == font_index) {
		return;
	}
	font_index = f;
	unsigned n = FONT_GLYPHS * fonts[f].rows;
	if (fonts[f].wide) {
		memcpy(font, fonts[f].wide, n * sizeof font[0]);
	} else {
		for (unsigned i = 0; i < n; ++i) {
			font[i] = fonts[f].narrow[i];
		}
	}
	cells.font_rows = fonts[f].rows;
	cells.glyph_w = fonts[f].w;
	cells.cell_w = fonts[f].cell;
}

static void update(bool now_anyway) {
	if (!cells.decoded) {
		return; // no picture yet (pc_video)
	}
	uint64_t now = pc_time_ns();
	if (!now_anyway && now - vga.refreshed_ns < 16000000u) {
		return; // 60 times a second is enough
	}
	vga.refreshed_ns = now;
	unsigned cols = vga.crtc[1] + 1u;
	unsigned char_h = (vga.crtc[9] & 31u) + 1u;
	unsigned rows = text_rows();
	if (cols > PC_COLS) {
		cols = PC_COLS;
	}
	if (cols != cells.cols || rows != cells.rows) {
		choose_font(rows);
		cells.cols = (uint16_t)cols;
		cells.rows = (uint16_t)rows;
		gfx_place_center(&cells.place, out_w, out_h - out_bottom, cols * cells.cell_w, rows * cells.font_rows, 1, 1);
		cells.place.out_h = (uint16_t)out_h;
	}
	cells.start = (uint32_t)(vga.crtc[0x0c] << 8 | vga.crtc[0x0d]) * 2u;
	cells.stride = (uint16_t)(vga.crtc[0x13] * 4u);
	cells.blink_attr = vga.attr[0x10] & 0x08;
	cells.line_dup = (vga.attr[0x10] & 0x04) && cells.cell_w > cells.glyph_w;
	uint32_t cursor = (uint32_t)(vga.crtc[0x0e] << 8 | vga.crtc[0x0f]) * 2u - cells.start;
	unsigned crow = cells.stride ? (cursor & (VRAM_SIZE - 1)) / cells.stride : 0;
	unsigned ccol = cells.stride ? (cursor & (VRAM_SIZE - 1)) % cells.stride / 2u : 0;
	bool off = (vga.crtc[0x0a] & 0x20) || crow >= rows || ccol >= cols;
	cells.cursor_row = off ? -1 : (int16_t)crow;
	cells.cursor_col = off ? -1 : (int16_t)ccol;
	unsigned top = (vga.crtc[0x0a] & 31u) * cells.font_rows / char_h;
	unsigned bottom = ((vga.crtc[0x0b] & 31u) + 1u) * cells.font_rows / char_h;
	if (bottom > cells.font_rows) {
		bottom = cells.font_rows;
	}
	cells.cursor_top = (uint8_t)(top < bottom ? top : bottom - 1u);
	cells.cursor_bottom = (uint8_t)(bottom - 1u);
	uint64_t frames = now / 14285714u; // 70 Hz
	cells.cursor_hidden = frames >> 3 & 1;
	cells.blink_hidden = frames >> 4 & 1;
	colors();
	gfx_cells_refresh(&cells);
}

void pc_vga_update(void) {
	update(false);
}

gfx_cells_t *pc_video(unsigned w, unsigned h, unsigned bottom) {
	out_w = w;
	out_h = h;
	out_room = bottom;
	font_index = FONT_NONE;
	cells = (gfx_cells_t){
		.mem = vram, .mem_mask = VRAM_SIZE - 1, .cols = 0, .rows = 0, .stride = 2 * PC_COLS,
		.cell_bytes = 2, .font = font, .cursor_row = -1, .cursor_col = -1, .lut = lut, .decoded = decoded,
	};
	choose_font(PC_ROWS_USUAL);
	update(true);
	return &cells;
}
