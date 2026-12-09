// gfxtest (bd c0e.4.5): the scanout engine's guest pictures on a board.
// Pages of test patterns, each a guest's video memory shown by one of the
// composers (src/gfx/gfx.h) through video_set_guest: CGA, Tandy/PCjr and
// VGA mode 13h packed pixels, a split screen with a scrolling start
// address, palette cycling, and a PC-style text page. The status line
// stays a text row over the picture (video_set_text_rows), with core 1's
// time per line (video_stats), so each mode's cost can be read on the
// board.
//
// Keys go to the pages (1-8, Left/Right, Space) or to a menu, as in keyview
// (keyroute.c, vtkeys.c, panel.c):
//   - at start, a screen for START_MS: U there installs FIRMWARE.UF2 from
//     the SD card or a USB stick (fwpanel.c), the way back to the terminal
//     on boards without a BOOTSEL button (the Frankless units); any other
//     key starts the pages;
//   - on the pages, Ctrl+Alt+Del held for 2 s opens the menu: the update,
//     a restart, back. The menu and the firmware panel are text rows over
//     the picture.
// Its start-up is keyview's, until the platform's start-up library (bd
// c0e.3) takes it over.
#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "hardware/watchdog.h"

#include "board.h"
#include "ff.h"
#include "font.h"
#include "fwpanel.h"
#include "fwupdate.h"
#include "gfx.h"
#include "keyroute.h"
#include "nvflash.h"
#include "palette.h"
#include "panel.h"
#include "raster.h"
#include "screen.h"
#include "sdcard.h"
#include "settings.h"
#include "usbkbd.h"
#include "usbmsc.h"
#include "video.h"
#include "vtkeys.h"

#define COLS 80
#define STATUS_ROW (SCREEN_ROWS - 1)
#define START_MS 10000 // as the terminal's logo: monitors take seconds to show a new signal
#define START_HINT_ROW 2
#define START_COUNT_ROW 6
#define FW_TOP 9 // the firmware panel's box
#define MENU_TOP 12
#define MENU_ROWS 7
// The text rows over the picture: the status line, and the rows the menu
// or the firmware panel use while open (the picture shows around them).
#define ROWS_STATUS (1u << STATUS_ROW)
#define ROWS_MENU (((1u << (MENU_TOP + MENU_ROWS)) - 1) & ~((1u << MENU_TOP) - 1))
#define ROWS_PANEL (((1u << STATUS_ROW) - 1) & ~((1u << FW_TOP) - 1))

#define USAGE_1 0x1E
#define USAGE_8 0x25
#define USAGE_SPACE 0x2C
#define USAGE_RIGHT 0x4F
#define USAGE_LEFT 0x50

static screen_t screen;
static uint16_t palette_table[PALETTE_SIZE];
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

// ---- keys, the menu and the firmware panel (keyview's) ----

typedef enum {
	MODE_START,  // the start screen: U or the countdown
	MODE_UPDATE, // the firmware panel
	MODE_MENU,   // the menu over the pages
	MODE_PAGES,  // the pages have the keys
} gfxtest_mode_t;

static gfxtest_mode_t mode = MODE_START;
static keyroute_t route;
static vtkeys_t menu_keys;
static const vtkeys_modes_t menu_modes; // ANSI, cursor keys ESC [ x: what SET-UP takes
static uint8_t menu_bytes[64];
static unsigned menu_head, menu_tail;
static panel_keys_t menu_decoder;
static bool menu_requested;
static int page_requested = -1;

static void menu_output(void *ctx, const uint8_t *data, size_t len) {
	(void)ctx;
	for (size_t i = 0; i < len; ++i) {
		unsigned next = (menu_tail + 1) % sizeof menu_bytes;
		if (next == menu_head) {
			return;
		}
		menu_bytes[menu_tail] = data[i];
		menu_tail = next;
	}
}

static void on_menu_key(void *ctx, const key_event_t *ev) {
	(void)ctx;
	vtkeys_key(&menu_keys, ev, &menu_modes);
}

static void on_escape(void *ctx) {
	(void)ctx;
	menu_requested = true;
}

static void on_usb_key(void *ctx, const key_event_t *ev) {
	keyroute_event(ctx, ev);
}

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

static FATFS card_fs;
static fwpanel_t fw;
static bool fw_work;
static bool fw_from_menu;

static bool fw_stick(void) {
	return usbmsc_status().mounted;
}

static bool fw_mount(char *info, size_t n) {
	FRESULT r = f_mount(&card_fs, "", 1);
	if (r == FR_OK) {
		return true;
	}
	if (sdcard_type() == SDCARD_NONE) {
		snprintf(info, n, "none found (" BOARD_SD_PINS_TEXT ")");
	} else {
		snprintf(info, n, "no FAT file system on it (error %d)", (int)r);
	}
	return false;
}

static void fw_unmount(bool commit) {
	(void)commit;
	f_unmount("");
}

