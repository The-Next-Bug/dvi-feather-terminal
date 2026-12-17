// gfxtest (bd c0e.4.5): the scanout engine's guest pictures on a board.
// Pages of test patterns, each a guest's video memory shown by one of the
// composers (src/gfx/gfx.h) through video_set_guest: CGA, Tandy/PCjr and
// VGA mode 13h packed pixels, a split screen with a scrolling start
// address, palette cycling, and a PC-style text page. The status line
// stays a text row over the picture (video_set_text_rows), with core 1's
// time per line (video_stats), so each mode's cost can be read on the
// board. The last page, Mystify (mystify.h, bd c0e.5.6), has the whole
// screen: its status line only shows while set-up is open.
//
// It starts in set-up's Display mode, every firmware's (bd o62.11). On the
// pages M goes through every mode of the video driver (video_mode.h) and
// F1-F6 pick one (bd c0e.5.4): a key keeps it until a restart; without one
// within MODE_KEEP_MS the last mode a key kept comes back, as the monitor
// may not show the new one. Only set-up's Display row keeps a mode for good:
// a mode tried here is never saved, so the other firmwares do not start in
// it.
//
// The pages are the guest in the platform's shell (shell.h, bd c0e.3.4),
// as keyview's event list is: their keys (1-9, Left/Right, Space), a
// start screen whose U installs FIRMWARE.UF2 (the way back to the
// terminal without a PC), and on the pages Ctrl+Alt+Del held for 2 s for
// set-up (bios-ui's frame, bd o62.11): the platform's widgets, saved in the
// settings store every firmware shares, the update and a restart on its Exit
// tab. Set-up is text rows over the picture.
#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"

#include "bios_board.h"
#include "bios_store.h"
#include "bios_widgets.h"
#include "crash.h"
#include "font.h"
#include "gfx.h"
#include "gfx_lines.h"
#include "hstx_dvi.h"
#include "dvt_macros.h"
#include "machine_tag.h"
#include "mystify.h"
#include "palette.h"
#include "panel.h"
#include "raster.h"
#include "screen.h"
#include "settings.h"
#include "shell_board.h"
#include "system.h"
#include "usbkbd.h"
#include "video.h"

#define COLS 80
#define STATUS_ROW SHELL_STATUS_ROW
// The text rows over the picture: the status line, and the rows the menu
// or the firmware panel use while open (the picture shows around them).
#define ROWS_STATUS (1u << STATUS_ROW)
#define ROWS(top, n) (((1u << ((top) + (n))) - 1) & ~((1u << (top)) - 1))

// The question after a change of mode, a box over the page.
#define MODE_BOX_TOP 10
#define MODE_BOX_ROWS 4
#define MODE_KEEP_MS 15000

#define USAGE_M 0x10
#define USAGE_1 0x1E
#define USAGE_9 0x26
#define USAGE_SPACE 0x2C
#define USAGE_F1 0x3A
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

enum { ANIM_NONE, ANIM_CYCLE, ANIM_SCROLL, ANIM_MYSTIFY }; // palette cycling; scroll and split; its own

