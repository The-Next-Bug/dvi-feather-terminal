// VGA (bd adn.5): the guest's VGA is lib/tiny386/vga.c (its registers and
// the four planes, as the CPU reaches them); this is the machine's side of
// it and the picture. Text modes are drawn as the VGA would draw them:
// characters and attributes from planes 0 and 1 at the CRTC's start
// address and row offset, glyphs from the fonts in plane 2 (the VGA BIOS's,
// or a program's; packed copies of the two in use, load_fonts), colors from the attribute controller and the DAC,
// through gfx_vga_text (core 1), which draws each line from its words of the
// planes as the card's CRTC does: nothing is decoded ahead (bd adn.5.5). The CGA modes (04h-06h) and the
// 16-color planar ones (EGA's 0Dh, 0Eh and 10h, VGA's 11h and 12h) and the
// 256-color ones (13h, mode X) go the same way through gfx_vga_packed (bd
// adn.5.2, adn.5.3, adn.5.4). Core 0 sets their state from the registers.
//
// The planes are interleaved, address a's byte of plane p at
// vram[a * 4 + p] (vga.h); their memory is the program's (pc_config_t): on the
// boards the PSRAM, which core 1 never reads (gfx_stage.h fetches the lines).

#include <string.h>

#include "pc_internal.h"
#include "vga.h"

#define FONT_SLOT_ADDRESSES 8192u // a font slot's addresses in plane 2 (8 KB)

static VGAState vga;
static gfx_vga_t picture;
static unsigned out_w, out_h, out_bottom; // pc_video's
static uint64_t refreshed_ns;

static uint32_t start_address(void) {
	return (uint32_t)(vga.cr[0x0c] << 8 | vga.cr[0x0d]);
}

// The guest's display has begun again and the next image, below its border, has
// not: a VGA has taken that image's address and first row by now.
static bool address_taken(void) {
	const uint32_t ended = picture.ended;
	return ended && picture.begun == ended && !(vga.st01 & 0x08);
}

static bool address_waits; // one set since then: for the image after

// How the picture is moved, as the registers have it: for the next image.
static void next_image(void) {
	static uint32_t start;
	static uint8_t row;
	const uint8_t preset = vga.cr[8], bytes = preset >> 5 & 3u;
	address_waits = address_taken();
	if (!address_waits) {
		start = start_address();
		row = preset & 31u;
	}
	picture.next_start = start + bytes;
	// Line compare counts the monitor's lines, both of a doubled one.
	unsigned above = (vga.cr[0x18] | (vga.cr[7] & 0x10u) << 4 | (vga.cr[9] & 0x40u) << 3) + 1u;
	above = vga.cr[9] & 0x80 ? (above + 1u) / 2u : above;
	const uint8_t pan = vga.ar[0x13] & 15u;
	unsigned pixels = pan & 7u;
	if (vga.gr[6] & 1) {
		pixels = vga.gr[5] & 0x40 ? pixels / 2u : pixels; // 256 colors: two dots each
	} else if (!(vga.sr[1] & 1)) {
		pixels = pan < 8 ? pan + 1u : 0; // characters of 9 dots: 8 is none
		pixels = pixels == 8 && picture.text.cell_w == 8 ? 7u : pixels; // shown as 8
	}
	picture.next_view.split = (uint16_t)above;
	picture.next_view.row = row;
	picture.next_view.pan = (uint8_t)pixels;
	picture.next_view.bytes = bytes;
	picture.next_view.split_pans = !(vga.ar[0x10] & 0x20);
}

void pc_vga_step(void) {
	// The guest's vertical retrace begins as an image ends on the screen
	// (gfx_vga_t's retraces); without a picture (set-up, the screen blanked), by the clock.
	static uint32_t retraces;
	const uint32_t n = picture.retraces;
	if (n != retraces) {
		retraces = n;
		vga_frame(&vga);
	}
	(void)vga_step(&vga);
	if (address_waits && !address_taken()) {
		next_image();
	}
}

