// VGA (bd adn.5): the guest's VGA is lib/tiny386/vga.c (its registers and
// the four planes, as the CPU reaches them); this is the machine's side of
// it and the picture. Text modes are drawn as the VGA would draw them:
// characters and attributes from planes 0 and 1 at the CRTC's start
// address and row offset, glyphs from the fonts in plane 2 (the VGA BIOS's,
// or a program's), colors from the attribute controller and the DAC,
// through gfx_cells (core 1). Core 0 decodes the cells, and the glyphs
// again when plane 2 is written. Graphics modes show black for now.
//
// The planes are interleaved, address a's byte of plane p at
// vram[a * 4 + p] (vga.h); their memory is the program's (pc_config_t),
// in SRAM, as core 1 reads it.

#include <string.h>

#include "pc_internal.h"
#include "vga.h"

// The fonts as gfx_cells takes them: a glyph's rows as words, bit 0 the
// leftmost pixel, GLYPH_STRIDE words a glyph. 8 KB of SRAM: one font of
// up to 16 rows (the VGA BIOS's 8x8, 8x14, 8x16, nearly any program's), or
// two (attribute bit 3 picks one, SR03h says which) of up to 8. A taller
// font shows its first 16 rows (the cells' lower rows show the next
// glyph's): more once the shell's raster lends its memory (bd adn.5).
#define GLYPH_STRIDE_MAX 16u
#define FONT_WORDS (256u * GLYPH_STRIDE_MAX)
#define FONT_SLOT_ADDRESSES 8192u // a font slot's addresses in plane 2 (8 KB)
#define GLYPH_ADDRESSES 32u       // a glyph's in its slot: 32 rows at most

static VGAState vga;
// The last glyph's rows past the stride (a taller font) stay inside.
static uint16_t font[FONT_WORDS + 32u];
_Static_assert(FONT_WORDS <= GFX_CELL_OFFSET_LIMIT, "glyph offsets fit gfx_cells' words");
static uint32_t decoded[PC_COLS * PC_ROWS];
static uint16_t lut[16];
static gfx_cells_t cells;
static unsigned out_w, out_h, out_bottom; // pc_video's
static uint64_t refreshed_ns;
// The fonts as last decoded: their slots in plane 2 and rows.
static unsigned font_a, font_b, font_rows, glyph_stride;
static bool font_valid;

void pc_vga_reset(void) {
	vga_init(&vga, config_vram(), (int)config_vram_size());
	vga.plane_updated = 0x0f;
	font_valid = false;
}

uint8_t pc_vga_read(unsigned port) {
	return (uint8_t)vga_ioport_read(&vga, port);
}

void pc_vga_write(unsigned port, uint8_t value) {
	vga_ioport_write(&vga, port, value);
}

uint8_t pc_vga_mem_read(uint32_t addr) {
	return vga_mem_read(&vga, addr);
}

void pc_vga_mem_write(uint32_t addr, uint8_t value) {
	vga_mem_write(&vga, addr, value);
}

void pc_vga_mem_write16(uint32_t addr, uint16_t value) {
	vga_mem_write16(&vga, addr, value);
}

void pc_vga_mem_write32(uint32_t addr, uint32_t value) {
	vga_mem_write32(&vga, addr, value);
}

void pc_vga_step(void) {
	(void)vga_step(&vga);
}

// ---- the CRTC's text geometry

static unsigned char_height(void) {
	return (vga.cr[9] & 31u) + 1u;
}

// Scan lines shown: the vertical display end (10 bits) plus one.
static unsigned display_lines(void) {
	return (vga.cr[0x12] | (vga.cr[7] & 0x02u) << 7 | (vga.cr[7] & 0x40u) << 3) + 1u;
}

static unsigned text_cols(void) {
	unsigned cols = vga.cr[1] + 1u;
	return cols > PC_COLS ? PC_COLS : cols;
}

static unsigned text_rows(void) {
	unsigned lines = display_lines();
	if (vga.cr[9] & 0x80) {
		lines /= 2; // double scan: each line twice
	}
	unsigned rows = lines / char_height();
	return rows > PC_ROWS ? PC_ROWS : rows ? rows : 1;
}

static uint32_t start_address(void) {
	return (uint32_t)(vga.cr[0x0c] << 8 | vga.cr[0x0d]);
}