typedef struct {
	const char *name;
	uint8_t bpp, banks;
	uint16_t w, h, stride;
	uint8_t xs, ys;      // at 1024x600 (fewer if they do not fit)
	uint8_t text;        // a text page
	uint8_t anim;        // ANIM_*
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
	{"VGA 320x200x256, palette cycling", 8, 1, 320, 200, 320, 3, 3, 0, ANIM_CYCLE},
	// 256 lines of 256 bytes fill the 64 KB exactly, so the start address
	// wraps cleanly (320-byte lines do not: past the end they come back
	// 256 bytes along, as on a VGA).
	{"256x200x256: scroll, split at 150", 8, 1, 256, 200, 256, 4, 3, 0, ANIM_SCROLL},
	{"Text 80x25, 16 colors, blink and cursor", 0, 0, 80, 25, 160, 1, 1, 1, 0},
	{"Mystify", 0, 0, 0, 0, 0, 0, 0, 0, ANIM_MYSTIFY}, // the whole output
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
	// The raster's font for this width, its cells too.
	unsigned w = video_width(), cw = w / 80;
	unsigned rows = w >= 1024 ? FONT_12X24_HEIGHT : w >= 800 ? FONT_10X20_HEIGHT : FONT_8X16_HEIGHT;
	const uint16_t *src = w >= 1024 ? font_12x24 : w >= 800 ? font_10x20 : font_9x16;
	for (unsigned i = 0; i < FONT_GLYPHS * rows; ++i) {
		font_sram[i] = w == 640 ? font_8x16[i] : src[i]; // flash to SRAM: core 1 must not read flash
	}
	cells = (gfx_cells_t){
		.mem = vmem, .mem_mask = 0xffff, .cols = 80, .rows = 25, .stride = 160, .cell_bytes = 2,
		.font = font_sram, .font_rows = (uint8_t)rows, .glyph_w = (uint8_t)cw, .cell_w = (uint8_t)cw,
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

// The text rows over the page while no menu is open.
static uint32_t page_text_rows(void) {
	return pages[page].anim == ANIM_MYSTIFY ? 0 : ROWS_STATUS;
}

static void page_show(unsigned n) {
	page = n % PAGES;
	const page_t *p = &pages[page];
	video_set_guest(NULL); // core 1 off the old one before it changes
	guest.frame = NULL;
	video_set_text_rows(page_text_rows());
	if (p->anim == ANIM_MYSTIFY) {
		mystify_start(video_width(), video_height());
		guest = (video_guest_t){.frame = gfx_lines_frame, .line = gfx_lines_line, .ctx = mystify_lines()};
		video_set_guest(&guest);
		return;
	}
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
		unsigned fit_x = video_width() / p->w, fit_y = video_height() / p->h;
		gfx_place_center(&packed.place, video_width(), video_height(), p->w, p->h, p->xs < fit_x ? p->xs : fit_x,
			p->ys < fit_y ? p->ys : fit_y);
		memset(vmem, 0, sizeof vmem);
		pattern(&packed, p->w, p->anim == ANIM_SCROLL ? 256 : p->h); // page 7: the whole memory
		if (p->anim == ANIM_SCROLL) {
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
	if (p->anim == ANIM_MYSTIFY) {
		mystify_poll();
	} else if (p->anim == ANIM_CYCLE && (int32_t)(now - anim_at) >= 0) {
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
	} else if (p->anim == ANIM_SCROLL && (int32_t)(now - anim_at) >= 0) {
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

// The mode's name as monitors show it, e.g. "720x400 70 Hz".
static const char *mode_text(char *text, size_t n) {
	const uint32_t us = hstx_dvi_frame_us();
	snprintf(text, n, "%ux%u %u Hz", video_width(), video_height(), (unsigned)((1000000u + us / 2) / us));
	return text;
}

static void draw_status(uint32_t now) {
	if ((int32_t)(now - status_at) < 0) {
		return;
	}
	status_at = now + 500;
	video_stats_t st = video_stats(); // the worst line since the last call
	unsigned pct = st.cycles_budget ? st.max_line_cycles * 100u / st.cycles_budget : 0;
	char text[COLS + 1], mode[24];
	snprintf(text, sizeof text, " %u/%u %s  %s  core 1 %u%%  late %lu", page + 1, (unsigned)PAGES,
		mode_text(mode, sizeof mode), pages[page].name, pct, (unsigned long)st.late);
	screen_clear_line(&screen, STATUS_ROW, PALETTE_BACKGROUND, PALETTE_TEXT);
	screen_puts(&screen, 0, STATUS_ROW, text, PALETTE_BACKGROUND, PALETTE_TEXT);
}

// ---- the video mode ----

static int mode_requested = -1;
static video_mode_t mode_kept;  // the last one a key kept (or set-up's Display showed)
static bool mode_asking;        // the box is up
static bool mode_keep;          // a key came
static uint32_t mode_deadline;
static unsigned mode_seconds;   // as drawn

static void mode_box_clear(void) {
	for (unsigned r = MODE_BOX_TOP; r < MODE_BOX_TOP + MODE_BOX_ROWS; ++r) {
		screen_clear_line(&screen, r, PALETTE_TEXT, PALETTE_BACKGROUND);
	}
}

static void mode_box_draw(unsigned seconds) {
	char text[COLS + 1], mode[24];
	mode_box_clear();
	screen_frame(&screen, MODE_BOX_TOP, MODE_BOX_ROWS, "Video mode", PALETTE_TEXT, PALETTE_BACKGROUND,
		settings_colors(&settings).status_bg);
	snprintf(text, sizeof text, " %s: a key keeps it until a restart, M or F1-F6 tries another.",
		mode_text(mode, sizeof mode));
	screen_puts(&screen, PANEL_LEFT, MODE_BOX_TOP + 1, text, PALETTE_TEXT, PALETTE_BACKGROUND);
	snprintf(text, sizeof text, " Back to the last one in %u s.", seconds);
	screen_puts(&screen, PANEL_LEFT, MODE_BOX_TOP + 2, text, PALETTE_DIM, PALETTE_BACKGROUND);
	mode_seconds = seconds;
}

static void mode_change(video_mode_t mode) {
	video_set_mode(mode);
	page_show(page); // placed for the new size
	status_at = 0;
}

static void mode_done(void) {
	mode_asking = false;
	mode_box_clear();
	video_set_text_rows(page_text_rows());
}

// On the pages, each main-loop pass: a mode asked for, and the question.
static void mode_service(uint32_t now) {
	if (mode_requested >= 0) {
		video_mode_t mode = (video_mode_t)mode_requested;
		mode_requested = -1;
		mode_keep = false;
		if (mode != video_mode()) {
			mode_change(mode);
		}
		if (mode == mode_kept) {
			mode_done();
			return;
		}
		mode_asking = true;
		mode_deadline = now + MODE_KEEP_MS;
		mode_box_draw(MODE_KEEP_MS / 1000);
		video_set_text_rows(page_text_rows() | ROWS(MODE_BOX_TOP, MODE_BOX_ROWS));
	}
	if (!mode_asking) {
		return;
	}
	int32_t left = (int32_t)(mode_deadline - now);
	if (mode_keep) {
		mode_kept = video_mode(); // not saved: set-up's Display keeps a mode for good
		mode_done();
	} else if (left <= 0) {
		mode_done();
		mode_change(mode_kept);
	} else if ((unsigned)(left + 999) / 1000 != mode_seconds) {
		mode_box_draw((unsigned)(left + 999) / 1000);
	}
}

// ---- the pages in the shell ----

static int page_requested = -1;

// The pages' keys (inside usbkbd_poll: the switch is the main loop's).
static void on_key(void *ctx, const key_event_t *ev) {
	(void)ctx;
	if (!ev->down) {
		return;
	}
	if (ev->usage == USAGE_M) {
		mode_requested = (int)((video_mode() + 1) % VIDEO_MODES);
		return;
	}
	if (ev->usage >= USAGE_F1 && ev->usage < USAGE_F1 + VIDEO_MODES) {
		mode_requested = ev->usage - USAGE_F1;
		return;
	}
	if (mode_asking) {
		mode_keep = true; // the answer, and no page's key
		return;
	}
	if (ev->usage >= USAGE_1 && ev->usage <= USAGE_9) {
		page_requested = ev->usage - USAGE_1;
	} else if (ev->usage == USAGE_RIGHT || ev->usage == USAGE_SPACE) {
		page_requested = (int)((page + 1) % PAGES);
	} else if (ev->usage == USAGE_LEFT) {
		page_requested = (int)((page + PAGES - 1) % PAGES);
	}
}

static void pages_start(void) {
	status_at = 0;
	page_show(page);
}

static void pages_cover(unsigned top, unsigned rows) {
	video_set_text_rows(ROWS_STATUS | ROWS(top, rows));
}

static void pages_uncover(void) {
	video_set_text_rows(page_text_rows());
}

// ---- set-up (bd o62.11): the platform's widgets, nothing of its own

static const bios_widget_t *const widgets[] = {
	BIOS_PLATFORM_WIDGETS,
};

// Its section (GFXTEST, C004h) is written empty, so the record says who wrote
// it: the mode is the Display widget's, every firmware's.
static const bios_config_t gfxtest_bios = {
	.title = "gfxtest set-up",
	.widgets = widgets,
	.n = COUNT(widgets),
	.save = bios_store_bound_save,
	.clear_all = true,
	.machine = MACHINE_TAG_GFXTEST,
};

static bool setup_changed_mode; // set-up's Display showed another mode: the page placed again after it

// Set-up changed the display (bios_board.h's changed): the palette is shown
// already; a new mode is the one kept, its page placed once set-up closes.
static void setup_changed(void) {
	if (video_mode() != mode_kept) {
		mode_kept = video_mode();
		setup_changed_mode = true;
	}
}

static shell_config_t shell = {
	.screen = &screen,
	.title = "gfxtest: guest video composers on " GFXTEST_BOARD,
	.starts_now = "Any other key starts the test pages now.",
	.countdown = "The test pages start in %u s.",
	.guest_key = on_key,
	.guest_start = pages_start,
	.cover = pages_cover,
	.uncover = pages_uncover,
	.bios = &gfxtest_bios,
};

static system_bios_t bios_program = {
	.settings = &settings,
	.moved = BIOS_MOVED_PLATFORM,
	.changed = setup_changed,
};

// An empty store, the terminal's old record there (an upgrade, bd o62.11):
// the platform's values are taken from it (system_start), as gfxtest always
// started with the terminal's Display; nothing of its own. Its old GFXT
// record (NVFLASH_PAIR_GFXTEST) is not read: a mode kept there was gfxtest's
// alone, and the Display is every firmware's now.
static void from_record(const settings_t *s) {
	(void)s;
}

// A key while the screen is blanked only wakes it.
static void on_usb_key(void *ctx, const key_event_t *ev) {
	if (!ev->down || !system_wake()) {
		shell_usb_key(ctx, ev);
	}
}

int main(void) {
	// The board up as the terminal brings it up (system.h), with the settings
	// store's Display, Colors and Palette: the mode the monitor already takes.
	system_start_t start;
	system_start(&(system_config_t){.name = "gfxtest", .rtc = system_rtc, .bios = &gfxtest_bios,
		.bios_moved = BIOS_MOVED_PLATFORM, .bios_from_record = from_record}, &start);
	settings = start.settings;
	mode_kept = video_mode();
	system_show_palette(&settings);

	screen_init(&screen, COLS, PALETTE_TEXT, PALETTE_BACKGROUND);
	crash_set_display(&screen, STATUS_ROW, PALETTE_BACKGROUND, PALETTE_TEXT); // reversed, as the status line
	shell.previous_crash = start.previous_crash;
	shell.bios_unsaved = !start.bios_saved; // nothing saved: set-up first
	shell.box_bg = settings_colors(&settings).status_bg;
	shell.box_fg = settings_colors(&settings).status_fg;
	static shell_platform_t board;
	board = shell_board;
	board.bios = &system_bios_board;
	system_bios_init(&bios_program);
	shell_init(&shell, &board);
	usbkbd_init(on_usb_key, NULL);
	video_start(&screen);

	for (;;) {
		usbkbd_poll();
		system_poll(); // the hang check, a USB stick coming or going, the LED
		if (crash_redraw_status()) {
			status_at = 0; // a hang report was over the status line
		}
		shell_mode_t mode = shell_poll();
		if (mode == SHELL_GUEST && setup_changed_mode) {
			setup_changed_mode = false;
			page_requested = (int)page; // placed for the new size
		}
		if (mode == SHELL_GUEST) {
			mode_service(to_ms_since_boot(get_absolute_time()));
		}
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
