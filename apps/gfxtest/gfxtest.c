// gfxtest (bd c0e.4.5): the scanout engine's guest pictures on a board.
// Pages of test patterns, each a guest's video memory shown by one of the
// composers (src/gfx/gfx.h) through video_set_guest: CGA, Tandy/PCjr and
// VGA mode 13h packed pixels, a split screen with a scrolling start
// address, palette cycling, and a PC-style text page. The status line
// stays a text row over the picture (video_set_text_rows), with core 1's
// time per line (video_stats), so each mode's cost can be read on the
// board.
//
// The pages are the guest in the platform's shell (shell.h, bd c0e.3.4),
// as keyview's event list is: their keys (1-8, Left/Right, Space), a
// start screen whose U installs FIRMWARE.UF2 (the way back to the
// terminal on boards without a BOOTSEL button, the Frankless units), and
// on the pages Ctrl+Alt+Del held for 2 s for the menu: the update, a
// restart, back. The menu and the firmware panel are text rows over the
// picture.
#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"

#include "crash.h"
#include "font.h"
#include "gfx.h"
#include "palette.h"
#include "raster.h"
#include "screen.h"
#include "settings.h"
#include "shell.h"
#include "system.h"
#include "usbkbd.h"
#include "video.h"

#define COLS 80
#define STATUS_ROW SHELL_STATUS_ROW
// The text rows over the picture: the status line, and the rows the menu
// or the firmware panel use while open (the picture shows around them).
#define ROWS_STATUS (1u << STATUS_ROW)
#define ROWS(top, n) (((1u << ((top) + (n))) - 1) & ~((1u << (top)) - 1))

#define USAGE_1 0x1E
#define USAGE_8 0x25
#define USAGE_SPACE 0x2C
#define USAGE_RIGHT 0x4F
#define USAGE_LEFT 0x50

static screen_t screen;
static settings_t settings;

// ---- the guest: its video memory, colors and composers ----

static uint8_t vmem[0x10000];
static uint16_t lut[2][256]; // [1]: the next colors while cycling
static uint16_t font_sram[FONT_GLYPHS * FONT_12X24_HEIGHT];
// Core 0's work for core 1 (gfx.h): the packed pages' byte tables, two so
// a palette change does not tear; the text page's decoded cells.
static uint32_t tables[2][GFX_EXPAND_TABLE_WORDS];
static unsigned table_used;
static uint32_t decoded[80 * 25];
static gfx_packed_t packed;
static gfx_cells_t cells;
static video_guest_t guest;

// RGB888 to RGB565.
static uint16_t rgb(unsigned r, unsigned g, unsigned b) {
	return (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | b >> 3);
}

// The 16 CGA/EGA colors (RGBI, brown's green halved).
static uint16_t cga_color(unsigned i) {
	unsigned hi = i & 8 ? 0x55 : 0;
	unsigned r = (i & 4 ? 0xaa : 0) + hi, g = (i & 2 ? 0xaa : 0) + hi, b = (i & 1 ? 0xaa : 0) + hi;
	if (i == 6) {
		g = 0x55;
	}
	return rgb(r, g, b);
}

typedef struct {
	const char *name;
	uint8_t bpp, banks;
	uint16_t w, h, stride;
	uint8_t xs, ys;      // at 1024 wide (fewer if they do not fit)
	uint8_t text;        // a text page
	uint8_t anim;        // 1 palette cycling, 2 scroll and split
} page_t;

// Animation state (animate), reset by page_show.
static uint32_t anim_at, blink_at, cursor_at;
static unsigned cycle_lut;

static page_t pages[] = {
	{"CGA 320x200, 4 colors, 2 banks", 2, 2, 320, 200, 80, 3, 3, 0, 0},
	{"CGA 640x200, 2 colors, 2 banks", 1, 2, 640, 200, 80, 1, 3, 0, 0},
	{"Tandy 160x200, 16 colors, 4 banks", 4, 4, 160, 200, 80, 6, 3, 0, 0},
	{"Tandy 320x200, 16 colors, 4 banks", 4, 4, 320, 200, 160, 3, 3, 0, 0},
	{"Tandy 640x200, 4 colors, 4 banks", 2, 4, 640, 200, 160, 1, 3, 0, 0},
	{"VGA 320x200, 256 colors, palette cycling", 8, 1, 320, 200, 320, 3, 3, 0, 1},
	// 256 lines of 256 bytes fill the 64 KB exactly, so the start address
	// wraps cleanly (320-byte lines do not: past the end they come back
	// 256 bytes along, as on a VGA).
	{"256x200, 256 colors: start address scroll, split at line 150", 8, 1, 256, 200, 256, 4, 3, 0, 2},
	{"Text 80x25, 16 colors, blink and cursor", 0, 0, 80, 25, 160, 1, 1, 1, 0},
};
#define PAGES (sizeof pages / sizeof pages[0])
static unsigned page;