static void fw_draw(void) {
	fwpanel_draw(&fw, &screen, FW_TOP, PALETTE_TEXT, PALETTE_BACKGROUND, settings_colors(&settings).status_bg);
}

// The long steps hold up the main loop: the panel shown now. The commit
// leaves the screen as drawn last; core 1 shows it from SRAM meanwhile.
static void fw_show(const fwpanel_t *p) {
	(void)p;
	fw_draw();
	video_update(&screen);
}

static const fwpanel_platform_t fw_platform = {
	.mount = fw_mount,
	.stick = fw_stick,
	.check = fwupdate_check,
	.stage = fwupdate_stage,
	.unmount = fw_unmount,
	.commit = fwupdate_commit,
	.show = fw_show,
};

static uint32_t start_deadline;
static unsigned start_shown;

static void clear_rows(unsigned from, unsigned to) {
	for (unsigned r = from; r <= to; ++r) {
		screen_clear_line(&screen, r, PALETTE_TEXT, PALETTE_BACKGROUND);
	}
}

static void start_open(void) {
	mode = MODE_START;
	keyroute_menu(&route, true, to_ms_since_boot(get_absolute_time()));
	video_set_guest(NULL);
	clear_rows(0, STATUS_ROW);
	screen_puts(&screen, 0, 0, "gfxtest: guest video composers on " GFXTEST_BOARD, PALETTE_BOLD_TEXT,
		PALETTE_BACKGROUND);
	screen_puts(&screen, 0, START_HINT_ROW, "U  updates the firmware from FIRMWARE.UF2 on the SD card or a USB stick",
		PALETTE_TEXT, PALETTE_BACKGROUND);
	screen_puts(&screen, 0, START_HINT_ROW + 1, "   (back to the terminal: its dvi_terminal.uf2 named FIRMWARE.UF2).",
		PALETTE_DIM, PALETTE_BACKGROUND);
	screen_puts(&screen, 0, START_HINT_ROW + 3, "Any other key starts the test pages now.", PALETTE_TEXT,
		PALETTE_BACKGROUND);
	start_deadline = to_ms_since_boot(get_absolute_time()) + START_MS;
	start_shown = ~0u;
}

static void pages_open(void) {
	mode = MODE_PAGES;
	keyroute_menu(&route, false, to_ms_since_boot(get_absolute_time()));
	keyroute_escape_t escape = KEYROUTE_ESCAPE_DEFAULT;
	keyroute_set_escape(&route, &escape, on_escape, NULL);
	clear_rows(0, STATUS_ROW);
	video_set_text_rows(ROWS_STATUS);
	status_at = 0;
	page_show(page);
}

static void menu_draw(void) {
	screen_frame(&screen, MENU_TOP, MENU_ROWS, "gfxtest menu", PALETTE_TEXT, PALETTE_BACKGROUND,
		settings_colors(&settings).status_bg);
	static const char *const rows[] = {
		" U  update the firmware (FIRMWARE.UF2 from the SD card or a USB stick)",
		" R  restart the board",
		" Esc or Return  back to the pages",
		"",
		" Pages: 1-8, Left/Right or Space. The menu is text rows over the picture.",
	};
	for (unsigned i = 0; i < sizeof rows / sizeof rows[0]; ++i) {
		screen_puts(&screen, PANEL_LEFT, MENU_TOP + 1 + i, rows[i], PALETTE_TEXT, PALETTE_BACKGROUND);
	}
}

static void menu_open(void) {
	mode = MODE_MENU;
	keyroute_menu(&route, true, to_ms_since_boot(get_absolute_time()));
	clear_rows(FW_TOP, STATUS_ROW - 1);
	menu_draw();
	video_set_text_rows(ROWS_STATUS | ROWS_MENU);
}

static void menu_close(void) {
	clear_rows(FW_TOP, STATUS_ROW - 1);
	video_set_text_rows(ROWS_STATUS);
	mode = MODE_PAGES;
	keyroute_menu(&route, false, to_ms_since_boot(get_absolute_time()));
}

static void fw_open(bool from_menu) {
	mode = MODE_UPDATE;
	fw_from_menu = from_menu;
	clear_rows(from_menu ? FW_TOP : START_COUNT_ROW, STATUS_ROW - 1);
	if (from_menu) {
		video_set_text_rows(ROWS_STATUS | ROWS_PANEL); // the panel is taller than the menu
	}
	fwpanel_open(&fw);
	fw_work = true; // the search
	fw_draw();
}

static void start_service(panel_key_t key, uint8_t c) {
	if (key == PANEL_KEY_BYTE && (c == 'u' || c == 'U')) {
		fw_open(false);
		return;
	}
	uint32_t now = to_ms_since_boot(get_absolute_time());
	if (key != PANEL_KEY_NONE || (int32_t)(now - start_deadline) >= 0) {
		pages_open();
		return;
	}
	unsigned left = (start_deadline - now + 999) / 1000;
	if (left != start_shown) {
		start_shown = left;
		char text[COLS + 1];
		snprintf(text, sizeof text, "The test pages start in %u s.", left);
		screen_clear_line(&screen, START_COUNT_ROW, PALETTE_TEXT, PALETTE_BACKGROUND);
		screen_puts(&screen, 0, START_COUNT_ROW, text, PALETTE_DIM, PALETTE_BACKGROUND);
	}
}

