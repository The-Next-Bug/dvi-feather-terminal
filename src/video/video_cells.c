// Guest programs' text renderer (video_internal.h, bd adn.20): the
// screen's rows as character cells (textcells.c), composed on core 1 by
// gfx_cells_line, the composer of the guest's own text. 80 columns, one
// font in SRAM: about 20 KB (5 with the status line only: video_text_last_row) where the raster takes 113, which goes to the
// guest.
#include <stdint.h>

#include "pico/stdlib.h"

#include "gfx.h"
#include "textcells.h"
#include "video.h"
#include "video_internal.h"

static gfx_cells_t *cells;
static screen_t *text_screen;

void video_text_size(void) {
	textcells_set_size();
	cells = textcells_cells();
}

void __not_in_flash_func(video_text_frame)(const screen_t *screen, int cursor_col, const uint32_t *palette) {
	cells->palette = palette;
	cells->row_map = textcells_row_map(screen->row_map);
	cells->cursor_row = (int16_t)screen->cursor_row;
	cells->cursor_col = (int16_t)cursor_col;
}

void __not_in_flash_func(video_text_line)(uint32_t *px, unsigned y, unsigned row) {
	(void)row;
	gfx_cells_line(cells, px, NULL, y);
}

void video_update(screen_t *screen) {
	// Blink: the slots that have blinking cells decoded again at each
	// phase. (The cursor is core 1's, from the screen.)
	static uint32_t blink_slots;
	const bool blink_off = video_blink_phase(screen, blink_slots);

	// Display row of each slot, for reverse video (DECSCNM) by row.
	uint8_t slot_row[SCREEN_ROWS];
	for (unsigned row = 0; row < SCREEN_ROWS; ++row) {
		slot_row[screen->row_map[row]] = (uint8_t)row;
	}

	uint32_t dirty = screen->dirty;
	screen->dirty = 0;
	// The font is copied in before any row is timed.
	if (dirty) {
		textcells_select_font();
	}
	for (unsigned slot = 0; dirty; ++slot, dirty >>= 1) {
		if (!(dirty & 1)) {
			continue;
		}
		if (textcells_last_row_only() && slot_row[slot] != SCREEN_ROWS - 1) {
			continue; // every slot is dirty again once there is memory
		}
		uint32_t start = time_us_32();
		bool blinks = textcells_decode(slot, &screen->lines[slot], screen->reverse_rows >> slot_row[slot] & 1,
			blink_off);
		video_render_took(time_us_32() - start);
		if (blinks) {
			blink_slots |= 1u << slot;
		} else {
			blink_slots &= ~(1u << slot);
		}
	}
}

// A scroll reuses slot as display row `row` (screen recycle hook): blank it
// now, in the color the row shows, until video_update decodes it.
static void recycle_slot(void *ctx, unsigned slot, unsigned row, uint8_t fg, uint8_t bg) {
	const screen_t *s = ctx;
	textcells_blank(slot, s->reverse_rows >> row & 1 ? fg : bg);
}

static void draw_all(void) {
	text_screen->dirty = (1u << SCREEN_ROWS) - 1;
	video_update(text_screen);
}

void video_text_memory(textcells_memory_t *memory) {
	textcells_stop();
	video_wait_frame();
	textcells_use(memory);
	draw_all();
}

void video_text_last_row(void) {
	textcells_stop();
	video_wait_frame();
	textcells_use_last_row();
	draw_all();
}

void video_text_start(screen_t *screen) {
	text_screen = screen;
	screen_set_recycle(screen, recycle_slot, screen);
}

// The splash's image (the logo is about 19 KB): a buffer of its own, which
// --gc-sections drops from a program that never calls video_splash.
#define SPLASH_BYTES (20u * 1024u)

uint8_t *video_text_lend(size_t size) {
	static uint8_t splash_data[SPLASH_BYTES];
	return size <= sizeof splash_data ? splash_data : NULL;
}

void video_text_reclaim(void) {
	text_screen->dirty = (1u << SCREEN_ROWS) - 1;
	video_update(text_screen);
}