// Addresses from a text row to the next: CR13h counts words.
static uint32_t row_addresses(void) {
	return vga.cr[0x13] * 2u;
}

static uint32_t address_mask(void) {
	uint32_t n = config_vram_size() / 4u, m = 1;
	while (m * 2u <= n) {
		m *= 2u;
	}
	return m - 1u;
}

char pc_char(unsigned col, unsigned row) {
	if (vga.gr[6] & 1 || col >= text_cols() || row >= text_rows()) {
		return 0;
	}
	uint32_t a = (start_address() + row * row_addresses() + col) & address_mask();
	return (char)vga.vga_ram[a * 4u];
}

// ---- the picture

static uint16_t rgb565(const uint8_t *c) {
	return (uint16_t)((c[0] >> 1) << 11 | (c[1] & 0x3f) << 5 | c[2] >> 1);
}

// The attribute controller and the DAC: an attribute nibble's color.
static void colors(void) {
	uint8_t mode = vga.ar[0x10], select = vga.ar[0x14];
	for (unsigned i = 0; i < 16; ++i) {
		unsigned v = vga.ar[i];
		v = mode & 0x80 ? (select & 0x0fu) << 4 | (v & 0x0fu) : (select & 0x0cu) << 4 | (v & 0x3fu);
		lut[i] = rgb565(&vga.palette[(v & vga.dac_mask) * 3u]);
	}
}

// SR03h's character map select: font A (attribute bit 3 clear) and B,
// as slots 0-7 of plane 2.
static unsigned slot_a(void) {
	unsigned v = vga.sr[3];
	return (v >> 5 & 1u) | (v >> 1 & 6u);
}

static unsigned slot_b(void) {
	unsigned v = vga.sr[3];
	return (v >> 4 & 1u) | (v << 1 & 6u);
}

static uint16_t reverse8(uint8_t b) {
	b = (uint8_t)((b & 0xf0) >> 4 | (b & 0x0f) << 4);
	b = (uint8_t)((b & 0xcc) >> 2 | (b & 0x33) << 2);
	b = (uint8_t)((b & 0xaa) >> 1 | (b & 0x55) << 1);
	return b;
}

// One font slot's glyphs, rows rows each, into font from glyph first on,
// stride words apart.
static void decode_font(unsigned slot, unsigned first, unsigned rows, unsigned stride) {
	const uint8_t *ram = vga.vga_ram;
	const uint32_t size = config_vram_size();
	for (unsigned g = 0; g < 256; ++g) {
		uint32_t a = slot * FONT_SLOT_ADDRESSES + g * GLYPH_ADDRESSES;
		uint16_t *o = &font[(first + g) * stride];
		for (unsigned r = 0; r < rows; ++r) {
			uint32_t i = (a + r) * 4u + 2u;
			o[r] = i < size ? reverse8(ram[i]) : 0;
		}
	}
}

// The fonts again when plane 2 was written or another is chosen.
static void fonts(unsigned rows) {
	unsigned a = slot_a(), b = slot_b();
	unsigned stride = rows < GLYPH_STRIDE_MAX ? rows : GLYPH_STRIDE_MAX;
	if (stride * 512u > FONT_WORDS) {
		b = a; // too tall for two: font A only
	}
	if (font_valid && !(vga.plane_updated & 4) && a == font_a && b == font_b && rows == font_rows) {
		return;
	}
	vga.plane_updated &= (uint8_t)~4u;
	decode_font(a, 0, stride, stride);
	if (b != a) {
		decode_font(b, 256, stride, stride);
	}
	glyph_stride = stride;
	font_a = a;
	font_b = b;
	font_rows = rows;
	font_valid = true;
}

