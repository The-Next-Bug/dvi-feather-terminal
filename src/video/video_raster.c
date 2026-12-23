// The terminal's text renderer (video_internal.h): changed screen lines
// rasterized on core 0 (raster_render_line), every font and layout, 132
// columns too; core 1 composes scanlines from them (raster_compose). Its
// memory is a raster line per slot, 85 KB, which the splash borrows.
#include <stdint.h>

#include "pico/stdlib.h"

#include "raster.h"
#include "video.h"
#include "video_internal.h"

// One raster line per screen line slot (indexed like screen_t.lines).
static raster_line_t raster[SCREEN_ROWS];

// The splash (video_splash.c) borrows the raster memory of the text rows'
// slots (video_text_lend), which are not rendered meanwhile. At startup
// the status line is in the last slot, clear of them.
#define SPLASH_SLOTS (SCREEN_ROWS - 1)
// Core 0: the splash owns those slots (video_update leaves them alone).
static bool splash_holds_raster;
static screen_t *text_screen;

// What core 1 latched at the start of the frame it is composing: the
// layout and cursor cannot tear between rows.
static struct {
	const screen_t *s;
	raster_layout_t layout;
	unsigned cursor_row;
	int cursor_col; // -1: not shown this frame
	const uint32_t *palette;
} frame;

void video_text_size(void) {
}

void __not_in_flash_func(video_text_frame)(const screen_t *screen, int cursor_col, const uint32_t *palette) {
	frame.s = screen;
	frame.layout = raster_layout(screen->cols);
	frame.cursor_row = screen->cursor_row;
	frame.cursor_col = cursor_col;
	frame.palette = palette;
}

void __not_in_flash_func(video_text_line)(uint32_t *px, unsigned y, unsigned row) {
	const raster_line_t *line = &raster[frame.s->row_map[row]];
	unsigned sr = raster_stored_row(frame.layout, y - row * text_row_height());
	raster_compose(px, line, frame.layout, sr, row == frame.cursor_row ? frame.cursor_col : -1, frame.palette);
}

void video_update(screen_t *screen) {
	// Blink: the lines that have blinking cells re-rendered at each phase.
	// (The cursor is core 1's, from the screen.)
	static uint32_t blink_slots;
	const bool blink_off = video_blink_phase(screen, blink_slots);

	// Display row of each slot, for reverse video (DECSCNM) by row.
	uint8_t slot_row[SCREEN_ROWS];
	for (uint row = 0; row < SCREEN_ROWS; ++row) {
		slot_row[screen->row_map[row]] = (uint8_t)row;
	}

	uint32_t dirty = screen->dirty;
	screen->dirty = 0;
	if (splash_holds_raster) {
		// Keep those for when the splash ends.
		uint32_t held = dirty & ((1u << SPLASH_SLOTS) - 1);
		screen->dirty |= held;
		dirty &= ~held;
	}
	// A new layout's fonts are copied in before any line is timed (a
	// layout change re-renders every line anyway).
	raster_layout_t layout = raster_layout(screen->cols);
	if (dirty) {
		raster_select_font(layout);
	}
	for (int slot = 0; dirty; ++slot, dirty >>= 1) {
		if (!(dirty & 1)) {
			continue;
		}
		unsigned flags = (blink_off ? RASTER_BLINK_OFF : 0) |
			(screen->reverse_rows >> slot_row[slot] & 1 ? RASTER_REVERSE : 0);
		uint32_t start = time_us_32();
		bool blinks = raster_render_line(&raster[slot], &screen->lines[slot], layout, flags);
		video_render_took(time_us_32() - start);
		if (blinks) {
			blink_slots |= 1u << slot;
		} else {
			blink_slots &= ~(1u << slot);
		}
	}
}

// A scroll reuses slot as display row `row` (screen recycle hook): blank its
// pixels now, in the color the row shows (its fg in reverse video), so the
// line that left does not show in its new place until video_update renders
// the slot. Not while the splash keeps its data in the text slots.
static void recycle_slot(void *ctx, unsigned slot, unsigned row, uint8_t fg, uint8_t bg) {
	const screen_t *s = ctx;
	if (splash_holds_raster && slot < SPLASH_SLOTS) {
		return;
	}
	raster_blank_line(&raster[slot], s->reverse_rows >> row & 1 ? fg : bg);
}

void video_text_start(screen_t *screen) {
	text_screen = screen;
	screen_set_recycle(screen, recycle_slot, screen);
}

// The text rows' slots, all but the last (the status line's at startup).
uint8_t *video_text_lend(size_t size) {
	if (size > SPLASH_SLOTS * sizeof(raster_line_t)) {
		return NULL;
	}
	splash_holds_raster = true;
	return (uint8_t *)(void *)raster;
}

void video_text_reclaim(void) {
	splash_holds_raster = false;
	text_screen->dirty = (1u << SCREEN_ROWS) - 1;
	video_update(text_screen);
}