void pc_vga_reset(void) {
	vga_init(&vga, config_vram(), (int)config_vram_size());
	vga.plane_updated = 0x0f;
}

uint8_t pc_vga_read(unsigned port) {
	if (port == 0x3da || port == 0x3ba) {
		pc_vga_step(); // a program may be waiting for just this
	}
	return (uint8_t)vga_ioport_read(&vga, port);
}

void pc_vga_write(unsigned port, uint8_t value) {
	vga_ioport_write(&vga, port, value);
	if (port == 0x3d5 || port == 0x3b5 || port == 0x3c0) {
		next_image(); // now, not at update's
	}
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

// The attribute controller and the DAC: a pixel value's (an attribute
// nibble's) color, doubled.
static uint32_t color(unsigned i) {
	const uint8_t mode = vga.ar[0x10], select = vga.ar[0x14];
	unsigned v = vga.ar[i];
	v = mode & 0x80 ? (select & 0x0fu) << 4 | (v & 0x0fu) : (select & 0x0cu) << 4 | (v & 0x3fu);
	uint16_t c = rgb565(&vga.palette[(v & vga.dac_mask) * 3u]);
	return (uint32_t)c << 16 | c;
}

// SR03h's character map select: the fonts for attribute bit 3 clear (bits 0,
// 1 and 4) and set (2, 3 and 5), as slots 0-7 of plane 2: 8 KB each, the map
// numbers' order being 0, 2, 4, 6, 1, 3, 5, 7. (IBM calls them B and A.)
static unsigned slot_a(void) {
	unsigned v = vga.sr[3];
	return (v >> 4 & 1u) | (v << 1 & 6u);
}

static unsigned slot_b(void) {
	unsigned v = vga.sr[3];
	return (v >> 5 & 1u) | (v >> 1 & 6u);
}

uint32_t pc_font_address(bool b) {
	return (b ? slot_b() : slot_a()) * FONT_SLOT_ADDRESSES;
}

// The copies core 1 draws text with (bd adn.30.7). Each keeps its slot when
// the guest swaps the two, so nothing is copied then and no line shows the
// wrong one.
#define NO_SLOT 0xffu
static uint8_t copy_slot[2] = {NO_SLOT, NO_SLOT};
static unsigned copy_rows; // of each glyph

static uint8_t *copy_at(unsigned i) {
	return config_fonts() + i * GFX_VGA_FONT_SIZE;
}

static void load_font(unsigned i, unsigned slot, bool again) {
	if (copy_slot[i] == slot && !again) {
		return;
	}
	copy_slot[i] = (uint8_t)slot;
	uint8_t *to = copy_at(i);
	const uint32_t from = slot * FONT_SLOT_ADDRESSES, end = config_vram_size() / 4u;
	for (uint32_t glyph = 0; glyph < GFX_VGA_FONT_SIZE; glyph += GFX_VGA_GLYPH_ROWS) {
		for (uint32_t a = glyph; a < glyph + copy_rows; ++a) {
			to[a] = from + a < end ? vga.vga_ram[(from + a) * 4u + 2u] : 0;
		}
	}
}

// Again after a write to plane 2 (in a graphics mode too: seen once text is
// back), only the rows the mode shows.
static void load_fonts(gfx_vga_text_t *text) {
	const bool again = vga.plane_updated & 4u || text->char_h > copy_rows;
	if (again) {
		vga.plane_updated &= (uint8_t)~4u;
		copy_rows = text->char_h;
	}
	const unsigned a = slot_a(), b = slot_b();
	const unsigned at = copy_slot[0] == a ? 0 : copy_slot[1] == a || copy_slot[0] == b ? 1 : 0;
	load_font(at, a, again);
	if (a != b) {
		load_font(at ^ 1u, b, again);
	} else if (again) {
		copy_slot[at ^ 1u] = NO_SLOT;
	}
	text->font_a = copy_at(at);
	text->font_b = copy_at(a != b ? at ^ 1u : at);
}

static void cursor(gfx_vga_text_t *text) {
	const uint32_t at = (uint32_t)(vga.cr[0x0e] << 8 | vga.cr[0x0f]);
	uint32_t off = at - picture.next_start;
	uint32_t per_row = row_addresses();
	unsigned row = per_row ? off / per_row : 0, col = per_row ? off % per_row : 0;
	unsigned top = vga.cr[0x0a] & 31u, bottom = vga.cr[0x0b] & 31u;
	if (bottom >= text->char_h) {
		bottom = text->char_h - 1u;
	}
	const bool none = (vga.cr[0x0a] & 0x20) || top > bottom;
	// One more of each may show in part.
	const bool off_screen = none || row > text->rows || col > text->cols;
	text->cursor_row = off_screen ? -1 : (int16_t)row;
	text->cursor_col = off_screen ? -1 : (int16_t)col;
	const uint32_t below = at - (picture.next_view.split_pans ? picture.next_view.bytes : 0);
	const bool no_split = none || !per_row || below / per_row > text->rows;
	text->split_cursor_row = no_split ? -1 : (int16_t)(below / per_row);
	text->split_cursor_col = no_split ? -1 : (int16_t)(below % per_row);
	text->cursor_top = (uint8_t)top;
	text->cursor_bottom = (uint8_t)bottom;
}

// w x h guest pixels at the registers' scale, centered over the bottom
// lines, or over the status line too rather than cut off.
// dots: the dot clocks a pixel takes (256 colors: 2).
static void place(gfx_place_t *p, unsigned w, unsigned h, unsigned dots) {
	unsigned xs = vga.sr[1] & 0x08 ? 2u * dots : dots, ys = vga.cr[9] & 0x80 ? 2u : 1u;
	unsigned room = out_h - out_bottom;
	if (h * ys > room) {
		room = out_h;
	}
	gfx_place_center(p, out_w, room, w, h, xs, ys);
	p->out_h = (uint16_t)out_h;
}

static void update_text(uint64_t now) {
	gfx_vga_text_t *text = &picture.text;
	unsigned char_h = char_height();
	unsigned cols = text_cols(), rows = text_rows();
	unsigned cell_w = vga.sr[1] & 0x01 ? 8u : 9u;
	if (cell_w == 9 && cols * (vga.sr[1] & 0x08 ? 18u : 9u) > out_w) {
		cell_w = 8; // a 640-pixel output: the ninth column goes
	}
	place(&text->place, cols * cell_w, rows * char_h, 1);
	text->planes = (const uint32_t *)(const void *)vga.vga_ram;
	text->mask = address_mask();
	text->stride = row_addresses();
	text->cols = (uint16_t)cols;
	text->rows = (uint16_t)rows;
	text->char_h = (uint8_t)char_h;
	load_fonts(text);
	text->cell_w = (uint8_t)cell_w;
	text->line_dup = (vga.ar[0x10] & 0x04) && cell_w == 9;
	text->blink_attr = vga.ar[0x10] & 0x08;
	// The VGA underlines at CR14h's row; colors put it out of the cell (1Fh).
	text->underline_row = (uint8_t)((vga.cr[0x14] & 31u) + 1u);
	uint64_t frames = now / 14285714u; // 70 Hz
	text->cursor_hidden = frames >> 3 & 1;
	text->blink_hidden = frames >> 4 & 1;
	for (unsigned i = 0; i < 16; ++i) {
		text->colors[i] = color(i);
	}
	cursor(text);
}

// The bits a pixel of the graphics mode set, for gfx_vga_packed: 2 with the
// shift registers interleaved (GR05h bit 5: modes 04h and 05h), 1 with plane 0 alone (AR12h: modes 06h and 0Fh), 4 with more of
// the planes, 8 for the 256 colors (GR05h bit 6).
static unsigned packed_bpp(void) {
	unsigned shift = vga.gr[5] >> 5 & 3u;
	return shift == 1 ? 2u : shift ? 8u : (vga.ar[0x12] & 15u) == 1u ? 1u : 4u;
}

// Pixel value v's color with 256 of them: each half through the attribute
// controller's palette (which the BIOS sets to leave it as it is), then the
// DAC.
static uint32_t color_256(unsigned v) {
	const unsigned planes = vga.ar[0x12] & 15u;
	const unsigned d = (vga.ar[v >> 4 & planes] & 15u) << 4 | (vga.ar[v & planes] & 15u);
	const uint16_t c = rgb565(&vga.palette[(d & vga.dac_mask) * 3u]);
	return (uint32_t)c << 16 | c;
}

static void update_packed(unsigned bpp) {
	gfx_vga_packed_t *g = &picture.packed;
	unsigned lines = display_lines(), cols = vga.cr[1] + 1u; // 90 in a 360-pixel mode X
	if (vga.cr[9] & 0x80) {
		lines /= 2; // double scan: each line twice
	}
	if (bpp == 8) {
		place(&g->place, cols * 4u, lines, 2);
	} else {
		place(&g->place, cols * 8u, lines, 1);
	}
	g->planes = (const uint32_t *)(const void *)vga.vga_ram;
	g->mask = address_mask();
	g->stride = row_addresses();
	// CR17h bit 0 clear: the scan line's bit 0 for address bit 13, CGA's
	// two banks. vga.c packs odd/even memory (CR17h bit 6 clear: the CRTC
	// counts words) at half the address.
	g->bank = vga.cr[0x17] & 0x01 ? 0 : vga.cr[0x17] & 0x40 ? 0x2000u : 0x1000u;
	g->char_h = (uint8_t)char_height();
	g->bpp = (uint8_t)bpp;
	if (bpp == 8) {
		for (unsigned i = 0; i < 256; ++i) {
			gfx_vga_packed_color(g, (uint8_t)i, color_256(i));
		}
		g->cols = (uint16_t)cols;
		return;
	}
	uint32_t colors[16];
	for (unsigned i = 0; i < 16; ++i) {
		colors[i] = color(i & vga.ar[0x12]); // a plane not enabled reads 0
	}
	gfx_vga_packed_colors(g, colors);
	g->cols = (uint16_t)cols;
}

static void update(bool now_anyway) {
	if (!out_w) {
		return; // no picture yet (pc_video)
	}
	uint64_t now = pc_time_ns();
	if (!now_anyway && now - refreshed_ns < 16000000u) {
		return; // 60 times a second is enough: the characters show at once
	}
	refreshed_ns = now;
	// Core 1 reads these as they are written: a change of the mode may
	// show half made for a line or two, as on the card.
	next_image();
	if (now_anyway) { // the first picture: no frame to wait for
		picture.text.start = picture.packed.start = picture.next_start;
		picture.text.view = picture.packed.view = picture.next_view;
	}
	const bool graphics = vga.gr[6] & 1;
	if (!(vga.ar_index & 0x20)) {
		// The attribute controller's palette being loaded: the screen is
		// blank then.
		picture.text.rows = 0;
		picture.packed.cols = 0;
	} else if (graphics) {
		update_packed(packed_bpp());
		picture.packed_shown = true;
	} else {
		update_text(now);
		picture.packed_shown = false;
	}
}

void pc_vga_update(void) {
	update(false);
}

gfx_vga_t *pc_video(unsigned w, unsigned h, unsigned bottom) {
	out_w = w;
	out_h = h;
	out_bottom = bottom;
	picture = (gfx_vga_t){.text = {.cursor_row = -1, .cursor_col = -1}, .covered = (uint16_t)bottom};
	// All border until a mode is drawn: the guest's may be one that is not
	// (update), and core 1 needs the output's size for black lines too.
	gfx_place_center(&picture.text.place, w, h, 0, 0, 1, 1);
	picture.packed.place = picture.text.place;
	update(true);
	return &picture;
}