// The cells as words for gfx_cells_line (what gfx_cells_refresh does for
// plainer text memory): character and attribute from planes 0 and 1, the
// font by attribute bit 3, blink applied.
static void decode_cells(void) {
	const uint8_t *ram = vga.vga_ram;
	const uint32_t mask = address_mask();
	const bool two_fonts = font_b != font_a;
	for (unsigned i = 0; i < 16; ++i) {
		cells.colors[i] = (uint32_t)lut[i] << 16 | lut[i];
	}
	uint32_t *d = decoded;
	for (unsigned r = 0; r < cells.rows; ++r) {
		uint32_t a = start_address() + r * row_addresses();
		for (unsigned c = 0; c < cells.cols; ++c, ++a) {
			const uint8_t *cell = &ram[(a & mask) * 4u];
			unsigned ch = cell[0], at = cell[1];
			unsigned fg = at & 15u, bg = at >> 4;
			if (cells.blink_attr) {
				bg &= 7u;
				if (at & 0x80 && cells.blink_hidden) {
					fg = bg;
				}
			}
			unsigned glyph = two_fonts && at & 8 ? 256u + ch : ch;
			unsigned dup = cells.line_dup && ch >= 0xc0 && ch <= 0xdf;
			// The VGA underlines foreground x001 on background x000 (blink
			// and intensity aside) at CR14h's row; colors put it out of the
			// cell (1Fh).
			uint32_t ul = (at & 0x77u) == 0x01u ? GFX_CELL_UNDERLINE : 0;
			*d++ = gfx_cell_word(glyph, glyph_stride, bg << 4 | fg) | (dup ? GFX_CELL_DUP : 0) | ul;
		}
	}
}

static void cursor(void) {
	uint32_t off = (uint32_t)(vga.cr[0x0e] << 8 | vga.cr[0x0f]) - start_address();
	uint32_t per_row = row_addresses();
	unsigned row = per_row ? off / per_row : 0, col = per_row ? off % per_row : 0;
	unsigned top = vga.cr[0x0a] & 31u, bottom = vga.cr[0x0b] & 31u;
	if (bottom >= cells.font_rows) {
		bottom = cells.font_rows - 1u;
	}
	bool off_screen = (vga.cr[0x0a] & 0x20) || row >= cells.rows || col >= cells.cols || top > bottom;
	cells.cursor_row = off_screen ? -1 : (int16_t)row;
	cells.cursor_col = off_screen ? -1 : (int16_t)col;
	cells.cursor_top = (uint8_t)top;
	cells.cursor_bottom = (uint8_t)bottom;
}

static void update(bool now_anyway) {
	if (!out_w) {
		return; // no picture yet (pc_video)
	}
	uint64_t now = pc_time_ns();
	if (!now_anyway && now - refreshed_ns < 16000000u) {
		return; // 60 times a second is enough
	}
	refreshed_ns = now;
	if (vga.gr[6] & 1 || !(vga.ar_index & 0x20)) {
		// Graphics (not drawn yet), or the attribute controller's palette
		// being loaded (the screen is blank then): black.
		cells.rows = 0;
		return;
	}
	unsigned rows = char_height();
	fonts(rows);
	unsigned cols = text_cols(), text = text_rows();
	unsigned cell_w = vga.sr[1] & 0x01 ? 8u : 9u;
	unsigned xs = vga.sr[1] & 0x08 ? 2u : 1u, ys = vga.cr[9] & 0x80 ? 2u : 1u;
	if (cell_w == 9 && cols * 9u * xs > out_w) {
		cell_w = 8; // a 640-pixel output: the ninth column goes
	}
	cells.font_rows = (uint8_t)rows;
	cells.glyph_w = 8;
	cells.cell_w = (uint8_t)cell_w;
	cells.cols = (uint16_t)cols;
	cells.rows = (uint16_t)text;
	cells.line_dup = (vga.ar[0x10] & 0x04) && cell_w == 9;
	cells.blink_attr = vga.ar[0x10] & 0x08;
	cells.underline_row = (uint8_t)((vga.cr[0x14] & 31u) + 1u);
	unsigned room = out_h - out_bottom;
	if (text * rows * ys > room) {
		room = out_h; // over the status line rather than cut off
	}
	gfx_place_center(&cells.place, out_w, room, cols * cell_w, text * rows, xs, ys);
	cells.place.out_h = (uint16_t)out_h;
	uint64_t frames = now / 14285714u; // 70 Hz
	cells.cursor_hidden = frames >> 3 & 1;
	cells.blink_hidden = frames >> 4 & 1;
	cursor();
	colors();
	decode_cells();
}

void pc_vga_update(void) {
	update(false);
}

gfx_cells_t *pc_video(unsigned w, unsigned h, unsigned bottom) {
	out_w = w;
	out_h = h;
	out_bottom = bottom;
	cells = (gfx_cells_t){
		.mem = NULL, .cols = 0, .rows = 0, .cell_bytes = 4, .font = font, .cursor_row = -1,
		.cursor_col = -1, .lut = lut, .decoded = decoded,
	};
	update(true);
	return &cells;
}