static void put(const gfx_packed_t *g, unsigned x, unsigned y, unsigned c) {
	unsigned shift = g->banks == 4 ? 2u : g->banks == 2 ? 1u : 0u;
	uint32_t a = (y & ((1u << shift) - 1)) * g->bank_size + (y >> shift) * g->stride + x * g->bpp / 8;
	unsigned per = 8u / g->bpp, sh = (per - 1 - x % per) * g->bpp, mask = (1u << g->bpp) - 1;
	vmem[a & 0xffff] = (uint8_t)((vmem[a & 0xffff] & ~(mask << sh)) | (c & mask) << sh);
}

// The pattern every packed page gets: a frame on the edge, bars of every
// color (at most 16 across, then the rest below), diagonals, a one-pixel
// checkerboard and a gradient of the colors along the bottom.
static void pattern(const gfx_packed_t *g, unsigned w, unsigned h) {
	unsigned n = 1u << g->bpp, last = n - 1;
	for (unsigned x = 0; x < w; ++x) {
		put(g, x, 0, last);
		put(g, x, h - 1, last);
	}
	for (unsigned y = 0; y < h; ++y) {
		put(g, 0, y, last);
		put(g, w - 1, y, last);
	}
	unsigned across = n < 16 ? n : 16, down = n / across;
	unsigned bx = w / 8, bw = w * 3 / 4, by = h / 8, bh = h / 2;
	for (unsigned y = 0; y < bh; ++y) {
		for (unsigned x = 0; x < bw; ++x) {
			unsigned c = (y * down / bh) * across + x * across / bw;
			put(g, bx + x, by + y, c);
		}
	}
	for (unsigned i = 0; i < h - 2; ++i) {
		unsigned x = 1 + i * (w - 2) / (h - 2);
		put(g, x, 1 + i, 1 % n);
		put(g, w - 1 - x, 1 + i, 2 % n);
	}
	for (unsigned y = h - h / 4; y < h - 4; ++y) {
		for (unsigned x = 4; x < w / 6; ++x) {
			put(g, x, y, (x + y) & 1 ? last : 0);
		}
		for (unsigned x = w / 4; x < w - 4; ++x) {
			put(g, x, y, (x - w / 4) * n / (w * 3 / 4 - 4));
		}
	}
}

static void lut_for(const page_t *p) {
	if (p->text || p->bpp == 4) {
		for (unsigned i = 0; i < 16; ++i) {
			lut[0][i] = cga_color(i);
		}
	} else if (p->bpp == 1) {
		lut[0][0] = cga_color(0);
		lut[0][1] = cga_color(15);
	} else if (p->bpp == 2) {
		// CGA palette 1, high intensity; Tandy's 4-color mode the same.
		lut[0][0] = cga_color(0);
		lut[0][1] = cga_color(11);
		lut[0][2] = cga_color(13);
		lut[0][3] = cga_color(15);
	} else {
		// VGA's default palette, roughly: the 16 colors, 16 grays, then
		// hues at three levels.
		for (unsigned i = 0; i < 16; ++i) {
			lut[0][i] = cga_color(i);
			lut[0][16 + i] = rgb(i * 17, i * 17, i * 17);
		}
		for (unsigned i = 32; i < 256; ++i) {
			unsigned h = (i - 32) % 24, v = 255 - (i - 32) / 24 * 24;
			unsigned up = h % 4 * 64, dn = 255 - up, s = h / 4;
			unsigned r = s == 0 || s == 5 ? 255 : s == 1 ? dn : s == 4 ? up : 0;
			unsigned g = s == 1 || s == 2 ? 255 : s == 0 ? up : s == 3 ? dn : 0;
			unsigned b = s == 3 || s == 4 ? 255 : s == 2 ? up : s == 5 ? dn : 0;
			lut[0][i] = rgb(r * v / 255, g * v / 255, b * v / 255);
		}
	}
}