static void menu_service(panel_key_t key, uint8_t c) {
	if (key == PANEL_KEY_ESCAPE || (key == PANEL_KEY_BYTE && panel_is_enter(c))) {
		menu_close();
	} else if (key == PANEL_KEY_BYTE && (c == 'u' || c == 'U')) {
		fw_open(true);
	} else if (key == PANEL_KEY_BYTE && (c == 'r' || c == 'R')) {
		watchdog_reboot(0, 0, 0);
		for (;;) {
			tight_loop_contents();
		}
	}
}

static void fw_service(panel_key_t key, uint8_t c) {
	if (key != PANEL_KEY_NONE) {
		uint8_t byte = key == PANEL_KEY_BYTE ? (uint8_t)(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c)
			: key == PANEL_KEY_ESCAPE ? 0x1b : 0;
		fwpanel_action_t a = fwpanel_input(&fw, byte);
		if (a == FWPANEL_CANCEL) {
			fwpanel_close(&fw, &fw_platform);
			fw_work = false;
			if (fw_from_menu) {
				menu_open();
			} else {
				start_open();
			}
			return;
		}
		if (a == FWPANEL_WORK) {
			fw_work = true;
		}
		fw_draw();
	}
	if (fw_work) {
		fw_work = false;
		fwpanel_run(&fw, &fw_platform); // staging ends in the restart
		fw_draw();
	}
}

static panel_key_t menu_key(uint8_t *c, uint32_t now) {
	while (menu_head != menu_tail) {
		*c = menu_bytes[menu_head];
		menu_head = (menu_head + 1) % sizeof menu_bytes;
		panel_key_t key = panel_keys_input(&menu_decoder, *c, now);
		if (key != PANEL_KEY_NONE) {
			return key;
		}
	}
	*c = 0;
	return panel_keys_tick(&menu_decoder, now) ? PANEL_KEY_ESCAPE : PANEL_KEY_NONE;
}

int main(void) {
#ifdef BOARD_PSRAM_CS_PIN
	// The PSRAM shares the QSPI bus with the flash and is not used here: its
	// select held high.
	gpio_init(BOARD_PSRAM_CS_PIN);
	gpio_put(BOARD_PSRAM_CS_PIN, 1);
	gpio_set_dir(BOARD_PSRAM_CS_PIN, GPIO_OUT);
#endif
#ifdef BOARD_USB_VBUS_EN_PIN
	gpio_init(BOARD_USB_VBUS_EN_PIN);
	gpio_put(BOARD_USB_VBUS_EN_PIN, BOARD_USB_VBUS_EN_LEVEL);
	gpio_set_dir(BOARD_USB_VBUS_EN_PIN, GPIO_OUT);
#endif
	// The terminal's saved Display, Colors and Palette: the mode the
	// monitor already takes. Read in the boot-time flash setup; never
	// written.
	nvflash_init();
	const uint8_t *slots[SETTINGS_SLOTS];
	for (unsigned i = 0; i < SETTINGS_SLOTS; ++i) {
		slots[i] = nvflash_sector(i);
	}
	settings_target_t unused;
	settings_load(slots, &settings, &unused);

	video_init(SETTINGS_DISPLAY_WIDTH(settings.display));
	nvflash_retime(); // cold code may run from here on
	palette_build(palette_table, settings.colors, settings.palette);
	video_set_palette(palette_table);

	screen_init(&screen, COLS, PALETTE_TEXT, PALETTE_BACKGROUND);
	keyroute_init(&route, on_key, NULL, on_menu_key, NULL);
	vtkeys_init(&menu_keys, menu_output, NULL);
	usbkbd_init(on_usb_key, &route);
	video_start(&screen);
	start_open();

	for (;;) {
		usbkbd_poll();
		usbmsc_poll();
		uint32_t now = to_ms_since_boot(get_absolute_time());
		keyroute_tick(&route, now);
		if (menu_requested) {
			menu_requested = false;
			menu_open();
		}
		uint8_t c = 0;
		panel_key_t key = PANEL_KEY_NONE;
		if (keyroute_menu_open(&route)) {
			vtkeys_tick(&menu_keys, &menu_modes, now);
			key = menu_key(&c, now);
		}
		if (mode == MODE_START) {
			start_service(key, c);
		} else if (mode == MODE_UPDATE) {
			fw_service(key, c);
		} else if (mode == MODE_MENU) {
			menu_service(key, c);
		} else if (page_requested >= 0) {
			unsigned n = (unsigned)page_requested;
			page_requested = -1;
			page_show(n);
			status_at = 0;
		}
		if (mode != MODE_START) {
			animate(now);
			draw_status(now);
		}
		video_update(&screen);
	}
}