static void text_page(void) {
	bool wide = video_width() >= 1024;
	unsigned rows = wide ? FONT_12X24_HEIGHT : FONT_10X20_HEIGHT;
	const uint16_t *src = wide ? font_12x24 : font_10x20;
	for (unsigned i = 0; i < FONT_GLYPHS * rows; ++i) {
		font_sram[i] = src[i]; // flash to SRAM: core 1 must not read flash
	}
	cells = (gfx_cells_t){
		.mem = vmem, .mem_mask = 0xffff, .cols = 80, .rows = 25, .stride = 160, .cell_bytes = 2,
		.font = font_sram, .font_rows = (uint8_t)rows, .glyph_w = wide ? 12 : 10, .cell_w = wide ? 12 : 10,
		.blink_attr = true, .cursor_row = 3, .cursor_col = 10, .cursor_top = (uint8_t)(rows - 3),
		.cursor_bottom = (uint8_t)(rows - 2), .lut = lut[0], .decoded = decoded,
	};
	gfx_place_center(&cells.place, video_width(), video_height(), 80u * cells.cell_w, 25u * rows, 1, 1);
	memset(vmem, 0, 4000);
	for (unsigned i = 0; i < 2000; ++i) {
		vmem[2 * i] = ' ';
		vmem[2 * i + 1] = 0x07;
	}
	static const char *const lines[] = {
		"gfxtest: a PC text page through the character-cell composer (gfx_cells)",
		"",
		"Each attribute: foreground across, background down; bit 7 blinks.",
		"The cursor is the blinking bar on row 3, column 10.",
	};
	for (unsigned r = 0; r < 4; ++r) {
		for (unsigned c = 0; lines[r][c]; ++c) {
			vmem[r * 160 + c * 2] = (uint8_t)lines[r][c];
			vmem[r * 160 + c * 2 + 1] = r ? 0x07 : 0x0f;
		}
	}
	for (unsigned bg = 0; bg < 16; ++bg) {
		for (unsigned fg = 0; fg < 16; ++fg) {
			unsigned a = (6 + bg) * 160 + (4 + fg * 4) * 2;
			unsigned attr = bg << 4 | fg;
			char hex[4];
			snprintf(hex, sizeof hex, "%02X", attr);
			vmem[a] = (uint8_t)hex[0];
			vmem[a + 1] = (uint8_t)attr;
			vmem[a + 2] = (uint8_t)hex[1];
			vmem[a + 3] = (uint8_t)attr;
		}
	}
	gfx_cells_refresh(&cells);
	guest.line = gfx_cells_line;
	guest.ctx = &cells;
}

static void page_show(unsigned n) {
	page = n % PAGES;
	const page_t *p = &pages[page];
	video_set_guest(NULL); // core 1 off the old one before it changes
	lut_for(p);
	cycle_lut = 0;
	anim_at = 0;
	if (p->text) {
		text_page();
	} else {
		packed = (gfx_packed_t){
			.mem = vmem, .mem_mask = 0xffff, .stride = p->stride, .bank_size = 0x2000, .bpp = p->bpp,
			.banks = p->banks, .split = 0xffff, .lut = lut[0],
		};
		unsigned xs = p->xs, fit = video_width() / p->w;
		gfx_place_center(&packed.place, video_width(), video_height(), p->w, p->h, xs < fit ? xs : fit, p->ys);
		memset(vmem, 0, sizeof vmem);
		pattern(&packed, p->w, p->anim == 2 ? 256 : p->h); // page 7: the whole memory
		if (p->anim == 2) {
			packed.split = 150;
		}
		table_used = 0;
		gfx_packed_prepare(&packed, tables[0]);
		guest.line = gfx_packed_line;
		guest.ctx = &packed;
	}
	video_set_guest(&guest);
}

// The animations and blinking, from the main loop.

static void animate(uint32_t now) {
	const page_t *p = &pages[page];
	if (p->anim == 1 && (int32_t)(now - anim_at) >= 0) {
		anim_at = now + 40;
		// Colors 32-255 rotate by one: the next table filled, then switched.
		uint16_t *from = lut[cycle_lut], *to = lut[cycle_lut ^ 1];
		for (unsigned i = 0; i < 32; ++i) {
			to[i] = from[i];
		}
		for (unsigned i = 32; i < 256; ++i) {
			to[i] = from[i == 255 ? 32 : i + 1];
		}
		cycle_lut ^= 1;
		packed.lut = to;
		table_used ^= 1;
		gfx_packed_prepare(&packed, tables[table_used]);
	} else if (p->anim == 2 && (int32_t)(now - anim_at) >= 0) {
		anim_at = now + 16;
		packed.start = (packed.start + 256) & 0xffff;
	}
	if (p->text) {
		if ((int32_t)(now - blink_at) >= 0) {
			blink_at = now + 500;
			cells.blink_hidden = !cells.blink_hidden;
		}
		if ((int32_t)(now - cursor_at) >= 0) {
			cursor_at = now + 266;
			cells.cursor_hidden = !cells.cursor_hidden;
		}
		gfx_cells_refresh(&cells); // what changed, blink included, shown
	}
}

// ---- the status line ----

static uint32_t status_at;

static void draw_status(uint32_t now) {
	if ((int32_t)(now - status_at) < 0) {
		return;
	}
	status_at = now + 500;
	video_stats_t st = video_stats(); // the worst line since the last call
	unsigned pct = st.cycles_budget ? st.max_line_cycles * 100u / st.cycles_budget : 0;
	char text[COLS + 1];
	snprintf(text, sizeof text, " %u/%u %s  core 1 %u%%  late %lu", page + 1, (unsigned)PAGES,
		pages[page].name, pct, (unsigned long)st.late);
	screen_clear_line(&screen, STATUS_ROW, PALETTE_BACKGROUND, PALETTE_TEXT);
	screen_puts(&screen, 0, STATUS_ROW, text, PALETTE_BACKGROUND, PALETTE_TEXT);
}

// ---- the pages in the shell ----

static int page_requested = -1;


// The pages' keys (inside usbkbd_poll: the switch is the main loop's).
static void on_key(void *ctx, const key_event_t *ev) {
	(void)ctx;
	if (!ev->down) {
		return;
	}
	if (ev->usage >= USAGE_1 && ev->usage <= USAGE_8) {
		page_requested = ev->usage - USAGE_1;
	} else if (ev->usage == USAGE_RIGHT || ev->usage == USAGE_SPACE) {
		page_requested = (int)((page + 1) % PAGES);
	} else if (ev->usage == USAGE_LEFT) {
		page_requested = (int)((page + PAGES - 1) % PAGES);
	}
}

static void pages_start(void) {
	video_set_text_rows(ROWS_STATUS);
	status_at = 0;
	page_show(page);
}

static void pages_cover(unsigned top, unsigned rows) {
	video_set_text_rows(ROWS_STATUS | ROWS(top, rows));
}

static void pages_uncover(void) {
	video_set_text_rows(ROWS_STATUS);
}

static shell_config_t shell = {
	.screen = &screen,
	.title = "gfxtest: guest video composers on " GFXTEST_BOARD,
	.menu_title = "gfxtest menu",
	.menu_note = " Pages: 1-8, Left/Right or Space. The menu is text rows over the picture.",
	.starts_now = "Any other key starts the test pages now.",
	.countdown = "The test pages start in %u s.",
	.guest_key = on_key,
	.guest_start = pages_start,
	.cover = pages_cover,
	.uncover = pages_uncover,
};

int main(void) {
	// The board up as the terminal brings it up (system.h), with the
	// terminal's saved Display, Colors and Palette: the mode the monitor
	// already takes. The settings are never written here.
	system_start_t start;
	system_start(&(system_config_t){.name = "gfxtest"}, &start);
	settings = start.settings;
	system_show_palette(&settings);

	screen_init(&screen, COLS, PALETTE_TEXT, PALETTE_BACKGROUND);
	crash_set_display(&screen, STATUS_ROW, PALETTE_BACKGROUND, PALETTE_TEXT); // reversed, as the status line
	shell.previous_crash = start.previous_crash;
	shell.box_bg = settings_colors(&settings).status_bg;
	shell_init(&shell);
	usbkbd_init(shell_usb_key, NULL);
	video_start(&screen);

	for (;;) {
		usbkbd_poll();
		system_poll(); // the hang check, a USB stick coming or going, the LED
		if (crash_redraw_status()) {
			status_at = 0; // a hang report was over the status line
		}
		shell_mode_t mode = shell_poll();
		if (mode == SHELL_GUEST && page_requested >= 0) {
			unsigned n = (unsigned)page_requested;
			page_requested = -1;
			page_show(n);
			status_at = 0;
		}
		if (mode != SHELL_START) {
			uint32_t now = to_ms_since_boot(get_absolute_time());
			animate(now);
			draw_status(now);
		}
		video_update(&screen);
	}
}
